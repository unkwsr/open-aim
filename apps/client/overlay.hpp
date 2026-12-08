#pragma once

#include <array>
#include <cstdint>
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
    float room_width, float screen_w, float scale) noexcept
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
    out.fps = place(widths[0]);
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
              const OverlayNetworkStats& network, std::optional<float> damage_angle = {});

private:
    ImGuiContext* context_{};
    ImFont* fps_font_{};
    // web-hud-v1: web compact frame meter (.aim-frame-meter.is-compact) uses Segoe UI 400/600.
    ImFont* web_label_font_{};
    ImFont* web_value_font_{};
    FpsCounter fps_;
    std::vector<float> history_;
    unsigned next_{};
    unsigned count_{};
    double pc_ms_{};
};

}
