#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include <optional>

struct ImGuiContext;
struct ImFont;

namespace av {
class D3D11Renderer;
class Latency;
}

namespace aimval {

// port: app/site/aim-ui/frame-metrics.mjs:1-34 @91eb5be. Render completion
// intervals only, a ring of 32768 samples, FPS and mean frame time over the
// last second, worst frame and 1% low over the last five. Pauses and hidden
// windows leave no samples, so the windows empty out instead of borrowing the
// display's refresh callbacks.
struct FrameMetricsSnapshot {
    double fps{};
    double frame_ms{};
    double one_percent_low{};
    double p99_ms{};
    double worst_ms{};
    unsigned frames{};
    bool ready{};     // half a second and 250 ms of samples
    bool low_ready{}; // five seconds and 4.5 s of samples
};

class FrameMetrics {
public:
    explicit FrameMetrics(unsigned capacity = 32768)
        : times_(capacity, 0.0), intervals_(capacity, 0.0)
    {
    }

    void reset()
    {
        cursor_ = 0;
        size_ = 0;
        last_.reset();
        start_.reset();
    }

    void frame(double at_ms)
    {
        if (!std::isfinite(at_ms)) return;
        if (!last_) {
            start_ = last_ = at_ms;
            return;
        }
        if (at_ms <= *last_) return;
        times_[cursor_] = at_ms;
        intervals_[cursor_] = at_ms - *last_;
        last_ = at_ms;
        cursor_ = (cursor_ + 1) % static_cast<unsigned>(times_.size());
        size_ = std::min(size_ + 1, static_cast<unsigned>(times_.size()));
    }

    [[nodiscard]] std::optional<FrameMetricsSnapshot> snapshot(double at_ms) const
    {
        if (!std::isfinite(at_ms) || !last_ || size_ == 0) return std::nullopt;
        const auto capacity = static_cast<unsigned>(times_.size());
        std::vector<double> long_frames;
        long_frames.reserve(size_);
        double total = 0.0;
        double worst = 0.0;
        unsigned recent = 0;
        for (unsigned i = 0; i < size_; ++i) {
            const auto j = (cursor_ + capacity - 1 - i) % capacity;
            const double t = times_[j];
            const double dt = intervals_[j];
            if (t <= at_ms - 5000.0) break;
            long_frames.push_back(dt);
            worst = std::max(worst, dt);
            if (t > at_ms - 1000.0) {
                ++recent;
                total += dt;
            }
        }
        // Do not silently substitute monitor callbacks when game frames stop.
        if (recent == 0) return std::nullopt;
        std::sort(long_frames.begin(), long_frames.end(), std::greater<double>{});
        const auto count = std::max<unsigned>(
            1, static_cast<unsigned>(std::ceil(long_frames.size() * 0.01)));
        double slow_sum = 0.0;
        for (unsigned i = 0; i < count; ++i) slow_sum += long_frames[i];
        const double slow_mean = slow_sum / count;
        double retained = 0.0;
        for (const double dt : long_frames) retained += dt;
        const auto p99_index = std::max<unsigned>(
            0, static_cast<unsigned>(std::ceil(long_frames.size() * 0.01)) - 1);
        FrameMetricsSnapshot out;
        out.fps = recent * 1000.0 / total;
        out.frame_ms = total / recent;
        out.one_percent_low = slow_mean > 0.0 ? 1000.0 / slow_mean : 0.0;
        out.p99_ms = long_frames[p99_index];
        out.worst_ms = worst;
        out.frames = static_cast<unsigned>(long_frames.size());
        out.ready = at_ms - *start_ >= 500.0 && total >= 250.0;
        out.low_ready = at_ms - *start_ >= 5000.0 && retained >= 4500.0;
        return out;
    }

private:
    std::vector<double> times_;
    std::vector<double> intervals_;
    unsigned cursor_{};
    unsigned size_{};
    std::optional<double> last_;
    std::optional<double> start_;
};

struct OverlayNetworkStats {
    std::optional<double> rtt_ms;
    std::optional<double> packet_loss_percent;
    bool show_rtt = false;
    bool show_packet_loss = false;
    std::string room_code;
};

struct OverlayBox {
    float x0{};
    float y0{};
    float x1{};
    float y1{};
};

struct OverlayRowLayout {
    OverlayBox fps;
    std::optional<OverlayBox> rtt;
    std::optional<OverlayBox> loss;
    std::optional<OverlayBox> room;
};

// Computes top-row stat boxes left-to-right and an optional right-aligned room box.
[[nodiscard]] inline OverlayRowLayout overlay_row_layout(
    std::array<float, 3> widths, bool show_rtt, bool show_loss,
    float room_width, float screen_w, float scale, bool show_fps = true) noexcept
{
    OverlayRowLayout out;
    const float height = 32.f * scale;
    const float pad_x = 8.f * scale;
    const float gap = 6.f * scale;
    float left = 4.f * scale;
    const auto place = [&](float text_width) {
        const OverlayBox box{left, 0.f, left + text_width + pad_x, height};
        left = box.x1 + gap;
        return box;
    };
    if (show_fps) out.fps = place(widths[0]);
    if (show_rtt) out.rtt = place(widths[1]);
    if (show_loss) out.loss = place(widths[2]);
    if (room_width > 0.f) {
        const float right = screen_w - 4.f * scale;
        out.room = OverlayBox{right - (room_width + pad_x), 0.f, right, height};
    }
    return out;
}

class Overlay {
public:
    Overlay(const av::D3D11Renderer& renderer, unsigned history_size);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void draw(const av::D3D11Renderer& renderer, const av::Latency& latency,
              double frame_ms, std::int64_t dx, std::int64_t dy,
              const OverlayNetworkStats& network, std::optional<float> damage_angle = {},
              int frame_meter = 1, float minimap_bottom = 0.f);

    // meter-resume-v1: start a fresh FPS window at the next drawn frame (any thread). Without it the
    // first frame after a pause counted the whole pause as one frame and pulled the FPS down for 1 s.
    void restart_meter() noexcept { restart_meter_.store(true); }

private:
    std::atomic<bool> restart_meter_{false};
    ImGuiContext* context_{};
    ImFont* fps_font_{};
    FrameMetrics metrics_;
    // openVaim 1.5.0 Performance counter modes: 0 off, 1 on, 2 on plus details
    // (app/frame-meter.js:26-51 at 91eb5be).
    int frame_meter_mode_{1};
    double metrics_clock_ms_{};
    float minimap_bottom_{}; // web-frame-meter-v1: CSS px bottom of the minimap, 0 = none
    // web-hud-v1: web compact frame meter (.aim-frame-meter.is-compact) uses Segoe UI 400/600.
    ImFont* web_label_font_{};
    ImFont* web_head_font_{}; // web-frame-meter-v1: Bahnschrift (.aim-frame-meter font-family)
    ImFont* web_value_font_{};
    std::vector<float> history_;
    unsigned next_{};
    unsigned count_{};
    double pc_ms_{};
};

}
