#include <doctest/doctest.h>

#include "av/sim/movement.hpp"
#include "av/sim/weapons.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <stdexcept>

namespace {

using namespace av::sim;
namespace fs = std::filesystem;

const auto upstreamRules = fs::path(AV_TEST_SOURCE) / "data/rulesets/upstream.json";

CollisionWorld flat_world()
{
    const glm::vec3 a{-10, 0, -10};
    const glm::vec3 b{-10, 0, 10};
    const glm::vec3 c{10, 0, 10};
    const glm::vec3 d{10, 0, -10};
    const std::array<Triangle, 2> floor{{{a, b, c}, {a, c, d}}};
    return CollisionWorld(floor);
}

double ground_speed(const PlayerState& player)
{
    return std::hypot(player.velocity.x, player.velocity.z);
}

PlayerState run_from_rest(const MovementRules& rules, int ticks, const CollisionWorld& world)
{
    PlayerState player;
    MovementInput input;
    input.forward = 1;
    const MovementModifiers modifiers{rules.weapon_run_speed("vandal")};
    for (int tick = 0; tick < ticks; ++tick) {
        rules.step(player, input, world, modifiers);
    }
    return player;
}

MovementRules provisional_calibration()
{
    auto doc = MovementRules::load(upstreamRules).document();
    doc["base"]["accel"] = 40.0;
    doc["base"]["braking"] = 25.0;
    doc["minFrictionWhileMoving"] = false;
    return MovementRules::from_json(doc);
}

}

TEST_CASE("Fixed ticks carry fractional time and cap backlogs")
{
    TickAccumulator timer;
    CHECK(timer.advance(0.25 * tick_seconds) == 0);
    CHECK(timer.alpha() == 0.25);
    CHECK(timer.advance(2.5 * tick_seconds) == 2);
    CHECK(timer.alpha() == 0.75);
    CHECK(timer.advance(100 * tick_seconds) == 8);
    CHECK(timer.alpha() == 0.75);
    timer.reset();
    CHECK(timer.alpha() == 0);
}

TEST_CASE("Player clips against humanoid blockers")
{
    const auto rules = MovementRules::load(upstreamRules);
    const auto world = flat_world();
    const std::array blockers{MovementBlocker{{0, 0, -1}, 1}};
    MovementModifiers modifiers{rules.weapon_run_speed("vandal")};
    modifiers.blockers = blockers;
    MovementInput input;
    input.forward = 1;
    PlayerState player;
    for (int i = 0; i < 128; ++i) rules.step(player, input, world, modifiers);
    CHECK(player.position.z >= doctest::Approx(-.38).epsilon(.001));
    CHECK(std::abs(player.velocity.z) < .001);
    PlayerState above;
    above.position.y = 3;
    above.position.z = -.3;
    above.grounded = false;
    for (int i = 0; i < 16; ++i) rules.step(above, input, world, modifiers);
    CHECK(above.position.z < -.38);
}

TEST_CASE("Packed player input uses the movement step and camera interpolation")
{
    const auto rules = MovementRules::load(upstreamRules);
    const auto world = flat_world();
    const MovementModifiers modifiers{rules.weapon_run_speed("vandal")};
    PlayerState player;
    PlayerInput input;
    input.moveAxes[0] = 127;
    input.yaw = 16384;
    input.buttons = static_cast<std::uint32_t>(MoveButton::walk);
    for (int i = 0; i < 100; ++i) {
        rules.step(player, input, world, modifiers);
    }
    CHECK(player.position.x < 0);
    CHECK(std::abs(player.position.z) < 1e-12);
    CHECK(player.velocity.x == doctest::Approx(-5.4 * 0.6));
    CHECK(player.grounded);

    const auto previous = player;
    input.buttons = static_cast<std::uint32_t>(MoveButton::jump);
    rules.step(player, input, world, modifiers);
    CHECK_FALSE(player.grounded);
    CHECK(player.position.y > previous.position.y);
    CHECK(player.view.yaw == std::numbers::pi / 2);
    const auto pose = rules.interpolate(previous, player, 0.5);
    CHECK(pose.feet.y == doctest::Approx((previous.position.y + player.position.y) / 2));
    CHECK(pose.eye.y - pose.feet.y == doctest::Approx(1.75));
}

