#include "client.hpp"
#include "gun_light.hpp"
#include "asset_budget.hpp"
#include "shop_stream.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/stock_guns.hpp"
#include "av/core/asset_flight.hpp"

#include "av/core/path_text.hpp"
#include "av/render/scene_target.hpp"
#include "av/sim/lobby_data.hpp"
#include "av/sim/scene_doc.hpp"
#include "combat_report.hpp"
#include "bot_ragdoll.hpp"
#include "screen_layout.hpp"
#include "death_camera.hpp"
#include "drill_session.hpp"
#include "drill_draw.hpp"
#include "ability_world_fx.hpp"
#include "agent_world_fx.hpp" // agent-world-fx-v1
#include <cstring>
#include <glm/gtc/type_ptr.hpp>
#include "studio_sky.hpp" // studio-sky-native-v1
#include "bladestorm_vfx.hpp" // jett-ult-v1
#include "tourdeforce_vfx.hpp" // tourdeforce-vfx-v1
#include "contrail_vfx.hpp" // contrail-v1
#include "finisher/finisher.hpp" // skin-finishers-v1
#include "iso_arena_vfx.hpp" // iso-arena-native-v1
#include "agent_smoke.hpp"
#include "capture_mirror.hpp"
#include "host_link.hpp"
#include "host_settings.hpp"
#include "ingame_hud.hpp"
#include "kill_banner.hpp"
#include "map_offscreen.hpp"
#include "map_session.hpp"
#include "scene_script.hpp"

#include "av/audio/ability_cues.hpp"
#include "av/core/clock.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/input/raw_input.hpp"
#include "av/render/d3d11_renderer.hpp"
#include "crosshair.hpp"
#include "hang_watch.hpp"

#include "overlay.hpp"
#include "wall_spray.hpp"
#include <tlhelp32.h> // dwm-focus-v1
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
#include <unordered_set>
#include <random>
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

