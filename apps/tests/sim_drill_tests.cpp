#include "av/core/json.hpp"
#include "av/sim/drill_history.hpp"
#include "sim_drill_fixture.hpp"

#include <algorithm>
#include <chrono>
#include <numbers>
#include <set>
#include <sqlite3.h>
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

TEST_CASE("Drill bots use the selected movement ruleset")
{
    const test::DrillResources resources;
    const auto rulesets = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";
    const auto valorant = MovementRules::load_ruleset(rulesets, "valorant");
    const auto run = [&](const MovementRules& movement) {
        auto file = base_drill(2);
        auto actor = sphere_actor("runner");
        PathBehavior path;
        path.waypoints = {{0, 0, -4}, {0, 0, 4}};
        path.speed = 6;
        actor.behaviors.push_back({BehaviorKind::path, path});
        file.doc.actors.push_back(actor);
        file.doc.spawners.push_back(fixed_spawner("only", actor, {0, 0, -4}));
        const auto world = test::drill_world(file.doc, movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, movement, resources.weapons,
                         world.collision, world.projectiles, {.seed = 5});
        for (int step = 0; step < 24; ++step) {
            round.step({});
        }
        REQUIRE(round.bots().size() == 1);
        return round.bots()[0].position;
    };
    const auto upstream = run(resources.movement);
    const auto calibrated = run(valorant);
    // The calibration accelerates faster, so the same route runs ahead.
    CHECK(calibrated.z > upstream.z + 0.005);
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

TEST_CASE("Flash blind follows the upstream angle and turn-away checks")
{
    const auto rules = FlashRules::load(av::read_json(test::rules));
    const Vec3 eye{0, 1.6, 0};
    const Vec3 source{0, 2.2, -10};

    const auto front = flash_blind(rules, {eye, 0, 0, source, false});
    CHECK(front.blocked.empty());
    CHECK(front.seconds == doctest::Approx(rules.maxBlind));
    CHECK(front.yawDeg == doctest::Approx(0).epsilon(1e-9));
    CHECK(front.fraction == doctest::Approx(1));

    // A third of a radian off to the side: the yaw curve starts falling at 50 degrees.
    const auto side = flash_blind(rules, {eye, 60 * std::numbers::pi / 180, 0, source, false});
    CHECK(side.seconds > 0);
    CHECK(side.seconds < rules.maxBlind);
    CHECK(side.fraction < 1);

    // Past 120 degrees the player turned away from the pop: no blind at all.
    const auto away = flash_blind(rules, {eye, std::numbers::pi, 0, source, false});
    CHECK(away.blocked == "turned-away");
    CHECK(away.seconds == 0);

    // Looking level while the flash sits about 50 degrees below the view: the pitch curve
    // falls off after 34 degrees.
    const Vec3 low{0, -5.5, -6};
    const auto down = flash_blind(rules, {eye, 0, 0, low, false});
    CHECK(down.blocked.empty());
    CHECK(down.seconds > 0);
    CHECK(down.seconds < rules.maxBlind);

    CHECK(flash_blind(rules, {eye, 0, 0, source, true}).blocked == "occluded");
    CHECK(flash_blind(rules, {eye, 0, 0, source, true}).seconds == 0);

    DrillFlash flash{1, source, 1.0, 0, 0, 0, 1, {}};
    CHECK(flash_counts_as_blind(rules, flash));
    flash.yawDeg = 80;
    CHECK_FALSE(flash_counts_as_blind(rules, flash));
    flash.yawDeg = 0;
    flash.seconds = rules.minAffectedSeconds;
    CHECK_FALSE(flash_counts_as_blind(rules, flash));
}

TEST_CASE("Flash throw arc lands on its target")
{
    const auto rules = FlashRules::load(av::read_json(test::rules));
    const Vec3 origin{1, 1.2, 2};
    const Vec3 target{7, 1.2, -3};
    double yaw = 0, scale = 1;
    flash_throw_curve(rules, origin, target, true, yaw, scale);
    const auto end = flash_arc_point(rules, origin, yaw, true, scale, rules.pop);
    CHECK(end.x == doctest::Approx(target.x).epsilon(1e-6));
    CHECK(end.z == doctest::Approx(target.z).epsilon(1e-6));
    double leftYaw = 0;
    flash_throw_curve(rules, origin, target, false, leftYaw, scale);
    CHECK(leftYaw != doctest::Approx(yaw));
}

TEST_CASE("Flash drills pop a blind at the cross stop and turn-away skips it")
{
    const test::DrillResources resources;
    const auto rules = FlashRules::load(av::read_json(test::rules));
    const auto play = [&](double yaw, double& maxBlind) {
        auto file = base_drill(4);
        file.doc.playerSpawn.position = {0, 0, 0};
        file.doc.playerSpawn.yaw = yaw;
        auto actor = sphere_actor("flasher");
        actor.body.shape = BodyShape::humanoid;
        CrossBehavior cross;
        cross.waypoints = {{0, 0, -4}, {0, 0, -6}};
        cross.speed = 5;
        cross.interval = {0.5, 0.5};
        cross.respawn = true;
        cross.flashStops.push_back({1, {0, 3, -6}, 1, std::nullopt, "left"});
        actor.behaviors.push_back({BehaviorKind::cross, cross});
        file.doc.actors.push_back(actor);
        file.doc.spawners.push_back(fixed_spawner("only", actor, {0, 0, -4}));
        const auto world = test::drill_world(file.doc,
            resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles, {.seed = 11});
        DrillInput input;
        input.movement.view = {yaw, 0};
        while (!round.result().complete && round.tick() < 640) {
            round.step(input);
            maxBlind = std::max(maxBlind, round.blind().seconds);
        }
        return round.result();
    };
    double frontBlind = 0;
    const auto front = play(0, frontBlind);
    CHECK(front.flashesFaced > 0);
    CHECK(front.flashesBlinded > 0);
    CHECK(front.flashBlindSeconds > 0);
    CHECK(frontBlind > 0.9);
    CHECK(frontBlind <= rules.maxBlind + 1e-9);

    double awayBlind = 0;
    const auto away = play(std::numbers::pi, awayBlind);
    CHECK(away.flashesFaced > 0);
    CHECK(away.flashesBlinded == 0);
    CHECK(away.flashBlindSeconds == 0);
    CHECK(awayBlind == 0);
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

TEST_CASE("Duel history counts each map generation scene once and separates opponents")
{
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::path(AV_TEST_SCRATCH)
        / ("duel-history-" + std::to_string(suffix));
    {
        DrillHistory history(path);
        history.append_duel("first", 1, 1, false, true, false, 180, 400);
        history.append_duel("first", 1, 1, false, true, false, 100, 500);
        history.append_duel("first", 1, 2, false, false, false, 220, {});
        history.append_duel("first", 1, 3, false, true, true, 500, 550);
        history.append_duel("first", 2, 1, false, true, false, 160, 200);
        history.append_duel("second", 1, 1, true, true, false, {}, 300);
    }
    {
        DrillHistory history(path);
        const auto [players, bots] = history.duel_stats();
        // The two wins in four played scenes include a skip in the 50% win rate.
        CHECK(players.scenes == 4);
        CHECK(players.won == 2);
        CHECK(static_cast<double>(players.won) / players.scenes == 0.5);
        CHECK(players.reactionMs.value_or(0) == doctest::Approx(560.0 / 3));
        CHECK(players.timeToKillMs == 300);
        CHECK(bots.scenes == 1);
        CHECK(bots.won == 1);
        CHECK_FALSE(bots.reactionMs);
        CHECK(bots.timeToKillMs == 300);
    }
    std::filesystem::remove(path / "drills.sqlite3");
    std::filesystem::remove(path);
}

TEST_CASE("Duel history migrates legacy duel_rounds without map_generation")
{
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::path(AV_TEST_SCRATCH)
        / ("duel-history-migrate-" + std::to_string(suffix));
    std::filesystem::create_directories(path);
    const auto dbPath = (path / "drills.sqlite3").u8string();
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open_v2(reinterpret_cast<const char*>(dbPath.c_str()), &db,
                            SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) == SQLITE_OK);
    const char* legacySql =
        "CREATE TABLE duel_rounds ("
        " session TEXT NOT NULL, scene INTEGER NOT NULL, bot INTEGER NOT NULL,"
        " won INTEGER NOT NULL, skipped INTEGER NOT NULL, reaction_ms REAL, ttk_ms REAL,"
        " PRIMARY KEY(session, scene));"
        "INSERT INTO duel_rounds VALUES('old', 1, 0, 1, 0, 150.0, 320.0);"
        "INSERT INTO duel_rounds VALUES('old', 2, 0, 1, 1, 400.0, 500.0);";
    REQUIRE(sqlite3_exec(db, legacySql, nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(db);

    {
        DrillHistory history(path);
        history.append_duel("old", 2, 1, false, false, false, 250.0, {});
        const auto [players, bots] = history.duel_stats();
        CHECK(players.scenes == 3);
        CHECK(players.won == 1);
        CHECK(players.reactionMs.value_or(0) == doctest::Approx(200.0));
        CHECK(players.timeToKillMs == 320.0);
        CHECK(bots.scenes == 0);
    }
    {
        DrillHistory reopened(path);
        const auto [players, bots] = reopened.duel_stats();
        CHECK(players.scenes == 3);
        CHECK(players.won == 1);
        CHECK(players.reactionMs.value_or(0) == doctest::Approx(200.0));
        CHECK(players.timeToKillMs == 320.0);
        CHECK(bots.scenes == 0);
    }
    {
        DrillHistory reopened_twice(path);
        const auto [players, bots] = reopened_twice.duel_stats();
        CHECK(players.scenes == 3);
        CHECK(players.won == 1);
        CHECK(players.reactionMs.value_or(0) == doctest::Approx(200.0));
        CHECK(players.timeToKillMs == 320.0);
        CHECK(bots.scenes == 0);
    }
    std::filesystem::remove(path / "drills.sqlite3");
    std::filesystem::remove(path);
}