TEST_CASE("Releasing WASD follows the pinned run stopping curve")
{
    const auto rules = MovementRules::load(upstreamRules);
    const auto world = flat_world();
    // Pinned upstream knife curve, sampled after each released 128 Hz tick.
    // Vandal scales speed and braking by 0.8, so both stop on tick 19 (148.4375 ms).
    // These are simulation results, not measured Valorant calibration.
    constexpr std::array knifeCurve{
        6.26513671875, 5.798266410827637, 5.34872136823833,
        4.915858661213861, 4.4990592187078775, 4.09772694301364,
        3.7112878572377435, 3.3391892844105615, 2.9808990570593883,
        2.635904756113825, 2.3037129780549135, 1.983848629259907,
        1.675854246533465, 1.371166746533465, 1.066479246533465,
        0.7617917465334649, 0.45710424653346493, 0.15241674653346493, 0.0};
    for (const auto weapon : {"vandal", "melee"}) {
        const double runSpeed = weapon == std::string_view("vandal") ? 5.4 : 6.75;
        REQUIRE(rules.weapon_run_speed(weapon) == runSpeed);
        const MovementModifiers modifiers{runSpeed};
        for (const auto axes : {std::array<std::int8_t, 2>{127, 0},
                                std::array<std::int8_t, 2>{-127, 0},
                                std::array<std::int8_t, 2>{0, 127},
                                std::array<std::int8_t, 2>{0, -127}}) {
            for (const bool packed : {false, true}) {
                INFO(weapon, " forward=", int(axes[0]), " strafe=", int(axes[1]),
                     " packed=", packed);
                PlayerState player;
                const auto step = [&](std::array<std::int8_t, 2> move) {
                    if (packed) {
                        PlayerInput input;
                        input.moveAxes = move;
                        rules.step(player, input, world, modifiers);
                    } else {
                        MovementInput input;
                        input.forward = move[0] / 127.0;
                        input.strafe = move[1] / 127.0;
                        rules.step(player, input, world, modifiers);
                    }
                };
                for (int tick = 0; tick < 100; ++tick) {
                    step(axes);
                }
                REQUIRE(std::hypot(player.velocity.x, player.velocity.z)
                        == doctest::Approx(runSpeed));
                const auto direction = player.velocity / runSpeed;
                for (std::size_t tick = 0; tick < knifeCurve.size(); ++tick) {
                    INFO("release tick=", tick + 1);
                    const auto previous = player;
                    step({0, 0});
                    const double expected = knifeCurve[tick] * (runSpeed / 6.75);
                    CHECK(player.velocity.x == doctest::Approx(direction.x * expected).epsilon(1e-12));
                    CHECK(player.velocity.z == doctest::Approx(direction.z * expected).epsilon(1e-12));
                    CHECK(player.grounded);
                    CHECK(player.stationaryTicks == (expected == 0 ? 1 : 0));
                    CHECK(player.position.x - previous.position.x
                          == doctest::Approx(player.velocity.x * tick_seconds).epsilon(1e-12));
                    CHECK(player.position.z - previous.position.z
                          == doctest::Approx(player.velocity.z * tick_seconds).epsilon(1e-12));
                }
                CHECK(knifeCurve.size() * tick_seconds * 1000 == 148.4375);
                const auto stopped = player.position;
                step({0, 0});
                CHECK(player.position == stopped);
                CHECK(player.stationaryTicks == 2);
            }
        }
    }
}

