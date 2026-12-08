#include "av/core/json.hpp"
#include "av/sim/abilities.hpp"
#include "av/sim/hitscan.hpp"
#include "sim_drill_fixture.hpp"

#include <chrono>
#include <cmath>
#include <doctest/doctest.h>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <stdexcept>
#include <string>

using namespace av::sim;

namespace {

AbilityRules loaded_rules()
{
    return AbilityRules::load(
        av::read_json(std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream.json"));
}

AbilityState jett_state()
{
    AbilityState state;
    state.agent = AgentId::jett;
    state.enabled = true;
    state.tailwindCharges = 1;
    state.updraftCharges = 1;
    state.blades = 5;
    return state;
}

void step_tick(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
               const AbilityInput& input, PlayerState& player, bool grounded)
{
    auto step = ability_before_movement(state, rules, tick, input, {}, player, grounded,
                                        false, {}, 1e9, 5.4);
    (void)step;
    ability_after_movement(state, rules, tick, input, player, false, {},
                           step.events);
}

}

TEST_CASE("Ability rules load the pinned upstream timings")
{
    const auto rules = loaded_rules();
    REQUIRE(rules.enabled);
    CHECK(rules.jett.tailwind.primingTicks == 128);
    CHECK(rules.jett.tailwind.primedTicks == 960);
    CHECK(rules.jett.tailwind.dashStateTicks == 58);
    CHECK(rules.jett.tailwind.forceTicks == 58);
    CHECK(rules.jett.tailwind.gain == doctest::Approx(1.0));
    CHECK(rules.jett.updraft.recoverySeconds == doctest::Approx(0.6));
    CHECK(rules.neon.equipSeconds == doctest::Approx(0.6));
    CHECK(rules.neon.slideSpeed == doctest::Approx(12));
    CHECK(rules.chamber.headhunterWeapon == "headhunter");
    CHECK(rules.chamber.tourdeforceWeapon == "tourdeforce");
    CHECK(rules.jett.glide.floorRayMinNormal == doctest::Approx(0.5));
}

TEST_CASE("Cloudburst commits, bends while held, and expires its zone")
{
    const auto rules = loaded_rules().jett.cloudburst;
    const ProjectileWorld world;
    CloudburstState straight, curved;
    for (int tick = 0; tick < rules.commitTicks; ++tick) {
        step_cloudburst(straight, rules, true, tick, tick == 0, false, {}, {}, 0, world);
        step_cloudburst(curved, rules, true, tick, tick == 0, true, {}, {}, 0, world);
    }
    CHECK(straight.phase == 2);
    CHECK(curved.phase == 2);
    for (int tick = rules.commitTicks; tick <= rules.commitTicks + rules.fuseTicks; ++tick) {
        step_cloudburst(straight, rules, true, tick, false, false, {}, {1, 0}, 0, world);
        step_cloudburst(curved, rules, true, tick, false, true, {}, {1, 0}, 0, world);
    }
    CHECK(straight.phase == 0);
    CHECK(curved.phase == 0);
    CHECK(curved.zones[0].position.x < straight.zones[0].position.x);
    CHECK(cloudburst_scale(rules, 0) == doctest::Approx(0));
    CHECK(cloudburst_scale(rules, rules.expandTicks) == doctest::Approx(1));
    CHECK(cloudburst_scale(rules, rules.lifeTicks) == doctest::Approx(0));
    const auto born = curved.zones[0].bornTick;
    REQUIRE(born >= 0);
    step_cloudburst(curved, rules, true, born + rules.lifeTicks - 1, false, false, {}, {}, 0, world);
    CHECK(curved.zones[0].bornTick == born);
    step_cloudburst(curved, rules, true, born + rules.lifeTicks, false, false, {}, {}, 0, world);
    CHECK(curved.zones[0].bornTick == -1);
}

TEST_CASE("Cloudburst forms a zone against collision")
{
    const auto rules = loaded_rules().jett.cloudburst;
    const std::array<ProjectileTriangle, 1> wall{{
        {{{{-10, -10, -2}, {10, -10, -2}, {0, 10, -2}}}, ShotSurface::concrete}
    }};
    const ProjectileWorld world(wall);
    CloudburstState state;
    for (int tick = 0; tick < 64 && state.zones[0].bornTick < 0; ++tick) {
        step_cloudburst(state, rules, true, tick, tick == 0, false, {}, {}, 0, world);
    }
    REQUIRE(state.zones[0].bornTick >= 0);
    CHECK(state.phase == 0);
    CHECK(state.zones[0].position.z == doctest::Approx(-2 + rules.normalOffset));
}

TEST_CASE("Cloudburst cast starts through the drill input")
{
    DrillFile file;
    file.doc.rules.duration = 10;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "hold";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    test::DrillResources resources;
    auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.agent = AgentId::jett});
    DrillInput input;
    input.ability1 = true;
    input.ability1Held = true;
    input.fire = true;
    round.step(input);
    CHECK(round.ability_state().cloudburst.phase == 1);
    CHECK(round.abilities().fireBlocked);
    CHECK(round.result().shots == 0);
}

