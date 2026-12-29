#include "../../engine/render/viewmodel/part_moves.hpp"

#include <doctest/doctest.h>

using av::vm::PartMoves;
using nlohmann::json;
using Ages = PartMoves::Ages;

namespace {

av::vm::Rig gun()
{
    av::vm::Rig rig;
    rig.names = {"Root", "A", "B"};
    rig.parents = {-1, 0, 0};
    rig.bind.resize(3);
    rig.bind[0].rotation = glm::angleAxis(glm::radians(90.f), glm::vec3{0, 0, 1});
    rig.bind[1].rotation = glm::angleAxis(glm::radians(30.f), glm::vec3{0, 1, 0});
    return rig;
}
PartMoves moves(const char* text) { return PartMoves::read(json::parse(text), gun()); }

}

TEST_CASE("A kill turns a part once around, a second kill goes on from where it is")
{
    auto m = moves(R"({"parts": [{"bone": "A", "on": {"kill": [[0, 0, 360, 360], [1, 360, 360, 360]]}}, {"bone": "Not_On_This_Level"}]})");
    REQUIRE(m.parts.size() == 1);
    m.advance(0, {}, 30, false);
    CHECK(m.parts[0].value == 0.f);
    m.advance(1, {.kill = 0}, 30, false);
    m.advance(1.25f, {.kill = .25f}, 30, false);
    CHECK(m.parts[0].value == doctest::Approx(90.f));
    m.advance(1.5f, {.kill = 0}, 30, false);
    CHECK(m.parts[0].value == doctest::Approx(90.f));
    m.advance(9, {.kill = 7.5f}, 30, false);
    CHECK(std::remainder(m.parts[0].value, 360.f) == doctest::Approx(90.f));
}

TEST_CASE("A curve runs only during its event and ends with a newer action")
{
    auto m = moves(R"({"parts": [{"bone": "A", "rest": 10, "on": {"inspect": [[0, 0, 0, 100], [2, 200, 100, 0]], "equip": [[0, -27, 0, 0], [1, -27, 0, 0]]}}]})");
    const auto at = [&](Ages ages) { m.advance(1, ages, 30, false); return m.parts[0].value; };
    CHECK(at({}) == doctest::Approx(10));
    CHECK(at({.equip = 5, .inspect = 1}) == doctest::Approx(110));
    CHECK(at({.fire = .5f, .equip = 5, .inspect = 1}) == doctest::Approx(10));
    CHECK(at({.equip = .5f, .inspect = 1}) == doctest::Approx(-17));
    CHECK(at({.equip = 9, .inspect = 3}) == doctest::Approx(10));
}

TEST_CASE("Parts turn about their own axis or the gun's, and slide")
{
    const auto rig = gun();
    const auto turn = glm::angleAxis(glm::radians(45.f), glm::vec3{1, 0, 0});
    auto pose = rig.bind;
    auto own = moves(R"({"parts": [{"bone": "A", "rest": 45}]})");
    own.advance(0, {}, 30, false);
    own.apply(pose, rig);
    CHECK(std::abs(glm::dot(pose[1].rotation, rig.bind[1].rotation * turn)) == doctest::Approx(1.f));
    pose = rig.bind;
    auto whole = moves(R"({"parts": [{"bone": "A", "rest": 45, "space": "gun"}]})");
    whole.advance(0, {}, 30, false);
    whole.apply(pose, rig);
    CHECK(std::abs(glm::dot(pose[0].rotation * pose[1].rotation, turn * rig.bind[0].rotation * rig.bind[1].rotation)) == doctest::Approx(1.f));
    pose = rig.bind;
    auto slide = moves(R"({"parts": [{"bone": "A", "rest": 3, "axis": [0, 0, 1], "slide": true}]})");
    slide.advance(0, {}, 30, false);
    slide.apply(pose, rig);
    CHECK(glm::length(pose[1].position - rig.bind[1].rotation * glm::vec3{0, 0, 3}) < 1e-4f);
}

TEST_CASE("Shots speed the idle clip up, at every frame rate alike")
{
    for (const int rate : {60, 480}) {
        auto m = moves(R"({"idle": {"bones": ["A"], "rate": 1, "fire": {"add": 5.8, "hold": 0.1, "up": 0.125, "down": 0.5}}})");
        for (int i = 0; i <= 3 * rate; ++i) {
            const float now = static_cast<float>(i) / static_cast<float>(rate);
            m.advance(now, {.fire = now >= 1.f ? now - 1.f : -1.f}, 30, false);
        }
        // One shot: up to .8 within .1 s, down again within .4 s.
        CHECK(m.idle->clock == doctest::Approx(3 + 5.8f * (.04f + .16f)).epsilon(.01));
        CHECK(m.idle->level == 0.f);
    }
    auto held = moves(R"({"idle": {"bones": ["A"], "rate": 0, "on": {"equip": [[0, 2, 0, 0], [1, 2, 0, 0]]}}})");
    held.advance(0, {.equip = 0}, 30, false);
    held.advance(.5f, {.equip = .5f}, 30, false);
    held.advance(5, {.equip = 5}, 30, false);
    CHECK(held.idle->clock == doctest::Approx(1.f));
    CHECK(held.idle_runs(true, false, false));
    CHECK_FALSE(held.idle_runs(false, true, false));
}

