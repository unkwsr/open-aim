#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ability_screen_fx.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>

// screen-fx-v1 (brief 7). Exact web values, each with its file:line. The web draws these with a
// 2D canvas ('lighter') or a full-screen premultiplied shader; ImGui draw lists only have
// SrcAlpha/OneMinusSrcAlpha, so the additive parts are approximated (see team/freebuff-screen-fx-notes.md).

namespace aimval {
namespace {

// dash-screen-rays.mjs:16-21
constexpr float kDashLife = .6f;
constexpr float kFlashLife = .35f;
constexpr int kStreaks = 70;
constexpr float kRayRgb[3] = {200.f / 255.f, 225.f / 255.f, 245.f / 255.f};
constexpr float kArcRgb[3] = {214.f / 255.f, 236.f / 255.f, 1.f};

[[nodiscard]] ImU32 rgba(float r, float g, float b, float a)
{
    const auto c = [](float v) {
        return static_cast<int>(std::clamp(v, 0.f, 1.f) * 255.f + .5f);
    };
    return IM_COL32(c(r), c(g), c(b), c(std::clamp(a, 0.f, 1.f)));
}

[[nodiscard]] float smoothstep(float e0, float e1, float x)
{
    const float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

// One ellipse outline (polyline, so it works with any ImGui version).
void stroke_ellipse(ImDrawList* dl, ImVec2 centre, float rx, float ry, ImU32 col, float thickness,
                    int segments = 72)
{
    if (rx <= 0.f || ry <= 0.f || ((col >> IM_COL32_A_SHIFT) & 0xFF) == 0) {
        return;
    }
    std::array<ImVec2, 96> points{};
    const int n = std::clamp(segments, 8, static_cast<int>(points.size()));
    for (int i = 0; i < n; ++i) {
        const float a = static_cast<float>(i) / static_cast<float>(n) *
                        std::numbers::pi_v<float> * 2.f;
        points[static_cast<std::size_t>(i)] =
            {centre.x + std::cos(a) * rx, centre.y + std::sin(a) * ry};
    }
    dl->AddPolyline(points.data(), n, col, ImDrawFlags_Closed, thickness);
}

// ---------------------------------------------------------------------------------------------
// Jett Tailwind: dash rays (dash-screen-rays.mjs:1-29).
// ---------------------------------------------------------------------------------------------
struct DashPattern {
    float period{};
    float width{};
    float ax{};
    float ay{};
    float extra{};
};

[[nodiscard]] std::array<DashPattern, kStreaks> make_dash_pattern(bool sideways)
{
    std::uint32_t seed = 11; // dash-screen-rays.mjs:4
    const auto random = [&seed] {
        seed = static_cast<std::uint32_t>((static_cast<std::uint64_t>(seed) * 16807ull) %
                                          2147483647ull);
        return static_cast<double>(seed) / 2147483647.0;
    };
    std::array<DashPattern, kStreaks> data{};
    for (int i = 0; i < kStreaks; ++i) {
        auto& d = data[static_cast<std::size_t>(i)];
        // Same random-call order as the web file, or the seeded pattern differs.
        d.period = static_cast<float>(.3 + random() * .4);
        const double angle = random() * std::numbers::pi * 2.0;
        d.width = static_cast<float>(1.0 + random() * 2.5);
        if (sideways) {
            d.ax = static_cast<float>(60.0 + random() * 780.0);
            d.ay = static_cast<float>(180.0 + random() * 260.0);
        } else {
            d.ax = static_cast<float>(std::cos(angle));
            d.ay = static_cast<float>(std::sin(angle));
            d.extra = static_cast<float>(.6 + random());
        }
    }
    return data;
}

void draw_dash_rays(ImDrawList* dl, float w, float h, const AbilityScreenFxInput& in)
{
    const float age = in.jett_phase_seconds;
    if (in.jett_phase != 3 || age < 0.f || age >= kDashLife) {
        return;
    }
    const float scale = h / 900.f; // dash-screen-rays.mjs:15 (oi=900)
    const float cx = w * .5f, cy = h * .5f;

    // OkAdunfX.js:842 C41138: the dash becomes a screen-space cardinal.
    const float n = -in.jett_dir_x * std::sin(in.jett_yaw) - in.jett_dir_z * std::cos(in.jett_yaw);
    const float s = in.jett_dir_x * std::cos(in.jett_yaw) - in.jett_dir_z * std::sin(in.jett_yaw);
    int dir = 0; // 0 N, 1 S, 2 E, 3 W
    if (std::abs(n) >= std::abs(s)) {
        dir = n >= 0.f ? 0 : 1;
    } else {
        dir = s >= 0.f ? 2 : 3;
    }
    const bool forward = dir == 0;
    const bool axial = dir == 0 || dir == 1;

    // Flash: radial gradient, alpha 0 at 100*scale to .42*flash at the corners (:17).
    const float flash = std::max(0.f, 1.f - age / kFlashLife);
    if (flash > 0.f) {
        const float inner = 100.f * scale;
        const float outer = std::hypot(cx, cy);
        constexpr int rings = 36;
        for (int i = 0; i < rings; ++i) {
            const float t0 = static_cast<float>(i) / rings;
            const float t1 = static_cast<float>(i + 1) / rings;
            const float r = inner + (outer - inner) * t0;
            const float thickness = (outer - inner) * (t1 - t0) + 1.f;
            stroke_ellipse(dl, {cx, cy}, r, r, rgba(kRayRgb[0], kRayRgb[1], kRayRgb[2],
                                                     .42f * flash * t0),
                           thickness, 96);
        }
    }

    const float fade = 1.f - age / kDashLife;
    static const std::array<DashPattern, kStreaks> longitudinal = make_dash_pattern(false);
    static const std::array<DashPattern, kStreaks> lateral = make_dash_pattern(true);
    const auto& data = axial ? longitudinal : lateral;
    for (int i = 0; i < kStreaks; ++i) {
        const auto& d = data[static_cast<std::size_t>(i)];
        if (d.period <= 0.f) {
            continue;
        }
        const float phase = std::fmod(age / d.period, 1.f);
        const ImU32 col = rgba(kRayRgb[0], kRayRgb[1], kRayRgb[2], .55f * fade * (1.f - phase));
        const float thickness = d.width * scale;
        if (axial) {
            const float radius = (forward ? 180.f + phase * 700.f : 900.f - phase * 700.f) * scale;
            const float end = radius + (forward ? 160.f : -160.f) * d.extra * scale;
            dl->AddLine({cx + d.ax * radius, cy + d.ay * radius * .62f},
                        {cx + d.ax * end, cy + d.ay * end * .62f}, col, thickness);
        } else {
            const float y = d.ax * scale + (h - 900.f * scale) * .5f;
            const float sign = dir == 2 ? -1.f : 1.f;
            const float x = cx - sign * (w * .5f + 100.f * scale) +
                            sign * phase * (w + 200.f * scale);
            const float length = d.ay * scale;
            dl->AddLine({x, y}, {x - sign * length, y}, col, thickness);
        }
    }
}

// Hand arcs while the dash is priming/primed (spec 1.2, OkAdunfX.js:541 C16214).
void draw_hand_arcs(ImDrawList* dl, float w, float h, const AbilityScreenFxInput& in)
{
    if (in.jett_phase != 1 && in.jett_phase != 2) {
        return;
    }
    const float scale = h / 900.f;
    // Web: v = min(1,(elapsedTicks+1)/primingTicks) while priming, else .75 + .25*sin(t*5).
    // Tailwind priming is 1 s in the web rules (spec 1.2).
    const float v = in.jett_phase == 1
        ? std::min(1.f, (in.jett_phase_seconds + .008f) / 1.f)
        : .75f + .25f * std::sin(in.time * 5.f);
    if (v <= 0.f) {
        return;
    }
    const float pulse = .5f + .5f * std::sin(in.time * 6.f); // [guess]: web pulse phase not read
    // Web takes the hand NDC from the viewmodel; native has no hand-NDC accessor, so the arcs sit
    // at the lower left and lower right corners (NDC -.34/-.62 and .34/-.62). [guess]
    const std::array<ImVec2, 2> hands{ImVec2{w * (0.5f - .34f * 0.5f), h * (0.5f + .62f * 0.5f)},
                                      ImVec2{w * (0.5f + .34f * 0.5f), h * (0.5f + .62f * 0.5f)}};
    const float rot = -.5f;
    const float cr = std::cos(rot), sr = std::sin(rot);
    for (const ImVec2 hand : hands) {
        for (int m = 0; m < 4; ++m) {
            const float radius = (34.f + static_cast<float>(m) * 13.f) * scale;
            const float b = pulse * (3.2f + static_cast<float>(m) * .6f) +
                            static_cast<float>(m) * 1.7f;
            const ImU32 col = rgba(kArcRgb[0], kArcRgb[1], kArcRgb[2],
                                   (.55f - static_cast<float>(m) * .1f) * v);
            const float thickness = (3.2f - static_cast<float>(m) * .5f) * scale;
            std::array<ImVec2, 17> points{};
            for (int k = 0; k <= 16; ++k) {
                const float a = b + 2.4f * (static_cast<float>(k) / 16.f);
                const float x = std::cos(a) * radius;
                const float y = std::sin(a) * radius * .55f; // .55 squash
                points[static_cast<std::size_t>(k)] = {hand.x + x * cr - y * sr,
                                                       hand.y + x * sr + y * cr};
            }
            dl->AddPolyline(points.data(), 16, col, ImDrawFlags_None, thickness);
        }
    }
}

// Reyna Dismiss / Devour screen tint is drawn in AgentWorldFx with the premultiplied noise shader.

// Iso shield screen edge is drawn in AgentWorldFx with the premultiplied hex shader.

} // namespace

void draw_ability_screen_fx(ImDrawList* dl, float width, float height,
                            const AbilityScreenFxInput& in)
{
    if (!dl || !in.enabled || width < 1.f || height < 1.f) {
        return;
    }
    draw_dash_rays(dl, width, height, in);
    draw_hand_arcs(dl, width, height, in);
}

} // namespace aimval
