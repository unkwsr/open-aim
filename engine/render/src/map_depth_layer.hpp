#pragma once

#include "av/assets/scene.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>

namespace av::map_detail {

// Depth bias state of a map material. Meshes that lie on another mesh (paint, decals, vertex
// blend variants, alpha blended or cutout trim, duplicated trim kits) share its plane, so the
// depth test ties and the pixels shimmer. Each material draws with a depth bias made of two
// parts. The layer says what normally sits on top of what, and the sub step is a stable pick
// from the material name that gives two materials of the same layer a fixed winner instead of
// a tie. Float depth bias counts steps of 2^-23 of the triangle's largest depth, so the gap is
// the same number of depth steps at any distance. The raster state index is layer * sub + step.
//   layer 0 opaque surface, 1 alpha blend or cutout, 2 paint, decal and overlay names;
//   a vertex blend variant (__VB) adds 2 and the other __A, __VA, __MIX variants add 1.
inline constexpr unsigned depth_layer_count = 5;
inline constexpr unsigned depth_sub_count = 4;
inline constexpr unsigned depth_state_count = depth_layer_count * depth_sub_count;
inline constexpr int depth_bias_per_layer = 12;
inline constexpr int depth_bias_per_sub = 3;
inline constexpr float depth_slope_per_layer = 1.5f;

[[nodiscard]] inline std::string lower_name(std::string_view name)
{
    std::string lower(name);
    std::ranges::transform(lower, lower.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return lower;
}

[[nodiscard]] inline bool overlay_name(std::string_view lower)
{
    constexpr std::array words{"decal", "blueprint", "graffiti", "sticker", "mural", "puddle",
                               "paint", "tape", "tiretrack", "stain", "overlay", "grime"};
    return std::ranges::any_of(words, [&](std::string_view word) {
        return lower.find(word) != std::string_view::npos;
    });
}

// "__VB" style suffix of a blend variant, 0 when the name has none.
[[nodiscard]] inline unsigned variant_rank(std::string_view lower)
{
    const auto at = lower.rfind("__");
    if (at == std::string_view::npos) {
        return 0;
    }
    const auto tail = lower.substr(at + 2);
    if (tail == "vb") {
        return 2;
    }
    return tail == "va" || tail == "a" || tail == "mix" || tail == "layerb" ? 1 : 0;
}

[[nodiscard]] inline unsigned depth_layer(std::string_view name, assets::AlphaMode mode)
{
    const auto lower = lower_name(name);
    const unsigned base = overlay_name(lower) ? 2 : mode == assets::AlphaMode::opaque ? 0 : 1;
    return base + variant_rank(lower);
}

// The salt separates copies of one material that sit in different lightmap atlases, which is how
// the pack keeps a legacy and a current copy of the same mesh.
[[nodiscard]] inline unsigned depth_sub(std::string_view name, unsigned salt = 0)
{
    std::uint32_t hash = 2166136261u;
    for (const char c : name) {
        hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    hash = (hash ^ salt) * 16777619u;
    return (hash >> 8) % depth_sub_count;
}

[[nodiscard]] inline unsigned depth_state(std::string_view name, assets::AlphaMode mode,
                                          unsigned salt = 0)
{
    return depth_layer(name, mode) * depth_sub_count + depth_sub(name, salt);
}

// The state before this change: decal names and vertex blend variants only, no sub step.
[[nodiscard]] inline unsigned legacy_depth_state(std::string_view name)
{
    const auto lower = lower_name(name);
    for (const auto word : {"decal", "blueprint", "graffiti", "sticker", "mural", "puddle"}) {
        if (lower.find(word) != std::string::npos) {
            return 2;
        }
    }
    return lower.ends_with("__vb") ? 1 : 0;
}

}
