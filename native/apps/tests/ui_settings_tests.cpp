#include "player_settings.hpp"
#include "ui_preferences.hpp"
#include "crouch_toggle.hpp"
#include "scroll_input.hpp"
#include "valorant_import.hpp"
#include "av/core/json.hpp"
#include "av/platform/window.hpp"

#include <doctest/doctest.h>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;
using namespace aimval;

TEST_CASE("UI preferences preserve every shipped language and fall back on unknown codes")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "ui-language/settings.ui.json";
    fs::create_directories(path.parent_path());
    for (auto code : {"en", "ko", "ja", "zh", "ru", "pt-BR", "unknown"}) {
        UiPreferences ui;
        ui.language = code;
        save_ui_preferences(path, ui);
        const auto expected = std::string_view(code) == "unknown" ? "en" : code;
        CHECK(load_ui_preferences(path).language == expected);
    }
}

TEST_CASE("Audio preferences keep master and shared world percentages, not legacy own-shot muting")
{
    PlayerSettings settings{};
    const auto legacy = nlohmann::json{{"gun", 10}, {"kill", 145}, {"other", true}};
    const auto saved = legacy;
    REQUIRE(apply_host_audio_mix(legacy, settings));
    CHECK(game_world_gain(settings) == doctest::Approx(1));
    CHECK(settings.kill_volume == doctest::Approx(1));
    CHECK(legacy == saved);
    REQUIRE(apply_host_audio_mix({{"gun", 0}, {"world", 37.4}, {"kill", 1}}, settings));
    CHECK(game_world_gain(settings) == doctest::Approx(.37));
    CHECK(game_world_gain(settings, 0) == doctest::Approx(.37)); // host explicit overrides old native SFX
    CHECK(settings.kill_volume == doctest::Approx(.01));
    REQUIRE(apply_host_audio_mix({{"world", 0}, {"kill", 73}}, settings));
    CHECK(game_world_gain(settings, .25f) == doctest::Approx(0));
    CHECK(settings.kill_volume == doctest::Approx(.73));
    REQUIRE(apply_host_audio_mix({{"gun", 0}, {"world", "bad"}, {"kill", nullptr}}, settings));
    CHECK(game_world_gain(settings) == doctest::Approx(0)); // invalid layer does not erase explicit baseline
    CHECK(settings.kill_volume == doctest::Approx(.73));
    REQUIRE(apply_host_audio_mix({{"world", 42}}, settings));
    CHECK(game_world_gain(settings) == doctest::Approx(.42));
    CHECK(settings.kill_volume == doctest::Approx(.73)); // absent host kill preserves native feedback
    CHECK_FALSE(apply_host_audio_mix(nlohmann::json::array(), settings));

    REQUIRE(apply_host_audio_master({{"volume", .374}, {"enabled", true}, {"hitSound", false},
                                     {"killSound", true}}, settings));
    CHECK(settings.volume == doctest::Approx(.37));
    CHECK_FALSE(settings.hit_sound);
    CHECK(settings.kill_sound);
    REQUIRE(apply_host_audio_master({{"volume", .37}, {"enabled", false}}, settings));
    CHECK(settings.volume == doctest::Approx(0));
    CHECK_FALSE(apply_host_audio_master({{"volume", "none"}}, settings));
    CHECK(settings.volume == doctest::Approx(0));

    const auto path = fs::path(AV_TEST_SCRATCH) / "audio-percent/settings.json";
    fs::create_directories(path.parent_path());
    std::ofstream(path) << R"({"volume":0.53,"gunVolume":0.1})";
    auto loaded = load_player_settings(path, {});
    CHECK(loaded.volume == doctest::Approx(.53));
    CHECK_FALSE(loaded.world_volume.has_value());
    CHECK(game_world_gain(loaded) == doctest::Approx(1)); // old own-shot level is not a world level
    CHECK(game_world_gain(loaded, .25f) == doctest::Approx(.25));
    CHECK(game_world_gain(loaded, 0) == doctest::Approx(0));
    REQUIRE(apply_host_audio_mix({{"gun", 10}}, loaded)); // old web config cannot erase native SFX
    CHECK(game_world_gain(loaded, .25f) == doctest::Approx(.25));
    save_player_settings(path, loaded);
    CHECK_FALSE(load_player_settings(path, {}).world_volume.has_value());
    loaded.world_volume = .374f;
    loaded.kill_volume = .019f;
    loaded.volume = .57f;
    save_player_settings(path, loaded);
    loaded = load_player_settings(path, {});
    CHECK(game_world_gain(loaded, .25f) == doctest::Approx(.37));
    CHECK(loaded.kill_volume == doctest::Approx(.02));
    CHECK(loaded.volume == doctest::Approx(.57));
}

TEST_CASE("Sky background migrates once and persists upstream choices")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "sky-background/settings.json";
    fs::create_directories(path.parent_path());
    std::ofstream(path) << "{}";
    CHECK(load_player_settings(path, {}).skybox);
    for (bool old : {false, true}) {
        std::ofstream(path) << (old ? R"({"skybox":true})" : R"({"skybox":false})");
        auto settings = load_player_settings(path, {});
        CHECK(settings.skybox == old);
        save_player_settings(path, settings);
        const auto doc = av::read_json(path);
        CHECK_FALSE(doc.contains("skybox"));
        CHECK(doc.at("aim-sky-background-v1") == (old ? "autumn" : "original"));
        CHECK(load_player_settings(path, {}).skybox == old);
    }
    std::ofstream(path) << R"({"skybox":false,"aim-sky-background-v1":"autumn"})";
    CHECK(load_player_settings(path, {}).skybox);
    std::ofstream(path) << R"({"skybox":true,"aim-sky-background-v1":"original"})";
    CHECK_FALSE(load_player_settings(path, {}).skybox);
}

TEST_CASE("Headshot effect setting defaults parses and persists")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "headshot-effect/settings.json";
    PlayerSettings settings;
    CHECK(settings.headshot_effect == HeadshotEffect::flash);
    CHECK(parse_headshot_effect("blood") == HeadshotEffect::blood);
    CHECK(parse_headshot_effect("Blood") == HeadshotEffect::flash);
    CHECK(parse_headshot_effect("") == HeadshotEffect::flash);
    settings.headshot_effect = HeadshotEffect::blood;
    save_player_settings(path, settings);
    CHECK(load_player_settings(path, {}).headshot_effect == HeadshotEffect::blood);
    settings.headshot_effect = HeadshotEffect::flash;
    save_player_settings(path, settings);
    CHECK(load_player_settings(path, {}).headshot_effect == HeadshotEffect::flash);
}