TEST_CASE("Custom calibration reaches the Vandal run speed on the calibrated ramp")
{
    const auto upstream = MovementRules::load(upstreamRules);
    const auto rules = provisional_calibration();
    for (const auto weapon : {"melee", "bladestorm", "classic", "spectre", "stinger", "frenzy",
                              "ghost", "bandit", "vandal", "phantom", "bulldog", "headhunter",
                              "sheriff", "guardian", "warden", "marshal", "outlaw", "shorty",
                              "tourdeforce", "operator", "ares", "odin", "bucky", "judge"}) {
        CHECK(rules.weapon_run_speed(weapon) == upstream.weapon_run_speed(weapon));
    }
    const double vandal = rules.weapon_run_speed("vandal");
    CHECK(tick_rate == 128);
    CHECK(vandal == 5.4);

    const auto world = flat_world();
    const MovementModifiers modifiers{vandal};
    PlayerState player;
    MovementInput input;
    input.forward = 1;
    int ninety = 0;
    for (int tick = 1; tick <= 42; ++tick) {
        rules.step(player, input, world, modifiers);
        if (ninety == 0 && ground_speed(player) >= 0.9 * vandal) {
            ninety = tick;
        }
        CHECK(ground_speed(player) < vandal);
    }
    CHECK(ninety == 34);
    rules.step(player, input, world, modifiers);
    CHECK(ground_speed(player) == doctest::Approx(vandal).epsilon(1e-12));
    CHECK(43 * tick_seconds * 1000 == doctest::Approx(335.9375).epsilon(1e-12));
    for (int tick = 0; tick < 100; ++tick) {
        rules.step(player, input, world, modifiers);
    }
    CHECK(ground_speed(player) == doctest::Approx(vandal).epsilon(1e-12));

    PlayerState walker;
    MovementInput walk;
    walk.forward = 1;
    walk.walk = true;
    for (int tick = 0; tick < 200; ++tick) {
        rules.step(walker, walk, world, modifiers);
    }
    CHECK(ground_speed(walker) == doctest::Approx(0.6 * vandal).epsilon(1e-12));

    PlayerState croucher;
    MovementInput crouch;
    crouch.forward = 1;
    crouch.crouch = true;
    for (int tick = 0; tick < 200; ++tick) {
        rules.step(croucher, crouch, world, modifiers);
    }
    CHECK(ground_speed(croucher) == doctest::Approx(0.35 * vandal).epsilon(1e-12));
}

TEST_CASE("Phantom movement error clears after release and a brief counter-strafe")
{
    const auto movement = MovementRules::load(upstreamRules);
    const auto weapons = WeaponRules::load(upstreamRules.parent_path() / "upstream-weapons.json", upstreamRules);
    const auto& phantom = weapons.weapon("phantom");
    const auto world = flat_world();
    const MovementModifiers modifiers{movement.weapon_run_speed("phantom")};
    for (const int reverse_ticks : {0, 3}) {
        PlayerState player;
        auto gun = equip_weapon(phantom);
        ShotRandom random(1);
        auto advance = [&](double forward) {
            MovementInput move;
            move.forward = forward;
            movement.step(player, move, world, modifiers);
            (void)step_weapon(gun, phantom, {}, player, {}, random);
        };
        for (int i = 0; i < 60; ++i) advance(1);
        REQUIRE(gun.movementError > 0.);
        int recovery = 0;
        while (gun.movementError > .00001 && recovery < 128) {
            advance(recovery < reverse_ticks ? -1 : 0);
            ++recovery;
        }
        CAPTURE(reverse_ticks);
        CAPTURE(recovery);
        // Both inputs recover on the same simulation tick with the upstream rules.
        REQUIRE(recovery == 15);
        WeaponInput fire;
        fire.fire = true;
        const auto shot = step_weapon(gun, phantom, fire, player, {}, random);
        REQUIRE(shot);
        CHECK(shot->spreadDegrees == doctest::Approx(.2));
    }
}

TEST_CASE("Custom calibration passive release and counter-strafe stop on the calibrated ticks")
{
    const auto rules = provisional_calibration();
    const auto world = flat_world();
    const double vandal = rules.weapon_run_speed("vandal");
    const MovementModifiers modifiers{vandal};
    const auto full_speed = [&] {
        PlayerState player = run_from_rest(rules, 60, world);
        REQUIRE(ground_speed(player) == doctest::Approx(vandal).epsilon(1e-12));
        return player;
    };

    PlayerState passive = full_speed();
    const MovementInput idle;
    int passive_ticks = 0;
    while (ground_speed(passive) > 0 && passive_ticks < 100) {
        rules.step(passive, idle, world, modifiers);
        ++passive_ticks;
    }
    CHECK(passive_ticks == 21);
    CHECK(passive_ticks * tick_seconds * 1000 == doctest::Approx(164.0625).epsilon(1e-12));
    CHECK(ground_speed(passive) == 0);

    PlayerState counter = full_speed();
    REQUIRE(counter.velocity.z < 0);
    MovementInput reverse;
    reverse.forward = -1;
    int counter_ticks = 0;
    while (counter.velocity.z < 0 && counter_ticks < 100) {
        rules.step(counter, reverse, world, modifiers);
        ++counter_ticks;
    }
    CHECK(counter_ticks == 16);
    CHECK(counter_ticks * tick_seconds * 1000 == doctest::Approx(125.0).epsilon(1e-12));
    CHECK(counter.velocity.z > 0);
    CHECK((passive_ticks - counter_ticks) * tick_seconds * 1000
          == doctest::Approx(39.0625).epsilon(1e-12));
}

