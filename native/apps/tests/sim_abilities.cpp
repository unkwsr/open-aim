#include "av/core/json.hpp"
#include "av/sim/abilities.hpp"
#include "av/sim/drill_round.hpp"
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

TEST_CASE("An older ruleset without Hush still loads, with Hush not available")
{
    auto ruleset = av::read_json(std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream.json");
    CHECK(AbilityRules::load(ruleset).hush.available);
    ruleset.at("abilities").erase("hush");
    const auto rules = AbilityRules::load(ruleset);
    CHECK_FALSE(rules.hush.available);
    CHECK(rules.jett.tailwind.dashStateTicks > 0);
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

TEST_CASE("Hush: ids, rules and Displacement recharge")
{
    CHECK(agent_from_string("hush") == AgentId::hush);
    CHECK(agent_name(AgentId::hush) == "hush");
    CHECK(agent_from_string("paprika") == AgentId::none);

    const auto rules = loaded_rules();
    CHECK(rules.hush.flowTraceDistance == doctest::Approx(15));
    CHECK(rules.hush.flowSpeed == doctest::Approx(22.5));
    CHECK(rules.hush.flowWindupSeconds == doctest::Approx(0.7));
    CHECK(rules.hush.ultRadius == doctest::Approx(7));

    AbilityState state;
    state.agent = AgentId::hush;
    state.enabled = true;
    hush_refill(state);
    state.huDiceCharges[1] = 0;
    std::vector<AbilityEvent> events;
    ability_on_kill(state, rules, 1, events);
    CHECK(state.huDiceCharges[1] == 0);
    ability_on_kill(state, rules, 1, events);
    CHECK(state.huDiceCharges[1] == 1);
}

TEST_CASE("Flashbulb: the weaker of the two angles counts, and distance only from 15 m on")
{
    const auto rules = loaded_rules().hush;
    const auto seconds = [&](double yawDeg, double pitchDeg, double meters) {
        constexpr double rad = std::numbers::pi / 180;
        return flash_blind_hush(rules, {0, 0, 0}, yawDeg * rad, pitchDeg * rad, {0, 0, -meters});
    };
    CHECK(seconds(0, 0, 10) == doctest::Approx(1.5));
    CHECK(seconds(45, 0, 15) == doctest::Approx(1.5));
    CHECK(seconds(0, 0, 40) == doctest::Approx(0.75));
    CHECK(seconds(60, 0, 15) == doctest::Approx(0.55).epsilon(0.01));
    CHECK(seconds(60, 50, 15) == doctest::Approx(0.4155).epsilon(0.01)); // pitch alone, not both multiplied
    CHECK(seconds(180, 0, 15) == doctest::Approx(0.03));
    CHECK(seconds(180, 0, 40) == 0);
}

TEST_CASE("Reyna Devour, Dismiss, overheal and fire gate match reyna-kit.mjs")
{
    const auto rules = loaded_rules();
    CHECK(agent_from_string("reyna") == AgentId::reyna);
    CHECK(agent_name(AgentId::reyna) == "reyna");

    AbilityState state;
    state.agent = AgentId::reyna;
    state.enabled = true;
    state.reCharges = rules.reyna.devourCharges;
    double hp = 60.0;
    std::vector<AbilityEvent> events;

    // Kill spawns a soul orb 1 m above the bot for 3 s (384 ticks).
    reyna_on_kill(state, rules, 7, {0, 0, -10}, 1, events);
    REQUIRE(state.reOrbs.size() == 1);
    CHECK(state.reOrbs[0].position.y == doctest::Approx(1.0));
    CHECK(state.reOrbs[0].untilTick == 385);

    // Devour consumes charge & orb, heals over 3 s up to 150 HP (50 overheal).
    events.clear();
    step_reyna(state, rules, 2, true, false, {0, 1.6, 0}, nullptr, hp, events);
    CHECK(state.reCharges == 1);
    CHECK(state.reOrbs.empty());
    CHECK(state.reHealActive);
    for (std::int64_t t = 3; t <= 386; ++t) {
        step_reyna(state, rules, t, false, false, {0, 1.6, 0}, nullptr, hp, events);
    }
    CHECK_FALSE(state.reHealActive);
    CHECK(hp == doctest::Approx(150.0));
    CHECK(state.reOverheal == doctest::Approx(50.0));

    // Dismiss on second orb: speed 2.0, accel 2.25, protected, early release after 0.5 s (64 ticks).
    reyna_on_kill(state, rules, 8, {0, 0, -12}, 390, events);
    step_reyna(state, rules, 391, false, true, {0, 1.6, 0}, nullptr, hp, events);
    CHECK(reyna_protected(state, 391));
    CHECK(reyna_hands_busy(state, 391));
    const auto mod0 = reyna_movement(state, rules, 391);
    CHECK(mod0.speed == doctest::Approx(2.0));
    CHECK(mod0.acceleration == doctest::Approx(2.25));

    // Early release at 391 + 64 = 455: enters 0.6 s recovery (77 ticks -> 532), then reequip + 0.20041 s (26 ticks).
    step_reyna(state, rules, 455, false, true, {0, 1.6, 0}, nullptr, hp, events);
    CHECK_FALSE(reyna_protected(state, 455));
    CHECK(reyna_hands_busy(state, 455));
    for (std::int64_t t = 456; t <= 531; ++t) {
        step_reyna(state, rules, t, false, false, {0, 1.6, 0}, nullptr, hp, events);
        CHECK(reyna_fire_blocked(state, rules, t));
    }
    step_reyna(state, rules, 532, false, false, {0, 1.6, 0}, nullptr, hp, events);
    CHECK_FALSE(reyna_hands_busy(state, 532));
    CHECK(state.reEquipFastAt == 532);
    CHECK(reyna_fire_blocked(state, rules, 557));
    CHECK_FALSE(reyna_fire_blocked(state, rules, 558));
}

TEST_CASE("Iso Double Tap focus, shield absorb, orb spawn and pop match iso-kit.mjs")
{
    const auto rules = loaded_rules();
    CHECK(agent_from_string("iso") == AgentId::iso);
    CHECK(agent_name(AgentId::iso) == "iso");

    AbilityState state;
    state.agent = AgentId::iso;
    state.enabled = true;
    state.isoCharges = rules.iso.charges;
    std::vector<AbilityEvent> events;

    // Press E: consumes charge, 1 s cast busy (128 ticks), 12 s Focus (1536 ticks), shield up.
    step_iso(state, rules, 1, true, 100.0, events);
    CHECK(state.isoCharges == 0);
    CHECK(state.isoShield);
    CHECK(iso_focused(state, 1));
    CHECK(iso_hands_busy(state, 1));
    CHECK(iso_hands_busy(state, 128));
    CHECK_FALSE(iso_hands_busy(state, 129));

    // Shield absorbs one damage instance.
    CHECK(iso_absorb(state, 150, 40.0));
    CHECK_FALSE(state.isoShield);
    CHECK_FALSE(iso_absorb(state, 151, 40.0));

    // Kill during Focus spawns an orb; second kill recharges E.
    const std::array<IsoKillTarget, 1> kills1{{{10, {0, 0, -10}}}};
    (void)iso_after_tick(state, rules, 200, {}, kills1, {0, 1.6, 0}, nullptr, nullptr, events);
    REQUIRE(state.isoOrbs.size() == 1);
    const auto orbPos = state.isoOrbs[0].position;

    // Shot ray aimed at the orb pops it, refreshes shield & resets Focus to 12 s, and returns isoOrb tag.
    const Vec3 eye{0, 1.6, 0};
    const Vec3 dir{orbPos.x - eye.x, orbPos.y - eye.y, orbPos.z - eye.z};
    const std::array<IsoShotRay, 1> shots{{{eye, dir, false, false, {}}}};
    const auto orbOnly = iso_after_tick(state, rules, 250, shots, {}, eye, nullptr, nullptr, events);
    CHECK(orbOnly.size() == 1);
    CHECK(orbOnly[0] == 0);
    CHECK(state.isoOrbs.empty());
    CHECK(state.isoShield);
    CHECK(state.isoFocusUntil == 250 + 1536);

    // Second kill recharges E.
    const std::array<IsoKillTarget, 1> kills2{{{11, {2, 0, -10}}}};
    (void)iso_after_tick(state, rules, 300, {}, kills2, eye, nullptr, nullptr, events);
    CHECK(state.isoCharges == 1);
}

TEST_CASE("Smonk retains its identity without exposing another agent's abilities")
{
    AbilityState state;
    state.agent = agent_from_string("smonk");
    REQUIRE(state.agent == AgentId::smonk);
    CHECK(agent_name(state.agent) == "smonk");
    state.enabled = true;
    state.bladestormActive = true;
    const auto view = ability_view(state, loaded_rules(), 1);
    CHECK(view.agent == AgentId::smonk);
    CHECK_FALSE(view.enabled);
    CHECK_FALSE(view.bladestormActive);
}

TEST_CASE("Raze Blast Pack, Showstopper rocket curve and ult cancel match raze-kit.mjs")
{
    const auto rules = loaded_rules();
    CHECK(agent_from_string("raze") == AgentId::raze);
    CHECK(agent_name(AgentId::raze) == "raze");
    CHECK(raze_rocket_speed(rules.raze, 0.0) == doctest::Approx(5.0));
    CHECK(raze_rocket_speed(rules.raze, 0.9) == doctest::Approx(50.0));

    AbilityState state;
    state.agent = AgentId::raze;
    state.enabled = true;
    state.rzCharges = rules.raze.charges;
    PlayerState player;
    player.position = {0, 0, 0};
    player.view.pitch = -1.0; // Look down so the Blast Pack is below Raze's centre and launches upward.
    player.grounded = true;
    std::vector<AbilityEvent> events;

    // Press Q: throws satchel, hands busy for 0.7 s (~90 ticks), can detonate after 0.15 s (~19 ticks).
    step_raze(state, rules, 1, true, false, false, true, player, {0, 1.5, 0}, nullptr, nullptr, events);
    REQUIRE(state.rzSat.has_value());
    CHECK(state.rzCharges == 1);
    CHECK(raze_hands_busy(state, rules, 1));

    // Step forward 20 ticks, detonate Q -> launches player upward/backward and activates raze_mods.
    for (std::int64_t t = 2; t <= 20; ++t) {
        step_raze(state, rules, t, false, false, false, true, player, {0, 1.5, 0}, nullptr, nullptr, events);
    }
    step_raze(state, rules, 21, true, false, false, true, player, {0, 1.5, 0}, nullptr, nullptr, events);
    CHECK_FALSE(state.rzSat.has_value());
    CHECK_FALSE(player.grounded);
    CHECK(player.velocity.y > 0.0);
    CHECK(raze_mods(state, rules, 21).has_value());

    // After unequip + throttle (tick >= 1 + 90 + 19 = 110), equip X (Showstopper), wait 1.4 s (179 ticks), fire rocket.
    step_raze(state, rules, 115, false, true, false, false, player, {0, 1.5, 0}, nullptr, nullptr, events);
    CHECK(state.rzEquipAt == 115);
    CHECK(state.rzUntil == 115 + 1280);
    for (std::int64_t t = 116; t < 115 + 179; ++t) {
        step_raze(state, rules, t, false, false, false, false, player, {0, 1.5, 0}, nullptr, nullptr, events);
    }
    step_raze(state, rules, 115 + 179, false, false, true, false, player, {0, 1.5, 0}, nullptr, nullptr, events);
    REQUIRE(state.rzRocket.has_value());
    CHECK(state.rzUntil == -1);
    CHECK(state.rzFireAt == 115 + 179);
}

TEST_CASE("DrillRound Reyna kill spawns orb, Dismiss blocks fire and queues weapon switch")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};
    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::sphere;
    bot.body.headSize = 1.0;
    bot.health = 40;
    file.doc.actors.push_back(bot);
    SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "bot";
    spawner.kind = SpawnerKind::fixed;
    spawner.maxAlive = 1;
    spawner.position = {0, 1.5, -10};
    file.doc.spawners.push_back(spawner);

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.agent = AgentId::reyna});
    REQUIRE(round.ability_state().enabled);

    // Step until the bot spawns, then fire until it is killed.
    for (int i = 0; i < 10 && round.bots().empty(); ++i) {
        round.step(DrillInput{});
    }
    REQUIRE(round.bots().size() == 1);
    const Vec3 d = round.bots()[0].position - round.pose().eye;
    DrillInput fire;
    fire.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
    for (int i = 0; i < 64 && round.result().kills == 0; ++i) {
        fire.fire = (i % 2) == 0;
        round.step(fire);
    }
    CHECK(round.result().shots > 0);
    CHECK(round.result().hits > 0);
    REQUIRE(round.result().kills == 1);
    REQUIRE(round.abilities().reynaOrbCount == 1);

    // Press E (Dismiss), then queue a switch to classic while hands are busy.
    DrillInput dismiss;
    dismiss.ability3 = true;
    round.step(dismiss);
    CHECK(round.abilities().reynaDismissing);
    CHECK(round.abilities().fireBlocked);
    round.equip("classic", equip_weapon(resources.weapons.weapon("classic")), 0.75);
    CHECK(round.weapon().id == "vandal"); // Queued during Dismiss!

    // Step until Dismiss + 0.6 s recovery finishes -> classic equips automatically without draw lock.
    for (int i = 0; i < 300; ++i) {
        round.step(DrillInput{});
    }
    CHECK(round.weapon().id == "classic");
    CHECK_FALSE(round.abilities().fireBlocked);
}