TEST_CASE("Ability rules fail loudly when the abilities object is missing")
{
    const nlohmann::json ruleset = nlohmann::json::object();
    CHECK_THROWS_AS(static_cast<void>(AbilityRules::load(ruleset)), std::invalid_argument);
}

TEST_CASE("Jett Tailwind primes for one second then dashes on the second press")
{
    const auto rules = loaded_rules();
    auto state = jett_state();
    PlayerState player;
    player.grounded = true;

    AbilityInput press;
    press.ePressed = true;
    auto step = ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK(state.tailwindPhase == 1);
    REQUIRE(step.events.size() == 1);
    CHECK(step.events[0].type == AbilityEventType::accepted);

    for (std::int64_t tick = 2; tick <= 128; ++tick) {
        step_tick(state, rules, tick, {}, player, true);
    }
    CHECK(state.tailwindPhase == 2);

    step = ability_before_movement(state, rules, 129, press, {}, player, true, false, {}, 1e9,
                                   5.4);
    CHECK(state.tailwindPhase == 3);
    CHECK(step.forceSlide);
    const double firstTick = std::hypot(player.velocity.x, player.velocity.z);
    CHECK(firstTick == doctest::Approx(rules.jett.tailwind.accel * tick_seconds));

    for (std::int64_t tick = 130; tick <= 139; ++tick) {
        step_tick(state, rules, tick, {}, player, true);
    }
    const double cruise = std::hypot(player.velocity.x, player.velocity.z);
    CHECK(cruise > 20);
    CHECK(cruise < 30);

    for (std::int64_t tick = 140; tick <= 187; ++tick) {
        step_tick(state, rules, tick, {}, player, true);
    }
    CHECK(state.tailwindPhase == 0);
}

TEST_CASE("Jett Tailwind ignores a second press while priming")
{
    const auto rules = loaded_rules();
    auto state = jett_state();
    PlayerState player;
    player.grounded = true;
    AbilityInput press;
    press.ePressed = true;
    (void)ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9, 5.4);
    auto step = ability_before_movement(state, rules, 2, press, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK(state.tailwindPhase == 1);
    REQUIRE(!step.events.empty());
    CHECK(step.events.front().type == AbilityEventType::rejected);
    CHECK(step.events.front().reason == "phase");
}

TEST_CASE("Jett Updraft spends one charge, starts after the delay and rejects in recovery")
{
    const auto rules = loaded_rules();
    auto state = jett_state();
    PlayerState player;
    player.grounded = true;
    AbilityInput press;
    press.qPressed = true;

    auto step = ability_before_movement(state, rules, 2, press, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK(state.updraftAt == 2);
    CHECK(state.updraftUntil == 2 + 77);
    CHECK(state.updraftSpeed == doctest::Approx(11.5));
    REQUIRE(!step.events.empty());
    CHECK(step.events.front().type == AbilityEventType::accepted);

    step = ability_before_movement(state, rules, 3, press, {}, player, true, false, {}, 1e9, 5.4);
    REQUIRE(!step.events.empty());
    CHECK(step.events.front().type == AbilityEventType::rejected);
    CHECK(step.events.front().reason == "blocked");

    player.grounded = true;
    player.velocity.y = 0;
    (void)ability_before_movement(state, rules, 15, {}, {}, player, true, false, {}, 1e9, 5.4);
    CHECK(player.velocity.y > 0);
    CHECK(player.velocity.y <= 20);
    CHECK_FALSE(player.grounded);
}

TEST_CASE("Jett Updraft starts at 11.5 m/s on the ground and 7 m/s two metres up")
{
    const auto rules = loaded_rules();
    auto state = jett_state();
    PlayerState player;
    player.position.y = 4;
    player.jumpStartY = 2;
    player.grounded = false;
    player.velocity.y = -1;
    AbilityInput press;
    press.qPressed = true;
    (void)ability_before_movement(state, rules, 1, press, {}, player, false, false, {}, 1e9, 5.4);
    CHECK(state.updraftSpeed == doctest::Approx(7.0));

    state = jett_state();
    player.position.y = 4;
    player.jumpStartY = 4;
    player.grounded = true;
    (void)ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9, 5.4);
    CHECK(state.updraftSpeed == doctest::Approx(11.5));
}

