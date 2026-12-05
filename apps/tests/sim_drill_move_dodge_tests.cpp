#include "av/core/json.hpp"
#include "av/sim/drill_history.hpp"
#include "drill_runtime.hpp"
#include "sim_drill_fixture.hpp"

#include <algorithm>
#include <cmath>
#include <doctest/doctest.h>

using namespace av::sim;

namespace {

DrillFile base_drill_with_shooter(double duration, double reaction = 0.1)
{
    DrillFile file;
    file.doc.rules.duration = duration;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "single";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true; // Enable player movement
    
    // Set player spawn position
    file.doc.playerSpawn.position = {0, 0, 0};
    
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -0.5, 0};
    floor.size = {80, 1, 80};
    floor.color = "#888888";
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    
    SceneActor actor;
    actor.id = "shooter";
    actor.body.shape = BodyShape::humanoid;
    actor.body.headSize = 1;
    
    ShooterBehavior shooter;
    shooter.difficulty = "hard";
    shooter.reaction = {reaction, reaction};
    shooter.aimErrorDeg = 0.0; // Perfect aim for testing
    shooter.maxRangeM = 60;
    actor.behaviors.push_back({BehaviorKind::shooter, shooter});
    
    file.doc.actors.push_back(actor);
    return file;
}

SceneSpawner fixed_spawner(std::string id, const SceneActor& actor, ScenePoint position)
{
    SceneSpawner node;
    node.id = std::move(id);
    node.actorTemplateId = actor.id;
    node.kind = SpawnerKind::fixed;
    node.maxAlive = 1;
    node.position = position;
    node.spawnDelay = {0, 0};
    return node;
}

}

TEST_CASE("Move-dodge reduces hits when strafing vs standing still")
{
    const test::DrillResources resources;
    int hitsStanding = 0;
    int hitsStrafing = 0;
    
    // Test 1: Player standing still (no strafe) for 2 seconds
    {
        auto file = base_drill_with_shooter(2.0); // 256 ticks at 128 Hz
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));
        
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement, 
                        resources.weapons, world.collision, world.projectiles, {.seed = 42});
        
        DrillInput input;
        int ticks = 0;
        while (!round.result().complete && ticks < 256) {
            round.step(input); // No movement input
            ++ticks;
        }
        
        hitsStanding = round.result().enemyShotsHit;
        std::cout << "Standing still: " << hitsStanding << " hits out of " 
                  << round.result().enemyShotsFaced << " shots\n";
        
        CHECK(hitsStanding > 0); // Should take some damage
    }
    
    // Test 2: Player strafing every 0.3s (38 ticks at 128 Hz) for 2 seconds
    {
        auto file = base_drill_with_shooter(2.0);
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));
        
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement, 
                        resources.weapons, world.collision, world.projectiles, {.seed = 42});
        
        DrillInput input;
        // Set initial view direction (facing forward, +Z)
        input.movement.view.yaw = 0;
        input.movement.view.pitch = 0;
        
        int ticks = 0;
        while (!round.result().complete && ticks < 256) {
            // Strafe left for ~0.3s, then right for ~0.3s
            const double phase = (ticks % 38) / 38.0;
            input.movement.strafe = phase < 0.5 ? -1.0 : 1.0;
            // Also set forward movement to ensure player actually moves
            input.movement.forward = 1.0;
            
            round.step(input);
            ++ticks;
        }
        
        hitsStrafing = round.result().enemyShotsHit;
        std::cout << "Strafing: " << hitsStrafing << " hits out of " 
                  << round.result().enemyShotsFaced << " shots\n";
        
        // Strafing should take fewer or equal hits due to move-dodge
        CHECK(hitsStrafing <= hitsStanding); // Expect reduction with move-dodge enabled
    }
    
    // Test 3: Move-dodge disabled, strafing should not help
    {
        auto file = base_drill_with_shooter(2.0);
        file.doc.rules.extras["moveDodge"] = false;
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));
        
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement, 
                        resources.weapons, world.collision, world.projectiles, {.seed = 42});
        
        DrillInput input;
        // Set initial view direction (facing forward, +Z)
        input.movement.view.yaw = 0;
        input.movement.view.pitch = 0;
        
        int ticks = 0;
        while (!round.result().complete && ticks < 256) {
            const double phase = (ticks % 38) / 38.0;
            input.movement.strafe = phase < 0.5 ? -1.0 : 1.0;
            // Also set forward movement to ensure player actually moves
            input.movement.forward = 1.0;
            round.step(input);
            ++ticks;
        }
        
        const int hitsStrafingDisabled = round.result().enemyShotsHit;
        std::cout << "Strafing (move-dodge disabled): " << hitsStrafingDisabled 
                  << " hits out of " << round.result().enemyShotsFaced << " shots\n";
        
        // With move-dodge disabled, strafing should take same or more hits than enabled
        CHECK(hitsStrafingDisabled >= hitsStrafing);
    }
}