TEST_CASE("A shot sends a crystal off and pushes spikes in, a reload brings them back")
{
    const auto rig = gun();
    auto m = moves(R"({"crystals": {"fly": ["A"], "far": 300, "speed": 600, "near": 80, "sink": ["B"], "rest": [-0.5, 0.2], "to": -1, "tilt": 5}})");
    m.advance(0, {.equip = 9}, 2, false);
    const float rest = m.crystals->sink[0].move;
    CHECK((rest >= -.5f && rest <= .2f));
    m.advance(1, {.fire = 0, .equip = 10}, 2, false);
    REQUIRE(m.crystals->flights.size() == 1);
    CHECK(m.crystals->sink[0].move < rest);
    auto once = m;
    once.crystals->flights.clear();
    once.advance(1.0166667f, {.fire = .0166666f, .equip = 10.0166667f}, 2, false);
    CHECK(once.crystals->flights.empty()); // a frame later it is still the same shot
    once.advance(1.1f, {.fire = .001f, .equip = 10.1f}, 2, false);
    CHECK(once.crystals->flights.size() == 1);
    auto pose = rig.bind;
    m.apply(pose, rig);
    // In the view, a meter ahead of the camera: it comes from behind along the line of sight and shows only once it is far enough.
    const auto mount = glm::translate(glm::mat4{1}, glm::vec3{0, 0, -1}) * glm::scale(glm::mat4{1}, glm::vec3{.01f});
    std::vector<glm::mat4> world(3, glm::mat4{1});
    m.fly(world, mount);
    CHECK(glm::length(glm::vec3(mount * world[1][3]) - glm::vec3{0, 0, 1.8f}) < 1e-3f);
    m.advance(1.4f, {.fire = .4f, .equip = 10.4f}, 2, false);
    world.assign(3, glm::mat4{1});
    m.fly(world, mount);
    CHECK(glm::length(glm::vec3(world[1][0])) < .01f); // 60 cm from the camera
    m.advance(1.45f, {.fire = .45f, .equip = 10.45f}, 2, false);
    world.assign(3, glm::mat4{1});
    m.fly(world, mount);
    CHECK(glm::length(glm::vec3(world[1][0])) == doctest::Approx(1.f)); // 90 cm
    m.advance(1.6f, {.fire = .6f, .equip = 10.6f}, 2, false);
    CHECK(m.crystals->flights.empty());
    m.advance(3, {.fire = 0, .equip = 12}, 2, true);
    CHECK(m.crystals->flights.empty()); // zoomed
    CHECK(m.crystals->sink[0].move == doctest::Approx(-1.f));
    m.advance(4, {.fire = 1, .equip = 13, .reload = .5f}, 2, false);
    m.advance(4.5f, {.fire = 1.5f, .equip = 13.5f, .reload = 1}, 2, false);
    CHECK(m.crystals->sink[0].move >= -.5f);
}

TEST_CASE("A crystal swings home on its spring, sees through until the script looks, and hides while zoomed")
{
    const auto rig = gun();
    auto m = moves(R"({"crystals": {"fly": ["B"], "far": 300, "speed": 700, "swap": 0.25, "zoomHides": true,
        "springs": [{"bone": "B", "damping": 0.35, "stiffness": 0.3, "alpha": 0.2}], "pull": {"B": [[0, 0, 0, 0], [0.1, -4, 0, 0], [0.3, 0, 0, 0]]}}})");
    const int b = rig.index("B"), up = rig.parents[static_cast<std::size_t>(b)];
    REQUIRE(up >= 0);
    REQUIRE(m.crystals->springs.size() == 1);
    REQUIRE(m.crystals->pulls.size() == 1);
    const auto mount = glm::translate(glm::mat4{1}, glm::vec3{0, 0, -1}) * glm::scale(glm::mat4{1}, glm::vec3{.01f});
    const auto place = [&] {
        std::vector<glm::mat4> world(rig.parents.size(), glm::mat4{1});
        world[static_cast<std::size_t>(b)][3] = {0, 0, -20, 1};
        m.fly(world, mount);
        return glm::vec3(world[static_cast<std::size_t>(b)][3]);
    };
    const auto home = glm::vec3{0, 0, -20};
    m.advance(0, {.equip = 9}, 2, false);
    CHECK(glm::length(place() - home) < 1e-3f);
    m.advance(1, {.fire = 0, .equip = 10}, 2, false);
    CHECK(m.away(b));
    auto pose = rig.bind;
    m.advance(1.1f, {.fire = .1f, .equip = 10.1f}, 2, false);
    m.apply(pose, rig);
    CHECK(pose[static_cast<std::size_t>(b)].position.x == doctest::Approx(rig.bind[static_cast<std::size_t>(b)].position.x - 4));
    for (float t = .12f; t < .46f; t += .02f) m.advance(1 + t, {.fire = t, .equip = 10 + t}, 2, false), place();
    CHECK(m.away(b)); // home since .43 s, the script looks at .5 s
    m.advance(1.52f, {.fire = .52f, .equip = 10.52f}, 2, false);
    CHECK_FALSE(m.away(b));
    for (float t = 1.54f; t < 3; t += .02f) m.advance(t, {.fire = t - 1, .equip = 9 + t}, 2, false), place();
    CHECK(glm::length(place() - home) < .05f); // at rest again
    m.advance(3.1f, {.fire = 2.1f, .equip = 12.1f}, 2, true);
    CHECK(glm::length(place()) < 1e-3f);
}
