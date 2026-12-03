#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

struct SkinItem {
    std::string id;
    std::string name;
    std::string family;
    std::string variant;
    std::string swatch;
    std::string image_asset;
    bool has_pack{};
    bool local_vfx{};
};

struct WeaponCollection {
    std::string id;
    std::string label;
    std::string fallback_skin;
    std::vector<SkinItem> skins;
};

struct AgentKitItem {
    std::string action;
    std::string label;
};

struct AgentInfo {
    std::string id;
    std::string name;
    std::string role;
    std::string face_asset;
    std::vector<AgentKitItem> kit;
};

struct CollectionCatalog {
    std::vector<WeaponCollection> weapons;
    std::vector<AgentInfo> agents;

    static CollectionCatalog load(const std::filesystem::path& data_root);
    [[nodiscard]] const WeaponCollection* find_weapon(std::string_view id) const;
    [[nodiscard]] const AgentInfo* find_agent(std::string_view id) const;
};

}
