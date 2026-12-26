#include "../../engine/render/viewmodel/part_spin.hpp"

#include <doctest/doctest.h>

using av::vm::PartSpin;
using nlohmann::json;

namespace {

av::vm::Rig gun()
{
    av::vm::Rig rig;
    rig.names = {"Root", "Turbine"};
    rig.parents = {-1, 0};
    rig.bind.resize(2);
    rig.bind[0].rotation = glm::angleAxis(glm::radians(90.f), glm::vec3{0, 0, 1});
    rig.bind[1].rotation = glm::angleAxis(glm::radians(30.f), glm::vec3{0, 1, 0});
    return rig;
}

PartSpin turbine(const char* more = "")
{
    return PartSpin::read(json::parse(std::string(R"([{"bone": "Turbine", "axis": [1, 0, 0], "speed": 90)") + more +
        R"(}, {"bone": "Not_On_This_Level", "speed": 1}])"), gun());
}

float turned(PartSpin spin, float seconds, float shot, int frames)
{
    float sum = 0, before = 0;
    spin.advance(0, -1, .1f);
    for (int i = 1; i <= frames; ++i) {
        const float now = seconds * static_cast<float>(i) / static_cast<float>(frames);
        spin.advance(now, shot >= 0 && now >= shot ? now - shot : -1, .1f);
        sum += std::remainder(spin.parts[0].angle - before, 360.f);
        before = spin.parts[0].angle;
    }
    return sum;
}

}

TEST_CASE("A part keeps turning, on its own axis or on the gun's")
{
    CHECK(turbine().parts.size() == 1);
    CHECK(turned(turbine(), 3, -1, 90) == doctest::Approx(270.f).epsilon(1e-3));
    const auto rig = gun();
    auto own = turbine(), whole = turbine(R"(, "space": "gun")");
    for (auto* spin : {&own, &whole}) spin->advance(0, -1, .1f), spin->advance(.5f, -1, .1f);
    auto pose = rig.bind;
    own.apply(pose, rig);
    const auto turn = glm::angleAxis(glm::radians(45.f), glm::vec3{1, 0, 0});
    CHECK(std::abs(glm::dot(pose[1].rotation, rig.bind[1].rotation * turn)) == doctest::Approx(1.f));
    pose = rig.bind;
    whole.apply(pose, rig);
    CHECK(std::abs(glm::dot(pose[0].rotation * pose[1].rotation, turn * rig.bind[0].rotation * rig.bind[1].rotation)) == doctest::Approx(1.f));
}

TEST_CASE("A shot makes it faster for a while, at every frame rate alike")
{
    const char* fire = R"(, "fire": {"times": 3, "hold": 0.2, "slowdown": 2})";
    // 1 s at rest speed, .2 s three times as fast, then easing back: 2 / 2 seconds' worth on top of the rest.
    const float want = 90 * (1 + .6f + 1.8f + (1 - std::exp(-3.6f)));
    CHECK(turned(turbine(fire), 3, 1, 30) == doctest::Approx(want).epsilon(.01));
    CHECK(turned(turbine(fire), 3, 1, 720) == doctest::Approx(want).epsilon(.01));
}

TEST_CASE("Firing on makes it faster and faster, resting takes that back")
{
    for (const int rate : {60, 240}) {
        auto spin = turbine(R"(, "fire": {"times": 2.2, "most": 4.5, "gain": 0.9, "drop": 0.7, "slowdown": 1})");
        auto& part = spin.parts[0];
        float shot = -1;
        const auto play = [&](float from, float to, bool firing) {
            for (int i = 1; i <= static_cast<int>(std::lround((to - from) * static_cast<float>(rate))); ++i) {
                const float now = from + static_cast<float>(i) / static_cast<float>(rate);
                if (firing && now - shot >= .1f) shot = now;
                spin.advance(now, shot >= 0 ? now - shot : -1, .1f);
            }
        };
        play(0, 1, false);
        CHECK(part.reach == doctest::Approx(2.2f));
        play(1, 2, true);
        CHECK(part.rate == doctest::Approx(3.1f).epsilon(.03));
        play(2, 5, true);
        CHECK(part.rate == doctest::Approx(4.5f).epsilon(.03));
        play(5, 7, false);
        CHECK(part.reach == doctest::Approx(4.5f - .7f * 1.9f).epsilon(.03));
        CHECK(part.rate == doctest::Approx(1 + 3.5f * std::exp(-1.9f)).epsilon(.05));
        play(7, 20, false);
        CHECK(part.reach == doctest::Approx(2.2f));
        CHECK(part.rate == doctest::Approx(1.f).epsilon(.01));
    }
}

TEST_CASE("Going back in time starts over")
{
    auto spin = turbine();
    spin.advance(5, -1, .1f);
    spin.advance(6, -1, .1f);
    CHECK(spin.parts[0].angle == doctest::Approx(90.f));
    spin.advance(1, -1, .1f);
    CHECK(spin.parts[0].angle == 0.f);
}