TEST_CASE("Custom calibration edge peek reaches 3 m/s inside the first 150 ms")
{
    const auto rules = provisional_calibration();
    const auto world = flat_world();
    const double vandal = rules.weapon_run_speed("vandal");
    const MovementModifiers modifiers{vandal};
    PlayerState player;
    MovementInput input;
    input.forward = 1;
    double distance = 0;
    for (int tick = 1; tick <= 19; ++tick) {
        rules.step(player, input, world, modifiers);
        distance += ground_speed(player) * tick_seconds;
        if (tick == 15) {
            CHECK(ground_speed(player) == doctest::Approx(2.9164).epsilon(1e-3));
        }
        if (tick == 16) {
            CHECK(ground_speed(player) > 3.0);
        }
        CHECK(ground_speed(player) < vandal);
    }
    CHECK(distance == doctest::Approx(0.3001).epsilon(1e-3));
    for (int tick = 19; tick < 43; ++tick) {
        rules.step(player, input, world, modifiers);
        distance += ground_speed(player) * tick_seconds;
    }
    CHECK(ground_speed(player) == doctest::Approx(vandal).epsilon(1e-12));
    CHECK(distance == doctest::Approx(1.1660).epsilon(1e-3));
}

TEST_CASE("Custom calibration min friction switch keeps the upstream floor by default")
{
    const auto valorant = provisional_calibration();
    const auto world = flat_world();
    const fs::path dir = AV_TEST_SCRATCH;
    fs::create_directories(dir);
    const auto patch = dir / "valorant-default-friction-floor.json";
    std::ofstream(patch) << R"({"base":{"accel":40.0,"braking":25.0}})";
    const auto defaultFloor = MovementRules::load(upstreamRules, patch);

    const auto early = [&](const MovementRules& rules) {
        return run_from_rest(rules, 2, world);
    };
    CHECK(ground_speed(early(defaultFloor)) == doctest::Approx(0.44375).epsilon(1e-6));
    CHECK(ground_speed(early(valorant)) == doctest::Approx(0.490723).epsilon(1e-6));
    CHECK(ground_speed(early(defaultFloor)) < ground_speed(early(valorant)));

    int default_ticks = 0;
    PlayerState default_player;
    MovementInput input;
    input.forward = 1;
    const double vandal = defaultFloor.weapon_run_speed("vandal");
    const MovementModifiers modifiers{vandal};
    while (ground_speed(default_player) < vandal && default_ticks < 100) {
        defaultFloor.step(default_player, input, world, modifiers);
        ++default_ticks;
    }
    CHECK(default_ticks == 44);
}

TEST_CASE("Replaying the same packed inputs gives bit-identical player state")
{
    const auto rules = MovementRules::load(upstreamRules);
    const auto world = flat_world();
    const MovementModifiers modifiers{rules.weapon_run_speed("phantom")};
    const auto run = [&] {
        PlayerState player;
        for (int tick = 0; tick < 400; ++tick) {
            PlayerInput input;
            input.tick = static_cast<std::uint64_t>(tick);
            input.moveAxes = {static_cast<std::int8_t>(tick % 90 < 60 ? 127 : -50),
                              static_cast<std::int8_t>((tick / 7) % 2 ? 127 : -127)};
            input.yaw = static_cast<std::uint16_t>(tick * 97);
            input.pitch = static_cast<std::int16_t>((tick % 50) * 31 - 700);
            std::uint32_t buttons = 0;
            buttons |= tick % 130 == 20 ? static_cast<std::uint32_t>(MoveButton::jump) : 0;
            buttons |= tick % 200 > 150 ? static_cast<std::uint32_t>(MoveButton::crouch) : 0;
            input.buttons = buttons;
            rules.step(player, input, world, modifiers);
        }
        return player;
    };
    const auto first = run();
    const auto second = run();
    const auto same = [](double a, double b) { return std::memcmp(&a, &b, sizeof a) == 0; };
    CHECK(same(first.position.x, second.position.x));
    CHECK(same(first.position.y, second.position.y));
    CHECK(same(first.position.z, second.position.z));
    CHECK(same(first.velocity.x, second.velocity.x));
    CHECK(same(first.velocity.y, second.velocity.y));
    CHECK(same(first.velocity.z, second.velocity.z));
    CHECK(same(first.crouchAmount, second.crouchAmount));
    CHECK(first.grounded == second.grounded);
    CHECK(first.stationaryTicks == second.stationaryTicks);
    CHECK(std::isfinite(first.position.x));
}

