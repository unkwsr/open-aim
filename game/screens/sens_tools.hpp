#pragma once

#include <array>
#include <string>
#include <string_view>

namespace aimval {

struct SensGame {
    std::string_view id;
    std::string_view name;
    double yaw;
};

// Port: open-aim app/player-tools.js:136-143 @f74986c.
inline constexpr std::array<SensGame, 6> sens_games{{
    {"valorant", "VALORANT", 0.07},
    {"cs2", "Counter-Strike 2 / CS:GO", 0.022},
    {"apex", "Apex Legends", 0.022},
    {"ow2", "Overwatch 2", 0.0066},
    {"cod", "Call of Duty (MW / Warzone)", 0.0066},
    {"destiny2", "Destiny 2", 0.0066},
}};

struct SensMetrics {
    double edpi{};
    double cm_per_360{};
    double inches_per_360{};
    bool valid{};
};

SensMetrics compute_sens_metrics(double valorant_sens, int dpi);
double convert_to_valorant_sens(double other_sens, double other_yaw);
double convert_from_valorant_sens(double valorant_sens, double target_yaw);
const SensGame* find_sens_game(std::string_view id);

}