namespace {

drill_detail::MoveDodgeState strafe_history(double dxPerTick, int ticks, int strafe = 1,
                                            const drill_detail::MoveDodgeRules& rules = {})
{
    drill_detail::MoveDodgeState state;
    // End at x = 0 so the final position aligns with the bot along -Z (pure lateral steps).
    for (int t = 0; t < ticks; ++t) {
        const Vec3 pos{(t - (ticks - 1)) * dxPerTick, 0.0, 0.0};
        drill_detail::aim_pos_hist(state, pos, static_cast<double>(t), strafe, rules);
    }
    return state;
}

}

TEST_CASE("Move-dodge strafe-miss 1.5.0 values, overrides, and pellet scaling")
{
    const Vec3 pos{0.0, 0.0, 0.0};
    const Vec3 botPos{0.0, 0.0, -10.0};

    SUBCASE("(a) standing still gives smF 0 and same result as before")
    {
        const auto rules = drill_detail::move_dodge_rules(nlohmann::json::object());
        const auto state = strafe_history(0.0, 40, 0, rules);
        const std::int64_t t = 39;

        CHECK(drill_detail::aim_strafe_miss(state, rules, pos, t, 2.8, botPos) == doctest::Approx(0.0));

        auto noStrafeMiss = rules;
        noStrafeMiss.strafeMiss = 0.0;
        const auto shot150 = drill_detail::aim_move_dodge(
            state, rules, pos, t, 1u, {true, HitZone::head, 1}, 2.8, botPos);
        const auto shot143 = drill_detail::aim_move_dodge(
            state, noStrafeMiss, pos, t, 1u, {true, HitZone::head, 1}, 2.8, botPos);
        CHECK(shot150.hit == shot143.hit);
        CHECK(shot150.zone == shot143.zone);
        CHECK(shot150.hits == shot143.hits);
    }

    SUBCASE("(b) strafe history of 0.1 m per tick for 40 ticks gives smF 0.13")
    {
        const auto rules = drill_detail::move_dodge_rules(nlohmann::json::object());
        const auto state = strafe_history(0.1, 40, 1, rules);
        const std::int64_t t = 39;

        // 32 window steps of 0.1 m each give smD = 3.2 m, saturating min(1, smD*128/32/0.5) to 1.
        const double expected = 0.13 * std::min(1.0, (32.0 * 0.1) * 128.0 / 32.0 / 0.5);
        CHECK(expected == doctest::Approx(0.13));
        CHECK(drill_detail::aim_strafe_miss(state, rules, pos, t, 2.8, botPos)
              == doctest::Approx(expected));

        // Linear ramp below ref = 0.5 m/s (0.002 m/tick * 128 Hz = 0.256 m/s -> 0.512 of max).
        const auto slowState = strafe_history(0.002, 40, 1, rules);
        const double expectedSlow = 0.13 * std::min(1.0, (32.0 * 0.002) * 128.0 / 32.0 / 0.5);
        CHECK(drill_detail::aim_strafe_miss(slowState, rules, pos, t, 2.8, botPos)
              == doctest::Approx(expectedSlow));

        // Single teleport step (> 0.1 m) is clamped to step = 0.1 m.
        drill_detail::MoveDodgeState teleportState;
        for (int tick = 0; tick < 39; ++tick) {
            drill_detail::aim_pos_hist(teleportState, {-0.5, 0.0, 0.0}, static_cast<double>(tick), 0,
                                       rules);
        }
        drill_detail::aim_pos_hist(teleportState, pos, 39.0, 1, rules);
        const double expectedTeleport = 0.13 * std::min(1.0, 0.1 * 128.0 / 32.0 / 0.5);
        CHECK(drill_detail::aim_strafe_miss(teleportState, rules, pos, 39, 2.8, botPos)
              == doctest::Approx(expectedTeleport));

        // Fewer than win + 1 samples gives smF 0 (requires h.n > 32).
        const auto shortState = strafe_history(0.1, 32, 1, rules);
        CHECK(drill_detail::aim_strafe_miss(shortState, rules, pos, 31, 2.8, botPos)
              == doctest::Approx(0.0));
    }

    SUBCASE("(c) rules strafeMiss 0.5 overrides")
    {
        const auto rules = drill_detail::move_dodge_rules(nlohmann::json{{"strafeMiss", 0.5}});
        const auto state = strafe_history(0.1, 40, 1, rules);
        CHECK(rules.strafeMiss.has_value());
        CHECK(*rules.strafeMiss == doctest::Approx(0.5));
        CHECK(drill_detail::aim_strafe_miss(state, rules, pos, 39, 2.8, botPos)
              == doctest::Approx(0.5));

        // strafeMiss also overrides adadMiss and aimErrorDeg >= oldFrom.
        const auto overrideBoth = drill_detail::move_dodge_rules(
            nlohmann::json{{"strafeMiss", 0.5}, {"adadMiss", 0.2}});
        CHECK(drill_detail::aim_strafe_miss(state, overrideBoth, pos, 39, 6.0, botPos)
              == doctest::Approx(0.5));

        // moveDodgeAdad = false disables strafe-miss even when strafeMiss is set.
        const auto adadOff = drill_detail::move_dodge_rules(
            nlohmann::json{{"strafeMiss", 0.5}, {"moveDodgeAdad", false}});
        CHECK(drill_detail::aim_strafe_miss(state, adadOff, pos, 39, 2.8, botPos)
              == doctest::Approx(0.0));
    }

    SUBCASE("(d) aimErrorDeg 5 (>= oldFrom) gives smF 0")
    {
        const auto rules = drill_detail::move_dodge_rules(nlohmann::json::object());
        const auto state = strafe_history(0.1, 40, 1, rules);
        CHECK(drill_detail::aim_strafe_miss(state, rules, pos, 39, 4.99, botPos)
              == doctest::Approx(0.13));
        CHECK(drill_detail::aim_strafe_miss(state, rules, pos, 39, 5.0, botPos)
              == doctest::Approx(0.0));
        CHECK(drill_detail::aim_strafe_miss(state, rules, pos, 39, 6.0, botPos)
              == doctest::Approx(0.0));
    }

    SUBCASE("(e) adadMiss set as a number gives smF 0")
    {
        const auto withAdadMiss = drill_detail::move_dodge_rules(nlohmann::json{{"adadMiss", 0.5}});
        const auto state = strafe_history(0.1, 40, 1, withAdadMiss);
        CHECK(withAdadMiss.adadMiss.has_value());
        CHECK(*withAdadMiss.adadMiss == doctest::Approx(0.5));
        CHECK(drill_detail::aim_strafe_miss(state, withAdadMiss, pos, 39, 2.8, botPos)
              == doctest::Approx(0.0));

        // Non-number adadMiss leaves adadMiss unset, so default strafe-miss stays active.
        const auto nullAdadMiss = drill_detail::move_dodge_rules(nlohmann::json{{"adadMiss", nullptr}});
        CHECK(!nullAdadMiss.adadMiss.has_value());
        CHECK(drill_detail::aim_strafe_miss(state, nullAdadMiss, pos, 39, 2.8, botPos)
              == doctest::Approx(0.13));
    }

    SUBCASE("(f) pellet shot hits scale by (1 - smF) with upstream rounding")
    {
        // At 0.05 m/tick (6.4 m/s) with aimErrorDeg 0, lead tracks closely so kept(body) == 1
        // and kept(head) == 1 while smF saturates to sm.
        const auto rules = drill_detail::move_dodge_rules(nlohmann::json::object());
        const auto state = strafe_history(0.05, 40, 1, rules);
        const std::int64_t t = 39;
        REQUIRE(drill_detail::aim_strafe_miss(state, rules, pos, t, 0.0, botPos)
                == doctest::Approx(0.13));

        // 10 * (1 - 0.13) = 8.7 -> 9
        const auto res10 = drill_detail::aim_move_dodge(
            state, rules, pos, t, 1u, {true, HitZone::body, 10}, 0.0, botPos);
        CHECK(res10.hit);
        CHECK(res10.zone == HitZone::body);
        CHECK(res10.hits == 9);

        // 5 * (1 - 0.13) = 4.35 -> 4
        const auto res5 = drill_detail::aim_move_dodge(
            state, rules, pos, t, 1u, {true, HitZone::body, 5}, 0.0, botPos);
        CHECK(res5.hit);
        CHECK(res5.hits == 4);

        // 5 * (1 - 0.5) = 2.5 -> 3 (Math.round / std::llround)
        const auto rulesHalf = drill_detail::move_dodge_rules(nlohmann::json{{"strafeMiss", 0.5}});
        const auto resHalf = drill_detail::aim_move_dodge(
            state, rulesHalf, pos, t, 1u, {true, HitZone::body, 5}, 0.0, botPos);
        CHECK(resHalf.hit);
        CHECK(resHalf.hits == 3);

        // 5 * (1 - 0.95) = 0.25 -> 0 -> miss with hits == 1
        const auto rulesMiss = drill_detail::move_dodge_rules(nlohmann::json{{"strafeMiss", 0.95}});
        const auto resMiss = drill_detail::aim_move_dodge(
            state, rulesMiss, pos, t, 1u, {true, HitZone::body, 5}, 0.0, botPos);
        CHECK(!resMiss.hit);
        CHECK(resMiss.hits == 1);
    }

    SUBCASE("Single-shot strafe-miss uses salt 7 after adad check")
    {
        const auto rules = drill_detail::move_dodge_rules(nlohmann::json::object());
        const auto state = strafe_history(0.05, 40, 1, rules);
        const std::int64_t t = 39;

        std::uint32_t missBotId = 0;
        for (std::uint32_t id = 1; id < 200; ++id) {
            if (drill_detail::aim_md_rand(t, std::to_string(id), 7) < 0.13) {
                missBotId = id;
                break;
            }
        }
        REQUIRE(missBotId != 0);

        // With smF = 0.13, salt 7 roll < 0.13 causes a miss.
        const auto missed = drill_detail::aim_move_dodge(
            state, rules, pos, t, missBotId, {true, HitZone::body, 1}, 0.0, botPos);
        CHECK(!missed.hit);

        // Disabling strafe-miss via strafeMiss = 0 restores the body hit.
        auto noSm = rules;
        noSm.strafeMiss = 0.0;
        const auto hit = drill_detail::aim_move_dodge(
            state, noSm, pos, t, missBotId, {true, HitZone::body, 1}, 0.0, botPos);
        CHECK(hit.hit);
    }
}