TEST_CASE("Jett glide hands the force to movement only above the floor gate")
{
    const auto rules = loaded_rules();
    auto state = jett_state();
    PlayerState player;
    player.position.y = 6;
    player.grounded = false;
    player.velocity.y = -1;
    AbilityInput glide;
    glide.glideHeld = true;

    auto step = ability_before_movement(state, rules, 1, glide, {}, player, false, false, {},
                                       2.0, 5.4);
    CHECK(state.gliding);
    CHECK(state.glideForce);
    CHECK(step.gravityScale == doctest::Approx(rules.jett.glide.gravityScale));
    CHECK(step.runSpeedMultiplier == doctest::Approx(1));
    CHECK(step.glide.gliding);
    REQUIRE(step.glide.active);
    CHECK(step.glide.baseSpeed == doctest::Approx(rules.jett.glide.baseSpeed));
    CHECK(step.glide.maxSpeedRatio == doctest::Approx(rules.jett.glide.maxSpeedRatio));
    CHECK(step.glide.maxDownwardSpeed
          == doctest::Approx(rules.jett.glide.maxDownwardSpeed));
    CHECK(step.glide.maxAcceleration
          == doctest::Approx(rules.jett.glide.maxAcceleration));
    CHECK(step.glide.response == doctest::Approx(rules.jett.glide.response));

    state = jett_state();
    step = ability_before_movement(state, rules, 1, glide, {}, player, false, false, {},
                                   rules.jett.glide.minimumFloorDistance - 0.1, 5.4);
    CHECK(state.gliding);
    CHECK_FALSE(state.glideForce);
    CHECK(step.gravityScale == doctest::Approx(rules.jett.glide.gravityScale));
    CHECK(step.glide.gliding);
    CHECK_FALSE(step.glide.active);
}

TEST_CASE("Neon High Gear waits for the equip delay then overrides the run speed")
{
    const auto rules = loaded_rules();
    AbilityState state;
    state.agent = AgentId::neon;
    state.enabled = true;
    PlayerState player;
    player.grounded = true;
    player.velocity = {4, 0, 0};

    AbilityInput press;
    press.ePressed = true;
    auto step = ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK(state.highGear);
    CHECK(step.runSpeedOverride == doctest::Approx(-1));
    CHECK(step.blockFire);

    const double expected = rules.neon.unarmedRunSpeed * rules.neon.sprintSpeed;
    CHECK(expected == doctest::Approx(9.1125));
    step = ability_before_movement(state, rules, 77, {}, {}, player, true, false, {}, 1e9, 5.4);
    CHECK(step.runSpeedOverride == doctest::Approx(-1));
    step = ability_before_movement(state, rules, 78, {}, {}, player, true, false, {}, 1e9, 5.4);
    CHECK(step.runSpeedOverride == doctest::Approx(expected));
}

TEST_CASE("Neon slide needs sprint, ground contact and the minimum speed")
{
    const auto rules = loaded_rules();
    AbilityState state;
    state.agent = AgentId::neon;
    state.enabled = true;
    PlayerState player;
    player.grounded = true;
    player.velocity = {2.9, 0, 0};
    AbilityInput press;
    press.ePressed = true;
    (void)ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9, 5.4);
    for (std::int64_t tick = 2; tick <= 78; ++tick) {
        (void)ability_before_movement(state, rules, tick, {}, {}, player, true, false, {}, 1e9,
                                      5.4);
    }
    AbilityInput slide;
    slide.alternatePressed = true;
    auto step = ability_before_movement(state, rules, 79, slide, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK_FALSE(state.slideAt >= 0);
    CHECK_FALSE(step.forceSlide);

    player.velocity = {3, 0, 0};
    step = ability_before_movement(state, rules, 80, slide, {}, player, true, false, {}, 1e9, 5.4);
    REQUIRE(state.slideAt == 80);
    CHECK(step.forceSlide);
    CHECK(step.forceCrouch);
    CHECK(step.blockJump);
    CHECK(std::hypot(player.velocity.x, player.velocity.z) == doctest::Approx(12));
}

