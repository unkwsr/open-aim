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
    // Gun buddy per weapon ("radiant", "immortal", "none"). Unset weapons show none: buddies
    // are earned (buddy-seasons-v1). port: app/buddy-collection.js @ead0996 (unkwsr/open-aim PR 50)
    std::map<std::string, std::string, std::less<>> buddies;
    [[nodiscard]] std::string equipped_buddy(std::string_view weapon) const;
    void equip_buddy(std::string_view weapon, std::string_view buddy_id);
};

std::filesystem::path ui_preferences_path(const std::filesystem::path& settings_path);
UiPreferences load_ui_preferences(const std::filesystem::path& path);
void save_ui_preferences(const std::filesystem::path& path, const UiPreferences& prefs);

}
