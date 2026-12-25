#include "ui_preferences.hpp"

#include "i18n.hpp"
#include "av/core/json.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace aimval {
namespace fs = std::filesystem;
using nlohmann::json;

namespace {

std::string normalize_agent(std::string_view agent)
{
    if (agent == "neon" || agent == "chamber" || agent == "reyna" || agent == "iso"
        || agent == "raze" || agent == "cypher" || agent == "smonk" || agent == "hush") {
        return std::string(agent);
    }
    return "jett";
}

}

std::string UiPreferences::equipped_skin(std::string_view weapon) const
{
    if (const auto it = skins.find(weapon); it != skins.end() && !it->second.empty()) {
        // Holo Meridian ships as Level 2 only; an old Level 1 pick plays Level 2.
        if (it->second == "holo-meridian") return "holo-meridian-level-2";
        return it->second;
    }
    return weapon == "vandal" ? "default-vandal" : "default";
}

void UiPreferences::equip_skin(std::string_view weapon, std::string_view skin_id)
{
    if (!weapon.empty() && !skin_id.empty()) {
        skins[std::string(weapon)] = std::string(skin_id);
    }
}

std::string UiPreferences::equipped_buddy(std::string_view weapon) const
{
    if (const auto it = buddies.find(weapon); it != buddies.end() && !it->second.empty()) {
        return it->second;
    }
    return "none"; // buddy-seasons-v1: a buddy is earned, never the default
}

void UiPreferences::equip_buddy(std::string_view weapon, std::string_view buddy_id)
{
    if (!weapon.empty() && !buddy_id.empty()) {
        buddies[std::string(weapon)] = std::string(buddy_id);
    }
}

fs::path ui_preferences_path(const fs::path& settings_path)
{
    if (settings_path.empty()) {
        return {};
    }
    auto copy = settings_path;
    return copy.replace_extension(".ui.json");
}

UiPreferences load_ui_preferences(const fs::path& path)
{
    UiPreferences prefs;
    if (path.empty() || !fs::exists(path)) {
        return prefs;
    }
    try {
        const auto doc = av::read_json(path);
        if (!doc.is_object()) {
            return prefs;
        }
        if (const auto it = doc.find("language"); it != doc.end() && it->is_string()) {
            prefs.language = normalize_locale(it->get<std::string>());
        }
        if (const auto it = doc.find("sfxVolume"); it != doc.end() && it->is_number()) {
            const float value = it->get<float>();
            if (std::isfinite(value)) {
                prefs.sfx_volume = std::clamp(value, 0.0f, 1.0f);
            }
        }
        if (const auto it = doc.find("agent"); it != doc.end() && it->is_string()) {
            prefs.agent = normalize_agent(it->get<std::string>());
        }
        if (const auto it = doc.find("skins"); it != doc.end() && it->is_object()) {
            for (const auto& [weapon, skin] : it->items()) {
                if (skin.is_string() && !skin.get<std::string>().empty()) {
                    prefs.skins[weapon] = skin.get<std::string>();
                }
            }
        }
        if (const auto it = doc.find("buddies"); it != doc.end() && it->is_object()) {
            for (const auto& [weapon, buddy] : it->items()) {
                if (buddy.is_string() && !buddy.get<std::string>().empty()) {
                    prefs.buddies[weapon] = buddy.get<std::string>();
                }
            }
        }
    } catch (const std::exception&) {
        return UiPreferences{};
    }
    return prefs;
}

void save_ui_preferences(const fs::path& path, const UiPreferences& prefs)
{
    if (path.empty()) {
        return;
    }
    json skins = json::object();
    for (const auto& [weapon, skin] : prefs.skins) {
        skins[weapon] = skin;
    }
    json buddies = json::object();
    for (const auto& [weapon, buddy] : prefs.buddies) {
        buddies[weapon] = buddy;
    }
    const json doc{
        {"language", normalize_locale(prefs.language)},
        {"sfxVolume", std::clamp(prefs.sfx_volume, 0.0f, 1.0f)},
        {"agent", normalize_agent(prefs.agent)},
        {"skins", std::move(skins)},
        {"buddies", std::move(buddies)},
    };
    fs::create_directories(path.parent_path());
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    try {
        std::ofstream stream(temp, std::ios::binary);
        stream << doc.dump(2) << '\n';
        stream.close();
        if (!stream) {
            throw std::runtime_error("Cannot write AimVal UI preferences");
        }
        if (!MoveFileExW(temp.c_str(), path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            throw std::system_error(GetLastError(), std::system_category(),
                                    "Cannot replace AimVal UI preferences");
        }
    } catch (...) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw;
    }
}

}
