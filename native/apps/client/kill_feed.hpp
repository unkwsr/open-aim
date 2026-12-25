#pragma once
// kill-feed-v1 (21 Dec 2026): VALORANT's kill feed, top right. One bar per kill: the killer's half (face, name,
// gun, headshot mark) runs into the victim's half (name, face) with a chevron; teal = the player, red = bots.
// Newest at the bottom. Layout and drawing only (ImDrawList, no D3D), so it also runs outside Windows.

#include <imgui.h>

#include "font_sizes.hpp"
#include "kill_feed_rules.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>

namespace aimval::kill_feed {

struct Entry {
    std::string killer_name, killer_agent; // agent id: the face picture; empty = plain bot
    std::string victim_name, victim_agent;
    std::string weapon;
    bool headshot{};
    bool by_player{}; // the player's side is teal, whichever half it is on
    double age{};     // seconds since the kill
};

struct Picture {
    ImTextureID id{};
    float width{}, height{};
    [[nodiscard]] bool ok() const { return id != ImTextureID{} && width > 0 && height > 0; }
};

struct Row {
    const Entry* entry{};
    Picture killer_face, victim_face;
    Picture gun; // a white shape
    bool gun_faces_right{}; // the game's gun pictures point left (all but one), the feed's guns point right
};

// 1080p px, measured from a VALORANT screenshot.
inline constexpr float bar_height = 36, bar_gap = 6, face_box = 68, face_size = 64, gun_height = 25,
                       gun_max_width = 92, chevron = 7, name_px = 17, mark_radius = 13;

// VALORANT's headshot mark: four straight ticks and, between them, four wedges.
inline void draw_headshot_mark(ImDrawList& dl, ImVec2 c, float r, ImU32 color)
{
    const float half = r * .085f, inner = r * .42f;
    dl.AddRectFilled({c.x - half, c.y - r}, {c.x + half, c.y - inner}, color);
    dl.AddRectFilled({c.x - half, c.y + inner}, {c.x + half, c.y + r}, color);
    dl.AddRectFilled({c.x - r, c.y - half}, {c.x - inner, c.y + half}, color);
    dl.AddRectFilled({c.x + inner, c.y - half}, {c.x + r, c.y + half}, color);
    for (const float sx : {-1.f, 1.f}) {
        for (const float sy : {-1.f, 1.f}) {
            const auto at = [&](float x, float y) { return ImVec2{c.x + sx * x * r, c.y + sy * y * r}; };
            const std::array<ImVec2, 4> wedge{at(.30f, .84f), at(.84f, .30f), at(.60f, .30f), at(.30f, .60f)};
            // the same winding on every corner, so ImGui's edge smoothing stays outside the shape
            if (sx * sy > 0) dl.AddConvexPolyFilled(wedge.data(), 4, color);
            else {
                const std::array<ImVec2, 4> other{wedge[3], wedge[2], wedge[1], wedge[0]};
                dl.AddConvexPolyFilled(other.data(), 4, color);
            }
        }
    }
}

// right, top: the feed's top right corner in screen px. s: screen height / 1080.
inline void draw(ImDrawList& dl, ImFont* family, std::span<const Row> rows, float right, float top, float s)
{
    const auto color = [](bool teal, float alpha) {
        const int a = static_cast<int>(std::clamp(alpha, 0.f, 1.f) * 255.f + .5f);
        return teal ? IM_COL32(0x66, 0xC2, 0xA9, a) : IM_COL32(0xF0, 0x5C, 0x57, a);
    };
    auto* font = pick_font(family, name_px * s, true);
    const float px = snap_px(font, name_px * s);
    const float h = std::round(bar_height * s);
    const auto text_width = [&](const std::string& t) {
        return std::ceil(font->CalcTextSizeA(px, FLT_MAX, 0.f, t.c_str()).x);
    };
    float y = top;
    for (const auto& row : rows.last(std::min(rows.size(), max_rows))) {
        const auto& e = *row.entry;
        const float stay = presence(e.age);
        if (stay <= 0.f) continue;
        const float in = ease_out(e.age / enter_seconds), alpha = in * stay;
        const auto white = IM_COL32(255, 255, 255, static_cast<int>(alpha * 255.f + .5f));

        float gun_w = 0, gun_h = 0;
        if (row.gun.ok()) {
            const float k = std::min(gun_height / row.gun.height, gun_max_width / row.gun.width) * s;
            gun_w = std::round(row.gun.width * k), gun_h = std::round(row.gun.height * k);
        }
        const float face = std::round(face_box * s), pad = 10.f * s;
        const auto killer_name = short_name(e.killer_name), victim_name = short_name(e.victim_name);
        const float killer_text = text_width(killer_name), victim_text = text_width(victim_name);
        const float mark = e.headshot ? (2 * mark_radius + 18) * s : 0.f;
        const float killer_w = std::round(face + 6 * s + killer_text + 24 * s + gun_w + mark + 18 * s);
        const float victim_w = std::round(chevron * s + pad + victim_text + 8 * s + face);
        const float x1 = std::round(right + (1.f - in) * 36.f * s), xm = x1 - victim_w, x0 = xm - killer_w;
        const float y0 = std::round(y), y1 = y0 + h;

        // One half: solid at both ends, see-through behind the name.
        const auto band = [&](float left, float dip, float stop, bool teal, float low) {
            const ImU32 full = color(teal, .94f * alpha), thin = color(teal, low * alpha);
            dl.AddRectFilledMultiColor({left, y0}, {dip, y1}, full, thin, thin, full);
            dl.AddRectFilledMultiColor({dip, y0}, {stop, y1}, thin, full, full, thin);
        };
        const float killer_dip = std::round(x0 + face + 6 * s + killer_text * .5f);
        const float victim_dip = std::round(xm + chevron * s + pad + victim_text * .8f);
        // The victim's half starts behind the chevron: a notch, so the two see-through colours never mix.
        const float tip = std::round(chevron * s), mid = y0 + h * .5f;
        band(x0, killer_dip, xm, e.by_player, .42f);
        band(xm + tip, victim_dip, x1, !e.by_player, .70f);
        const auto killer_full = color(e.by_player, .94f * alpha), victim_full = color(!e.by_player, .94f * alpha);
        const auto flags = dl.Flags;
        dl.Flags &= ~ImDrawListFlags_AntiAliasedFill; // the pieces share edges: smoothing would show seams
        dl.AddTriangleFilled({xm, y0}, {xm + tip, mid}, {xm, y1}, killer_full);
        dl.AddTriangleFilled({xm, y0}, {xm + tip, y0}, {xm + tip, mid}, victim_full);
        dl.AddTriangleFilled({xm + tip, mid}, {xm + tip, y1}, {xm, y1}, victim_full);
        dl.Flags = flags;

        const auto portrait = [&](const Picture& p, float left, bool mirrored) {
            if (!p.ok()) return;
            const float w = std::min(face, std::round(face_size * s)), fx = std::round(left + (face - w) * .5f);
            constexpr float v0 = .13f; // from just above the hairline
            const float v1 = std::min(1.f, v0 + h / (w * p.height / p.width));
            dl.AddImage(p.id, {fx, y0}, {fx + w, y1}, {mirrored ? 1.f : 0.f, v0}, {mirrored ? 0.f : 1.f, v1}, white);
        };
        const auto label = [&](const std::string& t, float x) {
            const ImVec2 at{std::round(x), std::round(mid - px * .5f)};
            dl.AddText(font, px, {at.x, at.y + 1.f}, IM_COL32(0, 0, 0, static_cast<int>(alpha * 70.f)), t.c_str());
            dl.AddText(font, px, at, white, t.c_str());
        };
        portrait(row.killer_face, x0, false);
        float x = x0 + face + 6 * s;
        label(killer_name, x);
        x += killer_text + 24 * s;
        if (gun_w > 0) {
            const float gx = std::round(x), gy = std::round(mid - gun_h * .5f);
            dl.AddImage(row.gun.id, {gx, gy}, {gx + gun_w, gy + gun_h},
                        {row.gun_faces_right ? 0.f : 1.f, 0}, {row.gun_faces_right ? 1.f : 0.f, 1}, white);
        }
        x += gun_w;
        if (e.headshot) draw_headshot_mark(dl, {std::round(x + (18 + mark_radius) * s), mid}, mark_radius * s, white);
        label(victim_name, xm + chevron * s + pad);
        portrait(row.victim_face, x1 - face, true);

        y += (bar_height + bar_gap) * s * stay;
    }
}

} // namespace aimval::kill_feed
