#include "valorant_import.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "av/platform/valorant_running.hpp"

#include <cmath>
#include <algorithm>
#include <cstdio>
#include <cwctype>
#include <memory>
#include <map>
#include <set>
#include <sstream>

namespace aimval {
namespace fs = std::filesystem;
using nlohmann::json;
namespace {

std::string trim(const std::string& text)
{
    const auto start = text.find_first_not_of(" \t\r\n");
    return start == std::string::npos ? "" :
        text.substr(start, text.find_last_not_of(" \t\r\n") - start + 1);
}

// Port: open-aim app/valorant-import.js:10-27,110-135 @f74986c.
std::map<std::string, std::string> read_ini(const std::string& text)
{
    std::istringstream input(text);
    std::map<std::string, std::string> values;
    std::string section;
    for (std::string line; std::getline(input, line);) {
        line = trim(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') {
            continue;
        }
        if (line.starts_with('[') && line.ends_with(']')) {
            section = line.substr(1, line.size() - 2);
        } else if (const auto equal = line.find('='); equal != std::string::npos) {
            values[section + ":" + trim(line.substr(0, equal))] = trim(line.substr(equal + 1));
        }
    }
    return values;
}

struct Field {
    const char* from;
    const char* to;
    double max = 0;
};

void fields(const json& source, json& target, std::initializer_list<Field> list,
            const std::string& prefix = "")
{
    for (const auto& field : list) {
        const auto value = source.find(field.from);
        if (value == source.end()) {
            continue;
        }
        if ((!field.max && value->is_boolean()) ||
            (field.max && value->is_number() && *value >= 0 && *value <= field.max)) {
            target[prefix + field.to] = *value;
        }
    }
}

void put_color(const json& source, json& target, const std::string& key, const char* normal,
               const char* custom, const char* use_custom)
{
    const auto rgb = source.value(source.value(use_custom, false) ? custom : normal,
                                  json::object());
    for (const char* channel : {"r", "g", "b"}) {
        if (!rgb.contains(channel) || !rgb[channel].is_number_integer() ||
            rgb[channel] < 0 || rgb[channel] > 255) {
            return;
        }
    }
    char hex[8];
    std::snprintf(hex, sizeof(hex), "#%02x%02x%02x", rgb["r"].get<unsigned>(),
                  rgb["g"].get<unsigned>(), rgb["b"].get<unsigned>());
    target[key + "ColorIndex"] = 8;
    target[key + "Color"] = hex;
}

void primary(const json& source, json& target)
{
    json color = json::object();
    put_color(source, color, "", "color", "colorCustom", "bUseCustomColor");
    if (!color.empty()) {
        target["colorIndex"] = color["ColorIndex"];
        target["color"] = color["Color"];
    }
    fields(source, target, {{"bHasOutline", "outlines"}, {"outlineThickness", "outlineThickness", 6},
        {"outlineOpacity", "outlineOpacity", 1}, {"bDisplayCenterDot", "centerDot"},
        {"centerDotSize", "centerDotThickness", 6}, {"centerDotOpacity", "centerDotOpacity", 1},
        {"bFixMinErrorAcrossWeapons", "overrideErrorOffset"},
        {"bFadeCrosshairWithFiringError", "fadeWithFiringError"},
        {"bShowSpectatedPlayerCrosshair", "showSpectatedCrosshair"}});
    for (const std::string name : {"inner", "outer"}) {
        const auto lines = source.find(name + "Lines");
        if (lines == source.end() || !lines->is_object()) {
            continue;
        }
        const auto length = name == "inner" ? 20. : 10.;
        fields(*lines, target, {{"bShowLines", "Lines"}, {"lineThickness", "Thickness", 10},
            {"lineLength", "Length", length}, {"lineLengthVertical", "VerticalLength", length},
            {"bAllowVertScaling", "VerticalSeparate"}, {"lineOffset", "Offset", length == 20 ? 20. : 40.},
            {"opacity", "Opacity", 1}, {"bShowMovementError", "MovementError"},
            {"bShowShootingError", "FiringError"}, {"movementErrorScale", "MovementErrorScale", 3},
            {"firingErrorScale", "FiringErrorScale", 3}}, name);
    }
}

// Port: open-aim app/valorant-import.js:28-61,121-133 @f74986c.
json crosshair(std::string_view raw)
{
    auto doc = json::parse(raw);
    if (doc.is_string()) {
        doc = json::parse(doc.get<std::string>());
    }
    const auto& profiles = doc.at("profiles");
    const auto& index = doc.at("currentProfile");
    if (!profiles.is_array() || !index.is_number_integer() || index < 0 ||
        index >= profiles.size()) {
        throw std::runtime_error("Invalid crosshair profile");
    }
    const auto& profile = profiles.at(index.get<std::size_t>());
    if (!profile.at("primary").is_object()) {
        throw std::runtime_error("Invalid primary crosshair");
    }
    json value = json::object();
    primary(profile.at("primary"), value);
    fields(profile, value, {{"bUsePrimaryCrosshairForADS", "adsUsePrimary"},
                            {"bUseCustomCrosshairOnAllPrimary", "primaryOnShotguns"},
                            {"bUseAdvancedOptions", "advancedOptions"}});
    if (profile.contains("aDS") && profile["aDS"].is_object()) {
        value["ads"] = json::object();
        primary(profile["aDS"], value["ads"]);
    }
    if (profile.contains("sniper") && profile["sniper"].is_object()) {
        const auto& sniper = profile["sniper"];
        put_color(sniper, value, "sniper", "centerDotColor", "centerDotColorCustom",
                  "bUseCustomCenterDotColor");
        fields(sniper, value, {{"bDisplayCenterDot", "sniperCenterDot"},
            {"centerDotSize", "sniperDotThickness", 4}, {"centerDotOpacity", "sniperDotOpacity", 1}});
    }
    return value;
}

bool riot_settings(const std::string& text, PlayerSettings& settings)
{
    const auto values = read_ini(text);
    const auto setting = [&](const char* key) {
        for (const std::string type : {"Float", "Bool", "Int", "String"}) {
            if (const auto it = values.find("Settings:EAres" + type + "SettingName::" + key);
                it != values.end()) {
                return it->second;
            }
        }
        return std::string{};
    };
    bool changed = false;
    const auto number = [&](const char* key, double& target, double min, bool round) {
        const auto raw = setting(key);
        char* end{};
        const auto value = std::strtod(raw.c_str(), &end);
        if (!raw.empty() && end == raw.c_str() + raw.size() && value >= min && value <= 10) {
            target = round ? std::round(value * 1000) / 1000 : value;
            changed = true;
        }
    };
    number("MouseSensitivity", settings.sensitivity, .001, false);
    number("MouseSensitivityADS", settings.ads, .01, true);
    number("MouseSensitivityZoomed", settings.scope, .01, true);
    if (const auto raw = setting("SavedCrosshairProfileData"); !raw.empty()) {
        try {
            settings.crosshair = crosshair(raw);
            changed = true;
        } catch (const std::exception&) {
            // An invalid profile does not prevent sensitivity import.
        }
    }
    return changed;
}

// Port: open-aim app/valorant-import.js:62-89 @f74986c. AimVal stores Win32 key codes.
bool bindings(const std::string& text, PlayerSettings& settings)
{
    static const std::map<std::string, std::string> actions{
        {"Forward", "moveForward"}, {"Backward", "moveBack"}, {"Left", "moveLeft"},
        {"Right", "moveRight"}, {"Jump", "jump"}, {"Crouch", "crouch"}, {"Walk", "walk"},
        {"Use", "use"}, {"Fire", "fire"}, {"AltFire", "ads"}, {"Reload", "reload"},
        {"EquipPrimary", "equipPrimary"}, {"EquipMelee", "equipMelee"},
        {"Inspect", "inspect"}, {"ShowMap", "bigMap"}, {"BuyMenu", "buyMenu"},
    };
    static const std::map<std::string, unsigned> keys{
        {"None", 0}, {"LeftMouseButton", VK_LBUTTON}, {"MiddleMouseButton", VK_MBUTTON},
        {"RightMouseButton", VK_RBUTTON}, {"ThumbMouseButton", VK_XBUTTON1},
        {"ThumbMouseButton2", VK_XBUTTON2}, {"MouseScrollUp", 255}, {"MouseScrollDown", 256},
        {"SpaceBar", VK_SPACE}, {"LeftControl", VK_LCONTROL}, {"RightControl", VK_RCONTROL},
        {"LeftShift", VK_LSHIFT}, {"RightShift", VK_RSHIFT}, {"LeftAlt", VK_LMENU},
        {"RightAlt", VK_RMENU}, {"Up", VK_UP}, {"Down", VK_DOWN}, {"Left", VK_LEFT},
        {"Right", VK_RIGHT}, {"Apostrophe", VK_OEM_7}, {"Tilde", VK_OEM_3},
        {"CapsLock", VK_CAPITAL}, {"Enter", VK_RETURN}, {"Tab", VK_TAB}, {"BackSpace", VK_BACK},
        {"Hyphen", VK_OEM_MINUS}, {"Equals", VK_OEM_PLUS}, {"LeftBracket", VK_OEM_4},
        {"RightBracket", VK_OEM_6}, {"Backslash", VK_OEM_5}, {"Semicolon", VK_OEM_1},
        {"Comma", VK_OEM_COMMA}, {"Period", VK_OEM_PERIOD}, {"Slash", VK_OEM_2},
        {"Zero", '0'}, {"One", '1'}, {"Two", '2'}, {"Three", '3'}, {"Four", '4'},
        {"Five", '5'}, {"Six", '6'}, {"Seven", '7'}, {"Eight", '8'}, {"Nine", '9'},
    };
    const auto entries = json::parse(text).at("actionMappings");
    if (!entries.is_array()) {
        throw std::runtime_error("Invalid key bindings file.");
    }
    bool changed = false;
    for (const auto& entry : entries) {
        try {
            const auto action = actions.find(entry.value("name", ""));
            const auto name = entry.value("key", "");
            const auto key = keys.find(name);
            const bool letter = name.size() == 1 && name[0] >= 'A' && name[0] <= 'Z';
            const auto slot = entry.value("bindIndex", json(-1));
            if (action == actions.end() || (!letter && key == keys.end()) ||
                !slot.is_number_integer() || (slot != 0 && slot != 1) ||
                entry.value("characterName", "None") != "None" ||
                entry.value("tapHoldType", "None") != "None" || entry.value("shift", false) ||
                entry.value("ctrl", false) || entry.value("alt", false) ||
                entry.value("cmd", false)) {
                continue;
            }
            auto& overrides = settings.binds[action->second];
            overrides[slot.get<unsigned>()] = letter ? static_cast<unsigned>(name[0]) : key->second;
            for (auto& value : overrides) {
                if (value.is_null()) {
                    value = 0;
                }
            }
            changed = true;
        } catch (const json::exception&) {
            // Unsupported overrides leave the current binding intact.
        }
    }
    return changed;
}

}

// Port: open-aim app/valorant-import-ipc.js:13-30 @f74986c.
fs::path valorant_config_root()
{
    const auto local = _wgetenv(L"LOCALAPPDATA");
    const auto home = _wgetenv(L"USERPROFILE");
    return (local && *local ? fs::path(local) : fs::path(home ? home : L"") / "AppData/Local") /
        "VALORANT/Saved/Config";
}

bool valorant_running()
{
    return av::running_executable(L"VALORANT-Win64-Shipping.exe", L"VALORANT.exe");
}

// The test holds this same read handle while a second process renames and deletes the file.
HANDLE open_valorant_settings(const fs::path& file)
{
    const auto handle = CreateFileW(file.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_SHARING_VIOLATION) {
            throw std::runtime_error("The settings file is locked by another application. Close it and retry.");
        }
        throw std::runtime_error("Could not open the settings file.");
    }
    return handle;
}

