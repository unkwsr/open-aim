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

struct ShippedMapFixture {
    CollisionWorld collision;
    std::filesystem::path path;
    mutable std::optional<ProjectileWorld> projectiles;

    const ProjectileWorld& projectile_world() const
    {
        if (!projectiles) {
            projectiles = ProjectileWorld::load_map(path);
        }
        return *projectiles;
    }
};

const ShippedMapFixture* shared_shipped_map(std::string_view mapName, bool withArt)
{
    static const test::DrillResources res;
    (void)res;
    static std::unordered_map<std::string, std::optional<ShippedMapFixture>> fixtures;
    const std::string key = std::string(mapName) + (withArt ? "|art" : "|pawn");
    auto it = fixtures.find(key);
    if (it != fixtures.end()) {
        return it->second ? &*it->second : nullptr;
    }
    const auto path = test::upstream() / "app/site/aim-maps" / (std::string(mapName) + ".collision.json");
    if (!std::filesystem::is_regular_file(path)) {
        fixtures.emplace(key, std::nullopt);
        return nullptr;
    }
    ShippedMapFixture fix{
        withArt ? CollisionWorld::load_map(path) : CollisionWorld::load(path),
        path,
        std::nullopt,
    };
    auto [inserted, _] = fixtures.emplace(key, std::move(fix));
    return &*inserted->second;
}

struct ShippedDrillFixture {
    DrillFile drill;
    const ShippedMapFixture* map = nullptr;
    std::optional<RoutePlanner> planner;
};

ShippedDrillFixture* shared_shipped_drill(const char* scenario, bool withArt = false)
{
    static const test::DrillResources res;
    static std::unordered_map<std::string, std::unique_ptr<ShippedDrillFixture>> cache;
    const std::string key = std::string(scenario) + (withArt ? "|art" : "|pawn");
    if (auto it = cache.find(key); it != cache.end()) {
        return it->second.get();
    }
    const auto drillPath = test::upstream() / scenario;
    if (!std::filesystem::is_regular_file(drillPath)) {
        return nullptr;
    }
    auto drill = load_drill(drillPath);
    if (!drill.doc.environment.map) {
        return nullptr;
    }
    const auto* map = shared_shipped_map(*drill.doc.environment.map, withArt);
    if (!map) {
        return nullptr;
    }
    auto planner = RoutePlanner::create(
        drill.doc, map->collision, map->projectile_world(), res.bodies, res.movement, res.weapons);
    auto fix = std::make_unique<ShippedDrillFixture>(
        ShippedDrillFixture{std::move(drill), map, std::move(planner)});
    auto* ptr = fix.get();
    cache.emplace(key, std::move(fix));
    return ptr;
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
    const auto* splitMap = shared_shipped_map("bonsai", false);
    if (!splitMap) {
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

    const auto& splitWorld = splitMap->collision;
    CHECK(!splitWorld.ropes().empty());
    const auto splitDrill = load_drill(test::upstream() / "scenarios/split-a-main-attack-pre-aim-easy.json");
    RouteGridOptions splitOpts;
    splitOpts.bounds = makeBounds(splitDrill.doc);
    splitOpts.links = build_rope_links(splitWorld.ropes());
    const Vec3 splitSpawn{splitDrill.doc.playerSpawn.position.x,
                          splitDrill.doc.playerSpawn.position.y,
                          splitDrill.doc.playerSpawn.position.z};
    const auto t1 = std::chrono::steady_clock::now();
    const auto splitGrid = build_route_grid(splitWorld, splitSpawn, splitOpts);
    const auto t2 = std::chrono::steady_clock::now();
    REQUIRE(splitGrid.has_value());
    CHECK(splitGrid->count() > 500);
    CHECK_FALSE(splitGrid->truncated);

    std::unordered_map<std::int64_t, int> columnCounts;
    int multiLevelColumns = 0;
    for (int i = 0; i < splitGrid->count(); ++i) {
        const auto gx = static_cast<std::int64_t>(
            std::llround((splitGrid->x[i] - splitGrid->originX) / splitGrid->cellSize));
        const auto gz = static_cast<std::int64_t>(
            std::llround((splitGrid->z[i] - splitGrid->originZ) / splitGrid->cellSize));
        const auto key = (gx << 20) ^ gz;
        if (++columnCounts[key] == 2) {
            ++multiLevelColumns;
        }
    }
    const auto ms = [](auto a, auto b) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
    };
    MESSAGE("split grid=", ms(t1, t2), "ms nodes=", splitGrid->count(),
            " ropes=", splitWorld.ropes().size(),
            " multiLevelCols=", multiLevelColumns);
    CHECK(multiLevelColumns > 0);
}