TEST_CASE("DrillRound Iso Double Tap spawns orb, skips orb-only shot in hit rate")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};
    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::sphere;
    bot.body.headSize = 1.0;
    bot.health = 40;
    file.doc.actors.push_back(bot);
    SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "bot";
    spawner.kind = SpawnerKind::fixed;
    spawner.maxAlive = 1;
    spawner.position = {0, 1.5, -10};
    file.doc.spawners.push_back(spawner);

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.agent = AgentId::iso});
    REQUIRE(round.ability_state().enabled);

    for (int i = 0; i < 10 && round.bots().empty(); ++i) {
        round.step(DrillInput{});
    }
    REQUIRE(round.bots().size() == 1);

    // Activate E (Double Tap), wait 1 s cast (128 ticks), kill bot -> orb spawns.
    DrillInput act;
    act.ability3 = true;
    round.step(act);
    CHECK(round.abilities().isoShield);
    CHECK(round.abilities().fireBlocked);
    for (int i = 0; i < 130; ++i) {
        round.step(DrillInput{});
    }
    CHECK_FALSE(round.abilities().fireBlocked);

    const Vec3 d = round.bots()[0].position - round.pose().eye;
    DrillInput fire;
    fire.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
    for (int i = 0; i < 64 && round.result().kills == 0; ++i) {
        fire.fire = (i % 2) == 0;
        round.step(fire);
    }
    REQUIRE(round.result().kills == 1);
    REQUIRE(round.abilities().isoOrbCount == 1);

    // Wait for Vandal cadence (13 ticks), then shoot the orb (without hitting any bot).
    for (int i = 0; i < 14; ++i) {
        round.step(DrillInput{});
    }
    const auto shotsBefore = round.result().shots;
    const Vec3 od = round.abilities().isoOrbs[0].position - round.pose().eye;
    DrillInput shootOrb;
    shootOrb.movement.view = {std::atan2(-od.x, -od.z), std::atan2(od.y, std::hypot(od.x, od.z))};
    shootOrb.fire = true;
    round.step(shootOrb);
    CHECK(round.abilities().isoOrbCount == 0);
    CHECK(round.result().shots == shotsBefore);
}

