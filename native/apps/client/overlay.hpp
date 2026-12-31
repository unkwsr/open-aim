#pragma once

#include "shot_error_graph.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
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

// val-fps-counter-v1: VALORANT's stats read "CurrentTickAverage" (PlayerFacingPerfText and
// PlayerFacingPerfGraph): the average of the frames since the last update, not of a sliding second.
// The update interval is inside VALORANT's program, not in its files: 250 ms is a guess (the web
// counter's timer). Costs an addition per frame.
class FrameTickAverage {
public:
    static constexpr double interval_ms = 250.0;
    static constexpr unsigned capacity = 16;

    // Drops the frames of an unfinished interval; the last value and the graph stay.
    void restart() { elapsed_ = 0; frames_ = 0; }

    // True when a new value is ready.
    bool frame(double ms)
    {
        if (!std::isfinite(ms) || ms <= 0) return false;
        elapsed_ += ms;
        ++frames_;
        if (elapsed_ < interval_ms) return false;
        values_[next_] = frames_ * 1000.0 / elapsed_;
        next_ = (next_ + 1) % capacity;
        size_ = std::min(size_ + 1, capacity);
        restart();
        return true;
    }

    [[nodiscard]] unsigned size() const { return size_; }
    // 0 is the newest value.
    [[nodiscard]] double value(unsigned age) const { return values_[(next_ + capacity - 1 - age) % capacity]; }

private:
    std::array<double, capacity> values_{};
    unsigned next_{};
    unsigned size_{};
    double elapsed_{};
    unsigned frames_{};
};

struct OverlayNetworkStats {
    std::optional<double> rtt_ms;
    std::optional<double> packet_loss_percent;
    bool show_rtt = false;
    bool show_packet_loss = false;
    std::string room_code;
};

// val-shot-graph-v1: VALORANT's "Shooting Error" stat, as text and as a graph.
struct OverlayShotErrors {
    const ShotErrorGraph* shots{}; // null: nothing to show
    bool text{};
    bool graph{};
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
    std::optional<OverlayBox> error;
    std::optional<OverlayBox> room;
};

// val-fps-counter-v1: VALORANT's text stats, in units of a 1080 px high screen.
// FirstPersonHUD: the row sits at 0,0 (CanvasPanelSlot_0). Left of a box: the grid's slot 5
// (PlayerFacingPerfTextGroup), "Grid Padding" 4, the widget's own padding 5 (PlayerFacingPerfText);
// right of it "Grid Padding" 4 again. The box pads its text by 2 left and right, 0 above and below.
inline constexpr float stat_first_x = 5.f + 4.f + 5.f;
inline constexpr float stat_gap = 4.f + 4.f + 5.f;
inline constexpr float stat_pad = 2.f;
inline constexpr float stat_text_px = 10.f * 96.f / 72.f; // size 10; Unreal's fonts are 96 dpi
// DINNext's own line: 750 above, 250 below, gap 200 of 1000. Unreal puts the gap on top.
inline constexpr float din_line = 1.2f;
inline constexpr float din_descent = .25f;

// Text stats left to right, and our own room box at the right (VALORANT has none).
[[nodiscard]] inline OverlayRowLayout overlay_row_layout(
    std::array<float, 4> widths, bool show_rtt, bool show_loss,
    float room_width, float screen_w, float scale, bool show_fps = true, bool show_error = false) noexcept
{
    OverlayRowLayout out;
    const float height = stat_text_px * din_line * scale;
    float left = stat_first_x * scale;
    const auto place = [&](float text_width) {
        const OverlayBox box{left, 0.f, left + text_width + 2.f * stat_pad * scale, height};
        left = box.x1 + stat_gap * scale;
        return box;
    };
    if (show_fps) out.fps = place(widths[0]);
    if (show_rtt) out.rtt = place(widths[1]);
    if (show_loss) out.loss = place(widths[2]);
    if (show_error) out.error = place(widths[3]);
    if (room_width > 0.f) {
        const float right = screen_w - stat_first_x * scale;
        out.room = OverlayBox{right - room_width - 2.f * stat_pad * scale, 0.f, right, height};
    }
    return out;
}