TEST_CASE("Player settings persist independently of application defaults")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "menu-settings/settings.json";
    PlayerSettings settings;
    CHECK(settings.ads_toggle);
    CHECK_FALSE(settings.scope_zoom_key_only);
    CHECK_FALSE(scope_zoom_key_bound(settings));
    CHECK_FALSE(settings.crouch_toggle);
    CHECK(settings.scroll_jump == 0);
    CHECK_FALSE(settings.scroll_cycle);
    settings.sensitivity = .32;
    settings.ads = .9;
    settings.scope = 1.2;
    settings.dpi = 1600;
    settings.monitor = 2;
    settings.cap = 480;
    settings.reflex = 2;
    settings.anti_aliasing = 3;
    settings.anisotropic_filtering = 16;
    settings.borderless = false;
    settings.threaded = false;
    settings.ads_toggle = false;
    settings.scope_zoom_key_only = true;
    settings.crouch_toggle = true;
    settings.scroll_jump = 3;
    settings.scroll_cycle = true;
    settings.volume = 0;
    settings.announcer_volume = .35f;
    settings.rank = 8;
    settings.duel_map = "random";
    settings.duel_weapon = "random-Mid";
    settings.duel_bot_rank = 6;
    settings.duel_color = 5;
    settings.movement_ruleset = "upstream";
    settings.enemy_highlight = 2;
    settings.favorites = {"drill-one"};
    settings.crosshair["centerDot"] = true;
    settings.binds = {{"jump", {70, 0}}, {"adsZoom2", {0, 86}}};
    save_player_settings(path, settings);
    PlayerSettings defaults;
    defaults.binds = {{"jump", {32}}, {"adsZoom2", {0, 0}}, {"exit", {27}}};
    const auto loaded = load_player_settings(path, defaults);
    CHECK(loaded.sensitivity == .32);
    CHECK(loaded.ads == .9);
    CHECK(loaded.scope == 1.2);
    CHECK(loaded.dpi == 1600);
    CHECK(loaded.monitor == 2);
    CHECK(loaded.cap == 480);
    CHECK(loaded.reflex == 2);
    CHECK(loaded.anti_aliasing == 3);
    CHECK(loaded.anisotropic_filtering == 16);
    CHECK_FALSE(loaded.borderless);
    CHECK_FALSE(loaded.threaded);
    CHECK_FALSE(loaded.ads_toggle);
    CHECK(loaded.scope_zoom_key_only);
    CHECK(scope_zoom_key_bound(loaded));
    CHECK(loaded.crouch_toggle);
    CHECK(loaded.scroll_jump == 3);
    CHECK(loaded.scroll_cycle);
    CHECK(loaded.volume == 0);
    CHECK(loaded.announcer_volume == doctest::Approx(.35f));
    CHECK(loaded.rank == 8);
    CHECK(loaded.duel_map == "random");
    CHECK(loaded.duel_weapon == "random-Mid");
    CHECK(loaded.duel_bot_rank == 6);
    CHECK(loaded.duel_color == 5);
    CHECK(loaded.movement_ruleset == "upstream");
    CHECK(loaded.enemy_highlight == 2);
    CHECK(loaded.favorites == settings.favorites);
    CHECK(loaded.crosshair == settings.crosshair);
    CHECK(loaded.binds.at("jump") == settings.binds.at("jump"));
    CHECK(loaded.binds.at("exit") == defaults.binds.at("exit"));
    std::ofstream(path) << R"({"sensitivity":"bad","cap":-1,"enemy_highlight":5,"duelColor":9,"movementRuleset":"bogus","binds":{"jump":[-1]}})";
    const auto damaged = load_player_settings(path, defaults);
    CHECK(damaged.sensitivity == defaults.sensitivity);
    CHECK(damaged.cap == defaults.cap);
    CHECK(damaged.duel_map == defaults.duel_map);
    CHECK(damaged.duel_weapon == defaults.duel_weapon);
    CHECK(damaged.duel_bot_rank == defaults.duel_bot_rank);
    CHECK(damaged.duel_color == defaults.duel_color);
    CHECK(damaged.movement_ruleset == defaults.movement_ruleset);
    CHECK(damaged.enemy_highlight == defaults.enemy_highlight);
    CHECK(damaged.binds == defaults.binds);
}

TEST_CASE("Scroll jump modes and weapon cycling split the wheel directions")
{
    // Off never jumps; Up and Down use one direction; Both uses either.
    CHECK_FALSE(scroll_action(1, 0, false).jump);
    CHECK(scroll_action(1, 1, false).jump);
    CHECK_FALSE(scroll_action(-1, 1, false).jump);
    CHECK(scroll_action(-2, 2, false).jump);
    CHECK_FALSE(scroll_action(1, 2, false).jump);
    CHECK(scroll_action(1, 3, false).jump);
    CHECK(scroll_action(-1, 3, false).jump);
    CHECK_FALSE(scroll_action(0, 3, true).jump);
    // Cycling is off by default and never takes a direction already used for jumping.
    CHECK(scroll_action(-1, 0, false).cycle == 0);
    CHECK(scroll_action(-1, 0, true).cycle == 1);
    CHECK(scroll_action(1, 0, true).cycle == -1);
    CHECK(scroll_action(1, 1, true).cycle == 0);
    CHECK(scroll_action(-1, 1, true).cycle == 1);
    CHECK(scroll_action(-1, 3, true).cycle == 0);
    // Slots wrap and skip empty ones.
    const auto all = [](int) { return true; };
    const auto no_secondary = [](int slot) { return slot != 1; };
    CHECK(cycle_slot(0, 1, 3, all) == 1);
    CHECK(cycle_slot(2, 1, 3, all) == 0);
    CHECK(cycle_slot(0, -1, 3, all) == 2);
    CHECK(cycle_slot(0, 1, 3, no_secondary) == 2);
    CHECK(cycle_slot(2, -1, 3, no_secondary) == 0);
    CHECK(cycle_slot(2, 1, 3, [](int slot) { return slot == 2; }) == 2);
}