TEST_CASE("DrillRound Raze Showstopper rocket kills bot with splash damage")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.playerMovable = true;
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};
    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::sphere;
    bot.body.headSize = 1.0;
    bot.health = 100;
    file.doc.actors.push_back(bot);
    SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "bot";
    spawner.kind = SpawnerKind::fixed;
    spawner.maxAlive = 1;
    spawner.position = {0, 0.5, -5};
    file.doc.spawners.push_back(spawner);

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.agent = AgentId::raze});
    REQUIRE(round.ability_state().enabled);

    for (int i = 0; i < 10 && round.bots().empty(); ++i) {
        round.step(DrillInput{});
    }
    REQUIRE(round.bots().size() == 1);

    // Equip X (Showstopper), wait 1.4 s (179 ticks), aim at floor near bot and fire.
    DrillInput ult;
    ult.ultimate = true;
    round.step(ult);
    for (int i = 0; i < 180; ++i) {
        round.step(DrillInput{});
    }
    const Vec3 d = round.bots()[0].position - round.pose().eye;
    DrillInput fire;
    fire.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y - 0.5, std::hypot(d.x, d.z))};
    fire.fire = true;
    round.step(fire);
    for (int i = 0; i < 120 && round.result().kills == 0; ++i) {
        round.step(DrillInput{});
    }
    CHECK_FALSE(round.ability_state().rzRocket.has_value());
    CHECK(round.result().kills == 1);
}

