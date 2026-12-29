#include "host_settings.hpp"
#include "host_settings_crosshair.hpp"
#include "av/core/skin_levels.hpp"
#include "../../engine/render/viewmodel/glow_math.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace aimval {
namespace {

using json = nlohmann::json;

constexpr std::array<std::string_view, 9> ranks{
    "iron", "bronze", "silver", "gold", "platinum", "diamond", "ascendant", "immortal", "radiant"};

const std::string* text(const json& storage, std::string_view key)
{
    const auto it = storage.find(std::string(key));
    return it != storage.end() && it->is_string() ? it->get_ptr<const std::string*>() : nullptr;
}

std::optional<double> number(const std::string& value)
{
    char* end = nullptr;
    const double result = std::strtod(value.c_str(), &end);
    if (value.empty() || end != value.c_str() + value.size() || !std::isfinite(result)) {
        return std::nullopt;
    }
    return result;
}

std::optional<json> object(const std::string& value)
{
    auto parsed = json::parse(value, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) return std::nullopt;
    return parsed;
}

// Per-agent web actions -> AimVal's shared ability slots (C, Q, E, X in the game).
// port: app/site/next/js/Dc2Dm9E6.js (default keybinds, agent-keybinds-v1)
struct AgentAction {
    std::string_view agent, web, slot;
};
constexpr AgentAction agent_actions[]{
    {"jett", "cloudburst", "ability1"}, {"jett", "updraft", "ability2"},
    {"jett", "tailwind", "ability3"},   {"jett", "bladestorm", "ultimate"},
    {"neon", "highGear", "ability3"},
    {"chamber", "headhunter", "ability2"}, {"chamber", "tourdeforce", "ultimate"},
    {"reyna", "reynaDevour", "ability2"},  {"reyna", "reynaDismiss", "ability3"},
    {"iso", "isoDoubleTap", "ability3"},
    {"raze", "razeBlastPack", "ability2"}, {"raze", "razeShowstopper", "ultimate"},
    {"cypher", "cloudburst", "ability1"}, {"cypher", "updraft", "ability2"},
    {"cypher", "tailwind", "ability3"},
    // cypher-keybinds-v1 (18 Dec 2026, user): Cypher's own Controls tab. Applied after the Jett keys above, so a
    // save from before (no cypher* keys) still plays with the Jett keys he used.
    {"cypher", "cypherTrapwire", "ability1"}, {"cypher", "cypherCage", "ability2"},
    {"cypher", "cypherSpycam", "ability3"},
    // hush-kit-v1: Hush plays with the Jett keys (C, Q, E, X) until she has her own Controls tab.
    {"hush", "cloudburst", "ability1"}, {"hush", "updraft", "ability2"},
    {"hush", "tailwind", "ability3"},   {"hush", "bladestorm", "ultimate"},
};

// Web actions with the same name in AimVal's default-binds.json.
constexpr std::string_view shared_actions[]{
    "moveForward", "moveBack", "moveLeft", "moveRight", "jump", "glide", "crouch", "walk", "use",
    "fire", "ads", "adsZoom2", "reload", "equipPrimary", "equipSecondary", "equipMelee",
    "inspect", "bigMap", "buyMenu", "wallSpray", "restart", "agentPicker", // agent-key-v1
    "equipLast", // equip-last-v1
};

std::optional<json> binds_from(const json& web_row)
{
    if (!web_row.is_array()) return std::nullopt;
    json keys = json::array();
    for (const auto& key : web_row) {
        if (key.is_null()) {
            keys.push_back(0);
        } else if (key.is_string()) {
            const auto vk = host_key_code(key.get<std::string>());
            if (!vk) return std::nullopt;
            keys.push_back(vk);
        } else {
            return std::nullopt;
        }
    }
    return keys;
}

void apply_angle_aids_side(const json& side, AngleAidSettings& dst)
{
    if (!side.is_object()) return;
    if (side.contains("killOrder") && side["killOrder"].is_boolean()) {
        dst.kill_order = side["killOrder"].get<bool>();
    }
    if (side.contains("aimLine") && side["aimLine"].is_boolean()) {
        dst.height_tick = side["aimLine"].get<bool>();
    }
    if (side.contains("headLines") && side["headLines"].is_boolean()) {
        dst.wall_lines = side["headLines"].get<bool>();
    }
    if (side.contains("nextBotXray") && side["nextBotXray"].is_boolean()) {
        dst.next_bot_xray = side["nextBotXray"].get<bool>();
    }
    if (side.contains("minimapBots") && side["minimapBots"].is_boolean()) {
        dst.minimap_bots = side["minimapBots"].get<bool>();
    }
}

// port: app/site/aim-tracers/settings.mjs (sanitize)
void apply_tracer_look(const json& src, TracerLook& look, bool shooter)
{
    if (src.contains("enabled") && src["enabled"].is_boolean()) {
        look.enabled = src["enabled"].get<bool>();
    }
    if (src.contains("color") && src["color"].is_string()) {
        const auto& color = src["color"].get_ref<const std::string&>();
        if (valid_tracer_color(color)) look.color = color;
    }
    for (const auto& range : tracer_ranges) {
        if (!shooter && range.value == &TracerLook::chance) continue;
        if (const auto it = src.find(range.key);
            it != src.end() && it->is_number() && std::isfinite(it->get<double>())) {
            look.*range.value = std::clamp(it->get<double>(), range.min, range.max);
        }
    }
    if (shooter) {
        if (const auto it = src.find("frequency");
            it != src.end() && it->is_number() && std::isfinite(it->get<double>())) {
            look.frequency = static_cast<int>(
                std::llround(std::clamp(it->get<double>(), 1.0, 10.0)));
        }
        if (src.contains("random") && src["random"].is_boolean()) {
            look.random = src["random"].get<bool>();
        }
    }
}

}  // namespace

