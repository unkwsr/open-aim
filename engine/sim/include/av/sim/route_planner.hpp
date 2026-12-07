#pragma once

#include "av/sim/collision.hpp"
#include "av/sim/drill_body.hpp"
#include "av/sim/hitscan.hpp"
#include "av/sim/movement.hpp"
#include "av/sim/scene_doc.hpp"
#include "av/sim/weapons.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_set>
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

struct RouteTarget {
    std::string spawnerId;
    int index = 0;
    Vec3 feet{};
    Vec3 head{};
    double chestY = 0.0;
    double hipY = 0.0;
    double shinY = 0.0;
    std::vector<Vec3> lanes;
    int root = -1;
};

struct ReverseField {
    std::vector<double> dist;
    std::vector<std::int32_t> next;
};

struct RoutePlannerStats {
    int nodes = 0;
    int seenNodes = 0;
    int sightRays = 0;
    int regionScans = 0;
};

// Converts map ropes into bidirectional graph links (ly(...) at OkAdunfX.js:841, 22605..23011).
[[nodiscard]] std::vector<RouteLink> build_rope_links(std::span<const MapRope> ropes);

// Builds the multi-level walkable graph seeded at start (Vv(...) at OkAdunfX.js:841, 17677..22462).
[[nodiscard]] std::optional<RouteGrid> build_route_grid(
    const CollisionWorld& collision, Vec3 start, const RouteGridOptions& options);

// Evaluates spawnerPick selection (pI / l0 at CnrSARj_.js:26) for a drill doc.
// Returns nullopt when doc.rules.spawnerPick is unset (all spawners active).
[[nodiscard]] std::optional<std::unordered_set<std::string>> select_route_spawners(
    const SceneDoc& doc, std::optional<std::uint32_t> seedOverride = std::nullopt);

// Route planner visibility & reverse Dijkstra fields (hy(...) at OkAdunfX.js:841, 24697..35600).
class RoutePlanner {
public:
    [[nodiscard]] static std::optional<RoutePlanner> create(
        const SceneDoc& doc, const CollisionWorld& collision,
        const ProjectileWorld& projectiles, const DrillBodies& bodies,
        const MovementRules& movement, const WeaponRules& weapons,
        int beamWidth = 384);

    [[nodiscard]] const RouteGrid& grid() const noexcept { return grid_; }
    [[nodiscard]] std::span<const RouteTarget> targets() const noexcept { return targets_; }
    [[nodiscard]] double eye_height() const noexcept { return eyeHeight_; }

    // Tests line of sight from eye to target using upstream w(B) sample points
    // (head, chest, shoulders, hip, shin, and strafe lanes) and Fs(n, g, I).
    [[nodiscard]] bool can_see(Vec3 eye, const RouteTarget& target);

    // Memoized visibility bitmask from grid node `node` restricted to `mask`
    // (O(B, V, ae) at OkAdunfX.js:841, 26700..27100).
    [[nodiscard]] std::uint32_t visible_mask(int node, std::uint32_t mask);

    // Computes or returns cached reverse Dijkstra distance/next field for `targetIndex`
    // (D(B, V) + _i at OkAdunfX.js:841, 24174..24515, 28000..28500).
    [[nodiscard]] const ReverseField& target_field(int targetIndex);

    [[nodiscard]] RoutePlannerStats stats() const noexcept
    {
        return {grid_.count(), seenNodes_, sightRays_, regionScans_};
    }

private:
    RoutePlanner(const ProjectileWorld& projectiles, RouteGrid grid,
                 std::vector<RouteTarget> targets, double eyeHeight, int beamWidth);

    const ProjectileWorld* projectiles_ = nullptr;
    RouteGrid grid_;
    std::vector<RouteTarget> targets_;
    double eyeHeight_ = 1.75;
    int beamWidth_ = 384;

    std::vector<std::uint32_t> seenCache_;
    std::vector<std::uint32_t> testedCache_;
    std::vector<std::optional<ReverseField>> fields_;
    int seenNodes_ = 0;
    int sightRays_ = 0;
    int regionScans_ = 0;
};

} // namespace av::sim