TEST_CASE("Neon firing puts High Gear away and blocks firing during the holster")
{
    const auto rules = loaded_rules();
    AbilityState state;
    state.agent = AgentId::neon;
    state.enabled = true;
    PlayerState player;
    player.grounded = true;
    AbilityInput press;
    press.ePressed = true;
    (void)ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9, 5.4);
    for (std::int64_t tick = 2; tick <= 78; ++tick) {
        (void)ability_before_movement(state, rules, tick, {}, {}, player, true, false, {}, 1e9,
                                      5.4);
    }
    CHECK(state.highGear);
    AbilityInput fire;
    fire.fireHeld = true;
    auto step = ability_before_movement(state, rules, 79, fire, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK_FALSE(state.highGear);
    CHECK(step.blockFire);
    CHECK(state.highGearOff == 79 + 26);
    step = ability_before_movement(state, rules, 105, {}, {}, player, true, false, {}, 1e9, 5.4);
    CHECK(state.highGearOff == -1);
    CHECK_FALSE(step.blockFire);
}

TEST_CASE("Chamber ability keys request the temporary weapons")
{
    const auto rules = loaded_rules();
    AbilityState state;
    state.agent = AgentId::chamber;
    state.enabled = true;
    PlayerState player;
    player.grounded = true;
    AbilityInput press;
    press.qPressed = true;
    auto step = ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK(step.weapon == AbilityWeaponRequest::chamberHeadhunter);
    press = {};
    press.xPressed = true;
    step = ability_before_movement(state, rules, 2, press, {}, player, true, false, {}, 1e9, 5.4);
    CHECK(step.weapon == AbilityWeaponRequest::chamberTourdeForce);
}

TEST_CASE("Disabled ability state is a no-op")
{
    const auto rules = loaded_rules();
    AbilityState state;
    state.agent = AgentId::jett;
    state.enabled = false;
    PlayerState player;
    player.grounded = true;
    player.velocity = {1, 0, 0};
    AbilityInput press;
    press.ePressed = true;
    press.qPressed = true;
    press.xPressed = true;
    auto step = ability_before_movement(state, rules, 1, press, {}, player, true, false, {}, 1e9,
                                        5.4);
    CHECK(step.events.empty());
    CHECK(step.weapon == AbilityWeaponRequest::none);
    CHECK(state.tailwindPhase == 0);
    CHECK(state.updraftAt == -1);
    CHECK(player.velocity.x == doctest::Approx(1));
}

TEST_CASE("A weapon key cancel keeps its ability end event for the next tick")
{
    DrillFile file;
    file.doc.rules.duration = 2;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "hold";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.id = "floor";
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.color = "#888888";
    floor.collidable = true;
    floor.bulletCollidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.agent = AgentId::chamber});
    DrillInput equip;
    equip.ability2 = true;
    round.step(equip);
    CHECK(round.weapon().id == "headhunter");

    round.cancel_ability_weapon();
    DrillInput next;
    round.step(next);
    bool ended = false;
    for (const auto& event : round.ability_events()) {
        if (event.type == AbilityEventType::end && event.slot == AbilitySlot::q
            && event.reason == "weapon") {
            ended = true;
        }
    }
    CHECK(ended);
}

TEST_CASE("Agent kits follow upstream melee gating")
{
    const test::DrillResources resources;
    const auto enabled = [&](std::string weapon, bool movable, AgentId agent, bool optIn) {
        DrillFile file;
        file.doc.rules.duration = 1;
        file.doc.rules.weapon = std::move(weapon);
        file.doc.rules.fireMode = "hold";
        file.doc.rules.scoring = "clicking";
        file.doc.rules.playerMovable = movable;
        if (optIn) {
            file.doc.rules.extras[std::string(agent_name(agent))] = nlohmann::json::object();
        }
        const auto world = test::drill_world(
            file.doc, resources.movement.capsule().walkableNormal);
        const DrillRound round(file, test::rules, resources.bodies, resources.movement,
                               resources.weapons, world.collision, world.projectiles,
                               {.agent = agent});
        return round.ability_state().enabled;
    };

    // A movable melee round does not enable Jett or Neon unless the scene opts in.
    CHECK_FALSE(enabled("melee", true, AgentId::jett, false));
    CHECK(enabled("melee", true, AgentId::jett, true));
    CHECK_FALSE(enabled("melee", true, AgentId::neon, false));
    CHECK(enabled("melee", true, AgentId::neon, true));
    CHECK_FALSE(enabled("melee", true, AgentId::chamber, false));
    CHECK_FALSE(enabled("melee", true, AgentId::chamber, true));

    // Jett and Neon stay off in static drills unless the scene opts in.
    CHECK_FALSE(enabled("vandal", false, AgentId::jett, false));
    CHECK(enabled("vandal", false, AgentId::jett, true));
    CHECK(enabled("vandal", true, AgentId::jett, false));

    // Chamber only needs a non-melee weapon, movable round or not.
    CHECK(enabled("vandal", false, AgentId::chamber, false));
}

