#pragma once

// Text and shape helpers of the in-game HUD (ImDrawList only, no D3D). WebText came out of ingame_hud.cpp unchanged.

#include "font_sizes.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>

namespace aimval {

// Byte length of the UTF-8 sequence at s[i] (1 for a stray byte), so letter-spaced text
// steps whole code points instead of drawing each byte as '?'.
constexpr std::size_t utf8_len(std::string_view s, std::size_t i) noexcept
{
    const auto lead = static_cast<unsigned char>(s[i]);
    const std::size_t n = lead < 0x80 ? 1
        : (lead >> 5) == 0x6 ? 2
        : (lead >> 4) == 0xE ? 3
        : (lead >> 3) == 0x1E ? 4 : 1;
    return std::min(n, s.size() - i);
}

struct WebText {
    ImDrawList* dl;
    ImFont* font;

    [[nodiscard]] float width(float size, std::string_view s, float spacing = 0.f, bool bold = false) const
    {
        if (s.empty()) return 0.f;
        auto* f = pick_font(font, size, bold);
        const float px = snap_px(f, size);
        if (spacing == 0.f) {
            const std::string t(s);
            return f->CalcTextSizeA(px, FLT_MAX, 0.f, t.c_str()).x;
        }
        float w = 0.f;
        for (std::size_t i = 0; i < s.size();) {
            const std::size_t n = utf8_len(s, i);
            const std::string one(s.substr(i, n));
            w += f->CalcTextSizeA(px, FLT_MAX, 0.f, one.c_str()).x + spacing;
            i += n;
        }
        return w - spacing;
    }
    // Top of the text box. crisp-text-v2: CSS weights >= 600 use the FreeType bold bake, text
    // draws at its bake size on whole pixels; the faux-bold second pass is only the stb fallback.
    void draw(float size, ImVec2 at, ImU32 color, std::string_view s, float spacing = 0.f,
              bool bold = false, int shadow_alpha = 0) const
    {
        auto* f = pick_font(font, size, bold);
        const float px = snap_px(f, size);
        const bool faux = bold && !has_bold_bake(font);
        const auto run = [&](ImVec2 p, ImU32 c) {
            p = {std::round(p.x), std::round(p.y)};
            if (spacing == 0.f) {
                const std::string t(s);
                dl->AddText(f, px, p, c, t.c_str());
                if (faux) dl->AddText(f, px, {p.x + 1.f, p.y}, c, t.c_str());
                return;
            }
            float x = p.x;
            for (std::size_t i = 0; i < s.size();) {
                const std::size_t n = utf8_len(s, i);
                const std::string one(s.substr(i, n));
                dl->AddText(f, px, {std::round(x), p.y}, c, one.c_str());
                if (faux) dl->AddText(f, px, {std::round(x) + 1.f, p.y}, c, one.c_str());
                x += f->CalcTextSizeA(px, FLT_MAX, 0.f, one.c_str()).x + spacing;
                i += n;
            }
        };
        if (shadow_alpha > 0) run({at.x, at.y + 1.f}, IM_COL32(0, 0, 0, shadow_alpha));
        run(at, color);
    }
    // Baseline offset from the box top for this size.
    [[nodiscard]] float ascent(float size) const { return font->Ascent * size / font->FontSize; }
};

inline ImU32 web_rgba(int r, int g, int b, float a)
{
    return IM_COL32(r, g, b, static_cast<int>(std::clamp(a, 0.f, 1.f) * 255.f + .5f));
}

// A texture and its size; ok() is false while the picture is missing.
struct HudPicture {
    ImTextureID id{};
    float width{}, height{};
    bool faces_right{}; // the gun pictures point left, all but one
    ImTextureID light{}; // the same picture as a flat white shape, laid over it to brighten it (optional)
    [[nodiscard]] bool ok() const { return id != ImTextureID{} && width > 0 && height > 0; }
};

// The HUD's faces: body = labels and sentences, number = the big counters, display = names and headlines.
struct HudFonts {
    ImFont* body{};
    ImFont* number{};
    ImFont* display{};
};

namespace hud_shape {

// Recolours what was drawn since vertex `first` with a gradient from a to b. Draw in opaque white first;
// the smoothed edges keep their share of see-through.
inline void shade(ImDrawList& dl, int first, ImVec2 a, ImVec2 b, ImU32 ca, ImU32 cb)
{
    const float dx = b.x - a.x, dy = b.y - a.y, len2 = std::max(1e-4f, dx * dx + dy * dy);
    for (int i = first; i < dl.VtxBuffer.Size; ++i) {
        auto& v = dl.VtxBuffer[i];
        const float t = std::clamp(((v.pos.x - a.x) * dx + (v.pos.y - a.y) * dy) / len2, 0.f, 1.f);
        const auto mix = [&](int shift) {
            return static_cast<float>((ca >> shift) & 255) * (1.f - t) + static_cast<float>((cb >> shift) & 255) * t;
        };
        const float cover = static_cast<float>((v.col >> IM_COL32_A_SHIFT) & 255) / 255.f;
        v.col = IM_COL32(static_cast<int>(mix(IM_COL32_R_SHIFT)), static_cast<int>(mix(IM_COL32_G_SHIFT)),
                         static_cast<int>(mix(IM_COL32_B_SHIFT)), static_cast<int>(mix(IM_COL32_A_SHIFT) * cover + .5f));
    }
}

// The slab every buy menu piece is cut from: top left and bottom right corners off.
inline std::array<ImVec2, 6> notched(ImVec2 a, ImVec2 b, float cut)
{
    return {{{a.x + cut, a.y}, {b.x, a.y}, {b.x, b.y - cut}, {b.x - cut, b.y}, {a.x, b.y}, {a.x, a.y + cut}}};
}

inline void notched_fill(ImDrawList& dl, ImVec2 a, ImVec2 b, float cut, ImU32 left, ImU32 right, bool downwards = false)
{
    const auto pts = notched(a, b, cut);
    const int first = dl.VtxBuffer.Size;
    dl.AddConvexPolyFilled(pts.data(), 6, IM_COL32_WHITE);
    shade(dl, first, a, downwards ? ImVec2{a.x, b.y} : ImVec2{b.x, a.y}, left, right);
}

// A soft light inside the slab: brightest at `at` (a share of the slab), gone at `radius` (px). It keeps to the
// slab's outline by itself, so it needs no clip rectangle and no texture.
inline void notched_glow(ImDrawList& dl, ImVec2 a, ImVec2 b, float cut, ImVec2 at, ImVec2 radius, ImU32 color)
{
    constexpr int per_edge = 6, around = 6 * per_edge, rings = 5;
    const auto pts = notched(a, b, cut);
    const ImVec2 mid{a.x + (b.x - a.x) * at.x, a.y + (b.y - a.y) * at.y}, uv = ImGui::GetFontTexUvWhitePixel();
    const float alpha = static_cast<float>((color >> IM_COL32_A_SHIFT) & 255);
    const auto vertex = [&](ImVec2 p) {
        const float dx = (p.x - mid.x) / std::max(1.f, radius.x), dy = (p.y - mid.y) / std::max(1.f, radius.y);
        const float light = alpha * std::clamp(1.f - std::sqrt(dx * dx + dy * dy), 0.f, 1.f);
        dl.PrimWriteVtx(p, uv, (color & ~IM_COL32_A_MASK) | (static_cast<ImU32>(light + .5f) << IM_COL32_A_SHIFT));
    };
    dl.PrimReserve(around * 3 + (rings - 1) * around * 6, 1 + rings * around);
    const unsigned base = dl._VtxCurrentIdx;
    vertex(mid);
    for (int r = 1; r <= rings; ++r) {
        const float out = static_cast<float>(r) / rings;
        for (int i = 0; i < around; ++i) {
            const auto p = pts[static_cast<std::size_t>(i / per_edge)], q = pts[static_cast<std::size_t>((i / per_edge + 1) % 6)];
            const float t = static_cast<float>(i % per_edge) / per_edge;
            const ImVec2 rim{p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t};
            vertex({mid.x + (rim.x - mid.x) * out, mid.y + (rim.y - mid.y) * out});
        }
    }
    const auto index = [&](unsigned i) { dl.PrimWriteIdx(static_cast<ImDrawIdx>(base + i)); };
    for (unsigned r = 0; r < rings; ++r) {
        for (unsigned i = 0; i < around; ++i) {
            const unsigned j = (i + 1) % around, outer = 1 + r * around, inner = outer - around;
            if (r == 0) {
                index(0), index(outer + i), index(outer + j);
            } else {
                index(inner + i), index(outer + i), index(outer + j);
                index(inner + i), index(outer + j), index(inner + j);
            }
        }
    }
}

inline void notched_line(ImDrawList& dl, ImVec2 a, ImVec2 b, float cut, ImU32 color, float width)
{
    const float in = width * .5f;
    const auto pts = notched({a.x + in, a.y + in}, {b.x - in, b.y - in}, cut);
    dl.AddPolyline(pts.data(), 6, color, ImDrawFlags_Closed, width);
}

// A picture fitted into a box; align 0 = left, .5 = centred, 1 = right.
inline void picture(ImDrawList& dl, const HudPicture& p, ImVec2 a, ImVec2 b, ImU32 tint, float align = .5f, bool mirrored = false)
{
    if (!p.ok()) return;
    const float k = std::min((b.x - a.x) / p.width, (b.y - a.y) / p.height);
    const float w = p.width * k, h = p.height * k;
    const float x = std::round(a.x + (b.x - a.x - w) * align), y = std::round(a.y + (b.y - a.y - h) * .5f);
    dl.AddImage(p.id, {x, y}, {x + w, y + h}, {mirrored ? 1.f : 0.f, 0}, {mirrored ? 0.f : 1.f, 1}, tint);
}

// A key cap with its text; returns its width. y = centre line.
inline float key_cap(const WebText& text, float x, float y, float px, std::string_view key, bool measure = false)
{
    const float h = std::round(px * 1.45f);
    const float tw = text.width(px, key, 0.f, true), w = std::round(std::max(h, tw + px * .9f));
    if (measure) return w;
    const float top = std::round(y - h * .5f);
    text.dl->AddRectFilled({x, top}, {x + w, top + h}, web_rgba(15, 25, 35, .72f), 2.f);
    text.dl->AddRect({x, top}, {x + w, top + h}, web_rgba(236, 232, 225, .55f), 2.f, 0, std::max(1.f, px / 14.f));
    text.draw(px, {x + (w - tw) * .5f, y - px * .5f}, IM_COL32_WHITE, key, 0.f, true);
    return w;
}

} // namespace hud_shape
} // namespace aimval