unsigned host_key_code(std::string_view code)
{
    if (code.size() == 4 && code.starts_with("Key") && code[3] >= 'A' && code[3] <= 'Z') {
        return static_cast<unsigned>(code[3]);
    }
    if (code.size() == 6 && code.starts_with("Digit") && code[5] >= '0' && code[5] <= '9') {
        return static_cast<unsigned>(code[5]);
    }
    if (code.size() == 7 && code.starts_with("Numpad") && code[6] >= '0' && code[6] <= '9') {
        return 0x60u + static_cast<unsigned>(code[6] - '0');
    }
    if (code.size() >= 2 && code.size() <= 3 && code[0] == 'F') {
        const int n = std::atoi(std::string(code.substr(1)).c_str());
        if (n >= 1 && n <= 24) return 0x70u + static_cast<unsigned>(n - 1);
    }
    static constexpr std::pair<std::string_view, unsigned> named[]{
        {"Mouse0", 0x01}, {"Mouse1", 0x04}, {"Mouse2", 0x02}, {"Mouse3", 0x05}, {"Mouse4", 0x06},
        {"WheelUp", 255}, {"WheelDown", 256},
        {"Space", 0x20}, {"Tab", 0x09}, {"Enter", 0x0D}, {"Escape", 0x1B}, {"Backspace", 0x08},
        {"CapsLock", 0x14}, {"ShiftLeft", 0xA0}, {"ShiftRight", 0xA1}, {"ControlLeft", 0xA2},
        {"ControlRight", 0xA3}, {"AltLeft", 0xA4}, {"AltRight", 0xA5},
        {"ArrowLeft", 0x25}, {"ArrowUp", 0x26}, {"ArrowRight", 0x27}, {"ArrowDown", 0x28},
        {"Insert", 0x2D}, {"Delete", 0x2E}, {"Home", 0x24}, {"End", 0x23},
        {"PageUp", 0x21}, {"PageDown", 0x22},
        {"Backquote", 0xC0}, {"Minus", 0xBD}, {"Equal", 0xBB}, {"BracketLeft", 0xDB},
        {"BracketRight", 0xDD}, {"Backslash", 0xDC}, {"Semicolon", 0xBA}, {"Quote", 0xDE},
        {"Comma", 0xBC}, {"Period", 0xBE}, {"Slash", 0xBF},
        {"IntlBackslash", 0xE2}, {"IntlRo", 0xC1}, {"IntlYen", 0xC2}, {"ContextMenu", 0x5D}, // physical-keys-v1
        {"NumpadAdd", 0x6B}, {"NumpadSubtract", 0x6D}, {"NumpadMultiply", 0x6A},
        {"NumpadDivide", 0x6F}, {"NumpadDecimal", 0x6E}, {"NumpadEnter", 0x0D},
    };
    for (const auto& [name, vk] : named) {
        if (name == code) return vk;
    }
    return 0;
}

std::optional<int> host_rank(const json& value)
{
    if (value.is_number_integer()) {
        const int rank = value.get<int>();
        if (rank >= 0 && rank < static_cast<int>(ranks.size())) return rank;
    } else if (value.is_string()) {
        for (std::size_t i = 0; i < ranks.size(); ++i) {
            if (ranks[i] == value.get<std::string>()) return static_cast<int>(i);
        }
    }
    return std::nullopt;
}