TEST_CASE("A fall respawn clears the movement jump and land state")
{
    const test::DrillResources resources;
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path = std::filesystem::path(AV_TEST_SCRATCH)
        / ("ability-respawn-" + std::to_string(suffix) + ".json");

    const auto box = [](double x0, double y0, double z0, double x1, double y1, double z1) {
        const std::array<std::array<double, 3>, 8> vertices{{
            {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0},
            {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}};
        const std::array<int, 36> indices{
            0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 4, 7, 0, 7, 3,
            1, 2, 6, 1, 6, 5, 0, 1, 5, 0, 5, 4, 3, 7, 6, 3, 6, 2};
        nlohmann::json prim;
        prim["pos"] = nlohmann::json::array();
        for (const auto& vertex : vertices) {
            for (double value : vertex) {
                prim["pos"].push_back(value);
            }
        }
        prim["idx"] = indices;
        prim["tris"] = 12;
        return prim;
    };

    nlohmann::json map;
    map["space"] = "studio-m";
    map["prims"] = nlohmann::json::array(
        {box(0, -1, -2, 2, 3, 2), box(-20, -1, -20, 20, 0, 20)});
    const nlohmann::json identity = nlohmann::json::array(
        {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0});
    map["sets"]["kill"] = {{"prim", nlohmann::json::array({0})}, {"m", identity},
                           {"count", 1}, {"tris", 12}};
    map["sets"]["pawn"] = {{"prim", nlohmann::json::array({1})}, {"m", identity},
                           {"count", 1}, {"tris", 12}};
    map["walkSets"] = nlohmann::json::array({"pawn"});
    map["killSets"] = nlohmann::json::array({"kill"});
    {
        std::ofstream out(path);
        out << map.dump();
    }
    const CollisionWorld collision = CollisionWorld::load(path);
    const ProjectileWorld projectiles;

    DrillFile file;
    file.doc.rules.duration = 6;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.fireMode = "hold";
    file.doc.rules.scoring = "clicking";
    file.doc.rules.playerMovable = true;
    file.doc.playerSpawn.position = {10, 0, 0};
    file.doc.playerSpawn.yaw = std::numbers::pi / 2;
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, collision, projectiles);

    bool crossed = false;
    bool respawned = false;
    while (!respawned && round.tick() < 600) {
        DrillInput input;
        input.movement.forward = 1;
        input.movement.view = {std::numbers::pi / 2, 0};
        input.movement.jump = round.tick() == 0;
        round.step(input);
        const double x = round.player().position.x;
        crossed = crossed || x < 5;
        respawned = crossed && x > 9.5;
    }
    std::filesystem::remove(path);

    REQUIRE(respawned);
    CHECK(round.player().position.x == doctest::Approx(10));
    CHECK_FALSE(round.player().grounded);
    CHECK(round.player().stationaryTicks == 0);
    CHECK(round.player().jumpStartY == doctest::Approx(0));
    CHECK(round.player().jumpHighY == doctest::Approx(0));
    CHECK(round.player().landSlowElapsed == doctest::Approx(0));
    CHECK(round.player().landSlowIntensity == doctest::Approx(0));
}

TEST_CASE("Duel bot ability buttons expose press edges")
{
    const auto previous = abilityButtonQ;
    const auto now = abilityButtonQ | abilityButtonE | static_cast<std::uint32_t>(MoveButton::jump);
    const auto input = ability_input_from_buttons(now, previous);
    CHECK_FALSE(input.qPressed);
    CHECK(input.ePressed);
    CHECK(input.glideHeld);
    CHECK_FALSE(input.xPressed);
}
