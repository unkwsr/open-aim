#pragma once

#include "av/core/self_body.hpp"
#include "video_settings.hpp"
#include "tracer_settings.hpp"

#include <filesystem>
#include <algorithm>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <string_view>

namespace aimval {

enum class HeadshotEffect { flash, blood };
enum class ShotGraphMode { off, graph, numbers };
inline constexpr std::array shot_graph_mode_names{"off", "graph", "numbers"};
// openVaim 1.5.0 Performance counter modes (app/frame-meter.js:29-32 @91eb5be).
inline constexpr std::array performance_counter_names{"off", "on", "details"};

struct AngleAidSettings {
    bool kill_order{}, height_tick{}, wall_lines{}, next_bot_xray{}, minimap_bots{};
    [[nodiscard]] bool any() const
    {
        return kill_order || height_tick || wall_lines || next_bot_xray || minimap_bots;
    }
    [[nodiscard]] bool operator==(const AngleAidSettings&) const = default;
};

struct AngleAidPresets {
    AngleAidSettings easy;
    AngleAidSettings other;
    [[nodiscard]] bool operator==(const AngleAidPresets&) const = default;
};

// port: app/site/next/js/OkAdunfX.js:950 (rs, ao, Vi, Wi) @91eb5be
[[nodiscard]] inline constexpr AngleAidPresets angle_aids_preset(std::string_view preset) noexcept
{
    constexpr AngleAidSettings all_off{false, false, false, false, false};
    constexpr AngleAidSettings all_on{true, true, true, true, true};
    constexpr AngleAidSettings easy_default{true, true, true, false, true};
    if (preset == "off") return {all_off, all_off};
    if (preset == "all") return {all_on, all_on};
    if (preset == "hard") return {all_off, all_on};
    return {easy_default, all_off};
}

[[nodiscard]] inline constexpr HeadshotEffect parse_headshot_effect(std::string_view value) noexcept
{
    return value == "blood" ? HeadshotEffect::blood : HeadshotEffect::flash;
}

[[nodiscard]] inline constexpr const char* headshot_effect_name(HeadshotEffect effect) noexcept
{
    return effect == HeadshotEffect::blood ? "blood" : "flash";
}

struct PlayerSettings {
    double sensitivity{1};
    double ads{1};
    double scope{1};
    int dpi{800};
    int monitor{1};
    int cap{};
    bool limit_fps_background{true};
    int max_fps_background{30};
    int reflex{2}; // reflex-boost-default-v1: On + boost by default
    bool show_network_rtt{true};
    bool show_packet_loss{false};
    ShotGraphMode shot_graph{ShotGraphMode::off};
    AngleAidSettings easy_angle_aids{angle_aids_preset("easy").easy};
    AngleAidSettings angle_aids{angle_aids_preset("easy").other};
    bool minimap_bots_configured{};
    int network_buffering{0}; // 0 = Minimum (1 tick), 1 = Moderate (2 ticks), 2 = Maximum (4 ticks).
    int anti_aliasing{};
    int anisotropic_filtering{1};
    bool valorant_lighting{false};
    int display_mode{1}; // display-mode-v1: 0 Fullscreen (exclusive), 1 Windowed fullscreen, 2 Windowed
    bool skybox{true};
    bool ssao{true};
    bool map_vfx{true};
    bool first_person_legs{true};
    int legs_fov{}; // 0 follows the world camera.
    int legs_offset_cm{av::self_body::distance_cm};
    float map_vfx_density{1};
    // openVaim 1.5.0 potato split, see video_settings.hpp.
    bool few_map_lamps{false};
    bool flat_map_textures{false};
    bool map_culling{true};
    bool bot_ragdoll{true};
    // openVaim 1.5.0 Smooth aim (aim-smooth-aim-v1). Off by default.
    bool smooth_aim{false};
    // openVaim 1.5.0 Interface mode (es-ui-mode) and Compatibility preset
    // (port: app/interface-mode.js, app/video-settings.js:8-48 @ 91eb5be).
    InterfaceMode interface_mode{InterfaceMode::enhanced};
    GraphicsPreset graphics_preset{GraphicsPreset::balanced};
    std::optional<CompatPrevious> compat_prev;
    // openVaim 1.5.0 3D render scale, see video_settings.hpp. 1 is native.
    double render_scale{render_scale_default};
    // Settings > Video Aspect ratio method, Screen scaling and Resolution (al-display-settings-v1
    // aspectMethod / screenScaling / resolution). resolution_width 0 = "native".
    std::string aspect_method{"fill"};
    std::string screen_scaling{"stretch"};
    unsigned resolution_width{}, resolution_height{};
    // openVaim 1.5.0 Performance counter (aim-frame-meter-v2 and
    // aim-frame-meter-mode): 0 off, 1 on, 2 on plus details. On by default.
    int performance_counter{1};
    bool borderless{true};
    bool threaded{true};
    // VALORANT's Raw Input Buffer (patch 3.07, Beta). Off is the VALORANT default, inferred
    // from "enabling" in the patch notes; see docs/INPUT_LATENCY.md.
    bool raw_input_buffer{true}; // raw-input-buffer-default-v1: on by default (user, 17 Dec 2026)
    bool ads_toggle{true};
    // Optional sniper-specific ADS mode (Operator, Marshal, Outlaw, Tour de Force).
    // When unset, snipers inherit ads_toggle for backwards compatibility.
    std::optional<bool> sniper_ads_toggle;
    bool scope_zoom_key_only{false};
    [[nodiscard]] bool sniper_uses_toggle() const noexcept
    {
        return sniper_ads_toggle.value_or(ads_toggle);
    }
    bool crouch_toggle{false};
    // skip-death-anim-v1: no death camera / own body death clip; results right away.
    bool skip_death_cam{false};
    // auto-equip-v1: VALORANT Equipment settings. After an ability gives the gun back: strongest slot
    // (else the one held last), and never the knife.
    bool auto_equip_strongest{false};
    bool auto_equip_skip_melee{false};
    // Mouse wheel jump: 0 off, 1 wheel up, 2 wheel down, 3 both directions.
    int scroll_jump{0};
    // Mouse wheel cycles through the held weapon slots.
    bool scroll_cycle{false};
    bool left_handed{false};
    // al-display-settings-v1.viewModelFov (web default t_=70, slider 60..130).
    float viewmodel_fov{70};
    // brief-6: al-display-settings-v1 invertMouseY, defaultToWalk, viewModel.
    bool invert_mouse_y{false};
    bool default_to_walk{false};
    bool viewmodel_visible{true};
    // brief-6: effects & flash settings.
    std::string bullet_holes{"game"};
    std::string bullet_hole_tint{"#ffff00"};
    float bullet_hole_scale{1.f};
    float bullet_hole_seconds{2.f};
    bool hit_bursts{true};
    bool target_pulse{true};
    std::optional<std::string> ball_color;
    std::string flash_look{"full"};
    float flash_soft_luma{0.4f};
    // brief-6: minimap & audio feedback settings.
    int minimap_size{190};
    float minimap_zoom{1.5f};
    bool minimap_rotates{false};
    bool minimap_centered{true};
    bool minimap_vision_cones{true};
    bool minimap_region_names{true};
    bool hit_sound{true};
    // hit-kit-v1: al-audio-settings-v1 hitKit (ding, thud, double, chirp).
    std::string hit_kit{"ding"};
    bool kill_sound{true};
    bool killBanner{true};
    TracerSettings tracers;
    HeadshotEffect headshot_effect{HeadshotEffect::flash};
    float volume{1};
    // Unified world level; never attenuate own shots independently of enemy/footstep cues.
    std::optional<float> world_volume; // absent: use the legacy native SFX preference
    float kill_volume{1};
    float announcer_volume{1};
    int rank{};
    std::string duel_map{"ascent"};
    std::string duel_weapon{"vandal"};
    int duel_bot_rank{};
    int duel_color{};
    // "valorant" applies data/rulesets/valorant.json over upstream movement.
    std::string movement_ruleset{"valorant"};
    bool kayo_tint{true};
    bool kayo_arms{true};
    std::filesystem::path profile_directory;
    // 0 = Red (Default), 1 = Purple (Tritanopia), 2 = Yellow (Deuteranopia), 3 = Yellow (Protanopia).
    int enemy_highlight{};
    bool enemy_highlight_enabled{true};
    float enemy_highlight_width{1.f};
    float enemy_highlight_strength{1.f};
    bool enemy_highlight_far_widen{true};
    std::optional<std::string> enemy_highlight_hex;
    std::vector<std::string> favorites;
    nlohmann::json crosshair = nlohmann::json::object();
    nlohmann::json binds = nlohmann::json::object();
};

[[nodiscard]] inline bool scope_zoom_key_bound(const PlayerSettings& settings)
{
    const auto it = settings.binds.find("adsZoom2");
    if (it == settings.binds.end() || !it->is_array()) return false;
    return std::ranges::any_of(*it, [](const auto& key) {
        return key.is_number_integer() && key.template get<int>() > 0;
    });
}

[[nodiscard]] inline VideoSplitSettings video_split_settings(const PlayerSettings& settings)
{
    return {settings.few_map_lamps, settings.flat_map_textures, settings.map_culling,
            settings.bot_ragdoll};
}

// port: app/video-settings.js:8-48 and app/site/next/js/BiMsX6Xn.js:19 @ 91eb5be
[[nodiscard]] inline constexpr bool matches_compat_choices(const PlayerSettings& settings) noexcept
{
    return settings.anti_aliasing == 0 && settings.few_map_lamps &&
           settings.map_culling && settings.interface_mode == InterfaceMode::performance;
}

[[nodiscard]] inline constexpr GraphicsPreset effective_graphics_preset(
    const PlayerSettings& settings) noexcept
{
    switch (settings.graphics_preset) {
    case GraphicsPreset::compat:
        return matches_compat_choices(settings) ? GraphicsPreset::compat : GraphicsPreset::custom;
    case GraphicsPreset::performance:
    case GraphicsPreset::balanced:
    case GraphicsPreset::quality:
        return settings.graphics_preset;
    case GraphicsPreset::custom:
        return GraphicsPreset::custom;
    }
    return GraphicsPreset::custom;
}

inline void apply_graphics_preset(PlayerSettings& settings, GraphicsPreset preset) noexcept
{
    if (preset == GraphicsPreset::compat) {
        if (!settings.compat_prev) {
            settings.compat_prev = CompatPrevious{
                settings.map_culling,
                settings.interface_mode,
                settings.anti_aliasing,
                settings.few_map_lamps,
            };
        }
        settings.anti_aliasing = 0;
        settings.few_map_lamps = true;
        settings.map_culling = true;
        settings.interface_mode = InterfaceMode::performance;
        settings.graphics_preset = GraphicsPreset::compat;
        return;
    }
    if (preset == GraphicsPreset::performance || preset == GraphicsPreset::balanced ||
        preset == GraphicsPreset::quality) {
        if (settings.compat_prev) {
            const auto prev = *settings.compat_prev;
            settings.compat_prev.reset();
            if (settings.map_culling) {
                settings.map_culling = prev.map_culling;
            }
            if (settings.interface_mode == InterfaceMode::performance) {
                settings.interface_mode = prev.interface_mode;
            }
            if (settings.anti_aliasing == 0) {
                settings.anti_aliasing = prev.anti_aliasing;
            }
            if (settings.few_map_lamps) {
                settings.few_map_lamps = prev.few_map_lamps;
            }
        }
        settings.graphics_preset = preset;
    }
}

[[nodiscard]] inline bool video_restart_pending(
    const PlayerSettings& startup, const PlayerSettings& current) noexcept
{
    return (video_choice_requires_restart(VideoChoice::display_mode) &&
            startup.borderless != current.borderless) ||
           (video_choice_requires_restart(VideoChoice::monitor) &&
            startup.monitor != current.monitor) ||
           (video_choice_requires_restart(VideoChoice::pipeline) &&
            startup.threaded != current.threaded) ||
           (video_choice_requires_restart(VideoChoice::fps_cap) &&
            startup.cap != current.cap) ||
           (video_choice_requires_restart(VideoChoice::reflex) &&
            startup.reflex != current.reflex) ||
           (video_choice_requires_restart(VideoChoice::anti_aliasing) &&
            startup.anti_aliasing != current.anti_aliasing) ||
           (video_choice_requires_restart(VideoChoice::map_lamps) &&
            startup.few_map_lamps != current.few_map_lamps);
}

inline constexpr int network_buffering_ticks(int mode)
{
    if (mode == 1) return 2;
    if (mode == 2) return 4;
    return 1;
}

[[nodiscard]] inline bool valid_movement_ruleset(std::string_view name)
{
    return name == "valorant" || name == "upstream";
}

// A launch flag can pick a movement ruleset for this session. It never joins
// the saved settings, so the next launch keeps the player's own choice.
[[nodiscard]] inline std::string movement_ruleset_for_session(
    const PlayerSettings& saved, const std::optional<std::string>& session = {})
{
    return session && valid_movement_ruleset(*session) ? *session : saved.movement_ruleset;
}

std::filesystem::path player_settings_path();
PlayerSettings load_player_settings(const std::filesystem::path&, PlayerSettings defaults);
void save_player_settings(const std::filesystem::path&, const PlayerSettings&);
void save_player_json(const std::filesystem::path&, const nlohmann::json&);
// Shared codecs for the desktop host's two Audio localStorage objects.
bool apply_host_audio_master(const nlohmann::json&, PlayerSettings&);
bool apply_host_audio_mix(const nlohmann::json&, PlayerSettings&);
[[nodiscard]] float game_world_gain(const PlayerSettings&, float legacy_sfx = 1.f);

// physical-keys-v1: what is printed on the key in the player's layout (av::key_print, set by the client); 0 = use the name below.
inline char (*hud_key_print)(unsigned) noexcept = nullptr;

[[nodiscard]] inline std::string hud_keybind_label(
    const nlohmann::json& binds, std::string_view action, std::string_view fallback)
{
    const auto it = binds.find(std::string(action));
    if (it == binds.end() || !it->is_array() || it->empty()) return std::string(fallback);
    // hud-keys-v1: the first key that is set (primary may be cleared with only the secondary bound).
    unsigned vk = 0;
    for (const auto& key : *it) {
        vk = key.is_number_unsigned() ? key.get<unsigned>()
           : key.is_number_integer()  ? static_cast<unsigned>(std::max(0, key.get<int>()))
                                      : 0u;
        if (vk != 0) break;
    }
    if (vk == 0) return std::string(fallback);
    if (const char print = hud_key_print ? hud_key_print(vk) : char{0}) return std::string(1, print);
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) {
        return std::string(1, static_cast<char>(vk));
    }
    switch (vk) {
    case 0x01: return "M1";
    case 0x02: return "M2";
    case 0x04: return "M3";
    case 0x05: return "M4";
    case 0x06: return "M5";
    case 255: return "WU";
    case 256: return "WD";
    case 0x09: return "TAB";
    case 0x20: return "SPC";
    case 0xA0:
    case 0x10: return "SHF";
    case 0xA2:
    case 0x11: return "CTL";
    case 0xA4:
    case 0x12: return "ALT";
    case 0xC0: return "~";
    case 0xBD: return "-";
    case 0xBB: return "=";
    default: return std::string(fallback);
    }
}

}