TEST_CASE("Route planner visibility sampling checks head, shoulders, strafe lanes, and corner peeks")
{
    std::vector<Triangle> pawnTris;
    std::vector<ProjectileTriangle> projTris;
    auto addWall = [&](float x0, float x1, float z0, float z1, float y0, float y1, bool volume = false) {
        std::vector<Triangle> box;
        add_quad(box, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0});
        add_quad(box, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1});
        add_quad(box, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0});
        add_quad(box, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1});
        for (const auto& t : box) {
            if (!volume) {
                pawnTris.push_back(t);
            }
            projTris.push_back({t, volume ? ShotSurface::free : ShotSurface::concrete, volume});
        }
    };
    add_floor(pawnTris, -6.f, 6.f, -12.f, 4.f, 0.f);
    // Wall from x=-6 to x=1 at z=-4 blocks direct LOS from start (0,0,2) to bot A (-3,0,-8).
    addWall(-6.f, 1.f, -4.2f, -3.8f, 0.f, 3.f);
    // Thin pillar at (2.5, -5) blocks center of bot B (3, 0, -8) from (3, 1.75, 2)?
    // Actually narrow pillar width 0.2m at x in [2.9, 3.1], z in [-5.1, -4.9] blocks head/chest center
    // while shoulder offset (0.22 m) sees around it.
    addWall(2.9f, 3.1f, -5.1f, -4.9f, 0.f, 3.f);
    // Projectile volume (sightSkip) across z=-2 should NOT block sight.
    addWall(-6.f, 6.f, -2.05f, -1.95f, 0.f, 3.f, true);

    const CollisionWorld collision(pawnTris);
    const ProjectileWorld projectiles(projTris);
    const test::DrillResources res;

    SceneDoc doc;
    doc.rules.weapon = "vandal";
    doc.playerSpawn.position = {0.0, 0.0, 2.0};

    SceneActor standActor;
    standActor.id = "bot-stand";
    standActor.body.shape = BodyShape::humanoid;
    standActor.body.weapon = "vandal";
    doc.actors.push_back(standActor);

    SceneActor strafeActor = standActor;
    strafeActor.id = "bot-strafe";
    StrafeBehavior sb;
    sb.travel = {2.0, 2.0};
    strafeActor.behaviors.push_back(Behavior{BehaviorKind::strafe, sb});
    doc.actors.push_back(strafeActor);

    SceneSpawner spCorner;
    spCorner.id = "sp-corner";
    spCorner.actorTemplateId = "bot-stand";
    spCorner.position = {-3.0, 0.0, -8.0};
    doc.spawners.push_back(spCorner);

    SceneSpawner spPillar;
    spPillar.id = "sp-pillar";
    spPillar.actorTemplateId = "bot-stand";
    spPillar.position = {3.0, 0.0, -8.0};
    doc.spawners.push_back(spPillar);

    SceneSpawner spStrafe;
    spStrafe.id = "sp-strafe";
    spStrafe.actorTemplateId = "bot-strafe";
    spStrafe.position = {-3.0, 0.0, -10.0};
    spStrafe.rotationY = 0.0;
    doc.spawners.push_back(spStrafe);

    auto planner = RoutePlanner::create(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons);
    REQUIRE(planner.has_value());
    REQUIRE(planner->targets().size() == 3);

    const int startNode = planner->grid().start;
    // sp-corner is occluded from start, sp-pillar is visible via shoulder sample,
    // and sightSkip volume at z=-2 does not block sp-pillar.
    const std::uint32_t visAtStart = planner->visible_mask(startNode, 0b111u);
    CHECK((visAtStart & (1u << 0)) == 0u);
    CHECK((visAtStart & (1u << 1)) != 0u);

    const int raysAfterFirst = planner->stats().sightRays;
    CHECK(planner->visible_mask(startNode, 0b111u) == visAtStart);
    CHECK(planner->stats().sightRays == raysAfterFirst);

    // Reverse Dijkstra for sp-corner finds finite distance from start (must walk around wall at x>1).
    const auto& cornerField = planner->target_field(0);
    CHECK(std::isfinite(cornerField.dist[startNode]));
    CHECK(cornerField.dist[startNode] > 0.0);
    // Strafe target at (-3, 0, -10) with +-1m travel reaches x=-2, still occluded until x>1,
    // verify lane sample points were created.
    CHECK(planner->targets()[2].lanes.size() == 2);
}

