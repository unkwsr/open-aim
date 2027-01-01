#pragma once

#include "av/sim/scene_doc.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace av::sim::drill_detail {

struct FacingStrafeState {
    bool active = false;
    std::uint64_t born = 0;
    double at = 0, x = 0, z = 0, ax = 0, az = 0;
};

// Same scalar lane and live perpendicular axis as local/facing-strafe.mjs.
inline std::vector<ScenePoint> facing_waypoints(FacingStrafeState& state,
    std::size_t index, std::uint64_t born, ScenePoint position, ScenePoint player,
    std::span<const ScenePoint> points, std::array<double, 4> lane)
{
    const auto first = static_cast<std::size_t>(lane[0]);
    const auto last = static_cast<std::size_t>(lane[1]);
    std::vector<ScenePoint> result(points.begin(), points.end());
    if (index <= first || index > last || first >= points.size()) {
        state.active = false;
        return result;
    }
    const auto origin = points[first];
    if (!state.active || state.born != born) {
        state = {true, born,
            (position.x - origin.x) * lane[2] + (position.z - origin.z) * lane[3],
            position.x, position.z, lane[2], lane[3]};
    } else {
        state.at += (position.x - state.x) * state.ax + (position.z - state.z) * state.az;
    }
    const double dx = player.x - position.x, dz = player.z - position.z;
    const double distance = std::hypot(dx, dz);
    if (distance > 1e-6) { state.ax = -dz / distance; state.az = dx / distance; }
    state.x = position.x;
    state.z = position.z;
    for (std::size_t i = first; i < result.size() && i <= last; ++i) {
        const double offset = (points[i].x - origin.x) * lane[2]
            + (points[i].z - origin.z) * lane[3] - state.at;
        result[i].x = position.x + state.ax * offset;
        result[i].z = position.z + state.az * offset;
    }
    return result;
}

}
