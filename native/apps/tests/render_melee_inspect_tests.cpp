#include "viewmodel/fpgraph.hpp"

#include <doctest/doctest.h>

TEST_CASE("Repeated inspect starts from the visible hands and prop, including during a crossfade")
{
    av::vm::InspectRestart transition;
    av::vm::Pose arms(1), prop(1);
    const auto sample = [&](float offset, float age, float blend) {
        arms[0].position.x = offset;
        prop[0].position.y = -2.f * offset;
        transition.finish(arms, prop, age, blend);
        CHECK(prop[0].position.y == doctest::Approx(-2.f * arms[0].position.x));
        return arms[0].position.x;
    };
    CHECK_FALSE(transition.begin(20, false)); // Ordinary idle -> inspect is untouched.
    CHECK(sample(30.f, .4f, .2f) == 30.f);
    REQUIRE(transition.begin(71, false));
    CHECK(sample(0.f, 0.f, .2f) == 30.f);
    CHECK(transition.begin(71, false));
    CHECK(sample(10.f, .1f, .2f) == doctest::Approx(20.f));
    REQUIRE(transition.begin(84, false)); // Restart before the previous blend finished.
    CHECK(sample(0.f, 0.f, 0.f) == doctest::Approx(20.f));
    CHECK(sample(4.f, .06f, 0.f) == doctest::Approx(12.f));
    CHECK(sample(8.f, .12f, 0.f) == 8.f);
    CHECK_FALSE(transition.begin(-1, false)); // Attack, idle, or hidden hands win immediately.
    CHECK(sample(99.f, 0.f, .2f) == 99.f);
    CHECK_FALSE(transition.begin(125, false));
    CHECK(sample(2.f, 0.f, 0.f) == 2.f);
    CHECK_FALSE(transition.begin(131, true)); // A cached knife was re-equipped or time rewound.
    CHECK(sample(7.f, 0.f, 0.f) == 7.f);
}
