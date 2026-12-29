#pragma once

#include "asset_budget.hpp"
#include "av/render/map_profiler.hpp"
#include "av/core/log.hpp"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string_view>
#include <vector>

namespace aimval {

inline constexpr unsigned frame_profile_max = 3000;

// Invalid/absent settings disable capture, including overflowing or negative counts.
inline unsigned frame_profile_count(std::string_view text) noexcept
{
    if (text.empty()) return 0;
    unsigned n{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), n);
    return error == std::errc{} && end == text.data() + text.size() && n <= frame_profile_max ? n : 0;
}

enum class ProfileFrame { warmup, record, drain, done };
class FrameProfileBudget {
public:
    FrameProfileBudget(unsigned frames, unsigned warmup, unsigned tail = 16)
        : frames_(std::min(frames, frame_profile_max)), warmup_(std::min(warmup, frame_profile_max)), tail_(tail) {}
    ProfileFrame next() noexcept {
        if (warmup_) { --warmup_; return ProfileFrame::warmup; }
        if (attempts_ < frames_) { ++attempts_; return ProfileFrame::record; }
        if (tail_) { --tail_; return ProfileFrame::drain; }
        return ProfileFrame::done;
    }
    [[nodiscard]] unsigned attempts() const noexcept { return attempts_; }
private:
    unsigned frames_, warmup_, tail_, attempts_{};
};

inline nlohmann::json profile_distribution(std::vector<float> values)
{
    if (values.empty()) return {{"samples", 0}};
    std::ranges::sort(values);
    const auto rank = [&](double q) { return values[static_cast<std::size_t>(std::ceil(q*values.size()))-1]; };
    return {{"samples", values.size()}, {"p50_ms", rank(.5)}, {"p95_ms", rank(.95)},
            {"p99_ms", rank(.99)}, {"max_ms", values.back()}};
}

// Render-owner only until the render thread joins. Optional diagnostics must never prevent play.
class LiveFrameProfile {
    using Clock = std::chrono::steady_clock;
public:
    static std::unique_ptr<LiveFrameProfile> from_environment(ID3D11Device* device) noexcept {
        const char* text = std::getenv("AIMVAL_FRAME_PROFILE");
        const auto count = frame_profile_count(text ? text : "");
        if (!count) return {};
        const char* warm = std::getenv("AIMVAL_FRAME_PROFILE_WARMUP");
        try { return std::unique_ptr<LiveFrameProfile>(new LiveFrameProfile(device, count,
                frame_profile_count(warm ? warm : ""))); }
        catch (...) { return {}; }
    }

    av::MapGpuProfiler* begin(ID3D11DeviceContext* context) noexcept {
        if (done_) return nullptr;
        const auto next = budget_.next();
        if (next == ProfileFrame::done) { done_ = true; return nullptr; }
        if (next == ProfileFrame::warmup) return nullptr;
        // Bounded post-capture polls allow older frames to retire without stalling the renderer.
        try {
            if (gpu_ && !gpu_failed_) (void)gpu_->collect(context, false);
        } catch (...) { gpu_failed_ = true; }
        if (next == ProfileFrame::drain) return nullptr;
        attempt_ = true;
        if (budget_.attempts() == 1 || budget_.attempts() == requested_ || budget_.attempts() % 60 == 0)
            sample_memory();
        cpu_begin_ = Clock::now();
        try {
            if (gpu_ && !gpu_failed_ && gpu_->begin_frame(context)) {
                opened_ = true;
                return gpu_.get();
            }
        } catch (...) { gpu_failed_ = true; }
        return nullptr;
    }

    // Called before Present, and by the scope guard on unwind. CPU spans exclude Present/waits.
    void finish(ID3D11DeviceContext* context) noexcept {
        if (opened_) {
            gpu_->end_frame(context);
            opened_ = false;
        }
        if (attempt_ && !finished_) {
            cpu_frames_.push_back(ms(Clock::now() - cpu_begin_));
            finished_ = true;
        }
    }