TEST_CASE("Route planner visibility sampling works on shipped Ascent drill")
{
    auto* fix = shared_shipped_drill("scenarios/ascent-a-main-attack-pre-aim-easy.json", false);
    if (!fix) {
        MESSAGE("Skipping shipped drill visibility test without upstream data");
        return;
    }
    REQUIRE(fix->planner.has_value());
    auto& planner = *fix->planner;
    REQUIRE(planner.targets().size() >= 10);

    const int startNode = planner.grid().start;
    int reachable = 0;
    for (int i = 0; i < static_cast<int>(planner.targets().size()); ++i) {
        const auto& field = planner.target_field(i);
        if (std::isfinite(field.dist[startNode])) {
            ++reachable;
        }
    }
    CHECK(reachable == static_cast<int>(planner.targets().size()));
    CHECK(planner.stats().sightRays > 0);
}

TEST_CASE("Route planner beam search orders targets and reports aim delta")
{
    std::vector<Triangle> pawnTris;
    std::vector<ProjectileTriangle> projTris;
    auto addWall = [&](float x0, float x1, float z0, float z1, float y0, float y1) {
        std::vector<Triangle> box;
        add_quad(box, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0});
        add_quad(box, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1});
        add_quad(box, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0});
        add_quad(box, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1});
        for (const auto& t : box) {
            pawnTris.push_back(t);
            projTris.push_back({t, ShotSurface::concrete, false});
        }
    };
    add_floor(pawnTris, -8.f, 8.f, -14.f, 4.f, 0.f);
    // Wall from x=-8 to x=2 at z=-5 occludes bot C (x=-4, z=-10) until peeking x > 2.
    addWall(-8.f, 2.f, -5.2f, -4.8f, 0.f, 3.f);

    const CollisionWorld collision(pawnTris);
    const ProjectileWorld projectiles(projTris);
    const test::DrillResources res;

    SceneDoc doc;
    doc.rules.weapon = "vandal";
    doc.playerSpawn.position = {0.0, 0.0, 2.0};
    SceneActor actor;
    actor.id = "bot";
    actor.body.shape = BodyShape::humanoid;
    actor.body.weapon = "vandal";
    doc.actors.push_back(actor);

    SceneSpawner spA{"sp-near-right", SpawnerKind::fixed, "bot", {3.5, 0.0, -3.0}, {}};
    SceneSpawner spB{"sp-near-left", SpawnerKind::fixed, "bot", {-3.5, 0.0, -3.0}, {}};
    SceneSpawner spC{"sp-hidden", SpawnerKind::fixed, "bot", {-4.0, 0.0, -10.0}, {}};
    doc.spawners = {spA, spB, spC};

    auto planner = RoutePlanner::create(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons);
    REQUIRE(planner.has_value());

    const auto plan = planner->plan();
    REQUIRE(plan.steps.size() == 3);
    CHECK(plan.numbers.size() == 3);
    CHECK(plan.seconds > 0.0);
    CHECK(plan.route.size() >= 2);
    for (int i = 0; i < 3; ++i) {
        CHECK(plan.steps[i].order == i + 1);
        CHECK_FALSE(plan.steps[i].unreachable);
    }
    // Bot C is hidden behind the wall and cannot be killed before walking out past x=2,
    // so it must come last after clearing the visible bots.
    CHECK(plan.steps[2].spawnerId == "sp-hidden");

    // Verify route_aim_delta (Py + distH) against exact geometry.
    const Vec3 eye{0.0, 1.75, 2.0};
    const Vec3 head{0.0, 1.50, -8.0};
    const Vec3 aimLevel = Vec3{0.0, -0.25, -10.0}; // aims directly through head
    const auto level = route_aim_delta(eye, aimLevel, head);
    CHECK(level.distH == doctest::Approx(10.0));
    CHECK(level.deltaM == doctest::Approx(0.0).epsilon(1e-6));

    const auto high = route_aim_delta(eye, {0.0, 0.0, -1.0}, head);
    CHECK(high.deltaM == doctest::Approx(0.25));
    const auto straightUp = route_aim_delta(eye, {0.0, 1.0, 0.0}, head);
    CHECK(std::isinf(straightUp.deltaM));
    CHECK(straightUp.deltaM > 0.0);
}