TEST_CASE("DrillRound Auto trades spawns bots on idle and after kill")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.extras["seed"] = 42;
    file.doc.rules.extras["p"] = "normal";
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};

    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::sphere;
    bot.body.headSize = 1.0;
    bot.health = 40;
    file.doc.actors.push_back(bot);

    file.doc.extras["dispatchers"] = nlohmann::json::array({
        {
            {"id", "d1"},
            {"auto", true},
            {"autoPts", {{{"x", 0.0}, {"y", 1.5}, {"z", -10.0}}}},
            {"interval", {0.0, 0.0}},
            {"spawnDelay", {0.0, 0.0}},
            {"maxAlive", 1},
            {"routes", {{{"templateId", "bot"}, {"at", {{"x", 0.0}, {"y", 1.5}, {"z", -10.0}}}}}}
        },
        {
            {"id", "d2"},
            {"auto", true},
            {"autoPts", {{{"x", 4.0}, {"y", 1.5}, {"z", -10.0}}}},
            {"interval", {0.0, 0.0}},
            {"spawnDelay", {0.0, 0.0}},
            {"maxAlive", 1},
            {"routes", {{{"templateId", "bot"}, {"at", {{"x", 4.0}, {"y", 1.5}, {"z", -10.0}}}}}}
        }
    });

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles);

    // At t=0, auto-trades should NOT spawn immediately (waits 0.6..1.2s).
    round.step(DrillInput{});
    CHECK(round.bots().empty());

    // Step up to 2.5 seconds -> initial group spawns.
    for (int i = 0; i < 320 && round.bots().empty(); ++i) {
        round.step(DrillInput{});
    }
    REQUIRE(!round.bots().empty());
    const auto firstId = round.bots()[0].id;

    // Kill the first spawned bot.
    const Vec3 d = round.bots()[0].position - round.pose().eye;
    DrillInput fire;
    fire.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
    for (int i = 0; i < 64 && round.result().kills == 0; ++i) {
        fire.fire = (i % 2) == 0;
        round.step(fire);
    }
    REQUIRE(round.result().kills == 1);

    // Step up to 4 seconds -> auto-trades spawns a trade bot.
    bool spawnedNew = false;
    for (int i = 0; i < 512; ++i) {
        round.step(DrillInput{});
        for (const auto& b : round.bots()) {
            if (b.id != firstId) spawnedNew = true;
        }
        if (spawnedNew) break;
    }
    CHECK(spawnedNew);
}

