#include <doctest/doctest.h>

#include "av/sim/movement.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>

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
