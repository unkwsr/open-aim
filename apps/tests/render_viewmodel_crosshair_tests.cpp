#include "crosshair.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

TEST_CASE("rendered crosshair uses imported ADS and error settings")
{
    const nlohmann::json profile{
        {"advancedOptions", true}, {"adsUsePrimary", false},
        {"ads", {
            {"colorIndex", 8}, {"customColor", "#0a80ff"}, {"outlines", false},
            {"innerOffset", 4.f}, {"innerMovementError", true}, {"innerMovementErrorScale", 2},
            {"innerFiringError", true}, {"innerFiringErrorScale", .5f},
            {"innerVerticalSeparate", true}, {"innerVerticalLength", 10}, {"outerLines", false},
        }},
    };
    av::CrosshairInput input;
    input.ads = true;
    input.movement_error_px = 3;
    input.firing_error_px = 4;
    input.fade = .5f;
    const auto result = av::crosshair_rects(profile, input);
    REQUIRE(result.size() == 4);
    CHECK(result[1].bounds[0] == 12);
    CHECK(result[2].bounds[1] == -22);
    CHECK(result[2].color[3] == doctest::Approx(.4f));
    CHECK(result[2].color[1] == doctest::Approx(128.f / 255));
    CHECK(av::sniper_scope(L"warden"));
    CHECK_FALSE(av::sniper_scope(L"bandit"));
}
