#pragma once

// crisp-text-v1: ImGui 1.91 bakes a font at one pixel size; drawing a 64 px bake at 11 px
// shrinks the glyph bitmaps with bilinear filtering, which reads small and blurry next to
// the web HUD. A font added with add_font_sizes() is baked at several sizes, and
// pick_font(font, px) returns the bake closest to px (the next larger one), so text draws
// at, or very near, its own pixel size.
// crisp-text-v2: glyphs come from FreeType (vcpkg imgui[freetype]) with light hinting, like
// Chrome, and every size also has a real bold bake (pick_font(font, px, true)) in place of
// drawing the text twice half a pixel apart.

#include <imgui.h>

#include "av/core/path_text.hpp"
#ifdef IMGUI_ENABLE_FREETYPE
#include <imgui_freetype.h>
#endif

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <vector>

namespace aimval {

struct FontFamily {
    std::vector<ImFont*> regular, bold;
};

inline std::map<const ImFont*, const FontFamily*>& font_families()
{
    static std::map<const ImFont*, const FontFamily*> families;
    return families;
}

inline constexpr std::initializer_list<float> hud_font_sizes{
    9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32,
    34, 36, 38, 40, 44, 48, 52, 56, 64};

inline constexpr bool font_hinting_available()
{
#ifdef IMGUI_ENABLE_FREETYPE
    return true;
#else
    return false;
#endif
}

// Returns the largest regular bake (the font other code keeps as its handle).
// bold_file: the family's own bold weight, used as it is in place of an emboldened file.
// with_bold: false bakes one weight only (a display face that is heavy already).
inline ImFont* add_font_sizes(ImFontAtlas& atlas, const std::filesystem::path& file,
                              const ImWchar* ranges = nullptr,
                              std::initializer_list<float> sizes = hud_font_sizes,
                              const std::filesystem::path& bold_file = {}, bool with_bold = true)
{
    auto* family = new FontFamily; // lives as long as the process, like the atlas fonts
    const bool own_bold = !bold_file.empty();
    for (const bool bold : {false, true}) {
        if (bold && !with_bold) break;
        for (const float px : sizes) {
            ImFontConfig config;
            config.OversampleH = 1;
            config.OversampleV = 1;
            config.PixelSnapH = true;
#ifdef IMGUI_ENABLE_FREETYPE
            config.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting |
                (bold && !own_bold ? ImGuiFreeTypeBuilderFlags_Bold : 0);
#else
            if (bold && !own_bold) break; // stb cannot embolden; callers fall back to the regular bake
            config.OversampleH = 3;
            config.PixelSnapH = false;
#endif
            if (auto* font = atlas.AddFontFromFileTTF(av::path_text(bold && own_bold ? bold_file : file).c_str(), px, &config, ranges)) {
                (bold ? family->bold : family->regular).push_back(font);
            }
        }
    }
    if (family->regular.empty()) {
        delete family;
        return nullptr;
    }
    for (auto* font : family->regular) font_families()[font] = family;
    for (auto* font : family->bold) font_families()[font] = family;
    return family->regular.back();
}

inline ImFont* pick_font(ImFont* font, float px, bool bold = false)
{
    if (!font) return font;
    const auto found = font_families().find(font);
    if (found == font_families().end()) return font;
    const auto& list = bold && !found->second->bold.empty() ? found->second->bold
                                                            : found->second->regular;
    // Nearest bake: hinted glyphs only stay sharp when drawn at their own size (snap_px).
    ImFont* best = list.front();
    for (auto* candidate : list) {
        if (std::abs(candidate->FontSize - px) < std::abs(best->FontSize - px)) best = candidate;
    }
    return best;
}

// The size to draw a picked font at: its own bake size when that is within 1 px of px.
inline float snap_px(const ImFont* picked, float px)
{
    return picked && std::abs(picked->FontSize - px) <= 1.f ? picked->FontSize : px;
}

// True when pick_font(font, px, true) gives a real bold face (no faux double draw needed).
inline bool has_bold_bake(const ImFont* font)
{
    const auto found = font_families().find(font);
    return found != font_families().end() && !found->second->bold.empty();
}

} // namespace aimval