TEST_CASE("Crouch toggle edge rule flips on press and returns raw key when off")
{
    bool last{}, toggled{};
    // Press/release/press: first press flips to true, release keeps true, second press flips to false.
    CHECK(crouch_toggle_step(true, true, last, toggled));   // rising edge, toggled=true
    CHECK(toggled);
    CHECK(crouch_toggle_step(true, false, last, toggled));  // no edge, returns toggled=true
    CHECK(toggled);
    CHECK_FALSE(crouch_toggle_step(true, true, last, toggled)); // rising edge, toggled=false
    CHECK_FALSE(toggled);
    // Holding the key does not flip again.
    CHECK_FALSE(crouch_toggle_step(true, true, last, toggled)); // no edge, returns toggled=false
    CHECK_FALSE(toggled);
    // Turning the setting off returns the raw held key and clears the state.
    CHECK_FALSE(crouch_toggle_step(false, false, last, toggled));
    CHECK_FALSE(toggled);
    CHECK(crouch_toggle_step(false, true, last, toggled));
    CHECK_FALSE(toggled);
    CHECK(crouch_toggle_step(false, true, last, toggled));
}

TEST_CASE("CLI movement ruleset override stays out of saved settings")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "movement-override/settings.json";
    PlayerSettings saved;
    saved.movement_ruleset = "upstream";
    save_player_settings(path, saved);
    const auto loaded = load_player_settings(path, {});

    // The launch flag changes this session only.
    CHECK(movement_ruleset_for_session(loaded, "valorant") == "valorant");
    CHECK(movement_ruleset_for_session(loaded, std::nullopt) == "upstream");
    CHECK(movement_ruleset_for_session(loaded, "bogus") == "upstream");

    // Menus saves its own settings, which the override never changes.
    save_player_settings(path, loaded);
    CHECK(load_player_settings(path, {}).movement_ruleset == "upstream");
}

TEST_CASE("Video settings accept only supported modes and preserve older defaults")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "video-settings/settings.json";
    for (bool enabled : {false, true}) {
        PlayerSettings settings;
        settings.valorant_lighting = enabled;
        settings.skybox = enabled;
        settings.show_network_rtt = enabled;
        settings.show_packet_loss = enabled;
        settings.map_vfx = enabled;
        settings.map_vfx_density = 0.52f;
        save_player_settings(path, settings);
        PlayerSettings defaults;
        defaults.valorant_lighting = !enabled;
        defaults.skybox = !enabled;
        defaults.show_network_rtt = !enabled;
        defaults.show_packet_loss = !enabled;
        defaults.map_vfx = !enabled;
        const auto loaded = load_player_settings(path, defaults);
        CHECK(loaded.valorant_lighting == enabled);
        CHECK(loaded.skybox == enabled);
        CHECK(loaded.show_network_rtt == enabled);
        CHECK(loaded.show_packet_loss == enabled);
        CHECK(loaded.map_vfx == enabled);
        CHECK(loaded.map_vfx_density == 0.52f);
    }
    for (int aa : {0, 1, 2, 3}) {
        for (int af : {1, 2, 4, 8, 16}) {
            PlayerSettings settings;
            settings.anti_aliasing = aa;
            settings.anisotropic_filtering = af;
            save_player_settings(path, settings);
            const auto loaded = load_player_settings(path, {});
            CHECK(loaded.anti_aliasing == aa);
            CHECK(loaded.anisotropic_filtering == af);
        }
    }
    for (const auto& bad : {"-1", "17", "3.5", "null", "true", "\"4\"", "{}"}) {
        std::ofstream(path) << "{\"anti_aliasing\":" << bad
                            << ",\"anisotropic_filtering\":" << bad << "}";
        const auto loaded = load_player_settings(path, {});
        CHECK(loaded.anti_aliasing == 0);
        CHECK(loaded.anisotropic_filtering == 1);
    }
    std::ofstream(path) << R"({"anisotropic_filtering":3})";
    CHECK(load_player_settings(path, {}).anisotropic_filtering == 1);
    CHECK(network_buffering_ticks(0) == 1);
    CHECK(network_buffering_ticks(1) == 2);
    CHECK(network_buffering_ticks(2) == 4);
    for (int mode : {0, 1, 2}) {
        PlayerSettings settings;
        settings.network_buffering = mode;
        save_player_settings(path, settings);
        CHECK(load_player_settings(path, {}).network_buffering == mode);
    }
    for (const auto& bad : {"-1", "3", "1.5", "null", "true", "\"1\""}) {
        std::ofstream(path) << "{\"network_buffering\":" << bad << "}";
        CHECK(load_player_settings(path, {}).network_buffering == 0);
    }
    std::ofstream(path) << "{}";
    const auto old = load_player_settings(path, {});
    CHECK(old.anti_aliasing == 0);
    CHECK(old.anisotropic_filtering == 1);
    CHECK(old.movement_ruleset == "valorant");
    CHECK_FALSE(old.valorant_lighting);
    CHECK(old.skybox);
    CHECK(old.limit_fps_background);
    CHECK(old.max_fps_background == 30);
    auto changed = old;
    changed.limit_fps_background = false;
    changed.max_fps_background = 60;
    save_player_settings(path, changed);
    const auto saved = load_player_settings(path, {});
    CHECK_FALSE(saved.limit_fps_background);
    CHECK(saved.max_fps_background == 60);
    CHECK(old.show_network_rtt);
    CHECK_FALSE(old.show_packet_loss);
}

TEST_CASE("Ambient occlusion round-trips and old shadow keys are dropped")
{
    // shadows-removed-v1: sun, cascade and agent shadows no longer exist.
    const auto path = fs::path(AV_TEST_SCRATCH) / "video-shadow-settings/settings.json";
    for (bool enabled : {false, true}) {
        PlayerSettings values;
        values.ssao = enabled;
        save_player_settings(path, values);
        PlayerSettings defaults;
        defaults.ssao = !enabled;
        CHECK(load_player_settings(path, defaults).ssao == enabled);
    }
    std::ofstream(path) << R"({"video":{"shadow_cascades":false,"sun_shadows":false,"agent_shadows":"blob","ssao":0}})";
    const auto loaded = load_player_settings(path, {});
    CHECK(loaded.ssao);
    save_player_settings(path, loaded);
    const auto video = av::read_json(path).at("video");
    CHECK_FALSE(video.contains("shadow_cascades"));
    CHECK_FALSE(video.contains("sun_shadows"));
    CHECK_FALSE(video.contains("agent_shadows"));
}