    // Actual Present-return interval, not GPU duration or photon latency. Skips hidden frames.
    void presented(bool visible) noexcept {
        if (!attempt_) {
            // An unrecorded draw/pause breaks the sequence of live Presents.
            last_present_ = {};
            return;
        }
        const auto now = Clock::now();
        if (visible && last_present_ != Clock::time_point{})
            present_intervals_.push_back(ms(now - last_present_));
        last_present_ = visible ? now : Clock::time_point{};
        attempt_ = finished_ = false;
    }

    [[nodiscard]] nlohmann::json report() const {
        nlohmann::json passes = nlohmann::json::object();
        std::vector<float> gpu_spans;
        if (gpu_) {
            for (const auto& frame : gpu_->samples()) gpu_spans.push_back(frame.span_ms);
            for (unsigned i = 0; i < av::map_pass_count; ++i) {
                std::vector<float> gpu_ms, cpu_ms;
                for (const auto& frame : gpu_->samples()) {
                    if (frame.pass_ms[i] >= 0) gpu_ms.push_back(frame.pass_ms[i]);
                    if (frame.cpu_pass_ms[i] >= 0) cpu_ms.push_back(frame.cpu_pass_ms[i]);
                }
                passes[av::map_pass_name(static_cast<av::MapPass>(i))] = {
                    {"gpu", profile_distribution(std::move(gpu_ms))},
                    {"cpu_submit", profile_distribution(std::move(cpu_ms))}};
            }
        }
        return {{"requested_frames", requested_}, {"attempts", budget_.attempts()},
                {"gpu_query_error", gpu_failed_},
                {"gpu_skipped", gpu_ ? gpu_->skipped_frames() : 0},
                {"gpu_disjoint", gpu_ ? gpu_->disjoint_frames() : 0},
                {"gpu_pending", gpu_ ? gpu_->pending_frames() : 0},
                {"cpu_submit_span", profile_distribution(cpu_frames_)},
                {"gpu_span", profile_distribution(std::move(gpu_spans))},
                {"present_interval", profile_distribution(present_intervals_)},
                {"memory_samples", memory_samples_},
                {"peak_sampled_private_bytes", memory_.private_bytes},
                {"process_peak_commit_bytes", memory_.peak_commit},
                {"process_peak_working_set_bytes", memory_.peak_ws},
                {"peak_sampled_dxgi_used_bytes", memory_.used},
                {"last_sampled_dxgi_budget_bytes", memory_.budget},
                {"passes", std::move(passes)}};
    }

private:
    LiveFrameProfile(ID3D11Device* device, unsigned count, unsigned warmup)
        : device_(device), requested_(count), budget_(count, warmup) {
        cpu_frames_.reserve(count);
        present_intervals_.reserve(count);
        try { gpu_ = std::make_unique<av::MapGpuProfiler>(device, 8); }
        catch (...) { gpu_failed_ = true; }
    }
    static float ms(Clock::duration elapsed) noexcept {
        return std::chrono::duration<float, std::milli>(elapsed).count();
    }
    void sample_memory() noexcept {
        const auto m = assets::memory(device_);
        memory_.private_bytes = std::max(memory_.private_bytes, m.private_bytes);
        memory_.peak_commit = std::max(memory_.peak_commit, m.peak_commit);
        memory_.peak_ws = std::max(memory_.peak_ws, m.peak_ws);
        memory_.used = std::max(memory_.used, m.used);
        memory_.budget = m.budget;
        ++memory_samples_;
    }
    ID3D11Device* device_;
    unsigned requested_;
    FrameProfileBudget budget_;
    std::unique_ptr<av::MapGpuProfiler> gpu_;
    bool gpu_failed_{}, done_{}, attempt_{}, opened_{}, finished_{};
    Clock::time_point cpu_begin_{}, last_present_{};
    std::vector<float> cpu_frames_, present_intervals_;
    assets::Memory memory_{};
    unsigned memory_samples_{};
};

// Lifetime follows the draw call, also ending a pending query if rendering throws.
struct LiveFrameProfileScope {
    LiveFrameProfile* capture;
    ID3D11DeviceContext* context;
    ~LiveFrameProfileScope() { if (capture) capture->finish(context); }
};

} // namespace aimval
