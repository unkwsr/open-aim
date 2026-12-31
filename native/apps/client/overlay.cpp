#include "overlay.hpp"
#include "font_sizes.hpp"
#include "hud_text.hpp"

#include "av/latency/latency.hpp"
#include "av/render/d3d11_renderer.hpp"

#include <imgui.h>
#include <imgui_impl_dx11.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <stdexcept>

namespace aimval {

Overlay::Overlay(const av::D3D11Renderer& renderer, unsigned history_size)
    : history_(history_size)
{
    IMGUI_CHECKVERSION();
    auto* previous = ImGui::GetCurrentContext();
    context_ = ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
    ImGui::StyleColorsDark();
    io.Fonts->AddFontDefault();
    if (const auto* windows = std::getenv("WINDIR")) {
        const auto font = std::filesystem::path(windows) / "Fonts/arialbd.ttf";
        if (std::filesystem::exists(font)) {
            fps_font_ = add_font_sizes(*io.Fonts, font); // crisp-text-v1
        }
        const auto bahn = std::filesystem::path(windows) / "Fonts/bahnschrift.ttf";
        if (std::filesystem::exists(bahn)) {
            static constexpr ImWchar ranges[]{0x0020, 0x00FF, 0x2010, 0x2027, 0};
            web_head_font_ = add_font_sizes(*io.Fonts, bahn, ranges, {9, 10, 11, 12, 13, 14, 25, 26, 28, 30});
        }
        const auto segoe = std::filesystem::path(windows) / "Fonts/segoeui.ttf";
        const auto segoe_sb = std::filesystem::path(windows) / "Fonts/seguisb.ttf";
        if (std::filesystem::exists(segoe)) {
            web_label_font_ = add_font_sizes(*io.Fonts, segoe, nullptr, {9, 10, 11, 12, 13, 14, 16, 18, 22});
        }
        if (std::filesystem::exists(segoe_sb)) {
            web_value_font_ = add_font_sizes(*io.Fonts, segoe_sb, nullptr, {9, 10, 11, 12, 13, 14, 16, 18, 22});
        }
    }
    if (!ImGui_ImplDX11_Init(renderer.device(), renderer.context())) {
        ImGui::DestroyContext();
        ImGui::SetCurrentContext(previous);
        throw std::runtime_error("Cannot initialize the D3D11 overlay");
    }
    ImGui::SetCurrentContext(previous);
}

Overlay::~Overlay()
{
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext(context_);
    ImGui::SetCurrentContext(previous);
}

void Overlay::draw(const av::D3D11Renderer& renderer, const av::Latency& latency,
                   double frame_ms, std::int64_t dx, std::int64_t dy,
                   const OverlayNetworkStats& network, std::optional<float> damage_angle,
                   int frame_meter, float minimap_bottom)
{
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    if (next_ == 0) {
        pc_ms_ = latency.stats().pc_ms;
    }
    // port: app/frame-meter.js:32-58 @91eb5be. Switching the mode starts a fresh
    // sample window, as setEnabled and setMode do upstream. Off records nothing.
    if (frame_meter != frame_meter_mode_ || restart_meter_.exchange(false)) {
        frame_meter_mode_ = frame_meter;
        metrics_.reset();
        metrics_clock_ms_ = 0;
    }
    minimap_bottom_ = minimap_bottom;
    const bool count_frames = frame_meter_mode_ != 0;
    if (count_frames && std::isfinite(frame_ms) && frame_ms > 0) {
        metrics_clock_ms_ += frame_ms;
        metrics_.frame(metrics_clock_ms_);
    }
    const auto meter = count_frames ? metrics_.snapshot(metrics_clock_ms_) : std::nullopt;
    history_[next_] = static_cast<float>(frame_ms);
    next_ = (next_ + 1) % static_cast<unsigned>(history_.size());
    count_ = std::min(count_ + 1, static_cast<unsigned>(history_.size()));

    auto& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(renderer.width()),
                            static_cast<float>(renderer.height()));
    if (frame_ms > 0) {
        io.DeltaTime = static_cast<float>(frame_ms / 1000.0);
    }
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();
    const float scale = renderer.height() / 1080.f;
    // Stat text sits 1.5x smaller than upstream's 24 px to match VALORANT's own counters.
    const float stat = scale / 1.5f;
    const float size = 24.f * stat;
    auto* font = fps_font_ ? fps_font_ : ImGui::GetFont();
    auto* draw = ImGui::GetForegroundDrawList();
    if (damage_angle) {
        const ImVec2 center{io.DisplaySize.x * .5f, io.DisplaySize.y * .5f};
        constexpr float half_arc = .48f;
        const float angle = -*damage_angle - 1.5707963f;
        draw->PathArcTo(center, 91.f * scale, angle - half_arc, angle + half_arc, 16);
        draw->PathStroke(IM_COL32(255, 67, 70, 235), 0, 4.f * scale);
    }
    const auto text = [&](ImVec2 at, ImU32 color, const char* value) {
        draw->AddText(pick_font(font, size), snap_px(pick_font(font, size), size), {at.x + stat, at.y + stat}, IM_COL32(0, 0, 0, 180), value);
        draw->AddText(pick_font(font, size), snap_px(pick_font(font, size), size), at, color, value);
    };
    const auto measure = [&](const char* label, const std::string& number) {
        const float label_width = pick_font(font, size)->CalcTextSizeA(snap_px(pick_font(font, size), size), FLT_MAX, 0, label).x;
        const float total_width = label_width +
            pick_font(font, size)->CalcTextSizeA(snap_px(pick_font(font, size), size), FLT_MAX, 0, number.c_str()).x;
        return std::pair{label_width, total_width};
    };
    // port: app/frame-meter.js:47 @91eb5be. The counter shows completed game
    // renders: one second for FPS and frame time, five seconds for the 1% low
    // and the worst frame. It reads "--" until a second of frames exists.
    const std::string fps_text = meter
        ? std::format("{}", static_cast<long long>(std::llround(meter->fps))) : "--";
    const std::string rtt_text = network.rtt_ms ? std::format("{:.0f} ms", *network.rtt_ms) : "--";
    const std::string loss_text = network.packet_loss_percent
        ? std::format("{:.1f}%", *network.packet_loss_percent) : "--";
    const auto fps_w = measure("Client FPS: ", fps_text);
    const auto rtt_w = network.show_rtt ? measure("Network RTT: ", rtt_text) : std::pair{0.f, 0.f};
    const auto loss_w = network.show_packet_loss ? measure("Packet loss: ", loss_text)
                                                 : std::pair{0.f, 0.f};
    const auto room_w = !network.room_code.empty()
        ? measure("Room: ", network.room_code) : std::pair{0.f, 0.f};
    const bool compact = frame_meter_mode_ == 1;
    const auto row = overlay_row_layout(
        {fps_w.second, rtt_w.second, loss_w.second},
        network.show_rtt, network.show_packet_loss, room_w.second, io.DisplaySize.x, stat,
        compact);
    const auto draw_box = [&](const OverlayBox& box, float label_width,
                              const char* label, const std::string& number) {
        draw->AddRectFilled({box.x0, box.y0}, {box.x1, box.y1}, IM_COL32(15, 18, 18, 120));
        const ImVec2 pos(box.x0 + 4.f * stat, box.y0 + 3.f * stat);
        text(pos, IM_COL32(255, 255, 255, 255), label);
        text({pos.x + label_width, pos.y}, IM_COL32(114, 242, 235, 255), number.c_str());
    };
    const bool network_rows = network.show_rtt || network.show_packet_loss || !network.room_code.empty();
    if (compact && !network_rows) {
        // web-hud-v1: app/theme-esports.css .aim-frame-meter.is-compact: left 16, top 6,
        // padding 2px 7px, bg rgba(0,0,0,.42); "FPS" 11px/1.35 Segoe UI 400 at 62% white,
        // gap 6px, then the number 11px/1.35 Segoe UI 600 white, min-width 3ch. CSS px.
        auto* label_font = web_label_font_ ? web_label_font_ : font;
        auto* value_font = web_value_font_ ? web_value_font_ : font;
        constexpr float px = 11.f, line = px * 1.35f;
        const float label_w = pick_font(label_font, px)->CalcTextSizeA(snap_px(pick_font(label_font, px), px), FLT_MAX, 0, "FPS").x + 2 * px * .02f;
        const float digit_w = pick_font(value_font, px)->CalcTextSizeA(snap_px(pick_font(value_font, px), px), FLT_MAX, 0, "0").x;
        const float value_w = std::max(3.f * digit_w,
            pick_font(value_font, px)->CalcTextSizeA(snap_px(pick_font(value_font, px), px), FLT_MAX, 0, fps_text.c_str()).x);
        const ImVec2 at{16.f, 6.f};
        const float w = 7.f + label_w + 6.f + value_w + 7.f, h = 2.f + line + 2.f;
        draw->AddRectFilled(at, {at.x + w, at.y + h}, IM_COL32(0, 0, 0, 107));
        const float ty = std::round(at.y + 2.f + (line - px) * .5f);
        float x = at.x + 7.f;
        for (const char ch : std::string_view("FPS")) { // letter-spacing .02em
            const char one[2]{ch, 0};
            draw->AddText(pick_font(label_font, px), snap_px(pick_font(label_font, px), px), {x, ty}, IM_COL32(255, 255, 255, 158), one);
            x += pick_font(label_font, px)->CalcTextSizeA(snap_px(pick_font(label_font, px), px), FLT_MAX, 0, one).x + px * .02f;
        }
        draw->AddText(pick_font(value_font, px), snap_px(pick_font(value_font, px), px), {at.x + 7.f + label_w + 6.f, ty}, IM_COL32_WHITE, fps_text.c_str());
    } else if (compact) {
        draw_box(row.fps, fps_w.first, "Client FPS: ", fps_text);
    }
    if (row.rtt) draw_box(*row.rtt, rtt_w.first, "Network RTT: ", rtt_text);
    if (row.loss) draw_box(*row.loss, loss_w.first, "Packet loss: ", loss_text);
    if (row.room) draw_box(*row.room, room_w.first, "Room: ", network.room_code);
    if (frame_meter_mode_ == 2) {
        // web-frame-meter-v1: app/frame-meter.js paint() + app/theme-esports.css .aim-frame-meter
        // (not compact). CSS px: left max(8, minimap left) = 16, top max(64, minimap bottom + 64);
        // no box; text-shadow 0 1px 3px #000, 0 0 2px #000; Bahnschrift, tabular numbers.
        // Row: <b> 25px/1.1 700 #f2f3f5, gap 9, "FPS" 10px 700 #9ba1ad .1em (baseline aligned).
        // Then <small> 11px/1.55 #c0c5cf, margin-top 3: timing line, worst line.
        auto* head = web_head_font_ ? web_head_font_ : font;
        const auto shadowed = [&](ImFont* f, float px, ImVec2 at, ImU32 color, const char* s,
                                  bool bold, float spacing = 0.f) {
            auto* picked = pick_font(f, px, bold);
            const float sz = snap_px(picked, px);
            at = {std::round(at.x), std::round(at.y)};
            const auto run = [&](ImVec2 p, ImU32 c) {
                if (spacing == 0.f) { draw->AddText(picked, sz, p, c, s); return; }
                float x = p.x;
                for (const char* ch = s; *ch; ++ch) {
                    const char one[2]{*ch, 0};
                    draw->AddText(picked, sz, {std::round(x), p.y}, c, one);
                    x += picked->CalcTextSizeA(sz, FLT_MAX, 0, one).x + spacing;
                }
            };
            run({at.x, at.y + 1.f}, IM_COL32(0, 0, 0, 200)); // 0 1px 3px #000
            run({at.x - 1.f, at.y}, IM_COL32(0, 0, 0, 90));  // 0 0 2px #000
            run({at.x + 1.f, at.y}, IM_COL32(0, 0, 0, 90));
            run(at, color);
        };
        const float x = 16.f;
        const float y = minimap_bottom_ > 0.f ? std::max(64.f, minimap_bottom_ + 64.f) : 64.f;
        // Same text as frame-meter.js (U+00B7 middle dot, U+2026 ellipsis, U+2014 placeholder).
        const std::string big = meter && meter->ready
            ? std::format("{}", static_cast<long long>(std::llround(meter->fps))) : "\xE2\x80\x94";
        const std::string timing = hud_tr(!meter || !meter->ready
            ? std::string{"Measuring\xE2\x80\xA6"}
            : meter->low_ready
                ? std::format("{:.2f} ms \xC2\xB7 1% low {}", meter->frame_ms,
                              static_cast<long long>(std::llround(meter->one_percent_low)))
                : std::format("{:.2f} ms \xC2\xB7 1% low measuring\xE2\x80\xA6", meter->frame_ms));
        const std::string worst = meter && meter->ready
            ? hud_tr(std::format("Worst {:.2f} ms \xC2\xB7 last 5 s", meter->worst_ms)) : std::string{};
        constexpr float big_px = 25.f, big_line = big_px * 1.1f, label_px = 10.f;
        auto* big_font = pick_font(head, big_px, true);
        const float big_w = big_font->CalcTextSizeA(snap_px(big_font, big_px), FLT_MAX, 0, big.c_str()).x;
        // Baselines line up: the label's top sits at the big number's baseline minus its ascent.
        const float big_top = y + (big_line - big_px) * .5f;
        const float baseline = big_top + big_font->Ascent * snap_px(big_font, big_px) / big_font->FontSize;
        auto* label_font = pick_font(head, label_px, true);
        const float label_top = baseline - label_font->Ascent * snap_px(label_font, label_px) / label_font->FontSize;
        shadowed(head, big_px, {x, big_top}, IM_COL32(0xf2, 0xf3, 0xf5, 255), big.c_str(), true);
        shadowed(head, label_px, {x + big_w + 9.f, label_top}, IM_COL32(0x9b, 0xa1, 0xad, 255), "FPS", true,
                 label_px * .1f);
        constexpr float small_px = 11.f, small_line = small_px * 1.55f;
        float sy = y + big_line + 3.f + (small_line - small_px) * .5f;
        shadowed(head, small_px, {x, sy}, IM_COL32(0xc0, 0xc5, 0xcf, 255), timing.c_str(), false);
        if (!worst.empty()) {
            sy += small_line + 3.f;
            shadowed(head, small_px, {x, sy}, IM_COL32(0xc0, 0xc5, 0xcf, 255), worst.c_str(), false);
        }
    }
#ifdef AV_DEV_OVERLAY
    ImGui::SetNextWindowPos(ImVec2(304.f * scale, 40.f * scale));
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoNav;
    ImGui::Begin("Performance", nullptr, flags);
    ImGui::Text("%.0f FPS", frame_ms > 0 ? 1000.0 / frame_ms : 0.0);
    ImGui::Text("Frame time %.2f ms", frame_ms);
    const int offset = count_ == history_.size() ? static_cast<int>(next_) : 0;
    ImGui::PlotLines("##frameTime", history_.data(), static_cast<int>(count_), offset,
                     nullptr, 0, FLT_MAX, ImVec2(220, 45));
    if (pc_ms_ > 0) {
        ImGui::Text("Reflex PC latency %.2f ms", pc_ms_);
    } else {
        ImGui::TextUnformatted("Reflex PC latency unavailable");
    }
    ImGui::Text("Mouse counts %lld / %lld", static_cast<long long>(dx), static_cast<long long>(dy));
    ImGui::End();
#endif
    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(previous);
}

}