TEST_CASE("1.5.0 video split settings keep upstream defaults and migrate Potato")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "video-split-settings/settings.json";
    fs::create_directories(path.parent_path());
    CHECK(map_lamps_key == "aim-map-lamps-v1");
    CHECK(map_textures_key == "aim-map-textures-v1");
    CHECK(map_culling_key == "aim-map-culling-v1");
    CHECK(bot_ragdoll_key == "aim-bot-ragdoll-v1");
    CHECK(potato_key == "aim-potato-v1");

    std::ofstream(path) << "{}";
    const auto defaults = load_player_settings(path, {});
    CHECK_FALSE(defaults.few_map_lamps);
    CHECK_FALSE(defaults.flat_map_textures);
    CHECK(defaults.map_culling);
    CHECK(defaults.bot_ragdoll);
    const auto normal = video_split_effect(video_split_settings(defaults));
    CHECK(normal.point_lamps == 10);
    CHECK(normal.spot_lamps == 4);
    CHECK(normal.map_culling);
    CHECK_FALSE(normal.flat_textures);
    CHECK(normal.bot_ragdoll);

    for (const bool value : {false, true}) {
        PlayerSettings settings;
        settings.few_map_lamps = value;
        settings.flat_map_textures = value;
        settings.map_culling = value;
        settings.bot_ragdoll = value;
        save_player_settings(path, settings);
        const auto loaded = load_player_settings(path, {});
        CHECK(loaded.few_map_lamps == value);
        CHECK(loaded.flat_map_textures == value);
        CHECK(loaded.map_culling == value);
        CHECK(loaded.bot_ragdoll == value);
    }
    PlayerSettings saved;
    saved.few_map_lamps = true;
    saved.flat_map_textures = true;
    save_player_settings(path, saved);
    const auto doc = av::read_json(path);
    CHECK(doc.at("video").at("map_lamps") == "few");
    CHECK(doc.at("video").at("map_textures") == "flat");

    VideoSplitSettings few;
    few.few_map_lamps = true;
    const auto few_effect = video_split_effect(few);
    CHECK(few_effect.point_lamps == 2);
    CHECK(few_effect.spot_lamps == 0);
    VideoSplitSettings off;
    off.flat_map_textures = true;
    off.map_culling = false;
    off.bot_ragdoll = false;
    const auto off_effect = video_split_effect(off);
    CHECK(off_effect.flat_textures);
    CHECK_FALSE(off_effect.map_culling);
    CHECK_FALSE(off_effect.bot_ragdoll);

    for (const auto& potato : {R"({"potato":true})",
                               R"({"potatoMode":true})",
                               R"({"video":{"potato":true}})"}) {
        std::ofstream(path) << potato;
        const auto migrated = load_player_settings(path, {});
        CHECK(migrated.few_map_lamps);
        CHECK(migrated.map_culling);
        CHECK(migrated.bot_ragdoll);
        CHECK_FALSE(migrated.flat_map_textures);
        CHECK(migrated.anti_aliasing == 0);
        CHECK(migrated.interface_mode == InterfaceMode::performance);
    }
    std::ofstream(path) <<
        R"({"video":{"map_lamps":"bogus","map_textures":3,"map_culling":"off","bot_ragdoll":0}})";
    const auto invalid = load_player_settings(path, {});
    CHECK_FALSE(invalid.few_map_lamps);
    CHECK_FALSE(invalid.flat_map_textures);
    CHECK(invalid.map_culling);
    CHECK(invalid.bot_ragdoll);
}

TEST_CASE("Weapon glow setting defaults to medium and persists")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "weapon-glow/settings.json";
    fs::create_directories(path.parent_path());
    std::ofstream(path) << "{}";
    CHECK(load_player_settings(path, {}).weapon_glow == 2);
    for (const int level : {0, 1, 2, 3}) {
        PlayerSettings settings;
        settings.weapon_glow = level;
        save_player_settings(path, settings);
        CHECK(av::read_json(path).at("video").at("weapon_glow") == level);
        CHECK(load_player_settings(path, {}).weapon_glow == level);
    }
    std::ofstream(path) << R"({"video":{"weapon_glow":"high"}})";
    CHECK(load_player_settings(path, {}).weapon_glow == 3);
    std::ofstream(path) << R"({"video":{"weapon_glow":9}})";
    CHECK(load_player_settings(path, {}).weapon_glow == 2);
}

TEST_CASE("Smooth aim setting defaults off and persists")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "smooth-aim/settings.json";
    fs::create_directories(path.parent_path());
    CHECK(smooth_aim_key == "aim-smooth-aim-v1");

    std::ofstream(path) << "{}";
    CHECK_FALSE(load_player_settings(path, {}).smooth_aim);

    PlayerSettings settings;
    settings.smooth_aim = true;
    save_player_settings(path, settings);
    CHECK(load_player_settings(path, {}).smooth_aim);
    CHECK(av::read_json(path).at("video").at("smooth_aim") == true);

    std::ofstream(path) << R"({"video":{"smooth_aim":false}})";
    CHECK_FALSE(load_player_settings(path, {}).smooth_aim);

    std::ofstream(path) << R"({"video":{"smooth_aim":"bogus"}})";
    CHECK_FALSE(load_player_settings(path, {}).smooth_aim);
}

