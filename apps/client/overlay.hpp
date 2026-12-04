#pragma once

#include <cstdint>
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

// Average elapsed time, rather than instantaneous FPS, over a quarter second.
class FpsCounter {
public:
    int update(double frame_ms)
    {
        if (!std::isfinite(frame_ms) || frame_ms <= 0) return value_;
        elapsed_ms_ += frame_ms;
        ++frames_;
        if (elapsed_ms_ >= 250) {
            value_ = static_cast<int>(std::lround(frames_ * 1000.0 / elapsed_ms_));
            elapsed_ms_ = 0;
            frames_ = 0;
        }
        return value_;
    }

private:
    double elapsed_ms_{};
    unsigned frames_{};
    int value_{};
};

struct OverlayNetworkStats {
    std::optional<double> rtt_ms;
    std::optional<double> packet_loss_percent;
    bool show_rtt = false;
    bool show_packet_loss = false;
};

class Overlay {
public:
    Overlay(const av::D3D11Renderer& renderer, unsigned history_size);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void draw(const av::D3D11Renderer& renderer, const av::Latency& latency,
              double frame_ms, std::int64_t dx, std::int64_t dy,
              const OverlayNetworkStats& network, std::optional<float> damage_angle = {});

private:
    ImGuiContext* context_{};
    ImFont* fps_font_{};
    FpsCounter fps_;
    std::vector<float> history_;
    unsigned next_{};
    unsigned count_{};
    double pc_ms_{};
};

}
