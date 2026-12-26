#include "../../engine/render/viewmodel/shot_turn.hpp"

#include <doctest/doctest.h>

using av::vm::ShotTurn;
using nlohmann::json;

namespace {

// A gun whose cylinder hangs in a bone laid on its side, with a part inside that turns the other way.
av::vm::Rig gun()
{
    av::vm::Rig rig;
    rig.names = {"Skeleton", "Root", "Cylinder", "Internal_Cylinder"};
    rig.parents = {-1, 0, 1, 1};
    rig.bind.resize(4);
    rig.bind[1].rotation = glm::angleAxis(glm::radians(90.f), glm::vec3{0, 0, 1});
    rig.bind[2].rotation = glm::angleAxis(glm::radians(30.f), glm::vec3{0, 1, 0});
    return rig;
}

const json spec = json::parse(R"({"zoomed": 2, "axis": [1, 0, 0],
    "bones": {"Cylinder": 1, "Internal_Cylinder": -1, "Not_On_This_Level": 1},
    "steps": [[0.4, [[0, 0, 500], [0.4, 200, 500]]], [0.7, [[0, 0, 0], [0.2, 40, 0]]], [null, [[0, 1, 0], [0.2, 10, 0]]]]})");

}

TEST_CASE("Parts turn around the gun's axis, not their own")
{
    const auto rig = gun();
    const auto turn = ShotTurn::read(spec, rig);
    CHECK(turn.parts.size() == 2);
    auto pose = rig.bind;
    turn.apply(pose, rig, {90.f, -90.f});
    const auto place = [&](const av::vm::Pose& p, int bone) { return p[0].rotation * p[1].rotation * p[static_cast<std::size_t>(bone)].rotation; };
    for (const auto& [bone, sign] : {std::pair{2, 1.f}, std::pair{3, -1.f}}) {
        const auto want = glm::angleAxis(glm::radians(90.f * sign), glm::vec3{1, 0, 0}) * place(rig.bind, bone);
        CHECK(std::abs(glm::dot(place(pose, bone), want)) == doctest::Approx(1.f).epsilon(1e-5));
    }
    CHECK(std::abs(glm::dot(pose[1].rotation, rig.bind[1].rotation)) == doctest::Approx(1.f));
}

TEST_CASE("Every shot turns on from where the part is, less the higher the meter")
{
    auto turn = ShotTurn::read(spec, gun());
    const auto at = [&](float now, int shot, float since, float meter, bool zoom = false) { return turn.advance(now, shot, since, meter, zoom).same; };
    CHECK(at(1.f, 5, 3.f, 0.f) == 0.f);                                 // an old shot turns nothing
    CHECK(at(2.f, 6, 0.f, 0.f) == doctest::Approx(0.f));
    CHECK(at(2.2f, 6, .2f, 0.f) == doctest::Approx(100.f));
    CHECK(at(2.2f, 7, 0.f, .5f) == doctest::Approx(100.f));             // no jump at the next shot
    CHECK(at(2.3f, 7, .1f, .5f) == doctest::Approx(120.f));
    CHECK(at(2.6f, 7, .4f, .5f) == doctest::Approx(140.f));
    CHECK(at(9.f, 7, 6.8f, .9f) == doctest::Approx(140.f));             // it stays there
    CHECK(at(9.4f, 8, .4f, .9f) == doctest::Approx(150.f));
    CHECK(at(9.9f, 9, .4f, .9f, true) == doctest::Approx(170.f));       // a zoomed shot
    CHECK(at(.5f, -1, -1.f, 0.f) == 0.f);                               // the clock starts again
}

TEST_CASE("The part that turns the other way changes sides with every shot")
{
    auto turn = ShotTurn::read(spec, gun());
    turn.advance(1.f, -1, -1.f, 0.f, false);
    CHECK(turn.advance(1.4f, 1, .4f, .5f, false).other == doctest::Approx(-40.f));
    CHECK(turn.advance(2.f, 2, 0.f, .5f, false).other == doctest::Approx(40.f));
    CHECK(turn.advance(2.4f, 2, .4f, .5f, false).other == doctest::Approx(0.f));
}

TEST_CASE("A picture taken in the middle of a shot shows it turning")
{
    auto turn = ShotTurn::read(spec, gun());
    CHECK(turn.advance(5.f, 3, .1f, 0.f, false).same == doctest::Approx(50.f));
}