TEST_CASE("The simulation sources avoid std::lerp and fused multiply add calls")
{
    std::size_t files = 0;
    for (const auto& entry : fs::recursive_directory_iterator(fs::path(AV_TEST_SOURCE) / "engine/sim")) {
        const auto extension = entry.path().extension();
        if (extension != ".cpp" && extension != ".hpp") {
            continue;
        }
        std::ifstream file(entry.path(), std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(file)), {});
        INFO(entry.path().string());
        CHECK(text.find("std::lerp") == std::string::npos);
        CHECK(text.find("std::fma") == std::string::npos);
        CHECK(text.find("fmaf(") == std::string::npos);
        ++files;
    }
    CHECK(files > 0);
}

TEST_CASE("Movement overrides inherit omitted nested keys and weapon speeds")
{
    const fs::path dir = AV_TEST_SCRATCH;
    fs::create_directories(dir);
    const auto patch = dir / "movement-override.json";
    std::ofstream(patch) << R"({"eye":{"stand":1.9},"weaponRunSpeeds":{"vandal":4.8}})";
    const auto rules = MovementRules::load(upstreamRules, patch);
    CHECK(rules.weapon_run_speed("vandal") == 4.8);
    CHECK(rules.weapon_run_speed("classic") == 5.7375);
    PlayerState player;
    CHECK(rules.interpolate(player, player, 1).eye.y == 1.9);
    player.crouchAmount = 1;
    CHECK(rules.interpolate(player, player, 1).eye.y == doctest::Approx(1.35));
}

TEST_CASE("Named movement rulesets match upstream movement")
{
    const auto rulesets = fs::path(AV_TEST_SOURCE) / "data/rulesets";
    const auto valorant = MovementRules::load_ruleset(rulesets, "valorant");
    const auto upstream = MovementRules::load_ruleset(rulesets, "upstream");
    CHECK(valorant.min_friction_while_moving());
    CHECK(upstream.min_friction_while_moving());
    CHECK(valorant.document().at("base").at("accel").get<double>() == 36.75);
    CHECK(upstream.document().at("base").at("accel").get<double>() == 36.75);
    CHECK(valorant.document().at("base") == upstream.document().at("base"));

    const auto world = flat_world();
    const auto valorantRamp = run_from_rest(valorant, 16, world);
    const auto upstreamRamp = run_from_rest(upstream, 16, world);
    CHECK(ground_speed(valorantRamp) == doctest::Approx(ground_speed(upstreamRamp)));
    CHECK_THROWS_AS(static_cast<void>(MovementRules::load_ruleset(rulesets, "bogus")),
                    std::invalid_argument);
}

TEST_CASE("A hit slows a running player and wears off")
{
    // player-hit-slow-v1: numbers from the web movement code (BiMsX6Xn.js LM and A5).
    const auto rules = MovementRules::load(upstreamRules);
    const auto world = flat_world();
    const MovementModifiers modifiers{rules.weapon_run_speed("vandal")};
    MovementInput input;
    input.forward = 1;
    auto player = run_from_rest(rules, 100, world);
    const double run = ground_speed(player);
    rules.hit_slow(player, 0, 1);
    CHECK(rules.hit_slow_scale(player) == doctest::Approx(0.275));
    double lowest = run;
    for (int tick = 0; tick < 120; ++tick) {
        rules.step(player, input, world, modifiers);
        lowest = std::min(lowest, ground_speed(player));
    }
    CHECK(lowest / run > 0.64);
    CHECK(lowest / run < 0.68);
    CHECK(ground_speed(player) == doctest::Approx(run));
    CHECK(player.hitSlowType == -1);

    // A weaker hit does not replace a stronger slow; a stronger one restarts it.
    rules.hit_slow(player, 0, 1);
    rules.step(player, input, world, modifiers);
    rules.hit_slow(player, 2, 1);
    CHECK(player.hitSlowType == 0);
    rules.hit_slow(player, 0, 1);
    CHECK(player.hitSlowTime == 0);

    // The timer waits while the player is in the air.
    input.jump = true;
    rules.step(player, input, world, modifiers);
    CHECK_FALSE(player.grounded);
    CHECK(player.hitSlowTime == 0);
    CHECK(player.hitSlowAirDrag);
}
