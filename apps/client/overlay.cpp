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
                   const OverlayNetworkStats& network, std::optional<float> damage_angle)
{
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(context_);
    if (next_ == 0) {
        pc_ms_ = latency.stats().pc_ms;
    }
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
    const float size = 24.f * scale;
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
        draw->AddText(font, size, {at.x + scale, at.y + scale}, IM_COL32(0, 0, 0, 180), value);
        draw->AddText(font, size, at, color, value);
    };
    const auto measure = [&](const char* label, const std::string& number) {
        const float label_width = font->CalcTextSizeA(size, FLT_MAX, 0, label).x;
        const float total_width = label_width +
            font->CalcTextSizeA(size, FLT_MAX, 0, number.c_str()).x;
        return std::pair{label_width, total_width};
    };
    const std::string fps_text = std::format("{}", fps_.update(frame_ms));
    const std::string rtt_text = network.rtt_ms ? std::format("{:.0f} ms", *network.rtt_ms) : "--";
    const std::string loss_text = network.packet_loss_percent
        ? std::format("{:.1f}%", *network.packet_loss_percent) : "--";
    const auto fps_w = measure("Client FPS: ", fps_text);
    const auto rtt_w = network.show_rtt ? measure("Network RTT: ", rtt_text) : std::pair{0.f, 0.f};
    const auto loss_w = network.show_packet_loss ? measure("Packet loss: ", loss_text)
                                                 : std::pair{0.f, 0.f};
    const auto room_w = !network.room_code.empty()
        ? measure("Room: ", network.room_code) : std::pair{0.f, 0.f};
    const auto row = overlay_row_layout(
        {fps_w.second, rtt_w.second, loss_w.second},
        network.show_rtt, network.show_packet_loss, room_w.second, io.DisplaySize.x, scale);
    const auto draw_box = [&](const OverlayBox& box, float label_width,
                              const char* label, const std::string& number) {
        draw->AddRectFilled({box.x0, box.y0}, {box.x1, box.y1}, IM_COL32(15, 18, 18, 120));
        const ImVec2 pos(box.x0 + 4.f * scale, box.y0 + 3.f * scale);
        text(pos, IM_COL32(255, 255, 255, 255), label);
        text({pos.x + label_width, pos.y}, IM_COL32(114, 242, 235, 255), number.c_str());
    };
    draw_box(row.fps, fps_w.first, "Client FPS: ", fps_text);
    if (row.rtt) draw_box(*row.rtt, rtt_w.first, "Network RTT: ", rtt_text);
    if (row.loss) draw_box(*row.loss, loss_w.first, "Packet loss: ", loss_text);
    if (row.room) draw_box(*row.room, room_w.first, "Room: ", network.room_code);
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
