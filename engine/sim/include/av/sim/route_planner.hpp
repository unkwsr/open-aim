#pragma once

#include "av/sim/collision.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace av::sim {

struct RouteBounds {
    double minX = 0.0, maxX = 0.0;
    double minY = 0.0, maxY = 0.0;
    double minZ = 0.0, maxZ = 0.0;
};

struct RouteLink {
    Vec3 from{};
    Vec3 to{};
    double seconds = 0.0;
};

struct RouteGridOptions {
    RouteBounds bounds{};
    double stepUp = 0.5;
    double jumpUp = 1.1;
    double maxDrop = 4.5;
    double runSpeed = 5.4;
    double gravity = 20.214;
    double jumpSeconds = 0.45;
    std::size_t maxNodes = 120000;
    std::vector<RouteLink> links;
};

// Multi-level walkable collision graph ported from upstream Vv(...)
// (app/site/next/js/OkAdunfX.js:841, char offsets 17498..22462 at 91eb5be).
struct RouteGrid {
    double originX = 0.0;
    double originZ = 0.0;
    double cellSize = 0.5;
    int gridW = 0;
    int gridH = 0;
    int start = -1;
    bool truncated = false;

    std::vector<double> x, y, z;
    std::vector<std::int32_t> edgeStart;
    std::vector<std::int32_t> edgeTo;
    std::vector<double> edgeCost;
    std::vector<std::int32_t> revStart;
    std::vector<std::int32_t> revFrom;
    std::vector<double> revCost;

    // Column index tables matching upstream i / h / f for O(1) nearest() lookup.
    std::vector<std::int32_t> cellStart;
    std::vector<std::uint8_t> cellLayers;
    std::vector<std::int32_t> layerNode;

    [[nodiscard]] int count() const noexcept { return static_cast<int>(x.size()); }
    [[nodiscard]] int nearest(Vec3 pos, double maxHoriz, double maxUp, double maxDown) const;
    [[nodiscard]] int closest(Vec3 pos) const;
};

// Converts map ropes into bidirectional graph links (ly(...) at OkAdunfX.js:841, 22605..23011).
[[nodiscard]] std::vector<RouteLink> build_rope_links(std::span<const MapRope> ropes);

// Builds the multi-level walkable graph seeded at start (Vv(...) at OkAdunfX.js:841, 17677..22462).
[[nodiscard]] std::optional<RouteGrid> build_route_grid(
    const CollisionWorld& collision, Vec3 start, const RouteGridOptions& options);

} // namespace av::sim
