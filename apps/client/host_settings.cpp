#include "host_settings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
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
};

// Web actions with the same name in AimVal's default-binds.json.
constexpr std::string_view shared_actions[]{
    "moveForward", "moveBack", "moveLeft", "moveRight", "jump", "crouch", "walk", "use",
    "fire", "ads", "adsZoom2", "reload", "equipPrimary", "equipSecondary", "equipMelee",
    "inspect", "bigMap", "buyMenu",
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

HostSettingsReport apply_host_storage(const json& storage, PlayerSettings& settings,
                                      UiPreferences& prefs)
{
    HostSettingsReport report;
    if (!storage.is_object()) return report;
    const auto ok = [&](std::string_view key) { report.applied.emplace_back(key); };
    const auto bad = [&](std::string_view key) { report.invalid.emplace_back(key); };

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
            if (d.contains("crouchToggle") && d["crouchToggle"].is_boolean()) {
                settings.crouch_toggle = d["crouchToggle"].get<bool>();
            }
            if (d.contains("adsMode") && d["adsMode"].is_string()) {
                settings.ads_toggle = d["adsMode"].get<std::string>() != "hold";
            }
            if (d.contains("viewModelHand") && d["viewModelHand"].is_string()) {
                settings.left_handed = d["viewModelHand"].get<std::string>() == "left";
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
            if (d.contains("enemyHighlightColor") && d["enemyHighlightColor"].is_string()) {
                // AimVal has VALORANT's three colour-blind outlines; other web colours use red.
                const auto color = d["enemyHighlightColor"].get<std::string>();
                settings.enemy_highlight = color == "#a974ff" ? 1 : color == "#ffe04d" ? 2 : 0;
            }
            ok("al-display-settings-v1");
        } else {
            bad("al-display-settings-v1");
        }
    }

    if (const auto* v = text(storage, "al-audio-settings-v1")) {
        if (const auto audio = object(*v); audio && audio->contains("volume") &&
            (*audio)["volume"].is_number()) {
            const bool enabled = audio->value("enabled", true);
            settings.volume = enabled
                ? static_cast<float>(std::clamp((*audio)["volume"].get<double>(), 0.0, 1.0)) : 0.f;
            ok("al-audio-settings-v1");
        } else {
            bad("al-audio-settings-v1");
        }
    }

    if (const auto* v = text(storage, "aim-agent"); v && !v->empty() && v->size() <= 32) {
        prefs.agent = *v;
        ok("aim-agent");
    }
    static constexpr std::pair<std::string_view, std::string_view> skins[]{
        {"es-vandal-skin", "vandal"}, {"es-phantom-skin", "phantom"},
        {"es-sheriff-skin", "sheriff"}, {"es-guardian-skin", "guardian"},
        {"es-operator-skin", "operator"}, {"es-ghost-skin", "ghost"}, {"es-melee-skin", "melee"},
    };
    for (const auto& [key, weapon] : skins) {
        if (const auto* v = text(storage, key); v && !v->empty() && v->size() <= 64) {
            prefs.equip_skin(weapon, *v);
            ok(key);
        }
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
        // Stored as the preset name, plain or JSON-quoted.
        std::string preset = *v;
        if (preset.size() >= 2 && preset.front() == '"' && preset.back() == '"') {
            preset = preset.substr(1, preset.size() - 2);
        }
        if (preset == "off" || preset == "easy" || preset == "hard" || preset == "all") {
            const auto aids = angle_aids_preset(preset);
            settings.easy_angle_aids = aids.easy;
            settings.angle_aids = aids.other;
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
    if (const auto* v = text(storage, "aim-map-culling-v1")) { settings.map_culling = *v != "off"; ok("aim-map-culling-v1"); }
    if (const auto* v = text(storage, "aim-bot-ragdoll-v1")) { settings.bot_ragdoll = *v != "off"; ok("aim-bot-ragdoll-v1"); }
    if (const auto* v = text(storage, "aim-anti-aliasing-v1")) {
        // AimVal: 0 none, 1 FXAA (closest to the web's SMAA), 2 MSAA 2x, 3 MSAA 4x.
        const int aa = *v == "off" ? 0 : *v == "smaa" ? 1 : *v == "msaa" ? 3 : -1;
        if (aa >= 0) { settings.anti_aliasing = aa; ok("aim-anti-aliasing-v1"); }
        else bad("aim-anti-aliasing-v1");
    }
    return report;
}

}
