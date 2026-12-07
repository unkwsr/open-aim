#include <doctest/doctest.h>

#include "av/sim/route_planner.hpp"
#include "sim_drill_fixture.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <unordered_map>
#include <vector>

namespace {

using namespace av::sim;

void add_quad(std::vector<Triangle>& tris, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
{
    tris.push_back({a, b, c});
    tris.push_back({a, c, d});
}

void add_floor(std::vector<Triangle>& tris, float x0, float x1, float z0, float z1, float y)
{
    add_quad(tris, {x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0});
}

} // namespace

TEST_CASE("Route grid builds multi-level floors, rejects low ceilings, and connects rope links")
{
    std::vector<Triangle> tris;
    // Ground floor: x in [-4, 4], z in [-4, 4], y = 0.
    add_floor(tris, -4.f, 4.f, -4.f, 4.f, 0.f);
    // Low ceiling over x in [1.5, 4], z in [-1, 1] at y = 1.5 (< 1.96 headroom).
    add_floor(tris, 1.5f, 4.f, -1.f, 1.f, 1.5f);
    // Upper deck overlapping ground floor: x in [-2, 2], z in [-2, 2], y = 3.0.
    add_floor(tris, -2.f, 2.f, -2.f, 2.f, 3.f);
    // Separate island across a 1-cell gap (x in [5.0, 7.0], z in [-2, 2], y = 0.0).
    // Gap from x=4.0 to x=5.0 lets the 2-cell (1.0 m) jump from x=3.673 to x=4.673?
    // Actually x=3.673 to x=5.173 is 1.5 m, while x=3.673 to x=4.673 is 1.0 m (2 cells).
    // Let's place island at x in [4.5, 7.0] so x=3.673 -> x=4.173 fails, x=4.673 succeeds.
    add_floor(tris, 4.5f, 7.f, -2.f, 2.f, 0.f);

    const CollisionWorld world(tris);

    MapRope rope;
    rope.points = {{-1.0, 0.98, -3.0}, {-1.0, 3.98, 0.0}};
    rope.runSpeed = 675.0;

    RouteGridOptions opts;
    opts.bounds = {-5.0, 8.0, -2.0, 6.0, -5.0, 5.0};
    opts.links = build_rope_links(std::span(&rope, 1));
    REQUIRE(opts.links.size() == 2);

    const auto grid = build_route_grid(world, {0.173, 0.0, -3.0}, opts);
    REQUIRE(grid.has_value());
    CHECK_FALSE(grid->truncated);
    CHECK(grid->start >= 0);

    // Check overlapping vertical layers at (-1 + 0.173, 0.173) -> y=0 and y=3.
    const int groundNode = grid->nearest({-0.827, 0.0, 0.173}, 0.3, 0.5, 0.5);
    const int upperNode = grid->nearest({-0.827, 3.0, 0.173}, 0.3, 0.5, 0.5);
    REQUIRE(groundNode >= 0);
    REQUIRE(upperNode >= 0);
    CHECK(groundNode != upperNode);
    CHECK(grid->y[groundNode] == doctest::Approx(0.0));
    CHECK(grid->y[upperNode] == doctest::Approx(3.0));

    // Low ceiling at (2.673, 0.0, 0.173) should block the ground node (headroom 1.5 < 1.96).
    CHECK(grid->nearest({2.673, 0.0, 0.173}, 0.2, 0.3, 0.3) == -1);
    // Above the low ceiling at y=1.5 has infinite headroom, so it should exist if reachable;
    // here y=1.5 is > jumpUp (1.1) from y=0 so it is unreachable without a link.

    // Island across the 0.5 m gap should be reachable via the 2-cell gap jump from x=3.673 to x=4.673.
    const int islandNode = grid->nearest({5.173, 0.0, 0.173}, 0.5, 0.5, 0.5);
    CHECK(islandNode >= 0);

    // Verify reverse CSR graph matches forward CSR graph edge count.
    CHECK(grid->revFrom.size() == grid->edgeTo.size());
    CHECK(grid->revStart.back() == grid->edgeStart.back());
}

TEST_CASE("Route grid builds multi-level graph and rope links on shipped maps")
{
    const auto ascentPath = test::upstream() / "app/site/aim-maps/ascent.collision.json";
    const auto splitPath = test::upstream() / "app/site/aim-maps/bonsai.collision.json";
    if (!std::filesystem::is_regular_file(ascentPath)
        || !std::filesystem::is_regular_file(splitPath)) {
        MESSAGE("Skipping shipped map route grid test without upstream collision data");
        return;
    }

    auto makeBounds = [](const SceneDoc& doc) {
        RouteBounds b{doc.playerSpawn.position.x, doc.playerSpawn.position.x,
                      doc.playerSpawn.position.y, doc.playerSpawn.position.y,
                      doc.playerSpawn.position.z, doc.playerSpawn.position.z};
        for (const auto& sp : doc.spawners) {
            b.minX = std::min(b.minX, sp.position.x);
            b.maxX = std::max(b.maxX, sp.position.x);
            b.minY = std::min(b.minY, sp.position.y);
            b.maxY = std::max(b.maxY, sp.position.y);
            b.minZ = std::min(b.minZ, sp.position.z);
            b.maxZ = std::max(b.maxZ, sp.position.z);
        }
        b.minX -= 8.0;
        b.maxX += 8.0;
        b.minY -= 5.0;
        b.maxY += 3.0;
        b.minZ -= 8.0;
        b.maxZ += 8.0;
        return b;
    };

    const auto t0 = std::chrono::steady_clock::now();
    const auto splitWorld = CollisionWorld::load(splitPath);
    const auto t1 = std::chrono::steady_clock::now();
    CHECK(!splitWorld.ropes().empty());
    const auto splitDrill = load_drill(test::upstream() / "scenarios/split-mid-to-b-heaven-pre-aim-easy.json");
    RouteGridOptions splitOpts;
    splitOpts.bounds = makeBounds(splitDrill.doc);
    splitOpts.links = build_rope_links(splitWorld.ropes());
    const Vec3 splitSpawn{splitDrill.doc.playerSpawn.position.x,
                          splitDrill.doc.playerSpawn.position.y,
                          splitDrill.doc.playerSpawn.position.z};
    const auto splitGrid = build_route_grid(splitWorld, splitSpawn, splitOpts);
    const auto t2 = std::chrono::steady_clock::now();
    REQUIRE(splitGrid.has_value());
    CHECK(splitGrid->count() > 500);
    CHECK_FALSE(splitGrid->truncated);

    // Ascent A retake covers A Heaven over A Hell (overlapping walkable layers).
    const auto ascentWorld = CollisionWorld::load_map(ascentPath);
    const auto t3 = std::chrono::steady_clock::now();
    const auto ascentDrill = load_drill(test::upstream() / "scenarios/ascent-a-retake-pre-aim-easy.json");
    RouteGridOptions ascentOpts;
    ascentOpts.bounds = makeBounds(ascentDrill.doc);
    const Vec3 ascentSpawn{ascentDrill.doc.playerSpawn.position.x,
                           ascentDrill.doc.playerSpawn.position.y,
                           ascentDrill.doc.playerSpawn.position.z};
    const auto ascentGrid = build_route_grid(ascentWorld, ascentSpawn, ascentOpts);
    const auto t4 = std::chrono::steady_clock::now();
    REQUIRE(ascentGrid.has_value());
    CHECK(ascentGrid->count() > 500);
    CHECK_FALSE(ascentGrid->truncated);

    std::unordered_map<std::int64_t, int> columnCounts;
    int multiLevelColumns = 0;
    for (int i = 0; i < ascentGrid->count(); ++i) {
        const auto gx = static_cast<std::int64_t>(
            std::llround((ascentGrid->x[i] - ascentGrid->originX) / ascentGrid->cellSize));
        const auto gz = static_cast<std::int64_t>(
            std::llround((ascentGrid->z[i] - ascentGrid->originZ) / ascentGrid->cellSize));
        const auto key = (gx << 20) ^ gz;
        if (++columnCounts[key] == 2) {
            ++multiLevelColumns;
        }
    }
    const auto ms = [](auto a, auto b) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
    };
    MESSAGE("split load_map=", ms(t0, t1), "ms grid=", ms(t1, t2), "ms nodes=", splitGrid->count(),
            " | ascent load_map=", ms(t3, t4), "ms nodes=", ascentGrid->count(),
            " multiLevelCols=", multiLevelColumns);
    CHECK(multiLevelColumns > 0);
}