TEST_CASE("DrillRound Hold dot pauses timer and spawns until held, then turns green")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.extras["holdDot"] = {
        {"x", 0.0}, {"y", 1.5}, {"z", -10.0},
        {"deg", 2.0}, {"ready", 0.2}, {"wait", {0.0, 0.0}},
        {"green", "short"}
    };
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};

    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::sphere;
    bot.body.headSize = 1.0;
    bot.health = 40;
    file.doc.actors.push_back(bot);

    SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "bot";
    spawner.kind = SpawnerKind::fixed;
    spawner.maxAlive = 1;
    spawner.position = {0, 1.5, -10};
    file.doc.spawners.push_back(spawner);

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles);

    // Look away (yaw = 1.0) for 64 ticks -> timer stays at 0, dot is red, no bot spawns.
    DrillInput away;
    away.movement.view = {1.0, 0.0};
    for (int i = 0; i < 64; ++i) {
        round.step(away);
    }
    REQUIRE(round.hold_dot().has_value());
    CHECK(round.hold_dot()->wait);
    CHECK_FALSE(round.hold_dot()->go);
    CHECK(round.result().time == doctest::Approx(0.0));
    CHECK(round.bots().empty());

    // Look at the dot for 30 ticks (~0.23s > ready 0.2s) -> dot turns green, bot spawns, timer advances.
    const Vec3 d = Vec3{0.0, 1.5, -10.0} - round.pose().eye;
    DrillInput aim;
    aim.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
    for (int i = 0; i < 35; ++i) {
        round.step(aim);
    }
    CHECK_FALSE(round.hold_dot()->wait);
    CHECK(round.hold_dot()->go);
    CHECK(round.result().time > 0.0);
    CHECK_FALSE(round.bots().empty());

    // After 100 ticks (> 96 ticks), green "short" hides the dot.
    for (int i = 0; i < 100; ++i) {
        round.step(aim);
    }
    CHECK_FALSE(round.hold_dot()->visible);
}

