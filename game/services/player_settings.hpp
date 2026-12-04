#pragma once

#include <filesystem>
#include <nlohmann/json.hpp>

namespace aimval {

struct PlayerSettings {
    double sensitivity{1};
    double ads{1};
    double scope{1};
    int dpi{800};
    int monitor{1};
    int cap{};
    int reflex{1};
    bool show_network_rtt{true};
    bool show_packet_loss{false};
    int anti_aliasing{};
    int anisotropic_filtering{1};
    bool valorant_lighting{false};
    bool skybox{true};
    bool borderless{true};
    bool threaded{true};
    bool ads_toggle{true};
    bool left_handed{false};
    bool killBanner{true};
    float volume{1};
    int rank{};
    // 0 = the game's default red, 1 = the colorblind yellow upstream ships.
    int enemy_highlight{};
    std::vector<std::string> favorites;
    nlohmann::json crosshair = nlohmann::json::object();
    nlohmann::json binds = nlohmann::json::object();
};

std::filesystem::path player_settings_path();
PlayerSettings load_player_settings(const std::filesystem::path&, PlayerSettings defaults);
void save_player_settings(const std::filesystem::path&, const PlayerSettings&);
void save_player_json(const std::filesystem::path&, const nlohmann::json&);

}