TEST_CASE("3D render scale keeps upstream values and persists")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "render-scale/settings.json";
    fs::create_directories(path.parent_path());

    CHECK(render_scale_options.size() == 4);
    CHECK(render_scale_options[0] == .5);
    CHECK(render_scale_options[1] == .75);
    CHECK(render_scale_options[2] == 1.);
    CHECK(render_scale_options[3] == 1.25);
    CHECK(render_scale_default == 1.);
    for (const double option : render_scale_options) CHECK(valid_render_scale(option));
    CHECK_FALSE(valid_render_scale(.6));
    CHECK_FALSE(valid_render_scale(.25));
    CHECK_FALSE(valid_render_scale(0));

    // renderSize rounds the window extent and keeps at least one pixel.
    const auto native = render_scale_layout(1920, 1080, 1.);
    CHECK(native.scene_width == 1920);
    CHECK(native.scene_height == 1080);
    CHECK(native.hud_width == 1920);
    CHECK(native.hud_height == 1080);
    const auto half = render_scale_layout(1920, 1080, .5);
    CHECK(half.scene_width == 960);
    CHECK(half.scene_height == 540);
    CHECK(half.hud_width == 1920);
    CHECK(half.hud_height == 1080);
    const auto three_quarters = render_scale_layout(1366, 768, .75);
    CHECK(three_quarters.scene_width == 1025);
    CHECK(three_quarters.scene_height == 576);
    CHECK(three_quarters.hud_width == 1366);
    CHECK(three_quarters.hud_height == 768);
    const auto super = render_scale_layout(1920, 1080, 1.25);
    CHECK(super.scene_width == 2400);
    CHECK(super.scene_height == 1350);
    CHECK(super.hud_width == 1920);
    CHECK(super.hud_height == 1080);
    const auto tiny = render_scale_layout(1, 1, .5);
    CHECK(tiny.scene_width == 1);
    CHECK(tiny.scene_height == 1);
    const auto empty = render_scale_layout(0, 0, 1.);
    CHECK(empty.scene_width == 1);
    CHECK(empty.hud_width == 1);

    // The HUD and menu pass always fills the back buffer, whatever the scale.
    for (const double option : render_scale_options) {
        const auto layout = render_scale_layout(2560, 1440, option);
        CHECK(layout.hud_width == 2560);
        CHECK(layout.hud_height == 1440);
    }

    const auto hint = render_scale_hint(960, 540);
    CHECK(hint.find("Lower means more FPS but a blurrier image") == 0);
    CHECK(hint.ends_with(". Current render 960x540"));
    CHECK(render_scale_hint(0, 0).find("Current render") == std::string::npos);

    std::ofstream(path) << "{}";
    CHECK(load_player_settings(path, {}).render_scale == 1.);
    for (const double option : render_scale_options) {
        PlayerSettings settings;
        CHECK(settings.render_scale == 1.);
        settings.render_scale = option;
        save_player_settings(path, settings);
        CHECK(av::read_json(path).at("video").at("render_scale") == option);
        CHECK(load_player_settings(path, {}).render_scale == option);
    }
    std::ofstream(path) << R"({"video":{"render_scale":0.6}})";
    CHECK(load_player_settings(path, {}).render_scale == 1.);
    std::ofstream(path) << R"({"video":{"render_scale":"bogus"}})";
    CHECK(load_player_settings(path, {}).render_scale == 1.);
}

TEST_CASE("Performance counter keeps upstream modes and persists")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "performance-counter/settings.json";
    fs::create_directories(path.parent_path());
    CHECK(performance_counter_key == "aim-frame-meter-v2");
    CHECK(performance_counter_mode_key == "aim-frame-meter-mode");

    // app/frame-meter.js:26-31 @91eb5be: with nothing saved, the counter is on
    // in its compact mode.
    std::ofstream(path) << "{}";
    CHECK(load_player_settings(path, {}).performance_counter == 1);

    PlayerSettings settings;
    settings.performance_counter = 2;
    save_player_settings(path, settings);
    CHECK(av::read_json(path).at("video").at("performance_counter") == "details");
    CHECK(load_player_settings(path, {}).performance_counter == 2);

    for (const auto& [saved, mode] : std::array<std::pair<const char*, int>, 3>{
             std::pair{"off", 0}, std::pair{"on", 1}, std::pair{"details", 2}}) {
        std::ofstream(path) << R"({"video":{"performance_counter":")" << saved << R"("}})";
        CHECK(load_player_settings(path, {}).performance_counter == mode);
    }

    std::ofstream(path) << R"({"video":{"performance_counter":"bogus"}})";
    CHECK(load_player_settings(path, {}).performance_counter == 1);
    std::ofstream(path) << R"({"video":{"performance_counter":2}})";
    CHECK(load_player_settings(path, {}).performance_counter == 1);
}

TEST_CASE("Raw input buffer setting defaults on and persists")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "raw-input-buffer/settings.json";
    fs::create_directories(path.parent_path());

    std::ofstream(path) << "{}";
    CHECK(load_player_settings(path, {}).raw_input_buffer);

    PlayerSettings settings;
    settings.raw_input_buffer = false;
    save_player_settings(path, settings);
    CHECK_FALSE(load_player_settings(path, {}).raw_input_buffer);
    CHECK(av::read_json(path).at("raw_input_buffer") == false);

    std::ofstream(path) << R"({"raw_input_buffer":"bogus"})";
    CHECK(load_player_settings(path, {}).raw_input_buffer);
}

TEST_CASE("S14a video settings round-trip with legacy defaults")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "video-s14a/settings.json";
    PlayerSettings settings;
    settings.shot_graph = ShotGraphMode::numbers;
    settings.easy_angle_aids.wall_lines = false;
    settings.angle_aids.height_tick = true;
    settings.tracers.custom = true;
    settings.tracers.player.frequency = 5;
    settings.tracers.enemy.enabled = true;
    settings.tracers.skins[1].width = .053;
    save_player_settings(path, settings);
    const auto saved = load_player_settings(path, {});
    CHECK(saved.shot_graph == ShotGraphMode::numbers);
    CHECK_FALSE(saved.easy_angle_aids.wall_lines);
    CHECK(saved.angle_aids.height_tick);
    CHECK(saved.tracers.custom);
    CHECK(saved.tracers.player.frequency == 5);
    CHECK(saved.tracers.enemy.enabled);
    CHECK(saved.tracers.player_look("rgx-vandal-blue").width == doctest::Approx(.053));

    std::ofstream(path) << R"({"shootingErrorGraph":"bad","bulletTracers":{"player":{"color":"bad","width":8}}})";
    const auto legacy = load_player_settings(path, {});
    CHECK(legacy.shot_graph == ShotGraphMode::off);
    CHECK(legacy.easy_angle_aids.wall_lines);
    CHECK_FALSE(legacy.angle_aids.any());
    CHECK_FALSE(legacy.tracers.custom);
    CHECK(legacy.tracers.player.color == settings.tracers.player.color);
    CHECK(legacy.tracers.player.width == doctest::Approx(.12));
}

