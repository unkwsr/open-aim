#include "client.hpp"
#include "av/render/scene_target.hpp"
#include "map_offscreen.hpp"
#include "scene_script.hpp"

#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "player_data.hpp"

#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string_view>

namespace aimval {
namespace {

unsigned number(std::wstring_view value)
{
    if (value.empty() || !std::ranges::all_of(value, [](wchar_t c) {
        return c >= L'0' && c <= L'9';
    })) {
        throw std::runtime_error("Expected an unsigned number");
    }
    return static_cast<unsigned>(std::stoul(std::wstring(value)));
}

float real(std::wstring_view value)
{
    const std::wstring text(value);
    std::size_t used{};
    const float result = std::stof(text, &used);
    if (used != text.size() || !std::isfinite(result)) {
        throw std::runtime_error("Expected a number");
    }
    return result;
}

Options parse(int argc, wchar_t** argv)
{
    Options result;
    bool monitor_specified = false;
    bool view_seconds_set = false;
    std::wstring menu_screen_name;
    std::optional<std::array<int, 2>> menu_size;
    for (int i = 1; i < argc; ++i) {
        const std::wstring_view flag = argv[i];
        const auto arg = [&]() -> std::wstring_view {
            if (++i >= argc) {
                throw std::runtime_error("Missing command line value");
            }
            return argv[i];
        };

        if (flag == L"--join") {
            const auto code = arg();
            if (code.size() != 6 || code.find_first_not_of(
                L"23456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghjklmnpqrstuvwxyz") != code.npos) {
                throw std::runtime_error("Invalid room code");
            }
            result.join_code.emplace();
            for (const auto character : code) result.join_code->push_back(static_cast<char>(character));
        } else if (flag == L"--duel-preview") {
            result.duel_preview = std::filesystem::path(arg());
        } else if (flag == L"--movement-ruleset") {
            const auto value = arg();
            if (value != L"valorant" && value != L"upstream") {
                throw std::runtime_error("--movement-ruleset must be valorant or upstream");
            }
            result.movement_ruleset = std::string(value.begin(), value.end());
        } else if (OnlineLaunch::accepts(flag)) {
            result.online.set(flag, arg());
        } else if (flag == L"--shot" || flag == L"--bench" || flag == L"--verify-pvs" ||
            flag == L"--free-camera") {
            if (result.map_mode != MapMode::none) {
                throw std::runtime_error("Choose one map mode");
            }
            result.map_mode = flag == L"--shot" ? MapMode::shot :
                flag == L"--bench" ? MapMode::bench :
                flag == L"--verify-pvs" ? MapMode::verify_pvs : MapMode::free_camera;
            result.map = arg();
            if (result.map_mode == MapMode::shot) {
                result.pose = number(arg());
            }
        } else if (flag == L"--hold-bench-poses") {
            result.hold_bench_poses = true;
        } else if (flag == L"--viewmodel") {
            result.viewmodel = arg();
            if (result.viewmodel.empty()) {
                throw std::runtime_error("Expected a viewmodel id");
            }
        } else if (flag == L"--state") {
            result.viewmodel_state = arg();
        } else if (flag == L"--view-seconds") {
            // Dev aid for captures: the viewmodel clock, so looping idle motion can be sampled.
            result.weapon_view.seconds = real(arg());
            view_seconds_set = true;
        } else if (flag == L"--viewmodel-fov") {
            result.weapon_view.fov_horizontal = real(arg());
            if (result.weapon_view.fov_horizontal < 10 ||
                result.weapon_view.fov_horizontal > 170) {
                throw std::runtime_error("--viewmodel-fov must be between 10 and 170");
            }
        } else if (flag == L"--left-hand") {
            result.weapon_view.left_handed = true;
        } else if (flag == L"--crosshair") {
            result.crosshair = std::filesystem::path(arg());
        } else if (flag == L"--sequence") {
            result.sequence = std::filesystem::path(arg());
        } else if (flag == L"--agent-shot") {
            result.agent_shot = std::filesystem::path(arg());
        } else if (flag == L"--eye") {
            result.eye = std::array<float, 3>{real(arg()), real(arg()), real(arg())};
        } else if (flag == L"--yaw") {
            result.yaw_degrees = real(arg());
        } else if (flag == L"--pitch") {
            result.pitch_degrees = real(arg());
        } else if (flag == L"--out") {
            result.output = std::filesystem::path(arg());
        } else if (flag == L"--death-shot") {
            result.death_shot = std::filesystem::path(arg());
        } else if (flag == L"--aa") {
            const auto value = arg();
            if (value == L"none") result.anti_aliasing = 0;
            else if (value == L"fxaa") result.anti_aliasing = 1;
            else if (value == L"msaa2") result.anti_aliasing = 2;
            else if (value == L"msaa4") result.anti_aliasing = 3;
            else throw std::runtime_error("--aa must be none, fxaa, msaa2 or msaa4");
            result.map_video.samples = av::aa_samples(*result.anti_aliasing);
        } else if (flag == L"--af") {
            const auto value = number(arg());
            if (!av::valid_anisotropy(value)) throw std::runtime_error("--af must be 1, 2, 4, 8 or 16");
            result.map_video.anisotropy = value;
        } else if (flag == L"--valorant-lighting") {
            result.map_video.valorant_lighting = true;
        } else if (flag == L"--no-kayo-tint") {
            result.online.kayo_tint = false;
        } else if (flag == L"--kayo-arms" || flag == L"--no-kayo-arms") {
            result.kayo_arms = flag == L"--kayo-arms";
        } else if (flag == L"--upstream-highlight") {
            result.online.upstream_highlight = true;
        } else if (flag == L"--no-skybox") {
            result.map_video.skybox = false;
        } else if (flag == L"--msaa") {
            result.map_video.samples = number(arg());
            if (result.map_video.samples != 1 && result.map_video.samples != 2 &&
                result.map_video.samples != 4 && result.map_video.samples != 8) {
                throw std::runtime_error("--msaa must be 1, 2, 4 or 8");
            }
        } else if (flag == L"--render-scale") {
            const auto value = std::wstring(arg());
            std::size_t used{};
            result.map_video.scale = std::stof(value, &used);
            if (used != value.size() || !std::isfinite(result.map_video.scale) ||
                result.map_video.scale < .25f || result.map_video.scale > 2) {
                throw std::runtime_error("--render-scale must be between 0.25 and 2");
            }
        } else if (flag == L"--no-pvs") {
            result.pvs = false;
        } else if (flag == L"--no-shadows") {
            result.map_video.shadows = false;
        } else if (flag == L"--no-shadow-cascades") {
            result.map_video.shadow_cascades = false;
        } else if (flag == L"--no-far-shadow-cache") {
            result.map_video.cache_far_shadow = false;
        } else if (flag == L"--no-ssao") {
            result.map_video.ssao = false;
        } else if (flag == L"--no-map-vfx") {
            result.map_video.map_vfx = false;
        } else if (flag == L"--map-seconds") {
            const auto value = real(arg());
            if (!std::isfinite(value) || value < 0 || value > 3600) {
                throw std::runtime_error("--map-seconds must be between 0 and 3600");
            }
            result.map_video.vfx_seconds = value;
        } else if (flag == L"--shot-size") {
            const auto value = arg();
            const auto x = value.find(L'x');
            if (x == value.npos) throw std::runtime_error("--shot-size expects WIDTHxHEIGHT");
            const auto width = number(value.substr(0, x));
            const auto height = number(value.substr(x + 1));
            if (width < 640 || width > 7680 || height < 480 || height > 4320) {
                throw std::runtime_error("--shot-size is outside the supported capture range");
            }
            result.shot_size = std::array{static_cast<unsigned>(width),
                                          static_cast<unsigned>(height)};
        } else if (flag == L"--agent-shadows") {
            const auto value = arg();
            if (value == L"off") result.agent_shadows = av::AgentShadowMode::off;
            else if (value == L"blob" || value == L"capsules") result.agent_shadows = av::AgentShadowMode::blob;
            else throw std::runtime_error("--agent-shadows must be off or blob");
        } else if (flag == L"--d3d-debug") {
            result.d3d_debug = true;
        } else if (flag == L"--menu-flow") {
            result.menu_flow = true;
        } else if (flag == L"--rml-ui") {
            result.rml_ui = true;
        } else if (flag == L"--imgui-ui") {
            result.rml_ui = false;
        } else if (flag == L"--play-test") {
            result.play_test = std::filesystem::path(arg()).string();
        } else if (flag == L"--play-test-fixed-step") {
            result.play_test_fixed_step = true;
        } else if (flag == L"--switch-test") {
            result.switch_test = true;
        } else if (flag == L"--script") {
            result.script = std::filesystem::path(arg());
        } else if (flag == L"--lang") {
            result.language = std::filesystem::path(arg()).string();
        } else if (flag == L"--menu-screen") {
            const auto value = arg();
            menu_screen_name = std::wstring(value);
            if (value == L"drills" || value == L"lobby") {
                result.menu_capture = Screen::drills;
            } else if (value == L"lobby-picker" || value == L"lobby-stats" ||
                       value == L"playlists" || value == L"playlist-edit") {
                result.menu_capture = Screen::drills;
                result.rml_ui = true;
            } else if (value == L"settings" || value == L"sens" || value == L"sensitivity" ||
                       value == L"crosshair" || value == L"keybinds" || value == L"video" ||
                       value == L"audio" || value == L"language" || value == L"import") {
                result.menu_capture = Screen::settings;
            } else if (value == L"collection") {
                result.menu_capture = Screen::collection;
            } else if (value == L"creator") {
                result.menu_capture = Screen::creator;
            } else if (value == L"online") {
                result.menu_capture = Screen::online;
            } else if (value == L"servers") {
                result.menu_capture = Screen::servers;
            } else if (value == L"duel-setups") {
                result.menu_capture = Screen::duel_setups;
                result.rml_ui = true;
            } else if (value == L"agent-picker" || value == L"agent_picker") {
                result.menu_capture = Screen::agent_picker;
            } else if (value == L"pause") {
                result.menu_capture = Screen::pause;
            } else if (value == L"match-overlay" || value == L"overlay") {
                result.menu_capture = Screen::match_overlay;
                result.rml_ui = true;
            } else if (value == L"results") {
                result.menu_capture = Screen::results;
            } else if (value == L"playlist-result") {
                result.menu_capture = Screen::results;
                result.rml_ui = true;
            } else if (value == L"loading") {
                result.menu_capture = Screen::loading;
                result.rml_ui = true;
            } else if (value == L"connecting") {
                result.menu_capture = Screen::connecting;
                result.rml_ui = true;
            } else if (value == L"combat-report") {
                result.menu_capture = Screen::combat_report;
                result.rml_ui = true;
            } else if (value == L"duel-summary") {
                result.menu_capture = Screen::duel_summary;
                result.rml_ui = true;
            } else {
                throw std::runtime_error("Unknown menu screen");
            }
        } else if (flag == L"--menu-size") {
            const auto value = arg();
            const auto x = value.find(L'x');
            if (x == value.npos) throw std::runtime_error("--menu-size expects WIDTHxHEIGHT");
            const auto width = number(value.substr(0, x));
            const auto height = number(value.substr(x + 1));
            if (width < 640 || width > 7680 || height < 480 || height > 4320) {
                throw std::runtime_error("--menu-size is outside the supported capture range");
            }
            menu_size = std::array{static_cast<int>(width), static_cast<int>(height)};
        } else if (flag == L"--frames") {
            result.frames = number(arg());
            if (!result.frames) {
                throw std::runtime_error("--frames must be positive");
            }
        } else if (flag == L"--monitor") {
            const auto value = arg();
            result.window.monitor = value == L"secondary" ? std::nullopt
                : std::optional{number(value)};
            monitor_specified = true;
        } else if (flag == L"--pipeline") {
            const auto value = arg();
            if (value != L"valorant" && value != L"lowest") {
                throw std::runtime_error("--pipeline must be valorant or lowest");
            }
            result.threaded = value == L"valorant";
        } else if (flag == L"--reflex") {
            const auto value = arg();
            if (value == L"off") {
                result.reflex = av::ReflexMode::off;
            } else if (value == L"on") {
                result.reflex = av::ReflexMode::on;
            } else if (value == L"boost") {
                result.reflex = av::ReflexMode::boost;
            } else {
                throw std::runtime_error("--reflex must be off, on or boost");
            }
        } else if (flag == L"--fps-cap") {
            result.cap_fps = number(arg());
        } else if (flag == L"--no-capture") {
            result.capture = false;
        } else if (flag == L"--windowed") {
            result.window.borderless = false;
        } else if (flag == L"--stretched") {
            result.stretched = true;
        } else if (flag == L"--vsync") {
            result.vsync = true;
        } else if (flag == L"--smoke") {
            result.smoke = true;
        } else if (flag == L"--latency-report") {
            result.latency_report = true;
        } else if (flag == L"--host-pipe") {
            result.host_pipe = std::wstring(arg());
            if (result.host_pipe->empty()) throw std::runtime_error("--host-pipe needs a name");
        } else if (flag == L"--app-id") {
            result.app_id = std::wstring(arg());
            if (result.app_id->empty() || result.app_id->size() > 128) {
                throw std::runtime_error("--app-id must be 1 to 128 characters");
            }
        } else if (flag == L"--owner-hwnd") {
            const auto value = std::wstring(arg());
            std::size_t used{};
            result.owner_hwnd = static_cast<std::uintptr_t>(std::stoull(value, &used, 0));
            if (used != value.size()) throw std::runtime_error("--owner-hwnd expects a number");
        } else {
            throw std::runtime_error("Unknown command line option");
        }
    }
    if (result.play_test_fixed_step && (!result.play_test || !result.smoke)) {
        throw std::runtime_error("--play-test-fixed-step requires --play-test and --smoke");
    }
    if (result.switch_test && !result.play_test) {
        throw std::runtime_error("--switch-test requires --play-test");
    }
    if (result.sequence && (result.map_mode != MapMode::shot || result.agent_shot ||
                            result.viewmodel_state)) {
        throw std::runtime_error("--sequence requires --shot without --agent-shot or --state");
    }
    if (result.script) {
        if (!result.play_test || !result.output) {
            throw std::runtime_error("--script requires --play-test and --out");
        }
        if (result.switch_test || result.smoke) {
            throw std::runtime_error("--script cannot be combined with --switch-test or --smoke");
        }
        result.play_test_fixed_step = true;
        const auto loaded_script = load_scene_script(*result.script);
        result.script_size = loaded_script.size;
        auto out_dir = *result.output;
        if (out_dir.extension() == L".json") {
            out_dir = out_dir.parent_path();
        } else {
            result.output = out_dir / "report.json";
        }
        if (!out_dir.empty()) {
            std::filesystem::create_directories(out_dir);
        }
    }
    if (result.agent_shot && result.map_mode != MapMode::shot) {
        throw std::runtime_error("--agent-shot requires --shot");
    }
    if (result.shot_size && result.map_mode != MapMode::shot && !result.death_shot &&
        result.online.solo.map.empty()) {
        throw std::runtime_error("--shot-size requires --shot, --death-shot or --solo-duel");
    }
    if (result.viewmodel_state) {
        const bool solo_capture = !result.online.solo.map.empty() && result.output.has_value();
        if (!solo_capture && (result.viewmodel.empty() ||
            (result.map_mode != MapMode::shot && result.map_mode != MapMode::free_camera))) {
            throw std::runtime_error("--state requires --shot/--free-camera and --viewmodel or a solo Duel PNG capture");
        }
        if (solo_capture && *result.viewmodel_state != L"idle" &&
            *result.viewmodel_state != L"fire" && *result.viewmodel_state != L"reload") {
            throw std::runtime_error("Solo Duel --state must be idle, fire or reload");
        }
        if (*result.viewmodel_state == L"fire" || *result.viewmodel_state == L"alt-fire" ||
            *result.viewmodel_state == L"fire2" || *result.viewmodel_state == L"heavy") {
            result.weapon_view.fire_heavy = *result.viewmodel_state == L"alt-fire";
            result.weapon_view.melee_combo = *result.viewmodel_state == L"fire2" ? 1 : 0;
            result.weapon_view.melee_heavy = *result.viewmodel_state == L"heavy";
            if (!view_seconds_set) {
                result.weapon_view.seconds = 1.f / 30.f;
            }
            result.weapon_view.fire_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : 1.f / 30;
        } else if (*result.viewmodel_state == L"walk") {
            if (!view_seconds_set) {
                result.weapon_view.seconds = .35f;
            }
            result.weapon_view.moving = .75f;
            result.weapon_view.warmup_seconds = .6f;
        } else if (*result.viewmodel_state == L"run") {
            if (!view_seconds_set) {
                result.weapon_view.seconds = .35f;
            }
            result.weapon_view.moving = 1;
            result.weapon_view.warmup_seconds = .6f;
        } else if (*result.viewmodel_state == L"jump") {
            if (!view_seconds_set) {
                result.weapon_view.seconds = .5f;
            }
            result.weapon_view.moving = .5f;
            result.weapon_view.grounded = false;
            result.weapon_view.vertical_speed = 3;
            result.weapon_view.warmup_seconds = .6f;
        } else if (*result.viewmodel_state == L"reload") {
            result.weapon_view.reload_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : .35f;
        } else if (*result.viewmodel_state == L"equip") {
            result.weapon_view.equip_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : .35f;
        } else if (*result.viewmodel_state == L"inspect") {
            result.weapon_view.inspect_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : 1.5f;
        } else if (*result.viewmodel_state == L"kunai") {
            result.weapon_view.melee_kunai = true;
        } else if (*result.viewmodel_state == L"kunai-fire") {
            result.weapon_view.melee_kunai = true;
            if (!view_seconds_set) {
                result.weapon_view.seconds = 1.f / 30.f;
            }
            result.weapon_view.fire_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : 1.f / 30.f;
        } else if (*result.viewmodel_state == L"kunai-heavy") {
            result.weapon_view.melee_kunai = true;
            result.weapon_view.melee_heavy = true;
            if (!view_seconds_set) {
                result.weapon_view.seconds = 1.f / 30.f;
            }
            result.weapon_view.fire_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : 1.f / 30.f;
        } else if (*result.viewmodel_state == L"kunai-inspect") {
            result.weapon_view.melee_kunai = true;
            result.weapon_view.inspect_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : .5f;
        } else if (*result.viewmodel_state == L"to-kunai") {
            result.weapon_view.melee_transform = true;
            result.weapon_view.melee_from_kunai = false;
            result.weapon_view.melee_kunai = true;
            result.weapon_view.inspect_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : 1.5f;
        } else if (*result.viewmodel_state == L"to-katana") {
            result.weapon_view.melee_transform = true;
            result.weapon_view.melee_from_kunai = true;
            result.weapon_view.melee_kunai = false;
            result.weapon_view.inspect_seconds = view_seconds_set
                ? static_cast<float>(result.weapon_view.seconds) : 1.0f;
        } else if (*result.viewmodel_state == L"ads") {
            result.weapon_view.ads = 1;
        } else if (*result.viewmodel_state != L"idle") {
            throw std::runtime_error(
                "--state must be idle, walk, run, jump, fire, alt-fire, fire2, heavy, reload, equip, "
                "inspect, kunai, kunai-fire, kunai-heavy, kunai-inspect, to-kunai, to-katana or ads");
        }
    }
    if (!result.viewmodel.empty() && (result.map_mode == MapMode::bench ||
                                     result.map_mode == MapMode::verify_pvs)) {
        throw std::runtime_error("--viewmodel requires --shot or a windowed session");
    }
    if (result.crosshair && (result.map_mode == MapMode::bench ||
                            result.map_mode == MapMode::verify_pvs)) {
        throw std::runtime_error("--crosshair requires --shot or a windowed session");
    }
    result.online.validate();
    const bool solo = !result.online.solo.map.empty();
    const bool duel_smoke = !result.online.smoke_role.empty();
    if (duel_smoke) {
        if (result.join_code || result.duel_preview || solo || result.play_test ||
            result.menu_capture || result.menu_flow || result.map_mode != MapMode::none) {
            throw std::runtime_error("--duel-smoke requires its own session");
        }
        result.capture = false;
    }
    if (solo && (result.join_code || result.duel_preview || result.play_test ||
                 result.menu_capture || result.menu_flow || result.map_mode != MapMode::none)) {
        throw std::runtime_error("--solo-duel requires its own session");
    }
    if (solo && result.output) {
        if (result.smoke || result.latency_report || result.weapon_view.seconds < 0) {
            throw std::runtime_error("Solo Duel PNG capture requires a nonnegative delay and no report flags");
        }
        result.capture = false;
    }
    if (result.death_shot) {
        if ((!solo && !result.duel_preview && !result.play_test && !result.join_code) || result.smoke ||
            result.death_shot->extension() != L".png" ||
            result.weapon_view.seconds < 0 || result.weapon_view.seconds >= 2) {
            throw std::runtime_error("--death-shot requires a PNG path, a Duel or play test, and a delay under 2 seconds");
        }
        result.capture = false;
    }
    if ((result.owner_hwnd || result.app_id) && !result.host_pipe) {
        throw std::runtime_error("--owner-hwnd and --app-id require --host-pipe");
    }
    if (result.host_pipe) {
        if (result.smoke || result.latency_report || result.map_mode != MapMode::none ||
            result.menu_capture || result.menu_flow || result.play_test || result.join_code ||
            result.duel_preview || solo || duel_smoke || result.script || result.death_shot) {
            throw std::runtime_error("--host-pipe requires its own session");
        }
        // Menus stay constructed (they hold settings and the drill list) but are never drawn.
        result.use_menus = true;
        result.capture = true;
        result.window.borderless = true;
        result.window.hidden = true;
        result.window.no_activate = false;
        // Moved onto the owner window's monitor each time the round is shown.
        if (!monitor_specified) result.window.monitor = 1;
        result.frames = 0;
        return result;
    }
    const bool non_menu_mode = result.smoke || result.latency_report ||
                               result.map_mode != MapMode::none;
    const int menu_argc = argc - static_cast<int>(result.kayo_arms.has_value());
    result.use_menus = menu_argc == 1 || (menu_argc == 3 && !result.online.lobby.empty()) ||
                       result.menu_capture || result.menu_flow || result.play_test ||
                       result.join_code || result.duel_preview || solo || duel_smoke ||
                       (result.movement_ruleset && !non_menu_mode);
    if (result.menu_capture || result.menu_flow) {
        result.capture = false;
        if (!menu_size || !monitor_specified) result.window.monitor.reset();
        result.window.borderless = false;
        if (result.menu_flow) result.frames = 0;
        else if (!result.frames) result.frames = 180;
    }
    if (result.play_test) {
        result.capture = false;
        result.window.borderless = true;
        result.window.no_activate = true;
        if (result.script) {
            result.window.hidden = true;
            if (!monitor_specified) result.window.monitor = 1;
        } else if (!monitor_specified) {
            result.window.monitor.reset();
        }
        if (!result.output) {
            throw std::runtime_error("--play-test requires --out <report.json>");
        }
    }
    if (result.smoke || !result.capture) {
        result.capture = false;
        result.window.no_activate = true;
    }
    if (result.smoke) {
        result.window.borderless = result.play_test.has_value();
        if (!monitor_specified) {
            result.window.monitor.reset();
        }
    }
    if (result.menu_capture == Screen::settings) {
        if (result.rml_ui) {
            result.menu_tab = menu_screen_name == L"crosshair" ? 1 :
                menu_screen_name == L"keybinds" ? 2 : menu_screen_name == L"video" ? 3 :
                menu_screen_name == L"audio" ? 4 : menu_screen_name == L"language" ? 5 :
                menu_screen_name == L"import" ? 6 : 0;
        } else {
            result.menu_tab = menu_screen_name == L"keybinds" ? 1 :
                menu_screen_name == L"video" ? 2 : menu_screen_name == L"audio" ? 3 :
                menu_screen_name == L"import" ? 4 : 0;
        }
    }
    if (menu_size && (!result.menu_capture || result.smoke)) {
        throw std::runtime_error("--menu-size requires --menu-screen");
    }
    if (menu_size) {
        result.menu_size = {static_cast<unsigned>((*menu_size)[0]),
                            static_cast<unsigned>((*menu_size)[1])};
        result.window.borderless = true;
    }
    if (result.menu_capture && result.output) {
        result.window.hidden = true;
        result.window.no_activate = true;
        if (!monitor_specified) {
            result.window.monitor = 1;
        }
    }
    Menus::configure_duel_panel(result.online.lobby,
        result.menu_capture == Screen::drills && !result.online.lobby.empty(), menu_size);
    Menus::configure_lobby_capture(
        (menu_screen_name == L"lobby-picker" || menu_screen_name == L"lobby-stats" ||
         menu_screen_name == L"playlists" || menu_screen_name == L"playlist-edit" ||
         menu_screen_name == L"playlist-result")
            ? std::string(menu_screen_name.begin(), menu_screen_name.end())
            : std::string{});
    Menus::configure_combat_report_fixture(result.menu_capture == Screen::combat_report);
    Menus::configure_duel_summary_fixture(result.menu_capture == Screen::duel_summary);
    return result;
}

Settings read_settings(const std::filesystem::path& data)
{
    const auto config = av::read_json(data / "latency.json");
    const Settings settings{
        config.at("lag").get<unsigned>(),
        config.at("capFps").get<unsigned>(),
        config.at("smokeCapFps").get<unsigned>(),
        config.at("smokeFrames").get<unsigned>(),
        config.at("limiterSpinUs").get<unsigned>(),
        config.at("traceFrames").get<unsigned>(),
        config.at("yawDegreesPerCount").get<double>(),
        config.at("sensitivity").get<double>(),
        config.at("pitchLimit").get<double>(),
        config.at("horizontalFov16x9").get<double>(),
    };
    if (settings.lag > settings.trace_frames || settings.trace_frames == 0 ||
        settings.trace_frames > 4096 || !settings.smoke_frames || !settings.smoke_cap_fps ||
        !std::isfinite(settings.sens) || settings.sens <= 0 ||
        !std::isfinite(settings.yaw_per_count) || settings.yaw_per_count <= 0 ||
        !std::isfinite(settings.pitch_limit) || settings.pitch_limit <= 0 ||
        settings.pitch_limit >= 90 ||
        !std::isfinite(settings.fov_16_9) || settings.fov_16_9 <= 0 ||
        settings.fov_16_9 >= 180) {
        throw std::runtime_error("Invalid data/latency.json");
    }
    return settings;
}

}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    std::filesystem::path root;
    try {
        root = av::executable_folder();
        av::set_log_file(root / "aimval.log");
        int argc = 0;
        const std::unique_ptr<wchar_t*, decltype(&LocalFree)>
            argv(CommandLineToArgvW(GetCommandLineW(), &argc), &LocalFree);
        if (!argv) {
            throw std::runtime_error("CommandLineToArgvW failed");
        }
        auto options = aimval::parse(argc, argv.get());
        if (options.script) {
            av::set_capture_log_errors(true);
        }
        if (options.app_id) {
            // Must happen before any window exists.
            (void)SetCurrentProcessExplicitAppUserModelID(options.app_id->c_str());
        }
        wchar_t menu_backend[2]{};
        if (GetEnvironmentVariableW(L"AIMVAL_RML_UI", menu_backend, 2) == 1) {
            if (menu_backend[0] == L'0') {
                options.rml_ui = false;
            } else if (menu_backend[0] == L'1') {
                options.rml_ui = true;
            }
        }
        const auto data = root / "data";
        auto settings = aimval::read_settings(data);
        settings.kayo_arms_override = options.kayo_arms;
        if (!options.online.solo.map.empty() && options.output && options.viewmodel_state) {
            settings.duel_capture_pose = {options.weapon_view.fire_seconds,
                                          options.weapon_view.reload_seconds};
        }
        if (options.map_mode != aimval::MapMode::none &&
            options.map_mode != aimval::MapMode::free_camera) {
            aimval::run_map_offscreen(options, settings, root);
            return 0;
        }
        if (options.smoke && options.frames == 0) {
            options.frames = settings.smoke_frames;
        }
        const auto binds = av::read_json(data / "input" / "default-binds.json");
        if (options.use_menus) {
            const bool solo = !options.online.solo.map.empty();
            aimval::PlayerSettings defaults;
            defaults.sensitivity = settings.sens;
            defaults.cap = static_cast<int>(settings.cap_fps);
            defaults.binds = binds;
            if (options.menu_capture || options.menu_flow || options.play_test || options.death_shot ||
                ((options.join_code || options.duel_preview) && options.smoke) ||
                (solo && !options.capture) || !options.online.smoke_role.empty()) {
                defaults.volume = 0;
                if (options.play_test) {
                    defaults.rank = 1;
                }
                // Play-test captures start from defaults so they stay deterministic. A capture
                // that needs a non default player setting (tracers, shooting error, angle aids)
                // points AIMVAL_PLAYER_SETTINGS at its own settings file.
                const auto* capture_settings = options.play_test
                    ? _wgetenv(L"AIMVAL_PLAYER_SETTINGS") : nullptr;
                options.player = capture_settings && *capture_settings
                    ? aimval::load_player_settings(capture_settings, defaults) : defaults;
            } else {
                options.settings_file = aimval::player_settings_path();
                // The host keeps its own player data; round-only mode makes no AimVal backups.
                if (!options.host_pipe) try {
                    // Runs before settings, history and Creator state open for this process.
                    const auto backup =
                        aimval::create_player_backup(aimval::player_data_root(), "launch");
                    for (const auto& skipped : aimval::player_backup_skipped(backup)) {
                        av::log(av::LogLevel::warning,
                                "Player data backup skipped " + skipped);
                    }
                } catch (const std::exception& error) {
                    av::log(av::LogLevel::warning,
                            std::string("Player data backup skipped: ") + error.what());
                }
                options.player = aimval::load_player_settings(options.settings_file, defaults);
                const auto& player = *options.player;
                const int count = GetSystemMetrics(SM_CMONITORS);
                if (!solo && !options.host_pipe &&
                    ((!options.join_code && !options.duel_preview) || options.capture)) {
                    options.window.monitor = player.monitor <= count ? player.monitor : 1;
                    options.window.borderless = player.borderless;
                }
                options.threaded = player.threaded;
                options.cap_fps = player.cap;
                options.reflex = static_cast<av::ReflexMode>(player.reflex);
            }
        }
        if (options.player) {
            if (options.anti_aliasing) options.player->anti_aliasing = *options.anti_aliasing;
            if (options.map_video.anisotropy != 1) options.player->anisotropic_filtering = options.map_video.anisotropy;
        }
        const auto report = aimval::run(options, settings, binds);
        if (options.smoke || options.latency_report || options.menu_flow || options.play_test ||
            !options.online.smoke_role.empty()) {
            std::ofstream output(options.output.value_or(root / "smoke-report.json"));
            output << report.dump(2) << '\n';
            output.close();
            if (!output) {
                throw std::runtime_error("Cannot write smoke-report.json");
            }
        }
        if (options.menu_flow && (report.at("frames") != 12 ||
                                  report.at("marker_order_ok") != true)) {
            return 1;
        }
        if (options.play_test && !options.smoke && !options.switch_test && !options.script &&
            (report.at("marker_order_ok") != true || report.at("drill").at("complete") != true ||
             (!options.death_shot && report.at("drill").at("hits") == 0) ||
             report.at("drill").at("record_saved") != true)) {
            return 1;
        }
        if (options.script && report.at("marker_order_ok") != true) {
            return 1;
        }
        if (options.switch_test &&
            (report.at("marker_order_ok") != true || report.at("switch_test").size() != 3)) {
            return 1;
        }
        return options.smoke && (report.at("frames") != options.frames ||
            report.at("marker_order_ok") != true) ? 1 : 0;
    } catch (const std::exception& error) {
        if (!root.empty()) {
            std::ofstream(root / "client-error.txt") << error.what() << '\n';
        }
        return 1;
    }
}
