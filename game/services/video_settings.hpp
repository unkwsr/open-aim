#pragma once

#include <array>
#include <string>
#include <string_view>

namespace aimval {

// openVaim 1.5.0 potato-split-v1 (91eb5be), app/video-settings.js:24-43 and
// 123-145, plus app/site/local/potato.mjs, map-style.mjs and bot-ragdoll.mjs.
// 1.5.0 replaced the single Potato graphics switch with the separate choices
// below. Each keeps upstream's saved key, default and label pair.
inline constexpr std::string_view map_lamps_key{"aim-map-lamps-v1"};
inline constexpr std::string_view map_textures_key{"aim-map-textures-v1"};
inline constexpr std::string_view map_culling_key{"aim-map-culling-v1"};
inline constexpr std::string_view bot_ragdoll_key{"aim-bot-ragdoll-v1"};
inline constexpr std::string_view potato_key{"aim-potato-v1"};
// openVaim 1.5.0 smooth-aim-setting-v1 (app/video-settings.js:114-122). Off by
// default; threaded-game-bridge.mjs applies it also mid-round.
inline constexpr std::string_view smooth_aim_key{"aim-smooth-aim-v1"};

struct VideoSplitSettings {
    // aim-map-lamps-v1, all (default) | few. Few means 2 point lamps and no spots.
    bool few_map_lamps{false};
    // aim-map-textures-v1, normal (default) | flat. Flat samples the 1x1 mip.
    bool flat_map_textures{false};
    // aim-map-culling-v1, on (default) | off. Off draws every map batch.
    bool map_culling{true};
    // aim-bot-ragdoll-v1, on (default) | off. Off removes a killed Duel bot at once.
    bool bot_ragdoll{true};
    // Potato split row: sun shadows were part of the old switch, now their own
    // choice. On (default) | off.
    bool sun_shadows{true};
};

// The renderer values the player choices resolve to.
struct VideoSplitEffect {
    unsigned point_lamps{10};
    unsigned spot_lamps{4};
    bool map_culling{true};
    bool flat_textures{false};
    bool bot_ragdoll{true};
    bool sun_shadows{true};
};

[[nodiscard]] inline constexpr VideoSplitEffect video_split_effect(
    const VideoSplitSettings& settings) noexcept
{
    return {settings.few_map_lamps ? 2u : 10u,
            settings.few_map_lamps ? 0u : 4u,
            settings.map_culling,
            settings.flat_map_textures,
            settings.bot_ragdoll,
            settings.sun_shadows};
}

// Upstream turns an old Potato save into the separate choices once:
// lamps few, anti-aliasing off, culling on, interface Performance, and the
// sun shadows it switched off stay off. AimVal keeps its own anti-aliasing and
// menu backend controls, so only the four renderer choices change here.
[[nodiscard]] inline constexpr VideoSplitSettings video_split_from_potato(
    VideoSplitSettings settings) noexcept
{
    settings.few_map_lamps = true;
    settings.map_culling = true;
    settings.sun_shadows = false;
    return settings;
}

// openVaim 1.5.0 3d-render-scale-v1 (91eb5be). The choice and its sizes come
// from the minified settings bundle, app/site/next/js/BiMsX6Xn.js (the
// displaySettings defaults renderScale:1 and the option list A_=[.5,.75,1,1.25])
// read through app/site/next/js/Dc2Dm9E6.js:2 (the "3D render scale" row, its
// "Render N%" labels and renderSize). The hint is Dc2Dm9E6.js:2.
inline constexpr std::array<double, 4> render_scale_options{.5, .75, 1., 1.25};
inline constexpr double render_scale_default{1.};

// An(A_) in BiMsX6Xn.js accepts only an option value; anything else keeps the
// default, as the settings validator does upstream.
[[nodiscard]] inline constexpr bool valid_render_scale(double value) noexcept
{
    for (const double option : render_scale_options) {
        const double delta = value - option;
        if (delta < 1e-9 && delta > -1e-9) return true;
    }
    return false;
}

// Upstream keeps the 3D pass above a quarter of the window before scaling
// (IU clamps to .25 on the low end; with no device pixel ratio in AimVal the
// min(dpr * scale, 2) in qv reduces to the scale itself, capped at 2).
[[nodiscard]] inline constexpr double clamp_render_scale(double value) noexcept
{
    return value < .25 ? .25 : value > 2. ? 2. : value;
}

// Math.round of a positive product, as renderSize does upstream.
[[nodiscard]] inline constexpr unsigned render_scale_extent(unsigned extent, double scale) noexcept
{
    const double scaled = static_cast<double>(extent ? extent : 1u) * clamp_render_scale(scale);
    return scaled < 1. ? 1u : static_cast<unsigned>(scaled + .5);
}

// The 3D scene renders at the scaled size; HUD, crosshair and menus keep the
// full back buffer size so 2D stays sharp.
struct RenderScaleLayout {
    unsigned scene_width{}, scene_height{};
    unsigned hud_width{}, hud_height{};
};

[[nodiscard]] inline constexpr RenderScaleLayout render_scale_layout(
    unsigned width, unsigned height, double scale) noexcept
{
    const unsigned full_width = width ? width : 1u;
    const unsigned full_height = height ? height : 1u;
    return {render_scale_extent(full_width, scale),
            render_scale_extent(full_height, scale),
            full_width,
            full_height};
}

// Dc2Dm9E6.js:2 hint, including the current render size when one is known.
[[nodiscard]] inline std::string render_scale_hint(unsigned scene_width, unsigned scene_height)
{
    std::string hint = "Lower means more FPS but a blurrier image. If you stutter, lower this "
                       "first; it helps more than turning off shadows";
    if (scene_width > 0) {
        hint += ". Current render " + std::to_string(scene_width) + "x" +
                std::to_string(scene_height);
    }
    return hint;
}

} // namespace aimval