TEST_CASE("KAY/O arms Video setting round-trips")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "kayo-arms-settings/settings.json";
    fs::create_directories(path.parent_path());
    for (const auto legacy : {R"({})", R"({"viewmodel":false})",
                             R"({"viewmodel":{"kayo_arms":"off"}})"}) {
        std::ofstream(path) << legacy;
        CHECK(load_player_settings(path, {}).kayo_arms);
    }
    for (const bool enabled : {false, true}) {
        PlayerSettings values;
        values.kayo_arms = enabled;
        save_player_settings(path, values);
        PlayerSettings defaults;
        defaults.kayo_arms = !enabled;
        CHECK(load_player_settings(path, defaults).kayo_arms == enabled);
    }
}

namespace aimval { HANDLE open_valorant_settings(const fs::path& file); }

TEST_CASE("VALORANT settings file sharing permits another process to rename and delete")
{
    const auto folder = fs::path(AV_TEST_SCRATCH) / ("settings-import-share-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(folder);
    const auto source = folder / "RiotUserSettings.ini";
    const auto renamed = folder / "moved.ini";
    fs::remove(renamed);
    std::ofstream(source) << "[Settings]\n";
    const std::unique_ptr<void, decltype(&CloseHandle)> held(
        aimval::open_valorant_settings(source), CloseHandle);

    // A child performs the rename and deletion while the import's read handle is open.
    std::wstring command = L"cmd.exe /d /c move /y RiotUserSettings.ini moved.ini && del moved.ini";
    STARTUPINFOW startup{sizeof(STARTUPINFOW)};
    PROCESS_INFORMATION child{};
    REQUIRE(CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                           nullptr, folder.c_str(), &startup, &child));
    CloseHandle(child.hThread);
    const std::unique_ptr<void, decltype(&CloseHandle)> process(child.hProcess, CloseHandle);
    REQUIRE(WaitForSingleObject(process.get(), 5000) == WAIT_OBJECT_0);
    DWORD result{};
    REQUIRE(GetExitCodeProcess(process.get(), &result));
    CHECK(result == 0);
    CHECK_FALSE(fs::exists(source));
    CHECK_FALSE(fs::exists(renamed));
}

TEST_CASE("VALORANT settings file sharing reports an exclusive lock")
{
    const auto folder = fs::path(AV_TEST_SCRATCH) / ("settings-import-exclusive-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(folder);
    const auto source = folder / "RiotUserSettings.ini";
    std::ofstream(source) << "[Settings]\nEAresFloatSettingName::MouseSensitivity=0.39\n";
    const auto handle = CreateFileW(source.c_str(), GENERIC_WRITE, 0, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(handle != INVALID_HANDLE_VALUE);
    const std::unique_ptr<void, decltype(&CloseHandle)> held(handle, CloseHandle);
    PlayerSettings settings;
    CHECK_THROWS_WITH(import_valorant({source}, settings),
        "The settings file is locked by another application. Close it and retry.");
}

TEST_CASE("VALORANT import reads copies from a single fixture account")
{
    const auto account = fs::path(AV_TEST_SCRATCH) / "valorant-import/account";
    const auto riot = account / "Windows/RiotUserSettings.ini";
    const auto overrides = account / "WindowsClient/BackupKeybinds.json";
    fs::create_directories(riot.parent_path());
    fs::create_directories(overrides.parent_path());
    // Use a quoted JSON string, matching the config's double-encoded profile.
    const auto encoded = nlohmann::json(
        R"({"currentProfile":0,"profiles":[{"primary":{"bHasOutline":false,"innerLines":{"lineLength":4}}}]})"
    ).dump();
    const std::string source = "\xef\xbb\xbf[Settings]\n"
        "EAresFloatSettingName::MouseSensitivity=0.39\n"
        "EAresFloatSettingName::MouseSensitivityADS=0.921234\n"
        "EAresFloatSettingName::MouseSensitivityZoomed=NaN\n"
        "EAresStringSettingName::SavedCrosshairProfileData=" + encoded + "\n";
    std::ofstream(riot, std::ios::binary) << source;
    std::ofstream(overrides) << R"({"actionMappings":[
        {"name":"Jump","key":"MouseScrollUp","bindIndex":1},
        {"name":"Jump","key":"G","bindIndex":0,"ctrl":true},
        {"name":"Fire","key":"None","bindIndex":0}
    ]})";
    PlayerSettings settings;
    settings.binds = {{"jump", {32}}, {"fire", {1}}};
    REQUIRE(import_valorant({riot, overrides}, settings));
    CHECK(settings.sensitivity == .39);
    CHECK(settings.ads == .921);
    CHECK(settings.scope == 1);
    CHECK(settings.crosshair.at("outlines") == false);
    CHECK(settings.crosshair.at("innerLength") == 4);
    CHECK(settings.binds.at("jump") == nlohmann::json({32, 255}));
    CHECK(settings.binds.at("fire") == nlohmann::json::array({0}));
    std::ifstream stored(riot, std::ios::binary);
    CHECK(std::string(std::istreambuf_iterator<char>(stored), {}) == source);
    CHECK_THROWS(import_valorant({riot, riot}, settings));
    CHECK(settings.sensitivity == .39);
}

