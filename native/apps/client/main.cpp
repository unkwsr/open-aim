#ifdef AIMVAL_WEB_HOST
#include "web_host.hpp"
#endif
#include "client.hpp"
#include "av/core/asset_trace.hpp"
#include "av/render/scene_target.hpp"
#include "map_offscreen.hpp"
#include "scene_script.hpp"

#include "av/core/path_text.hpp"
#include "av/core/json.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/log.hpp"
#include "player_data.hpp"
#include "av/sim/scene_doc.hpp"
#include "av/sim/studio.hpp"

#include <shellapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string_view>

// dgpu-pick-v1 (18 Dec 2026): tell NVIDIA Optimus / AMD switchable-graphics laptop drivers to run
// this exe on the dedicated GPU, not the built-in Intel/AMD one.
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}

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
    for (int i = 1; i < argc; ++i) {
        const std::wstring_view flag = argv[i];
        const auto arg = [&]() -> std::wstring_view {
            if (++i >= argc) {
                throw std::runtime_error("Missing command line value");
            }
            return argv[i];
        };

        if (flag == L"--movement-ruleset") {
            const auto value = arg();
            if (value != L"valorant" && value != L"upstream") {
                throw std::runtime_error("--movement-ruleset must be valorant or upstream");
            }
            result.movement_ruleset = std::string(value.begin(), value.end());
        } else if (LookOptions::accepts(flag)) {
            result.look.set(flag, arg());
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
        } else if (flag == L"--gun-buddy") {
            // Capture aid: hang a gun buddy (content/buddies/<id>.pack) on --viewmodel.
            const auto id = arg();
            result.weapon_view.gun_buddy.assign(id.begin(), id.end());
        } else if (flag == L"--state") {
            result.viewmodel_state = arg();
        } else if (flag == L"--view-eliminations") {
            result.weapon_view.eliminations = number(arg());
        } else if (flag == L"--view-elimination-seconds") {
            // Replay a specific frame of a post-elimination effect in --shot.
            result.weapon_view.elimination_seconds = real(arg());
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
            result.look.kayo_tint = false;
        } else if (flag == L"--kayo-arms" || flag == L"--no-kayo-arms") {
            result.kayo_arms = flag == L"--kayo-arms";
        } else if (flag == L"--upstream-highlight") {
            result.look.upstream_highlight = true;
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
        } else if (flag == L"--d3d-debug") {
            result.d3d_debug = true;
        } else if (flag == L"--rml-ui" || flag == L"--imgui-ui") {
            // native-ui-removed-v1: the menus are gone; old scripts may still pass these.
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
        } else if (flag == L"--web-app") {
            result.web_app = std::filesystem::absolute(std::wstring(arg()));
            result.host_pipe = L"web"; // host mode; the real pipe name comes from aim-core
            result.app_id = L"local.aimtrainer.offline";
        } else if (flag == L"--web-node") {
            result.web_node = std::wstring(arg());
        } else if (flag == L"--web-core-args") {
            result.web_core_args = std::wstring(arg());
        } else if (flag == L"--web-offscreen") {
            result.web_offscreen = true;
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
    if (result.shot_size && result.map_mode != MapMode::shot && !result.death_shot) {
        throw std::runtime_error("--shot-size requires --shot or --death-shot");
    }
    if (result.viewmodel_state) {
        if (result.viewmodel.empty() ||
            (result.map_mode != MapMode::shot && result.map_mode != MapMode::free_camera)) {
            throw std::runtime_error("--state requires --shot/--free-camera and --viewmodel");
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
    if (result.death_shot) {
        if (!result.play_test || result.smoke ||
            result.death_shot->extension() != L".png" ||
            result.weapon_view.seconds < 0 || result.weapon_view.seconds >= 2) {
            throw std::runtime_error("--death-shot requires a PNG path, a play test, and a delay under 2 seconds");
        }
        result.capture = false;
    }
    if ((result.owner_hwnd || result.app_id) && !result.host_pipe) {
        throw std::runtime_error("--owner-hwnd and --app-id require --host-pipe");
    }
    if (result.host_pipe) {
        if (result.smoke || result.latency_report || result.map_mode != MapMode::none ||
            result.play_test || result.script || result.death_shot) {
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
    // native-ui-removed-v1: the engine has no menus of its own. Started with nothing to do (no
    // round from AimTrainer, no play test or tool mode), it says so and exits.
    result.use_menus = result.play_test.has_value();
    result.needs_host = menu_argc == 1 ||
                        (result.movement_ruleset && !non_menu_mode && !result.play_test);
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

namespace {

// recover-drills-v1 (19 Dec 2026): "--studio-import <scenario json> <out json>" turns a published drill back into a
// Studio drill and exits, no window. AimTrainer uses it for Edit in Studio when no Studio copy is left. The out file
// holds { "drill": ... } or { "error": "..." }.
int studio_import(const std::filesystem::path& in, const std::filesystem::path& out)
{
    nlohmann::json result;
    try {
        result["drill"] = av::sim::import_drill(av::sim::load_drill(in));
    } catch (const std::exception& error) {
        result = nlohmann::json{{"error", error.what()}};
    }
    std::ofstream file(out, std::ios::binary | std::ios::trunc);
    file << result.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    file.close();
    return file && result.contains("drill") ? 0 : 1;
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    av::asset_trace::process_start = av::asset_trace::now();
    // Match Electron's Per-Monitor V2 DPI awareness so swapchain/crosshair pixels are 1:1 physical
    // pixels on >100% Windows display scaling instead of DWM-upscaled 96-DPI virtual pixels.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    {
        int count = 0;
        const std::unique_ptr<wchar_t*, decltype(&LocalFree)>
            args(CommandLineToArgvW(GetCommandLineW(), &count), &LocalFree);
        if (args && count == 4 && std::wstring_view(args.get()[1]) == L"--studio-import") {
            return studio_import(args.get()[2], args.get()[3]);
        }
    }
    std::filesystem::path root;
    std::filesystem::path logs; // where aimval.log and client-error.txt go
#ifdef AIMVAL_WEB_HOST
    std::unique_ptr<aimval::WebHost> web; // outside the try: an engine error must not take the menus down
#endif
    try {
        root = av::executable_folder();
        av::custom_skins::mount();
        // odd-pcs-v1: an install folder can be read-only (Program Files), and then the log and the reason of a
        // failed start were lost. The host names a folder in the player's data. The log starts over past 5 MB.
        logs = av::env_path("AIMVAL_LOG_DIR");
        std::error_code log_error;
        if (!logs.empty()) std::filesystem::create_directories(logs, log_error);
        if (logs.empty() || log_error) logs = root;
        const auto log_size = std::filesystem::file_size(logs / "aimval.log", log_error);
        if (!log_error && log_size > 5'000'000) std::filesystem::remove(logs / "aimval.log", log_error);
        av::set_log_file(logs / "aimval.log");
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
        // one-window-setup-v1: aimval-engine.exe of an install started by itself opens the game like openVaim.exe.
        if (const auto app = root.parent_path() / "app"; options.needs_host && std::filesystem::exists(app / "aim-core.js")) {
            std::wstring flag = L"--web-app", folder = app.wstring();
            wchar_t* own[]{argv.get()[0], flag.data(), folder.data(), nullptr};
            options = aimval::parse(3, own);
        }
        if (options.needs_host) {
            MessageBoxW(nullptr, L"AimVal plays rounds for AimTrainer. Start AimTrainer and pick "
                        L"Native in Video settings.", L"AimVal", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
#ifdef AIMVAL_WEB_HOST
        if (options.web_app) {
            auto node = options.web_node;
            if (node.empty()) { // an install carries its own next to the exe; from source, the one on PATH
                node = root / "node.exe";
                wchar_t found[MAX_PATH]{};
                if (!std::filesystem::exists(node) && SearchPathW(nullptr, L"node.exe", nullptr, MAX_PATH, found, nullptr)) node = found;
            }
            web = std::make_unique<aimval::WebHost>(aimval::WebHostOptions{*options.web_app, node, root / "aim-core.log",
                                                                           options.web_core_args, options.web_offscreen});
            const auto start = web->wait_engine();
            if (!start) {
                web->finish();
                return 0;
            }
            for (const auto& [name, value] : start->env) _wputenv_s(name.c_str(), value.c_str());
            av::custom_skins::mount(); // here the folder skin list only arrives with "engine"
            options.host_pipe = start->pipe;
            options.owner_hwnd = reinterpret_cast<std::uintptr_t>(web->window());
            options.on_round_visible = [&web](bool visible) { web->round_visible(visible); };
        }
#else
        if (options.web_app) throw std::runtime_error("This build has no WebView2 support");
#endif
        const auto data = root / "data";
        auto settings = aimval::read_settings(data);
        settings.kayo_arms_override = options.kayo_arms;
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
            aimval::PlayerSettings defaults;
            defaults.sensitivity = settings.sens;
            defaults.cap = static_cast<int>(settings.cap_fps);
            defaults.binds = binds;
            if (options.play_test || options.death_shot) {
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
                // odd-pcs-v1: a damaged settings.json (power cut, full disk) closed the engine at every start.
                // A host sends its own settings with each round, so defaults are fine here.
                try {
                    options.player = aimval::load_player_settings(options.settings_file, defaults);
                } catch (const std::exception& error) {
                    av::log(av::LogLevel::warning,
                            std::string("Player settings unreadable, using defaults: ") + error.what());
                    options.player = defaults;
                }
                const auto& player = *options.player;
                const int count = GetSystemMetrics(SM_CMONITORS);
                if (!options.host_pipe) {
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
#ifdef AIMVAL_WEB_HOST
        if (web) {
            web->finish();
            return 0;
        }
#endif
        if (options.smoke || options.latency_report || options.play_test) {
            std::ofstream output(options.output.value_or(root / "smoke-report.json"));
            output << report.dump(2) << '\n';
            output.close();
            if (!output) {
                throw std::runtime_error("Cannot write smoke-report.json");
            }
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
            std::ofstream((logs.empty() ? root : logs) / "client-error.txt") << error.what() << '\n';
        }
#ifdef AIMVAL_WEB_HOST
        if (web) {
            web->engine_failed(error.what());
            web->finish();
            return 1;
        }
#endif
        return 1;
    }
}
