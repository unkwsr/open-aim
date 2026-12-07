#pragma once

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
// openVaim 1.5.0 Performance counter (app/video-settings.js:83-86,
// app/frame-meter.js:5, 26-36). Upstream keeps the on/off flag in
// aim-frame-meter-v2 and the visible mode in aim-frame-meter-mode; setMode
// writes both. On by default, and the counter only shows during a round.
inline constexpr std::string_view performance_counter_key{"aim-frame-meter-v2"};
inline constexpr std::string_view performance_counter_mode_key{"aim-frame-meter-mode"};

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

} // namespace aimval
