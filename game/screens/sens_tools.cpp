#include "sens_tools.hpp"

#include <cmath>

namespace aimval {

// Port: open-aim app/player-tools.js:202-212 @f74986c.
SensMetrics compute_sens_metrics(double valorant_sens, int dpi)
{
    if (!std::isfinite(valorant_sens) || valorant_sens <= 0.0 || dpi <= 0) {
        return {};
    }
    const double counts_360 = 360.0 / (valorant_sens * 0.07);
    const double inches = counts_360 / static_cast<double>(dpi);
    return {
        static_cast<double>(dpi) * valorant_sens,
        inches * 2.54,
        inches,
        true,
    };
}

double convert_to_valorant_sens(double other_sens, double other_yaw)
{
    if (!std::isfinite(other_sens) || other_sens <= 0.0 || !std::isfinite(other_yaw) ||
        other_yaw <= 0.0) {
        return 0.0;
    }
    return (other_sens * other_yaw) / 0.07;
}

double convert_from_valorant_sens(double valorant_sens, double target_yaw)
{
    if (!std::isfinite(valorant_sens) || valorant_sens <= 0.0 || !std::isfinite(target_yaw) ||
        target_yaw <= 0.0) {
        return 0.0;
    }
    return (valorant_sens * 0.07) / target_yaw;
}

const SensGame* find_sens_game(std::string_view id)
{
    for (const auto& game : sens_games) {
        if (game.id == id) {
            return &game;
        }
    }
    return nullptr;
}

}
