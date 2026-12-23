#include "viewmodel/fpgraph.hpp"
#include <doctest/doctest.h>
#include <cmath>

TEST_CASE("Airborne anchor motion preserves the grip and rejects invalid curves")
{
    const nlohmann::json unit{{"hz",30}, {"keys",{{0,0,0,0,0,0,1},{0,1,0,0,0,0,-1}}}};
    const av::vm::AirCurve curve(unit);
    const glm::vec3 pivot{7,-3,20};
    const auto mid = curve.sample(1.f/60.f,.5f,pivot);
    const auto point = [&](glm::vec3 p) { return glm::vec3(mid * glm::vec4(p,1)); };
    CHECK(point(pivot).y == doctest::Approx(pivot.y+.25f));
    CHECK(glm::length(point({2,3,7})-point({-1,2,4})) == doctest::Approx(std::sqrt(19.f)));
    CHECK(curve.sample(2.f,0.f,pivot) == glm::mat4(1));
    auto bad = unit;
    bad["keys"][0][6] = 0;
    CHECK_THROWS_AS((av::vm::AirCurve{bad}), std::invalid_argument);
}

TEST_CASE("A slow frame preserves the held viewmodel gait; a cached equip clears stale air motion")
{
    av::vm::FpGraphState state;
    for (int i = 0; i < 60; ++i) state.update(1.f/60.f, 6.f, 6.f, true, 0.f);
    REQUIRE(state.run_blend == 1.f);
    const float dt = state.begin_frame(2.f, 1.5f, 1.f); // Same equip, 500 ms hitch.
    state.update(dt, 6.f, 6.f, true, 0.f);
    CHECK(dt == doctest::Approx(.1f));
    CHECK(state.run_blend == 1.f);
    state.update(.1f, 0.f, 6.f, false, 0.f);
    REQUIRE(state.jump_blend > 0.f);
    const float active = state.begin_frame(4.f, 2.f, .2f); // Re-equipped while not drawn.
    state.update(active, 0.f, 6.f, true, 0.f);
    CHECK(state.jump_blend == 0.f);
    CHECK(state.land_blend == 0.f);
    CHECK(state.begin_frame(1.f, 4.f, -1.f) == 0.f); // Playback clock rewound.
}

TEST_CASE("A newly equipped first person graph does not land until it has been airborne")
{
    av::vm::FpGraphState state;
    for (int i = 0; i < 120; ++i) state.update(1.f / 60.f, 0.f, 6.f, true, 0.f);
    CHECK(state.land_blend == 0.f);
    state.update(1.f / 60.f, 0.f, 6.f, false, 0.f);
    state.update(1.f / 60.f, 0.f, 6.f, true, 0.f);
    CHECK(state.land_blend > 0.f);
    for (int i = 0; i < 120; ++i) state.update(1.f / 60.f, 0.f, 6.f, true, 0.f);
    CHECK(state.land_blend == 0.f);
}