TEST_CASE("Route planner beam search plans two shipped drills completely")
{
    const std::array<std::pair<const char*, bool>, 2> drills{{
        {"scenarios/ascent-a-main-attack-pre-aim-easy.json", false},
        {"scenarios/ascent-a-retake-pre-aim-easy.json", false},
    }};
    for (const auto& [scenario, withArt] : drills) {
        auto* fix = shared_shipped_drill(scenario, withArt);
        if (!fix) {
            MESSAGE("Skipping shipped drill beam search test without upstream data");
            return;
        }
        REQUIRE(fix->planner.has_value());
        const auto picked = select_route_spawners(fix->drill.doc);
        const auto plan = fix->planner->plan(picked);
        REQUIRE(plan.steps.size() == fix->planner->targets().size());
        CHECK(plan.numbers.size() == plan.steps.size());
        CHECK(plan.seconds > 0.0);
        CHECK(!plan.route.empty());
        for (std::size_t i = 0; i < plan.steps.size(); ++i) {
            CHECK(plan.steps[i].order == static_cast<int>(i + 1));
            CHECK_FALSE(plan.steps[i].unreachable);
        }
    }
}

TEST_CASE("Route session advances on in-order kill and replans on out-of-order kill")
{
    std::vector<Triangle> pawnTris;
    std::vector<ProjectileTriangle> projTris;
    auto addWall = [&](float x0, float x1, float z0, float z1, float y0, float y1) {
        std::vector<Triangle> box;
        add_quad(box, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0});
        add_quad(box, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1});
        add_quad(box, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0});
        add_quad(box, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1});
        for (const auto& t : box) {
            pawnTris.push_back(t);
            projTris.push_back({t, ShotSurface::concrete, false});
        }
    };
    add_floor(pawnTris, -8.f, 8.f, -14.f, 4.f, 0.f);
    // Wall blocks sp-hidden until walking past x=2.
    addWall(-8.f, 2.f, -5.2f, -4.8f, 0.f, 3.f);

    const CollisionWorld collision(pawnTris);
    const ProjectileWorld projectiles(projTris);
    const test::DrillResources res;

    SceneDoc doc;
    doc.rules.weapon = "vandal";
    doc.playerSpawn.position = {0.0, 0.0, 2.0};
    SceneActor actor;
    actor.id = "bot";
    actor.body.shape = BodyShape::humanoid;
    actor.body.weapon = "vandal";
    doc.actors.push_back(actor);

    doc.spawners = {
        {"sp-1", SpawnerKind::fixed, "bot", {3.5, 0.0, -3.0}, {}},
        {"sp-2", SpawnerKind::fixed, "bot", {-3.5, 0.0, -3.0}, {}},
        {"sp-3", SpawnerKind::fixed, "bot", {-4.0, 0.0, -10.0}, {}},
    };

    auto planner = RoutePlanner::create(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons);
    REQUIRE(planner.has_value());

    RouteSession session(*planner);
    session.advance();
    const auto* initial = session.current_plan();
    REQUIRE(initial != nullptr);
    REQUIRE(initial->steps.size() == 3);
    const std::string firstId = initial->steps[0].spawnerId;
    const std::string secondId = initial->steps[1].spawnerId;
    const std::string thirdId = initial->steps[2].spawnerId;

    std::vector<RouteBotSnapshot> actors;
    for (int i = 0; i < 3; ++i) {
        const auto& t = planner->targets()[i];
        actors.push_back({static_cast<std::uint32_t>(i + 1), t.spawnerId, t.head, {}, true, true});
    }
    const Vec3 playerPos{0.0, 0.0, 2.0};
    const Vec3 eye{0.0, 1.75, 2.0};
    const Vec3 aimDir{0.0, 0.0, -1.0};

    // Frame 1 at t=0: all alive, no replan.
    auto out = session.update(0.0, playerPos, eye, aimDir, actors, projectiles);
    CHECK(out.ready);
    CHECK(out.total == 3);
    CHECK(out.left == 3);
    CHECK(out.nextOrder == 1);
    REQUIRE(out.aim.has_value());
    CHECK(session.replan_count() == 0);

    // Kill first target in-order at t=1.0 -> advances to order 2 without replanning.
    for (auto& a : actors) {
        if (a.spawnerId == firstId) {
            a.alive = false;
        }
    }
    out = session.update(1.0, playerPos, eye, aimDir, actors, projectiles);
    CHECK(out.left == 2);
    CHECK(out.nextOrder == 2);
    CHECK(session.replan_count() == 0);
    CHECK(session.number_of(secondId) == 2);
    CHECK(session.number_of(thirdId) == 3);

    // Now test out-of-order kill on a fresh session: kill thirdId first at t=1.0.
    RouteSession oooSession(*planner);
    oooSession.advance();
    std::vector<RouteBotSnapshot> oooActors;
    for (int i = 0; i < 3; ++i) {
        const auto& t = planner->targets()[i];
        oooActors.push_back(
            {static_cast<std::uint32_t>(i + 1), t.spawnerId, t.head, {}, true, true});
    }
    (void)oooSession.update(0.0, playerPos, eye, aimDir, oooActors, projectiles);
    for (auto& a : oooActors) {
        if (a.spawnerId == thirdId) {
            a.alive = false;
        }
    }
    auto oooOut = oooSession.update(1.0, playerPos, eye, aimDir, oooActors, projectiles);
    CHECK(oooSession.job_pending());
    oooSession.advance();
    oooOut = oooSession.update(1.0, playerPos, eye, aimDir, oooActors, projectiles);
    CHECK(oooSession.replan_count() == 1);
    CHECK(oooOut.left == 2);
    CHECK(oooOut.nextOrder == 2);
    REQUIRE(oooSession.current_plan() != nullptr);
    CHECK(oooSession.current_plan()->steps.size() == 2);

    // Killing another out-of-order bot within Hy (0.5s) respects cooldown until t >= 1.5.
    for (auto& a : oooActors) {
        if (a.spawnerId == secondId) {
            a.alive = false;
        }
    }
    (void)oooSession.update(1.2, playerPos, eye, aimDir, oooActors, projectiles);
    CHECK(oooSession.replan_count() == 1);

    // If a remaining bot is killed while a replan job is still in flight, the stale replan
    // result is discarded (matching Vy._ in OkAdunfX.js:841).
    (void)oooSession.update(2.0, playerPos, eye, aimDir, oooActors, projectiles);
    CHECK(oooSession.job_pending());
    for (auto& a : oooActors) {
        if (a.spawnerId == firstId) {
            a.alive = false;
        }
    }
    (void)oooSession.update(2.1, playerPos, eye, aimDir, oooActors, projectiles);
    oooSession.advance();
    CHECK(oooSession.replan_count() == 1);
}

