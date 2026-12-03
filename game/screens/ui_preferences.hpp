#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace aimval {

struct UiPreferences {
    std::string language{"en"};
    float sfx_volume{1.0f};
    std::string agent{"jett"};
    std::map<std::string, std::string, std::less<>> skins{
        {"vandal", "default-vandal"},
        {"phantom", "default"},
        {"sheriff", "default"},
        {"guardian", "default"},
        {"operator", "default"},
        {"ghost", "default"},
        {"melee", "default"},
    };

    [[nodiscard]] std::string equipped_skin(std::string_view weapon) const;
    void equip_skin(std::string_view weapon, std::string_view skin_id);
};

std::filesystem::path ui_preferences_path(const std::filesystem::path& settings_path);
UiPreferences load_ui_preferences(const std::filesystem::path& path);
void save_ui_preferences(const std::filesystem::path& path, const UiPreferences& prefs);

}