int host_enemy_highlight(std::string_view color)
{
    std::string lower;
    lower.reserve(color.size());
    for (const char ch : color) {
        lower.push_back((ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch);
    }
    if (lower == "purple") return 1;
    if (lower == "yellow") return 2;
    if (lower == "red") return 0;

    if (lower.size() != 7 || lower.front() != '#') return 0;
    for (std::size_t i = 1; i < 7; ++i) {
        const char ch = lower[i];
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return 0;
    }
    unsigned rgb = 0;
    const auto [ptr, ec] = std::from_chars(lower.data() + 1, lower.data() + 7, rgb, 16);
    if (ec != std::errc{} || ptr != lower.data() + 7) return 0;

    const int r = static_cast<int>((rgb >> 16) & 0xffu);
    const int g = static_cast<int>((rgb >> 8) & 0xffu);
    const int b = static_cast<int>(rgb & 0xffu);
    const int max_c = std::max({r, g, b});
    const int min_c = std::min({r, g, b});
    const int delta = max_c - min_c;
    // Low-saturation / white swatches fall back to AimVal's default red outline.
    if (delta < 25) return 0;

    double hue = 0.0;
    if (max_c == r) {
        hue = 60.0 * std::fmod(static_cast<double>(g - b) / delta, 6.0);
    } else if (max_c == g) {
        hue = 60.0 * (static_cast<double>(b - r) / delta + 2.0);
    } else {
        hue = 60.0 * (static_cast<double>(r - g) / delta + 4.0);
    }
    if (hue < 0.0) hue += 360.0;

    // Web VALORANT presets: #ffec03 (55.5 deg) -> Yellow, #ff00e7 (305.6 deg) -> Purple,
    // #ff1b00 (6.4 deg) -> Red. Custom/swatch colours map to the closest of the three.
    if (hue >= 35.0 && hue <= 170.0) return 2;
    if (hue > 170.0 && hue <= 335.0) return 1;
    return 0;
}

HostSettingsReport apply_host_storage(const json& storage, PlayerSettings& settings,
                                      UiPreferences& prefs)
{
    HostSettingsReport report;
    if (!storage.is_object()) return report;
    const auto ok = [&](std::string_view key) { report.applied.emplace_back(key); };
    const auto bad = [&](std::string_view key) { report.invalid.emplace_back(key); };

    if (const auto* v = text(storage, "al-crosshair-v1")) {
        if (auto decoded = decode_host_crosshair(*v)) {
            settings.crosshair = std::move(*decoded);
            ok("al-crosshair-v1");
        } else {
            bad("al-crosshair-v1");
        }
    }

    if (const auto* v = text(storage, "al-sensitivity-v1")) {
        const auto value = number(*v);
        if (value && *value > 0 && *value <= 10) { settings.sensitivity = *value; ok("al-sensitivity-v1"); }
        else bad("al-sensitivity-v1");
    }
    if (const auto* v = text(storage, "es-mouse-dpi")) {
        const auto value = number(*v);
        if (value && *value >= 1 && *value <= 100000) { settings.dpi = static_cast<int>(*value); ok("es-mouse-dpi"); }
        else bad("es-mouse-dpi");
    }

    // web-frame-meter-v1: app/frame-meter.js: aim-frame-meter-v2 "1"/"0" (on when unset),
    // aim-frame-meter-mode "details" else "on". Native: 0 off, 1 compact, 2 details.
    {
        const auto* on = text(storage, "aim-frame-meter-v2");
        const auto* mode = text(storage, "aim-frame-meter-mode");
        if (on || mode) {
            const bool enabled = !on || *on == "1";
            settings.performance_counter = !enabled ? 0 : (mode && *mode == "details") ? 2 : 1;
            ok("aim-frame-meter-v2");
        }
    }
    // web-shot-graph-v1: app/shooting-error.js es-shot-graph "off" | "graph" | "numbers".
    if (const auto* v = text(storage, "es-shot-graph")) {
        const auto found = std::ranges::find(shot_graph_mode_names, *v);
        if (found != shot_graph_mode_names.end()) {
            settings.shot_graph = static_cast<ShotGraphMode>(found - shot_graph_mode_names.begin());
            ok("es-shot-graph");
        } else {
            bad("es-shot-graph");
        }
    }

    // One JSON object for the Settings > Video/Controls/General pages.
    if (const auto* v = text(storage, "al-display-settings-v1")) {
        if (const auto display = object(*v)) {
            const auto& d = *display;
            const auto positive = [&](const char* field, double& out) {
                if (d.contains(field) && d[field].is_number() && d[field].get<double>() > 0 &&
                    d[field].get<double>() <= 10) {
                    out = d[field].get<double>();
                }
            };
            positive("adsSensitivity", settings.ads);
            positive("scopedSensitivity", settings.scope);
            // graphics-preset-v1: Video > Graphics preset (BiMsX6Xn.js: Compatibility .5, Performance
            // .75, Balanced 1, Quality 1.25). Same steps as native render_scale_options.
            if (d.contains("renderScale") && d["renderScale"].is_number() &&
                valid_render_scale(d["renderScale"].get<double>())) {
                settings.render_scale = d["renderScale"].get<double>();
            }
            // port: app/site/next/js/BiMsX6Xn.js (R_ aspectMethod/screenScaling/resolution, vA)
            if (d.contains("aspectMethod") && d["aspectMethod"].is_string()) {
                const auto m = d["aspectMethod"].get<std::string>();
                if (m == "fill" || m == "letterbox" || m == "valorant") settings.aspect_method = m;
            }
            if (d.contains("screenScaling") && d["screenScaling"].is_string()) {
                const auto m = d["screenScaling"].get<std::string>();
                if (m == "stretch" || m == "fit") settings.screen_scaling = m;
            }
            settings.resolution_width = settings.resolution_height = 0;
            if (d.contains("resolution") && d["resolution"].is_string()) {
                unsigned w = 0, h = 0;
                char x = 0;
                std::istringstream in(d["resolution"].get<std::string>());
                if (in >> w >> x >> h && x == 'x' && w >= 640 && w <= 7680 && h >= 480 && h <= 4320 &&
                    double(w) / h >= 1 && double(w) / h <= 4) {
                    settings.resolution_width = w;
                    settings.resolution_height = h;
                }
            }
            if (d.contains("crouchToggle") && d["crouchToggle"].is_boolean()) {
                settings.crouch_toggle = d["crouchToggle"].get<bool>();
            }
            // scroll-weapon-switch-v1: Settings > Controls "Scroll to switch weapons" (Dc2Dm9E6.js).
            if (d.contains("scrollWeaponSwitch") && d["scrollWeaponSwitch"].is_boolean()) {
                settings.scroll_cycle = d["scrollWeaponSwitch"].get<bool>();
            }
            if (d.contains("adsMode") && d["adsMode"].is_string()) {
                settings.ads_toggle = d["adsMode"].get<std::string>() != "hold";
            }
            if (d.contains("viewModelHand") && d["viewModelHand"].is_string()) {
                settings.left_handed = d["viewModelHand"].get<std::string>() == "left";
            }
            // BiMsX6Xn.js:19 viewModelFov (default 70, Dc2Dm9E6.js slider 60..130).
            if (d.contains("viewModelFov") && d["viewModelFov"].is_number()) {
                const double fov = d["viewModelFov"].get<double>();
                if (fov >= 60 && fov <= 130) settings.viewmodel_fov = static_cast<float>(fov);
            }
            if (d.contains("invertMouseY") && d["invertMouseY"].is_boolean()) {
                settings.invert_mouse_y = d["invertMouseY"].get<bool>();
            }
            // native-video-v1: Video > Frame rate (video-settings.js): Match display = the monitor's
            // refresh rate, Unlimited = 0, Custom = maxFps.
            if (d.contains("frameMode") && d["frameMode"].is_string()) {
                const auto mode = d["frameMode"].get<std::string>();
                const int max_fps = d.contains("maxFps") && d["maxFps"].is_number()
                    ? static_cast<int>(d["maxFps"].get<double>()) : 0;
                if (mode == "refresh") {
                    DEVMODEW dm{};
                    dm.dmSize = sizeof dm;
                    settings.cap = EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) &&
                            dm.dmDisplayFrequency > 1
                        ? static_cast<int>(dm.dmDisplayFrequency) : 0;
                } else {
                    settings.cap = max_fps > 0 ? std::clamp(max_fps, 30, 10000) : 0;
                }
            }
            // native-input-settings-v1: trainer Settings > General > Mouse rows for the native game.
            if (d.contains("rawInputBuffer") && d["rawInputBuffer"].is_boolean()) {
                settings.raw_input_buffer = d["rawInputBuffer"].get<bool>();
            }
            if (d.contains("nvidiaReflex") && d["nvidiaReflex"].is_string()) {
                const auto mode = d["nvidiaReflex"].get<std::string>();
                if (mode == "off") settings.reflex = 0;
                else if (mode == "on") settings.reflex = 1;
                else if (mode == "boost") settings.reflex = 2;
            }
            if (d.contains("defaultToWalk") && d["defaultToWalk"].is_boolean()) {
                settings.default_to_walk = d["defaultToWalk"].get<bool>();
            }
            if (d.contains("viewModel") && d["viewModel"].is_boolean()) {
                settings.viewmodel_visible = d["viewModel"].get<bool>();
            }
            const auto parse_hex = [](std::string_view hex) -> std::optional<std::string> {
                if (hex.size() != 7 || hex[0] != '#') return std::nullopt;
                std::string out(hex);
                for (std::size_t i = 1; i < 7; ++i) {
                    const unsigned char c = static_cast<unsigned char>(out[i]);
                    if (!std::isxdigit(c)) return std::nullopt;
                    out[i] = static_cast<char>(std::tolower(c));
                }
                return out;
            };
            if (d.contains("bulletHoles") && d["bulletHoles"].is_string()) {
                const auto& mode = d["bulletHoles"].get_ref<const std::string&>();
                if (mode == "off" || mode == "game" || mode == "tinted") {
                    settings.bullet_holes = mode;
                } else if (mode == "dot") {
                    settings.bullet_holes = "tinted";
                }
            }
            if (d.contains("bulletHoleTint") && d["bulletHoleTint"].is_string()) {
                if (auto tint = parse_hex(d["bulletHoleTint"].get_ref<const std::string&>())) {
                    settings.bullet_hole_tint = std::move(*tint);
                }
            }
            if (d.contains("bulletHoleScale") && d["bulletHoleScale"].is_number()) {
                settings.bullet_hole_scale = std::clamp(
                    static_cast<float>(d["bulletHoleScale"].get<double>()), 0.5f, 2.0f);
            }
            if (d.contains("bulletHoleSeconds") && d["bulletHoleSeconds"].is_number()) {
                settings.bullet_hole_seconds = std::clamp(
                    static_cast<float>(d["bulletHoleSeconds"].get<double>()), 0.5f, 5.0f);
            }
            if (d.contains("hitBursts") && d["hitBursts"].is_boolean()) {
                settings.hit_bursts = d["hitBursts"].get<bool>();
            }
            if (d.contains("targetPulse") && d["targetPulse"].is_boolean()) {
                settings.target_pulse = d["targetPulse"].get<bool>();
            }
            if (d.contains("ballColor")) {
                if (d["ballColor"].is_null()) {
                    settings.ball_color.reset();
                } else if (d["ballColor"].is_string()) {
                    if (auto col = parse_hex(d["ballColor"].get_ref<const std::string&>())) {
                        settings.ball_color = std::move(*col);
                    }
                }
            }
            if (d.contains("flashLook") && d["flashLook"].is_string()) {
                const auto& look = d["flashLook"].get_ref<const std::string&>();
                if (look == "full" || look == "soft" || look == "flat") {
                    settings.flash_look = look;
                }
            }
            if (d.contains("flashSoftLuma") && d["flashSoftLuma"].is_number()) {
                settings.flash_soft_luma = std::clamp(
                    static_cast<float>(d["flashSoftLuma"].get<double>()), 0.1f, 0.65f);
            }
            if (d.contains("minimapSize") && d["minimapSize"].is_number()) {
                settings.minimap_size = std::clamp(
                    static_cast<int>(std::lround(d["minimapSize"].get<double>())), 140, 320);
            }
            if (d.contains("minimapZoom") && d["minimapZoom"].is_number()) {
                settings.minimap_zoom = std::clamp(
                    static_cast<float>(d["minimapZoom"].get<double>()), 1.0f, 5.0f);
            }
            if (d.contains("minimapRotates") && d["minimapRotates"].is_boolean()) {
                settings.minimap_rotates = d["minimapRotates"].get<bool>();
            }
            if (d.contains("minimapCentered") && d["minimapCentered"].is_boolean()) {
                settings.minimap_centered = d["minimapCentered"].get<bool>();
            }
            if (d.contains("minimapVisionCones") && d["minimapVisionCones"].is_boolean()) {
                settings.minimap_vision_cones = d["minimapVisionCones"].get<bool>();
            }
            if (d.contains("minimapRegionNames") && d["minimapRegionNames"].is_boolean()) {
                settings.minimap_region_names = d["minimapRegionNames"].get<bool>();
            }
            if (d.contains("killBanners") && d["killBanners"].is_boolean()) {
                settings.killBanner = d["killBanners"].get<bool>();
            }
            if (d.contains("headshotEffect") && d["headshotEffect"].is_string()) {
                settings.headshot_effect = parse_headshot_effect(d["headshotEffect"].get<std::string>());
            }
            if (d.contains("tracers") && d["tracers"].is_boolean()) {
                settings.tracers.enabled = d["tracers"].get<bool>();
            }
            if (d.contains("enemyHighlightEnabled") && d["enemyHighlightEnabled"].is_boolean()) {
                settings.enemy_highlight_enabled = d["enemyHighlightEnabled"].get<bool>();
            }
            if (d.contains("enemyHighlightWidth") && d["enemyHighlightWidth"].is_number()) {
                settings.enemy_highlight_width = std::clamp(
                    static_cast<float>(d["enemyHighlightWidth"].get<double>()), 0.5f, 2.0f);
            }
            if (d.contains("enemyHighlightStrength") && d["enemyHighlightStrength"].is_number()) {
                settings.enemy_highlight_strength = std::clamp(
                    static_cast<float>(d["enemyHighlightStrength"].get<double>()), 0.0f, 1.0f);
            }
            if (d.contains("enemyHighlightFarWiden") && d["enemyHighlightFarWiden"].is_boolean()) {
                settings.enemy_highlight_far_widen = d["enemyHighlightFarWiden"].get<bool>();
            }
            if (d.contains("enemyHighlightColor") && d["enemyHighlightColor"].is_string()) {
                const auto& raw = d["enemyHighlightColor"].get_ref<const std::string&>();
                settings.enemy_highlight = host_enemy_highlight(raw);
                if (auto hex = parse_hex(raw)) {
                    if (*hex == "#ff1b00" || *hex == "#ffec03" || *hex == "#ff00e7") {
                        settings.enemy_highlight_hex.reset();
                    } else {
                        settings.enemy_highlight_hex = std::move(*hex);
                    }
                }
            }
            if (d.contains("botPositions") && d["botPositions"].is_string() &&
                !storage.contains("al-aim-aids-v1")) {
                const auto& preset = d["botPositions"].get_ref<const std::string&>();
                if (preset == "off" || preset == "easy" || preset == "hard" || preset == "all") {
                    const auto aids = angle_aids_preset(preset);
                    settings.easy_angle_aids = aids.easy;
                    settings.angle_aids = aids.other;
                    settings.minimap_bots_configured = true;
                }
            }
            ok("al-display-settings-v1");
        } else {
            bad("al-display-settings-v1");
        }
    }

    if (const auto* v = text(storage, "es-advanced-tracers-v1")) {
        if (const auto adv = object(*v)) {
            const bool tracers_enabled = settings.tracers.enabled;
            TracerSettings next_tracers;
            next_tracers.enabled = tracers_enabled;
            if (adv->contains("mode") && (*adv)["mode"].is_string()) {
                next_tracers.custom = (*adv)["mode"].get_ref<const std::string&>() == "custom";
            }
            if (adv->contains("player") && (*adv)["player"].is_object()) {
                apply_tracer_look((*adv)["player"], next_tracers.player, true);
            }
            if (adv->contains("enemy") && (*adv)["enemy"].is_object()) {
                apply_tracer_look((*adv)["enemy"], next_tracers.enemy, true);
            }
            if (adv->contains("skins") && (*adv)["skins"].is_object()) {
                const auto& skins_obj = (*adv)["skins"];
                for (std::size_t i = 0; i < next_tracers.skins.size(); ++i) {
                    if (const auto it = skins_obj.find(tracer_skins[i].id);
                        it != skins_obj.end() && it->is_object()) {
                        apply_tracer_look(*it, next_tracers.skins[i], false);
                    }
                }
            }
            settings.tracers = std::move(next_tracers);
            ok("es-advanced-tracers-v1");
        } else {
            bad("es-advanced-tracers-v1");
        }
    }

    if (const auto* v = text(storage, "al-audio-settings-v1")) {
        if (const auto audio = object(*v); audio && apply_host_audio_master(*audio, settings))
            ok("al-audio-settings-v1");
        else bad("al-audio-settings-v1");
    }

    if (const auto* v = text(storage, "al-audio-mix-v1")) {
        if (const auto mix = object(*v); mix && apply_host_audio_mix(*mix, settings))
            ok("al-audio-mix-v1");
        else bad("al-audio-mix-v1");
    }

    if (const auto* v = text(storage, "aim-agent"); v && !v->empty() && v->size() <= 32) {
        prefs.agent = *v;
        ok("aim-agent");
    }
    static constexpr std::pair<std::string_view, std::string_view> skins[]{
        {"es-classic-skin", "classic"}, {"es-shorty-skin", "shorty"},
        {"es-frenzy-skin", "frenzy"}, {"es-ghost-skin", "ghost"},
        {"es-bandit-skin", "bandit"}, {"es-sheriff-skin", "sheriff"},
        {"es-stinger-skin", "stinger"}, {"es-spectre-skin", "spectre"},
        {"es-bucky-skin", "bucky"}, {"es-judge-skin", "judge"},
        {"es-bulldog-skin", "bulldog"}, {"es-guardian-skin", "guardian"},
        {"es-warden-skin", "warden"}, {"es-phantom-skin", "phantom"},
        {"es-vandal-skin", "vandal"}, {"es-marshal-skin", "marshal"},
        {"es-outlaw-skin", "outlaw"}, {"es-operator-skin", "operator"},
        {"es-ares-skin", "ares"}, {"es-odin-skin", "odin"},
        {"es-melee-skin", "melee"},
    };
    for (const auto& [key, weapon] : skins) {
        if (const auto* v = text(storage, key); v && !v->empty() && v->size() <= 64) {
            // prelude-chaos-native-v1: the menu's Prelude to Chaos plays the full skin here
            // (4 chromas, inspect/reload effects), not openVaim's purple prelude-vandal.
            // prelude-chromas-v1: the chroma comes from es-prelude-chroma (collection.js).
            std::string skin = *v;
            if (skin == "prelude-vandal") {
                std::string chroma = "standard";
                if (const auto* c = text(storage, "es-prelude-chroma");
                    c && (*c == "green" || *c == "white" || *c == "blue"))
                    chroma = *c;
                skin = "prelude-chaos-vandal-" + chroma;
            }
            prefs.equip_skin(weapon, skin);
            ok(key);
        }
    }
    // skin-levels-v1: {"family": level}. Without the key every skin plays its highest level.
    const auto* skin_levels = text(storage, "es-skin-levels");
    if (av::skin_levels::choose(skin_levels ? *skin_levels : "{}")) {
        if (skin_levels) ok("es-skin-levels");
    } else {
        bad("es-skin-levels");
    }
    // Gun buddies: the Electron Buddy Collection saves es-gun-buddy-<weapon> (buddy-collection.js,
    // unkwsr/open-aim PR 50). buddy-seasons-v1: only buddies earned on the Leaderboards
    // (es-buddy-unlocks, a JSON list the service sends) are shown; same rule as buddyOf there.
    bool has_radiant = false, has_immortal = false;
    if (const auto* v = text(storage, "es-buddy-unlocks")) {
        if (const auto list = json::parse(*v, nullptr, false); list.is_array()) {
            for (const auto& item : list) {
                if (!item.is_string()) continue;
                has_radiant |= item.get<std::string>() == "radiant";
                has_immortal |= item.get<std::string>() == "immortal";
            }
            ok("es-buddy-unlocks");
        }
    }
    const auto earned = [&](std::string_view id) {
        return id == "midnight" || id == "midnight-original" || id == "midnight-red" ||
            id == "midnight-purple" || id == "midnight-purple-aura" || (id == "radiant" && has_radiant) || (id == "immortal" && has_immortal);
    };
    for (const std::string_view weapon : {"classic", "ghost", "sheriff", "spectre", "stinger",
             "bulldog", "marshal", "outlaw", "bucky", "judge", "ares", "odin", "guardian",
             "phantom", "vandal", "operator", "bandit", "warden", "shorty", "frenzy"}) {
        const auto key = "es-gun-buddy-" + std::string(weapon);
        const auto* v = text(storage, key);
        std::string_view buddy = has_radiant ? "radiant" : has_immortal ? "immortal" : "none";
        if (v && *v == "none") buddy = "none";
        else if (v && earned(*v)) buddy = *v;
        prefs.equip_buddy(weapon, buddy);
        if (v) ok(key);
    }

    if (const auto* v = text(storage, "al-keybinds-v1")) {
        if (const auto web = object(*v)) {
            bool all = true;
            for (const auto action : shared_actions) {
                const auto it = web->find(std::string(action));
                if (it == web->end()) continue;
                if (auto keys = binds_from(*it)) settings.binds[std::string(action)] = std::move(*keys);
                else all = false;
            }
            for (const auto& row : agent_actions) {
                if (row.agent != prefs.agent) continue;
                const auto it = web->find(std::string(row.web));
                if (it == web->end()) continue;
                if (auto keys = binds_from(*it)) settings.binds[std::string(row.slot)] = std::move(*keys);
                else all = false;
            }
            if (all) ok("al-keybinds-v1"); else bad("al-keybinds-v1");
        } else {
            bad("al-keybinds-v1");
        }
    }

    if (const auto* v = text(storage, "al-aim-aids-v1")) {
        // Stored either as a JSON object {easy:{...}, other:{...}} (OkAdunfX.js lg())
        // or as a preset name ("off" | "easy" | "hard" | "all", plain or JSON-quoted).
        std::string preset = *v;
        if (preset.size() >= 2 && preset.front() == '"' && preset.back() == '"') {
            preset = preset.substr(1, preset.size() - 2);
        }
        if (preset == "off" || preset == "easy" || preset == "hard" || preset == "all") {
            const auto aids = angle_aids_preset(preset);
            settings.easy_angle_aids = aids.easy;
            settings.angle_aids = aids.other;
            settings.minimap_bots_configured = true;
            ok("al-aim-aids-v1");
        } else if (const auto obj = object(*v);
                   obj && ((obj->contains("easy") && (*obj)["easy"].is_object()) ||
                           (obj->contains("other") && (*obj)["other"].is_object()))) {
            auto aids = angle_aids_preset("easy");
            if (obj->contains("easy")) apply_angle_aids_side((*obj)["easy"], aids.easy);
            if (obj->contains("other")) apply_angle_aids_side((*obj)["other"], aids.other);
            settings.easy_angle_aids = aids.easy;
            settings.angle_aids = aids.other;
            settings.minimap_bots_configured = true;
            ok("al-aim-aids-v1");
        } else {
            bad("al-aim-aids-v1");
        }
    }

    const auto flag = [&](std::string_view key, std::string_view on, bool& out) {
        if (const auto* v = text(storage, key)) { out = *v == on; ok(key); }
    };
    flag("aim-smooth-aim-v1", "on", settings.smooth_aim);
    flag("aim-map-textures-v1", "flat", settings.flat_map_textures);
    flag("aim-map-lamps-v1", "few", settings.few_map_lamps);
    flag("aim-scope-zoom2-v1", "key", settings.scope_zoom_key_only);
    // skip-death-anim-v1: Settings > General "Skip death animation" (skip-death-setting.js).
    settings.skip_death_cam = false;
    flag("aim-skip-death-v1", "on", settings.skip_death_cam);
    if (const auto* v = text(storage, "aim-sky-background-v1")) {
        settings.skybox = *v != "original";
        ok("aim-sky-background-v1");
    }
    if (const auto* v = text(storage, "aim-map-culling-v1")) { settings.map_culling = *v != "off"; ok("aim-map-culling-v1"); }
    if (const auto* v = text(storage, "aim-bot-ragdoll-v1")) { settings.bot_ragdoll = *v != "off"; ok("aim-bot-ragdoll-v1"); }
    // video-rows-v1: the web Anti-aliasing row (aim-anti-aliasing-v1) is gone; native-video-setting.js moved its
    // choice into aim-native-video-v1 "aa" once.
    // auto-equip-v1: Settings > Controls auto-equip rows (auto-equip-setting.js).
    if (const auto* v = text(storage, "aim-auto-equip-v1")) {
        if (const auto ae = object(*v)) {
            if (ae->contains("strongest") && (*ae)["strongest"].is_boolean())
                settings.auto_equip_strongest = (*ae)["strongest"].get<bool>();
            if (ae->contains("skipMelee") && (*ae)["skipMelee"].is_boolean())
                settings.auto_equip_skip_melee = (*ae)["skipMelee"].get<bool>();
            ok("aim-auto-equip-v1");
        } else {
            bad("aim-auto-equip-v1");
        }
    }
    // native-video-v1: Settings > Video > Native engine (native-video-setting.js), applied last.
    if (const auto* v = text(storage, "aim-native-video-v1")) {
        if (const auto nv = object(*v)) {
            const auto& o = *nv;
            const auto pick = [&](const char* key, std::initializer_list<int> allowed, int& out) {
                if (o.contains(key) && o[key].is_number_integer()) {
                    const int value = o[key].get<int>();
                    if (std::ranges::find(allowed, value) != allowed.end()) out = value;
                }
            };
            const auto on = [&](const char* key, bool& out) {
                if (o.contains(key) && o[key].is_boolean()) out = o[key].get<bool>();
            };
            pick("aa", {0, 1, 2, 3}, settings.anti_aliasing);
            pick("af", {1, 2, 4, 8, 16}, settings.anisotropic_filtering);
            pick("display", {0, 1, 2}, settings.display_mode); // display-mode-v1
            on("ssao", settings.ssao);
            on("mapVfx", settings.map_vfx);
            on("firstPersonLegs", settings.first_person_legs);
            pick("legsFov", {0, 80, 90, 100, 110, 120}, settings.legs_fov);
            pick("legsOffset", {8, 12, 16, 20, av::self_body::distance_cm, 24}, settings.legs_offset_cm);
            on("valorantLighting", settings.valorant_lighting);
            if (o.contains("glow")) {
                if (const auto level = av::glow::parse_level(o["glow"])) settings.weapon_glow = *level;
            }
            ok("aim-native-video-v1");
        } else {
            bad("aim-native-video-v1");
        }
    }
    return report;
}

}  // namespace aimval

// Until native/apps/client/CMakeLists.txt links host_settings_crosshair.cpp
// separately (requested in TEAM.md), compile it in this translation unit.
#ifndef AIMVAL_HOST_SETTINGS_CROSSHAIR_LINKED
#include "host_settings_crosshair.cpp"
#endif