TEST_CASE("S38 nextBotXray defaults, presets, and persistence")
{
    const PlayerSettings defaults;
    CHECK(defaults.easy_angle_aids.kill_order);
    CHECK(defaults.easy_angle_aids.height_tick);
    CHECK(defaults.easy_angle_aids.wall_lines);
    CHECK_FALSE(defaults.easy_angle_aids.next_bot_xray);
    CHECK_FALSE(defaults.angle_aids.any());
    CHECK_FALSE(defaults.angle_aids.next_bot_xray);

    const auto off = angle_aids_preset("off");
    CHECK_FALSE(off.easy.any());
    CHECK_FALSE(off.other.any());
    CHECK_FALSE(off.easy.next_bot_xray);
    CHECK_FALSE(off.other.next_bot_xray);

    const auto easy = angle_aids_preset("easy");
    CHECK(easy.easy == defaults.easy_angle_aids);
    CHECK(easy.other == defaults.angle_aids);
    CHECK_FALSE(easy.easy.next_bot_xray);
    CHECK_FALSE(easy.other.next_bot_xray);

    const auto hard = angle_aids_preset("hard");
    CHECK_FALSE(hard.easy.any());
    CHECK_FALSE(hard.easy.next_bot_xray);
    CHECK(hard.other.kill_order);
    CHECK(hard.other.height_tick);
    CHECK(hard.other.wall_lines);
    CHECK(hard.other.next_bot_xray);

    const auto all = angle_aids_preset("all");
    CHECK(all.easy.kill_order);
    CHECK(all.easy.height_tick);
    CHECK(all.easy.wall_lines);
    CHECK(all.easy.next_bot_xray);
    CHECK(all.other == all.easy);

    const auto path = fs::path(AV_TEST_SCRATCH) / "s38-xray-settings/settings.json";
    PlayerSettings custom;
    custom.easy_angle_aids = all.easy;
    custom.angle_aids.next_bot_xray = true;
    save_player_settings(path, custom);
    const auto reloaded = load_player_settings(path, {});
    CHECK(reloaded.easy_angle_aids.next_bot_xray);
    CHECK(reloaded.angle_aids.next_bot_xray);
    CHECK(reloaded.angle_aids.any());

    std::ofstream(path) << R"({"angleAids":{"easy":{"killOrder":true,"aimLine":true,"headLines":true},"other":{}}})";
    const auto legacy = load_player_settings(path, {});
    CHECK_FALSE(legacy.easy_angle_aids.next_bot_xray);
    CHECK_FALSE(legacy.angle_aids.next_bot_xray);
}

TEST_CASE("S44 Interface mode persists and Compatibility preset sets and restores choices")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "s44-compat-interface/settings.json";
    fs::create_directories(path.parent_path());
    CHECK(interface_mode_key == "es-ui-mode");
    CHECK(compat_prev_key == "aim-compat-prev-v1");

    std::ofstream(path) << "{}";
    const auto defaults = load_player_settings(path, {});
    CHECK(defaults.interface_mode == InterfaceMode::enhanced);
    CHECK(defaults.graphics_preset == GraphicsPreset::balanced);
    CHECK(effective_graphics_preset(defaults) == GraphicsPreset::balanced);
    CHECK_FALSE(defaults.compat_prev.has_value());

    for (const auto mode : {InterfaceMode::performance, InterfaceMode::enhanced}) {
        PlayerSettings settings;
        settings.interface_mode = mode;
        save_player_settings(path, settings);
        const auto reloaded = load_player_settings(path, {});
        CHECK(reloaded.interface_mode == mode);
        CHECK(av::read_json(path).at("video").at("interface_mode") ==
              interface_mode_name(mode));
    }

    std::ofstream(path) << R"({"video":{"interface_mode":"bogus","graphics_preset":"bogus"}})";
    const auto invalid = load_player_settings(path, {});
    CHECK(invalid.interface_mode == InterfaceMode::enhanced);
    CHECK(invalid.graphics_preset == GraphicsPreset::balanced);

    // Compatibility sets weak-PC choices while preserving display/resolution,
    // and picking another preset restores untouched prior choices.
    PlayerSettings s;
    s.borderless = false;
    s.monitor = 2;
    s.anti_aliasing = 3; // AimVal MSAA 4x
    s.few_map_lamps = false;
    s.map_culling = false;
    s.interface_mode = InterfaceMode::enhanced;

    apply_graphics_preset(s, GraphicsPreset::compat);
    CHECK_FALSE(s.borderless);
    CHECK(s.monitor == 2);
    CHECK(s.anti_aliasing == 0);
    CHECK(s.few_map_lamps);
    const auto compat_effect = video_split_effect(video_split_settings(s));
    CHECK(compat_effect.point_lamps == 2);
    CHECK(compat_effect.spot_lamps == 0);
    CHECK(s.map_culling);
    CHECK(s.interface_mode == InterfaceMode::performance);
    CHECK(effective_graphics_preset(s) == GraphicsPreset::compat);
    REQUIRE(s.compat_prev.has_value());

    save_player_settings(path, s);
    s = load_player_settings(path, {});
    CHECK(effective_graphics_preset(s) == GraphicsPreset::compat);
    REQUIRE(s.compat_prev.has_value());

    // Switching to Balanced restores all prior choices.
    apply_graphics_preset(s, GraphicsPreset::balanced);
    CHECK(s.anti_aliasing == 3);
    CHECK_FALSE(s.few_map_lamps);
    CHECK_FALSE(s.map_culling);
    CHECK(s.interface_mode == InterfaceMode::enhanced);
    CHECK_FALSE(s.compat_prev.has_value());
    CHECK(effective_graphics_preset(s) == GraphicsPreset::balanced);

    // Switching to Performance restores prior choices.
    apply_graphics_preset(s, GraphicsPreset::compat);
    apply_graphics_preset(s, GraphicsPreset::performance);
    CHECK(s.anti_aliasing == 3);
    CHECK_FALSE(s.few_map_lamps);
    CHECK_FALSE(s.map_culling);
    CHECK(s.interface_mode == InterfaceMode::enhanced);
    CHECK_FALSE(s.compat_prev.has_value());
    CHECK(effective_graphics_preset(s) == GraphicsPreset::performance);

    // Choices edited manually while Compatibility is active are kept on restore,
    // and re-picking Compatibility does not overwrite the saved pre-Compatibility snapshot.
    apply_graphics_preset(s, GraphicsPreset::compat);
    s.anti_aliasing = 1; // Player picks FXAA manually.
    CHECK(effective_graphics_preset(s) == GraphicsPreset::custom);
    save_player_settings(path, s);
    s = load_player_settings(path, {});
    CHECK(effective_graphics_preset(s) == GraphicsPreset::custom);
    REQUIRE(s.compat_prev.has_value());
    apply_graphics_preset(s, GraphicsPreset::compat);
    CHECK(s.anti_aliasing == 0);
    CHECK(s.compat_prev->anti_aliasing == 3);
    s.anti_aliasing = 1;
    apply_graphics_preset(s, GraphicsPreset::quality);
    CHECK(s.anti_aliasing == 1);
    CHECK_FALSE(s.few_map_lamps);
    CHECK_FALSE(s.map_culling);
    CHECK(s.interface_mode == InterfaceMode::enhanced);
    CHECK_FALSE(s.compat_prev.has_value());
    CHECK(effective_graphics_preset(s) == GraphicsPreset::quality);
}

