#pragma once

#include "av/net/map_assets.hpp"

#include <cstdlib>
#include <stdexcept>

namespace av::netbot {

inline constexpr net::Tick movementTicks = 192;

inline net::MovementMap load_map()
{
    const auto* upstream = std::getenv("AIMVAL_UPSTREAM");
    const auto* selected = std::getenv("AIMVAL_MAP");
    const auto map = net::map_assets(selected && *selected ? selected : "ascent");
    if (!map) throw std::runtime_error("Unknown netbot map");
    const auto root = upstream && *upstream ? std::filesystem::u8path(upstream)
                                           : std::filesystem::path(".upstream/open-aim");
    return net::load_movement_map(root, *map);
}

inline sim::PlayerInput scripted_input(net::Tick elapsed, int player)
{
    sim::PlayerInput input;
    if (elapsed < movementTicks / 2) {
        input.yaw = 16384;
        input.moveAxes = player == 0 ? std::array<std::int8_t, 2>{127, 0}
                                     : std::array<std::int8_t, 2>{0, 127};
    } else if (elapsed < movementTicks) {
        input.yaw = 16384;
        input.moveAxes = player == 0 ? std::array<std::int8_t, 2>{0, -127}
                                     : std::array<std::int8_t, 2>{-127, 0};
    }
    return input;
}

} // namespace av::netbot