// raze-ult-hud-native-v1: the state behind the COUNTER RAZE ULT prompts and its results.
TEST_CASE("DrillRound Counter Raze ult reports its hold, results and totals")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {60, 1, 60};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 12};

    // One 4 s run in front of the player: 1 s on the ground, then 3 m up until the end.
    auto rows = nlohmann::json::array();
    for (int i = 0; i <= 128; ++i) {
        for (const double v : {0.0, i < 32 ? 0.0 : 300.0, 0.0, 0.0, i < 32 ? 0.0 : 1.0}) rows.push_back(v);
    }
    const nlohmann::json at{{"x", 0.0}, {"y", 0.0}, {"z", 0.0}};
    file.doc.rules.extras["razeIntercept"] = {
        {"templateId", "raze"},
        {"runs", {{{"wall", "L1"}, {"style", "cancel"}, {"quality", "perfect"}, {"seconds", 4.0},
                   {"fireAt", 3.0}, {"see", 1.0}, {"f", rows},
                   {"events", {{{"t", 0.2}, {"kind", "razeSatchelThrow"}, {"position", at}},
                               {{"t", 0.4}, {"kind", "razeSatchelStick"}, {"position", at}},
                               {{"t", 1.0}, {"kind", "razeSatchelBoom"}, {"position", at}}}}}}}
    };
    SceneActor bot;
    bot.id = "raze";
    bot.body.shape = BodyShape::humanoid;
    bot.body.headSize = 1.0;
    bot.health = 10;
    file.doc.actors.push_back(bot);
    SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "raze";
    spawner.kind = SpawnerKind::fixed;
    spawner.maxAlive = 1;
    file.doc.spawners.push_back(spawner);

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles);
    using Hold = DrillRazeIntercept::Hold;
    const auto look = [&](Vec3 target) {
        const auto d = target - round.pose().eye;
        DrillInput input;
        input.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
        return input;
    };
    const auto away = [] {
        DrillInput input;
        input.movement.view = {1.0, 0.0};
        return input;
    };
    const Vec3 dot{0.0, 3.0, -23.2};
    const auto until = [&](auto next, auto done) {
        for (int i = 0; i < 128 * 12 && !(round.raze_intercept() && done(*round.raze_intercept())); ++i) round.step(next());
        REQUIRE(round.raze_intercept().has_value());
        REQUIRE(done(*round.raze_intercept()));
    };
    CHECK_FALSE(round.raze_intercept().has_value());

    // She waits until the crosshair is on the dot, and leaving it early sends her to another wall.
    for (int i = 0; i < 256; ++i) round.step(away());
    REQUIRE(round.raze_intercept().has_value());
    CHECK(round.raze_intercept()->hold == Hold::wait);
    CHECK(round.raze_intercept()->t == doctest::Approx(0.0));
    until([&] { return look(dot); }, [](const auto& s) { return s.hold == Hold::hold; });
    until(away, [](const auto& s) { return s.hold == Hold::left; });
    CHECK(round.raze_intercept()->attempt == 1);
    CHECK(round.raze_intercept()->tries == 0);

    // Killed in the air before her rocket: a win.
    const auto shoot = [&](double feet) {
        return [&, feet] {
            for (const auto& b : round.bots()) {
                if (!b.alive || b.position.y < feet) continue;
                auto input = look(b.position + b.offset + Vec3{0, 1.2, 0});
                input.fire = round.tick() % 32 < 2;
                return input;
            }
            return look(dot);
        };
    };
    until([&] { return look(dot); }, [](const auto& s) { return s.hold == Hold::free; });
    until(shoot(1.0), [](const auto& s) { return !s.result.empty(); });
    CHECK(round.raze_intercept()->result == "win");
    CHECK(round.raze_intercept()->winAir);
    CHECK(round.raze_intercept()->wins == 1);
    CHECK(round.raze_intercept()->tries == 1);
    CHECK(round.raze_intercept()->best == 1);

    // Killed on the ground while she waits: not a win, and the streak ends.
    until(away, [](const auto& s) { return s.attempt == 2; });
    CHECK(round.raze_intercept()->result.empty());
    until(shoot(-1.0), [](const auto& s) { return !s.result.empty(); });
    CHECK(round.raze_intercept()->result == "early-kill");
    CHECK(round.raze_intercept()->tries == 2);
    CHECK(round.raze_intercept()->streak == 0);
    CHECK(round.raze_intercept()->best == 1);

    // Never shot: her rocket goes off and she got through (or hit you).
    until(away, [](const auto& s) { return s.attempt == 3; });
    until([&] { return look(dot); }, [](const auto& s) { return !s.result.empty(); });
    CHECK(round.raze_intercept()->fired);
    const auto result = round.raze_intercept()->result;
    CHECK((result == "missed" || result == "hit"));
    CHECK(round.raze_intercept()->tries == 3);
    CHECK(round.raze_intercept()->wins == 1);
}

