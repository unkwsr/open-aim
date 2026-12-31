#include "overlay.hpp"
#include "font_sizes.hpp"

#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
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

Overlay::Overlay(const av::D3D11Renderer& renderer, unsigned history_size,
                 const std::filesystem::path& root)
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
    }
    // val-fps-counter-v1: PlayerFacingPerfTextStyle: DINNext Regular, numbers Bold; sizes 10 and 8.
    const auto layers = av::FileLayers::upward(root);
    const auto add_stat_font = [&](const char* rel, std::vector<std::byte>& bytes, std::vector<ImFont*>& out) {
        const auto file = layers.resolve(rel);
        if (!file) return;
        bytes = av::assets::read_asset_bytes(*file);
        static constexpr ImWchar ranges[]{0x0020, 0x007E, 0};
        for (const float height : {720.f, 768.f, 900.f, 960.f, 1024.f, 1080.f, 1200.f, 1440.f, 1600.f, 2160.f}) {
            for (const float pt : {10.f, 8.f}) {
                ImFontConfig config;
                config.FontDataOwnedByAtlas = false;
                config.OversampleH = config.OversampleV = 1;
                config.PixelSnapH = false;
#ifdef IMGUI_ENABLE_FREETYPE
                config.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
#endif
                if (auto* baked = io.Fonts->AddFontFromMemoryTTF(bytes.data(), static_cast<int>(bytes.size()),
                                                                 pt * 96.f / 72.f * height / 1080.f, &config, ranges))
                    out.push_back(baked);
            }
        }
    };
    add_stat_font("ui/hud/val/DINNext_Regular.ttf", stat_regular_bytes_, stat_regular_);
    add_stat_font("ui/hud/val/DINNext_Bold.ttf", stat_bold_bytes_, stat_bold_);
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
                   int frame_meter, float minimap_bottom, const OverlayShotErrors& errors)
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
        meter_.reset();
        meter_age_ms_ = 0;
        tick_.restart();
    }
    minimap_bottom_ = minimap_bottom;
    if (frame_meter_mode_ == 2) {
        if (std::isfinite(frame_ms) && frame_ms > 0) {
            metrics_clock_ms_ += frame_ms;
            metrics_.frame(metrics_clock_ms_);
            // Sorting five seconds of frames is not free: 4 times a second, like the web's timer.
            meter_age_ms_ += frame_ms;
            if (meter_age_ms_ >= 250.0) {
                meter_age_ms_ = 0;
                meter_ = metrics_.snapshot(metrics_clock_ms_);
            }
        }
    } else if (frame_meter_mode_ != 0) {
        tick_.frame(frame_ms);
    }
    const auto& meter = meter_;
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
    auto* font = fps_font_ ? fps_font_ : ImGui::GetFont();
    auto* draw = ImGui::GetForegroundDrawList();
    if (damage_angle) {
        const ImVec2 center{io.DisplaySize.x * .5f, io.DisplaySize.y * .5f};
        constexpr float half_arc = .48f;
        const float angle = -*damage_angle - 1.5707963f;
        draw->PathArcTo(center, 91.f * scale, angle - half_arc, angle + half_arc, 16);
        draw->PathStroke(IM_COL32(255, 67, 70, 235), 0, 4.f * scale);
    }
    // val-fps-counter-v1: "{Text}: <RichText.Primary>{Metric1}</>" of PlayerFacingPerfStrings.
    // Colours of PlayerFacingPerfTextStyle, linear to sRGB: (.8125 x3) and (.239583, .856661, 1).
    // No shadow and no outline (both alpha 0 / size 0 there).
    constexpr ImU32 stat_grey = IM_COL32(233, 233, 233, 255);
    constexpr ImU32 stat_blue = IM_COL32(134, 238, 255, 255);
    constexpr ImU32 stat_back = IM_COL32(255, 255, 255, 51); // white, .201
    struct StatFont { ImFont* face; float px; };
    const auto stat_font = [&](const std::vector<ImFont*>& faces, float px) {
        ImFont* best = nullptr;
        for (auto* face : faces)
            if (!best || std::abs(face->FontSize - px) < std::abs(best->FontSize - px)) best = face;
        if (!best) best = pick_font(font, px);
        return StatFont{best, std::abs(best->FontSize - px) < .05f ? best->FontSize : px};
    };
    const auto width_of = [](const StatFont& f, const std::string& s) {
        return f.face->CalcTextSizeA(f.px, FLT_MAX, 0, s.c_str()).x;
    };
    // Draws in a text line whose top is at.y, on Unreal's baseline.
    const auto stat_text = [&](const StatFont& f, ImVec2 at, ImU32 color, const std::string& s) {
        const float baseline = std::round(at.y + f.px * (din_line - din_descent));
        const float ascent = std::round(f.face->Ascent * f.px / f.face->FontSize);
        draw->AddText(f.face, f.px, {std::round(at.x), baseline - ascent}, color, s.c_str());
    };
    const auto label_font = stat_font(stat_regular_, stat_text_px * scale);
    const auto value_font = stat_font(stat_bold_, stat_text_px * scale);
    const bool show_text = frame_meter_mode_ == 1 || frame_meter_mode_ == 4;
    const bool show_graph = frame_meter_mode_ == 3 || frame_meter_mode_ == 4;
    const std::string fps_text = tick_.size()
        ? std::format("{}", static_cast<long long>(std::llround(tick_.value(0)))) : "--";
    const ShotErrorGraph* shots = errors.shots;
    const bool show_error_text = shots && errors.text;
    const bool show_error_graph = shots && errors.graph;
    // Degrees. The number format is in VALORANT's program: two decimals is a guess.
    const auto degrees = [](double value) { return value < 9.995 ? std::format("{:.2f}", value) : std::format("{:.1f}", value); };
    if (show_text || show_error_text || network.show_rtt || network.show_packet_loss || !network.room_code.empty()) {
        const auto measure = [&](const std::string& label, const std::string& value) {
            const float label_width = width_of(label_font, label);
            return std::pair{label_width, label_width + width_of(value_font, value)};
        };
        const std::string rtt_text = network.rtt_ms ? std::format("{:.0f} ms", *network.rtt_ms) : "--";
        const std::string loss_text = network.packet_loss_percent
            ? std::format("{:.1f}%", *network.packet_loss_percent) : "--";
        const auto fps_w = measure("Client FPS: ", fps_text);
        const auto rtt_w = measure("Network RTT: ", rtt_text);
        const auto loss_w = measure("Packet Loss: ", loss_text);
        // CurrentTickMaximum: the whole error of the last shot.
        const std::string error_text = show_error_text && shots->count
            ? degrees(shot_error_total(shots->at(shots->count - 1))) : "--";
        const auto error_w = measure("Shooting Error: ", error_text);
        const auto room_w = !network.room_code.empty()
            ? measure("Room: ", network.room_code) : std::pair{0.f, 0.f};
        const auto row = overlay_row_layout(
            {fps_w.second, rtt_w.second, loss_w.second, error_w.second},
            network.show_rtt, network.show_packet_loss, room_w.second, io.DisplaySize.x, scale, show_text,
            show_error_text);
        const auto draw_box = [&](const OverlayBox& box, float label_width,
                                  const char* label, const std::string& value) {
            draw->AddRectFilled({std::round(box.x0), std::round(box.y0)},
                                {std::round(box.x1), std::round(box.y1)}, stat_back);
            const float x = box.x0 + stat_pad * scale;
            stat_text(label_font, {x, box.y0}, stat_grey, label);
            stat_text(value_font, {x + label_width, box.y0}, stat_blue, value);
        };
        if (show_text) draw_box(row.fps, fps_w.first, "Client FPS: ", fps_text);
        if (row.rtt) draw_box(*row.rtt, rtt_w.first, "Network RTT: ", rtt_text);
        if (row.loss) draw_box(*row.loss, loss_w.first, "Packet Loss: ", loss_text);
        if (row.error) draw_box(*row.error, error_w.first, "Shooting Error: ", error_text);
        if (row.room) draw_box(*row.room, room_w.first, "Room: ", network.room_code);
    }
    // PlayerFacingPerfGraphWrapper: title in Bold 10, axis numbers in Regular 8, white frame
    // (BackgroundColor 1,1,1). How the parts sit comes from Riot's preview picture: the axis top
    // and 0 as two lines in the frame's corner, the values right of it. Upright and level bars only.
    const auto axis_font = stat_font(stat_regular_, 8.f * 96.f / 72.f * scale);
    const float line = std::max(1.f, std::round(scale));
    const float text_line = axis_font.px * din_line;
    struct Frame { float x0, y0, x1, y1, right; };
    const auto draw_frame = [&](bool left_box, const char* title, const std::string& top) {
        const auto place = overlay_graph_layout(io.DisplaySize.x, io.DisplaySize.y, scale, left_box);
        const Frame f{std::round(place.frame.x0), std::round(place.frame.y0),
                      std::round(place.frame.x1), std::round(place.frame.y1), place.slot.x1};
        stat_text(value_font, {place.slot.x0, place.slot.y0}, stat_grey, title);
        draw->AddRectFilled({f.x0, f.y0}, {f.x1, f.y0 + line}, IM_COL32_WHITE);
        draw->AddRectFilled({f.x0, f.y1 - line}, {f.x1, f.y1}, IM_COL32_WHITE);
        draw->AddRectFilled({f.x0, f.y0 + line}, {f.x0 + line, f.y1 - line}, IM_COL32_WHITE);
        draw->AddRectFilled({f.x1 - line, f.y0 + line}, {f.x1, f.y1 - line}, IM_COL32_WHITE);
        if (!top.empty()) {
            stat_text(axis_font, {f.x0 + 2.f * scale, f.y0}, IM_COL32_WHITE, top);
            stat_text(axis_font, {f.x0 + 2.f * scale, f.y0 + text_line}, IM_COL32_WHITE, "0");
        }
        return f;
    };
    // EGraphMetricTextPlacement Top and Middle. Long numbers still end inside their box.
    const auto graph_value = [&](const Frame& f, float y, ImU32 color, const std::string& value) {
        const float x = std::min(f.x1 + 4.f * scale, f.right - width_of(axis_font, value) - 1.f);
        stat_text(axis_font, {x, y}, color, value);
    };
    if (show_graph) {
        // A stepped line with about 13.6 px per value, as in the preview picture.
        double highest = 0;
        const unsigned size = tick_.size();
        const float step = 13.6f * scale;
        const auto wide = overlay_graph_layout(io.DisplaySize.x, io.DisplaySize.y, scale).frame;
        const unsigned shown = std::min(size, static_cast<unsigned>(std::ceil((wide.x1 - wide.x0 - 2.f * line) / step)));
        for (unsigned i = 0; i < shown; ++i) highest = std::max(highest, tick_.value(i));
        const double top = overlay_graph_top(highest);
        const auto [x0, y0, x1, y1, box_right] = draw_frame(show_error_graph, "Client FPS",
            size ? std::format("{}", static_cast<long long>(std::llround(top))) : std::string{});
        if (size) {
            const float in_x0 = x0 + line, in_x1 = x1 - line;
            const auto level = [&](double value) {
                const float t = static_cast<float>(std::clamp(value / top, 0.0, 1.0));
                return std::round((y1 - 2.f * line) + (y0 + line - (y1 - 2.f * line)) * t);
            };
            float right = in_x1;
            for (unsigned i = 0; i < shown; ++i) {
                const float left = std::max(in_x0, std::round(in_x1 - step * static_cast<float>(i + 1)));
                const float y = level(tick_.value(i));
                draw->AddRectFilled({left, y}, {right, y + line}, stat_blue);
                if (i + 1 < shown) {
                    const float older = level(tick_.value(i + 1));
                    if (older != y)
                        draw->AddRectFilled({left, std::min(y, older)}, {left + line, std::max(y, older) + line}, stat_blue);
                }
                right = left;
            }
            graph_value({x0, y0, x1, y1, box_right}, (y0 + y1 - text_line) * .5f, stat_blue, fps_text);
        }
    }
    if (show_error_graph) {
        // val-shot-graph-v1: FiringandMovementShotError: DisplayType Bar, XAxisZoom 3, blue
        // CurrentTickMinimum (movement) with its number in the middle, orange CurrentTickMaximum
        // (.869792, .528278, .019809 linear) with its number on top; tooltip: "Movement (blue) and
        // Firing (orange) error for each shot". Read as: blue from 0 to the movement error, orange
        // from there to the whole error. The 1 px gap between bars is a guess.
        constexpr ImU32 stat_orange = IM_COL32(240, 192, 38, 255);
        const float slot = 3.f * scale;
        const auto wide = overlay_graph_layout(io.DisplaySize.x, io.DisplaySize.y, scale).frame;
        const auto shown = std::min(shots->count,
            static_cast<std::size_t>((std::round(wide.x1) - std::round(wide.x0) - 2.f * line) / slot + .01f));
        double highest = 0;
        for (std::size_t age = 0; age < shown; ++age)
            highest = std::max(highest, shot_error_total(shots->at(shots->count - 1 - age)));
        const double top = overlay_shot_graph_top(highest);
        const auto f = draw_frame(false, "Shooting Error", degrees(top));
        const float base = f.y1 - line, area = base - (f.y0 + line);
        for (std::size_t age = 0; age < shown; ++age) {
            const auto& shot = shots->at(shots->count - 1 - age);
            const float left = std::round(f.x1 - line - slot * static_cast<float>(age + 1));
            const float right = std::round(f.x1 - line - slot * static_cast<float>(age)) - line;
            const auto height = [&](double value) {
                return value <= 0 ? 0.f : std::clamp(std::round(static_cast<float>(value / top) * area), 1.f, area);
            };
            const float whole = height(shot_error_total(shot));
            const float moving = shot.movement > .01 ? std::min(height(shot.movement), whole) : 0.f; // .01: rounding noise
            if (moving > 0) draw->AddRectFilled({left, base - moving}, {right, base}, stat_blue);
            if (whole > moving) draw->AddRectFilled({left, base - whole}, {right, base - moving}, stat_orange);
        }
        if (shots->count) {
            const auto& last = shots->at(shots->count - 1);
            graph_value(f, f.y0, stat_orange, degrees(shot_error_total(last)));
            graph_value(f, (f.y0 + f.y1 - text_line) * .5f, stat_blue, degrees(last.movement));
        }
    }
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
        const std::string timing = !meter || !meter->ready
            ? std::string{"Measuring\xE2\x80\xA6"}
            : meter->low_ready
                ? std::format("{:.2f} ms \xC2\xB7 1% low {}", meter->frame_ms,
                              static_cast<long long>(std::llround(meter->one_percent_low)))
                : std::format("{:.2f} ms \xC2\xB7 1% low measuring\xE2\x80\xA6", meter->frame_ms);
        const std::string worst = meter && meter->ready
            ? std::format("Worst {:.2f} ms \xC2\xB7 last 5 s", meter->worst_ms) : std::string{};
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