bool import_valorant(const std::vector<fs::path>& files, PlayerSettings& settings)
{
    constexpr auto max_size = 2 * 1024 * 1024;
    auto next = settings;
    std::set<std::wstring> names;
    fs::path account;
    bool changed = false;
    for (const auto& file : files) {
        if (valorant_running()) throw std::runtime_error("Close VALORANT to import settings.");
        auto name = file.filename().wstring();
        std::ranges::transform(name, name.begin(), [](wchar_t c) { return std::towlower(c); });
        if ((name != L"riotusersettings.ini" && name != L"gameusersettings.ini" &&
             name != L"backupkeybinds.json") || !names.insert(name).second) {
            throw std::runtime_error("Choose one copy of each supported file.");
        }
        auto folder = fs::weakly_canonical(file.parent_path());
        if (_wcsicmp(folder.filename().c_str(), L"Windows") == 0 ||
            _wcsicmp(folder.filename().c_str(), L"WindowsClient") == 0) {
            folder = folder.parent_path();
        }
        if (!account.empty() && _wcsicmp(folder.c_str(), account.c_str()) != 0) {
            throw std::runtime_error("Choose files from one account.");
        }
        account = folder;
        std::string text(max_size + 1, '\0');
        DWORD count{};
        {
            const std::unique_ptr<void, decltype(&CloseHandle)> handle(
                open_valorant_settings(file), CloseHandle);
            if (GetFileType(handle.get()) != FILE_TYPE_DISK ||
                !ReadFile(handle.get(), text.data(), static_cast<DWORD>(text.size()), &count, nullptr)) {
                throw std::runtime_error("Could not read the settings file.");
            }
        }
        if (count > max_size) throw std::runtime_error("Choose settings files under 2 MB.");
        text.resize(count);
        if (text.starts_with("\xef\xbb\xbf")) {
            text.erase(0, 3);
        }
        if (name == L"riotusersettings.ini") {
            changed |= riot_settings(text, next);
        } else if (name == L"backupkeybinds.json") {
            changed |= bindings(text, next);
        }
    }
    if (valorant_running()) throw std::runtime_error("Close VALORANT to import settings.");
    settings = std::move(next);
    return changed;
}

}
