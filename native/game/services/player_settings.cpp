#include "player_settings.hpp"

#include "av/core/json.hpp"
#include "../../engine/render/viewmodel/glow_math.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shlobj.h>

#include <cmath>
#include <algorithm>
#include <array>
#include <fstream>
#include <system_error>

namespace aimval {
namespace fs = std::filesystem;
using nlohmann::json;
namespace {

template<class T>
void read(const json& doc, const char* key, T& value)
{
    if (const auto it = doc.find(key); it != doc.end()) {
        try {
            value = it->get<T>();
        } catch (const json::exception&) {
            // Retain the default for a field written with a different type.
        }
    }
}

template<class T>
void read_range(const json& doc, const char* key, T& value, T low, T high)
{
    const auto it = doc.find(key);
    if (it != doc.end() && it->is_number() &&
        (!std::is_integral_v<T> || it->is_number_integer())) {
        const auto number = it->get<double>();
        if (std::isfinite(number) && number >= low && number <= high) {
            value = static_cast<T>(number);
        }
    }
}

float audio_gain(double value)
{
    return std::isfinite(value)
        ? static_cast<float>(std::round(std::clamp(value, 0.0, 1.0) * 100.0) / 100.0) : 1.f;
}

void read_tracer_look(const json& doc, TracerLook& look)
{
    read(doc, "enabled", look.enabled);
    std::string color;
    read(doc, "color", color);
    if (valid_tracer_color(color)) look.color = color;
    for (const auto& range : tracer_ranges) {
        const auto it = doc.find(range.key);
        if (it != doc.end() && it->is_number() && std::isfinite(it->get<double>())) {
            look.*range.value = std::clamp(it->get<double>(), range.min, range.max);
        }
    }
    read_range(doc, "frequency", look.frequency, 1, 10);
    read(doc, "random", look.random);
}

void read_angle_aids(const json& doc, AngleAidSettings& aids)
{
    read(doc, "killOrder", aids.kill_order);
    read(doc, "aimLine", aids.height_tick);
    read(doc, "headLines", aids.wall_lines);
    read(doc, "nextBotXray", aids.next_bot_xray);
    read(doc, "minimapBots", aids.minimap_bots);
}

json write_angle_aids(const AngleAidSettings& aids)
{
    return {{"killOrder", aids.kill_order}, {"aimLine", aids.height_tick},
            {"headLines", aids.wall_lines}, {"nextBotXray", aids.next_bot_xray},
            {"minimapBots", aids.minimap_bots}};
}

json write_tracer_look(const TracerLook& look, bool shooter)
{
    json doc{{"enabled", look.enabled}, {"color", look.color}};
    for (const auto& range : tracer_ranges) {
        if (shooter || range.value != &TracerLook::chance) doc[range.key] = look.*range.value;
    }
    if (shooter) {
        doc["frequency"] = look.frequency;
        doc["random"] = look.random;
    }
    return doc;
}

}

fs::path player_settings_path()
{
    const auto appdata = _wgetenv(L"APPDATA");
    if (!appdata || !*appdata) {
        // odd-pcs-v1: some PCs start programs without APPDATA; Windows still knows the folder.
        wchar_t* known = nullptr;
        const auto found = SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &known);
        const fs::path folder = SUCCEEDED(found) && known ? fs::path(known) : fs::path();
        CoTaskMemFree(known);
        if (folder.empty()) throw std::runtime_error("APPDATA is unavailable");
        return folder / "AimVal" / "settings.json";
    }
    return fs::path(appdata) / "AimVal" / "settings.json";
}

bool apply_host_audio_master(const json& audio, PlayerSettings& settings)
{
    if (!audio.is_object() || !audio.contains("volume") || !audio["volume"].is_number() ||
        !std::isfinite(audio["volume"].get<double>())) return false;
    const bool enabled = !audio.contains("enabled") || !audio["enabled"].is_boolean() ||
                         audio["enabled"].get<bool>();
    settings.volume = enabled ? audio_gain(audio["volume"].get<double>()) : 0.f;
    if (audio.contains("hitSound") && audio["hitSound"].is_boolean())
        settings.hit_sound = audio["hitSound"].get<bool>();
    if (audio.contains("hitKit") && audio["hitKit"].is_string())
        settings.hit_kit = audio["hitKit"].get<std::string>();
    if (audio.contains("killSound") && audio["killSound"].is_boolean())
        settings.kill_sound = audio["killSound"].get<bool>();
    return true;
}