TEST_CASE("S44 video restart flags match upstream restart notes")
{
    CHECK(video_choice_requires_restart(VideoChoice::display_mode));
    CHECK(video_choice_requires_restart(VideoChoice::monitor));
    CHECK(video_choice_requires_restart(VideoChoice::pipeline));
    CHECK(video_choice_requires_restart(VideoChoice::fps_cap));
    CHECK(video_choice_requires_restart(VideoChoice::reflex));
    CHECK(video_choice_requires_restart(VideoChoice::anti_aliasing));
    CHECK(video_choice_requires_restart(VideoChoice::map_lamps));

    CHECK_FALSE(video_choice_requires_restart(VideoChoice::graphics_preset));
    CHECK_FALSE(video_choice_requires_restart(VideoChoice::interface_mode));
    CHECK_FALSE(video_choice_requires_restart(VideoChoice::map_textures));
    CHECK_FALSE(video_choice_requires_restart(VideoChoice::map_culling));
    CHECK_FALSE(video_choice_requires_restart(VideoChoice::bot_ragdoll));
    CHECK_FALSE(video_choice_requires_restart(VideoChoice::smooth_aim));

    const PlayerSettings startup;
    PlayerSettings current = startup;
    CHECK_FALSE(video_restart_pending(startup, current));

    // Live choices (culling, interface, textures, ragdoll, smooth aim) do not
    // raise the restart banner on their own.
    current.map_culling = !startup.map_culling;
    current.interface_mode = InterfaceMode::performance;
    current.flat_map_textures = true;
    current.bot_ragdoll = false;
    current.smooth_aim = true;
    CHECK_FALSE(video_restart_pending(startup, current));

    current.borderless = !startup.borderless;
    CHECK(video_restart_pending(startup, current));
    current.borderless = startup.borderless;
    CHECK_FALSE(video_restart_pending(startup, current));

    current.threaded = !startup.threaded;
    CHECK(video_restart_pending(startup, current));
    current.threaded = startup.threaded;
    current.monitor = startup.monitor + 1;
    CHECK(video_restart_pending(startup, current));
    current.monitor = startup.monitor;
    current.cap = startup.cap + 144;
    CHECK(video_restart_pending(startup, current));
    current.cap = startup.cap;
    current.reflex = (startup.reflex + 1) % 3;
    CHECK(video_restart_pending(startup, current));

    // Map lamps and anti-aliasing also carry the restart flag,
    // as upstream notes (app/video-settings.js:9, app/site/local/potato.mjs:10).
    const PlayerSettings fresh;
    current = fresh;
    CHECK_FALSE(video_restart_pending(fresh, current));
    current.few_map_lamps = true;
    CHECK(video_restart_pending(fresh, current));
    current.few_map_lamps = fresh.few_map_lamps;
    current.anti_aliasing = 1;
    CHECK(video_restart_pending(fresh, current));
    current.anti_aliasing = fresh.anti_aliasing;
    CHECK_FALSE(video_restart_pending(fresh, current));

    // Compatibility changes anti-aliasing and map lamps, so picking
    // it raises the restart banner too.
    apply_graphics_preset(current, GraphicsPreset::compat);
    CHECK(video_restart_pending(fresh, current));
}

TEST_CASE("Brief 6 player settings round-trip and sky background")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "brief6-settings/settings.json";
    PlayerSettings s;
    s.invert_mouse_y = true;
    s.default_to_walk = true;
    s.viewmodel_visible = false;
    s.bullet_holes = "tinted";
    s.bullet_hole_tint = "#00ff88";
    s.bullet_hole_scale = 1.6f;
    s.bullet_hole_seconds = 4.0f;
    s.hit_bursts = false;
    s.target_pulse = false;
    s.ball_color = "#ff55aa";
    s.flash_look = "soft";
    s.flash_soft_luma = 0.25f;
    s.enemy_highlight_enabled = false;
    s.enemy_highlight_width = 1.5f;
    s.enemy_highlight_strength = 0.6f;
    s.enemy_highlight_far_widen = false;
    s.enemy_highlight_hex = "#33ccff";
    s.minimap_size = 250;
    s.minimap_zoom = 2.5f;
    s.minimap_rotates = true;
    s.minimap_centered = false;
    s.minimap_vision_cones = false;
    s.minimap_region_names = false;
    s.angle_aids.minimap_bots = true;
    s.hit_sound = false;
    s.kill_sound = false;
    s.skybox = false;

    save_player_settings(path, s);
    const auto loaded = load_player_settings(path, {});
    CHECK(loaded.invert_mouse_y);
    CHECK(loaded.default_to_walk);
    CHECK_FALSE(loaded.viewmodel_visible);
    CHECK(loaded.bullet_holes == "tinted");
    CHECK(loaded.bullet_hole_tint == "#00ff88");
    CHECK(loaded.bullet_hole_scale == doctest::Approx(1.6f));
    CHECK(loaded.bullet_hole_seconds == doctest::Approx(4.0f));
    CHECK_FALSE(loaded.hit_bursts);
    CHECK_FALSE(loaded.target_pulse);
    CHECK(loaded.ball_color == std::optional<std::string>("#ff55aa"));
    CHECK(loaded.flash_look == "soft");
    CHECK(loaded.flash_soft_luma == doctest::Approx(0.25f));
    CHECK_FALSE(loaded.enemy_highlight_enabled);
    CHECK(loaded.enemy_highlight_width == doctest::Approx(1.5f));
    CHECK(loaded.enemy_highlight_strength == doctest::Approx(0.6f));
    CHECK_FALSE(loaded.enemy_highlight_far_widen);
    CHECK(loaded.enemy_highlight_hex == std::optional<std::string>("#33ccff"));
    CHECK(loaded.minimap_size == 250);
    CHECK(loaded.minimap_zoom == doctest::Approx(2.5f));
    CHECK(loaded.minimap_rotates);
    CHECK_FALSE(loaded.minimap_centered);
    CHECK_FALSE(loaded.minimap_vision_cones);
    CHECK_FALSE(loaded.minimap_region_names);
    CHECK(loaded.angle_aids.minimap_bots);
    CHECK_FALSE(loaded.hit_sound);
    CHECK_FALSE(loaded.kill_sound);
    CHECK_FALSE(loaded.skybox);
}
