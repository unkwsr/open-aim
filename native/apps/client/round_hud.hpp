#pragma once
// round-hud-v2 (21 Dec 2026): the HUD of a round, after VALORANT's: a timer plate in a thin cradle at the top, health,
// abilities and ammo on one line at the bottom, white weapon shapes on the right. ImDrawList only, no D3D.
// Numbers are 1080p px, measured from a VALORANT recording; `s` scales them. A text size is ImGui's, the full line
// height: 18 here is 15 px in CSS. Nothing here moves by itself.

#include "hud_hints.hpp"
#include "hud_text.hpp"
#include "ingame_hud_data.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

namespace aimval::round_hud {

// VALORANT's HUD follows the height; on 4:3 and narrower the width holds it back, so the bottom line keeps clear
// of the hint on the left and the weapons on the right.
[[nodiscard]] inline float hud_scale(float W, float H)
{
    return std::clamp(std::min(H / 1080.f, W / 1600.f), .6f, 2.4f);
}

namespace detail {

inline ImU32 paper(float a) { return web_rgba(244, 242, 238, a); }
inline ImU32 plate(float a) { return web_rgba(15, 25, 35, a); }
inline ImU32 red(float a) { return web_rgba(255, 92, 102, a); }
inline ImU32 mint(float a) { return web_rgba(102, 226, 190, a); }

// A thin light line with a dark twin under it, so it reads on sky and on shadow.
inline void wire(ImDrawList& dl, std::span<const ImVec2> pts, float s, float alpha = .7f)
{
    const float w = std::max(1.f, 1.6f * s);
    dl.AddPolyline(pts.data(), static_cast<int>(pts.size()), web_rgba(0, 0, 0, alpha * .3f), 0, w + 2.f);
    dl.AddPolyline(pts.data(), static_cast<int>(pts.size()), paper(alpha), 0, w);
}

// Text by its baseline, with a soft dark twin.
inline void on_base(const WebText& t, float px, float x, float base, ImU32 color, std::string_view str, bool bold = false,
                    float shadow = .6f)
{
    const float share = static_cast<float>((color >> IM_COL32_A_SHIFT) & 255) / 255.f;
    t.draw(px, {x, base - t.ascent(px)}, color, str, 0.f, bold, static_cast<int>(shadow * share * 255.f));
}

inline void centred(const WebText& t, float px, float cx, float base, ImU32 color, std::string_view str, bool bold = false)
{
    on_base(t, px, cx - t.width(px, str, 0.f, bold) * .5f, base, color, str, bold);
}

inline void diamond(ImDrawList& dl, ImVec2 c, float r, ImU32 color)
{
    dl.AddQuadFilled({c.x, c.y - r}, {c.x + r, c.y}, {c.x, c.y + r}, {c.x - r, c.y}, color);
}

} // namespace detail

// --- Top: score | time | hit rate (or coverage | time | smoothness) -----------------------------------------------
inline void draw_top(ImDrawList& dl, const HudFonts& fonts, const IngameHudData& data, float cx, float s)
{
    using namespace detail;
    if (!data.web_chips) return;
    const auto& ch = *data.web_chips;
    const WebText body{&dl, fonts.body}, num{&dl, fonts.number};
    const auto X = [&](float x) { return std::round(cx + x * s); };
    const auto Y = [&](float y) { return std::round(y * s); };

    const auto side = [&](float dir, std::string_view label, const std::string& value) {
        // The plate's inner end runs along the cradle; its outer end fades into the picture.
        const float value_w = num.width(30.f * s, value) / s, label_w = body.width(18.f * s, label) / s;
        const float solid = std::max(290.f, 152.f + value_w + 10.f + label_w + 8.f);
        const auto x = [&](float v) { return X(dir * v); };
        const ImU32 full = plate(.72f), none = plate(0.f);
        const float x0 = std::min(x(solid), x(solid + 70)), x1 = std::max(x(solid), x(solid + 70));
        // Cut where the fade starts, so the two pieces meet without a seam.
        dl.PushClipRect({dir < 0 ? x1 : 0.f, 0.f}, {dir < 0 ? cx : x0, Y(80)}, true);
        const ImVec2 q[4]{{x(solid + 20), Y(24)}, {x(147), Y(24)}, {x(101), Y(70)}, {x(solid + 20), Y(70)}};
        if (dir < 0) dl.AddQuadFilled(q[0], q[1], q[2], q[3], full);
        else dl.AddQuadFilled(q[3], q[2], q[1], q[0], full); // clockwise, or the smoothed edge lands inside
        dl.PopClipRect();
        const ImU32 l = dir < 0 ? none : full, r = dir < 0 ? full : none;
        dl.AddRectFilledMultiColor({x0, Y(24)}, {x1, Y(70)}, l, r, r, l);
        const float base = Y(57);
        if (dir < 0) {
            on_base(num, 30.f * s, X(-152 - value_w), base, paper(1.f), value);
            on_base(body, 18.f * s, X(-152 - value_w - 10 - label_w), base, paper(.86f), label);
        } else {
            on_base(num, 30.f * s, X(152), base, paper(1.f), value);
            on_base(body, 18.f * s, X(152 + value_w + 10), base, paper(.86f), label);
        }
    };
    if (ch.tracking) {
        side(-1.f, "Coverage", std::format("{}%", ch.coverage));
        side(1.f, "Smoothness", std::format("{}%", ch.smoothness));
    } else {
        side(-1.f, "Score", std::format("{}", ch.score));
        side(1.f, "Hit rate", ch.shots > 0
            ? std::format("{}%", static_cast<int>(std::lround(100.0 * double(ch.hits) / double(ch.shots))))
            : std::string("\xe2\x80\x94"));
    }

    // Timer plate and the cradle around it.
    const std::array<ImVec2, 6> hex{{{X(-92), Y(47)}, {X(-69), Y(22)}, {X(69), Y(22)}, {X(92), Y(47)}, {X(69), Y(72)}, {X(-69), Y(72)}}};
    dl.AddConvexPolyFilled(hex.data(), 6, plate(.80f));
    for (const float d : {-1.f, 1.f}) {
        const std::array<ImVec2, 4> arm{{{X(d * 360), Y(16)}, {X(d * 139), Y(16)}, {X(d * 75), Y(80)}, {X(d * 17), Y(80)}}};
        wire(dl, arm, s, .62f);
    }
    const std::array<ImVec2, 5> kite{{{X(-17), Y(80)}, {X(-9), Y(80)}, {X(0), Y(89)}, {X(9), Y(80)}, {X(17), Y(80)}}};
    wire(dl, kite, s, .62f);
    const int secs = std::max(0, static_cast<int>(std::ceil(data.timer_seconds - 1e-6)));
    centred(num, 40.f * s, cx, Y(61), paper(1.f), std::format("{}:{:02d}", secs / 60, secs % 60));
}

// --- Under the plates: who is still standing -----------------------------------------------------------------------------
// face(agent) gives a picture. You on the left, the bots on the right, both counted outward from the timer.
template <class FaceOf>
void draw_sides(ImDrawList& dl, const HudFonts& fonts, const IngameHudData& data, const FaceOf& face, float cx, float s)
{
    using namespace detail;
    constexpr float tile_w = 42, tile_h = 32, lean = 9, pitch = 46, first = 118, top = 77;
    const auto side = [&](const SideFaces& f, float dir, ImU32 tone) {
        const float y0 = std::round(top * s), y1 = y0 + std::round(tile_h * s);
        const float bar = std::max(2.f, std::round(3.f * s));
        float at = first;
        for (const auto& one : f.shown) {
            const float a = std::round(cx + dir * at * s), b = std::round(cx + dir * (at + tile_w) * s);
            const float x0 = std::min(a, b), x1 = std::max(a, b), l = dir * lean * s; // leans like the timer's cradle
            const auto X = [&](float x, float y) { return x + l * (1.f - (y - y0) / (y1 - y0)); };
            dl.AddQuadFilled({X(x0, y0), y0}, {X(x1, y0), y0}, {x1, y1}, {x0, y1}, plate(one.alive ? .72f : .50f));
            const HudPicture p = face(one.agent);
            if (p.ok()) {
                // The face from just above the hairline; bots look toward the timer.
                const float w = x1 - x0, v0 = .10f, v1 = std::min(1.f, v0 + (y1 - y0) / (w * p.height / p.width));
                const ImU32 tint = one.alive ? IM_COL32_WHITE : IM_COL32(120, 126, 134, 120);
                const float u0 = dir > 0 ? 1.f : 0.f, u1 = 1.f - u0;
                dl.AddImageQuad(p.id, {X(x0, y0), y0}, {X(x1, y0), y0}, {x1, y1}, {x0, y1},
                                {u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}, tint);
            }
            if (one.alive) {
                dl.AddRectFilled({x0, y1 + 1.f}, {x1, y1 + 1.f + bar}, tone);
            } else { // fallen: a stroke through the tile and a hollow bar
                dl.AddLine({x0 + 4.f * s, y1 - 3.f * s}, {X(x1, y0) - 4.f * s, y0 + 3.f * s}, paper(.75f), std::max(1.f, 1.6f * s));
                dl.AddRectFilled({x0, y1 + 1.f}, {x1, y1 + 1.f + bar}, paper(.26f));
            }
            at += pitch;
        }
        if (f.more > 0) {
            const WebText body{&dl, fonts.body};
            const auto t = std::format("+{}", f.more);
            const float px = 19.f * s, x = cx + dir * (at + 8.f) * s;
            on_base(body, px, dir > 0 ? x : x - body.width(px, t, 0.f, true), y0 + 23.f * s, paper(1.f), t, true, .8f);
        }
    };
    side(data.my_side, -1.f, mint(1.f));
    side(data.their_side, 1.f, red(1.f));
}

// --- Under the timer: waves, or the Kill Contract duel ----------------------------------------------------------------
inline void draw_waves(ImDrawList& dl, const HudFonts& fonts, const WaveHudText& wt, bool done, bool gap, float cx, float s)
{
    using namespace detail;
    const WebText body{&dl, fonts.body}, num{&dl, fonts.number};
    const float label_px = 18.f * s, sub_px = 17.f * s;
    // Whole steps, so a ticking countdown does not make the plate shiver.
    const float content = std::max({body.width(label_px, wt.label, 0.f, true), body.width(sub_px, wt.sub), 110.f * s});
    const float half = std::ceil((content * .5f + 18.f * s) / (8.f * s)) * 8.f * s;
    const float top = std::round(100.f * s), h = (wt.sub.empty() ? 64.f : 86.f) * s;
    const ImU32 state = done ? mint(1.f) : gap ? paper(.6f) : red(1.f);
    const float x0 = std::round(cx - half), x1 = std::round(cx + half), cut = 10.f * s;
    const std::array<ImVec2, 6> shape{{{x0, top}, {x1, top}, {x1, top + h - cut}, {x1 - cut, top + h}, {x0 + cut, top + h}, {x0, top + h - cut}}};
    dl.AddConvexPolyFilled(shape.data(), 6, plate(.72f));
    dl.AddRectFilled({x0, top}, {x1, top + std::max(2.f, std::round(2.f * s))}, state);
    centred(body, label_px, cx, top + 22.f * s, gap ? paper(1.f) : paper(.86f), wt.label, true);
    centred(num, 32.f * s, cx, top + 52.f * s, done ? mint(1.f) : paper(1.f), wt.value);
    if (!wt.sub.empty()) centred(body, sub_px, cx, top + 74.f * s, paper(.86f), wt.sub);
}

inline void draw_iso_duel(ImDrawList& dl, const HudFonts& fonts, const IngameHudData::IsoDuelHud& d, float cx, float H, float s)
{
    using namespace detail;
    const WebText body{&dl, fonts.body}, num{&dl, fonts.number}, display{&dl, fonts.display};
    const float top = std::round(100.f * s);
    float y = top;
    if (!d.clock.empty()) {
        const float half = 74.f * s, h = 66.f * s;
        dl.AddRectFilled({cx - half, y}, {cx + half, y + h}, plate(.72f));
        dl.AddRectFilled({cx - half, y}, {cx + half, y + std::max(2.f, 2.f * s)}, web_rgba(150, 132, 255, 1.f));
        centred(body, 18.f * s, cx, y + 21.f * s, web_rgba(0xcf, 0xc4, 0xff, 1.f), d.label, true);
        centred(num, 36.f * s, cx, y + 54.f * s, paper(1.f), d.clock);
        y += h + 4.f * s;
    }
    const float px = 17.f * s, w = body.width(px, d.score, 0.f, true) * .5f + 14.f * s;
    dl.AddRectFilled({cx - w, y}, {cx + w, y + 26.f * s}, plate(.72f));
    centred(body, px, cx, y + 18.f * s, web_rgba(0xe6, 0xe0, 0xff, 1.f), d.score, true);
    if (!d.banner.empty()) {
        // VALORANT's round result: a band fading out to both sides, between two hairlines.
        const ImU32 color = d.banner == "win" ? web_rgba(0xa6, 0xff, 0xcf, 1.f)
                          : d.banner == "loss" ? web_rgba(0xff, 0x8a, 0x94, 1.f) : web_rgba(0xff, 0xd7, 0x7a, 1.f);
        const float t = std::round(H * .235f), h = 108.f * s, half = 250.f * s, line = std::max(1.f, 1.6f * s);
        const auto fade = [&](float y0, float y1, ImU32 c) {
            const ImU32 none = c & ~IM_COL32_A_MASK;
            dl.AddRectFilledMultiColor({cx - half, y0}, {cx, y1}, none, c, c, none);
            dl.AddRectFilledMultiColor({cx, y0}, {cx + half, y1}, c, none, none, c);
        };
        fade(t, t + h, plate(.80f));
        fade(t, t + line, color);
        fade(t + h - line, t + h, color);
        centred(display, 72.f * s, cx, t + 66.f * s, color, d.title);
        centred(body, 20.f * s, cx, t + 93.f * s, paper(1.f), d.sub, true);
    }
}

// --- Bottom line -------------------------------------------------------------------------------------------------------
// A soft floor shadow, so white numbers read on a white wall.
inline void draw_floor(ImDrawList& dl, float cx, float H, float s)
{
    using namespace detail;
    const float y0 = H - 140.f * s;
    const auto piece = [&](float xa, float xb, float la, float ra) {
        dl.AddRectFilledMultiColor({cx + xa * s, y0}, {cx + xb * s, H}, plate(0.f), plate(0.f), plate(ra), plate(la));
    };
    piece(-620, -420, 0.f, .74f);
    piece(-420, 420, .74f, .74f);
    piece(420, 620, .74f, 0.f);
}

// The rail under health (side -1) and ammo (side 1), rising to the abilities. fill = its bright part, 0..1.
inline void draw_rail(ImDrawList& dl, float cx, float H, float s, float side, float fill, ImU32 color)
{
    using namespace detail;
    const auto X = [&](float x) { return std::round(cx + side * x * s); };
    const float low = std::round(H - 26.f * s), high = std::round(H - 56.f * s);
    const std::array<ImVec2, 4> rail{{{X(462), low}, {X(268), low}, {X(238), high}, {X(214), high}}};
    wire(dl, rail, s, .45f);
    // Both fill left to right.
    const float a = std::min(X(462), X(268)), b = std::max(X(462), X(268)), half = std::max(1.f, 1.6f * s);
    dl.AddRectFilled({a, low - half}, {a + (b - a) * std::clamp(fill, 0.f, 1.f), low + half}, color);
}

inline void draw_vitals(ImDrawList& dl, const HudFonts& fonts, const IngameHudData& data, float cx, float H, float s)
{
    using namespace detail;
    if (!data.threat || !data.health) return;
    const WebText num{&dl, fonts.number};
    const int hp = std::max(0, *data.health), armor = std::max(0, data.armor.value_or(0));
    const bool warn = hp <= 30 || data.hit_flash;
    draw_rail(dl, cx, H, s, -1.f, static_cast<float>(hp) / 100.f, warn ? red(1.f) : paper(1.f));

    // Shield: filled as far as the armor lasts; its number sits inside.
    const float full = data.armor_type == IngameHudData::ArmorType::heavy ? 50.f : 25.f;
    const float left = std::clamp(static_cast<float>(armor) / full, 0.f, 1.f);
    const float sx = cx - 440.f * s, sy = H - 82.f * s, k = 1.36f * s;
    const auto shape = [&] {
        const auto P = [&](float x, float y) { return ImVec2{sx + x * k, sy + y * k}; };
        dl.PathLineTo(P(15, 1.5f));
        dl.PathLineTo(P(28, 6));
        dl.PathLineTo(P(28, 16));
        dl.PathBezierCubicCurveTo(P(28, 23.4f), P(22.6f, 29.2f), P(15, 32.5f));
        dl.PathBezierCubicCurveTo(P(7.4f, 29.2f), P(2, 23.4f), P(2, 16));
        dl.PathLineTo(P(2, 6));
    };
    shape();
    dl.PathFillConvex(plate(.55f));
    if (left > 0.f) {
        dl.PushClipRect({sx, sy + (1.5f + 31.f * (1.f - left)) * k}, {sx + 30.f * k, sy + 34.f * k}, true);
        shape();
        dl.PathFillConvex(paper(.30f));
        dl.PopClipRect();
    }
    shape();
    dl.PathStroke(paper(armor ? .92f : .42f), ImDrawFlags_Closed, 1.8f * s);
    centred(num, 20.f * s, sx + 15.f * k, sy + 21.5f * k, paper(armor ? 1.f : .6f), std::format("{}", armor));

    on_base(num, 62.f * s, cx - 384.f * s, H - 41.f * s, warn ? red(1.f) : paper(1.f), std::format("{}", hp));
}

inline void draw_ammo(ImDrawList& dl, const HudFonts& fonts, const IngameHudData& data, float cx, float H, float s)
{
    using namespace detail;
    if (data.is_melee) return;
    const WebText body{&dl, fonts.body}, num{&dl, fonts.number};
    const bool reloading = data.reload_progress >= 0.f;
    const int mag = std::max(0, data.magazine);
    const bool low = data.magazine_size > 0 && mag <= static_cast<int>(std::ceil(data.magazine_size * .25));
    // The rail is the magazine, and while reloading the reload.
    const float fill = reloading ? data.reload_progress
        : data.magazine_size > 0 ? static_cast<float>(mag) / static_cast<float>(data.magazine_size) : 1.f;
    draw_rail(dl, cx, H, s, 1.f, fill, reloading ? mint(1.f) : low ? red(1.f) : paper(1.f));

    const float a = reloading ? .5f : 1.f, base = H - 41.f * s;
    float x = cx + 288.f * s;
    const auto text = std::format("{}", mag);
    on_base(num, 62.f * s, x, base, low ? red(a) : paper(a), text);
    x += num.width(62.f * s, text) + 12.f * s;
    for (int i = 0; i < 3; ++i) {
        const float w = 4.f * s, h = 19.f * s, px = x + static_cast<float>(i) * 7.f * s, t = base - h;
        const ImVec2 round[5]{{px + w * .5f, t}, {px + w, t + h * .24f}, {px + w, base}, {px, base}, {px, t + h * .24f}};
        dl.AddConvexPolyFilled(round, 5, paper(.86f * a));
    }
    x += 30.f * s;
    on_base(num, 28.f * s, x, base, paper(.92f * a), std::format("{}", std::max(0, data.reserve)));
    if (reloading) on_base(body, 19.f * s, cx + 290.f * s, H - 92.f * s, paper(1.f), "Reloading", true, .8f);
}

// --- Abilities ---------------------------------------------------------------------------------------------------------
struct AbilityRow {
    int agent{-1};                      // index into IngameHud::ability_icons_
    std::array<int, 4> slots{-1, -1, -1, -1}; // C Q E X as 0..3
    int count{};
};

// Which slots each agent shows: Jett C Q E X, Neon E, Chamber Q X, Reyna Q E, Iso E, Raze Q X, Cypher C Q E, Hush C Q E X.
[[nodiscard]] constexpr AbilityRow ability_row(av::sim::AgentId agent)
{
    switch (agent) {
    case av::sim::AgentId::jett: return {0, {0, 1, 2, 3}, 4};
    case av::sim::AgentId::neon: return {1, {2, -1, -1, -1}, 1};
    case av::sim::AgentId::chamber: return {2, {1, 3, -1, -1}, 2};
    case av::sim::AgentId::reyna: return {3, {1, 2, -1, -1}, 2};
    case av::sim::AgentId::iso: return {4, {2, -1, -1, -1}, 1};
    case av::sim::AgentId::raze: return {5, {1, 3, -1, -1}, 2};
    case av::sim::AgentId::cypher: return {6, {0, 1, 2, -1}, 3};
    case av::sim::AgentId::hush: return {7, {0, 1, 2, 3}, 4};
    default: return {};
    }
}

// The pictures that exist only as line drawings (two of Jett's, Neon's bolt, Hush's own set) (32 px viewBox, stroke 2, round joins).
inline void draw_line_icon(ImDrawList& dl, int agent, int slot, ImVec2 at, float size, ImU32 color)
{
    const float k = size / 32.f, w = 2.f * k;
    const auto line = [&](std::initializer_list<ImVec2> pts, bool closed) {
        std::array<ImVec2, 6> v;
        int n = 0;
        for (const auto& p : pts) v[static_cast<std::size_t>(n++)] = {at.x + p.x * k, at.y + p.y * k};
        dl.AddPolyline(v.data(), n, color, closed ? ImDrawFlags_Closed : 0, w);
        for (int i = 0; i < n; ++i) dl.AddCircleFilled(v[static_cast<std::size_t>(i)], w * .5f, color, 8);
    };
    if (agent == 0 && slot == 1) { // Updraft
        line({{16, 27}, {16, 8}}, false);
        line({{8, 16}, {16, 8}, {24, 16}}, false);
        line({{5, 25}, {10, 20}}, false);
        line({{27, 25}, {22, 20}}, false);
    } else if (agent == 0 && slot == 3) { // Blade Storm
        line({{16, 3}, {19, 16}, {16, 22}, {13, 16}}, true);
        line({{5, 10}, {12, 19}, {12, 26}, {7, 21}}, true);
        line({{27, 10}, {20, 19}, {20, 26}, {25, 21}}, true);
        line({{12, 29}, {16, 26}, {20, 29}}, false);
    } else if (agent == 1) { // High Gear
        line({{18, 3}, {8, 18}, {15, 18}, {13, 29}, {24, 13}, {17, 13}}, true);
    } else if (agent == 7 && slot == 0) { // Flow: a long dash to an anchor
        line({{3, 16}, {19, 16}}, false);
        line({{13, 9}, {20, 16}, {13, 23}}, false);
        line({{6, 9}, {10, 9}}, false);
        line({{6, 23}, {10, 23}}, false);
        line({{26, 10}, {30, 16}, {26, 22}, {22, 16}}, true);
    } else if (agent == 7 && slot == 1) { // Flashbulb: a die that bursts
        line({{16, 9}, {23, 16}, {16, 23}, {9, 16}}, true);
        line({{16, 2}, {16, 5}}, false);
        line({{16, 27}, {16, 30}}, false);
        line({{2, 16}, {5, 16}}, false);
        line({{27, 16}, {30, 16}}, false);
        line({{6, 6}, {8, 8}}, false);
        line({{26, 6}, {24, 8}}, false);
        line({{6, 26}, {8, 24}}, false);
        line({{26, 26}, {24, 24}}, false);
    } else if (agent == 7 && slot == 2) { // Displacement: everything into the middle
        line({{16, 12}, {20, 16}, {16, 20}, {12, 16}}, true);
        line({{3, 3}, {9, 9}}, false);
        line({{9, 4}, {9, 9}, {4, 9}}, false);
        line({{29, 3}, {23, 9}}, false);
        line({{23, 4}, {23, 9}, {28, 9}}, false);
        line({{3, 29}, {9, 23}}, false);
        line({{9, 28}, {9, 23}, {4, 23}}, false);
        line({{29, 29}, {23, 23}}, false);
        line({{23, 28}, {23, 23}, {28, 23}}, false);
    } else if (agent == 7 && slot == 3) { // Suspension: a body held off the ground
        line({{16, 4}, {19, 7}, {16, 10}, {13, 7}}, true);
        line({{16, 13}, {16, 20}}, false);
        line({{10, 14}, {16, 13}, {22, 14}}, false);
        line({{13, 25}, {16, 20}, {19, 25}}, false);
        line({{5, 21}, {5, 11}}, false);
        line({{2, 14}, {5, 11}, {8, 14}}, false);
        line({{27, 21}, {27, 11}}, false);
        line({{24, 14}, {27, 11}, {30, 14}}, false);
        line({{8, 29}, {24, 29}}, false);
    }
}

// icons: the agent's four pictures, C Q E X; a missing one falls back to its line drawing.
inline void draw_abilities(ImDrawList& dl, const HudFonts& fonts, const IngameHudData& data,
                           const std::array<HudPicture, 4>& icons, float cx, float W, float H, float s)
{
    using namespace detail;
    const auto row = ability_row(data.agent);
    if (row.agent < 0) return;
    const WebText body{&dl, fonts.body}, num{&dl, fonts.number};
    constexpr float pitch = 104, bar_w = 74, icon = 48;
    static const std::array<ImU32, 8> tones{
        IM_COL32(0xd6, 0xec, 0xff, 255), IM_COL32(0xd6, 0xec, 0xff, 255), IM_COL32(0xff, 0xd9, 0x8a, 255),
        IM_COL32(0xf0, 0xc4, 0xff, 255), IM_COL32(0xd6, 0xc8, 0xff, 255), IM_COL32(0xff, 0x9c, 0x40, 255),
        IM_COL32(0x9f, 0xe6, 0xff, 255), IM_COL32(0xff, 0x9a, 0xd8, 255)};
    const ImU32 tone = tones[static_cast<std::size_t>(row.agent)];
    const auto toned = [&](float a) { return (tone & ~IM_COL32_A_MASK) | (static_cast<ImU32>(a * 255.f) << IM_COL32_A_SHIFT); };
    const float first = cx - static_cast<float>(row.count - 1) * pitch * s * .5f;
    const float bar_y = std::round(H - 45.f * s), bar_h = std::max(3.f, std::round(6.f * s));
    const float icon_y = H - 80.f * s;
    for (int c = 0; c < row.count; ++c) {
        const int i = row.slots[static_cast<std::size_t>(c)];
        const auto& ab = data.abilities[static_cast<std::size_t>(i)];
        const float x = std::round(first + static_cast<float>(c) * pitch * s), half = bar_w * .5f * s;
        const bool lit = ab.active || ab.primed;
        const bool empty = ab.locked || (!ab.available && ab.charges <= 0);
        const bool usable = ab.available || lit;
        if (c > 0) { // the thin link between two slots
            const float mid = x - pitch * s * .5f, y = std::round(H - 56.f * s);
            const std::array<ImVec2, 2> link{{{mid - 9.f * s, y}, {mid + 9.f * s, y}}};
            wire(dl, link, s, .45f);
        }
        if (lit) { // light rising from the charge bar
            dl.AddRectFilledMultiColor({x - half, H - 110.f * s}, {x + half, bar_y}, toned(0.f), toned(0.f), toned(.42f), toned(.42f));
        }
        const float size = icon * s;
        const ImVec2 at{std::round(x - size * .5f), std::round(icon_y - size * .5f)};
        const auto& p = icons[static_cast<std::size_t>(i)];
        const auto paint = [&](ImVec2 o, ImU32 col) {
            if (p.ok()) hud_shape::picture(dl, p, o, {o.x + size, o.y + size}, col);
            else draw_line_icon(dl, row.agent, i, o, size, col);
        };
        const float alpha = empty ? .38f : usable ? 1.f : .62f;
        paint({at.x, at.y + std::max(1.f, 1.5f * s)}, web_rgba(0, 0, 0, .5f * alpha));
        paint(at, paper(alpha));
        if (ab.progress >= 0.f) { // time left (High Gear, Tailwind), once round the picture
            const float r = 31.f * s, start = -1.5707963f;
            dl.PathArcTo({x, icon_y}, r, start, start + std::clamp(ab.progress, 0.f, 1.f) * 6.2831853f, 48);
            dl.PathStroke(ab.progress_warn ? IM_COL32(0xff, 0xb3, 0x5c, 255) : tone, 0, 3.f * s);
        }

        // Charges: one part each. Reyna's Dismiss has none of its own, so its bar says whether it can be used.
        const bool own_charges = !(row.agent == 3 && i == 2);
        const int count = own_charges ? std::clamp(ab.max_charges, 1, 8) : 1;
        const float gap = std::max(2.f, 3.f * s), slant = 5.f * s;
        const float part = (2 * half - gap * static_cast<float>(count - 1)) / static_cast<float>(count);
        for (int n = 0; n < count; ++n) {
            const bool on = !ab.locked && (own_charges ? n < ab.charges && !(row.agent == 1 && ab.primed) : usable);
            const float x0 = x - half + static_cast<float>(n) * (part + gap), x1 = x0 + part;
            const float l = n == 0 ? slant : 0.f, r = n == count - 1 ? slant : 0.f;
            dl.AddQuadFilled({x0, bar_y}, {x1, bar_y}, {x1 - r, bar_y + bar_h}, {x0 + l, bar_y + bar_h},
                             on ? (lit ? tone : mint(1.f)) : paper(.26f));
        }
        centred(body, 20.f * s, x, H - 16.f * s, paper(empty ? .72f : 1.f), ab.key, true);

        const float seconds = (row.agent == 3 && i == 2) ? data.reyna_dismiss_seconds
            : (row.agent == 5 && i == 3) ? data.raze_ult_seconds
            : (row.agent == 6 && i == 2) ? data.cypher_cam_cooldown
            : (row.agent == 7 && i == 3) ? data.hush_ult_seconds : 0.f;
        if (seconds > 0.f) {
            const auto t = std::format("{:.1f}", seconds);
            const float w = num.width(20.f * s, t) * .5f + 7.f * s, y = std::round(H - 131.f * s);
            dl.AddRectFilled({x - w, y}, {x + w, y + 22.f * s}, plate(.78f));
            centred(num, 20.f * s, x, y + 17.f * s, tone, t);
        }
    }
    if (row.agent == 3 && data.reyna_orbs > 0) {
        centred(body, 19.f * s, cx, H - 141.f * s, IM_COL32(0xec, 0xc4, 0xff, 255),
                std::format("{} soul orb{} \xc2\xb7 {:.1f} s", data.reyna_orbs, data.reyna_orbs == 1 ? "" : "s", data.reyna_soonest_orb), true);
    }
    if (row.agent == 6 && data.cypher_cam_possessed) {
        const ImU32 cyan = IM_COL32(92, 224, 255, 200);
        const float mx = W * .10f, my = H * .11f, arm = 36.f * s, w = 2.f * s;
        for (const float dx : {1.f, -1.f}) {
            for (const float dy : {1.f, -1.f}) {
                const ImVec2 at{dx > 0 ? mx : W - mx, dy > 0 ? my : H - my};
                dl.AddLine(at, {at.x + dx * arm, at.y}, cyan, w);
                dl.AddLine(at, {at.x, at.y + dy * arm}, cyan, w);
            }
        }
        centred(body, 18.f * s, cx, H - 146.f * s, cyan, data.cypher_dart_cooldown > 0.f
            ? std::format("SPYCAM  |  DART {:.1f}s  |  [E] EXIT", data.cypher_dart_cooldown)
            : std::string("SPYCAM  |  LMB DART READY  |  [E] EXIT"), true);
    }
    if (row.agent == 4 && data.iso_focus_seconds > 0.f) { // Double Tap: shield up violet, still charging mint
        const float bw = 250.f * s, bh = 8.f * s, y = std::round(H * .5f + 170.f * s), x = std::round(cx - bw * .5f);
        const float p = std::clamp(data.iso_focus_seconds / std::max(1.f, data.iso_focus_total), 0.f, 1.f);
        dl.AddRectFilled({x - 3.f * s, y - 3.f * s}, {x + bw + 3.f * s, y + 36.f * s}, plate(.62f));
        dl.AddRectFilled({x, y}, {x + bw, y + bh}, paper(.20f));
        dl.AddRectFilled({x, y}, {x + bw * p, y + bh}, data.iso_shield ? IM_COL32(0xc1, 0xba, 0xff, 255) : IM_COL32(0x22, 0xff, 0xc5, 255));
        centred(body, 18.f * s, cx, y + 30.f * s, paper(1.f), "Double Tap", true);
    }
}

// --- Weapons, right edge -------------------------------------------------------------------------------------------------
// shape(id) gives the gun as a white HudPicture. Rows keep their places when you switch.
template <class ShapeOf>
void draw_weapons(ImDrawList& dl, const HudFonts& fonts, const IngameHudData& data, const ShapeOf& shape,
                  float W, float H, float s)
{
    using namespace detail;
    if (data.weapons.empty()) return;
    const WebText body{&dl, fonts.body};
    constexpr float pitch = 70;
    const float n = static_cast<float>(data.weapons.size());
    const float line_x = std::round(W - 26.f * s), bottom = H - 330.f * s, top = bottom - n * pitch * s;
    const std::array<ImVec2, 2> spine{{{line_x, top + 6.f * s}, {line_x, bottom - 6.f * s}}};
    wire(dl, spine, s, .45f);
    float y = top;
    // Top to bottom: primary, secondary, knife (the data comes knife first).
    for (auto it = data.weapons.rbegin(); it != data.weapons.rend(); ++it, y += pitch * s) {
        const auto& w = *it;
        const bool on = w.equipped, knife = w.weapon_id == "melee";
        const float cy = std::round(y + (on ? 26.f : 35.f) * s);
        if (on) {
            dl.AddRectFilledMultiColor({W - 330.f * s, y}, {line_x, y + pitch * s}, plate(0.f), plate(.50f), plate(.50f), plate(0.f));
            dl.AddRectFilled({line_x - std::max(1.f, 1.5f * s), y}, {line_x + std::max(1.f, 1.5f * s), y + pitch * s}, paper(1.f));
        } else {
            diamond(dl, {line_x, cy}, 4.f * s, paper(.8f));
        }
        const std::string_view key = w.keybind.empty() ? std::string_view("-") : std::string_view(w.keybind);
        const float key_px = 19.f * s, key_w = std::max(22.f * s, body.width(key_px, key, 0.f, true));
        const float key_x = line_x - 14.f * s - key_w * .5f;
        centred(body, key_px, key_x, cy + 6.f * s, paper(on ? 1.f : .8f), key, true);
        const float right = line_x - 14.f * s - key_w - 12.f * s;
        const float gh = (knife ? 26.f : on ? 42.f : 34.f) * s, gw = (on ? 170.f : 138.f) * s;
        const HudPicture p = shape(w.weapon_id);
        const ImVec2 a{right - gw, cy - gh * .5f};
        hud_shape::picture(dl, p, {a.x, a.y + 1.f}, {right, a.y + gh + 1.f}, web_rgba(0, 0, 0, on ? .55f : .3f), 1.f, p.faces_right);
        hud_shape::picture(dl, p, a, {right, a.y + gh}, paper(on ? 1.f : .62f), 1.f, p.faces_right);
        if (on) {
            const std::string_view name = w.skin_name.empty() ? w.display_name : w.skin_name;
            const float px = 18.f * s;
            on_base(body, px, right - body.width(px, name, 0.f, true), y + 61.f * s, paper(1.f), name, true, .8f);
        }
    }
}

// --- Hints ---------------------------------------------------------------------------------------------------------------
// One line of words and key caps. centred: x is the middle, on a dark plate; else x is the left end, bare.
inline void draw_hint(ImDrawList& dl, const HudFonts& fonts, std::string_view hint, float x, float y, float px, bool on_plate)
{
    using namespace detail;
    if (hint.empty()) return;
    const WebText body{&dl, fonts.body};
    const auto pieces = hint_pieces(hint);
    const auto run = [&](float at, bool measure) {
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            const auto& p = pieces[i];
            if (i) at += px * (pieces[i - 1].key || pieces[i - 1].text == "Press" ? .5f : 1.2f);
            if (p.key) {
                at += hud_shape::key_cap(body, at, y, px, p.text, measure);
            } else {
                if (!measure) body.draw(px, {at, y - px * .5f}, paper(1.f), p.text, 0.f, true, 190);
                at += body.width(px, p.text, 0.f, true);
            }
        }
        return at;
    };
    if (on_plate) {
        const float w = run(0.f, true), half = w * .5f + 14.f * px / 16.f;
        dl.AddRectFilled({std::round(x - half), std::round(y - px * 1.05f)}, {std::round(x + half), std::round(y + px * 1.05f)}, plate(.72f), 2.f);
        x = std::round(x - w * .5f);
    }
    run(x, false);
}

} // namespace aimval::round_hud