TEST_CASE("Rush mimic bots (replay copy 1) skip move-dodge")
{
    const test::DrillResources resources;
    auto makeRound = [&](bool isMimic) {
        // Wait past strafe-miss warmup (32 ticks) before the first shot so smF = 1.0 applies to every shot.
        auto file = base_drill_with_shooter(2.0, 0.35);
        if (isMimic) {
            ReplayBehavior replay;
            replay.extras["copy"] = 1;
            file.doc.actors[0].behaviors.push_back({BehaviorKind::replay, replay});
        }
        file.doc.rules.extras["strafeMiss"] = 1.0;
        file.doc.rules.extras["adadMiss"] = 1.0;
        file.doc.spawners.push_back(fixed_spawner("bot", file.doc.actors[0], {0, 0, -10}));

        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles, {.seed = 42});
        DrillInput input;
        input.movement.view.yaw = 0;
        input.movement.view.pitch = 0;
        for (int tick = 0; tick < 256 && !round.result().complete; ++tick) {
            const double phase = (tick % 38) / 38.0;
            input.movement.strafe = phase < 0.5 ? -1.0 : 1.0;
            input.movement.forward = 1.0;
            round.step(input);
        }
        return round.result();
    };

    const auto normal = makeRound(false);
    const auto mimic = makeRound(true);
    CHECK(normal.enemyShotsFaced > 0);
    CHECK(normal.enemyShotsHit == 0);
    CHECK(mimic.enemyShotsFaced > 0);
    CHECK(mimic.enemyShotsHit == mimic.enemyShotsFaced);
}