bool apply_host_audio_mix(const json& mix, PlayerSettings& settings)
{
    if (!mix.is_object()) return false;
    const auto gain = [&](const char* key) -> std::optional<float> {
        const auto it = mix.find(key);
        if (it == mix.end() || !it->is_number() || !std::isfinite(it->get<double>()))
            return std::nullopt;
        return audio_gain(it->get<double>() / 100.0);
    };
    // Never migrate the old own-shot "gun" field into the shared world level. It remains
    // stored untouched by the menu, but could have been zero while other sounds were audible.
    if (const auto world = gain("world")) settings.world_volume = *world;
    if (const auto kill = gain("kill")) settings.kill_volume = *kill; // training feedback
    return true;
}

float game_world_gain(const PlayerSettings& settings, float legacy_sfx)
{
    // One world control, not the product of two historical controls.
    return audio_gain(settings.world_volume.value_or(legacy_sfx));
}

PlayerSettings load_player_settings(const fs::path& path, PlayerSettings value)
{
    if (!fs::exists(path)) {
        return value;
    }
    const auto doc = av::read_json(path);
    read_range(doc, "sensitivity", value.sensitivity, .001, 10.);
    read_range(doc, "ads", value.ads, .01, 10.);
    read_range(doc, "scope", value.scope, .01, 10.);
    read_range(doc, "dpi", value.dpi, 1, 100000);
    read_range(doc, "monitor", value.monitor, 1, 64);
    read_range(doc, "cap", value.cap, 0, 10000);
    read_range(doc, "maxFpsBackground", value.max_fps_background, 1, 10000);
    read(doc, "limitFpsBackground", value.limit_fps_background);
    read_range(doc, "reflex", value.reflex, 0, 2);
    read_range(doc, "anti_aliasing", value.anti_aliasing, 0, 3);
    int filtering = value.anisotropic_filtering;
    read_range(doc, "anisotropic_filtering", filtering, 1, 16);
    if (filtering == 1 || filtering == 2 || filtering == 4 || filtering == 8 || filtering == 16) {
        value.anisotropic_filtering = filtering;
    }
    read_range(doc, "rank", value.rank, 0, 8);
    read(doc, "duelMap", value.duel_map);
    read(doc, "duelWeapon", value.duel_weapon);
    read_range(doc, "duelBotRank", value.duel_bot_rank, 0, 8);
    read_range(doc, "duelColor", value.duel_color, 0, 7);
    read(doc, "movementRuleset", value.movement_ruleset);
    if (!valid_movement_ruleset(value.movement_ruleset)) {
        value.movement_ruleset = "valorant";
    }
    read(doc, "kayoTint", value.kayo_tint);
    read_range(doc, "enemy_highlight", value.enemy_highlight, 0, 3);
    read(doc, "enemy_highlight_enabled", value.enemy_highlight_enabled);
    read_range(doc, "enemy_highlight_width", value.enemy_highlight_width, 0.5f, 2.0f);
    read_range(doc, "enemy_highlight_strength", value.enemy_highlight_strength, 0.0f, 1.0f);
    read(doc, "enemy_highlight_far_widen", value.enemy_highlight_far_widen);
    if (const auto it = doc.find("enemy_highlight_hex"); it != doc.end()) {
        if (it->is_string()) value.enemy_highlight_hex = it->get<std::string>();
        else if (it->is_null()) value.enemy_highlight_hex.reset();
    }
    read_range(doc, "volume", value.volume, 0.f, 1.f);
    if (const auto world = doc.find("worldVolume"); world != doc.end() && world->is_number() &&
        std::isfinite(world->get<double>()) && world->get<double>() >= 0.0 && world->get<double>() <= 1.0)
        value.world_volume = audio_gain(world->get<double>());
    read_range(doc, "killVolume", value.kill_volume, 0.f, 1.f);
    value.volume = audio_gain(value.volume);
    value.kill_volume = audio_gain(value.kill_volume);
    read_range(doc, "announcerVolume", value.announcer_volume, 0.f, 1.f);
    read(doc, "borderless", value.borderless);
    read(doc, "show_network_rtt", value.show_network_rtt);
    read(doc, "show_packet_loss", value.show_packet_loss);
    std::string graph_mode;
    read(doc, "shootingErrorGraph", graph_mode);
    const auto graph = std::ranges::find(shot_graph_mode_names, graph_mode);
    if (graph != shot_graph_mode_names.end()) {
        value.shot_graph = static_cast<ShotGraphMode>(graph - shot_graph_mode_names.begin());
    }
    if (const auto aids = doc.find("angleAids"); aids != doc.end()) {
        if (const auto easy = aids->find("easy"); easy != aids->end())
            read_angle_aids(*easy, value.easy_angle_aids);
        if (const auto other = aids->find("other"); other != aids->end())
            read_angle_aids(*other, value.angle_aids);
    }
    read_range(doc, "network_buffering", value.network_buffering, 0, 2);
    read(doc, "threaded", value.threaded);
    read(doc, "ads_toggle", value.ads_toggle);
    read(doc, "scope_zoom_key_only", value.scope_zoom_key_only);
    read(doc, "crouch_toggle", value.crouch_toggle);
    read(doc, "skip_death_cam", value.skip_death_cam); // skip-death-anim-v1
    read_range(doc, "scroll_jump", value.scroll_jump, 0, 3);
    read(doc, "scroll_cycle", value.scroll_cycle);
    read(doc, "left_handed", value.left_handed);
    read(doc, "viewmodel_fov", value.viewmodel_fov);
    if (!(value.viewmodel_fov >= 60.f && value.viewmodel_fov <= 130.f)) value.viewmodel_fov = 70.f;
    read(doc, "invert_mouse_y", value.invert_mouse_y);
    read(doc, "raw_input_buffer", value.raw_input_buffer);
    read(doc, "default_to_walk", value.default_to_walk);
    read(doc, "viewmodel_visible", value.viewmodel_visible);
    read(doc, "bullet_holes", value.bullet_holes);
    if (value.bullet_holes != "off" && value.bullet_holes != "game" && value.bullet_holes != "tinted") {
        value.bullet_holes = "game";
    }
    read(doc, "bullet_hole_tint", value.bullet_hole_tint);
    read_range(doc, "bullet_hole_scale", value.bullet_hole_scale, 0.5f, 2.0f);
    read_range(doc, "bullet_hole_seconds", value.bullet_hole_seconds, 0.5f, 5.0f);
    read(doc, "hit_bursts", value.hit_bursts);
    read(doc, "target_pulse", value.target_pulse);
    if (const auto it = doc.find("ball_color"); it != doc.end()) {
        if (it->is_string()) value.ball_color = it->get<std::string>();
        else if (it->is_null()) value.ball_color.reset();
    }
    read(doc, "flash_look", value.flash_look);
    if (value.flash_look != "full" && value.flash_look != "soft" && value.flash_look != "flat") {
        value.flash_look = "full";
    }
    read_range(doc, "flash_soft_luma", value.flash_soft_luma, 0.1f, 0.65f);
    read_range(doc, "minimap_size", value.minimap_size, 140, 320);
    read_range(doc, "minimap_zoom", value.minimap_zoom, 1.0f, 5.0f);
    read(doc, "minimap_rotates", value.minimap_rotates);
    read(doc, "minimap_centered", value.minimap_centered);
    read(doc, "minimap_vision_cones", value.minimap_vision_cones);
    read(doc, "minimap_region_names", value.minimap_region_names);
    read(doc, "hit_sound", value.hit_sound);
    read(doc, "kill_sound", value.kill_sound);
    read(doc, "killBanner", value.killBanner);
    if (const auto it = doc.find("bulletTracers"); it != doc.end() && it->is_object()) {
        read(*it, "enabled", value.tracers.enabled);
        std::string mode;
        read(*it, "mode", mode);
        value.tracers.custom = mode == "custom";
        if (const auto player = it->find("player"); player != it->end())
            read_tracer_look(*player, value.tracers.player);
        if (const auto enemy = it->find("enemy"); enemy != it->end())
            read_tracer_look(*enemy, value.tracers.enemy);
        if (const auto skins = it->find("skins"); skins != it->end()) {
            for (std::size_t i = 0; i < value.tracers.skins.size(); ++i) {
                if (const auto skin = skins->find(tracer_skins[i].id); skin != skins->end())
                    read_tracer_look(*skin, value.tracers.skins[i]);
            }
        }
    }
    if (const auto it = doc.find("headshotEffect"); it != doc.end() && it->is_string()) {
        value.headshot_effect = parse_headshot_effect(it->get_ref<const std::string&>());
    }
    read(doc, "valorant_lighting", value.valorant_lighting);
    // port: app/video-settings.js:101-105 @91eb5be; retain old Skybox choices once.
    if (const auto it = doc.find(sky_background_key); it != doc.end()) {
        if (it->is_string()) value.skybox = it->get_ref<const std::string&>() != "original";
    } else {
        read(doc, "skybox", value.skybox);
    }
    if (const auto viewmodel = doc.find("viewmodel");
        viewmodel != doc.end() && viewmodel->is_object()) {
        read(*viewmodel, "kayo_arms", value.kayo_arms);
    }
    if (const auto video = doc.find("video"); video != doc.end() && video->is_object()) {
        read(*video, "ssao", value.ssao);
        read(*video, "map_vfx", value.map_vfx);
        if (const auto glow = video->find("weapon_glow"); glow != video->end()) {
            value.weapon_glow = av::glow::parse_level(*glow).value_or(value.weapon_glow);
        }
        read(*video, "first_person_legs", value.first_person_legs);
        read_range(*video, "legs_fov", value.legs_fov, 0, 120);
        if (value.legs_fov < 80) value.legs_fov = 0;
        read_range(*video, "legs_offset_cm", value.legs_offset_cm, 8, 24);
        read_range(*video, "map_vfx_density", value.map_vfx_density, 0.0f, 1.0f);
        std::string lamps;
        read(*video, "map_lamps", lamps);
        if (lamps == "few") {
            value.few_map_lamps = true;
        } else if (lamps == "all") {
            value.few_map_lamps = false;
        }
        std::string textures;
        read(*video, "map_textures", textures);
        if (textures == "flat") {
            value.flat_map_textures = true;
        } else if (textures == "normal") {
            value.flat_map_textures = false;
        }
        read(*video, "map_culling", value.map_culling);
        read(*video, "bot_ragdoll", value.bot_ragdoll);
        read(*video, "smooth_aim", value.smooth_aim);
        std::string ui_mode;
        read(*video, "interface_mode", ui_mode);
        if (ui_mode == "performance" || ui_mode == "enhanced") {
            value.interface_mode = parse_interface_mode(ui_mode);
        }
        std::string preset;
        read(*video, "graphics_preset", preset);
        if (const auto parsed = parse_graphics_preset(preset)) {
            value.graphics_preset = *parsed;
        }
        if (const auto prev = video->find("compat_prev"); prev != video->end() && prev->is_object()) {
            CompatPrevious cp;
            read(*prev, "map_culling", cp.map_culling);
            std::string prev_ui;
            read(*prev, "interface_mode", prev_ui);
            if (prev_ui == "performance" || prev_ui == "enhanced") {
                cp.interface_mode = parse_interface_mode(prev_ui);
            }
            read_range(*prev, "anti_aliasing", cp.anti_aliasing, 0, 3);
            read(*prev, "few_map_lamps", cp.few_map_lamps);
            value.compat_prev = cp;
        }
        double render_scale = value.render_scale;
        read_range(*video, "render_scale", render_scale, .25, 2.);
        value.render_scale = valid_render_scale(render_scale) ? render_scale : render_scale_default;
        std::string counter;
        read(*video, "performance_counter", counter);
        if (const auto choice = std::ranges::find(performance_counter_names, counter);
            choice != performance_counter_names.end()) {
            value.performance_counter = static_cast<int>(choice - performance_counter_names.begin());
        }
        value.performance_counter = std::clamp(value.performance_counter, 0, 2);
    }
    // An old Potato save becomes the separate choices once, as upstream
    // video-settings.js:40-43 migrates aim-potato-v1.
    bool potato = false;
    read(doc, "potato", potato);
    if (!potato) {
        read(doc, "potatoMode", potato);
    }
    if (!potato) {
        if (const auto video = doc.find("video"); video != doc.end() && video->is_object()) {
            read(*video, "potato", potato);
        }
    }
    if (potato) {
        const auto split = video_split_from_potato(video_split_settings(value));
        value.few_map_lamps = split.few_map_lamps;
        value.map_culling = split.map_culling;
        value.anti_aliasing = 0;
        value.interface_mode = InterfaceMode::performance;
    }
    read(doc, "favorites", value.favorites);
    if (const auto it = doc.find("crosshair"); it != doc.end() && it->is_object()) {
        value.crosshair = *it;
    }
    if (const auto it = doc.find("binds"); it != doc.end() && it->is_object()) {
        for (auto& [action, keys] : value.binds.items()) {
            const auto entry = it->find(action);
            if (action != "exit" && entry != it->end() && entry->is_array() &&
                entry->size() <= 2 && std::ranges::all_of(*entry, [](const json& key) {
                    return key.is_number_integer() && key >= 0 && key <= 256;
                })) {
                keys = *entry;
            }
        }
    }
    return value;
}

