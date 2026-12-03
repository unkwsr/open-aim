#include "av/sim/drill_history.hpp"
#include "sim_drill_fixture.hpp"

#include <chrono>
#include <set>
#include <doctest/doctest.h>

using namespace av::sim;

TEST_CASE("Drill bodies expose upstream sphere and humanoid hit zones")
{
    const auto bodies = DrillBodies::load(
        std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream-drills.json");
    DrillBodies::Shapes buffer;
    ActorBody body;
    body.shape = BodyShape::sphere;
    body.headSize = 0.5;
    auto shapes = bodies.place(body, {{0, 1, -8}}, buffer);
    REQUIRE(shapes.size() == 1);
    CHECK(shapes[0].zone == HitZone::head);
    const auto hit = ray_hit_shape({0, 1, 0}, {0, 0, -1}, shapes[0]);
    REQUIRE(hit);
    CHECK(*hit == doctest::Approx(7.82));

    body.shape = BodyShape::humanoid;
    body.headSize = 1;
    shapes = bodies.place(body, {{0, 0, -8}}, buffer);
    REQUIRE(shapes.size() == 22);
    CHECK(shapes[10].kind == HitShapeKind::capsule);
    CHECK(shapes[10].zone == HitZone::head);
    CHECK(shapes[10].radius == doctest::Approx(0.1147));
    CHECK(shapes[2].kind == HitShapeKind::box);
    CHECK(shapes[2].zone == HitZone::legs);
    const auto unarmed = shapes[10].center;
    body.weapon = "vandal";
    shapes = bodies.place(body, {{0, 0, -8}}, buffer);
    CHECK(shapes[10].center != unarmed);
}

TEST_CASE("Drill rounds honor seeded spawner picks, limits and duration")
{
    const test::DrillResources resources;
    DrillFile file;
    file.doc.rules.duration = 0.0625;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "single";
    file.doc.rules.scoring = "clicking";
    SceneActor actor;
    actor.id = "sphere";
    actor.body.shape = BodyShape::sphere;
    file.doc.actors.push_back(actor);
    for (const auto* id : {"one", "two", "always"}) {
        SceneSpawner node;
        node.id = id;
        node.actorTemplateId = actor.id;
        node.kind = SpawnerKind::fixed;
        node.maxAlive = 2;
        node.position = {0, 1.75, -8};
        node.faceTarget = true;
        node.spawnDelay = {0.015625, 0.015625};
        file.doc.spawners.push_back(node);
    }
    file.doc.rules.spawnerPick = SpawnerPick{{"one", "two"}, 1};
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement, resources.weapons,
                     world.collision, world.projectiles, {.seed = 42});
    round.step({});
    CHECK(round.spawns().empty());
    round.step({});
    REQUIRE(round.spawns().size() == 4);
    REQUIRE(round.bots().size() == 4);
    CHECK(round.bots()[0].spawnerId == round.bots()[1].spawnerId);
    CHECK(round.bots()[2].spawnerId == "always");
    CHECK(round.bots()[3].spawnerId == "always");
    while (!round.result().complete) {
        round.step({});
    }
    CHECK(round.tick() == 8);
    CHECK(round.result().time == doctest::Approx(0.0625));
    CHECK(round.bots().size() == 4);
}

namespace {

SceneActor sphere_actor(std::string id)
{
    SceneActor actor;
    actor.id = std::move(id);
    actor.body.shape = BodyShape::sphere;
    actor.body.headSize = 1;
    return actor;
}

SceneSpawner fixed_spawner(std::string id, const SceneActor& actor, ScenePoint position)
{
    SceneSpawner node;
    node.id = std::move(id);
    node.actorTemplateId = actor.id;
    node.kind = SpawnerKind::fixed;
    node.maxAlive = 1;
    node.position = position;
    node.spawnDelay = {0.015625, 0.015625};
    return node;
}

DrillFile base_drill(double duration)
{
    DrillFile file;
    file.doc.rules.duration = duration;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "single";
    file.doc.rules.scoring = "clicking";
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -0.5, 0};
    floor.size = {80, 1, 80};
    floor.color = "#888888";
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    return file;
}

}

TEST_CASE("Drill rounds end early when no spawner can produce another target")
{
    const test::DrillResources resources;
    auto file = base_drill(5);
    file.doc.rules.moment = SceneMoment{10};
    auto actor = sphere_actor("once");
    RespawnBehavior never;
    never.delay = {0, 0};
    never.mode = "never";
    actor.behaviors.push_back({BehaviorKind::respawn, never});
    file.doc.actors.push_back(actor);
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    const auto probe = DrillRound(file, test::rules, resources.bodies, resources.movement,
                                  resources.weapons, world.collision, world.projectiles);
    const auto eye = probe.pose().eye;
    file.doc.spawners.push_back(fixed_spawner("only", actor, {eye.x, eye.y, eye.z - 8}));
    DrillRound round(file, test::rules, resources.bodies, resources.movement, resources.weapons,
                     world.collision, world.projectiles, {.seed = 7});
    DrillInput input;
    while (!round.result().complete && round.tick() < 640) {
        input.fire = !round.bots().empty() && round.tick() % 2 == 0;
        round.step(input);
    }
    CHECK(round.result().kills == 1);
    CHECK(round.result().complete);
    CHECK(round.result().time < 1);
    CHECK(round.result().endReason == "cleared");
    CHECK(round.result().targetsTotal == 1);
    CHECK(round.result().stars == 3);
    CHECK(round.result().killLog.size() == 1);
}

