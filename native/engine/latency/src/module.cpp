#include "av/latency/latency.hpp"

#include "av/core/clock.hpp"
#include "av/render/d3d11_renderer.hpp"

#include <nvapi.h>

#include <algorithm>
#include <stdexcept>

namespace av {
namespace {

constexpr NV_LATENCY_MARKER_TYPE driver_markers[] = {
    SIMULATION_START, INPUT_SAMPLE, TRIGGER_FLASH, SIMULATION_END,
    RENDERSUBMIT_START, RENDERSUBMIT_END, PRESENT_START, PRESENT_END,
};

double duration_ms(std::uint64_t start, std::uint64_t end)
{
    return start && end > start ? static_cast<double>(end - start) / 1000.0 : 0.0;
}

}

Latency::Latency(ID3D11Device* device) noexcept : device_(device)
{
    if (device_) {
        mode_status_ = NvAPI_Initialize();
        initialized_ = mode_status_ == NVAPI_OK;
    } else {
        mode_status_ = NVAPI_INVALID_POINTER;
    }
    timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
                                    TIMER_MODIFY_STATE | SYNCHRONIZE);
    if (!timer_) {
        timer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }
}

Latency::~Latency()
{
    if (timer_) {
        CloseHandle(timer_);
    }
    if (initialized_) {
        NvAPI_Unload();
    }
}

void Latency::configure(ReflexMode mode, unsigned cap_fps, unsigned spin_us,
                        bool foreground) noexcept
{
    foreground_ = foreground;
    mode_ = foreground ? mode : ReflexMode::off;
    mode = mode_;
    cap_fps_ = cap_fps;
    spin_us_ = spin_us;
    driver_sleep_failed_ = false;
    next_frame_ns_ = 0;
    if (initialized_) {
        NV_SET_SLEEP_MODE_PARAMS params{};
        params.version = NV_SET_SLEEP_MODE_PARAMS_VER;
        params.bLowLatencyMode = mode != ReflexMode::off;
        params.bLowLatencyBoost = mode == ReflexMode::boost;
        params.bUseMarkersToOptimize = params.bLowLatencyMode;
        if (params.bLowLatencyMode && cap_fps) {
            params.minimumIntervalUs = std::max(1U, 1'000'000U / cap_fps);
        }
        mode_status_ = NvAPI_D3D_SetSleepMode(device_, &params);
        available_ = mode_status_ == NVAPI_OK;
    }
}

ReflexMode Latency::effective_mode() const noexcept
{
    return available_ && !driver_sleep_failed_ ? mode_ : ReflexMode::off;
}

unsigned Latency::driver_interval_us() const noexcept
{
    if (effective_mode() == ReflexMode::off || !cap_fps_) {
        return 0;
    }
    return std::max(1U, 1'000'000U / cap_fps_);
}

void Latency::sleep()
{
    // Even Off lets the driver apply its own control-panel pacing.
    if (foreground_ && available_ && !driver_sleep_failed_ && NvAPI_D3D_Sleep(device_) != NVAPI_OK) {
        ++sleep_errors_;
        driver_sleep_failed_ = true;
    }

    if (cap_fps_ && effective_mode() == ReflexMode::off) {
        // limiter-grid-v1: the frames are due at even times. Counting from the start of the last frame added every late wake-up
        // to all later frames (240 gave 222 in a window without the busy wait). A whole frame behind: start again.
        const auto interval = 1'000'000'000ULL / cap_fps_;
        const auto now = monotonic_ns();
        if (!next_frame_ns_ || now > next_frame_ns_ + interval) next_frame_ns_ = now;
        const auto target = next_frame_ns_;
        next_frame_ns_ += interval;
        const auto spin_ns = static_cast<std::uint64_t>(spin_us_) * 1000;
        if (target > now) {
            if (timer_ && target - now > spin_ns) {
                LARGE_INTEGER due{};
                due.QuadPart = -static_cast<LONGLONG>((target - now - spin_ns + 99) / 100);
                if (!SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE) ||
                    WaitForSingleObject(timer_, INFINITE) != WAIT_OBJECT_0) {
                    throw std::runtime_error("Frame limiter timer failed");
                }
            }
            while (monotonic_ns() < target) {
                YieldProcessor();
            }
        }
    }
}

void Latency::mark(std::uint64_t frame, LatencyMarker marker) noexcept
{
    if (foreground_ && available_) {
        NV_LATENCY_MARKER_PARAMS params{};
        params.version = NV_LATENCY_MARKER_PARAMS_VER;
        params.frameID = frame;
        params.markerType = driver_markers[static_cast<unsigned>(marker)];
        const auto status = NvAPI_D3D_SetLatencyMarker(device_, &params);
        if (status != NVAPI_OK) {
            last_marker_error_.store(status, std::memory_order_relaxed);
            marker_errors_.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

LatencyStats Latency::stats() const noexcept
{
    LatencyStats result{};
    result.report_status = mode_status_;
    if (!available_) {
        return result;
    }

    NV_GET_SLEEP_STATUS_PARAMS sleep{};
    sleep.version = NV_GET_SLEEP_STATUS_PARAMS_VER;
    if (NvAPI_D3D_GetSleepStatus(device_, &sleep) == NVAPI_OK) {
        result.driver_sleep = sleep.bUseGameSleep;
    }

    NV_LATENCY_RESULT_PARAMS params{};
    params.version = NV_LATENCY_RESULT_PARAMS_VER;
    result.report_status = NvAPI_D3D_GetLatency(device_, &params);
    if (result.report_status != NVAPI_OK) {
        return result;
    }
    for (const auto& report : params.frameReport) {
        const double pc_ms = duration_ms(report.simStartTime, report.gpuRenderEndTime);
        if (report.frameID == 0 || pc_ms <= 0) {
            continue;
        }
        ++result.frames;
        result.pc_ms += pc_ms;
        result.simulation_ms += duration_ms(report.simStartTime, report.simEndTime);
        result.render_submit_ms +=
            duration_ms(report.renderSubmitStartTime, report.renderSubmitEndTime);
        result.present_ms += duration_ms(report.presentStartTime, report.presentEndTime);
        result.gpu_ms += duration_ms(report.gpuRenderStartTime, report.gpuRenderEndTime);
    }
    if (result.frames) {
        result.pc_ms /= result.frames;
        result.simulation_ms /= result.frames;
        result.render_submit_ms /= result.frames;
        result.present_ms /= result.frames;
        result.gpu_ms /= result.frames;
    }
    return result;
}

void FrameTrace::record(FrameStep step) noexcept
{
    if (size < entries.size()) {
        entries[size] = {step, GetCurrentThreadId(), monotonic_ns()};
    }
    ++size;
}

bool FrameTrace::valid(bool threaded) const noexcept
{
    if (size != step_count && size != step_count - 1) {
        return false;
    }
    constexpr auto flash = static_cast<unsigned>(FrameStep::trigger_flash);
    constexpr auto render = static_cast<unsigned>(FrameStep::render_submit_start);
    const unsigned game_thread = entries[0].thread;
    const unsigned render_thread = entries[render - (size != step_count)].thread;
    if (!game_thread || !render_thread || (game_thread != render_thread) != threaded) {
        return false;
    }

    for (unsigned i = 0; i < size; ++i) {
        const unsigned expected = i + (size != step_count && i >= flash);
        if (static_cast<unsigned>(entries[i].step) != expected ||
            entries[i].thread != (expected < render ? game_thread : render_thread) ||
            (i && entries[i - 1].time_ns > entries[i].time_ns)) {
            return false;
        }
    }
    return true;
}

}
