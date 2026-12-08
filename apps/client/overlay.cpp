#include "overlay.hpp"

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
            fps_font_ = io.Fonts->AddFontFromFileTTF(font.string().c_str(), 32.f);
        }
        const auto segoe = std::filesystem::path(windows) / "Fonts/segoeui.ttf";
        const auto segoe_sb = std::filesystem::path(windows) / "Fonts/seguisb.ttf";
        if (std::filesystem::exists(segoe)) {
            web_label_font_ = io.Fonts->AddFontFromFileTTF(segoe.string().c_str(), 22.f);
        }
        if (std::filesystem::exists(segoe_sb)) {
            web_value_font_ = io.Fonts->AddFontFromFileTTF(segoe_sb.string().c_str(), 22.f);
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
                   int frame_meter, bool minimap)
{
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    if (next_ == 0) {
        pc_ms_ = latency.stats().pc_ms;
    }
    // port: app/frame-meter.js:32-58 @91eb5be. Switching the mode starts a fresh
    // sample window, as setEnabled and setMode do upstream. Off records nothing.
    if (frame_meter != frame_meter_mode_) {
        frame_meter_mode_ = frame_meter;
        metrics_.reset();
        metrics_clock_ms_ = 0;
    }
    minimap_ = minimap;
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
        draw->AddText(font, size, {at.x + stat, at.y + stat}, IM_COL32(0, 0, 0, 180), value);
        draw->AddText(font, size, at, color, value);
    };
    const auto measure = [&](const char* label, const std::string& number) {
        const float label_width = font->CalcTextSizeA(size, FLT_MAX, 0, label).x;
        const float total_width = label_width +
            font->CalcTextSizeA(size, FLT_MAX, 0, number.c_str()).x;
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
        const float label_w = label_font->CalcTextSizeA(px, FLT_MAX, 0, "FPS").x + 2 * px * .02f;
        const float digit_w = value_font->CalcTextSizeA(px, FLT_MAX, 0, "0").x;
        const float value_w = std::max(3.f * digit_w,
            value_font->CalcTextSizeA(px, FLT_MAX, 0, fps_text.c_str()).x);
        const ImVec2 at{16.f, 6.f};
        const float w = 7.f + label_w + 6.f + value_w + 7.f, h = 2.f + line + 2.f;
        draw->AddRectFilled(at, {at.x + w, at.y + h}, IM_COL32(0, 0, 0, 107));
        const float ty = at.y + 2.f + (line - px) * .5f;
        float x = at.x + 7.f;
        for (const char ch : std::string_view("FPS")) { // letter-spacing .02em
            const char one[2]{ch, 0};
            draw->AddText(label_font, px, {x, ty}, IM_COL32(255, 255, 255, 158), one);
            x += label_font->CalcTextSizeA(px, FLT_MAX, 0, one).x + px * .02f;
        }
        draw->AddText(value_font, px, {at.x + 7.f + label_w + 6.f, ty}, IM_COL32_WHITE, fps_text.c_str());
    } else if (compact) {
        draw_box(row.fps, fps_w.first, "Client FPS: ", fps_text);
    }
    if (row.rtt) draw_box(*row.rtt, rtt_w.first, "Network RTT: ", rtt_text);
    if (row.loss) draw_box(*row.loss, loss_w.first, "Packet loss: ", loss_text);
    if (row.room) draw_box(*row.room, room_w.first, "Room: ", network.room_code);
    if (frame_meter_mode_ == 2) {
        // port: app/frame-meter.js:9-17 and 49-50 @91eb5be. Details sit under the
        // minimap (its box plus 64 px) and fall back to 16, 64 without one.
        ImFont* small_font = io.Fonts->Fonts.empty() ? font : io.Fonts->Fonts[0];
        const float small_size = 13.f * stat;
        const std::string timing = !meter
            ? std::string{"Measuring"}
            : meter->low_ready
                ? std::format("{:.2f} ms | 1% low {}", meter->frame_ms,
                              static_cast<long long>(std::llround(meter->one_percent_low)))
                : std::format("{:.2f} ms | 1% low measuring", meter->frame_ms);
        const std::string worst = meter && meter->ready
            ? std::format("Worst {:.2f} ms | last 5 s", meter->worst_ms) : std::string{};
        const std::string headline = std::format("{} FPS", fps_text);
        const float headline_w = font->CalcTextSizeA(size, FLT_MAX, 0, headline.c_str()).x;
        const float timing_w = small_font->CalcTextSizeA(small_size, FLT_MAX, 0, timing.c_str()).x;
        const float worst_w = worst.empty() ? 0.f
            : small_font->CalcTextSizeA(small_size, FLT_MAX, 0, worst.c_str()).x;
        const float pad = 8.f * stat;
        const float line = small_size * 1.35f;
        const float headline_h = size * 1.2f;
        const float x = (minimap_ ? 12.f : 16.f) * scale;
        const float y = (minimap_ ? 384.f : 64.f) * scale;
        const float width = std::max({headline_w, timing_w, worst_w}) + pad * 2.f;
        const float height = pad * 2.f + headline_h + line +
            (worst.empty() ? 0.f : line);
        draw->AddRectFilled({x, y}, {x + width, y + height}, IM_COL32(7, 21, 29, 232));
        draw->AddRect({x, y}, {x + width, y + height}, IM_COL32(50, 96, 107, 255));
        const ImU32 meter_text = IM_COL32(197, 231, 237, 255);
        draw->AddText(font, size, {x + pad, y + pad}, meter_text, headline.c_str());
        draw->AddText(small_font, small_size, {x + pad, y + pad + headline_h}, meter_text,
                      timing.c_str());
        if (!worst.empty()) {
            draw->AddText(small_font, small_size, {x + pad, y + pad + headline_h + line},
                          meter_text, worst.c_str());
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