TEST_CASE("DrillRound Copycat Reyna Dismiss, Iso shield, and Raze rocket")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};

    // Replay bot at (0, 0, -10):
    // t=0..0.5s: code 8 (Reyna Dismiss -> intangible)
    // t=0.5..1.0s: code 10 (Iso Double Tap -> 1-hit shield)
    // t=0.6s: rz kind=5 (Raze rocket fired)
    ReplayBehavior replay;
    replay.hz = 2.0;
    replay.playback = "once";
    replay.frames = {
        0.0, 0.0, -10.0, 0.0, 0.0, 0.0,
        0.0, 0.0, -10.0, 0.0, 0.0, 0.0,
        0.0, 0.0, -10.0, 0.0, 0.0, 0.0,
        0.0, 0.0, -10.0, 0.0, 0.0, 0.0
    };
    replay.extras["moves"] = {
        8.0, 0.0, 0.0, 0.0,
        10.0, 0.0, 0.0, 0.0,
        0.0, 0.0, 0.0, 0.0,
        0.0, 0.0, 0.0, 0.0
    };
    replay.extras["rz"] = {
        0.6, 5.0, 0.0, 1.3, -10.0, 0.0, 0.0, 1.0
    };

    SceneActor bot;
    bot.id = "cc";
    bot.body.shape = BodyShape::humanoid;
    bot.health = 100;
    Behavior beh;
    beh.kind = BehaviorKind::replay;
    beh.data = replay;
    bot.behaviors.push_back(beh);
    file.doc.actors.push_back(bot);

    SceneSpawner spawner;
    spawner.id = "s1";
    spawner.actorTemplateId = "cc";
    spawner.kind = SpawnerKind::fixed;
    spawner.maxAlive = 1;
    spawner.position = {0, 0, -10};
    file.doc.spawners.push_back(spawner);

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles);

    for (int i = 0; i < 3 && round.bots().empty(); ++i) {
        round.step(DrillInput{});
    }
    REQUIRE(round.bots().size() == 1);
    CHECK(round.bots()[0].ccDismiss);
    CHECK_FALSE(round.bots()[0].isoShield);

    // Shooting while bot is in Dismiss (t < 0.5s) should miss/pass through.
    const Vec3 d = round.bots()[0].position + Vec3{0, 1.4, 0} - round.pose().eye;
    DrillInput fire;
    fire.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
    fire.fire = true;
    round.step(fire);
    CHECK(round.result().hits == 0);
    CHECK(round.bots()[0].health == doctest::Approx(100.0));

    // Step past t=0.5s (64 ticks) -> Dismiss ends, Iso shield turns on.
    for (int i = 0; i < 66; ++i) {
        round.step(DrillInput{});
    }
    CHECK_FALSE(round.bots()[0].ccDismiss);
    CHECK(round.bots()[0].isoShield);

    // First shot breaks Iso shield with 0 damage.
    round.step(fire);
    CHECK_FALSE(round.bots()[0].isoShield);
    CHECK(round.bots()[0].health == doctest::Approx(100.0));

    // Step until Raze rocket hits the player (damageTaken > 0).
    for (int i = 0; i < 128 && round.result().damageTaken == 0.0; ++i) {
        round.step(DrillInput{});
    }
    CHECK(round.result().damageTaken > 0.0);
}

