#include "client.hpp"
#include "av/render/scene_target.hpp"
#include "av/sim/scene_doc.hpp"
#include "combat_report.hpp"
#include "death_camera.hpp"
#include "drill_session.hpp"
#include "drill_draw.hpp"
#include "ability_world_fx.hpp"
#include "agent_world_fx.hpp" // agent-world-fx-v1
#include "studio_sky.hpp" // studio-sky-native-v1
#include "bladestorm_vfx.hpp" // jett-ult-v1
#include "tourdeforce_vfx.hpp" // tourdeforce-vfx-v1
#include "contrail_vfx.hpp" // contrail-v1
#include "iso_arena_vfx.hpp" // iso-arena-native-v1
#include "agent_smoke.hpp"
#include "host_link.hpp"
#include "host_settings.hpp"
#include "ingame_hud.hpp"
#include "kill_banner.hpp"
#include "map_offscreen.hpp"
#include "map_session.hpp"
#include "online_session.hpp"
#include "scene_script.hpp"

#include "av/core/clock.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/input/raw_input.hpp"
#include "av/render/d3d11_renderer.hpp"
#include "crosshair.hpp"

#include "overlay.hpp"
#include "wall_spray.hpp"
#include "../../game/screens/collection_catalog.hpp"
#include "../../game/services/video_settings.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <exception>
#include <fstream>
#include <functional>
#include <future>
#include <glm/geometric.hpp>
#include <limits>
#include <memory>
#include <mutex>
#include <numbers>
#include <stdexcept>
#include <thread>

#include <shobjidl.h>

namespace aimval {
namespace {

// handback-focus-v3: tell Explorer again that the host window is fullscreen, so the taskbar
// goes back behind it. Chromium marks it once when it enters fullscreen; after our window hid,
// the taskbar stayed raised. Only while the host covers its whole monitor (F11 windowed mode
// is left alone; Chromium clears the mark itself when it leaves fullscreen).
// settings-forward-v1: "#rrggbb" -> 0..1 RGB (as typed, sRGB).
std::optional<av::sim::Vec3> parse_hex_rgb(const std::optional<std::string>& text)
{
    if (!text || text->size() != 7 || (*text)[0] != '#') return std::nullopt;
    unsigned value = 0;
    for (std::size_t i = 1; i < 7; ++i) {
        const char c = (*text)[i];
        const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
            : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (digit < 0) return std::nullopt;
        value = value * 16 + static_cast<unsigned>(digit);
    }
    return av::sim::Vec3{((value >> 16) & 255) / 255.0, ((value >> 8) & 255) / 255.0, (value & 255) / 255.0};
}

void mark_host_fullscreen(HWND host)
{
    RECT window{};
    MONITORINFO monitor{sizeof(monitor)};
    if (!host || !IsWindow(host) || !GetWindowRect(host, &window)
        || !GetMonitorInfoW(MonitorFromWindow(host, MONITOR_DEFAULTTONEAREST), &monitor)
        || !EqualRect(&window, &monitor.rcMonitor)) {
        return;
    }
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ITaskbarList2* taskbar = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&taskbar)))) {
        if (SUCCEEDED(taskbar->HrInit())) taskbar->MarkFullscreenWindow(host, TRUE);
        taskbar->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
}

using av::FrameStep;
using av::LatencyMarker;
using av::ReflexMode;

constexpr auto step_names = std::to_array({
    "sleep", "simulation_start", "pump_messages", "drain", "input_sample", "apply_look",
    "advance", "fire", "trigger_flash", "simulation_end", "render_submit_start", "render",
    "render_submit_end", "present_start", "present", "present_end",
});
static_assert(step_names.size() == av::FrameTrace::step_count);

struct Frame {
    std::uint64_t id;
    av::FrameTrace trace;
    double yaw{};
    double pitch{};
    std::int64_t dx{};
    std::int64_t dy{};
    av::MapCamera map_camera;
    av::ViewmodelInput weapon;
    std::shared_ptr<av::Viewmodel> viewmodel;
    av::CrosshairInput hud;
    std::vector<av::sim::HitShape> shapes;
    std::vector<av::agents::Instance> agents;
    // Owns the opponent's skin ids while agents holds views into them.
    av::net::SlotSkins remote_skins;
    std::vector<DrillTracer> tracers;
    std::vector<DrillDecal> decals;
    std::vector<av::sim::DrillFlashThrow> flash_throws;
    std::vector<CloudburstVisual> clouds;
    av::sim::DrillBlind blind;
    std::shared_ptr<const av::sim::FlashRules> flash_rules;
    std::vector<DrillHitBurst> bursts;
    std::vector<DrillBloodImpact> blood_impacts;
    std::vector<BloodAnchorPose> blood_anchors;
    std::uint64_t effects_epoch{};
    std::vector<DrillKillEvent> kills;
    std::string kill_skin;
    bool kill_banner{};
    std::optional<CombatReport> combat_report;
    std::optional<double> death_age;
    float fade{};
    std::optional<float> damage_angle;
    IngameHudData ingame_hud;
    std::shared_ptr<const std::vector<HeadWallLine>> head_wall_lines;
    double player_floor{};
    double drill_seconds{};
    double agent_seconds{-1}; // bot-render-pose-v1
    unsigned visible_bots{};
    bool script_target{};
    std::string room_status;
    bool room_ready{};
    std::optional<av::net::Tick> duel_smoke_tick;
    OverlayNetworkStats network_stats;
    std::optional<av::net::ShotView> remote_view;
    std::vector<std::filesystem::path> script_shots;
};

void place_agent_head(av::agents::Instance& agent, std::span<const av::sim::HitShape> shapes,
                      const av::sim::DrillBodies& bodies)
{
    unsigned head = 0;
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        const auto& shape = shapes[i];
        if (shape.zone == av::sim::HitZone::head && bodies.is_skull(i) && head < agent.head.size()) {
            const auto axis = shape.orientation * av::sim::Vec3(0, 1, 0);
            agent.head[head++] = {glm::vec3(shape.center), glm::vec3(axis),
                                  float(shape.radius), float(shape.halfLength)};
        }
    }
}

struct Results {
    explicit Results(unsigned size) : ring(size) {}
    std::vector<Frame> ring;
    std::vector<double> times_ms;
    std::uint64_t frames{};
    std::uint64_t last_present_ns{};
    std::uint64_t bad_order{};
    double last_frame_ms{};

    void add(const Frame& frame, bool threaded, bool collect)
    {
        if (!frame.trace.valid(threaded)) {
            ++bad_order;
        }
        const auto now = av::monotonic_ns();
        if (last_present_ns) {
            last_frame_ms = static_cast<double>(now - last_present_ns) / 1'000'000.0;
            if (collect) {
                times_ms.push_back(last_frame_ms);
            }
        }
        last_present_ns = now;
        auto& recorded = ring[frames % ring.size()];
        recorded.id = frame.id;
        recorded.trace = frame.trace;
        ++frames;
    }
};

// The game waits for the oldest in-flight job before sampling another frame.
// Dispatch sent messages while waiting because DXGI can call into the window thread.
class RenderThread {
public:
    template<class Draw>
    RenderThread(unsigned lag, Draw draw, std::uint64_t previous = 0)
        : lag_(lag), progress_(CreateEventW(nullptr, FALSE, FALSE, nullptr), &CloseHandle),
          submitted_(previous), completed_(previous)
    {
        if (!progress_) {
            throw std::runtime_error("Cannot create the render completion event");
        }
        worker_ = std::thread([this, draw] {
            try {
                for (;;) {
                    std::unique_lock lock(mutex_);
                    ready_.wait(lock, [&] {
                        return stopping_ || (!pending_.empty() &&
                               started_ >= pending_.front().id + lag_);
                    });
                    if (pending_.empty()) {
                        return;
                    }
                    auto frame = std::move(pending_.front());
                    pending_.pop_front();
                    lock.unlock();
                    draw(frame);
                    lock.lock();
                    completed_ = frame.id;
                    SetEvent(progress_.get());
                }
            } catch (...) {
                std::scoped_lock lock(mutex_);
                error_ = std::current_exception();
                SetEvent(progress_.get());
            }
        });
    }

    ~RenderThread()
    {
        finish();
    }

    void wait_for_slot(std::uint64_t id)
    {
        wait_until(id > lag_ ? id - lag_ - 1 : 0);
    }

    void begin(std::uint64_t id)
    {
        {
            std::scoped_lock lock(mutex_);
            started_ = id;
        }
        ready_.notify_one();
    }

    void submit(Frame frame)
    {
        {
            std::scoped_lock lock(mutex_);
            pending_.push_back(std::move(frame));
            submitted_ = pending_.back().id;
        }
        ready_.notify_one();
    }

    void flush()
    {
        stop();
        wait_until(submitted_);
        worker_.join();
    }

private:
    void stop()
    {
        {
            std::scoped_lock lock(mutex_);
            stopping_ = true;
        }
        ready_.notify_one();
    }

    void finish() noexcept
    {
        if (worker_.joinable()) {
            stop();
            // Also dispatch sent messages if unwinding from a game-thread exception.
            const HANDLE handle = worker_.native_handle();
            while (MsgWaitForMultipleObjectsEx(1, &handle, INFINITE, QS_SENDMESSAGE,
                                               MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0 + 1) {
                dispatch_sent();
            }
            worker_.join();
        }
    }

    static void dispatch_sent()
    {
        MSG message{};
        PeekMessageW(&message, nullptr, WM_NULL, WM_NULL, PM_NOREMOVE | PM_QS_SENDMESSAGE);
    }

    void wait_until(std::uint64_t frame)
    {
        for (;;) {
            {
                std::scoped_lock lock(mutex_);
                if (error_) {
                    std::rethrow_exception(error_);
                }
                if (completed_ >= frame) {
                    return;
                }
            }
            const HANDLE event = progress_.get();
            const DWORD result = MsgWaitForMultipleObjectsEx(
                1, &event, INFINITE, QS_SENDMESSAGE, MWMO_INPUTAVAILABLE);
            if (result == WAIT_OBJECT_0 + 1) {
                dispatch_sent();
            } else if (result != WAIT_OBJECT_0) {
                throw std::runtime_error("Render completion wait failed");
            }
        }
    }

    unsigned lag_;
    std::unique_ptr<void, decltype(&CloseHandle)> progress_;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<Frame> pending_;
    std::exception_ptr error_;
    std::uint64_t started_{};
    std::uint64_t submitted_{};
    std::uint64_t completed_{};
    bool stopping_{};
};

const char* mode_name(ReflexMode mode)
{
    switch (mode) {
    case ReflexMode::on: return "on";
    case ReflexMode::boost: return "boost";
    default: return "off";
    }
}

nlohmann::json make_report(Results& results, const Options& options, const Settings& settings,
                          const av::Latency& latency, const av::D3D11Renderer& renderer,
                          unsigned cap)
{
    std::ranges::sort(results.times_ms);
    const auto percentile = [&](double fraction) {
        const auto& times = results.times_ms;
        if (times.empty()) {
            return 0.0;
        }
        const auto rank = static_cast<std::size_t>(std::ceil(fraction * times.size()));
        return times[rank - 1];
    };

    const auto stats = latency.stats();
    nlohmann::json report = {
        {"pipeline", options.threaded ? "valorant" : "lowest"},
        {"lag", options.threaded ? settings.lag : 0},
        {"frames", results.frames},
        {"frame_time_ms", {{"p50", percentile(0.5)}, {"p99", percentile(0.99)},
                           {"p99_9", percentile(0.999)}}},
        {"marker_order_ok", results.frames != 0 && results.bad_order == 0},
        {"bad_order_frames", results.bad_order},
        {"present", {{"tearing", renderer.tearing() && !options.vsync},
                     {"sync_interval", options.vsync ? 1 : 0},
                     {"buffer_width", renderer.width()}, {"buffer_height", renderer.height()},
                     {"stretched", options.stretched}, {"borderless", options.window.borderless}}},
        {"reflex", {
            {"requested", mode_name(options.reflex)},
            {"effective", mode_name(latency.effective_mode())},
            {"available", latency.available()}, {"cap_fps", cap},
            {"driver_interval_us", latency.driver_interval_us()},
            {"set_mode_status", latency.mode_status()}, {"driver_reports", stats.frames},
            {"get_latency_status", stats.report_status}, {"app_called_sleep", stats.driver_sleep},
            {"marker_errors", latency.marker_errors()}, {"sleep_errors", latency.sleep_errors()},
            {"last_marker_error", latency.last_marker_error()},
            {"pc_latency_ms", stats.pc_ms}, {"simulation_ms", stats.simulation_ms},
            {"render_submit_ms", stats.render_submit_ms}, {"present_ms", stats.present_ms},
            {"gpu_render_ms", stats.gpu_ms},
        }},
    };
    if (options.smoke || options.latency_report) {
        auto history = nlohmann::json::array();
        const auto keep = std::min<std::uint64_t>(results.ring.size(), results.frames);
        for (auto i = results.frames - keep; i < results.frames; ++i) {
            const auto& frame = results.ring[i % results.ring.size()];
            auto trace = nlohmann::json::array();
            for (unsigned j = 0; j < frame.trace.size; ++j) {
                const auto& entry = frame.trace.entries[j];
                trace.push_back({step_names[static_cast<unsigned>(entry.step)],
                                 entry.thread, entry.time_ns});
            }
            history.push_back({{"id", frame.id}, {"steps", std::move(trace)}});
        }
        report["trace"] = std::move(history);
    }
    return report;
}

}