void save_player_settings(const fs::path& path, const PlayerSettings& value)
{
    json tracer_skins_json = json::object();
    for (std::size_t i = 0; i < value.tracers.skins.size(); ++i)
        tracer_skins_json[tracer_skins[i].id] = write_tracer_look(value.tracers.skins[i], false);
    json video_json{
        {"ssao", value.ssao},
        {"map_vfx", value.map_vfx},
        {"weapon_glow", value.weapon_glow},
        {"first_person_legs", value.first_person_legs},
        {"legs_fov", value.legs_fov},
        {"legs_offset_cm", value.legs_offset_cm},
        {"map_vfx_density", value.map_vfx_density},
        {"map_lamps", value.few_map_lamps ? "few" : "all"},
        {"map_textures", value.flat_map_textures ? "flat" : "normal"},
        {"map_culling", value.map_culling},
        {"bot_ragdoll", value.bot_ragdoll},
        {"smooth_aim", value.smooth_aim},
        {"render_scale", value.render_scale},
        {"performance_counter", performance_counter_names[
            static_cast<std::size_t>(std::clamp(value.performance_counter, 0, 2))]},
        {"interface_mode", interface_mode_name(value.interface_mode)},
        {"graphics_preset", graphics_preset_name(effective_graphics_preset(value))}
    };
    if (value.compat_prev) {
        video_json["compat_prev"] = {
            {"map_culling", value.compat_prev->map_culling},
            {"interface_mode", interface_mode_name(value.compat_prev->interface_mode)},
            {"anti_aliasing", value.compat_prev->anti_aliasing},
            {"few_map_lamps", value.compat_prev->few_map_lamps},
        };
    }
    const json doc{
        {"sensitivity", value.sensitivity}, {"ads", value.ads}, {"scope", value.scope},
        {"dpi", value.dpi}, {"monitor", value.monitor}, {"cap", value.cap},
        {"limitFpsBackground", value.limit_fps_background},
        {"maxFpsBackground", value.max_fps_background},
        {"reflex", value.reflex}, {"borderless", value.borderless},
        {"show_network_rtt", value.show_network_rtt}, {"show_packet_loss", value.show_packet_loss},
        {"shootingErrorGraph", shot_graph_mode_names[static_cast<std::size_t>(value.shot_graph)]},
        {"angleAids", {{"easy", write_angle_aids(value.easy_angle_aids)},
                       {"other", write_angle_aids(value.angle_aids)}}},
        {"network_buffering", value.network_buffering},
        {"anti_aliasing", value.anti_aliasing},
        {"anisotropic_filtering", value.anisotropic_filtering},
        {"valorant_lighting", value.valorant_lighting},
        {std::string(sky_background_key), value.skybox ? "autumn" : "original"},
        {"viewmodel", {{"kayo_arms", value.kayo_arms}}},
        {"video", std::move(video_json)},
        {"threaded", value.threaded}, {"ads_toggle", value.ads_toggle},
        {"scope_zoom_key_only", value.scope_zoom_key_only},
        {"crouch_toggle", value.crouch_toggle},
        {"skip_death_cam", value.skip_death_cam},
        {"scroll_jump", value.scroll_jump}, {"scroll_cycle", value.scroll_cycle},
        {"left_handed", value.left_handed},
        {"viewmodel_fov", value.viewmodel_fov},
        {"invert_mouse_y", value.invert_mouse_y},
        {"raw_input_buffer", value.raw_input_buffer},
        {"default_to_walk", value.default_to_walk},
        {"viewmodel_visible", value.viewmodel_visible},
        {"bullet_holes", value.bullet_holes},
        {"bullet_hole_tint", value.bullet_hole_tint},
        {"bullet_hole_scale", value.bullet_hole_scale},
        {"bullet_hole_seconds", value.bullet_hole_seconds},
        {"hit_bursts", value.hit_bursts},
        {"target_pulse", value.target_pulse},
        {"ball_color", value.ball_color ? json(*value.ball_color) : json(nullptr)},
        {"flash_look", value.flash_look},
        {"flash_soft_luma", value.flash_soft_luma},
        {"minimap_size", value.minimap_size},
        {"minimap_zoom", value.minimap_zoom},
        {"minimap_rotates", value.minimap_rotates},
        {"minimap_centered", value.minimap_centered},
        {"minimap_vision_cones", value.minimap_vision_cones},
        {"minimap_region_names", value.minimap_region_names},
        {"hit_sound", value.hit_sound},
        {"kill_sound", value.kill_sound},
        {"killBanner", value.killBanner},
        {"bulletTracers", {{"enabled", value.tracers.enabled},
                           {"mode", value.tracers.custom ? "custom" : "original"},
                           {"player", write_tracer_look(value.tracers.player, true)},
                           {"enemy", write_tracer_look(value.tracers.enemy, true)},
                           {"skins", std::move(tracer_skins_json)}}},
        {"headshotEffect", headshot_effect_name(value.headshot_effect)},
        {"volume", audio_gain(value.volume)},
        {"worldVolume", value.world_volume ? json(audio_gain(*value.world_volume)) : json(nullptr)},
        {"killVolume", audio_gain(value.kill_volume)}, {"rank", value.rank},
        {"announcerVolume", value.announcer_volume},
        {"duelMap", value.duel_map}, {"duelWeapon", value.duel_weapon},
        {"duelBotRank", value.duel_bot_rank},
        {"duelColor", value.duel_color},
        {"movementRuleset", value.movement_ruleset},
        {"kayoTint", value.kayo_tint},
        {"enemy_highlight", value.enemy_highlight},
        {"enemy_highlight_enabled", value.enemy_highlight_enabled},
        {"enemy_highlight_width", value.enemy_highlight_width},
        {"enemy_highlight_strength", value.enemy_highlight_strength},
        {"enemy_highlight_far_widen", value.enemy_highlight_far_widen},
        {"enemy_highlight_hex", value.enemy_highlight_hex ? json(*value.enemy_highlight_hex) : json(nullptr)},
        {"favorites", value.favorites}, {"crosshair", value.crosshair}, {"binds", value.binds},
    };
    save_player_json(path, doc);
}

void save_player_json(const fs::path& path, const json& doc)
{
    fs::create_directories(path.parent_path());
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    try {
        std::ofstream stream(temp, std::ios::binary);
        stream << doc.dump(2) << '\n';
        stream.close();
        if (!stream) {
            throw std::runtime_error("Cannot write " + path.filename().string());
        }
        if (!MoveFileExW(temp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            throw std::system_error(GetLastError(), std::system_category(),
                                    "Cannot replace " + path.filename().string());
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}

}