TEST_CASE("DrillRound Special drills: playerAgent, safeSpawn, isoDuel shield/timeout, trackEnemyOutline")
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.extras["playerAgent"] = "reyna";
    file.doc.rules.extras["trackEnemyOutline"] = true;
    file.doc.rules.extras["isoDuel"] = {{"dropAt", 4.3}, {"timeout", 1.0}, {"botShield", true}};

    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};

    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::humanoid;
    bot.health = 100;
    file.doc.actors.push_back(bot);

    file.doc.extras["dispatchers"] = nlohmann::json::array({
        {
            {"id", "d1"},
            {"interval", {0.0, 0.0}},
            {"spawnDelay", {0.0, 0.0}},
            {"maxAlive", 1},
            {"safeSpawn", {
                {"min", 12.0},
                {"sight", false},
                {"spots", {
                    {{"x", 0.0}, {"y", 0.0}, {"z", -15.0}},
                    {{"x", 5.0}, {"y", 0.0}, {"z", -15.0}}
                }}
            }},
            {"routes", {{{"templateId", "bot"}, {"at", {{"x", 0.0}, {"y", 0.0}, {"z", -5.0}}}}}}
        }
    });

    test::DrillResources resources;
    test::DrillWorld world = test::drill_world(
        file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles);

    CHECK(round.ability_state().agent == AgentId::reyna);
    CHECK(round.track_enemy_outline());

    for (int i = 0; i < 3 && round.bots().empty(); ++i) {
        round.step(DrillInput{});
    }
    REQUIRE(round.bots().size() == 1);
    CHECK(round.bots()[0].position.z == doctest::Approx(-15.0)); // Moved by safeSpawn!
    CHECK(round.bots()[0].isoShield); // isoDuel botShield!

    // Step 1.1s (> timeout 1.0s) -> duel bot expires.
    for (int i = 0; i < 145 && round.bots()[0].alive; ++i) {
        round.step(DrillInput{});
    }
    CHECK_FALSE(round.bots()[0].alive);
}

// chamber-ads-swap-v1: ADS never carries across a Chamber gun swap (VALORANT drops the scope on any equip).
TEST_CASE("Chamber gun swaps drop ADS")
{
    DrillFile file;
    file.doc.rules.duration = 5;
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
    const auto idle = [&](int ticks) { for (int i = 0; i < ticks; ++i) round.step(DrillInput{}); };
    const auto aim = [&] { DrillInput in; in.zoom = 1; round.step(in); idle(5); };
    idle(200); // first draw
    aim();
    REQUIRE(round.weapon_state().zoomLevel == 1);

    // Vandal scoped -> Headhunter: comes out unscoped.
    DrillInput q; q.ability2 = true; round.step(q);
    REQUIRE(round.weapon().id == "headhunter");
    CHECK(round.weapon_state().zoomLevel == 0);
    idle(200);
    aim();
    CHECK(round.weapon_state().zoomLevel == 1);

    // Headhunter scoped -> Q again: the Vandal returns unscoped (it was scoped when it went away).
    round.step(q);
    REQUIRE(round.weapon().id == "vandal");
    CHECK(round.weapon_state().zoomLevel == 0);
    CHECK(round.weapon_state().adsAmount == doctest::Approx(0));

    // Headhunter scoped -> slot key of the held gun (cancel): unscoped too.
    idle(200);
    round.step(q);
    idle(200);
    aim();
    round.cancel_ability_weapon();
    round.step(DrillInput{});
    REQUIRE(round.weapon().id == "vandal");
    CHECK(round.weapon_state().zoomLevel == 0);
}

// tdf-zoom2-v1: Tour de Force has the game's two scope levels (Gun_Deadeye_X_Giantslayer ZoomLevelInfo 2.5x, 5x).
TEST_CASE("Tour de Force has a 2.5x and a 5x scope")
{
    DrillFile file;
    file.doc.rules.duration = 5;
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
    const auto idle = [&](int ticks) { for (int i = 0; i < ticks; ++i) round.step(DrillInput{}); };
    idle(200);
    DrillInput x; x.ultimate = true; round.step(x);
    REQUIRE(round.weapon().id == "tourdeforce");
    REQUIRE(round.weapon().levels.size() == 2);
    CHECK(round.weapon().levels[0].magnification == doctest::Approx(2.5));
    CHECK(round.weapon().levels[1].magnification == doctest::Approx(5));
    idle(200);
    DrillInput z1; z1.zoom = 1; round.step(z1); idle(40);
    CHECK(round.weapon_state().zoomLevel == 1);
    DrillInput z2; z2.zoom = 2; round.step(z2); idle(40);
    CHECK(round.weapon_state().zoomLevel == 2);
    CHECK(round.weapon_state().zoomMagnification == doctest::Approx(5));
}