struct OverlayGraphLayout {
    OverlayBox slot;  // title and graph
    OverlayBox frame; // the outlined rectangle
};

// val-fps-counter-v1: the graph. FirstPersonHUD: 315 x 420 at the right edge, 20% down
// (PlayerFacingPerfOverlay); PlayerFacingPerfGraphGroup: 7 equal rows of 2 equal boxes, and a
// single graph takes the right one, two fill left (Client FPS) and right (Shooting Error). The title's line (size 10) is on top. The space around the frame
// is measured from Riot's PlayerFacingPerfGraphPreview picture; the drawing itself is in the program.
[[nodiscard]] inline OverlayGraphLayout overlay_graph_layout(float screen_w, float screen_h, float scale,
                                                             bool left_box = false) noexcept
{
    OverlayGraphLayout out;
    const float top = screen_h * .2f;
    const float right = left_box ? screen_w - 157.5f * scale : screen_w;
    out.slot = {right - 157.5f * scale, top, right, top + 60.f * scale};
    out.frame = {out.slot.x0 + 2.f * scale, top + (stat_text_px * din_line + 3.f) * scale,
                 right - 27.f * scale, out.slot.y1 - 2.f * scale};
    return out;
}

// ClientFPS in PlayerFacingPerfGraphGroup: MinYAxisTop 60, MaxYAxisTop 1000, YAxisMargin 10, bottom 0.
[[nodiscard]] inline double overlay_graph_top(double highest) noexcept
{
    return std::clamp(highest + 10.0, 60.0, 1000.0);
}

// FiringandMovementShotError in PlayerFacingPerfGraphGroup: MinYAxisTop .2, MaxYAxisTop 20, YAxisMargin 0.
[[nodiscard]] inline double overlay_shot_graph_top(double highest) noexcept
{
    return std::clamp(highest, .2, 20.0);
}

class Overlay {
public:
    // root: where the font search starts (ui/hud/val/DINNext_*.ttf).
    Overlay(const av::D3D11Renderer& renderer, unsigned history_size, const std::filesystem::path& root);
    ~Overlay();
    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    void draw(const av::D3D11Renderer& renderer, const av::Latency& latency,
              double frame_ms, std::int64_t dx, std::int64_t dy,
              const OverlayNetworkStats& network, std::optional<float> damage_angle = {},
              int frame_meter = 1, float minimap_bottom = 0.f, const OverlayShotErrors& errors = {});

    // meter-resume-v1: start a fresh FPS window at the next drawn frame (any thread). Without it the
    // first frame after a pause counted the whole pause as one frame and pulled the FPS down for 1 s.
    void restart_meter() noexcept { restart_meter_.store(true); }

private:
    std::atomic<bool> restart_meter_{false};
    ImGuiContext* context_{};
    ImFont* fps_font_{};
    FrameMetrics metrics_;
    std::optional<FrameMetricsSnapshot> meter_; // details mode, refreshed every 250 ms
    double meter_age_ms_{};
    FrameTickAverage tick_;
    // Performance counter: 0 off, 1 VALORANT's text, 2 our details, 3 VALORANT's graph, 4 text and graph.
    int frame_meter_mode_{1};
    double metrics_clock_ms_{};
    float minimap_bottom_{}; // web-frame-meter-v1: CSS px bottom of the minimap, 0 = none
    ImFont* web_head_font_{}; // web-frame-meter-v1: Bahnschrift (.aim-frame-meter font-family)
    std::vector<std::byte> stat_regular_bytes_, stat_bold_bytes_; // the atlas reads them later
    std::vector<ImFont*> stat_regular_, stat_bold_;
    std::vector<float> history_;
    unsigned next_{};
    unsigned count_{};
    double pc_ms_{};
};

}