TEST_CASE("Drill rounds pick one player start from the seed")
{
    const test::DrillResources resources;
    auto file = base_drill(1);
    file.doc.playerSpawn.position = {0, 0, 0};
    file.doc.playerSpawns = {{{10, 0, 0}, 1}, {{20, 0, 0}, 2}};
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    std::set<double> starts;
    for (std::uint32_t seed = 1; seed <= 12; ++seed) {
        DrillRound round(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles, {.seed = seed});
        DrillRound again(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles, {.seed = seed});
        CHECK(round.player().position.x == again.player().position.x);
        starts.insert(round.player().position.x);
    }
    CHECK(starts.size() == 3);
}

TEST_CASE("Smoke props hide a shooter from the player")
{
    const test::DrillResources resources;
    const auto count_shots = [&](bool smoke) {
        auto file = base_drill(4);
        auto actor = sphere_actor("shooter");
        actor.body.shape = BodyShape::humanoid;
        ShooterBehavior shooter;
        shooter.difficulty = "hard";
        shooter.reaction = {0.1, 0.1};
        shooter.aimErrorDeg = 0;
        shooter.maxRangeM = 60;
        actor.behaviors.push_back({BehaviorKind::shooter, shooter});
        file.doc.actors.push_back(actor);
        auto node = fixed_spawner("only", actor, {0, 0, -10});
        node.faceTarget = true;
        file.doc.spawners.push_back(node);
        if (smoke) {
            file.doc.extras["props"] = nlohmann::json::array({{
                {"kind", "smoke"}, {"id", "smoke-1"}, {"agent", "omen"}, {"at", 0},
                {"position", {{"x", 0}, {"y", 0.8}, {"z", -3}}}}});
        }
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles, {.seed = 3});
        std::size_t shots = 0;
        while (!round.result().complete) {
            round.step({});
            shots += round.tick() > 256 ? round.enemy_shots().size() : 0;
        }
        return shots;
    };
    CHECK(count_shots(false) > 0);
    CHECK(count_shots(true) == 0);
}

TEST_CASE("Drill rounds accept every enemy rank and report it")
{
    const test::DrillResources resources;
    auto file = base_drill(1);
    auto actor = sphere_actor("target");
    actor.body.shape = BodyShape::humanoid;
    ShooterBehavior shooter;
    shooter.difficulty = "easy";
    shooter.reaction = {0.5, 0.9};
    shooter.aimErrorDeg = 3;
    shooter.maxRangeM = 40;
    actor.behaviors.push_back({BehaviorKind::shooter, shooter});
    file.doc.actors.push_back(actor);
    file.doc.spawners.push_back(fixed_spawner("only", actor, {0, 0, -10}));
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    for (const auto* rank : {"off", "iron", "bronze", "silver", "gold", "platinum", "diamond",
                             "ascendant", "immortal", "radiant"}) {
        DrillRound round(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles, {.rank = rank});
        CHECK(round.result().rank == rank);
    }
    CHECK_THROWS(DrillRound(file, test::rules, resources.bodies, resources.movement,
                            resources.weapons, world.collision, world.projectiles,
                            {.rank = "mythic"}));
}

TEST_CASE("Drill history persists the best completed result per rank")
{
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::path(AV_TEST_SCRATCH)
        / ("drill-history-" + std::to_string(suffix));
    DrillResult result;
    result.complete = true;
    result.rank = "gold";
    result.score = 1000;
    result.time = 3;
    result.shots = 4;
    result.hits = 3;
    result.shootingErrors.push_back({42, 0.25, 0.5});
    {
        DrillHistory history(path);
        history.append("drill", result);
        result.score = 600;
        result.time = 1;
        history.append("drill", result);
        result.rank = "radiant";
        history.append("drill", result);
    }
    {
        DrillHistory history(path);
        const auto gold = history.record("drill", "gold");
        REQUIRE(gold);
        CHECK(gold->score == 1000);
        CHECK(gold->time == 3);
        CHECK(gold->hit_rate() == doctest::Approx(0.75));
        REQUIRE(gold->shootingErrors.size() == 1);
        CHECK(gold->shootingErrors.front().tick == 42);
        const auto radiant = history.record("drill", "radiant");
        REQUIRE(radiant);
        CHECK(radiant->score == 600);
        CHECK_FALSE(history.record("drill", "iron"));
    }
    std::filesystem::remove(path / "drills.sqlite3");
    std::filesystem::remove(path);
}
