#pragma once

#include "look_options.hpp"
#include "menus.hpp"

#include "av/latency/latency.hpp"
#include "av/platform/window.hpp"
#include "av/render/static_map.hpp"
#include "viewmodel/viewmodel.hpp"

#include <nlohmann/json.hpp>

namespace aimval {

enum class MapMode { none, free_camera, shot, bench, verify_pvs };

struct Options {
    av::WindowOptions window;
    av::ReflexMode reflex{av::ReflexMode::boost}; // reflex-boost-default-v1
    unsigned frames{};
    std::optional<unsigned> cap_fps;
    bool capture{true};
    bool threaded{true};
    bool stretched{};
    bool vsync{};
    bool smoke{};
    bool latency_report{};
    MapMode map_mode{};
    bool hold_bench_poses{};
    std::wstring map;
    unsigned pose{};
    std::wstring viewmodel;
    std::optional<std::wstring> viewmodel_state;
    av::ViewmodelInput weapon_view;
    std::optional<std::filesystem::path> crosshair;
    std::optional<std::filesystem::path> agent_shot;
    std::optional<std::filesystem::path> output;
    std::optional<std::filesystem::path> death_shot;
    av::MapVideo map_video;
    std::optional<int> anti_aliasing;
    std::optional<bool> kayo_arms;
    // Overrides for --shot, so a probe from a validation report can be looked at.
    std::optional<std::array<float, 3>> eye;
    std::optional<float> yaw_degrees;
    std::optional<float> pitch_degrees;
    // Output size for --shot; 2560x1440 when unset.
    std::optional<std::array<unsigned, 2>> shot_size;
    // Dev aid for --shot: a JSON timeline of viewmodel events rendered as numbered PNG frames.
    std::optional<std::filesystem::path> sequence;
    bool pvs{true};
    bool d3d_debug{};
    std::optional<std::string> play_test;
    LookOptions look;
    bool play_test_fixed_step{};
    bool use_menus{};
    bool needs_host{}; // native-ui-removed-v1: nothing to run without AimTrainer
    // Scripted 2, 3, 1 slot test through the play harness; never the real keyboard.
    bool switch_test{};
    std::optional<std::filesystem::path> script;
    std::optional<std::array<unsigned, 2>> script_size;
    std::optional<PlayerSettings> player;
    // Session-only override for drills and Creator play; never written to settings.
    std::optional<std::string> movement_ruleset;
    std::filesystem::path settings_file;
    std::optional<std::string> language;
    // Round-only mode: the host app owns all menus and sends rounds over this pipe.
    std::optional<std::wstring> host_pipe;
    // The host's top-level window; ours becomes its owned window (one taskbar button).
    std::uintptr_t owner_hwnd{};
    // The host's AppUserModelID, so any window of ours groups with the host's taskbar entry.
    std::optional<std::wstring> app_id;
    // web-host-v1: this program shows the menus itself (web_host.hpp); host_pipe and owner_hwnd come from there.
    std::optional<std::filesystem::path> web_app; // folder with aim-core.js
    std::filesystem::path web_node;
    std::wstring web_core_args;
    bool web_offscreen{};
    std::function<void(bool)> on_round_visible; // the round window covers the menu / gives way to it
};

struct Settings {
    struct DuelCapturePose {
        float fire_seconds{-1.f};
        float reload_seconds{-1.f};
    };
    unsigned lag;
    unsigned cap_fps;
    unsigned smoke_cap_fps;
    unsigned smoke_frames;
    unsigned spin_us;
    unsigned trace_frames;
    double yaw_per_count;
    double sens;
    double pitch_limit;
    double fov_16_9;
    std::optional<bool> kayo_arms_override;
    DuelCapturePose duel_capture_pose;
};

nlohmann::json run(const Options& options, const Settings& settings,
                   const nlohmann::json& binds);

}