bool mark_host_fullscreen(HWND host, bool any_size = false, bool on = true)
{
    RECT window{};
    MONITORINFO monitor{sizeof(monitor)};
    if (!host || !IsWindow(host)) return false;
    if (!any_size && (!GetWindowRect(host, &window)
        || !GetMonitorInfoW(MonitorFromWindow(host, MONITOR_DEFAULTTONEAREST), &monitor)
        || !EqualRect(&window, &monitor.rcMonitor))) {
        return false;
    }
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    ITaskbarList2* taskbar = nullptr;
    bool marked = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&taskbar)))) {
        marked = SUCCEEDED(taskbar->HrInit()) && SUCCEEDED(taskbar->MarkFullscreenWindow(host, on ? TRUE : FALSE));
        taskbar->Release();
    }
    if (SUCCEEDED(init)) CoUninitialize();
    return marked;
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
    av::asset_trace::Ticket controls, shown_model, shown_agent;
    double yaw{};
    double pitch{};
    std::int64_t dx{};
    std::int64_t dy{};
    av::MapCamera map_camera;
    av::ViewmodelInput weapon;
    std::shared_ptr<av::Viewmodel> viewmodel;
    bool arms_placeholder = false;
    av::CrosshairInput hud;
    std::vector<av::sim::HitShape> shapes;
    // studio-target-contrast-v1: per shape, the drill's own colour for targets marked
    // studioTargetContrast (web tintable = false); nullopt keeps the player's target colour.
    std::vector<std::optional<av::sim::Vec3>> shape_colors;
    std::vector<av::agents::Instance> agents;
    std::vector<DrillTracer> tracers;
    std::vector<DrillDecal> decals;
    std::vector<av::sim::DrillFlashThrow> flash_throws;
    bool nearsight = false; // agent-flash-v1: Reyna eye in view
    std::vector<CloudburstVisual> clouds;
    av::sim::DrillBlind blind;
    std::shared_ptr<const av::sim::FlashRules> flash_rules;
    std::vector<DrillHitBurst> bursts;
    std::vector<DrillBloodImpact> blood_impacts;
    std::vector<BloodAnchorPose> blood_anchors;
    std::uint64_t effects_epoch{};
    std::vector<DrillKillEvent> kills;
    std::string kill_skin, player_weapon;
    std::optional<std::array<float, 3>> preview_eye;
    bool kill_banner{};
    std::optional<CombatReport> combat_report;
    std::optional<double> death_age;
    float fade{};
    std::optional<float> damage_angle;
    IngameHudData ingame_hud;
    std::shared_ptr<const std::vector<HeadWallLine>> head_wall_lines;
    double player_floor{};
    double drill_seconds{};
    double fx_seconds{}; // hold-dot-fx-v1: never held by the Studio hold dot
    double agent_seconds{-1}; // bot-render-pose-v1
    unsigned visible_bots{};
    bool script_target{};
    OverlayNetworkStats network_stats;
    std::vector<std::filesystem::path> script_shots;
    // start-preview-v1: the one frame drawn for the host's start screen picture: world and gun
    // only (the page draws its own HUD, crosshair and FPS counter over it).
    bool preview_shot{};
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
    const bool escape_is_exit = std::ranges::find(exit_keys, unsigned(VK_ESCAPE)) != exit_keys.end();
    const auto cap = options.cap_fps.value_or(options.smoke ? settings.smoke_cap_fps
                                                           : settings.cap_fps);
    av::Window window(options.window);
    av::RawInput input(&window);
    // Keep NVAPI loaded until D3D11 has released the Reflex device.
    std::optional<av::Latency> latency_owner;
    const SIZE fixed_size = options.shot_size
        ? SIZE{static_cast<LONG>((*options.shot_size)[0]), static_cast<LONG>((*options.shot_size)[1])}
        : options.script_size
            ? SIZE{static_cast<LONG>((*options.script_size)[0]), static_cast<LONG>((*options.script_size)[1])}
        : options.smoke && options.play_test ? SIZE{2560, 1440} : SIZE{};
    av::D3D11Renderer renderer(window.handle(), options.stretched, fixed_size);
    auto& latency = latency_owner.emplace(renderer.device());
    Overlay overlay(renderer, settings.trace_frames);
    std::optional<Menus> menus;
    if (options.use_menus) {
        menus.emplace(options.settings_file, *options.player, options.movement_ruleset);
        if (options.language) {
            menus->set_language(*options.language);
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
    // restart-inplace-v1: on the restart bind the page answers "restart" (no quit and reload); the
    // round is rebuilt here from the last loaded drill with a new seed, keeping map, guns and sounds.
    nlohmann::json host_round_drill;
    nlohmann::json host_watch; // run-replay-v1: the recorded run a "load" with "watch" plays back
    // replay-controls-v1 (16 Dec 2026): Watch controls. Space pause, Left/Right 5 s, Up/Down speed,
    // 0-9 jump to 0-90 %, the restart key back to the start.
    double replay_speed = 1.0;
    bool replay_paused = false;
    std::vector<std::size_t> replay_kills; // kill ticks seen so far (kept over seek rebuilds)
    std::string replay_name;
    std::optional<double> pending_replay_seek; // a host "watch-control" seek, applied at the next input step
    // Cursor control: the mouse is not captured while watching, so keys come from GetAsyncKeyState
    // (window focused only) and the bar takes clicks and drags.
    std::array<bool, 256> replay_keys_held{};
    bool replay_click_held = false, replay_dragging = false;
    int replay_hover = -1;
    std::optional<float> replay_scrub;
    bool host_carry_loadout = false, host_loadout_changed = false, host_inplace_restart = false;
    bool host_inplace_ready = false; // replay-inplace-v1: stop at "ready" instead of playing
    // Host rounds: the host's scene already carries its enemy rank (openVaim's server applies it), so
    // the round plays the scene as sent unless `load` names a rank (off, iron..radiant).
    std::optional<std::string> host_rank_id;
    std::optional<bool> host_easy_aids; // aim-aids-native-v1: the page's Easy test for this round
    std::chrono::steady_clock::time_point host_load_started{};
    nlohmann::json host_timings = nlohmann::json::object();
    bool host_shutdown = false;
    // Set once the shown round window has had the foreground; losing it afterwards (Alt+Tab,
    // a click on another monitor) pauses like Escape, because an owned window always stays
    // above its owner and would cover the host's window otherwise.
    bool host_had_focus = false;
    std::uint64_t dwm_since = 0; // dwm-focus-v1
    std::pair<DWORD, bool> dwm_pid_cache{0, false}; // dwm-focus-v1: last foreground pid checked
    // focus-return-v1 (16 Dec 2026): when the shown round window was last asked for the foreground.
    // A round that never got it (Windows refused) ran without mouse or keyboard and never paused.
    std::uint64_t host_shown_at = 0;
    std::uint64_t host_focus_asked_at = 0;
    const char* host_pause_reason = "escape";
    nlohmann::json host_pause_detail = nlohmann::json::object();
    Microsoft::WRL::ComPtr<ID3D11Texture2D> host_last_frame;
    // start-preview-v1: a loaded host round draws one frozen spawn frame before "ready".
    bool host_ready_shot = false;
    nlohmann::json host_ready_payload;
    UINT host_last_frame_w{};
    UINT host_last_frame_h{};
    const HWND host_owner = reinterpret_cast<HWND>(options.owner_hwnd);
    if (options.host_pipe) {
        host.emplace(*options.host_pipe);
        if (host_owner) {
            if (!IsWindow(host_owner)) throw std::runtime_error("--owner-hwnd is not a window");
            // An owned window without WS_EX_APPWINDOW gets no taskbar button of its own.
            const auto ex = GetWindowLongPtrW(window.handle(), GWL_EXSTYLE);
            SetWindowLongPtrW(window.handle(), GWL_EXSTYLE, ex & ~LONG_PTR(WS_EX_APPWINDOW));
            // owner-after-setup-v1: the owner is set just before "hello". Owned while setup ran
            // (~20 s, no message pump), every activation of the host window waited on this
            // window's thread and the host showed "Not Responding" at app start.
        }
    }
    // display-mode-v1: Settings > Video > Display mode (aim-native-video-v1 "display").
    // 0 Fullscreen = exclusive on the menu's monitor, 1 Windowed fullscreen = monitor-sized borderless (as before),
    // 2 Windowed = the round covers the menu window's client area, which keeps its frame and taskbar.
    std::optional<CaptureMirror> capture_mirror; // capture-mirror-v1
    const auto host_show = [&](int display) {
        const HWND self = window.handle();
        const bool owned = host_owner && IsWindow(host_owner);
        // focus-return-v1: leaving exclusive Fullscreen on Alt+Tab can leave this window minimized;
        // SWP_SHOWWINDOW alone would show it still minimized, so the round never came back.
        if (IsIconic(self)) ShowWindow(self, SW_RESTORE);
        host_shown_at = host_focus_asked_at = GetTickCount64();
        RECT client{};
        if (display == 2 && owned && GetClientRect(host_owner, &client) && client.right > 0 && client.bottom > 0) {
            POINT origin{0, 0};
            ClientToScreen(host_owner, &origin);
            SetWindowPos(self, HWND_TOP, origin.x, origin.y, client.right, client.bottom, SWP_SHOWWINDOW);
            (void)mark_host_fullscreen(self, true, false);
            (void)mark_host_fullscreen(host_owner, true, false);
        } else {
            MONITORINFO info{sizeof(info)};
            const auto monitor = MonitorFromWindow(owned ? host_owner : self, MONITOR_DEFAULTTONEAREST);
            if (GetMonitorInfoW(monitor, &info)) {
                const auto& r = info.rcMonitor;
                SetWindowPos(self, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top,
                             SWP_SHOWWINDOW);
            } else {
                ShowWindow(self, SW_SHOW);
            }
            (void)mark_host_fullscreen(self, true, true);
            if (owned) (void)mark_host_fullscreen(host_owner, true, true);
        }
        // The host just had the user's click, so it may hand over the foreground; attaching to
        // the foreground thread's input covers the cases where Windows would refuse.
        const DWORD me = GetCurrentThreadId();
        const DWORD front = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
        const bool attach = front && front != me && AttachThreadInput(me, front, TRUE);
        SetForegroundWindow(self);
        SetFocus(self);
        if (attach) AttachThreadInput(me, front, FALSE);
        // Carried out by the drawing thread at its next frame (the round may draw on a worker thread).
        renderer.request_exclusive(display == 0);
        if (capture_mirror) capture_mirror->set_active(true);
    };
    // give_focus: hand the foreground to the host (Escape, round end). Not after a focus loss:
    // the player went somewhere else on purpose.
    const auto host_hide = [&](bool give_focus = true) {
        if (capture_mirror) capture_mirror->set_active(false); // before the menu window comes back
        // handback-focus-v1: a hidden window must not keep the mouse (capture or clip), or the
        // host page gets no clicks after the round.
        if (GetCapture() == window.handle()) ReleaseCapture();
        ClipCursor(nullptr);
        // handback-focus-v2: hand the foreground to the host while this window still owns it, then
        // hide. Hiding first let Windows activate the taskbar in between, and it stayed on top.
        // display-mode-v1: leave exclusive fullscreen before the menu comes back.
        renderer.request_exclusive(false);
        if (give_focus && host_owner && IsWindow(host_owner)) SetForegroundWindow(host_owner);
        ShowWindow(window.handle(), SW_HIDE);
    };
    av::asset_trace::Ticket controls_trace, agent_trace;
    std::array<av::asset_trace::Ticket, 3> model_trace{};
    std::optional<av::sim::AgentId> last_trace_agent;
    std::string expected_arms;
    int last_trace_slot = -1;
    auto selection_started = av::asset_trace::now();
    bool menu_timed = false;
    av::RoundPriority priority;
    av::ViewAngles view;
    Results results(settings.trace_frames);
    std::unique_ptr<av::StaticMap> map;
    GunLight gun_light; // of the map `gun_light_map`
    std::string gun_light_map;
    std::string loaded_map;
    std::optional<FreeCamera> free_camera;
    bool body_preview = false, preview_key_down = false;
    av::MapEnvironment map_environment;
    av::MapDrawStats map_stats;
    av::SceneTarget scene;
    // Black bars: the game frame (world and HUD) as its own texture, placed between the bars.
    Microsoft::WRL::ComPtr<ID3D11Texture2D> frame_texture;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> frame_view;
    UINT frame_texture_w{}, frame_texture_h{};
    // The game frame drawn last, for the buy menu's mouse test (x, y, width, height).
    std::array<std::atomic<float>, 4> shown_frame{};
    std::array<unsigned, 2> scene_size{};
    std::shared_ptr<av::Viewmodel> viewmodel;
    struct SlotLoadStatus {
        bool fell_back = false;
        std::string error;
    };
    std::array<std::shared_ptr<av::Viewmodel>, 3> slot_viewmodels;
    std::array<DrillSkin, 3> slot_skins;
    // Byte-limited warm gun models; an active slot or queued draw owns its own reference.
    assets::WarmCache<av::Viewmodel> buy_cache;
    using Gun = std::shared_ptr<av::Viewmodel>;
    std::array<assets::SlotTransition<Gun>, 3> transitions;
    std::array<DrillSkin, 3> pending_skins;
    std::array<std::string, 3> slot_weapons;
    struct WarmGun {
        std::string key, weapon, selected;
        AgentParts parts;
        av::asset_trace::Clock::time_point queued;
    };
    const auto warm_key = [](std::string_view weapon, std::string_view selected) {
        return std::string(weapon) + "|" + std::string(selected);
    };
    std::map<std::string, std::string> resolved_warm_keys;
    std::optional<av::sim::AgentId> planned_agent;
    decltype(UiPreferences::skins) planned_skins;
    assets::WarmQueue<WarmGun> warm_queue;
    std::vector<std::string> recent_buys;
    auto direct_guns = std::make_shared<av::AssetFlight<std::string, av::Viewmodel>>();
    auto active_loads = std::make_shared<std::atomic<unsigned>>(0);
    struct PriorityGuard {
        std::atomic<unsigned>& count;
        explicit PriorityGuard(std::atomic<unsigned>& v) : count(v) { ++count; }
        ~PriorityGuard() { --count; }
    };
    const auto buy_cache_key = [](const DrillSkin& skin) {
        return av::path_text(skin.pack) + "|" + skin.id + "|" + std::to_string(skin.level);
    };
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
    std::optional<DrillAudio> audio;
    unsigned finisher_heard = 0; // last DrillSession finisher event whose sound played
    const av::Viewmodel* cracks_of = nullptr; // gun whose skin breaks (skin_state::Meter::Crack) are counted
    unsigned cracks_heard = 0;
    const bool playback = options.capture && !options.smoke && !options.play_test &&
                          !options.latency_report;
    std::optional<DrillDraw> drill_draw;
    std::optional<AbilityWorldFx> ability_world_fx; // ability-world-fx-v1
    std::optional<AgentWorldFx> agent_world_fx; // agent-world-fx-v1
    std::optional<StudioSky> studio_sky; // studio-sky-native-v1
    std::optional<BladeStormVfx> bladestorm_vfx; // jett-ult-v1
    std::optional<TourDeForceVfx> tourdeforce_vfx; // tourdeforce-vfx-v1
    std::optional<ContrailVfx> contrail_vfx; // contrail-v1
    std::optional<av::finisher::Player> finishers; // skin-finishers-v1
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
        viewmodel = std::make_shared<av::Viewmodel>(renderer.device(), pack, root, viewmodel_id(pack, options.viewmodel));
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
    std::atomic_bool death_captured = false;

    const auto draw = [&](Frame& frame) {
        // String views must refer to the final, render-thread-owned frame after queue moves.
        if (!frame.agents.empty() && frame.agents.back().local_player) {
            frame.agents.back().weapon = frame.player_weapon;
            frame.agents.back().skin = frame.kill_skin;
        }
        if (frame.preview_eye) frame.map_camera.eye = *frame.preview_eye;
        // settings-forward-v1: same source as player_settings() (defined further down).
        static const PlayerSettings draw_defaults;
        const PlayerSettings& draw_settings = menus ? menus->settings()
            : (options.player ? *options.player : draw_defaults);
        // port: app/site/next/js/BiMsX6Xn.js (r_ = zb(window aspect, resolution aspect,
        // aspectMethod, screenScaling)) and the Hwnlm6zD.js game shell (screen_layout.hpp).
        const auto client = renderer.client_size();
        const double window_aspect = client.cx > 0 && client.cy > 0
            ? double(client.cx) / client.cy : screen_aspect_16_9;
        const bool fixed_resolution = draw_settings.resolution_width && draw_settings.resolution_height;
        // --stretched (tests): the old fixed 4:3 back buffer with an unstretched crosshair.
        const auto screen = options.stretched ? ScreenLayout{1., 1., 4. / 3., .75, 1.}
            : screen_layout(window_aspect, fixed_resolution
                ? double(draw_settings.resolution_width) / draw_settings.resolution_height
                : window_aspect, draw_settings.aspect_method, draw_settings.screen_scaling);
        renderer.set_width_scale(options.stretched ? 1. : applied_hud_stretch(screen));
        if (options.threaded) {
            renderer.wait_for_frame();
        }
        if (!renderer.resize()) {
            if (!frame.script_shots.empty()) {
                throw std::runtime_error("Render target unavailable for script shot");
            }
            return;
        }
        marker(frame, FrameStep::render_submit_start, LatencyMarker::render_submit_start);
        frame.trace.record(FrameStep::render);
        auto video = options.map_video;
        const int aa = menus ? menus->settings().anti_aliasing : options.anti_aliasing.value_or(0);
        const auto split_effect = menus
            ? video_split_effect(video_split_settings(menus->settings()))
            : VideoSplitEffect{};
        if (menus) {
            video.samples = av::aa_samples(aa);
            video.anisotropy = menus->settings().anisotropic_filtering;
            video.valorant_lighting |= menus->settings().valorant_lighting;
            video.skybox = video.skybox && menus->settings().skybox;
            video.ssao &= menus->settings().ssao;
            video.map_vfx &= menus->settings().map_vfx;
            video.map_vfx_density = menus->settings().map_vfx_density;
            video.point_lamps = split_effect.point_lamps;
            video.spot_lamps = split_effect.spot_lamps;
            video.flat_textures = split_effect.flat_textures;
            video.map_culling = split_effect.map_culling;
        }
        auto layout = render_scale_layout(renderer.width(), renderer.height(),
            menus ? menus->settings().render_scale : render_scale_default);
        // The game frame in the back buffer (the rest is black bars) and the 3D size: the
        // web canvas is the frame times the render scale, or the chosen resolution's height,
        // drawn with the camera aspect (Hwnlm6zD.js shell, ChJ6FlD4.js canvas size).
        const float frame_w = std::max(1.f, std::round(float(renderer.width() * screen.width)));
        const float frame_h = std::max(1.f, std::round(float(renderer.height() * screen.height)));
        const D3D11_VIEWPORT game_frame{std::floor((renderer.width() - frame_w) / 2),
                                        std::floor((renderer.height() - frame_h) / 2),
                                        frame_w, frame_h, 0, 1};
        if (!options.stretched) {
            // graphics-preset-v1: the render scale (Graphics preset) also scales a chosen
            // resolution; the web ignores it there, but then the preset did nothing.
            const double scale = clamp_render_scale(menus ? menus->settings().render_scale
                                                          : render_scale_default);
            const double scene_h = fixed_resolution
                ? draw_settings.resolution_height * screen.height * scale
                : frame_h * scale;
            layout.scene_height = std::max(1u, unsigned(std::lround(scene_h)));
            layout.scene_width = std::max(1u, unsigned(std::lround(scene_h * screen.camera_aspect)));
        }
        // port: app/site/next/js/Dc2Dm9E6.js:2 (renderSize) @91eb5be. The 3D
        // scene draws at the scaled size and finish upscales it to the full back
        // buffer, so the HUD, crosshair and menus below stay at native size.
        scene.reset(renderer.device(), layout.scene_width, layout.scene_height, video.samples, aa == 1);
        video.samples = 1;
        if (drill_draw) {
            drill_draw->set_blood_anchors(frame.blood_anchors);
        }
        std::optional<std::array<float, 3>> muzzle_view;
        std::array<std::optional<std::array<float, 3>>, 5> knife_views;
        // Cosmetic only: never feed the old model a shot, inspect or reload for the bought gun.
        auto idle_arms = [&] {
            av::ViewmodelInput pose{};
            pose.streaming_arms = true;
            pose.seconds = frame.weapon.seconds;
            pose.left_handed = frame.weapon.left_handed;
            pose.player_arms = frame.weapon.player_arms;
            pose.hidden = frame.weapon.hidden;
            pose.ability_kit = frame.weapon.ability_kit;
            pose.ability_clip = frame.weapon.ability_clip;
            pose.ability_clip_time = frame.weapon.ability_clip_time;
            pose.ability_clip_weight = frame.weapon.ability_clip_weight;
            pose.team_tint = frame.weapon.team_tint;
            pose.tint_enabled = frame.weapon.tint_enabled;
            pose.kayo_arms_enabled = frame.weapon.kayo_arms_enabled;
            pose.fov_horizontal = frame.weapon.fov_horizontal;
            return pose;
        };
        if (frame.viewmodel && frame.hud.scope == 0 && frame.arms_placeholder) {
            frame.viewmodel->prepare(idle_arms());
        }
        if (frame.viewmodel && frame.hud.scope == 0 && !frame.arms_placeholder) {
            const float aspect = static_cast<float>(screen.camera_aspect);
            const float tan_h = std::tan(frame.map_camera.fov_16_9 * 3.14159265f / 360.f);
            frame.weapon.ads_hud_projection = aspect / tan_h;
            frame.viewmodel->prepare(frame.weapon);
            muzzle_view = frame.viewmodel->muzzle_view_position();
            // ads-crosshair-follow-v1: ads-session.mjs offsets() project(adsReticleQ, 1, world fov).
            frame.hud.offset_x = frame.hud.offset_y = 0.f;
            if (const auto d = frame.viewmodel->ads_reticle_direction(); d && (*d)[2] < -1e-6f) {
                frame.hud.offset_x = (*d)[0] / -(*d)[2] / tan_h / 2.f;
                frame.hud.offset_y = -(*d)[1] / -(*d)[2] / (tan_h / aspect) / 2.f;
            }
            for (unsigned i = 0; i < 5; ++i) {
                knife_views[i] = frame.viewmodel->knife_marker_view_position(i);
            }
        }
        if (frame.viewmodel && frame.viewmodel->tracer_color()) {
            const auto& own = *frame.viewmodel->tracer_color();
            for (auto& tracer : frame.tracers) {
                if (tracer.beam_alpha < 0 || tracer.shooter) continue;
                tracer.beam_from = av::sim::Vec3{own.from.x, own.from.y, own.from.z};
                tracer.beam_to = av::sim::Vec3{own.to.x, own.to.y, own.to.z};
                tracer.beam_half_width = own.half_width;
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
                             frame.fx_seconds, frame.agents, frame.tracers, frame.decals,
                             frame.flash_throws,
                             frame.flash_rules ? *frame.flash_rules : empty_flash, frame.blind,
                             frame.bursts, video.anisotropy, video.ssao,
                             frame.blood_impacts, frame.effects_epoch,
                             frame.head_wall_lines ? std::span<const HeadWallLine>{*frame.head_wall_lines}
                                                   : std::span<const HeadWallLine>{},
                             frame.player_floor, {}, draw_settings.target_pulse,
                             parse_hex_rgb(draw_settings.ball_color), // settings-forward-v1
                             drill ? drill->block_colors()
                                   : std::span<const std::optional<BlockSurface>>{},
                             frame.agent_seconds,
                             drill ? drill->crate_occluders() : std::span<const CrateOccluder>{},
                             drill && !map ? drill->studio_light() : nullptr, frame.drill_seconds,
                             frame.shape_colors);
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
                    // jett-shell-hide-v1: OkAdunfX.js b.apply(aimPlayerSmoke.ready ? zones [] : zones);
                    // the shell only stands in until the real cloud is loaded. Arena drills pass no
                    // depth here, so it tests against the arena's own (smoke-arena-depth-v1).
                    auto shell_state = drill->round().ability_state();
                    if (agent_smoke && agent_smoke->ready("jett", "enemy"))
                        for (auto& zone : shell_state.cloudburst.zones) zone.bornTick = -1; // no zone
                    ability_world_fx->draw(renderer.context(), target, depth ? depth : drill_draw->depth_view(),
                                           w, h, frame.map_camera, frame.drill_seconds,
                                           static_cast<std::int64_t>(drill->round().tick()),
                                           shell_state, drill->round().cloudburst_rules());
                }
                // agent-world-fx-v1: Iso shield orb/bar and bot shield, Raze satchel/blast/rocket.
                // raze-bot-fx-v1: COUNTER RAZE ULT bot's packs, blasts, rocket and launcher.
                RazeBotFx raze_bot;
                raze_bot.fx = drill->round().raze_intercept_fx();
                if (raze_bot.fx.actorId) {
                    for (const auto& bot : drill->bots()) {
                        if (bot.id != raze_bot.fx.actorId || !bot.alive) continue;
                        raze_bot.launcher = bot.razeLauncher;
                        raze_bot.gun_clip = bot.razeGunClip;
                        raze_bot.gun_time = bot.razeGunTime;
                        raze_bot.body = bot.position + bot.offset; // raze-bot-anim-v2
                        if (drill_draw->has_agents()) {
                            if (const auto hand = drill_draw->agents().hand(bot.id)) {
                                DirectX::XMFLOAT4X4 m{};
                                std::memcpy(&m, glm::value_ptr(*hand), sizeof(m));
                                raze_bot.hand = m;
                            }
                        }
                    }
                }
                if (agent_world_fx) {
                    // iso-arena-native-v1: Studio drills test against the drill's own depth too, so the
                    // Iso shield hides behind the Kill Contract covers.
                    agent_world_fx->draw(renderer.context(), target,
                                         depth ? depth : drill_draw->depth_view(), w, h, frame.map_camera,
                                         frame.drill_seconds,
                                         static_cast<std::int64_t>(drill->round().tick()),
                                         drill->round().ability_state(), drill->round().bots(),
                                         raze_bot.fx.actorId ? &raze_bot : nullptr);
                }
                // jett-ult-v1: Blade Storm world knife trails and wind swirl.
                if (bladestorm_vfx) {
                    std::vector<JettEffect> effects;
                    const auto& state = drill->round().ability_state();
                    if (frame.viewmodel && state.enabled && state.agent == av::sim::AgentId::jett) {
                        const auto& clip = frame.weapon.ability_clip;
                        const float t = frame.weapon.ability_clip_time;
                        if (clip.starts_with("dash") && t < .45f) {
                            const float a = .35f * (1.f - t/.45f);
                            effects.push_back({"JettDashSplinemeshesLEFT_01", "Windril_TFX", t, -.45f, .16f, a});
                            effects.push_back({"JettDashSplinemeshesRIGHT_01", "Windril_TFX", t, .45f, .16f, a});
                        } else if (clip == "updraft" && t < .6f) {
                            const float a = .45f * (1.f - t/.6f);
                            for (float side : {-.25f,.25f})
                                effects.push_back({"WushuQ_1P_HandPathA", "JettHandWindLines", t, side, .11f, a});
                            effects.push_back({"WushuQ_Hemisphere_PlanarUV", "WindBlast_TFX", t, 0, .6f, a});
                        }
                        if (state.cloudburst.phase == 2) {
                            const float age = static_cast<float>((drill->round().tick() - state.cloudburst.since) * av::sim::tick_seconds);
                            const auto ball = ability_world_fx ? ability_world_fx->ball_center() : state.cloudburst.position;
                            effects.push_back({"Swirl_Jett", "Wushu_4_WindShape_TFX", age, 0, .15f, .6f, ball, true});
                            effects.push_back({"TwistCylinder", "SmokeStream_9x2_TFX", age, 0, .04f, .3f, ball, true});
                        }
                        if (state.bladestormActive && clip.empty()) {
                            const auto age = frame.weapon.equip_seconds;
                            if (age >= 0 && age < .75f)
                                effects.push_back({"Wushu_X_1p_FanOut","Wushu_X_BladeTwirl_TFX",age,0,.004f,.3f*(1-age/.75f)});
                            const float shot = frame.weapon.fire_seconds;
                            if (shot >= 0 && shot < .2f)
                                effects.push_back({"Wushu_X_1P_TwirlTrail","Wushu_Swoosh_TFX",shot,0,.004f,.35f*(1-shot/.2f)});
                            const float kill = frame.weapon.elimination_seconds;
                            if (frame.weapon.bladestorm_burst && shot >= 0 && shot < .2f)
                                effects.push_back({"WushuQ_Hemisphere_PlanarUV", "WindBlast_TFX", shot, 0, .5f, .3f*(1-shot/.2f)});
                            if (!frame.weapon.bladestorm_burst && shot >= 0 && shot < .6f && kill >= 0 && kill < .25f)
                                effects.push_back({"Wushu_X_1p_FanOut", "Wushu_X_BladeTwirl_TFX", kill, 0, .004f, .3f*(1-kill/.25f)});
                        }
                    }
                    for (const auto& actor : frame.agents) {
                        if (actor.first_person || actor.look != "jett" || !actor.equipping ||
                            actor.weapon != "bladestorm" || actor.cast_seconds > 1.f) continue;
                        // ABTP_Wushu_S0_X_Equip carries the particle notify on the prop.
                        const float age = actor.cast_seconds - (actor.quick_equip ? 0.f : .028046556f);
                        if (age < 0.f) continue;
                        for (auto shape : {"Wushu_X_3p_EquipShape", "Wushu_X_3p_EquipShape_A"})
                            effects.push_back({shape, "Wushu_X_BladeTwirl_TFX", age, 0, .01f,
                                .3f*(1-age), av::sim::Vec3(actor.position), true});
                    }
                    std::vector<BladeStormTrail> blade_trails;
                    for (const auto& tracer : frame.tracers) {
                        if (tracer.bladestorm) {
                            blade_trails.push_back({tracer.start, tracer.end, tracer.seconds,
                                                    tracer.blade_burst});
                        }
                    }
                    if (!blade_trails.empty() || !effects.empty()) {
                        bladestorm_vfx->draw(renderer.context(), target, depth, w, h,
                                             frame.map_camera, blade_trails, frame.drill_seconds, effects);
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
                // skin-finishers-v1: the victim's effects, on the clock of its body.
                if (finishers) {
                    finishers->draw(renderer.context(), target, depth ? depth : drill_draw->depth_view(), w, h,
                                    frame.map_camera, static_cast<double>(av::monotonic_ns()) / 1e9);
                }
                // agent-smoke-v1: the real VALORANT Cloudburst cloud on top of the shell
                // (OkAdunfX.js createPlayerSmokeNodes: id player-jett-<born>, y - .65, team enemy).
                if (agent_smoke) {
                    std::vector<SmokeNode> smoke_nodes;
                    const auto& abilities = drill->round().ability_state();
                    if (abilities.agent == av::sim::AgentId::jett && abilities.enabled) {
                        agent_smoke->warm(renderer.context(), "jett", "enemy"); // first-use-warm-v1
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
                    // copycat-smoke-native-v1: copycat Cloudbursts get the same real cloud as yours
                    // (OkAdunfX.js __aimCopycatZones joins them to your zones, team enemy).
                    for (const auto& smoke : drill->round().copycat_smokes()) {
                        agent_smoke->warm(renderer.context(), "jett", "enemy");
                        SmokeNode node;
                        node.id = "copycat-jett-" + std::to_string(smoke.owner) + "-" + std::to_string(smoke.bornTick);
                        node.agent = "jett";
                        node.team = "enemy";
                        node.at = double(smoke.bornTick) * av::sim::tick_seconds;
                        node.position = {float(smoke.position.x), float(smoke.position.y - .65),
                                         float(smoke.position.z)};
                        smoke_nodes.push_back(std::move(node));
                    }
                    // drill-smoke-cloud-v1: the drill's smoke props (Omen and the other agents) get
                    // the same real cloud (OkAdunfX.js y0(F.props); team pC: "ally" else "enemy").
                    const auto& extras = drill->drill_file().doc.extras;
                    if (const auto props = extras.find("props");
                        props != extras.end() && props->is_array()) {
                        for (const auto& prop : *props) {
                            if (!prop.is_object() || prop.value("kind", std::string()) != "smoke") continue;
                            if (prop.value("agent", std::string()) == "cypher") continue;
                            const auto at = prop.find("position");
                            if (at == prop.end() || !at->is_object()) continue;
                            SmokeNode node;
                            node.id = "prop-" + prop.value("id", std::to_string(smoke_nodes.size()));
                            node.agent = prop.value("agent", std::string());
                            node.team = prop.value("team", std::string()) == "ally" ? "ally" : "enemy";
                            node.at = std::max(0.0, prop.value("at", 0.0));
                            node.life = prop.value("life", 0.0);
                            node.position = {at->value("x", 0.f), at->value("y", 0.f), at->value("z", 0.f)};
                            smoke_nodes.push_back(std::move(node));
                        }
                    }
                    // Same clock as the zones' bornTick.
                    // smoke-arena-depth-v1: arena drills pass no depth here; the arena's own depth.
                    agent_smoke->draw(renderer.context(), target, depth ? depth : drill_draw->depth_view(),
                                      w, h, frame.map_camera,
                                      double(drill->round().tick()) * av::sim::tick_seconds,
                                      smoke_nodes);
                }
                if (agent_world_fx) {
                    std::vector<CypherCageProp> cypher_cages;
                    const auto& extras = drill->drill_file().doc.extras;
                    if (const auto props = extras.find("props");
                        props != extras.end() && props->is_array()) {
                        for (const auto& prop : *props) {
                            if (!prop.is_object() || prop.value("kind", std::string()) != "smoke") continue;
                            if (prop.value("agent", std::string()) != "cypher") continue;
                            const auto at = prop.find("position");
                            if (at == prop.end() || !at->is_object()) continue;
                            cypher_cages.push_back({{at->value("x", 0.0), at->value("y", 0.0), at->value("z", 0.0)},
                                                    std::max(0.0, prop.value("at", 0.0)),
                                                    prop.value("life", 0.0)});
                        }
                    }
                    if (!cypher_cages.empty()) {
                        agent_world_fx->draw_cypher_cages(
                            renderer.context(), target, depth ? depth : drill_draw->depth_view(),
                            w, h, frame.map_camera,
                            double(drill->round().tick()) * av::sim::tick_seconds, cypher_cages);
                    }
                }
                // xray-overlay-v1: revealed bodies stay visible through smokes and the Cyber Cage.
                if (drill_draw) drill_draw->agents().draw_xray_overlay(renderer.context(), target, w, h);
            }
        };
        if (map) {
            map_stats = map->draw(renderer.context(), scene.target(), layout.scene_width,
                                   layout.scene_height, frame.map_camera, map_environment,
                                   video, options.pvs && video.map_culling, -1,
                                   drill_draw ? av::MapOpaquePass(draw_shapes) : av::MapOpaquePass{});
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
        // flash-fx-v1: web draws the flash particles and Reyna nearsight in the world overlay
        // (OkAdunfX.js setWorldOverlay ... d.render), before the gun, so the gun stays on top;
        // items behind walls are skipped like Lm.apply (sight line camera -> item).
        if (drill_draw && frame.flash_rules && !frame.flash_throws.empty()) {
            const av::sim::ProjectileWorld* sight = drill ? drill->camera_world() : nullptr;
            drill_draw->draw_flash_particles(
                renderer.context(), scene.target(), layout.scene_width, layout.scene_height,
                frame.map_camera, frame.drill_seconds, frame.flash_throws, *frame.flash_rules,
                frame.nearsight, [sight](av::sim::Vec3 from, av::sim::Vec3 to) {
                    return sight && !sight->sight_clear(from, to);
                });
        }
        if (frame.viewmodel && frame.hud.scope == 0) {
            auto weapon = frame.arms_placeholder ? idle_arms() : frame.weapon;
            weapon.world_camera = frame.map_camera; // muzzle-port-v1
            weapon.anisotropy = video.anisotropy;
            weapon.valorant_lighting = video.valorant_lighting;
            weapon.glow_level = menus ? menus->settings().weapon_glow : -1;
            if (map && video.valorant_lighting) {
                if (gun_light_map != loaded_map) {
                    gun_light = GunLight::load(av::executable_folder(), loaded_map);
                    gun_light_map = loaded_map;
                }
                const auto& eye = frame.map_camera.eye;
                weapon.spot_light = gun_light.follow({eye[0], eye[1], eye[2]}, weapon.seconds);
                weapon.map_lighting = map->viewmodel_lighting(frame.map_camera, map_environment, video);
            }
            frame.viewmodel->draw(renderer.context(), scene.target(), layout.scene_width,
                                  layout.scene_height, weapon);
        }
        // Black bars: the world and the HUD draw into the game frame only; the window keeps
        // the menus and the performance counter.
        const bool barred = game_frame.Width < float(renderer.width()) ||
                            game_frame.Height < float(renderer.height());
        ID3D11RenderTargetView* hud_target = renderer.target();
        unsigned hud_w = renderer.width(), hud_h = renderer.height();
        shown_frame[0] = game_frame.TopLeftX;
        shown_frame[1] = game_frame.TopLeftY;
        shown_frame[2] = barred ? game_frame.Width : 0.f;
        shown_frame[3] = barred ? game_frame.Height : 0.f;
        if (barred) {
            const auto fw = static_cast<UINT>(game_frame.Width);
            const auto fh = static_cast<UINT>(game_frame.Height);
            if (!frame_view || frame_texture_w != fw || frame_texture_h != fh) {
                frame_view.Reset();
                frame_texture.Reset();
                const D3D11_TEXTURE2D_DESC desc{fw, fh, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                    D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0};
                if (FAILED(renderer.device()->CreateTexture2D(&desc, nullptr, &frame_texture)) ||
                    FAILED(renderer.device()->CreateRenderTargetView(frame_texture.Get(), nullptr,
                                                                     &frame_view))) {
                    throw std::runtime_error("Create game frame texture");
                }
                frame_texture_w = fw;
                frame_texture_h = fh;
            }
            hud_target = frame_view.Get();
            hud_w = fw;
            hud_h = fh;
            scene.finish(renderer.context(), hud_target, frame.fade);
        } else {
            scene.finish(renderer.context(), renderer.target(), frame.fade, &game_frame);
        }
        // port: app/site/next/js/Bhns2eNL.js (the wash fades for 0.05 s after the blind).
        // The web draws the whiteout over the 3D canvas (world + gun); the crosshair and HUD
        // are page elements on top of it, so draw it before them.
        if (drill_draw && frame.flash_rules && !frame.combat_report && frame.fade == 0 &&
            frame.blind.from >= 0) {
            const double age = frame.drill_seconds - frame.blind.from;
            if (age >= 0 && age < frame.blind.seconds + .05) {
                drill_draw->draw_blind(renderer.context(), hud_target,
                                       hud_w, hud_h, frame.map_camera,
                                       frame.blind.source, frame.drill_seconds, age,
                                       frame.blind.seconds, draw_settings.flash_look,
                                       draw_settings.flash_soft_luma, frame.blind.agent);
            }
        }
        if (crosshair && !frame.combat_report && frame.fade == 0 && !frame.preview_shot) {
            auto hud = frame.hud;
            hud.stretch = static_cast<float>(screen.stretch_x);
            hud.movement_error_px *= hud_h;
            hud.firing_error_px *= hud_h;
            crosshair->draw(renderer.context(), hud_target, hud_w,
                            hud_h, profile, hud);
        }
        if (ingame_hud && frame.ingame_hud.active && frame.fade < 1 && !frame.preview_shot) {
            ingame_hud->draw(renderer.context(), hud_target, hud_w,
                             hud_h, frame.ingame_hud);
        }
        // player-death-cam-v2: no Combat Report panel over the death camera; the report still marks
        // the player as dead (no crosshair, flash or kill banner above).
        if (kill_banner && frame.kill_banner && !frame.combat_report && frame.fade < 1) {
            kill_banner->draw(renderer.context(), hud_target, hud_w,
                              hud_h, frame.kills, frame.fx_seconds,
                              frame.kill_skin);
        }
        if (barred) {
            const float black[]{0, 0, 0, 1};
            renderer.context()->ClearRenderTargetView(renderer.target(), black);
            Microsoft::WRL::ComPtr<ID3D11Resource> back;
            renderer.target()->GetResource(&back);
            renderer.context()->CopySubresourceRegion(back.Get(), 0,
                static_cast<UINT>(game_frame.TopLeftX), static_cast<UINT>(game_frame.TopLeftY), 0,
                frame_texture.Get(), 0, nullptr);
        }
        // S42 performance counter: player choice, shown only while a round runs.
        const int frame_meter = frame.preview_shot ? 0 : menus ? menus->settings().performance_counter : 1;
        overlay.draw(renderer, latency, results.last_frame_ms, frame.dx, frame.dy,
                     frame.network_stats, frame.damage_angle, frame_meter,
                     // web-frame-meter-v1: minimap bottom in CSS px (.al-minimap top 30 + size).
                     frame.ingame_hud.active && !frame.ingame_hud.blinded
                         ? 30.f + static_cast<float>(std::clamp(frame.ingame_hud.web_minimap.size, 140, 320))
                         : 0.f);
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
        for (const auto& shot_path : frame.script_shots) {
            auto temporary = shot_path;
            temporary += L".tmp";
            save_render_target_png(temporary, renderer.device(), renderer.context(), renderer.target());
            std::filesystem::rename(temporary, shot_path);
        }
        if (host && renderer.target()) {
            Microsoft::WRL::ComPtr<ID3D11Resource> back;
            renderer.target()->GetResource(&back);
            Microsoft::WRL::ComPtr<ID3D11Texture2D> back_tex;
            if (SUCCEEDED(back.As(&back_tex))) {
                D3D11_TEXTURE2D_DESC desc{};
                back_tex->GetDesc(&desc);
                if (!host_last_frame || host_last_frame_w != desc.Width || host_last_frame_h != desc.Height) {
                    host_last_frame.Reset();
                    desc.Usage = D3D11_USAGE_DEFAULT;
                    desc.BindFlags = 0;
                    desc.CPUAccessFlags = 0;
                    desc.MiscFlags = 0;
                    if (SUCCEEDED(renderer.device()->CreateTexture2D(&desc, nullptr, &host_last_frame))) {
                        host_last_frame_w = desc.Width;
                        host_last_frame_h = desc.Height;
                    }
                }
                if (host_last_frame) {
                    renderer.context()->CopyResource(host_last_frame.Get(), back_tex.Get());
                }
                if (capture_mirror && !frame.preview_shot) {
                    capture_mirror->submit(renderer.context(), back_tex.Get());
                }
            }
        }
        marker(frame, FrameStep::render_submit_end, LatencyMarker::render_submit_end);
        marker(frame, FrameStep::present_start, LatencyMarker::present_start);
        frame.trace.record(FrameStep::present);
        const bool visible = renderer.present(options.vsync);
        marker(frame, FrameStep::present_end, LatencyMarker::present_end);
        if (visible && !frame.preview_shot) {
            bool checkpoint = frame.controls && frame.controls->presented();
            if (frame.viewmodel && frame.hud.scope == 0 && !frame.weapon.hidden) {
                if (frame.shown_model && frame.shown_model->presented()) checkpoint = true;
                if (frame.shown_agent && frame.viewmodel->shows_player_arms(frame.weapon.player_arms) &&
                    frame.shown_agent->presented()) checkpoint = true;
            }
            if (checkpoint) assets::report_memory(renderer.device());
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
            audio->set_volume(player_settings().volume,
                game_world_gain(player_settings(), menus ? menus->ui_prefs().sfx_volume : 1.f));
            audio->set_feedback_sounds(player_settings().hit_sound, player_settings().kill_sound);
            audio->set_kill_volume(player_settings().kill_volume);
            audio->set_hit_kit(player_settings().hit_kit); // hit-kit-v1 // settings-forward-v1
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
        renderer.apply_exclusive(); // display-mode-v1: nobody else draws now
    };
    // display-mode-v1: background viewmodel jobs get a stand-in render target with the window target's
    // description, never the live one (a Fullscreen switch rebuilds the swap chain under them).
    const auto stand_in_target = [&]() -> Microsoft::WRL::ComPtr<ID3D11RenderTargetView> {
        // Same description as the swap chain's back buffer (module.cpp create_swapchain).
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> view;
        D3D11_TEXTURE2D_DESC desc{std::max(renderer.width(), 1u), std::max(renderer.height(), 1u), 1, 1,
                                  DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_DEFAULT,
                                  D3D11_BIND_RENDER_TARGET};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        if (SUCCEEDED(renderer.device()->CreateTexture2D(&desc, nullptr, &texture))) {
            (void)renderer.device()->CreateRenderTargetView(texture.Get(), nullptr, &view);
        }
        return view;
    };
    // agent-key-v1 (16 Dec 2026): the agent picker key is Settings > Controls > Training "Change agent"
    // (agentPicker, N by default); players who use N for inspect in VALORANT can move it.
    hud_key_print = av::key_print; // physical-keys-v1
    const auto agent_keys = [&]() -> std::vector<unsigned> {
        std::vector<unsigned> keys;
        if (menus && menus->settings().binds.contains("agentPicker")) {
            for (const auto& key : menus->settings().binds.at("agentPicker"))
                if (key.is_number_integer() && key.get<long long>() > 0) keys.push_back(key.get<unsigned>());
            return keys;
        }
        return {unsigned('N')};
    };
    const auto agent_key_held = [&] {
        return std::ranges::any_of(agent_keys(), [](unsigned vk) { return av::physical_key_down(vk); });
    };
    const auto agent_key_pressed = [&](const auto& edges) {
        const auto keys = agent_keys();
        return std::ranges::any_of(edges, [&](const av::KeyEdge& edge) {
            return edge.down && std::ranges::find(keys, edge.key) != keys.end();
        });
    };
    const auto active_ui_prefs = [&]() -> UiPreferences {
        if (options.output && options.play_test) {
            const auto path = ui_preferences_path(*options.output);
            return std::filesystem::exists(path) ? load_ui_preferences(path) : UiPreferences{};
        }
        return menus->ui_prefs();
    };
    const auto skin_matches_weapon = [&](std::string_view weapon, std::string_view selected) {
        const auto* local = av::custom_skins::find(selected);
        return assets::skin_selection_matches_weapon(weapon, selected, catalog.weapons,
                                                      local ? std::string_view(local->weapon) : std::string_view{});
    };
    const auto selected_skin = [&](const UiPreferences& prefs, std::string_view weapon) {
        auto selected = assets::normalize_skin_selection(prefs.equipped_skin(weapon));
        if (assets::stock_skin_selection(selected, weapon) || !skin_matches_weapon(weapon, selected)) selected.clear();
        return selected;
    };
    // A cold slot and an explicit buy may overlap an old round. Publish a prepared model by key.
    const auto load_ready_gun = [&](const DrillSkin& skin) {
        return direct_guns->get(buy_cache_key(skin), [&] {
            auto built = std::make_shared<av::Viewmodel>(renderer.device(), skin.pack, root, skin.id);
            built->prepare(stand_in_target().Get(), renderer.width(), renderer.height());
            return built;
        }, "gun");
    };
    // port: app/collection.js (equipped skin per weapon) @f74986c
    // port: app/site/aim-viewmodel/knife.equip.json (melee draw) @f74986c
    const auto preload_slot_viewmodels = [&](auto&& slot_weapon_fn, auto&& skin_key_fn,
                                             auto&& viewmodel_weapon_fn, int active_slot,
                                             const UiPreferences& preferences, int only_slot = -1) {
        PriorityGuard foreground(*active_loads);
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
                if (!drill_skin.pack.empty())
                    buy_cache.put(buy_cache_key(drill_skin), viewmodel);
                viewmodel->prepare(stand_in_target().Get(), renderer.width(), renderer.height()); // display-mode-v2: never the live target off the drawing thread
                continue;
            }
            const auto preference = skin_key_fn(slot);
            const auto selected = selected_skin(preferences, preference);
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
                            kept_skins[k] == candidate) {
                            slot_viewmodels[slot] = kept_viewmodels[k];
                            break;
                        }
                    }
                }
                if (!slot_viewmodels[slot]) {
                    const auto key = buy_cache_key(candidate);
                    slot_viewmodels[slot] = buy_cache.get(key);
                }
                if (!slot_viewmodels[slot]) slot_viewmodels[slot] = load_ready_gun(candidate);
                buy_cache.put(buy_cache_key(candidate), slot_viewmodels[slot]);
                slot_viewmodels[slot]->prepare(stand_in_target().Get(), renderer.width(), renderer.height()); // display-mode-v2: never the live target off the drawing thread
            };
            try {
                load_slot_pack(skin);
            } catch (const std::exception& error) {
                if ((options.play_test && !options.script) || !options.viewmodel.empty()) {
                    throw;
                }
                av::log(av::LogLevel::warning,
                        std::format("Viewmodel pack {} failed to load for slot {}: {}",
                                    av::path_text(skin.pack), slot, error.what()));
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
                                            av::path_text(fallback.pack), slot, fallback_error.what()));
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
                loaded->prepare(stand_in_target().Get(), renderer.width(), renderer.height()); // display-mode-v2: never the live target off the drawing thread
            } catch (const std::exception& error) {
                av::log(av::LogLevel::warning, std::format("Ability viewmodel {} failed to load: {}",
                                                           av::path_text(skin.pack), error.what()));
                loaded.reset();
            }
        } else {
            av::log(av::LogLevel::warning, std::format("No viewmodel pack for ability weapon {}", id));
        }
        ability_viewmodels[id] = loaded;
        return loaded;
    };
    // first-use-warm-v1: each gun loads the agent arms (and the ability hand kit) at its
    // first drawn frame; the melee switch and the first ability cast hitched on that disk load.
    // Names as DrillSession::weapon_view picks them.
    const auto warm_agent_parts = [&](av::sim::AgentId agent, int only_slot = -1) {
        const auto parts = agent_parts(agent);
        for (int slot = 0; slot < int(slot_viewmodels.size()); ++slot) {
            if (only_slot >= 0 && slot != only_slot) continue;
            if (const auto& held = slot_viewmodels[std::size_t(slot)]) held->preload_agent(parts.arms, parts.kit);
        }
        if (only_slot >= 0) return;
        for (const auto& [id, held] : ability_viewmodels) {
            if (held) held->preload_agent(parts.arms, parts.kit);
        }
    };
    // buy-async-v1: a bought gun is built on a worker (device calls only), so the round does not
    // stall on the pack load; the slot shows its gun once ready. Guns bought before stay cached.
    using BuyResult = std::pair<DrillSkin, Gun>;
    struct BuyLoad {
        int slot = 0;
        std::uint64_t generation = 0;
        std::future<BuyResult> job;
        std::function<BuyResult()> build;
    };
    // One speculative build at a time; the wanted list can change while it runs.
    std::future<std::pair<std::string, Gun>> warm_job;
    std::string warming_key;
    auto last_budget = std::chrono::steady_clock::time_point{};
    bool pressured = false;
    std::vector<BuyLoad> buy_loads;
    std::array<std::optional<BuyLoad>, 3> wanted_buys;
    assets::SkinPreparation<Gun> skin_preparation;
    std::optional<BuyLoad> wanted_skin;
    const auto cancel_skin_preparation = [&] {
        wanted_skin.reset();
        skin_preparation.clear();
    };
    const auto skin_reply = [&](std::uint64_t token, bool ok, Gun ready = {}) {
        const auto request = skin_preparation.complete(token, std::move(ready));
        if (request && host && host->connected() && host_phase == HostPhase::paused)
            host->send("skin-ready", {{"request", *request}, {"ok", ok}});
    };
    const auto launch_buys = [&] {
        if (!drill) return;
        // A held click on many tiles must not launch a thread for every obsolete choice.
        const int active = drill->active_slot();
        if (wanted_skin && buy_loads.size() < 2) {
            auto next = std::exchange(wanted_skin, std::nullopt);
            if (skin_preparation.matches(next->generation)) {
                try {
                    next->job = std::async(std::launch::async, std::move(next->build));
                    buy_loads.push_back(std::move(*next));
                } catch (const std::exception& e) {
                    av::log(av::LogLevel::warning, e.what());
                    skin_reply(next->generation, false);
                }
            }
        }
        for (int i = 0; i < 3 && buy_loads.size() < 2; ++i) {
            const int slot = (active + i) % 3;
            auto next = std::exchange(wanted_buys[slot], std::nullopt);
            if (!next || !transitions[slot].matches(next->generation)) continue;
            next->job = std::async(std::launch::async, std::move(next->build));
            buy_loads.push_back(std::move(*next));
        }
    };
    // A failed load is not a forever-pending selected skin. Keep a valid same-weapon
    // old model with its real skin/audio identity; an unrelated model remains arms-only.
    const auto fail_slot_load = [&](std::size_t slot) {
        auto& pending = transitions[slot];
        if (pending.model && !pending.arms_only(slot_weapons[slot]) && !pending_skins[slot].pack.empty()) {
            slot_viewmodels[slot] = pending.model;
            slot_skins[slot] = pending_skins[slot];
            pending.clear();
        } else {
            slot_skins[slot] = {};
            pending.failed();
        }
        if (drill) {
            drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
            if (audio) audio->preload(drill->slot_weapon(int(slot)), slot_skins[slot].id);
        }
    };
    const auto start_buy_load = [&](int slot, av::sim::AgentId agent) {
        wanted_buys[slot].reset();
        if (auto old = std::exchange(model_trace[slot], {})) old->finished = true;
        auto& pending = transitions[slot];
        if (slot_viewmodels[slot]) pending_skins[slot] = slot_skins[slot];
        else if (!pending.model) pending_skins[slot] = {};
        const auto generation = pending.request(slot_weapons[slot], slot_viewmodels[slot]);
        slot_weapons[slot] = drill->slot_weapon(slot);
        if (!pending.model) {
            // An empty primary slot can be bought while holding a sidearm or knife.
            for (std::size_t k = 0; k < slot_viewmodels.size(); ++k)
                if (slot_viewmodels[k]) {
                    pending.offer(slot_weapons[k], slot_viewmodels[k]);
                    pending_skins[slot] = slot_skins[k];
                    break;
                }
        }
        slot_viewmodels[std::size_t(slot)].reset();
        slot_skins[std::size_t(slot)] = {};
        slot_load_status[std::size_t(slot)] = {};
        const auto preference = drill->skin_key(slot);
        const auto selected = selected_skin(active_ui_prefs(), preference);
        const auto weapon = drill->viewmodel_weapon(slot);
        const std::wstring weapon_w(weapon.begin(), weapon.end());
        auto skin = select_drill_skin(root, weapon_w, {selected.begin(), selected.end()});
        if (skin.pack.empty()) {
            slot_load_status[slot] = {true, "No viewmodel pack for " + slot_weapons[slot]};
            av::log(av::LogLevel::warning, slot_load_status[slot].error);
            fail_slot_load(slot);
            return;
        }
        // The skin id is known now: sounds, tracers and the kill banner use it from the buy on,
        // while the model may still be loading.
        slot_skins[std::size_t(slot)] = skin;
        const auto key = buy_cache_key(skin);
        if (av::asset_trace::enabled()) av::asset_trace::request(model_trace[slot], av::asset_trace::now(), "selection.present", skin.id);
        const auto request_key = warm_key(weapon, selected);
        resolved_warm_keys[request_key] = key;
        warm_queue.cancel(request_key);
        if (auto hit = buy_cache.get(key)) {
            pending.clear();
            slot_viewmodels[std::size_t(slot)] = std::move(hit);
            return;
        }
        if (warm_job.valid() && request_key == warming_key) av::asset_trace::event("buy.duplicate-in-flight");
        for (std::size_t k = 0; k < slot_viewmodels.size(); ++k) {
            if (slot_viewmodels[k] && assets::same_skin_identity(slot_skins[k], skin)) {
                pending.clear();
                slot_viewmodels[std::size_t(slot)] = slot_viewmodels[k];
                slot_skins[std::size_t(slot)] = skin;
                return;
            }
        }
        const auto parts = agent_parts(agent);
        auto* device = renderer.device();
        auto target = stand_in_target(); // display-mode-v1
        const auto width = renderer.width(), height = renderer.height();
        const auto fallback = select_drill_skin(root, weapon_w, L"");
        if (!fallback.pack.empty() && fallback.pack != skin.pack && pending.arms_only(slot_weapons[slot])) {
            if (auto base = buy_cache.get(buy_cache_key(fallback))) {
                pending.offer(slot_weapons[slot], std::move(base));
                pending_skins[slot] = fallback;
            }
        }
        BuyLoad load{slot, generation, {}, {}};
        load.build = [device, target, width, height, root = root, skin, fallback, parts, key, direct_guns, active_loads]()
                -> std::pair<DrillSkin, std::shared_ptr<av::Viewmodel>> {
                PriorityGuard foreground(*active_loads);
                const auto build = [&](const DrillSkin& from) {
                    auto built = std::make_shared<av::Viewmodel>(device, from.pack, root, from.id);
                    built->prepare(target.Get(), width, height);
                    built->preload_agent(parts.arms, parts.kit);
                    return built;
                };
                try {
                    return {skin, direct_guns->get(key, [&] { return build(skin); }, "explicit-buy")};
                } catch (const std::exception& error) {
                    av::log(av::LogLevel::warning, std::format("Bought viewmodel {} failed: {}",
                                                               av::path_text(skin.pack), error.what()));
                }
                if (!fallback.pack.empty() && fallback.pack != skin.pack) {
                    try {
                        const auto base_key = av::path_text(fallback.pack) + "|" + fallback.id;
                        return {fallback, direct_guns->get(base_key, [&] { return build(fallback); }, "buy-fallback")};
                    } catch (...) {
                    }
                }
                return {DrillSkin{}, nullptr};
            };
        wanted_buys[slot] = std::move(load);
        launch_buys();
    };
    // Build an exact cosmetic in the same bounded worker pool. A paused preparation
    // must not change the slot, persisted preferences, audio or the displayed fallback.
    const auto prepare_skin = [&](int slot, std::string selected, std::uint64_t token) {
        skin_preparation.slot = slot;
        selected = assets::normalize_skin_selection(std::move(selected));
        const auto weapon = drill->viewmodel_weapon(slot);
        if (assets::stock_skin_selection(selected, weapon)) selected.clear();
        const std::wstring weapon_w(weapon.begin(), weapon.end());
        const auto skin = select_drill_skin(root, weapon_w, {selected.begin(), selected.end()});
        const bool stock = assets::stock_skin_selection(selected, weapon);
        const auto base = stock ? select_drill_skin(root, weapon_w, L"") : DrillSkin{};
        if (!assets::exact_skin_selection(selected, weapon, skin.id, !skin.pack.empty(),
                                         assets::same_skin_identity(skin, base))) {
            skin_reply(token, false);
            return;
        }
        const auto key = buy_cache_key(skin);
        skin_preparation.key = key;
        if (auto hit = buy_cache.get(key)) { skin_reply(token, true, std::move(hit)); return; }
        for (std::size_t k = 0; k < slot_viewmodels.size(); ++k) {
            if (slot_viewmodels[k] && assets::same_skin_identity(slot_skins[k], skin)) {
                buy_cache.put(key, slot_viewmodels[k]);
                skin_reply(token, true, slot_viewmodels[k]);
                return;
            }
        }
        const auto request_key = warm_key(weapon, selected);
        warm_queue.cancel(request_key);
        auto target = stand_in_target();
        if (!target) { skin_reply(token, false); return; }
        const auto parts = agent_parts(drill->round().ability_state().agent);
        BuyLoad load{-1, token, {}, {}};
        load.build = [device = renderer.device(), target, width = renderer.width(), height = renderer.height(),
                      root, skin, parts, key, direct_guns, active_loads]() -> BuyResult {
            PriorityGuard foreground(*active_loads);
            try {
                return {skin, direct_guns->get(key, [&] {
                    auto model = std::make_shared<av::Viewmodel>(device, skin.pack, root, skin.id);
                    model->prepare(target.Get(), width, height);
                    model->preload_agent(parts.arms, parts.kit);
                    return model;
                }, "pause-skin")};
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, std::format("Skin preparation failed: {}", e.what()));
                return {};
            }
        };
        wanted_skin = std::move(load);
        launch_buys();
    };
    // Called on the owner: publish only into the still-requested slot.
    const auto finish_buy_loads = [&] {
        for (auto it = buy_loads.begin(); it != buy_loads.end();) {
            if (it->job.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
                ++it;
                continue;
            }
            auto [skin, built] = it->job.get();
            if (built) buy_cache.put(buy_cache_key(skin), built);
            if (it->slot < 0) {
                const bool exact = built && buy_cache_key(skin) == skin_preparation.key;
                skin_reply(it->generation, exact, exact ? built : Gun{});
                it = buy_loads.erase(it);
                continue;
            }
            const auto slot = std::size_t(it->slot);
            if (drill && transitions[slot].matches(it->generation) && !built) {
                if (auto& ticket = model_trace[slot]; ticket) ticket->finished = true;
                av::asset_trace::event("selection.failed", slot_skins[slot].id);
                slot_load_status[slot] = {true, "Unable to load bought viewmodel: " + slot_weapons[slot]};
                av::log(av::LogLevel::warning, slot_load_status[slot].error);
                fail_slot_load(slot);
            }
            if (built && drill && transitions[slot].matches(it->generation)) {
                transitions[slot].clear();
                const bool other_skin = !assets::same_skin_identity(slot_skins[slot], skin);
                if (other_skin) {
                    slot_load_status[slot] = {true, "Selected skin unavailable; loaded base viewmodel"};
                    if (auto& ticket = model_trace[slot]; ticket) ticket->finished = true;
                    av::asset_trace::event("selection.fallback", skin.id);
                }
                slot_viewmodels[slot] = std::move(built);
                slot_skins[slot] = skin;
                drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                if (other_skin && audio) audio->preload(drill->slot_weapon(int(slot)), skin.id);
            }
            it = buy_loads.erase(it);
        }
        launch_buys();
    };
    const auto pump_shop = [&] {
        using namespace std::chrono;
        if (warm_job.valid()) {
            if (warm_job.wait_for(seconds(0)) != std::future_status::ready) return;
            auto [key, built] = warm_job.get();
            if (built) {
                resolved_warm_keys[warming_key] = key;
                if (!buy_cache.contains(key)) buy_cache.put(key, std::move(built));
            }
            warming_key.clear();
        }
        if (warm_queue.empty()) return;
        const bool foreground = !buy_loads.empty() || active_loads->load() != 0;
        if (foreground) return;
        const auto now = steady_clock::now();
        if (now - last_budget >= milliseconds(500)) {
            pressured = assets::memory(renderer.device()).pressure();
            last_budget = now;
        }
        while (auto item = warm_queue.next(foreground, pressured)) {
            const auto prior = resolved_warm_keys.find(item->key);
            if (prior != resolved_warm_keys.end() && buy_cache.contains(prior->second)) continue;
            auto target = stand_in_target();
            if (!target) return;
            warming_key = item->key;
            warm_job = std::async(std::launch::async,
                [item = std::move(*item), target, device = renderer.device(), width = renderer.width(),
                 height = renderer.height(), root, direct_guns, buy_cache_key]() -> std::pair<std::string, Gun> {
                    const auto thread = GetCurrentThread();
                    const auto priority = GetThreadPriority(thread);
                    if (priority != THREAD_PRIORITY_ERROR_RETURN)
                        SetThreadPriority(thread, THREAD_PRIORITY_BELOW_NORMAL);
                    struct RestorePriority {
                        HANDLE thread; int priority;
                        ~RestorePriority() { if (priority != THREAD_PRIORITY_ERROR_RETURN) SetThreadPriority(thread, priority); }
                    } restore{thread, priority};
                    try {
                        av::asset_trace::elapsed("shop.queue", item.queued, item.weapon);
                        const auto skin = select_drill_skin(root,
                            std::wstring(item.weapon.begin(), item.weapon.end()),
                            std::wstring(item.selected.begin(), item.selected.end()));
                        if (skin.pack.empty()) return {};
                        const auto key = buy_cache_key(skin);
                        return {key, direct_guns->get(key, [&] {
                            auto model = std::make_shared<av::Viewmodel>(device, skin.pack, root, skin.id);
                            model->prepare(target.Get(), width, height);
                            model->preload_agent(item.parts.arms, item.parts.kit);
                            return model;
                        }, "shop-warm")};
                    } catch (const std::exception& e) { av::log(av::LogLevel::warning, e.what()); }
                    return {};
                });
            break;
        }
    };
    const auto start_buy_preload = [&](av::sim::AgentId agent, bool menu = false) {
        const auto prefs = active_ui_prefs();
        const auto parts = agent_parts(agent);
        planned_agent = agent;
        planned_skins = prefs.skins;
        std::vector<WarmGun> wanted;
        const auto add = [&](std::string_view id) {
            if (id.empty()) return;
            auto selected = selected_skin(prefs, id);
            auto key = warm_key(id, selected);
            if (!warm_job.valid() || key != warming_key)
                wanted.push_back({std::move(key), std::string(id), std::move(selected), parts, av::asset_trace::now()});
        };
        if (menu) { add("vandal"); add("classic"); }
        else {
            // Active slots and hands are already mandatory in preload_viewmodels.
            for (const auto& id : recent_buys) add(id);
            for (const auto& tile : buy_menu_tiles()) if (!tile.gear) add(tile.id);
        }
        warm_queue.replace(std::move(wanted));
        pump_shop();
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
        warm_agent_parts(agent);
        for (int slot = 0; slot < 3; ++slot) slot_weapons[slot] = session.slot_weapon(slot);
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
                const auto rnd = [](const std::optional<double>& v, double scale) {
                    return v ? nlohmann::json(std::round(*v * scale) / scale) : nlohmann::json(nullptr);
                };
                const auto r1 = [&](const std::optional<double>& v) { return rnd(v, 10); };
                // aim-detail-v2: round level tracking lag / reacquire (ms) and accuracy by round half.
                body["trackingLagMs"] = r1(rec.trackingLagMs);
                body["trackingReacquireMs"] = r1(rec.trackingReacquireMs);
                body["accuracyHalves"] = {rnd(rec.accuracyHalves[0], 100), rnd(rec.accuracyHalves[1], 100)};
                for (const auto& life : rec.lives) {
                    nlohmann::json row{{"actorId", life.actorId}, {"bornTick", life.bornTick},
                        {"seenTick", opt(life.seenTick)}, {"killTick", opt(life.killTick)},
                        {"killFromTick", opt(life.killFromTick)}, {"firstHit", opt(life.firstHit)},
                        {"secondHit", opt(life.secondHit)}, {"firstMoving", opt(life.firstMoving)},
                        {"approach", nullptr},
                        // aim-telemetry-v1: per-target aim data (drill_record.hpp).
                        {"spawnAngleDeg", opt(life.spawnAngleDeg)}, {"reactionTick", opt(life.reactionTick)},
                        {"firstHitTick", opt(life.firstHitTick)},
                        {"shots", life.shots}, {"hits", life.hits}, {"missErrDeg", opt(life.missErrDeg)},
                        {"onTargetTicks", life.onTargetTicks}, {"aliveTicks", life.aliveTicks},
                        // aim-detail-v2: rounded to keep the payload small (deg/m 1 decimal).
                        {"flickDirDeg", r1(life.flickDirDeg)}, {"peakSpeedDps", r1(life.peakSpeedDps)},
                        {"distanceM", r1(life.distanceM)}, {"movingWhenSeen", opt(life.movingWhenSeen)},
                        {"onTargetTick", opt(life.onTargetTick)}, {"settleTick", opt(life.settleTick)},
                        {"corrections", opt(life.corrections)}, {"missYawDeg", r1(life.missYawDeg)},
                        {"missPitchDeg", r1(life.missPitchDeg)}, {"headHits", life.headHits},
                        {"rushedShots", life.rushedShots}};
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
            if (drill && drill->playback()) {
                // run-replay-v1: a watched run is not a round of the viewer's; say if it gave the recorded result.
                const auto& want = drill->playback_result();
                const bool same = want.is_object() && want.value("score", -1.0) == result.score &&
                    want.value("kills", std::uint64_t{0}) == result.kills && want.value("hits", std::uint64_t{0}) == result.hits &&
                    want.value("shots", std::uint64_t{0}) == result.shots;
                body["watch"] = {{"verified", same}, {"recorded", want}, {"played", drill->playback_pos()},
                                 {"inputs", drill->playback_size()}, {"tick", drill->round().tick()}};
            } else if (drill) {
                if (auto file = drill->save_run(); !file.empty()) body["runFile"] = file;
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
        } catch (const std::exception& error) {
            menus->results(fallback_summary());
            menus->error(error.what());
        }
        if (audio) audio->stop_ambience();
    };
    bool awaiting_escape_release = false;
    bool awaiting_agent_release = false;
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
    // buy-menu-v1: web BuyMenuLayer. The buy key shows the shop over the round (buy-live-v1: the
    // round keeps running behind it).
    bool buy_open = false;
    av::InputSample releases_only; // buy-release-v1
    std::string buy_notice, buy_hovered, buy_original_gun, buy_original_armor;
    bool buy_prev_key = false, buy_prev_click = false;
    std::uint64_t round_started{}, results_started{};
    // bot-ragdoll-v1: killed agent bots play their death clip (bot_ragdoll.hpp).
    BotRagdolls bot_ragdolls;
    std::uint64_t ragdoll_frame{}, ragdoll_tick{};
    std::optional<av::MapCamera> death_camera;
    std::array<float, 3> death_feet{};
    av::ViewAngles death_look;
    float allowed_smoothed{std::numeric_limits<float>::infinity()};
    double last_death_age{};
    std::uint64_t last_death_frame_ns{};
    std::uint64_t death_born{};
    // player-death-cam-v2: the player's own body playing a VALORANT death clip (same clip pick
    // and agent models as killed bots, bot_ragdoll.hpp) while the death camera pulls back.
    std::optional<av::agents::Instance> self_corpse;
    std::string self_corpse_clip;
    double self_corpse_hold{};
    // hud-parity-v1: web VitalsReadout damage arc, frozen at the hit, fades over 1.2 s.
    std::uint64_t damage_arc_hits{};
    std::optional<float> damage_arc_yaw;
    double damage_arc_at{};
    // web-hud-v1: the player's minimap settings from the host's al-display-settings-v1.
    IngameHudData::WebMinimap host_minimap;
    // Map, viewmodel and collision loads take seconds. On the window thread they stop message
    // dispatch, so Windows marks the window "Not responding" after 5 s and tabbing out or
    // clicking freezes it. The work runs on a worker while this thread keeps dispatching messages.
    // The worker owns the D3D device and the loaded state until it returns; this thread does not
    // draw or touch them meanwhile. Audio stays on the window thread (COM and device ownership).
    bool quit_during_load = false;
    const auto load_off_window_thread = [&](auto work, std::function<void()> keepalive = {}) {
        auto done = std::async(std::launch::async, std::move(work));
        while (done.wait_for(std::chrono::milliseconds(15)) != std::future_status::ready) {
            hang_watch_beat();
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
    std::optional<PlayerSettings> host_base_settings_store;
    std::optional<UiPreferences> host_base_prefs_store;
    if (host) {
        host_base_settings_store = menus->settings();
        host_base_prefs_store = menus->ui_prefs();
    }
    const PlayerSettings host_base_settings = host_base_settings_store.value_or(PlayerSettings{});
    const UiPreferences host_base_prefs = host_base_prefs_store.value_or(UiPreferences{});
    HostSettingsReport host_settings_report;
    std::optional<DrillLaunchConfig> host_launch;
    // Base settings + the host's storage snapshot (+ minimap). Used by "load" and, since
    // live-settings-v1, by "resume", so changes made in the host's pause menu apply at once.
    const auto host_apply_storage = [&](const nlohmann::json& storage, PlayerSettings& player,
                                        UiPreferences& prefs) {
        host_minimap = {};
        host_settings_report = apply_host_storage(storage, player, prefs);
        host_minimap.vision_cones = player.minimap_vision_cones; // settings-forward-v1
        host_minimap.region_names = player.minimap_region_names;
        // web-hud-v1: minimap size/zoom/rotate/centre (web ranges: 140..320, 1..5).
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
    };
    // replay-controls-v1: the page's Watch controls (same as the keys): {seek: seconds, speed, paused}.
    const auto apply_watch_control = [&](const nlohmann::json& m) {
        if (m.contains("seek") && m["seek"].is_number()) pending_replay_seek = m["seek"].get<double>();
        if (m.contains("speed") && m["speed"].is_number()) {
            const double v = m["speed"].get<double>();
            for (const double s : {.25, .5, 1., 2., 4.}) if (std::abs(v - s) < 1e-6) replay_speed = s;
        }
        if (m.contains("paused") && m["paused"].is_boolean()) replay_paused = m["paused"].get<bool>();
    };
    const auto announce_pause = [&](bool quick_escape) {
        if (host->connected() && host_phase == HostPhase::playing && menus->screen() == Screen::pause) {
            // Escape or focus loss in the round: freeze and hand the pause menu to the host.
            if (std::string_view(host_pause_reason) == "restart") {
                restart_hold = true;
                restart_since = av::monotonic_ns();
            } else {
                // The normal Escape menu can open without a frame. A fresh JPEG would stall readback,
                // then host disk I/O and image.decode() before the pause controls even appear.
                if (host_last_frame && !quick_escape) {
                    try {
                        const auto shot = std::filesystem::temp_directory_path() /
                            ("aimval-pause-" + std::to_string(GetCurrentProcessId()) + ".jpg");
                        save_texture_jpeg(shot, renderer.device(), renderer.context(), host_last_frame.Get());
                        const auto u8 = shot.u8string();
                        host_pause_detail["frame"] = std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
                    } catch (...) {
                    }
                }
                host_hide(std::string_view(host_pause_reason) != "focus"); // "nofocus" hands it back
            }
            cancel_skin_preparation();
            host_phase = HostPhase::paused;
            auto paused = host_pause_detail;
            paused["skinWeapon"] = nullptr;
            if (drill && !drill->playback() && !drill->track_no_fire() && !drill->round().ability_state().bladestormActive &&
                drill->round().abilities().abilityWeapon.empty() &&
                drill->weapon().id == drill->slot_weapon(drill->active_slot())) {
                const auto key = drill->skin_key(drill->active_slot());
                if (key == "melee" || std::ranges::find(av::stock_guns, key) != std::end(av::stock_guns))
                    paused["skinWeapon"] = key;
            }
            paused["reason"] = host_pause_reason;
            host->send("paused", std::move(paused));
            host_pause_detail = nlohmann::json::object();
        }
    };
    // One host message per call; returns the menu action it stands for.
    const auto host_step = [&]() -> MenuAction {
        if (!host->connected()) {
            cancel_skin_preparation();
            host_shutdown = true;
            return MenuAction::none;
        }
        announce_pause(false);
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
            // pr52-auto-restart-v1: an auto-restart replays straight after the result; keep the
            // window (last frame) up so the menu and taskbar never show between the rounds.
            if (type != "replay") host_hide();
        }
        if (type == "handback") return MenuAction::none;
        if (type == "watch-control") {
            apply_watch_control(*message);
            return MenuAction::none;
        }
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
                // run-replay-v1: a watched run plays the drill exactly as it was recorded (the page gives
                // every round a new seed, and the start gun can carry over from the last round).
                host_watch = nullptr;
                replay_speed = 1.0;
                replay_paused = false;
                replay_kills.clear();
                replay_name = message->value("watchName", std::string());
                if (message->contains("watch") && message->at("watch").is_string()) {
                    std::ifstream in(std::filesystem::path(message->at("watch").get<std::string>()), std::ios::binary);
                    host_watch = nlohmann::json::parse(in, nullptr, false);
                    if (!host_watch.is_object() || !host_watch.contains("inputs") || !host_watch.contains("doc"))
                        return refuse("watch file is not a recorded run");
                }
                if (message->contains("drill")) {
                    // An inline drill is written as a Creator file, the folder the drill
                    // loader already reads; it is removed again once the round has loaded.
                    const auto* appdata = _wgetenv(L"APPDATA");
                    if (!appdata || !*appdata) return refuse("APPDATA is not set");
                    const auto folder = std::filesystem::path(appdata) / "AimVal" / "creator";
                    std::filesystem::create_directories(folder);
                    file = "host-round.json";
                    std::ofstream out(folder / file, std::ios::binary | std::ios::trunc);
                    auto drill_json = message->at("drill");
                    if (host_watch.is_object() && drill_json.contains("scene") && drill_json["scene"].is_object())
                        drill_json["scene"]["doc"] = host_watch["doc"];
                    out << drill_json.dump();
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
                    host_round_drill = std::move(drill_json);
                } else {
                    file = message->at("file").get<std::string>();
                    host_round_drill = nullptr;
                }
                host_loadout_changed = false;
                host_carry_loadout = false;
                menus->select_drill(file);
                // Every load starts from the settings this process began with, then takes the
                // host's values, so nothing carries over from an earlier round.
                auto player = host_base_settings;
                auto prefs = host_base_prefs;
                host_minimap = {};
                if (message->contains("storage")) {
                    host_apply_storage(message->at("storage"), player, prefs);
                } else {
                    host_settings_report = {};
                }
                host_rank_id.reset();
                host_easy_aids.reset();
                if (message->contains("easyAids") && message->at("easyAids").is_boolean()) {
                    host_easy_aids = message->at("easyAids").get<bool>();
                }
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
                host_launch.reset();
                if (host && message->contains("storage") && message->contains("drill")) {
                    const auto& d = message->at("drill");
                    const std::string code = d.contains("item") && d["item"].contains("shareCode") &&
                            d["item"]["shareCode"].is_string()
                        ? d["item"]["shareCode"].get<std::string>()
                        : std::string{};
                    bool buy_menu = true;
                    if (d.contains("scene") && d["scene"].contains("doc") &&
                        d["scene"]["doc"].contains("rules") &&
                        d["scene"]["doc"]["rules"].contains("buyMenu") &&
                        d["scene"]["doc"]["rules"]["buyMenu"].is_boolean()) {
                        buy_menu = d["scene"]["doc"]["rules"]["buyMenu"].get<bool>();
                    }
                    const auto& storage = message->at("storage");
                    const auto chosen = menus->selected();
                    host_carry_loadout = !code.empty() && buy_menu && chosen.weapon != "melee";
                    if (!code.empty() && buy_menu && chosen.weapon != "melee" &&
                        storage.contains("al-workshop-loadout-v1") &&
                        storage["al-workshop-loadout-v1"].is_string()) {
                        try {
                            const auto root_json = nlohmann::json::parse(
                                storage["al-workshop-loadout-v1"].get<std::string>());
                            if (root_json.is_object() && root_json.contains("projects") &&
                                root_json["projects"].is_object() &&
                                root_json["projects"].contains(code)) {
                                const auto& e = root_json["projects"][code];
                                if (e.is_object()) {
                                    av::sim::DrillLoadoutPick pick;
                                    if (e.contains("gun") && e["gun"].is_string())
                                        pick.gun = e["gun"].get<std::string>();
                                    if (e.contains("other") && e["other"].is_string())
                                        pick.other = e["other"].get<std::string>();
                                    if (e.contains("hold") && e["hold"].is_string())
                                        pick.hold = e["hold"].get<std::string>();
                                    const auto guns = av::sim::resolve_start_guns(chosen.weapon, pick);
                                    DrillLaunchConfig cfg;
                                    cfg.start_weapon = guns.first;
                                    cfg.secondary_weapon = guns.side;
                                    if (guns.main) cfg.primary_weapon = *guns.main;
                                    host_launch = std::move(cfg);
                                }
                            }
                        } catch (...) {
                        }
                    }
                }
            } catch (const std::exception& error) {
                return refuse(error.what());
            }
            host_phase = HostPhase::loading;
            host->send("loading", {{"progress", 0}});
            return MenuAction::start;
        }
        // restart-inplace-v1: same drill file with a new seed (web round-seed-v1); a bought gun
        // carries over like the page's saveHostLoadout. Returns an error text, or nothing.
        const auto prepare_inplace = [&]() -> std::optional<std::string> {
            try {
                auto next = host_round_drill;
                // run-replay-v1: a watched run replays with its recorded seed, never a new one.
                if (!host_watch.is_object()) {
                    std::random_device entropy;
                    next["scene"]["doc"]["meta"]["seed"] =
                        static_cast<std::int64_t>(entropy() % 2147483647u);
                }
                const auto* appdata = _wgetenv(L"APPDATA");
                if (!appdata || !*appdata) return std::string("APPDATA is not set");
                const auto folder = std::filesystem::path(appdata) / "AimVal" / "creator";
                std::filesystem::create_directories(folder);
                std::ofstream out(folder / "host-round.json", std::ios::binary | std::ios::trunc);
                out << next.dump();
                if (!out) return std::string("cannot write the drill file");
                out.close();
                menus->refresh_creator_drills();
                menus->select_drill("host-round.json");
                // The page saved a bought gun (saveHostLoadout); a reload would start with it.
                if (host_carry_loadout && host_loadout_changed) {
                    const std::string own = menus->selected().weapon;
                    const bool pistol = av::sim::is_pistol_weapon(own);
                    const std::string own_main = pistol ? "" : own;
                    const std::string own_side = pistol ? own : "classic";
                    const auto main = drill->slot_weapon(0).empty() ? own_main
                                                                    : std::string(drill->slot_weapon(0));
                    const auto side = drill->slot_weapon(1).empty() ? own_side
                                                                    : std::string(drill->slot_weapon(1));
                    const bool new_main = !main.empty() && main != own_main;
                    const bool new_side = side != own_side;
                    av::sim::DrillLoadoutPick pick;
                    if (new_main) {
                        pick.gun = main;
                        if (new_side) pick.other = side;
                        if (drill->active_slot() == 1) pick.hold = "secondary";
                    } else if (new_side) {
                        pick.gun = side;
                        if (!own_main.empty() && drill->active_slot() != 1) pick.hold = "primary";
                    }
                    if (pick.gun.empty()) {
                        host_launch.reset();
                    } else {
                        const auto guns = av::sim::resolve_start_guns(own, pick);
                        DrillLaunchConfig cfg;
                        cfg.start_weapon = guns.first;
                        cfg.secondary_weapon = guns.side;
                        if (guns.main) cfg.primary_weapon = *guns.main;
                        host_launch = std::move(cfg);
                    }
                    host_loadout_changed = false;
                }
            } catch (const std::exception& error) {
                return std::string(error.what());
            }
            return std::nullopt;
        };
        if (type == "restart") {
            // T in the round: rebuild and play at once, like a reload.
            if (host_phase != HostPhase::paused || !restart_hold || !drill ||
                !host_round_drill.is_object()) {
                return refuse("restart is only valid right after the restart bind");
            }
            if (auto bad = prepare_inplace()) return refuse(*bad);
            host_inplace_restart = true;
            host_inplace_ready = false;
            cancel_skin_preparation();
            host_phase = HostPhase::loading;
            return MenuAction::start;
        }
        if (type == "replay") {
            // replay-inplace-v1: Play again after a result: rebuild here, then "ready" (no quit,
            // no load message, no start picture); the page sends "start" as after a load.
            if (host_phase != HostPhase::idle || !drill || !host_round_drill.is_object()) {
                return refuse("replay needs a finished round");
            }
            if (message->contains("storage")) {
                try {
                    auto player = host_base_settings;
                    auto prefs = host_base_prefs;
                    host_apply_storage(message->at("storage"), player, prefs);
                    player.rank = menus->settings().rank;
                    if (const auto mode = static_cast<av::ReflexMode>(player.reflex); mode != reflex_mode) {
                        reflex_mode = mode;
                        pacing_configured = false;
                    }
                    menus->use_host_settings(std::move(player), std::move(prefs));
                } catch (const std::exception& error) {
                    return refuse(error.what());
                }
            }
            if (auto bad = prepare_inplace()) return refuse(*bad);
            host_inplace_restart = true;
            host_inplace_ready = true;
            cancel_skin_preparation();
            host_phase = HostPhase::loading;
            return MenuAction::start;
        }
        if (type == "prepare-skin") {
            // JSON numbers must be safe positive JS integers. No arbitrary storage keys or paths.
            const auto request = message->find("request");
            if (request == message->end() || !request->is_number_integer() ||
                !assets::skin_request_id(request->get<double>()))
                return refuse("invalid skin request");
            const auto id = request->get<std::uint64_t>();
            if (host_phase != HostPhase::paused || !drill || drill->playback()) {
                host->send("skin-ready", {{"request", id}, {"ok", false}});
                return MenuAction::none;
            }
            wanted_skin.reset();
            const auto token = skin_preparation.begin(id);
            const auto reject = [&] { skin_reply(token, false); return MenuAction::none; };
            const auto target = message->find("weapon");
            const auto st = message->find("storage");
            if (target == message->end() || !target->is_string() || st == message->end() ||
                !st->is_object() || st->empty() || st->size() > 3) return reject();
            const auto weapon = target->get<std::string>();
            if (weapon != "melee" && std::ranges::find(av::stock_guns, weapon) == std::end(av::stock_guns))
                return reject();
            const auto key = "es-" + weapon + "-skin";
            if (!st->contains(key) || !(*st)[key].is_string()) return reject();
            const auto selected = (*st)[key].get<std::string>();
            if (selected.empty() || selected.size() > 64 ||
                selected.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != selected.npos ||
                !skin_matches_weapon(weapon, selected))
                return reject();
            for (auto it = st->begin(); it != st->end(); ++it) {
                if (it.key() == key) continue;
                if (it.key() == "es-skin-levels" && it->is_string() && it->get_ref<const std::string&>().size() <= 65536) continue;
                if (it.key() != "es-prelude-chroma" || !it->is_string()) return reject();
                const auto c = it->get<std::string>();
                if (c != "standard" && c != "green" && c != "blue" && c != "white") return reject();
            }
            try {
                auto prefs = active_ui_prefs();
                auto player = host_base_settings;
                if (render_thread) render_thread->flush(); // the level choice is read while drawing
                apply_host_storage(*st, player, prefs);
                const auto resolved_selection = prefs.equipped_skin(weapon);
                if (!skin_matches_weapon(weapon, resolved_selection)) return reject();
                for (int slot = 0; slot < 3; ++slot) {
                    if (!drill->slot_weapon(slot).empty() && drill->skin_key(slot) == weapon) {
                        prepare_skin(slot, resolved_selection, token);
                        return MenuAction::none;
                    }
                }
                skin_reply(token, true); // not held: host saves the preference for a future buy
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, std::format("Skin preparation request failed: {}", e.what()));
                skin_reply(token, false);
            }
            return MenuAction::none;
        }
        if (type == "start" || type == "resume") {
            const auto wanted = type == "start" ? HostPhase::ready : HostPhase::paused;
            if (host_phase != wanted || !drill) {
                return refuse(type == "start" ? "no loaded round to start"
                                              : "no paused round to resume");
            }
            if (type == "start") av::asset_trace::request(controls_trace, av::asset_trace::now(), "start.controllable-present");
            if (type == "resume") {
                selection_started = av::asset_trace::now();
                wanted_skin.reset(); // stale completions must not acknowledge after resume
                skin_preparation.retire();
            }
            // live-settings-v1: the host's pause menu may have changed settings (binds, FPS,
            // sensitivity, crosshair...). Re-apply its snapshot on the base, keep the round's rank.
            if (type == "resume" && message->contains("storage")) {
                try {
                    auto player = host_base_settings;
                    auto prefs = host_base_prefs;
                    host_apply_storage(message->at("storage"), player, prefs);
                    player.rank = menus->settings().rank;
                    if (const auto mode = static_cast<av::ReflexMode>(player.reflex);
                        mode != reflex_mode) {
                        reflex_mode = mode;
                        pacing_configured = false;
                    }
                    if (render_thread) render_thread->flush(); // no draw reads settings mid-swap
                    menus->use_host_settings(std::move(player), std::move(prefs));
                    // pause-timer-native-v1: the page's pause menu "Pause timer" switch
                    // (native-game-bridge.mjs adds it to the snapshot; not a stored setting).
                    if (drill) {
                        const auto& st = message->at("storage");
                        drill->set_timer_paused(st.is_object() && st.contains("__aimTimerPaused") &&
                                                st["__aimTimerPaused"] == "1");
                    }
                host_launch.reset();
                if (host && message->contains("storage") && message->contains("drill")) {
                    const auto& d = message->at("drill");
                    const std::string code = d.contains("item") && d["item"].contains("shareCode") &&
                            d["item"]["shareCode"].is_string()
                        ? d["item"]["shareCode"].get<std::string>()
                        : std::string{};
                    bool buy_menu = true;
                    if (d.contains("scene") && d["scene"].contains("doc") &&
                        d["scene"]["doc"].contains("rules") &&
                        d["scene"]["doc"]["rules"].contains("buyMenu") &&
                        d["scene"]["doc"]["rules"]["buyMenu"].is_boolean()) {
                        buy_menu = d["scene"]["doc"]["rules"]["buyMenu"].get<bool>();
                    }
                    const auto& storage = message->at("storage");
                    const auto chosen = menus->selected();
                    if (!code.empty() && buy_menu && chosen.weapon != "melee" &&
                        storage.contains("al-workshop-loadout-v1") &&
                        storage["al-workshop-loadout-v1"].is_string()) {
                        try {
                            const auto root_json = nlohmann::json::parse(
                                storage["al-workshop-loadout-v1"].get<std::string>());
                            if (root_json.is_object() && root_json.contains("projects") &&
                                root_json["projects"].is_object() &&
                                root_json["projects"].contains(code)) {
                                const auto& e = root_json["projects"][code];
                                if (e.is_object()) {
                                    av::sim::DrillLoadoutPick pick;
                                    if (e.contains("gun") && e["gun"].is_string())
                                        pick.gun = e["gun"].get<std::string>();
                                    if (e.contains("other") && e["other"].is_string())
                                        pick.other = e["other"].get<std::string>();
                                    if (e.contains("hold") && e["hold"].is_string())
                                        pick.hold = e["hold"].get<std::string>();
                                    const auto guns = av::sim::resolve_start_guns(chosen.weapon, pick);
                                    DrillLaunchConfig cfg;
                                    cfg.start_weapon = guns.first;
                                    cfg.secondary_weapon = guns.side;
                                    if (guns.main) cfg.primary_weapon = *guns.main;
                                    host_launch = std::move(cfg);
                                }
                            }
                        } catch (...) {
                        }
                    }
                }
                    update_audio_volume();
                } catch (const std::exception& error) {
                    av::log(av::LogLevel::warning,
                            std::format("resume settings not applied: {}", error.what()));
                }
                // pr52-skin-swap-v1 (open-aim PR 52 "Change skin" in the pause menu): a gun whose
                // equipped skin changed while paused reloads like a buy, keeping the round.
                if (type == "resume" && drill) {
                    bool changed = false;
                    for (int slot = 0; slot < 3; ++slot) {
                        if (drill->slot_weapon(slot).empty()) continue;
                        const auto preference = drill->skin_key(slot);
                        const auto selected = selected_skin(active_ui_prefs(), preference);
                        const auto weapon = drill->viewmodel_weapon(slot);
                        const auto skin = select_drill_skin(root, std::wstring(weapon.begin(), weapon.end()),
                                                            {selected.begin(), selected.end()});
                        const auto i = std::size_t(slot);
                        const bool same = assets::same_skin_identity(skin, slot_skins[i]);
                        if (same && !skin.pack.empty() && (slot_viewmodels[i] ||
                            (transitions[i].requested && !slot_load_status[i].fell_back))) continue;
                        start_buy_load(slot, drill->round().ability_state().agent);
                        if (audio) audio->preload(drill->slot_weapon(slot), slot_skins[std::size_t(slot)].id);
                        changed = true;
                    }
                    if (changed) drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                    const auto agent = drill->round().ability_state().agent;
                    if (menus->selected().buy_menu &&
                        (planned_agent != agent || planned_skins != active_ui_prefs().skins))
                        start_buy_preload(agent);
                }
            }
            cancel_skin_preparation(); // release pinned exact models only after binding resume slots
            restart_hold = false;
            host_show(player_settings().display_mode);
            overlay.restart_meter(); // meter-resume-v1
            host_phase = HostPhase::playing;
            host_had_focus = false;
            host_pause_reason = "escape";
            return MenuAction::resume;
        }
        if (type == "quit-round") {
            if (host_phase == HostPhase::loading || host_phase == HostPhase::playing) {
                return refuse("quit-round is only valid while ready or paused");
            }
            cancel_skin_preparation();
            if (audio) {
                audio->stop_ambience();
                audio->mixer.stop();
            }
            drill.reset();
            for (auto& slot : transitions) slot.clear();
            wanted_buys = {};
            warm_queue.replace({});
            menus->set_screen(Screen::drills);
            host_phase = HostPhase::idle;
            return MenuAction::none;
        }
        return refuse("unknown message type");
    };
    // Sent once setup is done, so the host knows messages are read from now on.
    if (host && host_owner && IsWindow(host_owner)) { // owner-after-setup-v1
        SetWindowLongPtrW(window.handle(), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(host_owner));
        // taskbar-flash-v1: mark the round window fullscreen once, here, not during a focus
        // handover: when it takes the foreground the taskbar then stays down at once instead of
        // showing while Windows decides. (A first try called it inside host_show, under
        // AttachThreadInput, and a round froze with the taskbar up.)
        (void)mark_host_fullscreen(window.handle(), true);
        // pause-taskbar-v1: mark the menu window too, once, before any handover. It was marked
        // only after each hide (and only when exactly monitor-sized), so on Esc the taskbar
        // showed in the gap between this window hiding and Windows treating the menu as fullscreen.
        if (host_owner && IsWindow(host_owner)) (void)mark_host_fullscreen(host_owner, true);
        // AIMVAL_NO_CAPTURE_MIRROR=1 turns it off (speed comparisons).
        if (!std::getenv("AIMVAL_NO_CAPTURE_MIRROR")) capture_mirror.emplace(renderer.device(), host_owner);
    }
    // load-overlap-v1 (16 Dec 2026): pieces every round needs, built once. Host mode builds them right
    // after "hello" while the menu is idle (measured ~2.7 s of the first scenario's load).
    const auto build_round_pieces = [&] {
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
            if (!finishers) { // skin-finishers-v1
                try {
                    finishers.emplace(renderer.device(), root);
                } catch (const std::exception& e) {
                    av::log(av::LogLevel::warning,
                            std::string("finishers off: ") + e.what());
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
    };
    if (host) host->send("hello", {{"protocol", 1}});
    // menu-gun-preload-v1: the first round after launch spent ~5 s reading the equipped gun packs
    // (Vandal 1.7 s + other slots 3.7 s, native-round.log). Read the equipped Vandal and Classic
    // in the background while the player is still in the menus; the round load takes them from
    // buy_cache (waiting for the job if it is still running instead of reading them twice).
    if (host && !options.play_test && !options.script)
        start_buy_preload(av::sim::agent_from_string(active_ui_prefs().agent), true);
    if (host) hang_watch_start(); // hang-watch-v1
    if (host) { // load-overlap-v1: beside the gun preload above
        load_off_window_thread(build_round_pieces);
        if (!kill_banner) kill_banner.emplace(renderer.device(), root);
        if (!ingame_hud) ingame_hud.emplace(renderer.device(), root);
    }
    for (std::uint64_t id = 1; !options.frames || id <= options.frames;) {
        if (!render_thread) renderer.apply_exclusive(); // display-mode-v1: main thread draws (or nothing does)
        const bool focused = window.focused();
        const bool minimized = IsIconic(window.handle());
        const bool menu_open = menus && menus->open();
        const auto& player = player_settings();
        const auto new_background_cap = !focused && !options.script && player.limit_fps_background
            ? static_cast<unsigned>(player.max_fps_background) : 0U;
        if (new_background_cap != background_cap || focused != foreground) {
            next_background_frame = 0;
            background_cap = new_background_cap;
        }
        // native-video-v1: the FPS cap follows the settings (trainer Frame rate or the native menu) live.
        const unsigned live_cap = menus && !options.smoke ? static_cast<unsigned>(std::max(0, player.cap)) : cap;
        const unsigned loop_cap = focused ? live_cap
            : minimized ? 20U : background_cap ? background_cap : live_cap;
        if (!pacing_configured || focused != foreground || loop_cap != pacing_fps) {
            foreground = focused;
            pacing_fps = loop_cap;
            pacing_configured = true;
            priority.update(options.capture && foreground);
            latency.configure(reflex_mode, pacing_fps, foreground ? settings.spin_us : 0,
                              foreground);
        }
        if (!buy_loads.empty()) finish_buy_loads();
        buy_cache.trim(renderer.device());
        pump_shop();
        if (menu_open) {
            hang_watch_beat();
            if (!window.pump_messages()) {
                break;
            }
            input.drain(false);
            if (background_cap && !minimized) latency.sleep();
            // The native window is deliberately hidden during host-managed pause.
            // A minimized/zero-sized swapchain must not gate host protocol messages.
            const bool resized = renderer.resize();
            if (!resized && !host) {
                Sleep(25);
                continue;
            }
            if (!menu_timed && av::asset_trace::enabled()) {
                menu_timed = true;
                av::asset_trace::elapsed("startup.native-menu-ready", av::asset_trace::process_start);
                assets::report_memory(renderer.device());
            }
            MenuAction action = MenuAction::none;
            if (host) {
                action = host_step();
                if (host_shutdown) break;
                if (!resized && action == MenuAction::none) { Sleep(25); continue; }
                if (handback_pending) { // Keep the last presented game frame on screen.
                    Sleep(4);
                    continue;
                }
            } else {
                // native-ui-removed-v1: no menus to draw; a standalone session only plays its round.
                const float bg[] = {0.035f, 0.043f, 0.059f, 1.0f};
                renderer.clear(bg);
                action = menus->draw();
                update_audio_volume();
                if (options.play_test && !drill) {
                    action = MenuAction::start;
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
            if (!background_cap && action == MenuAction::none) Sleep(12); // throttle idle polls, not resume
            if (action == MenuAction::quit) {
                break;
            }
            if ((drill || free_camera) && menus->screen() == Screen::playing &&
                options.threaded && !render_thread) {
                awaiting_escape_release = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
                render_thread.emplace(settings.lag, draw, id - 1);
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
                    // load-overlap-v1 (16 Dec 2026): the gun model loads beside the round build instead of
                    // before it (measured 1.6-2.4 s each, one after the other, on every new scenario).
                    std::future<void> viewmodel_job;
                    double viewmodel_ms = 0;
                    bool viewmodel_kept_flag = false;
                    if (action == MenuAction::start) {
                        selection_started = av::asset_trace::now();
                        av::asset_trace::request(controls_trace, selection_started, "start.controllable-present");
                        const auto chosen = menus->selected();
                        const auto launch = host_launch.value_or(menus->drill_launch_config());
                        const auto effective_weapon_utf8 = !launch.start_weapon.empty()
                            ? launch.start_weapon : chosen.weapon;
                        const auto map_id = std::wstring(chosen.map.begin(), chosen.map.end());
                        const auto weapon = std::wstring(
                            effective_weapon_utf8.begin(), effective_weapon_utf8.end());
                        if (audio) audio->mixer.stop();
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
                        const auto equipped = selected_skin(active_ui_prefs(), effective_weapon_utf8);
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
                        // Collect what is already ready; never join the full speculative shop queue.
                        for (auto& slot : transitions) slot.clear();
                        wanted_buys = {};
                        warm_queue.replace({});
                        finish_buy_loads();
                        for (auto& ticket : model_trace) {
                            if (ticket) ticket->finished = true;
                            ticket.reset();
                        }
                        last_trace_slot = -1;
                        // Block locals by value: this block ends before the job does.
                        viewmodel_job = std::async(std::launch::async, [&, weapon, selected, kept_viewmodel, kept_skin] {
                            const auto skin_stage = std::chrono::steady_clock::now();
                            drill_skin = select_drill_skin(root,
                                options.viewmodel.empty() ? weapon : selected, selected);
                            const bool keep_viewmodel = kept_viewmodel && !drill_skin.pack.empty()
                                && drill_skin == kept_skin;
                            viewmodel_kept_flag = keep_viewmodel;
                            PriorityGuard foreground(*active_loads);
                            const auto key = buy_cache_key(drill_skin);
                            auto cached = drill_skin.pack.empty() ? Gun{} : buy_cache.get(key);
                            if (keep_viewmodel) {
                                viewmodel = kept_viewmodel;
                            } else if (cached) {
                                viewmodel = std::move(cached);
                                viewmodel_kept_flag = true;
                            } else if (!drill_skin.pack.empty()) {
                                try {
                                    viewmodel = load_ready_gun(drill_skin);
                                } catch (const std::exception& error) {
                                    if ((options.play_test && !options.script) || !options.viewmodel.empty()) {
                                        throw;
                                    }
                                    av::log(av::LogLevel::warning,
                                            std::format("Viewmodel pack {} failed to load: {}",
                                                        av::path_text(drill_skin.pack), error.what()));
                                    drill_skin_status = {true, error.what()};
                                    drill_skin = select_drill_skin(root,
                                        options.viewmodel.empty() ? weapon : selected, L"");
                                    viewmodel.reset();
                                    if (!drill_skin.pack.empty()) {
                                        try {
                                            viewmodel = load_ready_gun(drill_skin);
                                        } catch (const std::exception& fallback_error) {
                                            av::log(av::LogLevel::warning,
                                                    std::format("Default viewmodel pack {} failed to load: {}",
                                                                av::path_text(drill_skin.pack), fallback_error.what()));
                                            drill_skin = {};
                                            viewmodel.reset();
                                        }
                                    }
                                }
                            }
                            if (!host_inplace_restart || !crosshair) { // restart-inplace-v1: same crosshair
                                crosshair.emplace(renderer.device(), root, true);
                            }
                            viewmodel_ms = std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - skin_stage).count();
                        });
                    } else if (!drill) {
                        continue;
                    } else if (audio) {
                        (void)audio->start_ambience(menus->selected().map);
                    }
                    if (action == MenuAction::start) {
                        const auto chosen = menus->selected();
                        const auto launch = host_launch.value_or(menus->drill_launch_config());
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
                        // run-replay-v1: a watched run starts with the loadout it was played with.
                        if (host && host_watch.is_object() && host_watch.contains("launch") && host_watch["launch"].is_object()) {
                            const auto& l = host_watch["launch"];
                            session_launch.start_weapon = l.value("start", session_launch.start_weapon);
                            session_launch.secondary_weapon = l.value("secondary", session_launch.secondary_weapon);
                            session_launch.primary_weapon = l.value("primary", session_launch.primary_weapon);
                        } else if (host && host_watch.is_object() && host_watch.contains("events")) {
                            // Runs saved before "launch" was recorded: rebuild the carried guns from the
                            // recorded switches, so they sit in their slots and their viewmodels preload
                            // with the round instead of loading at the switch.
                            const auto loadout_rules = DrillLoadoutRules::load(root / "data/rulesets/player-loadout.json");
                            for (const auto& e : host_watch["events"]) {
                                if (e.value("kind", "") != "equip") continue;
                                const auto name = e.value("weapon", "");
                                if (!name.empty() && loadout_rules.slot_for(name) == 0) {
                                    session_launch.primary_weapon = name; // the first primary the player drew
                                    break;
                                }
                            }
                        }
                        if (host && host_watch.is_object()) {
                            // replay-controls-v1: the recorded drill already carries the player's tweaks
                            // and rank; the viewer's own must not be applied on top of it.
                            session_launch.tweaks.reset();
                            session_launch.aim_rush.reset();
                            session_launch.rules_version = host_watch.value("rules", 1); // replay-rules-v1
                            if (host_watch.contains("rank")) {
                                const auto& r = host_watch["rank"];
                                session_launch.scene_rank = !r.is_string();
                                session_launch.rank_id = r.is_string() ? std::optional(r.get<std::string>()) : std::nullopt;
                            }
                        }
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
                            if (host) drill->set_easy_aids(host_easy_aids);
                            if (host && host_watch.is_object()) drill->set_playback(host_watch);
                            if (viewmodel_job.valid()) viewmodel_job.get(); // load-overlap-v1
                            preload_viewmodels(*drill);
                            host_timings["slotViewmodelsMs"] = std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - slots_stage).count();
                            drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                            active_skin = drill_skin.id;
                            buy_open = false;
                            buy_original_gun = drill->active_weapon();
                            buy_original_armor = std::string(drill->armor_kind());
                            build_round_pieces();
                            if (!iso_arena && drill->round().iso_duel()) { // iso-arena-native-v1
                                try {
                                    iso_arena.emplace(renderer.device(), root);
                                } catch (const std::exception& e) {
                                    av::log(av::LogLevel::warning,
                                            std::string("iso arena off: ") + e.what());
                                }
                            }
                            // smoke-reset-v1: clouds are keyed by smoke id; a rebuilt round (Play again)
                            // reuses the ids, so the old round's clouds lingered as a white wall.
                            if (agent_smoke) agent_smoke->reset();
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
                        if (viewmodel_job.valid()) viewmodel_job.get();
                        host_timings["viewmodelKept"] = viewmodel_kept_flag;
                        host_timings["viewmodelMs"] = viewmodel_ms;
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
                        {
                            // first-use-warm-v1: decode the agent's ability sounds now; the first
                            // cast read and decoded each file from disk on the game thread.
                            using av::sim::AgentId;
                            const auto agent = drill->round().ability_state().agent;
                            const std::string_view folder = agent == AgentId::jett ? "aim-audio/jett/"
                                : agent == AgentId::neon ? "aim-audio/neon/"
                                : agent == AgentId::reyna ? "aim-audio/reyna/"
                                : agent == AgentId::iso ? "aim-audio/iso/"
                                : agent == AgentId::raze ? "aim-audio/raze-intercept/" : "";
                            if (!folder.empty()) {
                                for (const auto& file : av::audio::ability_references()) {
                                    if (!file.starts_with(folder)) continue;
                                    if (const auto path = audio->bank().resolve(file)) {
                                        (void)audio->mixer.preload(*path);
                                    }
                                }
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
                        if (audio) audio->mixer.resume_reload();
                    }
                    profile = menus->settings().crosshair;
                    if (options.threaded) {
                        render_thread.emplace(settings.lag, draw, id - 1);
                    }
                    menus->error({});
                    menus->set_screen(Screen::playing);
                    awaiting_escape_release = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
                    awaiting_agent_release = agent_key_held();
                    first_game_frame = true;
                    previous_frame_time = av::monotonic_ns();
                    round_started = previous_frame_time;
                    wall_spray_renderer.clear(); // a new round starts without a spray
                    if (action == MenuAction::start && drill && menus->selected().buy_menu &&
                        !options.play_test && !options.script) {
                        start_buy_preload(drill->round().ability_state().agent); // buy-preload-v1
                    }
                    if (host && host_phase == HostPhase::loading && host_inplace_restart) {
                        // restart-inplace-v1: no ready frame or "start" round trip; play at once.
                        host_inplace_restart = false;
                        restart_hold = false;
                        if (std::exchange(host_inplace_ready, false)) {
                            // replay-inplace-v1: frozen until "start", like a loaded round.
                            // replay-warm-v1: draw the frozen spawn frame first, hidden, like a
                            // normal load (start-preview-v1); without it Play again showed a white
                            // sky and far map for ~0.3 s once the round was on screen.
                            stop_render_thread();
                            host_ready_shot = true;
                            host_ready_payload = nlohmann::json{{"drill", drill->id()},
                                {"map", menus->selected().map},
                                {"rank", menus->settings().rank}, {"replay", true},
                                {"loadMs", std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - host_load_started).count()},
                                {"timings", host_timings}};
                        } else {
                        host_phase = HostPhase::playing;
                        host_had_focus = false;
                        host_shown_at = host_focus_asked_at = GetTickCount64(); // focus-return-v1
                        host_pause_reason = "escape";
                        host->send("restarted", {{"drill", drill->id()},
                            {"loadMs", std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - host_load_started).count()},
                            {"timings", host_timings}});
                        }
                    } else if (host && host_phase == HostPhase::loading) {
                        // Loaded but frozen, like a pause, until the host sends "start".
                        // start-preview-v1: first one frozen frame of the spawn view is drawn
                        // (synchronously, so it can be read back) and saved for the page's start
                        // screen; finish_host_ready() after that draw sends "ready" with it.
                        stop_render_thread();
                        host_ready_shot = true;
                        host_ready_payload = nlohmann::json{{"drill", drill->id()}, {"map", menus->selected().map},
                            {"rank", menus->settings().rank},
                            {"settingsApplied", host_settings_report.applied},
                            {"settingsInvalid", host_settings_report.invalid},
                            {"loadMs", std::chrono::duration<double, std::milli>(
                                std::chrono::steady_clock::now() - host_load_started).count()},
                            {"timings", host_timings}};
                    }
                } catch (const std::exception& error) {
                    if (options.play_test) {
                        throw;
                    }
                    menus->error(error.what());
                    if (host) {
                        stop_render_thread();
                        drill.reset();
                        menus->set_screen(Screen::drills);
                        host_phase = HostPhase::idle;
                        host_inplace_restart = false;
                        host_inplace_ready = false;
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
        if (render_thread) {
            render_thread->wait_for_slot(id);
        } else if (!minimized) {
            renderer.wait_for_frame();
        }
        frame.trace.record(FrameStep::sleep);
        latency.sleep();
        if (render_thread) {
            render_thread->begin(id);
        }
        marker(frame, FrameStep::simulation_start, LatencyMarker::simulation_start);
        frame.trace.record(FrameStep::pump_messages);
        hang_watch_beat();
        av::WindowKeyPresses escape{VK_ESCAPE};
        if (!window.pump_messages(!options.script && !options.play_test && !options.switch_test ? &escape : nullptr)) {
            break;
        }
        frame.trace.record(FrameStep::drain);
        input.set_smooth_aim(player_settings().smooth_aim);
        input.set_buffered(player_settings().raw_input_buffer);
        const auto& raw = input.drain(options.capture && !buy_open && !(drill && drill->playback()));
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
        if (awaiting_agent_release && !agent_key_held()) {
            awaiting_agent_release = false;
        }
        // The shop is live. It owns this frame's input, even if a key closes it mid-frame.
        const bool shop_had_input = buy_open;
        if (!window.focused()) escape.count = 0;
        const bool buy_allowed = menus && drill && !drill->playback() && !options.play_test && !options.script &&
            !drill->result().complete && !drill->result().playerDied && menus->selected().buy_menu;
        if (buy_open && !buy_allowed) {
            buy_open = false;
            (void)escape.take(); // the closing overlay still owns its first Escape
        } else if (buy_open) {
            const auto down = [](int vk) { return av::physical_key_down(static_cast<unsigned>(vk)); };
            bool key_now = false;
            for (const auto& key : menus->settings().binds.at("buyMenu")) {
                const auto vk = key.get<unsigned>();
                if (vk > 0 && vk < 256 && down(static_cast<int>(vk))) key_now = true;
            }
            const bool click_now = down(VK_LBUTTON);
            const bool key_edge = key_now && !buy_prev_key;
            const bool click_edge = click_now && !buy_prev_click;
            buy_prev_key = key_now;
            buy_prev_click = click_now;
            buy_hovered.clear();
            POINT cursor{};
            RECT client{};
            if (window.focused() && GetCursorPos(&cursor) && ScreenToClient(window.handle(), &cursor) &&
                GetClientRect(window.handle(), &client) && client.right > 0 && client.bottom > 0) {
                float x = float(cursor.x) * float(renderer.width()) / float(client.right);
                float y = float(cursor.y) * float(renderer.height()) / float(client.bottom);
                // With black bars the menu is drawn inside the game frame.
                unsigned menu_w = renderer.width(), menu_h = renderer.height();
                if (shown_frame[2] > 0 && shown_frame[3] > 0) {
                    x -= shown_frame[0];
                    y -= shown_frame[1];
                    menu_w = static_cast<unsigned>(shown_frame[2]);
                    menu_h = static_cast<unsigned>(shown_frame[3]);
                }
                buy_hovered = std::string(buy_menu_hit(menu_w, menu_h, x, y));
            }
            bool close = false;
            if (escape.take()) {
                close = true;
                awaiting_escape_release = down(VK_ESCAPE);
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
                        // buy-async-v1: the gun model builds on a worker; no stall on the round.
                        start_buy_load(slot, drill->round().ability_state().agent);
                        drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                        if (audio) audio->preload(drill->slot_weapon(slot), slot_skins[slot].id);
                        const auto bought = std::wstring(buy_hovered.begin(), buy_hovered.end());
                        if (av::sniper_scope(bought)) crosshair.emplace(renderer.device(), root, true);
                    }
                    std::erase(recent_buys, buy_hovered);
                    recent_buys.insert(recent_buys.begin(), buy_hovered);
                    if (recent_buys.size() > 4) recent_buys.pop_back();
                    (void)before_slot;
                    host_loadout_changed = true;
                    if (host) {
                        host->send("loadout", {{"primary", drill->slot_weapon(0)},
                                               {"secondary", drill->slot_weapon(1)},
                                               {"active", drill->active_slot()}});
                    }
                    close = true;
                }
            }
            if (close) {
                buy_open = false;
                first_game_frame = true;
                previous_frame_time = av::monotonic_ns();
            }
        } else if (buy_allowed && !(escape_is_exit && escape.count) &&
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
            buy_prev_click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            input.release_capture(); // Preserve real releases; append releases for keys still held.
        }
        bool host_focus_lost = false;
        if (host && host_phase == HostPhase::playing) {
            // display-mode-v2: entering Fullscreen (exclusive) briefly gives the foreground to Windows'
            // "ForegroundStaging" window. Pausing there left Fullscreen, and resuming entered it again.
            wchar_t front_class[32]{};
            // dwm-focus-v1 (18 Dec 2026, player log): Windows' own dwm.exe also briefly takes the foreground with a
            // "#32770" window (seen 2 s after an in-place restart) and the round paused with reason "focus".
            // Treat any dwm.exe window like ForegroundStaging: wait, then take the foreground back.
            // A normal user cannot open dwm.exe (it runs as DWM-1), so its name comes from the process list.
            const auto dwm_front = [&] {
                DWORD pid = 0;
                GetWindowThreadProcessId(GetForegroundWindow(), &pid);
                if (!pid) return false;
                if (pid == dwm_pid_cache.first) return dwm_pid_cache.second;
                bool dwm = false;
                const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
                if (snap != INVALID_HANDLE_VALUE) {
                    PROCESSENTRY32W entry{};
                    entry.dwSize = sizeof(entry);
                    for (BOOL more = Process32FirstW(snap, &entry); more; more = Process32NextW(snap, &entry)) {
                        if (entry.th32ProcessID == pid) { dwm = _wcsicmp(entry.szExeFile, L"dwm.exe") == 0; break; }
                    }
                    CloseHandle(snap);
                }
                dwm_pid_cache = {pid, dwm};
                return dwm;
            };
            const bool dwm_staging = !window.focused() && dwm_front();
            const bool staging = !window.focused() &&
                ((GetClassNameW(GetForegroundWindow(), front_class, 32) &&
                  std::wstring_view(front_class) == L"ForegroundStaging") || dwm_staging);
            const bool settling = renderer.exclusive_settling();
            const std::uint64_t now_ms = GetTickCount64();
            if (!dwm_staging) dwm_since = 0;
            if (window.focused()) {
                host_had_focus = true;
            } else if (!host_had_focus && !staging && !settling && host_shown_at) {
                // focus-return-v1: never got the foreground. Ask again a few times, then pause with
                // "nofocus" so the menu window comes back with its pause screen instead of a round
                // that takes no input.
                if (now_ms - host_shown_at > 3000) {
                    host_focus_lost = true;
                    host_pause_reason = "nofocus";
                    host_pause_detail = {{"minimized", IsIconic(window.handle()) != 0}};
                } else if (now_ms - host_focus_asked_at > 400) {
                    host_focus_asked_at = now_ms;
                    const HWND self = window.handle();
                    if (IsIconic(self)) ShowWindow(self, SW_RESTORE);
                    const DWORD me = GetCurrentThreadId();
                    const DWORD front = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
                    const bool attach = front && front != me && AttachThreadInput(me, front, TRUE);
                    SetForegroundWindow(self);
                    SetFocus(self);
                    if (attach) AttachThreadInput(me, front, FALSE);
                }
            } else if (host_had_focus && (staging || settling) &&
                       !(dwm_staging && dwm_since && now_ms - dwm_since > 3000)) {
                if (dwm_staging && !dwm_since) dwm_since = now_ms;
                if (!staging || (dwm_staging && now_ms - dwm_since > 600)) SetForegroundWindow(window.handle()); // take it back once Windows is done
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
        // drill-locks-v1 (16 Dec 2026): a drill with rules.lockAgent keeps its agent, so the agent key
        // does nothing there (it used to pause and hand the window back to the app).
        // replay-controls-v1: Watch keys. The agent key, restart key and wall spray do not leave the replay.
        const bool replay_on = host && host_phase == HostPhase::playing && drill && drill->playback() &&
            !host_focus_lost && !drill->result().complete;
        // During play the host queue is only read here, for the Watch controls; the rest waits for the menu.
        if (host && drill && drill->playback())
            for (const auto& m : host->take("watch-control")) apply_watch_control(m);
        std::optional<double> replay_seek = replay_on ? pending_replay_seek : std::nullopt; // seconds from the start
        bool replay_to_pause = false; // Esc while watching (the mouse is free, so raw Esc never arrives)
        pending_replay_seek.reset();
        if (replay_on) {
            const double duration = static_cast<double>(drill->playback_size()) * av::sim::tick_seconds;
            double at = static_cast<double>(drill->playback_pos()) * av::sim::tick_seconds;
            static constexpr std::array<double, 5> speeds{.25, .5, 1., 2., 4.};
            const auto bound = [&](const char* bind, unsigned vk) {
                if (!menus->settings().binds.contains(bind)) return false;
                for (const auto& key : menus->settings().binds.at(bind))
                    if (key.is_number_integer() && key.get<long long>() == static_cast<long long>(vk)) return true;
                return false;
            };
            // Pressed this frame (the window must be focused: GetAsyncKeyState sees every window).
            std::vector<unsigned> pressed;
            const bool focused = window.focused();
            const auto poll_key = [&](unsigned vk) {
                const bool now = focused && av::physical_key_down(vk);
                if (now && !replay_keys_held[vk]) pressed.push_back(vk);
                replay_keys_held[vk] = now;
            };
            for (const unsigned vk : {unsigned(VK_SPACE), unsigned(VK_LEFT), unsigned(VK_RIGHT), unsigned(VK_UP),
                                      unsigned(VK_DOWN), unsigned(VK_ESCAPE)}) poll_key(vk);
            for (unsigned vk = '0'; vk <= '9'; ++vk) poll_key(vk);
            for (unsigned vk = VK_NUMPAD0; vk <= VK_NUMPAD9; ++vk) poll_key(vk);
            if (menus->settings().binds.contains("restart"))
                for (const auto& key : menus->settings().binds.at("restart"))
                    if (key.is_number_integer() && key.get<long long>() > 0 && key.get<long long>() < 256 &&
                        key.get<long long>() != VK_LBUTTON) poll_key(static_cast<unsigned>(key.get<long long>()));
            // The bar under the cursor (same pixels the HUD draws in; see the buy menu for the mapping).
            replay_hover = -1;
            std::optional<float> cursor_x;
            POINT cursor{};
            RECT client{};
            if (focused && GetCursorPos(&cursor) && ScreenToClient(window.handle(), &cursor) &&
                GetClientRect(window.handle(), &client) && client.right > 0 && client.bottom > 0) {
                float x = float(cursor.x) * float(renderer.width()) / float(client.right);
                float y = float(cursor.y) * float(renderer.height()) / float(client.bottom);
                float hud_w = float(renderer.width()), hud_h = float(renderer.height());
                if (shown_frame[2] > 0 && shown_frame[3] > 0) {
                    x -= shown_frame[0];
                    y -= shown_frame[1];
                    hud_w = shown_frame[2];
                    hud_h = shown_frame[3];
                }
                const auto lay = ReplayBarLayout::at(hud_w, hud_h);
                replay_hover = lay.hit(x, y);
                cursor_x = x;
                const bool click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
                const bool click_edge = click && !replay_click_held;
                replay_click_held = click;
                if (click_edge) {
                    if (replay_hover == ReplayBarLayout::play) replay_paused = !replay_paused;
                    else if (replay_hover >= ReplayBarLayout::speed0 && replay_hover < ReplayBarLayout::speed0 + 5)
                        replay_speed = ReplayBarLayout::speeds[static_cast<std::size_t>(replay_hover - ReplayBarLayout::speed0)];
                    else if (replay_hover == ReplayBarLayout::timeline) replay_dragging = true;
                }
                if (replay_dragging) {
                    replay_scrub = lay.time_at(x, static_cast<float>(duration));
                    if (!click) { // let go: jump there
                        replay_dragging = false;
                        replay_seek = at = *replay_scrub;
                        replay_scrub.reset();
                    }
                }
            } else {
                replay_click_held = false;
                if (replay_dragging && replay_scrub) replay_seek = at = *replay_scrub;
                replay_dragging = false;
                replay_scrub.reset();
            }
            for (const unsigned k : pressed) {
                if (k == VK_ESCAPE) { replay_to_pause = true; continue; }
                if (bound("restart", k)) { replay_seek = 0.; at = 0.; replay_paused = false; }
                else if (k == VK_SPACE) replay_paused = !replay_paused;
                else if (k == VK_LEFT) { at = std::max(0., replay_seek.value_or(at) - 5.); replay_seek = at; }
                else if (k == VK_RIGHT) { at = std::min(duration, replay_seek.value_or(at) + 5.); replay_seek = at; }
                else if (k == VK_UP || k == VK_DOWN) {
                    auto it = std::ranges::find(speeds, replay_speed);
                    std::size_t i = it == speeds.end() ? 2 : static_cast<std::size_t>(it - speeds.begin());
                    if (k == VK_UP && i + 1 < speeds.size()) ++i;
                    if (k == VK_DOWN && i > 0) --i;
                    replay_speed = speeds[i];
                } else if ((k >= '0' && k <= '9') || (k >= VK_NUMPAD0 && k <= VK_NUMPAD9)) {
                    const unsigned digit = k >= VK_NUMPAD0 ? k - VK_NUMPAD0 : k - '0';
                    at = duration * digit / 10.;
                    replay_seek = at;
                }
            }
        }
        if (replay_seek) {
            // Seek: forward runs the skipped ticks at once (no sound); back builds the round again from
            // memory (same drill, worlds and launch) and runs forward to the target.
            const auto size = drill->playback_size();
            const auto target = std::min<std::size_t>(size > 2 ? size - 2 : 0,
                static_cast<std::size_t>(std::max(0., *replay_seek) / av::sim::tick_seconds));
            const auto keep_kills = [&] {
                for (const auto t : drill->playback_kill_ticks())
                    if (std::ranges::find(replay_kills, t) == replay_kills.end()) replay_kills.push_back(t);
            };
            keep_kills();
            const auto seek_start = std::chrono::steady_clock::now();
            const auto seek_from = drill->playback_pos();
            const bool rebuilt = target < seek_from;
            if (target < drill->playback_pos()) {
                auto file = drill->drill_file();
                auto collision = drill->collision();
                auto projectiles = *drill->camera_world();
                projectiles.set_block_range_enabled(0, drill->projectile_block_count(), true);
                auto ground = drill->ground_world();
                auto launch = drill->build_launch();
                launch.tweaks.reset();
                launch.aim_rush.reset();
                const int rank = drill->build_rank();
                auto agent = drill->build_agent();
                auto ruleset = drill->build_ruleset();
                // Queued frames may still point into this round: let them finish (flush stops the
                // worker), then start a new render thread for the rebuilt round.
                const bool threaded_render = render_thread.has_value();
                if (render_thread) {
                    render_thread->flush();
                    render_thread.reset();
                }
                drill.reset();
                drill.emplace(root, std::move(file), rank, std::move(collision), std::move(projectiles),
                              std::move(ground), std::move(agent), std::move(ruleset), std::move(launch));
                drill->set_easy_aids(host_easy_aids);
                drill->set_playback(host_watch);
                preload_viewmodels(*drill);
                drill->set_tracer_skins({slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
                if (threaded_render) render_thread.emplace(settings.lag, draw, id - 1);
            }
            for (int guard = 0; drill->playback_pos() < target && !drill->result().complete && guard < 100000; ++guard) {
                drill->advance(std::max(av::sim::tick_seconds,
                    std::min(1.0, static_cast<double>(target - drill->playback_pos()) * av::sim::tick_seconds)), nullptr);
            }
            keep_kills();
            if (audio) audio->skip_to(drill->round()); // no burst of the skipped shots and kills
            previous_frame_time = av::monotonic_ns();
            if (host) host->send("watch-seek", {{"from", seek_from}, {"to", drill->playback_pos()}, {"rebuilt", rebuilt},
                {"ms", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - seek_start).count()}});
        }
        const bool agent_locked = drill && drill->drill_file().doc.rules.extras.contains("lockAgent");
        const bool host_agent_pick = host && host_phase == HostPhase::playing && !shop_had_input && !buy_open && !replay_on &&
            !awaiting_agent_release && !agent_locked && agent_key_pressed(sample.edges);
        if (host_agent_pick) host_pause_reason = "agent";
        const bool host_restart = host && host_phase == HostPhase::playing && !shop_had_input && !buy_open && !replay_on &&
            !host_focus_lost && !host_agent_pick && menus->settings().binds.contains("restart") &&
            std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
                if (!edge.down) return false;
                for (const auto& key : menus->settings().binds.at("restart"))
                    if (key.is_number_integer() && key.get<long long>() == static_cast<long long>(edge.key)) return true;
                return false;
            });
        if (host_restart) host_pause_reason = "restart";
        if (replay_to_pause) host_pause_reason = "escape";
        // A WM_KEYDOWN with bit 30 clear is a new press, not the held key that closed the shop.
        // If two taps arrived in one pump, the shop took the first and the second can pause.
        const bool escape_pause = !replay_on && !buy_open && escape_is_exit && escape.count;
        const bool exit_binding = !shop_had_input && !buy_open &&
            std::ranges::any_of(sample.edges, [&](const av::KeyEdge& edge) {
                return !awaiting_escape_release && edge.down &&
                    std::ranges::find(exit_keys, edge.key) != exit_keys.end();
            });
        if (host_focus_lost || replay_to_pause || host_agent_pick || host_restart || escape_pause || exit_binding) {
            if (!menus) {
                break;
            }
            // Rounds hosted by the Electron UI hand every pause (Esc, N agent, restart, focus) back
            // to it. native-ui-removed-v1: a standalone round has no menus, so Esc ends it.
            if (!host) {
                break;
            }
            stop_render_thread();
            if (audio) {
                audio->pause_round();
            }
            menus->escape();
            input.drain(false);
            if (!host_focus_lost && !host_agent_pick && !host_restart && !replay_on &&
                (escape_pause || exit_binding)) announce_pause(true);
            continue;
        }
        // wall-spray-v1 (web OkAdunfX.js Ct(s,"wallSpray") -> onWallSpray): spray the wall in front.
        if (drill && menus && !shop_had_input && !buy_open && !options.play_test && !drill->playback() &&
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
        frame.trace.record(FrameStep::apply_look);
        const av::InputSample empty;
        const bool first_game_input = std::exchange(first_game_frame, false);
        const bool suppress_game_input = buy_open || host_ready_shot || (first_game_input && !options.play_test);
        // buy-release-v1: key releases still reach the round while the buy menu (or an overlay)
        // holds input, or a movement key let go there stays held and the player keeps walking.
        releases_only.edges.clear();
        if (suppress_game_input) {
            for (const auto& edge : sample.edges) {
                if (!edge.down) releases_only.edges.push_back(edge);
            }
        }
        // buy-release-v2 (16 Dec 2026, user: jump + inspect, buy a gun, close the shop -> auto walk): a key
        // let go while input was held (shop open, pause, focus) can miss its release edge, e.g. the frame the
        // shop opens drains input unused. On the first frame back, release every key the round still holds
        // that is up on the keyboard, so no movement key stays stuck.
        av::InputSample resynced;
        if (first_game_input && drill && !drill->playback() && window.focused()) {
            const auto& held = drill->held_keys();
            for (unsigned key = 1; key < 255; ++key) {
                if (held[key] && !av::physical_key_down(key)) {
                    resynced.edges.push_back({key, false, 0});
                }
            }
            if (!resynced.edges.empty()) {
                const auto& base = !suppress_game_input ? sample : releases_only;
                resynced.dx = base.dx;
                resynced.dy = base.dy;
                resynced.wheel = base.wheel;
                resynced.edges.insert(resynced.edges.begin(), base.edges.begin(), base.edges.end());
            }
        }
        const auto input_at = av::asset_trace::now();
        if (!suppress_game_input && drill && !drill->playback() && focused && controls_trace &&
            !controls_trace->finished.load()) frame.controls = controls_trace;
        const auto& game_input = !resynced.edges.empty() ? resynced
            : !suppress_game_input ? sample
            : releases_only.edges.empty() ? empty : releases_only;
        if (drill) {
            drill->apply_input(game_input, menus->settings(), settings);
        } else {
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
            {
                const auto switch_start = av::monotonic_ns();
                const int previous_slot = drill->active_slot();
                const bool fast_test = options.play_test && !options.smoke &&
                                       now - round_started > 2'500'000'000;
                // buy-live-v1: the shop no longer freezes the round (the web paused it to save
                // frames); bots and the timer keep going, only the player's input is held.
                const auto elapsed = host_ready_shot ? 0.0
                    : options.play_test_fixed_step || options.switch_test
                    ? av::sim::tick_seconds
                    : fast_test ? .1
                    : std::min(.1, static_cast<double>(now - previous_frame_time) / 1e9);
                drill->advance(drill->playback() ? (replay_paused ? 0.0 : elapsed * replay_speed) : elapsed,
                               audio ? &*audio : nullptr);
                // studio-take-native-v1: a Studio recording round streams its take to the page
                // (native-round.js -> native-game-bridge.mjs -> window.__aimStudioTake).
                if (host) {
                    if (auto chunk = drill->take_drain()) host->send("studio-take", std::move(*chunk));
                }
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
            frame.weapon.gun_buddy =
                active_ui_prefs().equipped_buddy(drill->skin_key(drill->active_slot()));

            frame.script_target = drill->script_seeing_target();
            frame.drill_seconds = drill->result().time;
            frame.fx_seconds = drill->fx_time();
            // bot-render-pose-v1: AIMVAL_BOT_TICK_POSE=1 restores the tick clock (A/B).
            static const bool bot_tick_time = std::getenv("AIMVAL_BOT_TICK_POSE") != nullptr;
            frame.agent_seconds = bot_tick_time ? -1 : drill->render_seconds(alpha);
            frame.flash_rules = flash_rules;
            frame.blind = drill->blind();
            frame.nearsight = drill->nearsight();
            const auto throws = drill->flash_throws();
            frame.flash_throws.assign(throws.begin(), throws.end());
            const auto xray_id = drill->next_bot_xray_id(presentation->hud.bot_order);
            // cypher-reveal-xray-v1: bots tethered by a Trapwire or pinged by the Spycam dart show their own
            // body through walls (the agent x-ray pass) instead of a floating capsule.
            const auto cypher_revealed = [&, cy_tick = static_cast<std::int64_t>(drill->round().tick())](std::uint32_t id) {
                const auto& st = drill->round().ability_state();
                if (st.agent != av::sim::AgentId::cypher) return false;
                for (const auto& t : st.cyTraps)
                    if (t.active && t.triggeredAtTick >= 0 && t.triggeredBotId == id) return true;
                for (const auto& p : st.cyDartPings)
                    if (p.botId == id && p.lastPingTick >= 0 && cy_tick - p.lastPingTick <= 80) return true;
                return false;
            };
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
            // jett-shell-hide-v1: OkAdunfX.js b.apply(aimPlayerSmoke.ready ? zones [] : zones), the
            // shell spheres only stand in while the real cloud is not loaded.
            const bool real_cloud = agent_smoke && agent_smoke->ready("jett", "enemy");
            for (const auto& zone : cloud.zones) {
                if (real_cloud) break;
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
            // port: app/site/local/bot-ragdoll.mjs as hooked into the actor renderer by
            // original/tools/patch-bot-ragdoll.cjs (update, seen, start, clear).
            ++ragdoll_frame;
            if (drill->round().tick() < ragdoll_tick) {
                bot_ragdolls.clear();
                if (finishers) finishers->stop();
                if (audio) audio->stop_finisher();
            }
            // skin-finishers-v1: read the finishers of the carried skins ahead, drop the others.
            if (finishers && ragdoll_frame % 64 == 1) {
                finishers->want(std::array<std::string_view, 3>{slot_skins[0].id, slot_skins[1].id, slot_skins[2].id});
            }
            ragdoll_tick = drill->round().tick();
            const double ragdoll_now = static_cast<double>(av::monotonic_ns()) / 1e9;
            bot_ragdolls.update(ragdoll_now);
            for (const auto& bot : drill->bots()) {
                const auto tick_position = bot.position + bot.offset;
                const bool bot_air = bot.airPhase != 0;
                if (bot_ragdolls.seen(bot.id, bot.bornTick, bot.alive, bot_air, tick_position.y)) {
                    continue;
                }
                if (!bot.alive && drill_draw->has_agents()) {
                    const auto deaths = drill->bot_deaths();
                    const auto death = std::ranges::find(deaths, bot.id, &DrillBotDeath::id);
                    if (death != deaths.end()) {
                        const auto feet = drill->local_feet();
                        bot_ragdolls.start(bot.id, bot.bornTick, ragdoll_frame, tick_position.y,
                            bot_air, tick_position.x, tick_position.z, feet[0], feet[2],
                            death->region, death->damage, ragdoll_now,
                            drill->floor_below(tick_position.x, tick_position.y, tick_position.z),
                            [&](std::string_view region, std::string_view side, double damage) {
                                return drill_draw->agents().death_clip(region, side, damage);
                            });
                        if (const auto effect = finishers && death->finisher ? finishers->ready(active_skin) : nullptr) {
                            const std::shared_ptr<const av::finisher::Script> script{effect, &effect->script()};
                            std::string clip = script->clip.is_object() ? "finisher-" + script->id : std::string{};
                            if (!clip.empty() && !drill_draw->agents().add_clip(clip, script->clip)) clip.clear();
                            if (const auto at = bot_ragdolls.finish(bot.id, script, std::move(clip), feet[0], feet[2])) {
                                finishers->start(effect, at->feet, at->yaw, ragdoll_now);
                                drill->hold_win(script->length);
                            }
                        }
                    }
                }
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
                        // port: CnrSARj_.js aimLerpPitch + aimApplyBotPitch: the bot looks up or
                        // down at you (the sim's facing pitch, eased and tick-interpolated).
                        agent.pitch = static_cast<float>(pose.pitch);
                        // bot-air-anim-v1: jump / fall / land clips from the sim's air phase.
                        agent.air_phase = pose.airPhase;
                        agent.air_time = pose.airTime;
                        agent.health = bot.health + bot.armor;
                        agent.hurt = drill->shot_effects().recent_hurt(bot.id, drill->fx_time());
                        agent.velocity = glm::vec3(pose.velocity);
                        agent.has_velocity = pose.hasVelocity;
                        agent.grounded = pose.airPhase == 0;
                        agent.reloading = bot.reloading;
                        // Drill shooters reload only when the magazine reaches zero.
                        agent.empty_reload = bot.reloading;
                        agent.shot_serial = bot.shotSerial;
                        // copycat-anim-native-v1: slide / dash / Updraft / glide / satchel clips.
                        agent.cc_ms = bot.ccMs;
                        agent.cc_mst = bot.ccMst;
                        // copycat-ghost-native-v1: Dismiss (state 8) draws her as the purple ghost.
                        if (bot.ccMs == 8) agent.ghost = static_cast<float>(std::max(0.0, 1 - bot.ccMst / .35));
                        agent.cc_velocity = {float(pose.velocity.x), float(pose.velocity.z)};
                        agent.cc_has_velocity = pose.hasVelocity;
                        // raze-bot-anim-v1: COUNTER RAZE ULT bot in its layered Raze clips, drawn
                        // between ticks like the web (razeLocalPose dt = (alpha - 1) / 128).
                        if (bot.razeAnim) {
                            if (const auto* clips = drill->bodies().raze_clips()) {
                                std::array<av::sim::Vec3, av::sim::RazeClips::slots> rt{};
                                std::array<glm::dquat, av::sim::RazeClips::slots> rq{};
                                clips->local_pose(*bot.razeAnim, (alpha - 1) * av::sim::tick_seconds, rt, rq);
                                auto lp = std::make_shared<av::agents::Instance::LocalPose>();
                                const auto bones = clips->slot_bones();
                                for (std::size_t k = 0; k < rt.size(); ++k) {
                                    lp->bones.push_back(static_cast<unsigned>(bones[k]));
                                    lp->translations.emplace_back(rt[k]);
                                    lp->rotations.emplace_back(glm::quat(rq[k]));
                                }
                                agent.local_pose = std::move(lp);
                            }
                        }
                        // bot-red-display-v1: BOT TRACKING's grey bot with red lights.
                        agent.red_display = drill->drill_file().doc.rules.extras.value("botLook", std::string{}) == "red-display";
                        agent.outline_color =
                            static_cast<unsigned>(player_settings().enemy_highlight);
                        // settings-forward-v1: web enemy highlight look (al-display-settings-v1).
                        {
                            const auto& ps = player_settings();
                            const bool drill_outline = drill && drill->track_enemy_outline();
                            agent.outline = ps.enemy_highlight_enabled || drill_outline;
                            // bot-tracking-glow-v1: no-gun tracking drills hide the enemy outline
                            // (strength 0) unless rules.trackEnemyOutline keeps it.
                            if (drill && drill->track_no_fire() && !drill_outline) agent.outline = false;
                            if (const auto glow = drill ? drill->track_glow() : std::nullopt;
                                glow && glow->id == bot.id) {
                                agent.track_part = glow->head ? 2 : 1;
                                agent.track_alpha = glow->alpha;
                            }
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
                        agent.xray = (xray_id && bot.id == *xray_id) || cypher_revealed(bot.id);
                        place_agent_head(agent, shapes, drill->bodies());
                        frame.agents.push_back(agent);
                        bot_ragdolls.shown(agent, ragdoll_frame);
                        continue;
                    }
                    frame.shapes.insert(frame.shapes.end(), shapes.begin(), shapes.end());
                    {
                        std::optional<av::sim::Vec3> own;
                        for (const auto& actor : drill->drill_file().doc.actors) {
                            if (actor.id != bot.templateId) continue;
                            if (actor.extras.value("studioTargetContrast", false)) own = parse_hex_rgb(actor.color);
                            break;
                        }
                        frame.shape_colors.resize(frame.shapes.size() - shapes.size(), std::nullopt);
                        frame.shape_colors.insert(frame.shape_colors.end(), shapes.size(), own);
                    }
                }
            }
            if (finishers && audio) {
                for (const auto* sound : finishers->due(ragdoll_now)) audio->finisher(sound->files, finishers->position());
            }
            bot_ragdolls.emit(frame.agents);
            bot_ragdolls.end_frame(ragdoll_frame);
        } else {
            if (finishers) finishers->stop();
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
        bool streaming_body = false;
        if (presentation) {
            const auto& p = *presentation;
            const auto& pending = transitions[p.slot];
            frame.viewmodel = slot_viewmodels[p.slot];
            if (!frame.viewmodel && (pending.requested || pending.model) && drill) {
                streaming_body = true;
                frame.viewmodel = pending.model;
                frame.arms_placeholder = pending.arms_only(drill->slot_weapon(p.slot));
            }
            active_skin = slot_skins[p.slot].id;
            if (drill) {
                const auto& as = drill->round().ability_state();
                if (as.chamberActive || as.bladestormActive) {
                    if (auto held = ability_viewmodel(drill->weapon().id)) {
                        frame.viewmodel = std::move(held);
                        frame.arms_placeholder = false;
                        streaming_body = false;
                        active_skin = drill->weapon().id;
                    }
                }
                // bot-tracking-nogun-v1 (DXHU7cEs.js __aimNoGun): no-gun tracking drills draw no gun.
                if (drill->track_no_fire()) { frame.viewmodel.reset(); streaming_body = false; }
            }
            if (av::asset_trace::enabled() && drill) {
                const auto agent = drill->round().ability_state().agent;
                if (last_trace_agent && *last_trace_agent != agent) {
                    expected_arms = agent_parts(agent).arms;
                    av::asset_trace::request(agent_trace, selection_started, "agent.arms-present", expected_arms);
                }
                last_trace_agent = agent;
                if (last_trace_slot >= 0 && last_trace_slot != p.slot &&
                    (!model_trace[p.slot] || model_trace[p.slot]->finished.load()))
                    av::asset_trace::request(model_trace[p.slot], input_at, "slot.present", active_skin);
                last_trace_slot = p.slot;
                const auto& pending = model_trace[p.slot];
                if (!streaming_body && pending && !pending->finished.load() && pending->target == active_skin)
                    frame.shown_model = pending;
                if (agent_trace && !agent_trace->finished.load() && frame.weapon.player_arms == expected_arms)
                    frame.shown_agent = agent_trace;
            }
            if (frame.weapon.reload_done && !(frame.viewmodel && frame.viewmodel->reload_tail(frame.weapon.reload_seconds))) {
                frame.weapon.reload_done = false; // reload-tail-v1
                frame.weapon.reload_seconds = -1.f;
            }
            frame.kill_skin = active_skin;
            // Skin state and kill finisher sound (av/core/skin_state.hpp, docs/SKINS_VFX.md).
            if (audio && drill) {
                audio->set_skin_state(frame.viewmodel ? frame.viewmodel->skin_state_program() : nullptr,
                                      av::skin_state_inputs(frame.weapon));
                // The frame drawn last counted the breaks; after a weapon change only what comes from here on is heard.
                const auto* held = frame.viewmodel.get();
                const unsigned cracks = held ? held->skin_cracks() : 0;
                if (held && held == cracks_of && cracks != cracks_heard) {
                    const auto program = held->skin_state_program();
                    if (program && program->meter && !program->meter->crack.files.empty()) {
                        const auto& crack = program->meter->crack;
                        (void)audio->play_skin_sound(crack.files[cracks % crack.files.size()], crack.gain);
                    }
                }
                cracks_of = held;
                cracks_heard = cracks;
                if (frame.weapon.finisher_event != finisher_heard) {
                    finisher_heard = frame.weapon.finisher_event;
                    const auto* finisher = frame.viewmodel ? frame.viewmodel->finisher() : nullptr;
                    if (finisher_heard && finisher && !finisher->sound.empty() &&
                        frame.weapon.eliminations >= finisher->min_kills) {
                        (void)audio->play_skin_sound(finisher->sound, finisher->sound_gain);
                    }
                }
            }
            frame.hud = p.crosshair;
            frame.hud.scope_skin = active_skin;
            frame.damage_angle = p.damage_angle;
            frame.ingame_hud = std::move(presentation->hud);
            {
                // .al-arena-tag: "N change agent" (the N picker below, or the host's picker via
                // agent-picker-host-v1; blocked online and in menu flows) plus the buy menu key when
                // buy-menu-v1 allows it -- the same test as buy_allowed.
                std::string tag;
                // hud-keys-v1: the hint shows the bound key (Settings > Controls), not a fixed N.
                if (host)
                    tag = (menus ? hud_keybind_label(menus->settings().binds, "agentPicker", "N")
                                 : std::string("N")) + " change agent";
                if (menus && drill && !options.play_test && !options.script &&
                    !drill->result().complete && !drill->result().playerDied &&
                    menus->selected().buy_menu) {
                    if (!tag.empty()) tag += " \xc2\xb7 ";
                    tag += hud_keybind_label(menus->settings().binds, "buyMenu", "B") + " buy menu";
                }
                frame.ingame_hud.arena_tag = std::move(tag);
            }
            if (drill && drill->playback()) {
                // replay-controls-v1: the Watch bar; no agent or buy hint while watching.
                frame.ingame_hud.arena_tag.clear();
                ReplayHud rp;
                rp.name = replay_name;
                rp.seconds = static_cast<float>(static_cast<double>(drill->playback_pos()) * av::sim::tick_seconds);
                rp.duration = static_cast<float>(static_cast<double>(drill->playback_size()) * av::sim::tick_seconds);
                rp.speed = static_cast<float>(replay_speed);
                rp.paused = replay_paused;
                rp.hover = replay_hover;
                rp.scrub = replay_scrub;
                for (const auto t : replay_kills) rp.kills.push_back(static_cast<float>(static_cast<double>(t) * av::sim::tick_seconds));
                for (const auto t : drill->playback_kill_ticks())
                    if (std::ranges::find(replay_kills, t) == replay_kills.end())
                        rp.kills.push_back(static_cast<float>(static_cast<double>(t) * av::sim::tick_seconds));
                frame.ingame_hud.replay = std::move(rp);
            }
            // ability-key-labels-v1: the ability bar shows the bound keys (agent keybinds from the
            // host map onto ability1..ultimate), not fixed C/Q/E/X.
            if (menus) {
                const auto& binds = menus->settings().binds;
                constexpr std::array<std::pair<const char*, const char*>, 4> slots{{
                    {"ability1", "C"}, {"ability2", "Q"}, {"ability3", "E"}, {"ultimate", "X"}}};
                for (std::size_t i = 0; i < slots.size() && i < frame.ingame_hud.abilities.size(); ++i) {
                    frame.ingame_hud.abilities[i].key = hud_keybind_label(binds, slots[i].first, slots[i].second);
                }
            }
            // player-ropes-v1: web iM() rope prompt text.
            if (menus && drill) {
                if (const auto rope = drill->round().rope_hint()) {
                    const auto& binds = menus->settings().binds;
                    const auto use = hud_keybind_label(binds, "use", "F");
                    const auto jump = hud_keybind_label(binds, "jump", "Space");
                    frame.ingame_hud.rope_hint = !rope->attached ? "Press " + use + " to grab the rope"
                        : rope->canDetach ? "Press " + use + " to let go \xc2\xb7 " + jump + " to jump off"
                        : jump + " to jump off";
                }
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
            if (drill && !drill->result().complete)
                frame.ingame_hud.shot_graph_mode = menus->settings().shot_graph;
            {
                const auto& binds = menus->settings().binds;
                const auto slot_for = [&](std::string_view wid) -> int {
                    for (int s : {0, 1, 2}) {
                        const auto sw = drill ? std::string_view(drill->slot_weapon(s)) : std::string_view{};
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
                const double reload_total = gun.reloadDurationSeconds > 0
                    ? gun.reloadDurationSeconds : def.reloadSeconds;
                if (gun.reloadEndTick != 0 && reload_total > 0) {
                    const double left = static_cast<double>(gun.reloadEndTick - gun.tick)
                        * av::sim::tick_seconds;
                    frame.ingame_hud.reload_progress = static_cast<float>(
                        std::clamp(1.0 - left / reload_total, 0.0, 1.0));
                }
                // hud-parity-v1: web damage arc. Direction is fixed at the hit
                // (web ov(): 0 = ahead, + = right) and fades out over 1.2 s.
                const auto hits = drill->result().enemyShotsHit;
                const double now = drill->fx_time();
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
                frame.ingame_hud.blinded = frame.blind.active(frame.drill_seconds);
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
                death_feet = drill ? drill->local_feet()
                    : std::array<float, 3>{frame.map_camera.eye[0],
                                           frame.map_camera.eye[1] - 1.52f,
                                           frame.map_camera.eye[2]};
                death_look = {};
                allowed_smoothed = std::numeric_limits<float>::infinity();
                death_born = id;
                self_corpse.reset();
                if (drill && drill_draw && drill_draw->has_agents()) {
                    // Model faces +Z turned by yaw; the camera looks along (-sin yaw, -cos yaw).
                    const float body_yaw = death_camera->yaw + std::numbers::pi_v<float>;
                    const auto& killed = drill->player_death();
                    const auto from = killed.from.value_or(std::array<float, 3>{
                        death_feet[0] - std::sin(body_yaw), death_feet[1],
                        death_feet[2] - std::cos(body_yaw)}); // unknown: from the front
                    const auto side = BotRagdolls::damage_side(body_yaw,
                        from[0] - death_feet[0], from[2] - death_feet[2]);
                    if (auto clip = drill_draw->agents().death_clip(killed.region, side, killed.damage)) {
                        const auto agent = drill->round().ability_state().agent;
                        self_corpse_clip = std::move(clip->key);
                        self_corpse_hold = clip->hold;
                        av::agents::Instance body{0x7fffff00u, death_born,
                            glm::vec3(death_feet[0], death_feet[1], death_feet[2]), body_yaw, 1.f, 0.f,
                            player_look(agent), "stand", {}, false};
                        body.outline = false;
                        body.xray = false;
                        body.dead = true;
                        self_corpse = body;
                    }
                }
            }
            const double death_dt = started ? 0.0
                : options.play_test_fixed_step ? av::sim::tick_seconds
                : std::clamp(static_cast<double>(now_ns - last_death_frame_ns) / 1e9, 0.0, 0.1);
            last_death_frame_ns = now_ns;
            last_death_age = age;
            frame.death_age = age;

            const double path_age = age * 2; // death-cam-fast-v1: pull-back in 0.5 s (was 1 s)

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
            const av::sim::ProjectileWorld* world = drill ? drill->camera_world() : nullptr;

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

            // A wall can keep the camera inside the corpse long after the pull-back ends.
            if (self_corpse && death_body_visible(death_camera->eye, frame.map_camera.eye)) {
                auto body = *self_corpse;
                body.death_clip = self_corpse_clip;
                body.death_seconds = std::min(age, self_corpse_hold);
                frame.agents.push_back(body);
            }
            if (presentation->killer_id) {
                const auto killer = std::ranges::find(frame.agents, presentation->killer_id,
                                                      &av::agents::Instance::id);
                if (killer != frame.agents.end()) {
                    killer->outline = true;
                }
            }
            frame.hud.scope = 0;
            frame.viewmodel.reset();
            frame.damage_angle.reset();
            frame.ingame_hud.dead = true;
            frame.combat_report = std::move(presentation->combat_report);
        } else {
            death_camera.reset();
            self_corpse.reset();
            death_feet = {};
            death_look = {};
            allowed_smoothed = std::numeric_limits<float>::infinity();
            last_death_age = 0;
            last_death_frame_ns = 0;
        }
        if (drill && !frame.ingame_hud.dead && drill->round().ability_state().cyCamPossessed
            && drill->round().ability_state().cyCam.active) {
            const auto& cam = drill->round().ability_state().cyCam;
            frame.map_camera.eye = {static_cast<float>(cam.position.x),
                                    static_cast<float>(cam.position.y),
                                    static_cast<float>(cam.position.z)};
            frame.map_camera.yaw = static_cast<float>(cam.yaw);
            frame.map_camera.pitch = static_cast<float>(cam.pitch);
            frame.hud.scope = 0;
            frame.viewmodel.reset();
            streaming_body = false;
        }
        // F6 is a local animation preview. The simulation always aims from the original eye.
        const bool preview_key = window.focused() && av::physical_key_down(VK_F6);
        if (!drill || drill->playback()) body_preview = false;
        else if (preview_key && !preview_key_down && !suppress_game_input)
            body_preview = !body_preview;
        preview_key_down = preview_key;
        // Update the player every frame, including when the feet are outside the camera.
        if ((player_settings().first_person_legs || body_preview) && drill && drill_draw &&
            drill_draw->has_agents() && (frame.viewmodel || streaming_body) && !frame.weapon.hidden &&
            !frame.ingame_hud.dead && !drill->result().playerDied && frame.hud.scope == 0) {
            const auto& player = drill->round().player();
            const auto& gun = drill->round().weapon_state();
            const auto& abilities = drill->round().ability_state();
            const auto& vm = frame.weapon;
            const auto feet = drill->body_feet(drill->alpha());
            const bool blades = abilities.bladestormActive;
            frame.player_weapon = blades ? "bladestorm" : vm.is_melee ? "melee" : drill->weapon().id;
            av::agents::Instance body{0x7fffff01u, 0,
                {float(feet.x), float(feet.y), float(feet.z)},
                vm.camera_yaw + std::numbers::pi_v<float>, 1.f, vm.crouch_alpha,
                player_look(abilities.agent), "stand", {}, vm.ads > .5f};
            body.local_player = true;
            body.hurt = drill->shot_effects().recent_hurt(body.id, drill->fx_time());
            body.first_person = true;
            body.pitch = frame.map_camera.pitch;
            body.self_distance = .01f * player_settings().legs_offset_cm;
            if (const int fov = player_settings().legs_fov; fov > 0) {
                constexpr float half_angle = std::numbers::pi_v<float> / 360.f;
                body.legs_projection = std::tan(frame.map_camera.fov_16_9 * half_angle) /
                                       std::tan(float(fov) * half_angle);
            }
            const auto air = drill->body_air();
            body.air_phase = air.phase;
            body.air_time = air.age;
            body.outline = false;
            body.velocity = glm::vec3(player.velocity);
            body.has_velocity = true;
            body.grounded = player.grounded;
            body.reloading = vm.reload_seconds >= 0;
            body.reload_end = gun.reloadEndTick;
            body.reload_duration = vm.reload_duration_seconds;
            body.empty_reload = vm.empty_reload;
            // The interpolated view excludes melee inspect events and shots from the previous slot.
            const bool shot = vm.fire_tick >= 0 && vm.fire_seconds >= 0 && vm.fire_seconds <= vm.equip_seconds;
            body.firing = shot && vm.fire_seconds < .12f;
            body.shot_serial = shot ? static_cast<std::uint64_t>(vm.fire_tick) + 1 : 0;
            body.melee_alt = vm.melee_heavy;
            body.equipping = vm.equip_seconds >= 0 && vm.equip_seconds < 2.f;
            body.weapon_seconds = body.reloading ? vm.reload_seconds : body.firing ? vm.fire_seconds :
                                  body.equipping ? vm.equip_seconds : -1.f;
            if (abilities.agent == av::sim::AgentId::jett) {
                body.cast = vm.ability_clip;
                body.cast_seconds = vm.ability_clip_time;
                body.blades_active = blades;
                body.blade_count = vm.bladestorm_knives;
                body.blade_index = vm.bladestorm_throw_index;
                body.blade_burst = vm.bladestorm_burst;
                body.blade_seconds = shot ? vm.fire_seconds : -1.f;
                body.quick_equip = vm.bladestorm_quick;
                if (body.cast.empty() && body.equipping) body.cast_seconds = vm.equip_seconds;
            }
            if (frame.player_weapon == "tourdeforce") body.quick_equip = !vm.tourdeforce_initial_equip;
            if (body_preview && vm.ads < .01f && drill->camera_world()) {
                auto& camera = frame.map_camera;
                const auto f = av::map_forward(camera.yaw, camera.pitch);
                const av::sim::Vec3 forward{f[0], f[1], f[2]};
                const av::sim::Vec3 right{std::cos(camera.yaw), 0., -std::sin(camera.yaw)};
                const auto up = glm::cross(right, forward);
                const av::sim::Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
                const auto boom = -2.45 * forward + .45 * right + .14 * up;
                double length = glm::length(boom);
                const auto dir = boom / length;
                for (auto shift : {av::sim::Vec3{}, .16 * right, -.16 * right, .16 * up, -.16 * up}) {
                    if (const auto hit = drill->camera_world()->raycast_solid(eye + shift, dir, length))
                        length = std::max(0., hit->distance - .18);
                }
                if (length > .72) {
                    const auto pos = eye + dir * length;
                    frame.preview_eye = std::array<float, 3>{float(pos.x), float(pos.y), float(pos.z)};
                    body.first_person = false;
                    frame.viewmodel.reset();
                }
            }
            if (!body.first_person || player_settings().first_person_legs)
                frame.agents.push_back(std::move(body));
        }
        if (menus && drill && !frame.ingame_hud.dead && frame.ingame_hud.rope_hint.empty()) {
            const auto& st = drill->round().ability_state();
            if (st.enabled && st.agent == av::sim::AgentId::cypher && !st.cyCages.empty()) {
                const auto fwd = av::map_forward(frame.map_camera.yaw, frame.map_camera.pitch);
                const glm::dvec3 eye(frame.map_camera.eye[0], frame.map_camera.eye[1], frame.map_camera.eye[2]);
                const glm::dvec3 aim(fwd[0], fwd[1], fwd[2]);
                const double cosMax = std::cos(30.0 * std::numbers::pi / 180.0);
                for (const auto& cage : st.cyCages) {
                    if (!cage.landed || cage.activated) continue;
                    const glm::dvec3 to = cage.position - eye;
                    const double len = glm::length(to);
                    if (len < 1e-4 || glm::dot(aim, to / len) >= cosMax) {
                        const auto use = hud_keybind_label(menus->settings().binds, "use", "F");
                        frame.ingame_hud.rope_hint = "Press " + use + " to trigger Cyber Cage";
                        break;
                    }
                }
            }
        }
        if (presentation) frame.fade = static_cast<float>(presentation->fade);
        if (audio && (drill || free_camera)) {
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
        const bool preview_frame = host_ready_shot && host && !render_thread;
        frame.preview_shot = preview_frame;
        if (render_thread) {
            render_thread->submit(std::move(frame));
        } else {
            draw(frame);
        }
        if (preview_frame) {
            // start-preview-v1: save the frozen spawn frame (world + gun, no native HUD) and send
            // "ready" with its path; the page shows it behind its start screen.
            host_ready_shot = false;
            if (host_last_frame) {
                try {
                    const auto shot = std::filesystem::temp_directory_path() /
                        ("aimval-start-" + std::to_string(GetCurrentProcessId()) + ".jpg");
                    save_texture_jpeg(shot, renderer.device(), renderer.context(), host_last_frame.Get());
                    const auto u8 = shot.u8string();
                    host_ready_payload["frame"] = std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
                } catch (...) {
                }
            }
            if (audio) audio->mixer.stop();
            menus->set_screen(Screen::pause);
            host_phase = HostPhase::ready;
            host->send("ready", std::exchange(host_ready_payload, nlohmann::json{}));
        }
        ++id;
        if (script_runner && script_now && script_runner->should_end(*script_now)) {
            break;
        }
        if (death_captured && !options.play_test) break;
        if (presentation && presentation->result && presentation->result->stats.complete &&
            (!presentation->death_age || presentation->fade >= 1) && !presentation->win_coast) {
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
    if (options.death_shot && !death_captured) {
        throw std::runtime_error("Session ended before the death PNG capture");
    }
    assets::report_memory(renderer.device()); // includes lifetime process peaks at normal shutdown
    auto report = make_report(results, options, settings, latency, renderer, cap);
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
                           {"viewmodel_pack", av::path_text(drill_skin.pack)},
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