nlohmann::json run(const Options& options, const Settings& settings,
                   const nlohmann::json& binds)
{
    const auto exit_keys = binds.at("exit").get<std::vector<unsigned>>();
    const auto cap = options.cap_fps.value_or(options.smoke ? settings.smoke_cap_fps
                                                           : settings.cap_fps);
    av::Window window(options.window);
    av::RawInput input(&window);
    // Keep NVAPI loaded until D3D11 has released the Reflex device.
    std::optional<av::Latency> latency_owner;
    const SIZE fixed_size = options.shot_size
        ? SIZE{static_cast<LONG>((*options.shot_size)[0]), static_cast<LONG>((*options.shot_size)[1])}
        : options.menu_size
            ? SIZE{static_cast<LONG>((*options.menu_size)[0]), static_cast<LONG>((*options.menu_size)[1])}
        : options.script_size
            ? SIZE{static_cast<LONG>((*options.script_size)[0]), static_cast<LONG>((*options.script_size)[1])}
        : options.smoke && options.play_test ? SIZE{2560, 1440} : SIZE{};
    av::D3D11Renderer renderer(window.handle(), options.stretched, fixed_size);
    auto& latency = latency_owner.emplace(renderer.device());
    Overlay overlay(renderer, settings.trace_frames);
    const bool solo = !options.online.solo.map.empty();
    const bool duel_smoke = !options.online.smoke_role.empty();
    const bool duel_smoke_host = options.online.smoke_role == L"host";
    std::optional<Menus> menus;
    if (options.use_menus) {
        menus.emplace(renderer, window.handle(), options.settings_file, *options.player,
                      options.menu_capture.value_or(options.duel_preview ? Screen::duel_setups
                          : (options.join_code || solo || duel_smoke) ? Screen::online : Screen::drills),
                      options.menu_tab,
                      options.rml_ui,
                      options.movement_ruleset);
        if (options.language) {
            menus->set_language(*options.language);
        }
        if (options.menu_capture == Screen::connecting) {
            menus->room_request.map = menus->selected().map;
        }
    }
    if (options.play_test) {
        menus->select_drill(*options.play_test);
    }
    // Round-only mode (see host_link.hpp). Menus stay constructed but are never drawn.
    std::optional<HostLink> host;
    enum class HostPhase { idle, loading, ready, playing, paused };
    HostPhase host_phase = HostPhase::idle;
    // handback-paint-v1: after a result the window keeps its last game frame (nothing new is drawn)
    // until the host says its results screen has painted, or 1.5 s pass.
    bool handback_pending = false;
    std::uint64_t handback_since = 0;
    // restart-key-v1: the restart bind (web $r -> ga()) pauses with reason "restart"; the window
    // stays up on its last frame while the host quits, reloads and starts the round again.
    bool restart_hold = false;
    std::uint64_t restart_since = 0;
    // Host rounds: the host's scene already carries its enemy rank (openVaim's server applies it), so
    // the round plays the scene as sent unless `load` names a rank (off, iron..radiant).
    std::optional<std::string> host_rank_id;
    std::chrono::steady_clock::time_point host_load_started{};
    nlohmann::json host_timings = nlohmann::json::object();
    bool host_shutdown = false;
    // Set once the shown round window has had the foreground; losing it afterwards (Alt+Tab,
    // a click on another monitor) pauses like Escape, because an owned window always stays
    // above its owner and would cover the host's window otherwise.
    bool host_had_focus = false;
    const char* host_pause_reason = "escape";
    nlohmann::json host_pause_detail = nlohmann::json::object();
    const HWND host_owner = reinterpret_cast<HWND>(options.owner_hwnd);
    if (options.host_pipe) {
        host.emplace(*options.host_pipe);
        if (host_owner) {
            if (!IsWindow(host_owner)) throw std::runtime_error("--owner-hwnd is not a window");
            // An owned window without WS_EX_APPWINDOW gets no taskbar button of its own.
            const auto ex = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
            SetWindowLongPtrW(window.handle(), GWL_EXSTYLE, ex & ~LONG_PTR(WS_EX_APPWINDOW));
            SetWindowLongPtrW(window.handle(), GWLP_HWNDPARENT,
                              reinterpret_cast<LONG_PTR>(host_owner));
        }
    }
    const auto host_show = [&] {
        const HWND self = window.handle();
        MONITORINFO info{sizeof(info)};
        const auto monitor = MonitorFromWindow(
            host_owner && IsWindow(host_owner) ? host_owner : self, MONITOR_DEFAULTTONEAREST);
        if (GetMonitorInfoW(monitor, &info)) {
            const auto& r = info.rcMonitor;
            SetWindowPos(self, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                         SWP_SHOWWINDOW);
        } else {
            ShowWindow(self, SW_SHOW);
        }
        // The host just had the user's click, so it may hand over the foreground; attaching to
        // the foreground thread's input covers the cases where Windows would refuse.
        const DWORD me = GetCurrentThreadId();
        const DWORD front = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const bool attach = front && front != me && AttachThreadInput(me, front, TRUE);
        SetForegroundWindow(self);
        SetFocus(self);
        if (attach) AttachThreadInput(me, front, FALSE);
    };
    // give_focus: hand the foreground to the host (Escape, round end). Not after a focus loss:
    // the player went somewhere else on purpose.
    const auto host_hide = [&](bool give_focus = true) {
        // handback-focus-v1: a hidden window must not keep the mouse (capture or clip), or the
        // host page gets no clicks after the round.
        if (GetCapture() == window.handle()) ReleaseCapture();
        ClipCursor(nullptr);
        // handback-focus-v2: hand the foreground to the host while this window still owns it, then
        // hide. Hiding first let Windows activate the taskbar in between, and it stayed on top.
        if (give_focus && host_owner && IsWindow(host_owner)) SetForegroundWindow(host_owner);
        ShowWindow(window.handle(), SW_HIDE);
        if (give_focus) mark_host_fullscreen(host_owner);
    };
    av::RoundPriority priority;
    av::ViewAngles view;
    Results results(settings.trace_frames);
    std::unique_ptr<av::StaticMap> map;
    std::string loaded_map;
    std::optional<FreeCamera> free_camera;
    av::MapEnvironment map_environment;
    av::MapDrawStats map_stats;
    av::SceneTarget scene;
    std::array<unsigned, 2> scene_size{};
    std::shared_ptr<av::Viewmodel> viewmodel;
    struct SlotLoadStatus {
        bool fell_back = false;
        std::string error;
    };
    std::array<std::shared_ptr<av::Viewmodel>, 3> slot_viewmodels;
    std::array<DrillSkin, 3> slot_skins;
    // ability-weapon-view-v1: guns an ability hands you (Chamber Headhunter / Tour de Force, Jett Blade
    // Storm) are not in a loadout slot, so they need their own viewmodels. Keyed by weapon id; a failed
    // load is cached as null so it is not retried every frame.
    std::unordered_map<std::string, std::shared_ptr<av::Viewmodel>> ability_viewmodels;
    std::array<SlotLoadStatus, 3> slot_load_status;
    DrillSkin drill_skin;
    SlotLoadStatus drill_skin_status;
    std::string active_skin;
    std::optional<DrillSession> drill;
    std::shared_ptr<const av::sim::FlashRules> flash_rules;
    std::optional<OnlineSession> online;
    std::string loaded_online_weapon;
    std::optional<av::sim::DrillBodies> online_bodies;
    std::optional<av::MapCamera> online_wait_camera;
    std::unique_ptr<av::StaticMap> staged_online_map;
    std::optional<MapPose> staged_online_pose;
    std::string staged_online_name;
    std::uint32_t attempted_online_load = 0;
    std::future<RoomConnection> connecting;
    std::future<std::unique_ptr<av::StaticMap>> map_preload;
    std::string map_preload_name;
    std::optional<std::uint64_t> connect_started;
    std::future<nlohmann::json> party_request;
    std::future<nlohmann::json> party_heartbeat;
    std::string party_operation;
    auto next_party_refresh = std::chrono::steady_clock::now();
    auto next_party_heartbeat = next_party_refresh;
    bool duel_smoke_begin = duel_smoke;
    bool duel_smoke_ready = false;
    std::optional<std::chrono::steady_clock::time_point> duel_smoke_round;
    std::mutex displayed_mutex;
    std::optional<av::net::ShotView> displayed;
    std::optional<DrillAudio> audio;
    const bool playback = options.capture && !options.smoke && !options.play_test &&
                          !options.menu_capture && !options.menu_flow && !options.latency_report;
    std::optional<DrillDraw> drill_draw;
    std::optional<AbilityWorldFx> ability_world_fx; // ability-world-fx-v1
    std::optional<AgentWorldFx> agent_world_fx; // agent-world-fx-v1
    std::optional<StudioSky> studio_sky; // studio-sky-native-v1
    std::optional<BladeStormVfx> bladestorm_vfx; // jett-ult-v1
    std::optional<TourDeForceVfx> tourdeforce_vfx; // tourdeforce-vfx-v1
    std::optional<ContrailVfx> contrail_vfx; // contrail-v1
    std::optional<IsoArenaVfx> iso_arena; // iso-arena-native-v1
    std::optional<AgentSmoke> agent_smoke; // agent-smoke-v1
    wall_spray::Renderer wall_spray_renderer(av::executable_folder()); // wall-spray-v1
    std::optional<KillBanner> kill_banner;
    const CollectionCatalog catalog = CollectionCatalog::load(av::executable_folder() / "data");
    std::optional<IngameHud> ingame_hud;
    std::optional<av::Crosshair> crosshair;
    auto profile = options.crosshair ? av::read_json(*options.crosshair)
                                      : nlohmann::json::object();
    const auto session_start = av::monotonic_ns();
    if (!options.viewmodel.empty()) {
        const auto root = av::executable_folder();
        const auto pack = viewmodel_pack(root, options.viewmodel);
        viewmodel = std::make_shared<av::Viewmodel>(renderer.device(), pack, root, pack.stem().string());
    }
    if (options.map_mode == MapMode::free_camera) {
        const auto root = av::executable_folder();
        const auto data = root / "data";
        const auto pose = map_poses(data, options.map, settings.fov_16_9).front();
        map = std::make_unique<av::StaticMap>(renderer.device(), map_pack(root, options.map),
                                              map_sky(root));
        loaded_map.clear();
        for (const wchar_t ch : options.map) loaded_map.push_back(static_cast<char>(ch));
        free_camera.emplace(data, binds, pose.camera);
        map_environment = pose.environment;
        constexpr double degrees = 180 / std::numbers::pi;
        view.yaw = pose.camera.yaw * degrees;
        view.pitch = pose.camera.pitch * degrees;
    }
    if (options.crosshair || map || viewmodel) {
        crosshair.emplace(renderer.device(), av::executable_folder(), true);
    }

    const auto marker = [&](Frame& frame, FrameStep step, LatencyMarker name) {
        frame.trace.record(step);
        latency.mark(frame.id, name);
    };
    const auto test_signal = [&](const char* stage) {
        auto path = *options.output;
        path.replace_extension(stage);
        std::ofstream signal(path);
        signal << stage << '\n';
        if (!signal) {
            throw std::runtime_error("Cannot write play test stage");
        }
    };
    bool signaled_play = false, signaled_hit = false, signaled_impact = false;
    bool signaled_flash = false, signaled_kill = false;
    unsigned peak_visible_bots = 0;
    std::optional<double> capture_started;
    bool captured = false;
    std::atomic_bool death_captured = false;
    nlohmann::json duel_smoke_image;

    const auto draw = [&](Frame& frame) {
        // settings-forward-v1: same source as player_settings() (defined further down).
        static const PlayerSettings draw_defaults;
        const PlayerSettings& draw_settings = menus ? menus->settings()
            : (options.player ? *options.player : draw_defaults);
        if (options.threaded) {
            renderer.wait_for_frame();
        }
        if (!renderer.resize()) {
            if (!frame.script_shots.empty()) {
                throw std::runtime_error("Render target unavailable for script shot");
            }
            return;
        }
        const bool match_overlay_visible = menus && menus->match_overlay_visible();
        const bool buy_menu_visible = menus && menus->buy_menu_visible();
        // Do not reveal the map until the server has every player's map-ready acknowledgement.
        if (online && menus && !frame.room_ready) {
            menus->draw_connecting(renderer);
            return;
        }
        marker(frame, FrameStep::render_submit_start, LatencyMarker::render_submit_start);
        frame.trace.record(FrameStep::render);
        auto video = options.map_video;
        auto agent_shadow_mode = av::AgentShadowMode::blob;
        const int aa = menus ? menus->settings().anti_aliasing : options.anti_aliasing.value_or(0);
        const auto split_effect = menus
            ? video_split_effect(video_split_settings(menus->settings()))
            : VideoSplitEffect{};
        if (menus) {
            video.samples = av::aa_samples(aa);
            video.anisotropy = menus->settings().anisotropic_filtering;
            video.valorant_lighting |= menus->settings().valorant_lighting;
            video.skybox = video.skybox && menus->settings().skybox;
            video.shadows &= split_effect.sun_shadows;
            video.shadow_cascades &= menus->settings().shadow_cascades;
            video.ssao &= menus->settings().ssao;
            video.map_vfx &= menus->settings().map_vfx;
            video.map_vfx_density = menus->settings().map_vfx_density;
            video.point_lamps = split_effect.point_lamps;
            video.spot_lamps = split_effect.spot_lamps;
            video.flat_textures = split_effect.flat_textures;
            video.map_culling = split_effect.map_culling;
            agent_shadow_mode = static_cast<av::AgentShadowMode>(
                std::clamp(menus->settings().agent_shadows, 0, 1));
        }
        const auto layout = render_scale_layout(renderer.width(), renderer.height(),
            menus ? menus->settings().render_scale : render_scale_default);
        // port: app/site/next/js/Dc2Dm9E6.js:2 (renderSize) @91eb5be. The 3D
        // scene draws at the scaled size and finish upscales it to the full back
        // buffer, so the HUD, crosshair and menus below stay at native size.
        scene.reset(renderer.device(), layout.scene_width, layout.scene_height, video.samples, aa == 1);
        video.samples = 1;
        const av::agents::GroundShadows* agent_shadows = nullptr;
        if (drill_draw) {
            agent_shadows = &drill_draw->prepare_agent_shadows(renderer.context(),
                options.agent_shadows.value_or(agent_shadow_mode), frame.agents, frame.map_camera);
            drill_draw->set_blood_anchors(frame.blood_anchors);
        }
        std::optional<std::array<float, 3>> muzzle_view;
        std::array<std::optional<std::array<float, 3>>, 5> knife_views;
        if (frame.viewmodel && frame.hud.scope == 0) {
            frame.viewmodel->prepare(frame.weapon);
            muzzle_view = frame.viewmodel->muzzle_view_position();
            // ads-crosshair-follow-v1: ads-session.mjs offsets() project(adsReticleQ, 1, world fov).
            frame.hud.offset_x = frame.hud.offset_y = 0.f;
            if (const auto d = frame.viewmodel->ads_reticle_direction(); d && (*d)[2] < -1e-6f) {
                const float aspect = renderer.height() ? float(renderer.width()) / renderer.height()
                                                       : 16.f / 9.f;
                const float tan_h = std::tan(frame.map_camera.fov_16_9 * 3.14159265f / 360.f);
                frame.hud.offset_x = (*d)[0] / -(*d)[2] / tan_h / 2.f;
                frame.hud.offset_y = -(*d)[1] / -(*d)[2] / (tan_h / aspect) / 2.f;
            }
            for (unsigned i = 0; i < 5; ++i) {
                knife_views[i] = frame.viewmodel->knife_marker_view_position(i);
            }
        }
        if (drill_draw && !frame.tracers.empty()) {
            drill_draw->resolve_tracers(frame.tracers, frame.map_camera,
                                        frame.weapon.fov_horizontal, muzzle_view, knife_views);
        }
        const float background[] = {0.035f, 0.047f, 0.060f, 1.0f};
        // iso-arena-native-v1: Kill Contract arena while the drill runs an Iso duel (Studio only).
        const auto iso_duel = drill && !map ? drill->round().iso_duel() : std::nullopt;
        const bool iso_arena_on = iso_duel && iso_arena && iso_arena->ready();
        const auto draw_shapes = [&](ID3D11RenderTargetView* target,
                                     ID3D11DepthStencilView* depth, unsigned w, unsigned h) {
            scene_size = {w, h};
            static const av::sim::FlashRules empty_flash;
            drill_draw->draw(renderer.context(), target, depth, w, h, frame.map_camera,
                             map_environment, drill ? std::span<const av::sim::Triangle>(drill->blocks())
                                                    : std::span<const av::sim::Triangle>{}, frame.shapes,
                             frame.drill_seconds, frame.agents, frame.tracers, frame.decals,
                             frame.flash_throws,
                             frame.flash_rules ? *frame.flash_rules : empty_flash, frame.blind,
                             frame.bursts, video.anisotropy, video.ssao, map != nullptr,
                             frame.blood_impacts, frame.effects_epoch,
                             frame.head_wall_lines ? std::span<const HeadWallLine>{*frame.head_wall_lines}
                                                   : std::span<const HeadWallLine>{},
                             frame.player_floor, {}, draw_settings.target_pulse,
                             parse_hex_rgb(draw_settings.ball_color), // settings-forward-v1
                             drill ? drill->block_colors()
                                   : std::span<const std::optional<BlockSurface>>{},
                             frame.agent_seconds,
                             drill ? drill->crate_occluders() : std::span<const CrateOccluder>{},
                             drill && !map ? drill->studio_light() : nullptr);
            if (iso_arena_on) {
                std::vector<IsoArenaCover> covers;
                for (const auto& block : drill->drill_file().doc.blocks) {
                    const auto it = block.extras.find("dropAt");
                    if (it == block.extras.end() || !it->is_number() || it->get<double>() <= 0) continue;
                    covers.push_back({{block.position.x, block.position.y, block.position.z},
                                      {block.size.x, block.size.y, block.size.z}, block.rotationY});
                }
                iso_arena->draw(renderer.context(), target, depth ? depth : drill_draw->depth_view(),
                                w, h, frame.map_camera, frame.drill_seconds, *iso_duel, covers);
            }
            wall_spray_renderer.draw(renderer.device(), renderer.context(), target, depth, w, h,
                                     frame.map_camera, 0);
            // ability-world-fx-v1: Jett Cloudburst ball/trail/smoke in the world.
            if (drill) {
                if (ability_world_fx) {
                    ability_world_fx->draw(renderer.context(), target, depth, w, h, frame.map_camera,
                                           frame.drill_seconds,
                                           static_cast<std::int64_t>(drill->round().tick()),
                                           drill->round().ability_state(),
                                           drill->round().cloudburst_rules());
                }
                // agent-world-fx-v1: Iso shield orb/bar and bot shield, Raze satchel/blast/rocket.
                if (agent_world_fx) {
                    // iso-arena-native-v1: Studio drills test against the drill's own depth too, so the
                    // Iso shield hides behind the Kill Contract covers.
                    agent_world_fx->draw(renderer.context(), target,
                                         depth ? depth : drill_draw->depth_view(), w, h, frame.map_camera,
                                         frame.drill_seconds,
                                         static_cast<std::int64_t>(drill->round().tick()),
                                         drill->round().ability_state(), drill->round().bots());
                }
                // jett-ult-v1: Blade Storm world knife trails and wind swirl.
                if (bladestorm_vfx && !frame.tracers.empty()) {
                    std::vector<BladeStormTrail> blade_trails;
                    for (const auto& tracer : frame.tracers) {
                        if (tracer.bladestorm) {
                            blade_trails.push_back({tracer.start, tracer.end, tracer.seconds,
                                                    tracer.blade_burst});
                        }
                    }
                    if (!blade_trails.empty()) {
                        bladestorm_vfx->draw(renderer.context(), target, depth, w, h,
                                             frame.map_camera, blade_trails, frame.drill_seconds);
                    }
                }
                // tourdeforce-vfx-v1: Chamber Tour de Force beam tracer.
                if (tourdeforce_vfx && !frame.tracers.empty()) {
                    std::vector<TourDeForceTrail> tour_trails;
                    for (const auto& tracer : frame.tracers) {
                        if (tracer.tourdeforce) {
                            tour_trails.push_back({tracer.start, tracer.end, tracer.seconds});
                        }
                    }
                    if (!tour_trails.empty()) {
                        tourdeforce_vfx->draw(renderer.context(), target, depth, w, h,
                                              frame.map_camera, tour_trails, frame.drill_seconds);
                    }
                }
                // contrail-v1: Operator, Marshal and Outlaw contrails (Original tracers).
                if (contrail_vfx && !frame.tracers.empty()) {
                    std::vector<ContrailTrail> contrails;
                    for (const auto& tracer : frame.tracers) {
                        if (tracer.contrail) {
                            contrails.push_back({tracer.start, tracer.end, tracer.seconds,
                                                 tracer.contrail_hit,
                                                 static_cast<ContrailKind>(tracer.contrail)});
                        }
                    }
                    if (!contrails.empty()) {
                        contrail_vfx->draw(renderer.context(), target, depth, w, h,
                                           frame.map_camera, contrails, frame.drill_seconds);
                    }
                }
                // agent-smoke-v1: the real VALORANT Cloudburst cloud on top of the shell
                // (OkAdunfX.js createPlayerSmokeNodes: id player-jett-<born>, y - .65, team enemy).
                if (agent_smoke) {
                    std::vector<SmokeNode> smoke_nodes;
                    const auto& abilities = drill->round().ability_state();
                    if (abilities.agent == av::sim::AgentId::jett && abilities.enabled) {
                        for (const auto& zone : abilities.cloudburst.zones) {
                            if (zone.bornTick < 0) continue;
                            SmokeNode node;
                            node.id = "player-jett-" + std::to_string(zone.bornTick);
                            node.agent = "jett";
                            node.team = "enemy";
                            node.at = double(zone.bornTick) * av::sim::tick_seconds;
                            node.position = {float(zone.position.x), float(zone.position.y - .65),
                                             float(zone.position.z)};
                            smoke_nodes.push_back(std::move(node));
                        }
                    }
                    // Same clock as the zones' bornTick.
                    agent_smoke->draw(renderer.context(), target, depth, w, h, frame.map_camera,
                                      double(drill->round().tick()) * av::sim::tick_seconds,
                                      smoke_nodes);
                }
            }
        };
        if (map) {
            map_stats = map->draw(renderer.context(), scene.target(), layout.scene_width,
                                   layout.scene_height, frame.map_camera, map_environment,
                                   video, options.pvs && video.map_culling, -1,
                                   drill_draw ? av::MapOpaquePass(draw_shapes) : av::MapOpaquePass{},
                                   agent_shadows);
        } else if (drill_draw) {
            renderer.clear(background);
            const auto* studio = drill ? drill->studio_light() : nullptr;
            if (studio && studio->sky_color) { // studio-sky-color-v1
                const float sky[] = {float(studio->sky_color->x), float(studio->sky_color->y),
                                     float(studio->sky_color->z), 1.0f};
                renderer.context()->ClearRenderTargetView(scene.target(), sky);
            } else {
                renderer.context()->ClearRenderTargetView(scene.target(), background);
            }
            if (iso_arena_on) { // iso-arena-native-v1: the Kill Contract sky dome is the backdrop
                iso_arena->draw_sky(renderer.context(), scene.target(), layout.scene_width,
                                    layout.scene_height, frame.map_camera, frame.drill_seconds);
            } else if (studio_sky && video.skybox) { // studio-sky-native-v1: Studio arena panorama
                studio_sky->draw(renderer.context(), scene.target(), layout.scene_width,
                                 layout.scene_height, frame.map_camera);
            }
            draw_shapes(scene.target(), nullptr, layout.scene_width, layout.scene_height);
        } else {
            renderer.clear(background);
            renderer.context()->ClearRenderTargetView(scene.target(), background);
            renderer.draw_reference(frame.yaw, frame.pitch, settings.fov_16_9, scene.target(),
                                    layout.scene_width, layout.scene_height);
        }
        if (frame.viewmodel && frame.hud.scope == 0) {
            auto weapon = frame.weapon;
            weapon.world_camera = frame.map_camera; // muzzle-port-v1
            weapon.anisotropy = video.anisotropy;
            weapon.valorant_lighting = video.valorant_lighting;
            if (map && video.valorant_lighting) {
                weapon.map_lighting = map->viewmodel_lighting(frame.map_camera, map_environment, video);
            }
            frame.viewmodel->draw(renderer.context(), scene.target(), layout.scene_width,
                                  layout.scene_height, weapon);
        }
        scene.finish(renderer.context(), renderer.target(), frame.fade);
        if (crosshair && !frame.combat_report && frame.fade == 0) {
            auto hud = frame.hud;
            hud.stretch = options.stretched ? .75f : 1.f;
            hud.movement_error_px *= renderer.height();
            hud.firing_error_px *= renderer.height();
            crosshair->draw(renderer.context(), renderer.target(), renderer.width(),
                            renderer.height(), profile, hud);
        }
        if (ingame_hud && frame.ingame_hud.active && frame.fade < 1) {
            ingame_hud->draw(renderer.context(), renderer.target(), renderer.width(),
                             renderer.height(), frame.ingame_hud);
        }
        // M5.6: the flash whiteout sits over the gun and crosshair, like the real flash.
        if (drill_draw && frame.flash_rules && !frame.combat_report && frame.fade == 0 &&
            frame.blind.active(frame.drill_seconds)) {
            const double fade = std::min(.35, std::max(.05, frame.blind.seconds));
            const double amount = std::clamp(
                (frame.blind.until - frame.drill_seconds) / fade, 0., 1.);
            drill_draw->draw_blind(renderer.context(), renderer.target(), renderer.width(),
                                   renderer.height(), frame.map_camera, frame.blind.source,
                                   amount, draw_settings.flash_look,
                                   draw_settings.flash_soft_luma); // settings-forward-v1
        }
        if (frame.combat_report && frame.fade < 1 && !match_overlay_visible && !buy_menu_visible) {
            menus->draw_combat_report(renderer, *frame.combat_report, 1 - frame.fade);
        } else if (!frame.room_status.empty() && frame.fade < 1 && !match_overlay_visible && !buy_menu_visible) {
            menus->draw_online_hud(renderer, frame.room_status);
        }
        if (kill_banner && frame.kill_banner && !frame.combat_report && frame.fade < 1) {
            kill_banner->draw(renderer.context(), renderer.target(), renderer.width(),
                              renderer.height(), frame.kills, frame.drill_seconds,
                              frame.kill_skin);
        }
        // S42 performance counter: player choice, shown only while a round runs.
        const int frame_meter = menus ? menus->settings().performance_counter : 1;
        overlay.draw(renderer, latency, results.last_frame_ms, frame.dx, frame.dy,
                     frame.network_stats, frame.damage_angle, frame_meter,
                     frame.ingame_hud.active);
        if (match_overlay_visible) {
            menus->draw_match_overlay(renderer, settings.fov_16_9, latency.available());
        } else if (buy_menu_visible) {
            menus->draw_buy_menu(renderer, settings.fov_16_9, latency.available());
        }
        if (options.death_shot && !death_captured && frame.death_age) {
            if (std::getenv("AIMVAL_TEST_DEATH_SEQ")) {
                static int seq_index = 0;
                constexpr std::array<double, 2> seq_ages{0.2, 0.6};
                if (seq_index < 2 && *frame.death_age >= seq_ages[seq_index]) {
                    auto seq_path = *options.death_shot;
                    seq_path.replace_filename(seq_path.stem().wstring() + L"-" +
                        std::to_wstring(seq_index) + seq_path.extension().wstring());
                    auto temporary = seq_path;
                    temporary += L".tmp";
                    save_render_target_png(temporary, renderer.device(), renderer.context(), renderer.target());
                    std::filesystem::rename(temporary, seq_path);
                    ++seq_index;
                }
            }
            if (*frame.death_age >= options.weapon_view.seconds) {
                auto temporary = *options.death_shot;
                temporary += L".tmp";
                save_render_target_png(temporary, renderer.device(), renderer.context(), renderer.target());
                std::filesystem::rename(temporary, *options.death_shot);
                death_captured = true;
            }
        }
        if (solo && options.output && !captured && frame.room_ready && frame.network_stats.rtt_ms) {
            if (!capture_started) capture_started = frame.drill_seconds;
            if (frame.drill_seconds - *capture_started >= options.weapon_view.seconds) {
                auto temporary = *options.output;
                temporary += L".tmp";
                save_render_target_png(temporary, renderer.device(), renderer.context(), renderer.target());
                std::filesystem::rename(temporary, *options.output);
                captured = true;
            }
        }
        if (frame.duel_smoke_tick && duel_smoke_image.is_null()) {
            const auto output = av::executable_folder() / "duel-smoke.png";
            auto temporary = output;
            temporary += L".tmp";
            save_render_target_png(temporary, renderer.device(), renderer.context(), renderer.target());
            std::filesystem::rename(temporary, output);
            duel_smoke_image = {{"file", output.filename().string()}, {"phase", "fight"},
                                {"tick", *frame.duel_smoke_tick},
                                {"width", renderer.width()}, {"height", renderer.height()}};
        }
        for (const auto& shot_path : frame.script_shots) {
            auto temporary = shot_path;
            temporary += L".tmp";
            save_render_target_png(temporary, renderer.device(), renderer.context(), renderer.target());
            std::filesystem::rename(temporary, shot_path);
        }
        marker(frame, FrameStep::render_submit_end, LatencyMarker::render_submit_end);
        marker(frame, FrameStep::present_start, LatencyMarker::present_start);
        frame.trace.record(FrameStep::present);
        const bool visible = renderer.present(options.vsync);
        marker(frame, FrameStep::present_end, LatencyMarker::present_end);
        if (visible && !frame.room_status.empty()) {
            std::scoped_lock lock(displayed_mutex);
            displayed = frame.remote_view;
        }
        if (visible || options.window.hidden) {
            peak_visible_bots = std::max(peak_visible_bots, frame.visible_bots);
            results.add(frame, options.threaded,
                        options.smoke || options.latency_report || options.play_test);
            if (options.play_test && !options.smoke && !options.script) {
                if (!signaled_impact && !frame.decals.empty() && !frame.tracers.empty()) {
                    signaled_impact = true;
                    test_signal("impact");
                    Sleep(250); // Keep the tracer visible for the external capture.
                }
                if (!signaled_flash && frame.flash_rules && frame.blind.seconds > .05
                    && frame.blind.active(frame.drill_seconds)) {
                    signaled_flash = true;
                    test_signal("flash");
                    Sleep(250); // Hold the whiteout for the external window capture.
                }
                if (!signaled_play && frame.script_target && frame.weapon.seconds >= .7f) {
                    signaled_play = true;
                    test_signal("playing");
                }
                if (!signaled_hit && frame.hud.hit) {
                    signaled_hit = true;
                    test_signal("hit");
                    Sleep(250); // Hold the presented frame for the external window capture.
                }
                if (!signaled_kill && !frame.kills.empty() && frame.kill_banner) {
                    signaled_kill = true;
                    test_signal("kill");
                    Sleep(250);
                }
            }
        }
    };

    std::optional<RenderThread> render_thread;
    if (options.threaded && !menus) {
        render_thread.emplace(settings.lag, draw);
    }
    const auto root = av::executable_folder();
    const PlayerSettings default_player;
    const auto player_settings = [&]() -> const PlayerSettings& {
        return menus ? menus->settings() : (options.player ? *options.player : default_player);
    };
    const auto update_audio_volume = [&] {
        if (audio) {
            audio->set_volume(player_settings().volume, menus ? menus->ui_prefs().sfx_volume : 1.0f);
            audio->set_feedback_sounds(player_settings().hit_sound, player_settings().kill_sound); // settings-forward-v1
        }
    };
    audio.emplace(root, playback);
    update_audio_volume();
    if (free_camera) {
        (void)audio->start_ambience(std::filesystem::path(options.map).string());
    }
    const auto stop_render_thread = [&] {
        if (render_thread) {
            render_thread->flush();
            render_thread.reset();
        }
    };
    const auto active_ui_prefs = [&]() -> UiPreferences {
        if (options.output && (options.play_test || !options.online.solo.map.empty() ||
                               !options.online.smoke_role.empty())) {
            const auto path = ui_preferences_path(*options.output);
            return std::filesystem::exists(path) ? load_ui_preferences(path) : UiPreferences{};
        }
        return menus->ui_prefs();
    };
    // port: app/collection.js (equipped skin per weapon) @f74986c
    // port: app/site/aim-viewmodel/knife.equip.json (melee draw) @f74986c
    const auto preload_slot_viewmodels = [&](auto&& slot_weapon_fn, auto&& skin_key_fn,
                                             auto&& viewmodel_weapon_fn, int active_slot,
                                             const UiPreferences& preferences, int only_slot = -1) {
        // restart-fast-v1: the next round keeps a slot's built viewmodel when the pack and skin
        // are the same (the active gun already worked this way); rebuilding them cost seconds.
        const auto kept_viewmodels = slot_viewmodels;
        const auto kept_skins = slot_skins;
        if (only_slot < 0) {
            slot_viewmodels = {};
            slot_skins = {};
            slot_load_status = {};
        } else {
            // buy-menu-v1: reload just the slot a buy changed.
            slot_viewmodels[only_slot].reset();
            slot_skins[only_slot] = {};
            slot_load_status[only_slot] = {};
        }
        for (int slot = 0; slot < 3; ++slot) {
            if (only_slot >= 0 && slot != only_slot) continue;
            if (slot_weapon_fn(slot).empty()) continue;
            if (slot == active_slot && viewmodel) {
                slot_skins[slot] = drill_skin;
                slot_load_status[slot] = drill_skin_status;
                slot_viewmodels[slot] = viewmodel;
                viewmodel->prepare(renderer.target(), renderer.width(), renderer.height());
                continue;
            }
            const auto preference = skin_key_fn(slot);
            auto selected = preferences.equipped_skin(preference);
            if (preference == "melee" && selected == "default") {
                // The Collection Tactical Knife has no pack; the generic knife pack stands in.
                selected.clear();
            }
            const auto weapon = viewmodel_weapon_fn(slot);
            const auto skin = select_drill_skin(root, {weapon.begin(), weapon.end()},
                                                {selected.begin(), selected.end()});
            if (skin.pack.empty()) continue;
            const auto load_slot_pack = [&](const DrillSkin& candidate) {
                slot_skins[slot] = candidate;
                slot_viewmodels[slot].reset();
                if (only_slot < 0) {
                    for (std::size_t k = 0; k < kept_viewmodels.size(); ++k) {
                        if (kept_viewmodels[k] && kept_viewmodels[k] != viewmodel &&
                            kept_skins[k].pack == candidate.pack && kept_skins[k].id == candidate.id) {
                            slot_viewmodels[slot] = kept_viewmodels[k];
                            break;
                        }
                    }
                }
                if (!slot_viewmodels[slot]) slot_viewmodels[slot] = std::make_shared<av::Viewmodel>(
                    renderer.device(), candidate.pack, root, candidate.id);
                slot_viewmodels[slot]->prepare(renderer.target(), renderer.width(), renderer.height());
            };
            try {
                load_slot_pack(skin);
            } catch (const std::exception& error) {
                if ((options.play_test && !options.script) || !options.viewmodel.empty()) {
                    throw;
                }
                av::log(av::LogLevel::warning,
                        std::format("Viewmodel pack {} failed to load for slot {}: {}",
                                    skin.pack.string(), slot, error.what()));
                slot_load_status[slot] = {true, error.what()};
                slot_skins[slot] = {};
                slot_viewmodels[slot].reset();
                const auto fallback = select_drill_skin(root, {weapon.begin(), weapon.end()}, L"");
                if (!fallback.pack.empty() && fallback.pack != skin.pack) {
                    try {
                        load_slot_pack(fallback);
                    } catch (const std::exception& fallback_error) {
                        av::log(av::LogLevel::warning,
                                std::format("Default viewmodel pack {} failed to load for slot {}: {}",
                                            fallback.pack.string(), slot, fallback_error.what()));
                        slot_skins[slot] = {};
                        slot_viewmodels[slot].reset();
                    }
                }
            }
        }
    };
    const auto ability_viewmodel = [&](const std::string& id) -> std::shared_ptr<av::Viewmodel> {
        if (const auto it = ability_viewmodels.find(id); it != ability_viewmodels.end()) return it->second;
        std::shared_ptr<av::Viewmodel> loaded;
        const auto skin = select_drill_skin(root, {id.begin(), id.end()}, L"");
        if (!skin.pack.empty()) {
            try {
                loaded = std::make_shared<av::Viewmodel>(renderer.device(), skin.pack, root, skin.id);
                loaded->prepare(renderer.target(), renderer.width(), renderer.height());
            } catch (const std::exception& error) {
                av::log(av::LogLevel::warning, std::format("Ability viewmodel {} failed to load: {}",
                                                           skin.pack.string(), error.what()));
                loaded.reset();
            }
        } else {
            av::log(av::LogLevel::warning, std::format("No viewmodel pack for ability weapon {}", id));
        }
        ability_viewmodels[id] = loaded;
        return loaded;
    };
    const auto preload_viewmodels = [&](const DrillSession& session) {
        preload_slot_viewmodels(
            [&](int slot) -> std::string_view { return session.slot_weapon(slot); },
            [&](int slot) { return session.skin_key(slot); },
            [&](int slot) { return session.viewmodel_weapon(slot); },
            session.active_slot(), active_ui_prefs());
        // ability-weapon-view-v1: load the agent's ability guns with the round, not at the first press.
        const auto agent = session.round().ability_state().agent;
        if (agent == av::sim::AgentId::chamber) {
            (void)ability_viewmodel("headhunter");
            (void)ability_viewmodel("tourdeforce");
        } else if (agent == av::sim::AgentId::jett) {
            (void)ability_viewmodel("bladestorm");
        }
    };
    bool record_saved = false;
    const auto show_results = [&](const SessionPresentation::Result& run) {
        const auto& result = run.stats;
        if (host) {
            // The host owns History and the results screen; nothing is saved here.
            auto shots = nlohmann::json::array();
            for (const auto& sample : result.shootingErrors) {
                shots.push_back({{"tick", sample.tick}, {"movement", sample.movement},
                                 {"firing", sample.firing}});
            }
            auto kills = nlohmann::json::array();
            for (const auto& kill : result.killLog) {
                nlohmann::json entry{{"id", kill.id}, {"missesBefore", kill.missesBefore}};
                if (kill.reactionTicks) entry["reactionTicks"] = *kill.reactionTicks;
                kills.push_back(std::move(entry));
            }
            nlohmann::json body{
                {"drill", std::string(run.id)}, {"score", result.score}, {"time", result.time},
                {"kills", result.kills}, {"shots", result.shots}, {"hits", result.hits},
                {"headshots", result.headshots}, {"accuracy", result.hit_rate()},
                {"playerDied", result.playerDied}, {"endReason", result.endReason},
                {"damageTaken", result.damageTaken}, {"rank", result.rank},
                {"unranked", drill && drill->used_unranked_aids()},
                {"killLog", std::move(kills)}, {"shootingErrors", std::move(shots)}};
            // Raw counters the web results screen reads (OkAdunfX up(): humanoid hits, enemy shots, flashes).
            body["humanoidHits"] = result.humanoidHits;
            body["enemyShotsFaced"] = result.enemyShotsFaced;
            body["enemyShotsHit"] = result.enemyShotsHit;
            body["healthLeft"] = result.healthLeft;
            body["expired"] = result.expired;
            body["flashesFaced"] = result.flashesFaced;
            body["flashesBlinded"] = result.flashesBlinded;
            body["flashBlindSeconds"] = result.flashBlindSeconds;
            body["fell"] = result.fell;
            // Tracking score inputs (web Dc(): covered/coveredHead ticks, zones, percent or ms scoring).
            body["covered"] = result.covered;
            body["coveredHead"] = result.coveredHead;
            body["trackingZones"] = result.trackingZones;
            body["trackPct"] = result.trackPct;
            body["trackMs"] = result.trackMs;
            if (drill) body["configuredDuration"] = drill->drill_file().doc.rules.duration;
            if (result.targetsTotal) body["targetsTotal"] = *result.targetsTotal;
            if (result.stars) body["stars"] = *result.stars;
            // round-record-v1: per-shot data (lives, kill feed, layout, smoothness, replay); see
            // engine/sim/src/drill_record.hpp. The bridge turns it into the web's onRoundComplete arguments.
            if (drill) {
                const auto& rec = drill->round().record();
                body["path"] = rec.path;
                body["jerk"] = rec.jerk;
                body["frames"] = rec.frames;
                auto lives = nlohmann::json::array();
                const auto opt = [](const auto& v) { return v ? nlohmann::json(*v) : nlohmann::json(nullptr); };
                for (const auto& life : rec.lives) {
                    nlohmann::json row{{"actorId", life.actorId}, {"bornTick", life.bornTick},
                        {"seenTick", opt(life.seenTick)}, {"killTick", opt(life.killTick)},
                        {"killFromTick", opt(life.killFromTick)}, {"firstHit", opt(life.firstHit)},
                        {"secondHit", opt(life.secondHit)}, {"firstMoving", opt(life.firstMoving)},
                        {"approach", nullptr}};
                    if (life.approach) {
                        row["approach"] = {{"amplitudeDeg", life.approach->amplitudeDeg},
                            {"radiusDeg", life.approach->radiusDeg}, {"stopAlongDeg", life.approach->stopAlongDeg},
                            {"stop", std::string(life.approach->stop)}, {"straightness", life.approach->straightness}};
                    }
                    lives.push_back(std::move(row));
                }
                body["lives"] = std::move(lives);
                auto feed = nlohmann::json::array();
                for (const auto& k : rec.kills) {
                    feed.push_back({{"tick", k.tick}, {"id", k.id}, {"template", k.templateId},
                                    {"headshot", k.headshot}, {"x", k.x}, {"z", k.z}});
                }
                body["killFeed"] = std::move(feed);
                if (rec.killerId) {
                    body["killer"] = {{"id", *rec.killerId}, {"template", rec.killerTemplate}};
                }
                // preaim-native-v1: web mv().result() (engine/sim/src/drill_preaim.hpp).
                if (!rec.preaim.is_null()) body["preaim"] = rec.preaim;
                const auto& player = drill->round().player();
                auto remaining = nlohmann::json::array();
                for (const auto& bot : drill->round().bots()) {
                    if (!bot.alive || !bot.visible) continue;
                    remaining.push_back({{"x", bot.position.x + bot.offset.x}, {"z", bot.position.z + bot.offset.z},
                                         {"killer", rec.killerId && *rec.killerId == bot.id},
                                         {"id", bot.id}, {"bornTick", bot.bornTick}});
                }
                body["layout"] = {{"player", {{"x", player.position.x}, {"z", player.position.z},
                                              {"yaw", player.view.yaw}}},
                                  {"remaining", std::move(remaining)}};
                if (rec.sampleTick.size() >= 2) {
                    body["replay"] = {{"version", 1}, {"tickSeconds", 1.0 / 128.0},
                        {"firstTick", rec.firstTick}, {"lastTick", rec.lastTick},
                        {"sampleTick", rec.sampleTick}, {"player", rec.player},
                        {"enemyStart", rec.enemyStart}, {"enemies", rec.enemies},
                        {"kills", [&] {
                            std::vector<float> out;
                            for (const auto& k : rec.kills) {
                                out.insert(out.end(), {static_cast<float>(k.tick), static_cast<float>(k.id),
                                                       static_cast<float>(k.x), static_cast<float>(k.z)});
                            }
                            return out;
                        }()},
                        {"shots", rec.shots}};
                }
            }
            host->send("result", std::move(body));
            if (audio) {
                audio->stop_ambience();
                audio->mixer.stop();
            }
            menus->set_screen(Screen::drills);
            host_phase = HostPhase::idle;
            handback_pending = true;
            handback_since = av::monotonic_ns();
            return;
        }
        const auto fallback_summary = [&] {
            DrillResult summary{result.time, result.score, result.hit_rate()};
            summary.kills = result.kills;
            summary.shots = result.shots;
            summary.hits = result.hits;
            summary.headshots = result.headshots;
            summary.end_reason = result.endReason;
            summary.rank = menus->settings().rank;
            return summary;
        };
        try {
            if (options.menu_flow) {
                menus->results(fallback_summary());
            } else {
                const auto history = options.play_test
                    ? options.output->parent_path() / "history" : std::filesystem::path();
                if (drill && drill->used_unranked_aids()) {
                    auto unranked = result;
                    unranked.rank = "unranked";
                    menus->results(save_drill_result(run.id, unranked, history));
                } else {
                    menus->results(save_drill_result(run.id, result, history));
                }
                if (options.play_test) {
                    av::sim::DrillHistory reopened(history);
                    record_saved = reopened.record(run.id, drill && drill->used_unranked_aids()
                        ? "unranked" : result.rank).has_value();
                }
            }
        } catch (const std::exception& error) {
            menus->results(fallback_summary());
            menus->error(error.what());
        }
        if (audio) audio->stop_ambience();
    };
    bool awaiting_escape_release = false;
    bool awaiting_agent_release = false;
    unsigned menu_frames = 0;
    std::string creator_ambience_map;
    unsigned flow_step = 0;
    // Scripted 2, 3, 1 slot test. Each stage sends a real bind edge through apply_input.
    struct SwitchStage {
        const char* action;
        const char* signal;
        double press;
        double capture;
    };
    constexpr std::array switch_stages{
        SwitchStage{"equipSecondary", "secondary", 1., 1.35},
        SwitchStage{"equipMelee", "melee", 2., 2.35},
        SwitchStage{"equipPrimary", "primary", 3., 3.35},
    };
    std::size_t switch_stage{};
    bool switch_down{}, switch_up{};
    nlohmann::json switches = nlohmann::json::array();
    nlohmann::json switch_timings = nlohmann::json::array();
    std::optional<SceneScriptRunner> script_runner;
    std::filesystem::path script_out_dir;
    nlohmann::json script_shots = nlohmann::json::array();
    if (options.script) {
        script_runner.emplace(load_scene_script(*options.script),
                              menus ? menus->settings().binds : binds);
        script_out_dir = options.output->parent_path();
        if (script_out_dir.empty()) {
            script_out_dir = std::filesystem::current_path();
        }
    }
    bool first_game_frame = false;
    std::uint64_t previous_frame_time{};
    // buy-menu-v1: web BuyMenuLayer. The buy key freezes the round and shows the shop over it.
    bool buy_open = false;
    std::string buy_notice, buy_hovered, buy_original_gun, buy_original_armor;
    bool buy_prev_key = false, buy_prev_esc = false, buy_prev_click = false;
    std::uint64_t round_started{}, results_started{};
    std::optional<av::MapCamera> death_camera;
    std::array<float, 3> death_feet{};
    av::ViewAngles death_look;
    float allowed_smoothed{std::numeric_limits<float>::infinity()};
    double last_death_age{};
    std::uint64_t last_death_frame_ns{};
    std::uint64_t death_born{};
    // hud-parity-v1: web VitalsReadout damage arc, frozen at the hit, fades over 1.2 s.
    std::uint64_t damage_arc_hits{};
    std::optional<float> damage_arc_yaw;
    double damage_arc_at{};
    // web-hud-v1: the player's minimap settings from the host's al-display-settings-v1.
    IngameHudData::WebMinimap host_minimap;
    bool join_pending = options.join_code || options.duel_preview || solo;
    // Map, viewmodel and collision loads take seconds. On the window thread they stop message
    // dispatch, so Windows marks the window "Not responding" after 5 s and tabbing out or
    // clicking freezes it. The work runs on a worker while this thread keeps dispatching messages.
    // The worker owns the D3D device and the loaded state until it returns; this thread does not
    // draw or touch them meanwhile. Audio stays on the window thread (COM and device ownership).
    bool quit_during_load = false;
    const auto load_off_window_thread = [&](auto work, std::function<void()> keepalive = {}) {
        auto done = std::async(std::launch::async, std::move(work));
        while (done.wait_for(std::chrono::milliseconds(15)) != std::future_status::ready) {
            if (!window.pump_messages()) {
                quit_during_load = true;
            }
            input.drain(false);
            if (keepalive) keepalive();
        }
        done.get();
    };
    bool foreground = true;
    unsigned pacing_fps{};
    bool pacing_configured = false;
    auto reflex_mode = options.reflex; // native-input-settings-v1: the trainer can change it per round
    unsigned background_cap{};
    std::uint64_t next_background_frame{};
    bool online_in_summary = false;
    const auto show_duel_summary = [&] {
        if (options.smoke || duel_smoke || options.play_test || options.death_shot) return false;
        auto summary = online->take_summary();
        if (!summary) return false;
        stop_render_thread();
        if (audio) {
            audio->stop_ambience();
            audio->mixer.stop();
        }
        staged_online_map.reset();
        menus->close_match_overlay();
        menus->close_buy_menu();
        menus->duel_summary(std::move(*summary));
        menus->set_screen(Screen::duel_summary);
        online_in_summary = true;
        return true;
    };
    const auto online_match_controls = [&] {
        return MatchOverlayControls{online->host(), online->paused(),
            online->client().latest().duel.has_value(), online->host(), online->host(),
            online->map(), online->status()};
    };
    const auto local_match_controls = [&](std::string status = {}) {
        MatchOverlayControls controls;
        controls.map_picker = true;
        controls.status = std::move(status);
        controls.map = drill ? drill->drill_file().doc.environment.map.value_or("") : loaded_map;
        const auto all_maps = av::sim::upstream_map_ids();
        controls.available_maps = local_available_maps(drill.has_value(), controls.map, all_maps);
        return controls;
    };
    std::optional<PlayerSettings> host_base_settings_store;
    std::optional<UiPreferences> host_base_prefs_store;
    if (host) {
        host_base_settings_store = menus->settings();
        host_base_prefs_store = menus->ui_prefs();
    }
    const PlayerSettings host_base_settings = host_base_settings_store.value_or(PlayerSettings{});
    const UiPreferences host_base_prefs = host_base_prefs_store.value_or(UiPreferences{});
    HostSettingsReport host_settings_report;
    // One host message per call; returns the menu action it stands for.
    const auto host_step = [&]() -> MenuAction {
        if (!host->connected()) {
            host_shutdown = true;
            return MenuAction::none;
        }
        if (host_phase == HostPhase::playing && menus->screen() == Screen::pause) {
            // Escape or focus loss in the round: freeze and hand the pause menu to the host.
            if (std::string_view(host_pause_reason) == "restart") {
                restart_hold = true;
                restart_since = av::monotonic_ns();
            } else {
                host_hide(std::string_view(host_pause_reason) != "focus");
            }
            host_phase = HostPhase::paused;
            auto paused = host_pause_detail;
            paused["reason"] = host_pause_reason;
            host->send("paused", std::move(paused));
            host_pause_detail = nlohmann::json::object();
        }
        if (handback_pending && av::monotonic_ns() - handback_since > 1'500'000'000) {
            handback_pending = false;
            host_hide();
        }
        if (restart_hold && av::monotonic_ns() - restart_since > 20'000'000'000ULL) {
            restart_hold = false; // The host never restarted: give the page back.
            host_hide();
        }
        auto message = host->poll();
        if (!message) return MenuAction::none;
        const auto type = message->at("type").get<std::string>();
        if (handback_pending) { // "handback", or any other message first: hide now.
            handback_pending = false;
            host_hide();
        }
        if (type == "handback") return MenuAction::none;
        const auto refuse = [&](std::string text) {
            if (std::exchange(restart_hold, false)) host_hide();
            host->send("error", {{"msg", std::move(text)}, {"for", type}});
            return MenuAction::none;
        };
        if (type == "shutdown") {
            host_shutdown = true;
            return MenuAction::none;
        }
        if (type == "load") {
            if (host_phase != HostPhase::idle && host_phase != HostPhase::ready &&
                host_phase != HostPhase::paused) {
                return refuse("load while a round is loading or playing");
            }
            try {
                std::string file;
                if (message->contains("drill")) {
                    // An inline drill is written as a Creator file, the folder the drill
                    // loader already reads; it is removed again once the round has loaded.
                    const auto* appdata = _wgetenv(L"APPDATA");
                    if (!appdata || !*appdata) return refuse("APPDATA is not set");
                    const auto folder = std::filesystem::path(appdata) / "AimVal" / "creator";
                    std::filesystem::create_directories(folder);
                    file = "host-round.json";
                    std::ofstream out(folder / file, std::ios::binary | std::ios::trunc);
                    out << message->at("drill").dump();
                    if (!out) return refuse("cannot write the drill file");
                    out.close();
                    // The lobby list skips files it cannot read without saying why; check this
                    // one first so the host gets the real reason.
                    try {
                        (void)av::sim::load_drill(folder / file);
                    } catch (const std::exception& bad) {
                        std::error_code ignored;
                        std::filesystem::remove(folder / file, ignored);
                        return refuse(std::string("drill not readable: ") + bad.what());
                    }
                    menus->refresh_creator_drills();
                } else {
                    file = message->at("file").get<std::string>();
                }
                menus->select_drill(file);
                // Every load starts from the settings this process began with, then takes the
                // host's values, so nothing carries over from an earlier round.
                auto player = host_base_settings;
                auto prefs = host_base_prefs;
                host_minimap = {};
                if (message->contains("storage")) {
                    host_settings_report = apply_host_storage(message->at("storage"), player, prefs);
                    host_minimap.vision_cones = player.minimap_vision_cones; // settings-forward-v1
                    host_minimap.region_names = player.minimap_region_names;
                    // web-hud-v1: minimap size/zoom/rotate/centre (web ranges: 140..320, 1..5).
                    const auto& storage = message->at("storage");
                    if (storage.is_object() && storage.contains("al-display-settings-v1") &&
                        storage["al-display-settings-v1"].is_string()) {
                        const auto d = nlohmann::json::parse(
                            storage["al-display-settings-v1"].get<std::string>(), nullptr, false);
                        if (d.is_object()) {
                            if (d.contains("minimapSize") && d["minimapSize"].is_number())
                                host_minimap.size = std::clamp(d["minimapSize"].get<int>(), 140, 320);
                            if (d.contains("minimapZoom") && d["minimapZoom"].is_number())
                                host_minimap.zoom = std::clamp(d["minimapZoom"].get<double>(), 1.0, 5.0);
                            if (d.contains("minimapRotates") && d["minimapRotates"].is_boolean())
                                host_minimap.rotates = d["minimapRotates"].get<bool>();
                            if (d.contains("minimapCentered") && d["minimapCentered"].is_boolean())
                                host_minimap.centered = d["minimapCentered"].get<bool>();
                        }
                    }
                } else {
                    host_settings_report = {};
                }
                host_rank_id.reset();
                if (message->contains("rank")) {
                    const auto& value = message->at("rank");
                    if (value.is_string() && value.get<std::string>() == "off") {
                        host_rank_id = "off";
                    } else {
                        const auto rank = host_rank(value);
                        if (!rank) return refuse("rank must be off, iron..radiant or 0..8");
                        player.rank = *rank;
                        host_rank_id = std::string(rank_ids.at(static_cast<std::size_t>(*rank)));
                    }
                }
                if (const auto mode = static_cast<av::ReflexMode>(player.reflex); mode != reflex_mode) {
                    reflex_mode = mode;
                    pacing_configured = false;
                }
                menus->use_host_settings(std::move(player), std::move(prefs));
            } catch (const std::exception& error) {
                return refuse(error.what());
            }
            host_phase = HostPhase::loading;
            host->send("loading", {{"progress", 0}});
            return MenuAction::start;
        }
        if (type == "start" || type == "resume") {
            const auto wanted = type == "start" ? HostPhase::ready : HostPhase::paused;
            if (host_phase != wanted || !drill) {
                return refuse(type == "start" ? "no loaded round to start"
                                              : "no paused round to resume");
            }
            restart_hold = false;
            host_show();
            host_phase = HostPhase::playing;
            host_had_focus = false;
            host_pause_reason = "escape";
            return MenuAction::resume;
        }
        if (type == "quit-round") {
            if (host_phase == HostPhase::loading || host_phase == HostPhase::playing) {
                return refuse("quit-round is only valid while ready or paused");
            }
            if (audio) {
                audio->stop_ambience();
                audio->mixer.stop();
            }
            drill.reset();
            menus->set_screen(Screen::drills);
            host_phase = HostPhase::idle;
            return MenuAction::none;
        }
        return refuse("unknown message type");
    };
    // Sent once setup is done, so the host knows messages are read from now on.
    if (host) host->send("hello", {{"protocol", 1}});
    for (std::uint64_t id = 1; !options.frames || id <= options.frames;) {
        if (menus) {
            if (online_in_summary && menus->screen() != Screen::duel_summary) {
                online.reset();
                online_in_summary = false;
            }
            if (const auto picked = menus->poll_buy_weapon(); !picked.empty() && online) {
                online->buy_weapon(picked);
                first_game_frame = true;
            }
            const auto request = menus->poll_match_overlay();
            const auto overlay_action = request.action;
            if (overlay_action == MatchOverlayAction::settings) {
                stop_render_thread();
                menus->open_match_settings();
            } else if (overlay_action == MatchOverlayAction::leave && online) {
                if (online->handles_disconnect()) {
                    online->finish_match(true);
                    menus->party_state = nullptr;
                    continue;
                }
                stop_render_thread();
                const bool preview = online->preview();
                if (audio) {
                    audio->stop_ambience();
                    audio->mixer.stop();
                }
                online.reset();
                staged_online_map.reset();
                menus->close_match_overlay();
                menus->set_screen(preview ? Screen::duel_setups : Screen::online);
                input.drain(false);
                continue;
            } else if (overlay_action == MatchOverlayAction::leave) {
                stop_render_thread();
                if (audio) {
                    audio->mixer.stop();
                }
                menus->close_match_overlay();
                menus->escape();
                input.drain(false);
                continue;
            } else if (overlay_action == MatchOverlayAction::resume) {
                menus->close_match_overlay();
                if (drill) drill->resume();
                previous_frame_time = av::monotonic_ns();
                awaiting_escape_release = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
                first_game_frame = true;
            } else if (online && online->host() && overlay_action == MatchOverlayAction::pause) {
                online->pause();
            } else if (online && online->host() && overlay_action == MatchOverlayAction::unpause) {
                online->resume();
            } else if (online && online->host() && overlay_action == MatchOverlayAction::change_map) {
                online->request_map(request.map);
            } else if (!online && overlay_action == MatchOverlayAction::change_map) {
                const auto allowed = local_match_controls().available_maps;
                if (!request.map.empty() &&
                    std::ranges::find(allowed, request.map) != allowed.end()) {
                    stop_render_thread();
                    menus->draw_loading(renderer);
                    try {
                        const auto target_map = request.map;
                        const std::wstring map_id(target_map.begin(), target_map.end());
                        std::unique_ptr<av::StaticMap> next_map;
                        av::MapEnvironment next_env{};
                        MapPose next_pose{};
                        load_off_window_thread([&] {
                            next_pose = map_poses(root / "data", map_id,
                                                  settings.fov_16_9).front();
                            next_map = std::make_unique<av::StaticMap>(renderer.device(),
                                map_pack(root, map_id), map_sky(root, map_id));
                            next_env = next_pose.environment;
                        });
                        if (quit_during_load) break;
                        map = std::move(next_map);
                        loaded_map = target_map;
                        map_environment = next_env;
                        if (drill) {
                            auto chosen = menus->selected();
                            chosen.map = target_map;
                            load_off_window_thread([&] {
                                drill.emplace(root, chosen, menus->settings().rank,
                                    menus->ui_prefs().agent, menus->movement_ruleset());
                                preload_viewmodels(*drill);
                                if (!drill_draw) {
                                    drill_draw.emplace(renderer.device(), root);
                                }
                                drill_draw->reset(target_map);
                            });
                            if (quit_during_load) break;
                            flash_rules = std::make_shared<const av::sim::FlashRules>(
                                drill->flash_rules());
                        } else if (free_camera) {
                            free_camera.emplace(root / "data", binds, next_pose.camera);
                            constexpr double degrees = 180 / std::numbers::pi;
                            view.yaw = next_pose.camera.yaw * degrees;
                            view.pitch = next_pose.camera.pitch * degrees;
                        }
                        if (audio) {
                            audio->stop_ambience();
                            (void)audio->start_ambience(target_map);
                        }
                        menus->close_match_overlay();
                        if (options.threaded) {
                            render_thread.emplace(settings.lag, draw, id - 1);
                        }
                        previous_frame_time = av::monotonic_ns();
                        round_started = previous_frame_time;
                        first_game_frame = true;
                    } catch (const std::exception& error) {
                        menus->set_match_controls(local_match_controls(error.what()));
                        if (options.threaded && !render_thread) {
                            render_thread.emplace(settings.lag, draw, id - 1);
                        }
                    }
                }
            } else if (online && online->host() && (overlay_action == MatchOverlayAction::back_to_lobby ||
                                                  overlay_action == MatchOverlayAction::end_session)) {
                online->finish_match(false);
            } else if (online && overlay_action == MatchOverlayAction::skip) {
                online->skip_scene();
            } else if (online && overlay_action >= MatchOverlayAction::flag_stuck) {
                online->flag_scene(static_cast<av::net::DuelFlagReason>(
                    static_cast<unsigned>(overlay_action) - static_cast<unsigned>(MatchOverlayAction::flag_stuck)));
            }
        }
        const bool focused = window.focused();
        const bool minimized = IsIconic(window.handle());
        const bool menu_open = menus && menus->open();
        const bool match_overlay = menus && menus->match_overlay_open();
        const bool buy_menu = menus && menus->buy_menu_open();
        const bool ui_overlay = match_overlay || buy_menu;
        const auto& player = player_settings();
        const auto new_background_cap = !focused && !options.script && player.limit_fps_background
            ? static_cast<unsigned>(player.max_fps_background) : 0U;
        if (new_background_cap != background_cap || focused != foreground) {
            next_background_frame = 0;
            background_cap = new_background_cap;
        }
        // Keep the online clock advancing between background presents.
        const bool pace_online = online && !menu_open && !focused && (background_cap || minimized);
        // native-video-v1: the FPS cap follows the settings (trainer Frame rate or the native menu) live.
        const unsigned live_cap = menus && !options.smoke ? static_cast<unsigned>(std::max(0, player.cap)) : cap;
        const unsigned loop_cap = focused ? live_cap : pace_online
            ? std::max<unsigned>(av::net::tickRate, background_cap)
            : minimized ? 20U : background_cap ? background_cap : live_cap;
        if (!pacing_configured || focused != foreground || loop_cap != pacing_fps) {
            foreground = focused;
            pacing_fps = loop_cap;
            pacing_configured = true;
            priority.update(options.capture && foreground);
            latency.configure(reflex_mode, pacing_fps, foreground ? settings.spin_us : 0,
                              foreground);
        }
        if (menu_open) {
            if (!window.pump_messages()) {
                break;
            }
            input.drain(false);
            if (background_cap && !minimized) latency.sleep();
            if (!renderer.resize()) {
                Sleep(25);
                continue;
            }
            MenuAction action = MenuAction::none;
            if (host) {
                action = host_step();
                if (host_shutdown) break;
                if (handback_pending) { // Keep the last presented game frame on screen.
                    Sleep(4);
                    continue;
                }
            } else
            // The map preload worker owns the D3D immediate context while connecting. Keep pumping
            // messages but leave the connecting screen on screen until the worker returns.
            if (!menus->connecting) {
                if (online_in_summary) online->poll_history(menus->settings().profile_directory);
                if (online && menus->match_settings()) {
                    const auto now = av::monotonic_ns();
                    online->step({}, menus->settings(), settings,
                        static_cast<double>(now - previous_frame_time) / 1e9, {}, false,
                        audio ? &*audio : nullptr);
                    previous_frame_time = now;
                    if (show_duel_summary()) continue;
                    if (!online->handles_disconnect() &&
                        online->client().status() == av::net::Client::Status::timedOut) {
                        stop_render_thread();
                        online.reset();
                        staged_online_map.reset();
                        menus->close_match_overlay();
                        menus->set_screen(Screen::online);
                        menus->error("Game server connection timed out");
                        if (options.smoke || duel_smoke || (solo && !options.capture)) {
                            throw std::runtime_error("Game server connection timed out");
                        }
                        continue;
                    }
                }
                if (!drill) {
                    const float bg[] = {0.035f, 0.043f, 0.059f, 1.0f};
                    renderer.clear(bg);
                }
                action = menus->draw(renderer, settings.fov_16_9, latency.available());
                update_audio_volume();
                if (std::exchange(duel_smoke_begin, false)) {
                    menus->duel_name = duel_smoke_host ? "Install host" : "Install guest";
                    if (duel_smoke_host) {
                        menus->room_request = {{}, "ascent", "duels", {}, "vandal"};
                        menus->duel_lobby_action("host");
                    } else {
                        menus->duel_lobby_action("servers");
                    }
                }
                if (menus->screen() == Screen::creator && !drill && !online) {
                    const auto map_id = menus->creator_map();
                    if (map_id != creator_ambience_map) {
                        creator_ambience_map = map_id;
                        if (audio->start_ambience(map_id)) {
                            const std::wstring map_wide(map_id.begin(), map_id.end());
                            const auto camera = map_poses(root / "data", map_wide,
                                                          settings.fov_16_9).front().camera;
                            const auto forward = av::map_forward(camera.yaw, camera.pitch);
                            audio->mixer.listener({camera.eye[0], camera.eye[1], camera.eye[2]},
                                glm::vec3{forward[0], forward[1], forward[2]});
                        }
                    }
                } else if (!creator_ambience_map.empty()) {
                    audio->stop_ambience();
                    creator_ambience_map.clear();
                }
                if (std::exchange(join_pending, false)) {
                    if (solo) {
                        menus->room_request = options.online.solo;
                        action = MenuAction::connect;
                    } else if (options.duel_preview) {
                        auto setup = av::read_json(*options.duel_preview);
                        menus->room_request = {{}, setup.at("map").get<std::string>(),
                            "duels", setup.value("bot", std::string("iron")), "vandal", std::move(setup)};
                        action = MenuAction::connect;
                    } else {
                        menus->set_screen(Screen::online);
                        menus->duel_lobby_action("join", *options.join_code);
                    }
                }
                if (options.rml_ui && (options.menu_flow || options.play_test) &&
                    !menus->using_rml()) {
                    throw std::runtime_error("RmlUi menu harness fell back to ImGui");
                }
                if (options.play_test && !drill) {
                    action = MenuAction::start;
                }
                if (options.menu_flow) {
                    constexpr MenuAction sequence[]{MenuAction::start, MenuAction::resume,
                        MenuAction::finish, MenuAction::leave, MenuAction::quit};
                    if (flow_step < std::size(sequence)) {
                        action = sequence[flow_step++];
                    }
                }
                if (options.menu_capture && options.output && menu_frames + 1 >= 2) {
                    save_render_target_png(*options.output, renderer.device(),
                                           renderer.context(), renderer.target());
                    break;
                }
                (void)renderer.present(false);
            }
            if (options.play_test && drill && drill->result().complete && !options.smoke) {
                if (!results_started) {
                    results_started = av::monotonic_ns();
                    test_signal("results");
                } else if (av::monotonic_ns() - results_started > 2'000'000'000) {
                    break;
                }
            }
            if (!background_cap) Sleep(12);
            if (action == MenuAction::quit ||
                (options.menu_capture && ++menu_frames >= options.frames)) {
                break;
            }
            if ((online || drill || free_camera) && menus->screen() == Screen::playing &&
                options.threaded && !render_thread) {
                awaiting_escape_release = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
                render_thread.emplace(settings.lag, draw, id - 1);
            }
            if (party_request.valid() &&
                party_request.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                menus->party_busy = false;
                try {
                    auto response = party_request.get();
                    if (party_operation == "list") {
                        const auto& rooms = response.at("rooms");
                        if (menus->servers != rooms) {
                            menus->servers = rooms;
                            menus->refresh_party();
                        }
                        if (duel_smoke && !duel_smoke_host && !rooms.empty()) {
                            if (rooms.size() != 1) throw std::runtime_error("Expected one local Duel lobby");
                            menus->duel_lobby_action("join", rooms.front().at("code").get<std::string>());
                        }
                    } else if (party_operation == "leave" || response.value("closed", false)) {
                        menus->party_state = nullptr;
                        menus->party_command = nullptr;
                        menus->set_screen(Screen::online);
                        menus->error(party_operation == "leave" ? "" : "Duel lobby closed");
                    } else if (response.value("legacy", false) || response.value("started", false)) {
                        if (menus->party_command.is_null() || menus->party_command.at("op") != "leave") {
                            std::string opponent_name;
                            if (response.contains("players") && response["players"].is_array()) {
                                for (const auto& player : response.at("players")) {
                                    const int seat_color = std::clamp(player.value("color", 0), 0, 7);
                                    if (player.value("you", false)) menus->duel_own_color = seat_color;
                                    else {
                                        menus->duel_opponent_color = seat_color;
                                        opponent_name = player.value("name", std::string{});
                                    }
                                }
                            }
                            menus->party_command = nullptr;
                            menus->room_request = {response.at("code").get<std::string>(),
                                response.value("map", std::string{}),
                                response.value("mode", std::string{}), {},
                                response.value("weapon", std::string{})};
                            menus->room_request.ticket = response.value("ticket", std::string{});
                            menus->room_request.opponent_name = std::move(opponent_name);
                            if (response.contains("ticket")) menus->party_state = std::move(response);
                            action = MenuAction::connect;
                        }
                    } else {
                        for (const auto& player : response.at("players")) {
                            const int seat_color = std::clamp(player.value("color", 0), 0, 7);
                            if (player.at("you") == true) {
                                menus->duel_name = player.at("name").get<std::string>();
                                menus->duel_own_color = seat_color;
                            } else {
                                menus->duel_opponent_color = seat_color;
                            }
                        }
                        if (menus->party_state != response) {
                            menus->party_state = std::move(response);
                            if (menus->screen() != Screen::duel_lobby &&
                                menus->screen() != Screen::duel_summary) {
                                menus->set_screen(Screen::duel_lobby);
                            } else {
                                menus->refresh_party();
                            }
                        }
                        if (duel_smoke && !duel_smoke_ready &&
                            menus->party_state.at("players").size() == 2) {
                            menus->duel_lobby_action("ready", menus->duel_name);
                            duel_smoke_ready = true;
                        }
                        if (std::exchange(menus->duel_rematch_pending, false)) {
                            menus->duel_lobby_action("ready", menus->duel_name);
                        }
                    }
                    if (party_operation != "poll") {
                        menus->error({});
                    }
                } catch (const std::exception& error) {
                    if (options.smoke || duel_smoke) throw;
                    if (party_operation == "leave") {
                        menus->party_state = nullptr;
                        menus->set_screen(Screen::online);
                    }
                    menus->error(error.what());
                }
                next_party_refresh = std::chrono::steady_clock::now() +
                    (menus->screen() == Screen::duel_lobby ? std::chrono::milliseconds(500)
                                                         : std::chrono::milliseconds(3000));
            }
            const auto party_now = std::chrono::steady_clock::now();
            if (party_heartbeat.valid() && party_heartbeat.wait_for(std::chrono::seconds(0)) ==
                    std::future_status::ready) {
                try { (void)party_heartbeat.get(); } catch (const std::exception&) {}
            }
            if (party_request.valid() && party_operation == "update" && !party_heartbeat.valid() &&
                !menus->party_state.is_null() && party_now >= next_party_heartbeat) {
                nlohmann::json poll{{"op", "poll"}, {"code", menus->party_state.at("code")},
                                    {"ticket", menus->party_state.at("ticket")}};
                party_heartbeat = std::async(std::launch::async, duel_lobby_request, root,
                                             std::move(poll), options.online.lobby);
                next_party_heartbeat = party_now + std::chrono::seconds(1);
            }
            if (!party_request.valid() && !menus->connecting && action != MenuAction::connect) {
                auto command = std::exchange(menus->party_command, nullptr);
                if (command.is_null() && std::chrono::steady_clock::now() >= next_party_refresh) {
                    if ((menus->screen() == Screen::duel_lobby || menus->screen() == Screen::duel_summary)
                        && !menus->party_state.is_null()) {
                        command = {{"op", "poll"}, {"code", menus->party_state.at("code")},
                                   {"ticket", menus->party_state.at("ticket")}};
                    } else if (menus->screen() == Screen::servers) {
                        command = {{"op", "list"}};
                    }
                }
                if (!command.is_null()) {
                    party_operation = command.at("op").get<std::string>();
                    menus->party_busy = party_operation != "poll" && party_operation != "list";
                    party_request = std::async(std::launch::async, duel_lobby_request, root,
                                               std::move(command), options.online.lobby);
                }
            }
            if (action == MenuAction::connect && !connecting.valid()) {
                menus->connecting = true;
                menus->connecting_map = menus->room_request.map;
                menus->error({});
                menus->draw_connecting(renderer);
                connect_started = av::monotonic_ns();
                const auto hinted_map = menus->connecting_map;
                if (!hinted_map.empty() && (loaded_map != hinted_map || !map)) {
                    const std::wstring map_id(hinted_map.begin(), hinted_map.end());
                    map_preload_name = hinted_map;
                    map_preload = std::async(std::launch::async, [&, map_id] {
                        return std::make_unique<av::StaticMap>(renderer.device(),
                            map_pack(root, map_id), map_sky(root));
                    });
                }
                connecting = std::async(std::launch::async, connect_room, root, menus->room_request,
                                        options.online.lobby);
            }
            if (connecting.valid() && connecting.wait_for(std::chrono::seconds(0)) ==
                                      std::future_status::ready) {
                try {
                    auto connection = connecting.get();
                    if (!connection.token.expires || connection.local) {
                        const std::wstring map_id(connection.map.begin(), connection.map.end());
                        const auto pose = map_poses(root / "data", map_id, settings.fov_16_9).front();
                        drill.reset();
                        if (audio) audio->stop_ambience();
                        audio.reset();
                        free_camera.reset();
                        viewmodel.reset();
                        drill_skin_status = {};
                        slot_viewmodels = {};
                        map_environment = pose.environment;
                        online_wait_camera = pose.camera;
                        loaded_online_weapon = (connection.weapon == "any" || connection.weapon.starts_with("random-"))
                            ? "vandal" : connection.weapon;
                        const auto preferences = active_ui_prefs();
                        const auto weapons = av::sim::WeaponRules::load(
                            root / "data/rulesets/upstream-weapons.json",
                            root / "data/rulesets/upstream.json");
                        const auto loadout_rules = DrillLoadoutRules::load(
                            root / "data/rulesets/player-loadout.json");
                        const DrillLoadout loadout(weapons, loadout_rules, loaded_online_weapon);
                        const auto waited_from = connect_started.value_or(av::monotonic_ns());
                        load_off_window_thread([&] {
                            if (map_preload.valid()) {
                                auto preloaded = map_preload.get();
                                if (map_preload_name == connection.map) {
                                    map = std::move(preloaded);
                                    loaded_map = connection.map;
                                }
                            }
                            if (!map || loaded_map != connection.map) {
                                map = std::make_unique<av::StaticMap>(renderer.device(),
                                    map_pack(root, map_id), map_sky(root));
                                loaded_map = connection.map;
                            }
                            if (!drill_draw) drill_draw.emplace(renderer.device(), root);
                            if (!ability_world_fx) {
                                try {
                                    ability_world_fx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("ability world fx off: ") + e.what());
                                }
                            }
                            if (!studio_sky) { // studio-sky-native-v1
                                try {
                                    studio_sky.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("studio sky off: ") + e.what());
                                }
                            }
                            if (!agent_world_fx) { // agent-world-fx-v1
                                try {
                                    agent_world_fx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("agent world fx off: ") + e.what());
                                }
                            }
                            if (!bladestorm_vfx) { // jett-ult-v1
                                try {
                                    bladestorm_vfx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("bladestorm vfx off: ") + e.what());
                                }
                            }
                            if (!tourdeforce_vfx) { // tourdeforce-vfx-v1
                                try {
                                    tourdeforce_vfx.emplace(renderer.device());
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("tourdeforce vfx off: ") + e.what());
                                }
                            }
                            if (!contrail_vfx) { // contrail-v1
                                try {
                                    contrail_vfx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("contrail vfx off: ") + e.what());
                                }
                            }
                            if (!agent_smoke) {
                                try {
                                    agent_smoke.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("agent smoke off: ") + e.what());
                                }
                            }
                            drill_draw->reset(connection.map);
                            if (!kill_banner) kill_banner.emplace(renderer.device(), root);
                            if (!online_bodies) {
                                online_bodies.emplace(av::sim::DrillBodies::load(
                                    root / "data/rulesets/upstream-drills.json"));
                            }
                            preload_slot_viewmodels(
                                [&](int slot) -> std::string_view { return loadout.weapon(slot); },
                                [&](int slot) { return loadout.skin_key(slot); },
                                [&](int slot) { return loadout.viewmodel_weapon(slot); },
                                -1, preferences);
                            if (!crosshair) crosshair.emplace(renderer.device(), root, true);
                        });
                        if (quit_during_load) break;
                        av::log(av::LogLevel::info, std::format(
                            "Room {} ready in {:.0f} ms (map {})", connection.code,
                            (av::monotonic_ns() - waited_from) / 1'000'000.0, connection.map));
                        profile = menus->settings().crosshair;
                        drill_skin = slot_skins[loadout.active()];
                        viewmodel = slot_viewmodels[loadout.active()];
                        active_skin = drill_skin.id;
                        audio.emplace(root, playback, drill_skin.id);
                        update_audio_volume();
                        for (int slot = 0; slot < 3; ++slot) {
                            if (!loadout.weapon(slot).empty()) {
                                audio->preload(loadout.weapon(slot), slot_skins[slot].id);
                            }
                        }
                        (void)audio->start_ambience(connection.map);
                        // A cold map can outlast the short join token.
                        if (!connection.local) {
                            connecting = std::async(std::launch::async, renew_room_token, root,
                                                    std::move(connection), options.online.lobby);
                            continue;
                        }
                    }
                    online.emplace(std::move(connection), root);
                    online->set_opponent_name(menus->room_request.opponent_name);
                    online->set_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                    attempted_online_load = 0;
                    staged_online_map.reset();
                    if (!ingame_hud) {
                        ingame_hud.emplace(renderer.device(), root);
                    }
                    displayed.reset();
                    if (options.threaded) render_thread.emplace(settings.lag, draw, id - 1);
                    menus->error({});
                    menus->set_screen(Screen::playing);
                    previous_frame_time = av::monotonic_ns();
                    first_game_frame = true;
                } catch (const std::exception& error) {
                    if (options.smoke || duel_smoke || (solo && !options.capture)) throw;
                    online.reset();
                    if (map_preload.valid()) {
                        load_off_window_thread([&] {
                            try {
                                (void)map_preload.get();
                            } catch (const std::exception&) {
                            }
                        });
                    }
                    if (menus->screen() == Screen::duel_lobby) {
                        menus->party_state = nullptr;
                        menus->set_screen(Screen::online);
                    }
                    menus->error(error.what());
                }
                menus->connecting = false;
                menus->connecting_map.clear();
                map_preload_name.clear();
                connect_started.reset();
                continue;
            }
            if (action == MenuAction::finish) {
                if (drill) {
                    show_results({drill->id(), drill->result()});
                }
            } else if (action == MenuAction::leave) {
                if (audio) audio->stop_ambience();
                menus->set_screen(Screen::drills);
            } else if (action == MenuAction::start || action == MenuAction::resume) {
                try {
                    struct LoadedMap {
                        std::unique_ptr<av::StaticMap> map;
                        av::MapEnvironment environment{};
                        std::string id;
                        double ms = 0;
                    };
                    std::future<LoadedMap> map_future;
                    if (action == MenuAction::start) {
                        if (!host) menus->draw_loading(renderer);
                        const auto chosen = menus->selected();
                        const auto launch = menus->drill_launch_config();
                        const auto effective_weapon_utf8 = !launch.start_weapon.empty()
                            ? launch.start_weapon : chosen.weapon;
                        const auto map_id = std::wstring(chosen.map.begin(), chosen.map.end());
                        const auto weapon = std::wstring(
                            effective_weapon_utf8.begin(), effective_weapon_utf8.end());
                        if (audio) audio->stop_ambience();
                        // Host rounds: back-to-back rounds (Play again, playlists) keep the loaded map and gun
                        // model when they did not change, so only the round itself is rebuilt (host-fast-load-v1).
                        host_load_started = std::chrono::steady_clock::now();
                        host_timings = nlohmann::json::object();
                        const bool keep_map = host && map && !chosen.map.empty() && loaded_map == chosen.map;
                        const auto kept_skin = drill_skin;
                        const auto kept_viewmodel = host ? viewmodel : nullptr;
                        if (!keep_map) {
                            map.reset();
                            loaded_map.clear();
                            map_environment = {};
                        }
                        host_timings["mapKept"] = keep_map;
                        free_camera.reset();
                        viewmodel.reset();
                        drill_skin_status = {};
                        // A play test can read an isolated Collection selection beside its report.
                        const auto equipped = active_ui_prefs().equipped_skin(effective_weapon_utf8);
                        const auto selected = options.viewmodel.empty()
                            ? std::wstring(equipped.begin(), equipped.end()) : options.viewmodel;
                        if (!map_id.empty() && !keep_map) {
                            const auto fov = settings.fov_16_9;
                            auto* device = renderer.device();
                            map_future = std::async(std::launch::async,
                                [root, map_id, fov, device] {
                                    const auto stage = std::chrono::steady_clock::now();
                                    const auto pose = map_poses(root / "data", map_id, fov).front();
                                    auto built = std::make_unique<av::StaticMap>(device,
                                        map_pack(root, map_id), map_sky(root, map_id));
                                    std::string id;
                                    for (const wchar_t ch : map_id) {
                                        id.push_back(static_cast<char>(ch));
                                    }
                                    const double ms = std::chrono::duration<double, std::milli>(
                                        std::chrono::steady_clock::now() - stage).count();
                                    return LoadedMap{std::move(built), pose.environment,
                                                     std::move(id), ms};
                                });
                        } else {
                            host_timings["mapMs"] = 0.0;
                            host_timings["overlapMs"] = 0.0;
                        }
                        load_off_window_thread([&] {
                            const auto skin_stage = std::chrono::steady_clock::now();
                            drill_skin = select_drill_skin(root,
                                options.viewmodel.empty() ? weapon : selected, selected);
                            const bool keep_viewmodel = kept_viewmodel && !drill_skin.pack.empty()
                                && drill_skin.pack == kept_skin.pack && drill_skin.id == kept_skin.id;
                            host_timings["viewmodelKept"] = keep_viewmodel;
                            if (keep_viewmodel) {
                                viewmodel = kept_viewmodel;
                            } else if (!drill_skin.pack.empty()) {
                                try {
                                    viewmodel = std::make_shared<av::Viewmodel>(renderer.device(),
                                        drill_skin.pack, root, drill_skin.id);
                                } catch (const std::exception& error) {
                                    if ((options.play_test && !options.script) || !options.viewmodel.empty()) {
                                        throw;
                                    }
                                    av::log(av::LogLevel::warning,
                                            std::format("Viewmodel pack {} failed to load: {}",
                                                        drill_skin.pack.string(), error.what()));
                                    drill_skin_status = {true, error.what()};
                                    drill_skin = select_drill_skin(root,
                                        options.viewmodel.empty() ? weapon : selected, L"");
                                    viewmodel.reset();
                                    if (!drill_skin.pack.empty()) {
                                        try {
                                            viewmodel = std::make_shared<av::Viewmodel>(renderer.device(),
                                                drill_skin.pack, root, drill_skin.id);
                                        } catch (const std::exception& fallback_error) {
                                            av::log(av::LogLevel::warning,
                                                    std::format("Default viewmodel pack {} failed to load: {}",
                                                                drill_skin.pack.string(), fallback_error.what()));
                                            drill_skin = {};
                                            viewmodel.reset();
                                        }
                                    }
                                }
                            }
                            crosshair.emplace(renderer.device(), root, true);
                            host_timings["viewmodelMs"] = std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - skin_stage).count();
                        });
                        if (quit_during_load) break;
                    } else if (!drill) {
                        continue;
                    } else if (audio) {
                        (void)audio->start_ambience(menus->selected().map);
                    }
                    if (action == MenuAction::start) {
                        const auto chosen = menus->selected();
                        const auto launch = menus->drill_launch_config();
                        const int rank = menus->settings().rank;
                        DrillLaunchOptions session_launch{
                            launch.start_weapon,
                            launch.secondary_weapon,
                            launch.primary_weapon,
                            host ? host_rank_id
                                 : launch.rank_id.empty() ? std::nullopt : std::optional(launch.rank_id),
                            launch.tweaks,
                            launch.aim_rush,
                            host && !host_rank_id,
                        };
                        const auto drill_stage = std::chrono::steady_clock::now();
                        load_off_window_thread([&] {
                            drill.emplace(root, chosen, rank, menus->ui_prefs().agent,
                                          // web-movement-v1: Electron rounds move like the web 3D
                                          // (upstream.json: accel 36.75, braking 30, min friction on).
                                          host ? std::string("upstream") : menus->movement_ruleset(),
                                          std::move(session_launch));
                            const auto slots_stage = std::chrono::steady_clock::now();
                            host_timings["sessionMs"] = std::chrono::duration<double, std::milli>(
                                slots_stage - drill_stage).count();
                            preload_viewmodels(*drill);
                            host_timings["slotViewmodelsMs"] = std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - slots_stage).count();
                            drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                            active_skin = drill_skin.id;
                            buy_open = false;
                            buy_original_gun = drill->active_weapon();
                            buy_original_armor = std::string(drill->armor_kind());
                            if (!drill_draw) {
                                drill_draw.emplace(renderer.device(), root);
                            if (!ability_world_fx) {
                                try {
                                    ability_world_fx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("ability world fx off: ") + e.what());
                                }
                            }
                            if (!studio_sky) { // studio-sky-native-v1
                                try {
                                    studio_sky.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("studio sky off: ") + e.what());
                                }
                            }
                            if (!agent_world_fx) { // agent-world-fx-v1
                                try {
                                    agent_world_fx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("agent world fx off: ") + e.what());
                                }
                            }
                            if (!bladestorm_vfx) { // jett-ult-v1
                                try {
                                    bladestorm_vfx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("bladestorm vfx off: ") + e.what());
                                }
                            }
                            if (!tourdeforce_vfx) { // tourdeforce-vfx-v1
                                try {
                                    tourdeforce_vfx.emplace(renderer.device());
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("tourdeforce vfx off: ") + e.what());
                                }
                            }
                            if (!contrail_vfx) { // contrail-v1
                                try {
                                    contrail_vfx.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("contrail vfx off: ") + e.what());
                                }
                            }
                            if (!iso_arena && drill->round().iso_duel()) { // iso-arena-native-v1
                                try {
                                    iso_arena.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("iso arena off: ") + e.what());
                                }
                            }
                            if (!agent_smoke) {
                                try {
                                    agent_smoke.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("agent smoke off: ") + e.what());
                                }
                            }
                            }
                            drill_draw->reset(chosen.map);
                            if (map_future.valid()) {
                                const auto wait_stage = std::chrono::steady_clock::now();
                                auto loaded = map_future.get();
                                const double wait_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - wait_stage).count();
                                map = std::move(loaded.map);
                                loaded_map = std::move(loaded.id);
                                map_environment = loaded.environment;
                                host_timings["mapMs"] = loaded.ms;
                                host_timings["overlapMs"] = std::max(0.0, loaded.ms - wait_ms);
                            }
                        });
                        if (quit_during_load) break;
                        host_timings["roundMs"] = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - drill_stage).count();
                        const auto audio_stage = std::chrono::steady_clock::now();
                        flash_rules = std::make_shared<const av::sim::FlashRules>(
                            drill->flash_rules());
                        // Creating DrillAudio takes ~22 s (measured 8 Dec); the one made at startup is reused for
                        // host rounds. Each slot's skin sounds are still preloaded below (skins_ per weapon).
                        const bool keep_audio = host && audio.has_value();
                        if (!keep_audio) audio.emplace(root, playback, drill_skin.id);
                        host_timings["audioKept"] = keep_audio;
                        host_timings["audioBankMs"] = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - audio_stage).count();
                        update_audio_volume();
                        if (!chosen.map.empty()) (void)audio->start_ambience(chosen.map);
                        for (int slot = 0; slot < 3; ++slot) {
                            if (!drill->slot_weapon(slot).empty()) {
                                audio->preload(drill->slot_weapon(slot), slot_skins[slot].id);
                            }
                        }
                        host_timings["audioMs"] = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - audio_stage).count();
                        const auto hud_stage = std::chrono::steady_clock::now();
                        if (!kill_banner) {
                            kill_banner.emplace(renderer.device(), root);
                        }
                        if (!ingame_hud) {
                            ingame_hud.emplace(renderer.device(), root);
                        }
                        host_timings["hudMs"] = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - hud_stage).count();
                    } else {
                        drill->resume();
                    }
                    profile = menus->settings().crosshair;
                    if (options.threaded) {
                        render_thread.emplace(settings.lag, draw, id - 1);
                    }
                    menus->error({});
                    menus->set_screen(Screen::playing);
                    awaiting_escape_release = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
                    awaiting_agent_release = (GetAsyncKeyState('N') & 0x8000) != 0;
                    first_game_frame = true;
                    previous_frame_time = av::monotonic_ns();
                    round_started = previous_frame_time;
                    wall_spray_renderer.clear(); // a new round starts without a spray
                    if (host && host_phase == HostPhase::loading) {
                        // Loaded but frozen, like a pause, until the host sends "start".
                        stop_render_thread();
                        if (audio) audio->mixer.stop();
                        menus->set_screen(Screen::pause);
                        host_phase = HostPhase::ready;
                        host->send("ready", {{"drill", drill->id()}, {"map", menus->selected().map},
                            {"rank", menus->settings().rank},
                            {"settingsApplied", host_settings_report.applied},
                            {"settingsInvalid", host_settings_report.invalid},
                            {"loadMs", std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - host_load_started).count()},
                            {"timings", host_timings}});
                    }
                } catch (const std::exception& error) {
                    if (options.menu_flow || options.play_test) {
                        throw;
                    }
                    menus->error(error.what());
                    if (host) {
                        stop_render_thread();
                        drill.reset();
                        menus->set_screen(Screen::drills);
                        host_phase = HostPhase::idle;
                        if (std::exchange(restart_hold, false)) host_hide();
                        host->send("error", {{"msg", error.what()}, {"for", "load"}});
                    }
                }
                if (host) {
                    std::error_code ignored;
                    if (const auto* appdata = _wgetenv(L"APPDATA"); appdata && *appdata) {
                        std::filesystem::remove(std::filesystem::path(appdata) / "AimVal" /
                                                "creator" / "host-round.json", ignored);
                    }
                }
            }
            if (drill && !drill->result().complete && !drill->result().playerDied &&
                action != MenuAction::finish && action != MenuAction::leave) {
                drill->advance_angle_aids(menus->settings(), false);
            }
            continue;
        }
        Frame frame{id};
        frame.viewmodel = viewmodel;
        if (!pace_online && render_thread) {
            render_thread->wait_for_slot(id);
        } else if (!pace_online && !minimized) {
            renderer.wait_for_frame();
        }
        frame.trace.record(FrameStep::sleep);
        latency.sleep();
        if (render_thread && !pace_online) {
            render_thread->begin(id);
        }
        marker(frame, FrameStep::simulation_start, LatencyMarker::simulation_start);
        frame.trace.record(FrameStep::pump_messages);
        if (!window.pump_messages()) {
            break;
        }
        frame.trace.record(FrameStep::drain);
        input.set_smooth_aim(player_settings().smooth_aim);
        input.set_buffered(player_settings().raw_input_buffer);
        const auto& raw = input.drain(options.capture && !ui_overlay && !buy_open);
        av::InputSample switch_sample;
        if (options.switch_test && drill && switch_stage < switch_stages.size()) {
            const auto& stage = switch_stages[switch_stage];
            const double now = drill->result().time;
            const auto key = menus->settings().binds.at(stage.action).at(0).get<unsigned>();
            if (!switch_down && now >= stage.press) {
                switch_sample.edges.push_back({key, true, 0});
                switch_down = true;
            } else if (switch_down && !switch_up && now >= stage.press + .1) {
                switch_sample.edges.push_back({key, false, 0});
                switch_up = true;
            } else if (switch_up && now >= stage.capture) {
                switches.push_back({{"action", stage.action},
                                    {"slot", drill->active_slot()},
                                    {"weapon", drill->active_weapon()},
                                    {"viewmodel_weapon", drill->viewmodel_weapon()},
                                    {"skin", active_skin},
                                    {"equip_seconds", drill->equip_seconds()},
                                    {"ready_seconds", drill->weapon_ready_seconds()},
                                    {"magazine", drill->magazine()},
                                    {"shots", drill->result().shots}});
                test_signal(stage.signal);
                Sleep(300); // Hold the drawn slot for the external window capture.
                ++switch_stage;
                switch_down = switch_up = false;
            }
        }
        std::optional<double> script_now;
        av::InputSample script_sample;
        if (script_runner && drill) {
            script_now = drill->result().time;
            const auto& player = menus->settings();
            double zoom = 1.0;
            const auto& gun = drill->round().weapon_state();
            const auto& def = drill->weapon();
            if (gun.zoomLevel > 0 && static_cast<std::size_t>(gun.zoomLevel) <= def.levels.size()) {
                const auto& level = def.levels[static_cast<std::size_t>(gun.zoomLevel - 1)];
                zoom = (level.scoped ? player.scope : player.ads) / level.magnification;
            }
            script_sample = script_runner->step_input(
                *script_now, settings.yaw_per_count * player.sensitivity * zoom);
        }
        auto scripted = options.play_test && !options.switch_test && !options.script &&
                              !options.play_test_fixed_step
            ? drill->scripted_input(menus->settings(), settings) : av::InputSample{};
        if (options.death_shot && options.play_test) {
            const auto& fire_keys = menus->settings().binds.at("fire");
            std::erase_if(scripted.edges, [&](const auto& edge) {
                return std::ranges::any_of(fire_keys, [&](const auto& key) { return key == edge.key; });
            });
        }
        const auto& sample = options.script ? script_sample
            : options.switch_test ? switch_sample
            : options.play_test ? scripted : raw;
        marker(frame, FrameStep::input_sample, LatencyMarker::input_sample);
        if (awaiting_escape_release && !(GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            awaiting_escape_release = false;
        }
        if (awaiting_agent_release && !(GetAsyncKeyState('N') & 0x8000)) {
            awaiting_agent_release = false;
        }
        const bool flow_pause = options.menu_flow &&
            ((flow_step == 1 && id == 7) || (flow_step == 2 && id == 13));
        // buy-menu-v1 (port: OkAdunfX.js BuyMenuLayer f/v): the buy key opens the shop and freezes
        // the round; a gun click buys and resumes, armor keeps it open, the key closes, Esc pauses.
        const bool buy_allowed = menus && drill && !online && !options.play_test && !options.script &&
            !drill->result().complete && !drill->result().playerDied && menus->selected().buy_menu;
        bool buy_to_pause = false;
        if (buy_open && !buy_allowed) {
            buy_open = false;
        } else if (buy_open) {
            const auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
            bool key_now = false;
            for (const auto& key : menus->settings().binds.at("buyMenu")) {
                const auto vk = key.get<unsigned>();
                if (vk > 0 && vk < 256 && down(static_cast<int>(vk))) key_now = true;
            }
            const bool esc_now = down(VK_ESCAPE), click_now = down(VK_LBUTTON);
            const bool key_edge = key_now && !buy_prev_key, esc_edge = esc_now && !buy_prev_esc;
            const bool click_edge = click_now && !buy_prev_click;
            buy_prev_key = key_now;
            buy_prev_esc = esc_now;
            buy_prev_click = click_now;
            buy_hovered.clear();
            POINT cursor{};
            RECT client{};
            if (window.focused() && GetCursorPos(&cursor) && ScreenToClient(window.handle(), &cursor) &&
                GetClientRect(window.handle(), &client) && client.right > 0 && client.bottom > 0) {
                const float x = float(cursor.x) * float(renderer.width()) / float(client.right);
                const float y = float(cursor.y) * float(renderer.height()) / float(client.bottom);
                buy_hovered = std::string(buy_menu_hit(renderer.width(), renderer.height(), x, y));
            }
            bool close = false;
            if (esc_edge) {
                buy_open = false;
                buy_to_pause = true;
            } else if (key_edge) {
                close = true;
            } else if (click_edge && !buy_hovered.empty()) {
                const bool gear = buy_hovered == "light" || buy_hovered == "regen" || buy_hovered == "heavy";
                const int before_slot = drill->active_slot();
                const std::array<std::string, 2> before{drill->slot_weapon(0), drill->slot_weapon(1)};
                if (!gear && buy_hovered == drill->active_weapon()) {
                    close = true;
                } else if (!drill->buy(buy_hovered)) {
                    buy_notice = "Detained: you cannot change gear now";
                } else if (gear) {
                    buy_notice.clear();
                } else {
                    for (int slot = 0; slot < 2; ++slot) {
                        if (drill->slot_weapon(slot) == before[slot]) continue;
                        const auto preferences = active_ui_prefs();
                        preload_slot_viewmodels(
                            [&](int s) -> std::string_view { return drill->slot_weapon(s); },
                            [&](int s) { return drill->skin_key(s); },
                            [&](int s) { return drill->viewmodel_weapon(s); },
                            -1, preferences, slot);
                        drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                        if (audio) audio->preload(drill->slot_weapon(slot), slot_skins[slot].id);
                        const auto bought = std::wstring(buy_hovered.begin(), buy_hovered.end());
                        if (av::sniper_scope(bought)) crosshair.emplace(renderer.device(), root, true);
                    }
                    (void)before_slot;
                    close = true;
                }
            }
            if (close) {
                buy_open = false;
                first_game_frame = true;
                previous_frame_time = av::monotonic_ns();
            }
        } else if (buy_allowed && !match_overlay &&
                   std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
                       if (!edge.down) return false;
                       const auto& keys = menus->settings().binds.at("buyMenu");
                       return std::ranges::any_of(keys, [&](const auto& key) {
                           return key.template get<unsigned>() == edge.key;
                       });
                   })) {
            buy_open = true;
            buy_notice.clear();
            buy_hovered.clear();
            buy_prev_key = true;
            buy_prev_esc = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
            buy_prev_click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            (void)input.drain(false); // Show the cursor now, as the web exits pointer lock.
        }
        bool host_focus_lost = false;
        if (host && host_phase == HostPhase::playing) {
            if (window.focused()) {
                host_had_focus = true;
            } else if (host_had_focus) {
                host_focus_lost = true;
                host_pause_reason = "focus";
                // Which window took the foreground, for diagnosing unexpected pauses.
                const HWND front = GetForegroundWindow();
                DWORD front_pid = 0;
                GetWindowThreadProcessId(front, &front_pid);
                wchar_t cls[96]{};
                GetClassNameW(front, cls, 96);
                std::string cls8;
                for (const wchar_t* c = cls; *c; ++c) cls8.push_back(*c < 128 ? char(*c) : '?');
                host_pause_detail = {{"foregroundClass", cls8},
                                     {"foregroundIsOwner", front == host_owner},
                                     {"foregroundPid", front_pid},
                                     {"ownPid", GetCurrentProcessId()},
                                     {"minimized", IsIconic(window.handle()) != 0},
                                     {"secondsPlaying", drill ? drill->result().time : 0.0}};
            }
        }
        if (host_focus_lost) buy_open = false;
        // agent-picker-host-v1: N in a host round pauses like Escape with reason "agent"; Electron
        // then opens its own agent picker (agent-picker.js) over the pause screen.
        const bool host_agent_pick = host && host_phase == HostPhase::playing && !buy_open &&
            !awaiting_agent_release && std::ranges::any_of(sample.edges, [](const av::KeyEdge& edge) {
                return edge.down && edge.key == 'N';
            });
        if (host_agent_pick) host_pause_reason = "agent";
        const bool host_restart = host && host_phase == HostPhase::playing && !buy_open &&
            !host_focus_lost && !host_agent_pick && menus->settings().binds.contains("restart") &&
            std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
                if (!edge.down) return false;
                for (const auto& key : menus->settings().binds.at("restart"))
                    if (key.is_number_integer() && key.get<long long>() == static_cast<long long>(edge.key)) return true;
                return false;
            });
        if (host_restart) host_pause_reason = "restart";
        if (flow_pause || host_focus_lost || buy_to_pause || host_agent_pick || host_restart || std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
            return !awaiting_escape_release && edge.down &&
                std::ranges::find(exit_keys, edge.key) != exit_keys.end();
        })) {
            if (!menus) {
                break;
            }
            if (flow_pause) {
                stop_render_thread();
                if (audio) {
                    audio->mixer.stop();
                }
                menus->escape();
                input.drain(false);
                continue;
            }
            if (online && menus->buy_menu_open()) {
                menus->close_buy_menu();
                first_game_frame = true;
                awaiting_escape_release = true;
                input.drain(false);
                continue;
            }
            if (menus->match_overlay_open()) {
                menus->close_match_overlay();
                if (drill) drill->resume();
                previous_frame_time = av::monotonic_ns();
                first_game_frame = true;
            } else {
                menus->set_match_controls(online ? online_match_controls() : local_match_controls());
                menus->open_match_overlay();
            }
            awaiting_escape_release = true;
            input.drain(false);
            continue;
        }
        // wall-spray-v1 (web OkAdunfX.js Ct(s,"wallSpray") -> onWallSpray): spray the wall in front.
        if (drill && menus && !online && !buy_open && !options.play_test &&
            !drill->result().complete && menus->settings().binds.contains("wallSpray") &&
            std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
                if (!edge.down) return false;
                for (const auto& key : menus->settings().binds.at("wallSpray"))
                    if (key.is_number_integer() && key.get<long long>() == static_cast<long long>(edge.key)) return true;
                return false;
            })) {
            wall_spray_renderer.press(drill->collision(), drill->camera(settings.fov_16_9, drill->alpha()),
                                      0, audio ? &audio->mixer : nullptr);
        }
        if (menus && !host && !online && !options.menu_flow && !options.play_test &&
            !awaiting_agent_release &&
            std::ranges::any_of(sample.edges, [](const av::KeyEdge& edge) {
                return edge.down && edge.key == 'N';
            })) {
            stop_render_thread();
            if (audio) {
                audio->mixer.stop();
            }
            menus->open_agent_picker();
            input.drain(false);
            awaiting_agent_release = true;
            continue;
        }
        if (menus && online && !menus->match_overlay_open()) {
            const auto& duel = online->client().latest().duel;
            const bool can_buy = duel && duel->anyLoadout && duel->phase == av::net::DuelPhase::freeze;
            if (menus->buy_menu_open() && !can_buy) {
                menus->close_buy_menu();
                first_game_frame = true;
            } else if (can_buy) {
                const auto& binds = menus->settings().binds;
                const auto it = binds.find("buyMenu");
                if (it != binds.end() && it->is_array() &&
                    std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
                        return edge.down && std::ranges::any_of(*it, [&](const auto& code) {
                            return code.is_number_integer() && code.template get<int>() == edge.key;
                        });
                    })) {
                    if (menus->buy_menu_open()) {
                        menus->close_buy_menu();
                        first_game_frame = true;
                    } else {
                        menus->set_buy_weapon(std::string(online->start_weapon()));
                        menus->open_buy_menu();
                    }
                    input.drain(false);
                    continue;
                }
            }
        }
        frame.trace.record(FrameStep::apply_look);
        const av::InputSample empty;
        const bool first_game_input = std::exchange(first_game_frame, false);
        const bool suppress_game_input = ui_overlay || buy_open || (first_game_input && !options.play_test);
        const auto& game_input = suppress_game_input ? empty : sample;
        if (drill) {
            drill->apply_input(game_input, menus->settings(), settings);
        } else if (!online) {
            view.apply_look(game_input, settings.yaw_per_count * settings.sens,
                            settings.pitch_limit);
            frame.yaw = view.yaw;
            frame.pitch = view.pitch;
        }
        if (free_camera) {
            free_camera->step(game_input, frame.yaw, frame.pitch);
            frame.map_camera = free_camera->camera();
        }
        frame.dx = sample.dx;
        frame.dy = sample.dy;
        frame.trace.record(FrameStep::advance);
        bool fired = false;
        std::optional<SessionPresentation> presentation;
        const bool left_handed = options.weapon_view.left_handed ||
            (menus ? menus->settings().left_handed
                   : options.player && options.player->left_handed);
        if (audio) update_audio_volume();
        if (drill) {
            const auto now = av::monotonic_ns();
            if (!match_overlay) {
                const auto switch_start = av::monotonic_ns();
                const int previous_slot = drill->active_slot();
                const bool fast_test = options.play_test && !options.smoke &&
                                       now - round_started > 2'500'000'000;
                // buy-menu-v1: the drill buy menu freezes the round.
                const auto elapsed = buy_open ? 0.0
                    : options.play_test_fixed_step || options.switch_test
                    ? av::sim::tick_seconds
                    : fast_test ? .1
                    : std::min(.1, static_cast<double>(now - previous_frame_time) / 1e9);
                drill->advance(elapsed, audio ? &*audio : nullptr);
                fired = drill->fired();
                if (options.switch_test && previous_slot != drill->active_slot()) {
                    switch_timings.push_back({{"slot", drill->active_slot()},
                        {"milliseconds", double(av::monotonic_ns() - switch_start) / 1e6}});
                }
            }
            previous_frame_time = now;
            const double alpha = drill->alpha();
            presentation.emplace(drill->presentation());
            frame.map_camera = drill->camera(settings.fov_16_9, alpha);
            if (!drill->result().complete && !drill->result().playerDied) {
                drill->advance_angle_aids(player_settings(), true);
            }
            drill->apply_angle_aids(presentation->hud, frame.map_camera,
                                    float(renderer.width()) / float(renderer.height()));
            frame.head_wall_lines = drill->head_wall_lines();
            frame.player_floor = drill->local_feet()[1];
            frame.weapon = drill->weapon_view(alpha);

            frame.script_target = drill->script_seeing_target();
            frame.drill_seconds = drill->result().time;
            // bot-render-pose-v1: AIMVAL_BOT_TICK_POSE=1 restores the tick clock (A/B).
            static const bool bot_tick_time = std::getenv("AIMVAL_BOT_TICK_POSE") != nullptr;
            frame.agent_seconds = bot_tick_time ? -1 : drill->render_seconds(alpha);
            frame.flash_rules = flash_rules;
            frame.blind = drill->blind();
            const auto throws = drill->flash_throws();
            frame.flash_throws.assign(throws.begin(), throws.end());
            const auto xray_id = drill->next_bot_xray_id(presentation->hud.bot_order);
            const auto& cloud = drill->round().ability_state().cloudburst;
            const auto& cloud_rules = drill->round().cloudburst_rules();
            const auto cloud_tick = static_cast<std::int64_t>(drill->round().tick());
            if (cloud.phase == 2) {
                const double age = (cloud_tick - cloud.since + alpha) * av::sim::tick_seconds;
                const auto f = av::map_forward(frame.map_camera.yaw, frame.map_camera.pitch);
                const av::sim::Vec3 forward{f[0], f[1], f[2]};
                const auto right = glm::normalize(glm::cross(forward, av::sim::Vec3{0, 1, 0}));
                const auto up = glm::cross(right, forward);
                const auto offset = (right * -.28 + up * -.22) * std::max(0.0, 1 - age / .2);
                frame.clouds.push_back({cloud.position + cloud.velocity * (alpha * av::sim::tick_seconds)
                                        + offset, .12, age, 0, true});
            }
            for (const auto& zone : cloud.zones) {
                const auto age = cloud_tick - zone.bornTick;
                if (zone.bornTick < 0) continue;
                const auto scale = av::sim::cloudburst_scale(cloud_rules, age);
                if (scale <= .002) continue;
                const double seconds = age * av::sim::tick_seconds;
                const double tele = (age - (cloud_rules.lifeTicks - cloud_rules.telegraphTicks))
                    * av::sim::tick_seconds;
                frame.clouds.push_back({zone.position, cloud_rules.radius * scale, seconds,
                                        tele > 0 ? .5 + .5 * std::sin(tele * 26) : 0, false});
            }
            for (const auto& bot : drill->bots()) {
                if (bot.alive && bot.visible) {
                    ++frame.visible_bots;
                    av::sim::DrillBodies::Shapes buffer;
                    // bot-render-pose-v1: draw bots at render time like the camera.
                    const auto pose = drill->bot_draw_pose(bot, alpha);
                    const auto shapes = drill->bodies().place(*bot.body, pose, buffer);
                    frame.blood_anchors.push_back(blood_anchor_pose(bot.id, pose.yaw, shapes));
                    if (bot.body->shape != av::sim::BodyShape::sphere && drill_draw->has_agents()) {
                        av::agents::Instance agent{bot.id, bot.bornTick,
                            glm::vec3(pose.position), float(pose.yaw),
                            float(bot.scale * bot.body->hitbox_scale()), float(pose.crouch),
                            bot.body->look ? std::string_view(*bot.body->look) : std::string_view{},
                            bot.body->animation_motion(),
                            bot.body->weapon ? std::string_view(*bot.body->weapon)
                                             : std::string_view{},
                            bot.body->weaponPose == "ads"};
                        agent.outline_color =
                            static_cast<unsigned>(player_settings().enemy_highlight);
                        // settings-forward-v1: web enemy highlight look (al-display-settings-v1).
                        {
                            const auto& ps = player_settings();
                            const bool drill_outline = drill && drill->track_enemy_outline();
                            agent.outline = ps.enemy_highlight_enabled || drill_outline;
                            agent.outline_width = ps.enemy_highlight_width;
                            agent.outline_strength = (drill_outline && ps.enemy_highlight_strength <= 0.f)
                                ? 1.0f : ps.enemy_highlight_strength;
                            agent.outline_far_widen = ps.enemy_highlight_far_widen;
                            if (const auto rgb = parse_hex_rgb(ps.enemy_highlight_hex)) {
                                const auto lin = [](double c) {
                                    return static_cast<float>(c <= 0.04045 ? c / 12.92
                                        : std::pow((c + 0.055) / 1.055, 2.4));
                                };
                                agent.outline_color_rgb = glm::vec3{lin(rgb->x), lin(rgb->y), lin(rgb->z)};
                            }
                        }
                        agent.xray = xray_id && bot.id == *xray_id;
                        place_agent_head(agent, shapes, drill->bodies());
                        frame.agents.push_back(agent);
                        continue;
                    }
                    frame.shapes.insert(frame.shapes.end(), shapes.begin(), shapes.end());
                }
            }
        } else if (online) {
            const auto now = av::monotonic_ns();
            std::optional<av::net::ShotView> seen;
            {
                std::scoped_lock lock(displayed_mutex);
                seen = displayed;
            }
            fired = online->step(game_input, menus->settings(), settings,
                static_cast<double>(now - previous_frame_time) / 1e9,
                seen, options.capture && window.focused() && !suppress_game_input,
                audio ? &*audio : nullptr);
            frame.drill_seconds = online->seconds();
            previous_frame_time = now;
            if (match_overlay) menus->set_match_controls(online_match_controls());
            if (show_duel_summary()) continue;
            const auto& client = online->client();
            if (!online->handles_disconnect() && client.status() == av::net::Client::Status::timedOut) {
                stop_render_thread();
                online.reset();
                staged_online_map.reset();
                menus->set_screen(Screen::online);
                menus->error("Game server connection timed out");
                if (options.smoke || duel_smoke || (solo && !options.capture)) {
                    throw std::runtime_error("Game server connection timed out");
                }
                continue;
            }
            if (online->start_weapon() != loaded_online_weapon) {
                stop_render_thread();
                const auto preferences = active_ui_prefs();
                load_off_window_thread([&] {
                    preload_slot_viewmodels(
                        [&](int slot) { return online->slot_weapon(slot); },
                        [&](int slot) { return online->skin_key(slot); },
                        [&](int slot) { return online->viewmodel_weapon(slot); },
                        -1, preferences);
                });
                if (quit_during_load) break;
                loaded_online_weapon = online->start_weapon();
                online->set_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                for (int slot = 0; audio && slot < 3; ++slot) {
                    if (!online->slot_weapon(slot).empty()) {
                        audio->preload(online->slot_weapon(slot), slot_skins[slot].id);
                    }
                }
                if (options.threaded) {
                    render_thread.emplace(settings.lag, draw, id - 1);
                    if (!pace_online) render_thread->begin(id);
                }
            }
            if (staged_online_map && online->map() == staged_online_name) {
                stop_render_thread();
                map = std::move(staged_online_map);
                map_environment = staged_online_pose->environment;
                online_wait_camera = staged_online_pose->camera;
                drill_draw->reset(online->map());
                (void)audio->start_ambience(online->map());
                {
                    std::scoped_lock lock(displayed_mutex);
                    displayed.reset();
                }
                if (options.threaded) {
                    render_thread.emplace(settings.lag, draw, id - 1);
                    if (!pace_online) render_thread->begin(id);
                }
            }
            if (const auto& duel = client.latest().duel; duel &&
                duel->phase == av::net::DuelPhase::loading && duel->loadId != attempted_online_load) {
                attempted_online_load = duel->loadId;
                staged_online_map.reset();
                staged_online_name = duel->loadingMap;
                if (staged_online_name == online->map()) {
                    online->stage_map(attempted_online_load, staged_online_name, {});
                } else {
                    stop_render_thread();
                    std::shared_ptr<av::net::MovementMap> terrain;
                    try {
                        const std::wstring map_id(staged_online_name.begin(), staged_online_name.end());
                        load_off_window_thread([&] {
                            terrain = load_online_terrain(root, staged_online_name);
                            staged_online_pose = map_poses(root / "data", map_id, settings.fov_16_9).front();
                            staged_online_map = std::make_unique<av::StaticMap>(renderer.device(),
                                map_pack(root, map_id), map_sky(root));
                        }, [&] {
                            const auto update = av::monotonic_ns();
                            online->step({}, menus->settings(), settings,
                                static_cast<double>(update - previous_frame_time) / 1e9, {}, false);
                            previous_frame_time = update;
                        });
                        if (quit_during_load) break;
                        online->stage_map(attempted_online_load, staged_online_name, std::move(terrain));
                    } catch (const std::exception& error) {
                        staged_online_map.reset();
                        online->fail_map_load(attempted_online_load);
                        av::log(av::LogLevel::warning, error.what());
                    }
                    if (options.threaded) render_thread.emplace(settings.lag, draw, id - 1);
                    continue;
                }
            } else if (staged_online_map && (!duel || duel->phase != av::net::DuelPhase::loading)) {
                staged_online_map.reset();
                staged_online_name.clear();
            }
            if (pace_online) {
                if (minimized || now < next_background_frame) continue;
                const auto interval = 1'000'000'000ULL / background_cap;
                next_background_frame = now - next_background_frame >= interval
                    ? now + interval : next_background_frame + interval;
                if (render_thread) {
                    render_thread->wait_for_slot(id);
                    render_thread->begin(id);
                }
            }
            const auto& snapshot = client.latest();
            if (duel_smoke) {
                const auto time = std::chrono::steady_clock::now();
                if (duel_smoke_round && time - *duel_smoke_round >= std::chrono::seconds(5)) break;
                if (snapshot.duel && snapshot.duel->phase == av::net::DuelPhase::fight) {
                    if (!duel_smoke_round) duel_smoke_round = time;
                    if (time - *duel_smoke_round >= std::chrono::milliseconds(500)) {
                        frame.duel_smoke_tick = snapshot.tick;
                    }
                }
            }
            const auto ready = client.snapshot_count() && (!snapshot.duel ||
                (snapshot.duel->phase != av::net::DuelPhase::waiting && snapshot.duel->round));
            frame.room_ready = ready;
            const double alpha = online->alpha();
            frame.map_camera = ready ? online->camera(settings.fov_16_9, alpha)
                                     : *online_wait_camera;
            frame.room_status = online->status();
            const auto& network = client.network_stats();
            frame.network_stats = {network.rttMs, network.packetLossPercent,
                menus->settings().show_network_rtt, menus->settings().show_packet_loss,
                online->preview() ? std::string{} : online->code()};
            frame.weapon = online->weapon_view(alpha);
            if (snapshot.duel) {
                frame.weapon.team_tint = options.online.kayo_color
                    ? *options.online.kayo_color
                    : (!menus->room_request.bot.empty()
                        ? menus->settings().duel_color
                        : menus->duel_own_color);
                frame.weapon.tint_enabled = options.online.kayo_tint && menus->settings().kayo_tint;
            }
            const auto remote = ready ? online->remote_view() : std::nullopt;
            presentation.emplace(online->presentation(frame.map_camera, remote));
            if (remote) {
                frame.remote_view = remote->time;
                const auto& p = remote->player;
                const auto yaw = remote->yaw;
                av::sim::DrillBodies::Shapes storage;
                const auto shapes = online_bodies->place(av::sim::ActorBody{},
                    {{p.x, p.y, p.z}, yaw, 1, remote->crouch}, storage);
                if (!drill_draw->has_agents()) {
                    frame.shapes.assign(shapes.begin(), shapes.end());
                }
                frame.blood_anchors.push_back(
                    blood_anchor_pose(remote_agent_id, yaw, shapes));
                {
                    // The agent rig uses the drill actor's +Z forward convention.
                    const auto agent_yaw = static_cast<float>(yaw + std::numbers::pi);
                    const bool is_duel = snapshot.duel.has_value();
                    const auto remote_weapon = remote->weapon.slot
                        ? online->remote_slot_weapon(remote->weapon.slot - 1) : online->remote_start_weapon();
                    frame.remote_skins = online->client().remote_skins();
                    av::agents::Instance agent{1, snapshot.duel ? snapshot.duel->round : 0,
                        glm::vec3(p.x, p.y, p.z), agent_yaw, 1.f, float(remote->crouch),
                        is_duel ? duel_agent_id : std::string_view{},
                        "stand", remote_weapon};
                    if (remote->weapon.slot >= 1 && remote->weapon.slot <= 3) {
                        agent.skin = std::string_view(
                            frame.remote_skins[remote->weapon.slot - 1]);
                    }
                    agent.velocity = {float(remote->velocity.x), float(remote->velocity.y),
                                      float(remote->velocity.z)};
                    agent.has_velocity = true;
                    agent.grounded = remote->grounded;
                    agent.pitch = static_cast<float>(remote->pitch);
                    agent.ads = remote->weapon.ads >= 32768;
                    agent.scoped = remote->weapon.zoom > 0;
                    agent.firing = remote->weapon.slot != 0 &&
                        remote->weapon.fireAge <= av::net::fireAgeBias + av::net::tickRate / 10;
                    agent.reloading = remote->weapon.reload > 0;
                    agent.equipping = remote->weapon.equip > 0;
                    // A Duel has one target, so a confirmed hit means this agent was hit.
                    agent.hit = presentation && presentation->crosshair.hit;
                    if (is_duel) {
                        const auto& duel = *snapshot.duel;
                        agent.dead = (duel.phase == av::net::DuelPhase::death ||
                                      duel.phase == av::net::DuelPhase::result) &&
                            duel.result.round == duel.round && duel.result.winner == duel.slot + 1;
                    }
                    agent.stock_weapon = remote_weapon;
                    agent.outline_color = static_cast<unsigned>(
                        options.online.highlight.value_or(menus->settings().enemy_highlight));
                    agent.upstream_highlight = options.online.upstream_highlight;
                    if (is_duel) {
                        agent.team_tint = options.online.kayo_color
                            ? *options.online.kayo_color
                            : (!menus->room_request.bot.empty()
                                ? (menus->settings().duel_color + 1) % 8
                                : menus->duel_opponent_color);
                        agent.tint_enabled = options.online.kayo_tint && menus->settings().kayo_tint;
                    }
                    place_agent_head(agent, shapes, *online_bodies);
                    if (const auto death = online->opponent_death_age()) {
                        // openVaim 1.5.0 bot-ragdoll-v1: Off removes the body
                        // at the kill instead of playing the death motion.
                        if (menus && !menus->settings().bot_ragdoll) {
                            continue;
                        }
                        const auto drop = static_cast<float>(std::clamp(*death / .36, 0., 1.));
                        agent.death_roll = drop * drop * 1.53f;
                        agent.outline = false;
                        agent.weapon = {};
                        agent.stock_weapon = {};
                        agent.head = {};
                        agent.aim_pitch_enabled = false;
                    }
                    frame.agents.push_back(agent);
                }
            }
        } else {
            frame.weapon = options.weapon_view;
            frame.weapon.seconds = static_cast<float>(av::monotonic_ns() - session_start) / 1e9f;
            if (options.weapon_view.ads > 0 && av::sniper_scope(options.viewmodel)) {
                frame.hud.ads = true;
                frame.hud.scope = options.weapon_view.ads;
                frame.hud.warden_scope = options.viewmodel == L"warden";
                frame.hud.tour_scope = options.viewmodel == L"tourdeforce";
            }
        }
        frame.weapon.left_handed = left_handed;
        if (presentation) {
            const auto& p = *presentation;
            frame.viewmodel = slot_viewmodels[p.slot];
            active_skin = slot_skins[p.slot].id;
            if (drill) {
                const auto& as = drill->round().ability_state();
                if (as.chamberActive || as.bladestormActive) {
                    if (auto held = ability_viewmodel(drill->weapon().id)) {
                        frame.viewmodel = std::move(held);
                        active_skin = drill->weapon().id;
                    }
                }
            }
            frame.kill_skin = active_skin;
            frame.hud = p.crosshair;
            frame.damage_angle = p.damage_angle;
            frame.ingame_hud = std::move(presentation->hud);
            {
                // .al-arena-tag: "N change agent" (the N picker below, or the host's picker via
                // agent-picker-host-v1; blocked online and in menu flows) plus the buy menu key when
                // buy-menu-v1 allows it -- the same test as buy_allowed.
                std::string tag;
                if (menus && !online && !options.menu_flow && !options.play_test)
                    tag = "N change agent";
                if (menus && drill && !online && !options.play_test && !options.script &&
                    !drill->result().complete && !drill->result().playerDied &&
                    menus->selected().buy_menu) {
                    if (!tag.empty()) tag += " \xc2\xb7 ";
                    tag += hud_keybind_label(menus->settings().binds, "buyMenu", "B") + " buy menu";
                }
                frame.ingame_hud.arena_tag = std::move(tag);
            }
            {
                // screen-fx-v1 (brief 7): fill the 2D ability screen effects. Reads the sim state
                // as it is; no new sim field was needed.
                static constexpr double kTickSeconds = 1.0 / 128.0; // 128 Hz sim
                auto& fx = frame.ingame_hud.screen_fx;
                fx = AbilityScreenFxInput{};
                if (drill) {
                    const auto& rnd = drill->round();
                    const auto& st = rnd.ability_state();
                    const auto& ab = rnd.abilities();
                    const auto now_tick = static_cast<std::int64_t>(rnd.tick());
                    const auto since = [now_tick](std::int64_t at) {
                        return at < 0 ? -1.f
                                      : static_cast<float>(static_cast<double>(now_tick - at) *
                                                           kTickSeconds);
                    };
                    fx.enabled = ab.enabled;
                    fx.time = static_cast<float>(rnd.result().time);
                    if (ab.agent == av::sim::AgentId::jett) {
                        fx.jett_phase = st.tailwindPhase;
                        fx.jett_phase_seconds = std::max(0.f, since(st.tailwindSince));
                        fx.jett_dir_x = static_cast<float>(st.tailwindDirX);
                        fx.jett_dir_z = static_cast<float>(st.tailwindDirZ);
                        fx.jett_yaw = static_cast<float>(rnd.player().view.yaw);
                    } else if (ab.agent == av::sim::AgentId::reyna) {
                        // reyna-display.mjs:307 fadeIn(.08 s) * min(1, seconds/.15).
                        if (ab.reynaDismissing && ab.reynaDismissAt >= 0) {
                            fx.reyna_dismiss =
                                std::min(1.f, std::max(0.f, since(ab.reynaDismissAt)) / .08f) *
                                std::min(1.f, ab.reynaDismissSeconds / .15f);
                        }
                        // reyna-display.mjs:308 devour weight = min(1, seconds/.2).
                        if (ab.reynaDevouring) {
                            fx.reyna_devour = std::clamp(
                                static_cast<float>(static_cast<double>(st.reHealUntil - now_tick) *
                                                   kTickSeconds) / .2f, 0.f, 1.f);
                        }
                    } else if (ab.agent == av::sim::AgentId::iso) {
                        // iso-display.mjs:157-160: form .45 s, break .35 s, both (1-t/L)^2.
                        fx.iso_shield = ab.isoShield ? 1.f : 0.f;
                        const float form_t = since(st.isoShieldAt);
                        if (form_t >= 0.f && form_t < .45f) {
                            const float u = 1.f - form_t / .45f;
                            fx.iso_form = u * u;
                        }
                        const float break_t = since(st.isoBreakAt);
                        if (break_t >= 0.f && break_t < .35f) {
                            const float u = 1.f - break_t / .35f;
                            fx.iso_break = u * u;
                        }
                    }
                }
            }
            if (buy_open && drill) {
                BuyMenuHud buy;
                buy.weapon = drill->active_slot() == 2 ? std::string() : drill->active_weapon();
                buy.armor = std::string(drill->armor_kind());
                buy.original_gun = buy_original_gun;
                buy.original_armor = buy_original_armor;
                buy.hovered = buy_hovered;
                buy.key_label = hud_keybind_label(menus->settings().binds, "buyMenu", "B");
                buy.notice = buy_notice;
                frame.ingame_hud.buy_menu = std::move(buy);
            }
            if ((drill && !drill->result().complete) || (online && frame.room_ready && !p.combat_report))
                frame.ingame_hud.shot_graph_mode = menus->settings().shot_graph;
            {
                const auto& binds = menus->settings().binds;
                const auto slot_for = [&](std::string_view wid) -> int {
                    for (int s : {0, 1, 2}) {
                        const auto sw = online ? online->slot_weapon(s)
                            : drill ? std::string_view(drill->slot_weapon(s)) : std::string_view{};
                        if (!sw.empty() && sw == wid) return s;
                    }
                    return -1;
                };
                for (auto& w : frame.ingame_hud.weapons) {
                    const int s = slot_for(w.weapon_id);
                    if (s < 0) continue;
                    constexpr std::array<const char*, 3> actions{"equipPrimary", "equipSecondary", "equipMelee"};
                    constexpr std::array<const char*, 3> defaults{"1", "2", "3"};
                    w.keybind = hud_keybind_label(binds, actions[s], defaults[s]);
                    const auto& sid = slot_skins[s].id;
                    if (!sid.empty() && sid != "default" && sid != "melee") {
                        if (const auto* col = catalog.find_weapon(w.weapon_id)) {
                            for (const auto& item : col->skins) {
                                if (item.id == sid) {
                                    w.skin_name = item.name;
                                    break;
                                }
                            }
                        }
                        if (w.skin_name.empty()) w.skin_name = sid;
                    }
                }
            }
            if (p.effects) {
                frame.tracers.assign(p.effects->tracers().begin(), p.effects->tracers().end());
                frame.decals.assign(p.effects->decals().begin(), p.effects->decals().end());
                frame.bursts.assign(p.effects->bursts().begin(), p.effects->bursts().end());
                frame.blood_impacts.assign(p.effects->blood_impacts().begin(),
                                           p.effects->blood_impacts().end());
                frame.effects_epoch = p.effects->clear_epoch();
            }
            frame.kills.assign(p.kills.begin(), p.kills.end());
            frame.kill_banner = menus->settings().killBanner;
            if (drill) {
                // hud-parity-v1: reload text + bar (web AmmoReadout reloadProgress).
                const auto& gun = drill->round().weapon_state();
                const auto& def = drill->weapon();
                frame.ingame_hud.magazine_size = def.magazineSize;
                if (gun.reloadEndTick != 0 && def.reloadSeconds > 0) {
                    const double left = static_cast<double>(gun.reloadEndTick - gun.tick)
                        * av::sim::tick_seconds;
                    frame.ingame_hud.reload_progress = static_cast<float>(
                        std::clamp(1.0 - left / def.reloadSeconds, 0.0, 1.0));
                }
                // hud-parity-v1: web damage arc. Direction is fixed at the hit
                // (web ov(): 0 = ahead, + = right) and fades out over 1.2 s.
                const auto hits = drill->result().enemyShotsHit;
                const double now = drill->result().time;
                if (hits < damage_arc_hits || now < damage_arc_at) {
                    damage_arc_yaw.reset();
                }
                if (hits > damage_arc_hits && p.damage_angle) {
                    damage_arc_yaw = -*p.damage_angle;
                    damage_arc_at = now;
                }
                damage_arc_hits = hits;
                constexpr double arc_seconds = 1.2;
                const double age = now - damage_arc_at;
                if (damage_arc_yaw && age >= 0 && age < arc_seconds) {
                    frame.ingame_hud.damage_arc_yaw = damage_arc_yaw;
                    frame.ingame_hud.damage_arc_opacity = static_cast<float>(1.0 - age / arc_seconds);
                }
                frame.damage_angle.reset(); // The HUD draws the web arc instead of the overlay one.
                frame.ingame_hud.hit_flash = damage_arc_yaw && age >= 0 && age < .18; // web y2
                // web-hud-v1: HudScoreboard chips (OkAdunfX.js rM()) and the vitals threat flag (Bs).
                const auto& res = drill->result();
                const auto& doc = drill->drill_file().doc;
                const auto& rec = drill->round().record();
                IngameHudData::WebChips chips;
                chips.tracking = doc.rules.scoring == "tracking";
                chips.score = std::llround(res.score);
                chips.hits = res.hits;
                chips.shots = res.shots;
                chips.coverage = rec.frames > 0
                    ? static_cast<int>(std::lround(double(res.covered) / double(rec.frames) * 100.0)) : 0;
                const double path = std::max(0.0, rec.path), turn = path + std::max(0.0, rec.jerk);
                chips.smoothness = static_cast<int>(std::lround(turn > 0 ? path / turn * 100.0 : 100.0));
                frame.ingame_hud.web_chips = chips;
                frame.ingame_hud.threat = std::ranges::any_of(doc.actors, [](const auto& actor) {
                    return std::ranges::any_of(actor.behaviors, [](const auto& b) {
                        return b.kind == av::sim::BehaviorKind::shooter;
                    });
                });
            }
            frame.ingame_hud.web_minimap = host_minimap;
        }
        if (presentation && presentation->death_age) {
            const auto age = *presentation->death_age;
            const auto now_ns = av::monotonic_ns();
            const bool started = !death_camera || age < last_death_age;
            if (started) {
                death_camera = frame.map_camera;
                death_feet = online ? online->local_feet()
                    : drill ? drill->local_feet()
                    : std::array<float, 3>{frame.map_camera.eye[0],
                                           frame.map_camera.eye[1] - 1.52f,
                                           frame.map_camera.eye[2]};
                death_look = {};
                allowed_smoothed = std::numeric_limits<float>::infinity();
                death_born = id;
            }
            const double death_dt = started ? 0.0
                : options.play_test_fixed_step ? av::sim::tick_seconds
                : std::clamp(static_cast<double>(now_ns - last_death_frame_ns) / 1e9, 0.0, 0.1);
            last_death_frame_ns = now_ns;
            last_death_age = age;
            frame.death_age = age;

            const double path_age = online
                ? (online->is_death_paused() ? age : age + online->alpha() * av::sim::tick_seconds)
                : age;

            av::InputSample look_sample = game_input;
            if (options.death_shot && !suppress_game_input && !started) {
                if (const char* dx = std::getenv("AIMVAL_TEST_DEATH_DX")) {
                    look_sample.dx += std::strtoll(dx, nullptr, 10);
                }
                if (const char* dy = std::getenv("AIMVAL_TEST_DEATH_DY")) {
                    look_sample.dy += std::strtoll(dy, nullptr, 10);
                }
            }
            death_look.apply_look(look_sample,
                settings.yaw_per_count * player_settings().sensitivity,
                settings.pitch_limit, 1.0);

            const auto desired_offset = death_camera_offset(death_camera->yaw, path_age);
            const float offset_len = std::sqrt(
                desired_offset[0] * desired_offset[0] +
                desired_offset[1] * desired_offset[1] +
                desired_offset[2] * desired_offset[2]);
            const av::sim::ProjectileWorld* world = online ? online->camera_world()
                : drill ? drill->camera_world() : nullptr;

            float allowed = std::numeric_limits<float>::infinity();
            if (!world) {
                allowed = 0.f;
            } else if (offset_len > 1e-6f) {
                const auto fwd_arr = av::map_forward(death_camera->yaw, death_camera->pitch);
                const av::sim::Vec3 fwd{fwd_arr[0], fwd_arr[1], fwd_arr[2]};
                const av::sim::Vec3 right = glm::normalize(glm::cross(fwd, av::sim::Vec3{0.0, 1.0, 0.0}));
                const av::sim::Vec3 up = glm::cross(right, fwd);
                const av::sim::Vec3 eye_v{death_camera->eye[0], death_camera->eye[1], death_camera->eye[2]};
                const av::sim::Vec3 dir = av::sim::Vec3{
                    desired_offset[0], desired_offset[1], desired_offset[2]} / double(offset_len);
                const std::array<av::sim::Vec3, 5> shifts{
                    av::sim::Vec3{0.0, 0.0, 0.0},
                    right * 0.15,
                    right * -0.15,
                    up * 0.15,
                    up * -0.15,
                };
                float nearest_hit = std::numeric_limits<float>::infinity();
                for (const auto& shift : shifts) {
                    const auto crossings = world->crossings(eye_v + shift, dir, offset_len);
                    for (const auto& hit : crossings) {
                        if (hit.entering &&
                            hit.surface != av::sim::ShotSurface::ignored &&
                            hit.surface != av::sim::ShotSurface::free) {
                            nearest_hit = std::min(nearest_hit, static_cast<float>(hit.distance));
                            break;
                        }
                    }
                }
                if (std::isfinite(nearest_hit)) {
                    allowed = std::max(0.f, nearest_hit - 0.2f);
                }
            }
            if (!world) {
                allowed_smoothed = 0.f;
            } else if (allowed <= allowed_smoothed) {
                allowed_smoothed = allowed;
            } else {
                allowed_smoothed = std::min(allowed,
                    allowed_smoothed + static_cast<float>(4.0 * death_dt));
            }

            frame.map_camera = death_camera_pose({
                death_camera->eye,
                death_camera->yaw,
                death_camera->pitch,
                static_cast<float>(settings.fov_16_9),
                path_age,
                death_look.yaw,
                death_look.pitch,
                allowed_smoothed,
            });

            if (presentation->killer_id) {
                const auto killer = std::ranges::find(frame.agents, presentation->killer_id,
                                                      &av::agents::Instance::id);
                if (killer != frame.agents.end()) {
                    killer->outline = true;
                }
            }
            if (drill_draw && drill_draw->has_agents()) {
                const bool online_duel = online && online->client().latest().duel.has_value();
                const int own_tint = online_duel ? frame.weapon.team_tint
                    : (menus ? menus->settings().duel_color
                             : options.online.kayo_color.value_or(0));
                const bool own_tint_enabled = online_duel ? frame.weapon.tint_enabled
                    : (options.online.kayo_tint && (!menus || menus->settings().kayo_tint));
                av::agents::Instance own{
                    0xFFFFFFF0u,
                    death_born,
                    glm::vec3(death_feet[0], death_feet[1], death_feet[2]),
                    static_cast<float>(death_camera->yaw + std::numbers::pi),
                    1.f,
                    0.f,
                    duel_agent_id,
                    "stand",
                    {},
                };
                own.outline = false;
                own.team_tint = own_tint;
                own.tint_enabled = own_tint_enabled;
                own.dead = true;
                own.aim_pitch_enabled = false;
                const float drop = static_cast<float>(std::clamp(age / .36, 0., 1.));
                own.death_roll = drop * drop * 1.53f;
                frame.agents.push_back(own);
            }
            frame.hud.scope = 0;
            frame.viewmodel.reset();
            frame.damage_angle.reset();
            frame.ingame_hud.dead = true;
            frame.combat_report = std::move(presentation->combat_report);
        } else {
            death_camera.reset();
            death_feet = {};
            death_look = {};
            allowed_smoothed = std::numeric_limits<float>::infinity();
            last_death_age = 0;
            last_death_frame_ns = 0;
        }
        if (presentation) frame.fade = static_cast<float>(presentation->fade);
        if (audio && (drill || online || free_camera)) {
            const auto forward = av::map_forward(frame.map_camera.yaw,
                                                 frame.map_camera.pitch);
            audio->mixer.listener({frame.map_camera.eye[0], frame.map_camera.eye[1],
                                   frame.map_camera.eye[2]},
                                  glm::vec3{forward[0], forward[1], forward[2]});
        }
        if (script_runner && drill && script_now) {
            for (const auto& shot_name : script_runner->take_shots(*script_now)) {
                frame.script_shots.push_back(script_out_dir / (shot_name + ".png"));
                script_shots.push_back({
                    {"name", shot_name},
                    {"file", shot_name + ".png"},
                    {"time", frame.drill_seconds},
                    {"active_weapon", drill->active_weapon()},
                    {"viewmodel_weapon", drill->viewmodel_weapon()},
                    {"skin", active_skin},
                    {"slot", drill->active_slot()},
                    {"shots_fired", drill->result().shots},
                    {"magazine", drill->magazine()},
                    {"hits", drill->result().hits},
                    {"visible_bots", frame.visible_bots},
                });
            }
        }
        frame.trace.record(FrameStep::fire);
        if (fired) {
            marker(frame, FrameStep::trigger_flash, LatencyMarker::trigger_flash);
        }
        marker(frame, FrameStep::simulation_end, LatencyMarker::simulation_end);
        if (render_thread) {
            render_thread->submit(std::move(frame));
        } else {
            draw(frame);
        }
        ++id;
        if (script_runner && script_now && script_runner->should_end(*script_now)) {
            break;
        }
        if (death_captured && !options.play_test) break;
        if (presentation && presentation->result && presentation->result->stats.complete &&
            (!presentation->death_age || presentation->fade >= 1)) {
            stop_render_thread();
            (void)input.drain(false);
            show_results(*presentation->result);
            if (options.smoke || options.script) {
                break;
            }
        }
    }

    if (render_thread) {
        render_thread->flush();
    }
    if (solo && options.output && !captured) {
        throw std::runtime_error("Solo Duel ended before the PNG capture");
    }
    if (options.death_shot && !death_captured) {
        throw std::runtime_error("Session ended before the death PNG capture");
    }
    if (duel_smoke && (!duel_smoke_ready || duel_smoke_image.is_null() || !online)) {
        throw std::runtime_error("Installed Duel smoke ended before the fight");
    }
    auto report = make_report(results, options, settings, latency, renderer, cap);
    if (duel_smoke) report["duel_image"] = std::move(duel_smoke_image);
    const bool device_open = audio && audio->mixer.playback_device_open();
    report["background"] = {{"foreground", foreground}, {"cap_fps", background_cap}};
    report["audio"]["playback_device_open"] = device_open;
    if (!device_open) {
        report["audio"]["device_peak"] = 0;
    }
    if (audio) {
        // Cues that resolved to a real file and started, so a play test can prove routing.
        for (unsigned i = 0; i < av::audio::cue_names.size(); ++i) {
            report["audio"]["played"][av::audio::cue_names[i]] = audio->played[i];
            report["audio"]["requested"][av::audio::cue_names[i]] = audio->requested[i];
            report["audio"]["remote_requested"][av::audio::cue_names[i]] = audio->remote_requested[i];
        }
        for (const auto& skin : audio->bank().local_skins()) {
            if (skin.equip.empty() && skin.reload.empty()) {
                continue;
            }
            report["audio"]["local_skin_actions"].push_back(
                {{"id", skin.id}, {"equip", skin.equip.size()}, {"reload_rows", skin.reload.size()}});
        }
    }
    if (map) {
        report["map_batches"] = draw_counts(map_stats);
    }
    const auto slot_status_json = [&] {
        auto entries = nlohmann::json::array();
        for (int slot = 0; slot < 3; ++slot) {
            entries.push_back({{"slot", slot},
                               {"skin", slot_skins[slot].id},
                               {"fallback", slot_load_status[slot].fell_back},
                               {"error", slot_load_status[slot].error}});
        }
        return entries;
    };
    if (online) {
        const auto& client = online->client();
        report["online"] = {{"code", online->code()}, {"mode", online->mode()},
                            {"weapon", online->weapon()},
                            {"viewmodel_skin", drill_skin.id},
                            {"viewmodel_pack", drill_skin.pack.generic_string()},
                            {"slot_skins", {slot_skins[0].id, slot_skins[1].id, slot_skins[2].id}},
                            {"slot_status", slot_status_json()},
                            {"preview", online->preview()},
                            {"snapshots", client.snapshot_count()}, {"status", online->status()},
                            {"round", client.latest().duel ? client.latest().duel->round : 0}};
    }
    if (drill) {
        const auto& result = drill->result();
        report["drill"] = {{"id", menus->selected().id}, {"map", menus->selected().map},
                           {"rank", result.rank}, {"score", result.score},
                           {"time", result.time}, {"shots", result.shots}, {"hits", result.hits},
                           {"kills", result.kills}, {"hit_rate", result.hit_rate()},
                           {"peak_visible_bots", peak_visible_bots},
                           {"flashes_faced", result.flashesFaced},
                           {"flashes_blinded", result.flashesBlinded},
                           {"flash_blind_seconds", result.flashBlindSeconds},
                           {"complete", result.complete}, {"record_saved", record_saved},
                           {"volume", menus->settings().volume}, {"scene_size", scene_size},
                           {"viewmodel_skin", drill_skin.id},
                           {"viewmodel_pack", drill_skin.pack.generic_string()},
                           {"slot_skins", {slot_skins[0].id, slot_skins[1].id, slot_skins[2].id}},
                           {"slot_status", slot_status_json()},
                           {"impact_decals", drill->shot_effects().decals().size()},
                           {"loadout", {
                               {"slot", drill->active_slot()},
                               {"weapon", drill->active_weapon()},
                               {"viewmodel_weapon", drill->viewmodel_weapon()},
                               {"skin", active_skin},
                               {"primary", drill->slot_weapon(0)},
                               {"secondary", drill->slot_weapon(1)},
                               {"melee", drill->slot_weapon(2)},
                               {"equip_seconds", drill->equip_seconds()},
                               {"ready_seconds", drill->weapon_ready_seconds()},
                               {"equip_cues", audio ? audio->equip_cues : 0}}}};
        if (options.switch_test) {
            report["switch_test"] = switches;
            report["switch_timings"] = switch_timings;
        }
    }
    if (options.script) {
        report["shots"] = std::move(script_shots);
        report["load_errors"] = av::captured_log_errors();
    }
    return report;
}

}
