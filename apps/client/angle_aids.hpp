#pragma once

#include "av/sim/collision.hpp"
#include "av/sim/route_planner.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <glm/geometric.hpp>

namespace aimval {

struct BotOrderAimHud {
    bool shown{};
    float x{};
    float y{};
    double delta_m{};
    double dist_h{};
};

struct BotOrderHud {
    bool ready{};
    bool numbers_on{};
    int total{};
    int left{};
    int next{};
    std::optional<std::uint32_t> next_id;
    BotOrderAimHud aim{};
};

struct HeightTick {
    float offset;
    bool level;
};

// app/angle-aids.js:41-67 and app/site/next/js/OkAdunfX.js:841 at 91eb5be.
[[nodiscard]] inline std::optional<HeightTick> head_height_tick(double height_error,
                                                                double distance)
{
    if (distance <= .5 || !std::isfinite(height_error)) return {};
    const double degrees = std::atan2(height_error, distance) * 180 / std::numbers::pi;
    return HeightTick{float(-std::clamp(degrees / 6, -1.0, 1.0) * 14),
                      std::abs(degrees) < .6};
}

[[nodiscard]] inline unsigned kill_order_pips(std::uint64_t total)
{
    return total >= 2 && total <= 12 ? static_cast<unsigned>(total) : 0;
}

using HeadWallLine = av::sim::HeadWallLine;

// app/site/next/js/OkAdunfX.js:841 at 91eb5be. Limit guides to near-vertical
// surfaces and offset the line toward the floor sample to clear the wall depth.
[[nodiscard]] inline std::optional<HeadWallLine> slice_head_wall(
    const av::sim::Triangle& triangle, double floor, double head_height,
    av::sim::Vec3 normal)
{
    const double height = floor + head_height;
    std::array<av::sim::Vec3, 2> ends{};
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const av::sim::Vec3 a = triangle[i], b = triangle[(i + 1) % 3];
        if ((a.y < height) == (b.y < height)) continue;
        ends[count++] = a + (b - a) * ((height - a.y) / (b.y - a.y)) + normal * .06;
    }
    if (count != 2 || glm::length(ends[1] - ends[0]) < .02) return {};
    return HeadWallLine{ends[0], ends[1], floor, floor};
}

}