TEST_CASE("Route planner cache reuses planner on matching key and invalidates on changes")
{
    std::vector<Triangle> pawnTris;
    add_floor(pawnTris, -6.f, 6.f, -8.f, 4.f, 0.f);
    std::vector<ProjectileTriangle> projTris;
    for (const auto& t : pawnTris) {
        projTris.push_back({t, ShotSurface::concrete, false});
    }
    const CollisionWorld collision(pawnTris);
    const ProjectileWorld projectiles(projTris);
    const test::DrillResources res;

    SceneDoc doc;
    doc.environment.map = "ascent";
    doc.meta.seed = 101;
    doc.rules.weapon = "vandal";
    doc.playerSpawn.position = {0.0, 0.0, 2.0};
    SceneActor actor;
    actor.id = "bot";
    actor.body.shape = BodyShape::humanoid;
    doc.actors.push_back(actor);
    doc.spawners = {{"sp-1", SpawnerKind::fixed, "bot", {0.0, 0.0, -4.0}, {}}};

    auto p1 = cached_route_planner(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-a");
    REQUIRE(p1 != nullptr);
    CHECK_FALSE(p1->grid_ready());

    // Seed changes do not invalidate Ny(doc), matching OkAdunfX.js:841.
    SceneDoc replayDoc = doc;
    replayDoc.meta.seed = 999;
    auto p2 = cached_route_planner(
        replayDoc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-a");
    CHECK(p2 == p1);

    // Terrain change misses cache.
    auto p3 = cached_route_planner(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-b");
    CHECK(p3 != nullptr);
    CHECK(p3 != p1);

    // Weapon / spawner / spawn / blocks changes miss cache.
    SceneDoc modDoc = doc;
    modDoc.rules.weapon = "phantom";
    auto p4 = cached_route_planner(
        modDoc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-b");
    CHECK(p4 != nullptr);
    CHECK(p4 != p3);

    SceneDoc spawnDoc = modDoc;
    spawnDoc.playerSpawn.position.x += 1.0;
    auto p5 = cached_route_planner(
        spawnDoc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-b");
    CHECK(p5 != nullptr);
    CHECK(p5 != p4);

    SceneDoc spawnerDoc = spawnDoc;
    spawnerDoc.spawners[0].position.z -= 1.0;
    auto p6 = cached_route_planner(
        spawnerDoc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-b");
    CHECK(p6 != nullptr);
    CHECK(p6 != p5);

    SceneDoc blockDoc = spawnerDoc;
    SceneBlock block;
    block.shape = BlockShape::box;
    block.position = {0.0, 0.5, -2.0};
    block.size = {1.0, 1.0, 1.0};
    blockDoc.blocks.push_back(block);
    auto p7 = cached_route_planner(
        blockDoc, collision, projectiles, res.bodies, res.movement, res.weapons, "terrain-b");
    CHECK(p7 != nullptr);
    CHECK(p7 != p6);
}

TEST_CASE("Route session 3 ms budget slice returns promptly and leaves ready false on shipped map")
{
    auto* fix = shared_shipped_drill("scenarios/ascent-a-main-attack-pre-aim-easy.json", false);
    if (!fix) {
        MESSAGE("Skipping shipped time-slice test without upstream data");
        return;
    }
    const test::DrillResources res;
    auto deferred = RoutePlanner::create(
        fix->drill.doc, fix->map->collision, fix->map->projectile_world(),
        res.bodies, res.movement, res.weapons, 384, /*eagerGrid=*/false);
    REQUIRE(deferred.has_value());
    CHECK_FALSE(deferred->grid_ready());

    RouteSession session(std::move(*deferred), select_route_spawners(fix->drill.doc));
    CHECK_FALSE(session.ready());

    const auto t0 = std::chrono::steady_clock::now();
    session.advance(3.0);
    const auto elapsedMs =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    MESSAGE("One 3 ms advance() slice took ", elapsedMs, " ms");
    CHECK(elapsedMs < 50.0);
    CHECK_FALSE(session.ready());
    CHECK(session.job_pending());

    std::vector<RouteBotSnapshot> emptyActors;
    const auto unreadyOut = session.update(
        0.0,
        {fix->drill.doc.playerSpawn.position.x,
         fix->drill.doc.playerSpawn.position.y,
         fix->drill.doc.playerSpawn.position.z},
        {fix->drill.doc.playerSpawn.position.x,
         fix->drill.doc.playerSpawn.position.y + 1.75,
         fix->drill.doc.playerSpawn.position.z},
        {0.0, 0.0, -1.0}, emptyActors, fix->map->projectile_world());
    CHECK_FALSE(unreadyOut.ready);
    CHECK(unreadyOut.total == 0);
    CHECK(unreadyOut.left == 0);
    CHECK(unreadyOut.nextOrder == 0);
    CHECK_FALSE(unreadyOut.nextActorId.has_value());
    CHECK_FALSE(unreadyOut.aim.has_value());

    while (!session.ready()) {
        session.advance(8.0);
    }
    REQUIRE(session.current_plan() != nullptr);
    REQUIRE(fix->planner.has_value());
    const auto refPlan = fix->planner->plan(select_route_spawners(fix->drill.doc));
    CHECK(session.current_plan()->steps.size() == refPlan.steps.size());
    for (std::size_t i = 0; i < refPlan.steps.size(); ++i) {
        CHECK(session.current_plan()->steps[i].spawnerId == refPlan.steps[i].spawnerId);
    }
}

TEST_CASE("Route grid head lines merge walls, respect sightSkip, and resume identically across budgets")
{
    std::vector<Triangle> pawnTris;
    std::vector<ProjectileTriangle> projTris;
    auto addWall = [&](float x0, float x1, float z0, float z1, float y0, float y1, bool volume = false) {
        std::vector<Triangle> box;
        add_quad(box, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0});
        add_quad(box, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1});
        add_quad(box, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0});
        add_quad(box, {x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1});
        for (const auto& t : box) {
            if (!volume) {
                pawnTris.push_back(t);
            }
            projTris.push_back({t, volume ? ShotSurface::free : ShotSurface::concrete, volume});
        }
    };

    // Large enough floor (> 400 grid nodes) so Sy = 64 yields multiple times.
    add_floor(pawnTris, -6.f, 6.f, -5.f, 5.f, 0.f);
    for (const auto& t : pawnTris) {
        projTris.push_back({t, ShotSurface::concrete, false});
    }
    // Solid wall at z = -4.0 facing +Z across [-5.5, 5.5].
    addWall(-5.5f, 5.5f, -4.2f, -4.0f, 0.f, 3.f, false);
    // sightSkip volume in front of the wall must be ignored.
    addWall(-6.f, 6.f, -2.05f, -1.95f, 0.f, 3.f, true);
    // Off-grid wall outside the planner grid must produce zero lines.
    addWall(18.f, 19.f, -4.f, 4.f, 0.f, 3.f, false);

    const CollisionWorld collision(pawnTris);
    const ProjectileWorld projectiles(projTris);
    const test::DrillResources res;

    SceneDoc doc;
    doc.environment.map = "synthetic-s41";
    doc.rules.weapon = "vandal";
    doc.playerSpawn.position = {0.0, 0.0, 2.0};
    SceneActor actor;
    actor.id = "bot";
    actor.body.shape = BodyShape::humanoid;
    actor.body.weapon = "vandal";
    doc.actors.push_back(actor);
    doc.spawners = {{"sp-1", SpawnerKind::fixed, "bot", {0.0, 0.0, 0.0}, {}}};

    auto eager = RoutePlanner::create(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons, 384, true);
    REQUIRE(eager.has_value());
    REQUIRE(eager->grid().count() > 200);

    const auto fullLines = build_route_head_lines(
        eager->grid(), projectiles, eager->head_height());
    REQUIRE(!fullLines.empty());

    bool hasFrontWall = false;
    double frontSpan = 0.0;
    for (const auto& line : fullLines) {
        CHECK(line.start.y == doctest::Approx(eager->head_height()).epsilon(1e-4));
        CHECK(line.end.y == doctest::Approx(eager->head_height()).epsilon(1e-4));
        CHECK(line.floorStart == doctest::Approx(0.0));
        CHECK(line.floorEnd == doctest::Approx(0.0));
        // Off-grid wall at x=18 and sightSkip volume at z=-2 must produce no segments.
        CHECK(line.start.x < 7.0);
        CHECK(line.end.x < 7.0);
        if (std::abs(line.start.z - (-3.94)) < 0.02 && std::abs(line.end.z - (-3.94)) < 0.02) {
            hasFrontWall = true;
            frontSpan += std::abs(line.end.x - line.start.x);
        }
    }
    CHECK(hasFrontWall);
    CHECK(frontSpan > 8.0);

    // Resumable HeadLineJob with immediate deadlines yields multiple times and matches full run.
    auto job = eager->create_head_line_job();
    int slices = 0;
    while (!job.done()) {
        (void)job.run(HeadLineJob::Clock::now());
        ++slices;
    }
    CHECK(slices >= 3);
    const auto slicedLines = job.take_lines();
    REQUIRE(slicedLines.size() == fullLines.size());
    for (std::size_t i = 0; i < fullLines.size(); ++i) {
        CHECK(slicedLines[i].start.x == doctest::Approx(fullLines[i].start.x));
        CHECK(slicedLines[i].start.y == doctest::Approx(fullLines[i].start.y));
        CHECK(slicedLines[i].start.z == doctest::Approx(fullLines[i].start.z));
        CHECK(slicedLines[i].end.x == doctest::Approx(fullLines[i].end.x));
        CHECK(slicedLines[i].end.y == doctest::Approx(fullLines[i].end.y));
        CHECK(slicedLines[i].end.z == doctest::Approx(fullLines[i].end.z));
        CHECK(slicedLines[i].floorStart == doctest::Approx(fullLines[i].floorStart));
        CHECK(slicedLines[i].floorEnd == doctest::Approx(fullLines[i].floorEnd));
    }

    // RouteSession over cached_route_planner builds headLines incrementally and caches on planner.
    auto cached1 = cached_route_planner(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons, "s41-synth");
    REQUIRE(cached1 != nullptr);
    RouteSession session1(cached1, std::nullopt, &collision, &projectiles);
    CHECK_FALSE(session1.head_lines_ready());
    CHECK(session1.head_lines() == nullptr);
    int sessionSlices = 0;
    while (!session1.ready() || !session1.head_lines_ready()) {
        session1.advance(0.01);
        ++sessionSlices;
        REQUIRE(sessionSlices < 5000);
    }
    CHECK(sessionSlices >= 3);
    REQUIRE(session1.head_lines() != nullptr);
    const auto& sessionLines = *session1.head_lines();
    REQUIRE(sessionLines.size() == fullLines.size());
    for (std::size_t i = 0; i < fullLines.size(); ++i) {
        CHECK(sessionLines[i].start.x == doctest::Approx(fullLines[i].start.x));
        CHECK(sessionLines[i].start.y == doctest::Approx(fullLines[i].start.y));
        CHECK(sessionLines[i].start.z == doctest::Approx(fullLines[i].start.z));
        CHECK(sessionLines[i].end.x == doctest::Approx(fullLines[i].end.x));
        CHECK(sessionLines[i].end.y == doctest::Approx(fullLines[i].end.y));
        CHECK(sessionLines[i].end.z == doctest::Approx(fullLines[i].end.z));
    }

    // Second RouteSession on matching cache reuses headLines without rebuilding.
    auto cached2 = cached_route_planner(
        doc, collision, projectiles, res.bodies, res.movement, res.weapons, "s41-synth");
    CHECK(cached2 == cached1);
    RouteSession session2(cached2, std::nullopt, &collision, &projectiles);
    CHECK(session2.head_lines_ready());
    CHECK(session2.head_lines() == session1.head_lines());
}

TEST_CASE("Route grid head lines timing and budget equivalence on two shipped maps")
{
    const std::array<const char*, 2> scenarios{{
        "scenarios/ascent-a-main-attack-pre-aim-easy.json",
        "scenarios/split-a-main-attack-pre-aim-easy.json",
    }};
    for (const char* scenario : scenarios) {
        auto* fix = shared_shipped_drill(scenario, false);
        if (!fix) {
            MESSAGE("Skipping shipped head lines timing test without upstream data for ", scenario);
            return;
        }
        REQUIRE(fix->planner.has_value());

        const auto fullStart = std::chrono::steady_clock::now();
        const auto fullLines = build_route_head_lines(
            fix->planner->grid(), fix->map->projectile_world(), fix->planner->head_height());
        const double fullMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - fullStart).count();

        auto job = fix->planner->create_head_line_job();
        int slices = 0;
        const auto slicedStart = std::chrono::steady_clock::now();
        while (!job.done()) {
            (void)job.run(HeadLineJob::Clock::now() + std::chrono::milliseconds(3));
            ++slices;
        }
        const double slicedMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - slicedStart).count();
        const auto slicedLines = job.take_lines();

        MESSAGE("headLines ", std::string(scenario),
                " map=", fix->drill.doc.environment.map.value_or(""),
                " nodes=", fix->planner->grid().count(),
                " segments=", fullLines.size(),
                " fullMs=", fullMs,
                " slicedMs=", slicedMs,
                " slices=", slices);

        CHECK(!fullLines.empty());
        REQUIRE(slicedLines.size() == fullLines.size());
        std::size_t matched = 0;
        for (std::size_t i = 0; i < fullLines.size(); ++i) {
            const bool same =
                slicedLines[i].start.x == doctest::Approx(fullLines[i].start.x)
                && slicedLines[i].start.y == doctest::Approx(fullLines[i].start.y)
                && slicedLines[i].start.z == doctest::Approx(fullLines[i].start.z)
                && slicedLines[i].end.x == doctest::Approx(fullLines[i].end.x)
                && slicedLines[i].end.y == doctest::Approx(fullLines[i].end.y)
                && slicedLines[i].end.z == doctest::Approx(fullLines[i].end.z)
                && slicedLines[i].floorStart == doctest::Approx(fullLines[i].floorStart)
                && slicedLines[i].floorEnd == doctest::Approx(fullLines[i].floorEnd);
            if (!same) {
                CHECK(slicedLines[i].start.x == doctest::Approx(fullLines[i].start.x));
                CHECK(slicedLines[i].start.y == doctest::Approx(fullLines[i].start.y));
                CHECK(slicedLines[i].start.z == doctest::Approx(fullLines[i].start.z));
                CHECK(slicedLines[i].end.x == doctest::Approx(fullLines[i].end.x));
                CHECK(slicedLines[i].end.y == doctest::Approx(fullLines[i].end.y));
                CHECK(slicedLines[i].end.z == doctest::Approx(fullLines[i].end.z));
                CHECK(slicedLines[i].floorStart == doctest::Approx(fullLines[i].floorStart));
                CHECK(slicedLines[i].floorEnd == doctest::Approx(fullLines[i].floorEnd));
                break;
            }
            ++matched;
        }
        CHECK(matched == fullLines.size());
    }
}
