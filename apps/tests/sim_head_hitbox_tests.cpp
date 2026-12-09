#include "av/sim/drill_body.hpp"
#include "av/sim/hitscan.hpp"
#include "av/sim/weapons.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <limits>
#include <optional>

namespace {

using namespace av::sim;

const WeaponRules& rules()
{
    static const auto dir = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";
    static const auto result = WeaponRules::load(dir / "upstream-weapons.json", dir / "upstream.json");
    return result;
}

// A vandal shot from the front at height y, resolved by the real hitscan.
std::optional<HitZone> zone_at(std::span<const HitShape> shapes, double y, double x = 0.01)
{
    const std::array target{ShotTarget{1, shapes}};
    const auto shot = hitscan(ProjectileWorld{}, rules(), rules().weapon("vandal"), {x, y, 3},
                              {0, 0, -1}, target);
    return shot.first ? shot.first->zone : std::nullopt;
}

// Lowest and highest world y of the shapes tagged head and sitting on the Head bone.
std::pair<double, double> skull_span(const DrillBodies& bodies, std::span<const HitShape> shapes)
{
    double low = std::numeric_limits<double>::infinity(), high = -low;
    for (std::size_t i = 0; i < shapes.size(); ++i) {
        if (!bodies.is_skull(i)) continue;
        const auto& shape = shapes[i];
        const auto axis = shape.orientation * Vec3(0, 1, 0);
        const double reach = std::abs(axis.y) * shape.halfLength + shape.radius;
        low = std::min(low, shape.center.y - reach);
        high = std::max(high, shape.center.y + reach);
    }
    return {low, high};
}

}

TEST_CASE("Neck counts as head: frontal headshots reach 0.062 m below the skull, was 0.011 m")
{
    const auto rules = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream-drills.json";
    const auto bodies = DrillBodies::load(rules);
    DrillBodies::Shapes buffer;
    const auto shapes = bodies.place(ActorBody{.weapon = "vandal"}, {}, buffer);

    const auto [skull_low, skull_high] = skull_span(bodies, shapes);
    const double skull_height = skull_high - skull_low;
    CHECK(skull_height == doctest::Approx(0.305).epsilon(0.01));

    // Before: 3 head shapes (skull only), so the lowest head point was the skull bottom.
    // After: the Neck capsule is a fourth head shape and reaches lower.
    double head_low = std::numeric_limits<double>::infinity();
    int head_shapes = 0;
    for (const auto& shape : shapes) {
        if (shape.zone != HitZone::head) continue;
        ++head_shapes;
        const auto axis = shape.orientation * Vec3(0, 1, 0);
        head_low = std::min(head_low, shape.center.y - std::abs(axis.y) * shape.halfLength - shape.radius);
    }
    CHECK(head_shapes == 4);
    CHECK(skull_low - head_low == doctest::Approx(0.07).epsilon(0.15));

    // A shot 1/8 of the skull height below its bottom is a headshot, 1/3 below is body.
    CHECK(zone_at(shapes, skull_low + skull_height / 2) == HitZone::head);
    CHECK(zone_at(shapes, skull_low - skull_height / 8) == HitZone::head);
    CHECK(zone_at(shapes, skull_low - skull_height / 3) == HitZone::body);
    // Below the Neck capsule (lowest point 0.062 m under the skull) it is body again.
    CHECK(zone_at(shapes, skull_low - 0.075) == HitZone::body);

    // Lowest height at which a frontal shot still scores head, scanned in 1 mm steps.
    // Before (Neck tagged body, nearest shape decides): 1.711 m, 0.011 m under the skull.
    // After: the Neck capsule scores head even behind the chest capsule, so about 1.66 m.
    double lowest = skull_low;
    for (double y = skull_low; y > skull_low - 0.2; y -= 0.001) {
        if (zone_at(shapes, y) == HitZone::head) lowest = y;
    }
    CHECK(skull_low - lowest == doctest::Approx(0.062).epsilon(0.1));

    // The first head shape stays the skull capsule at index 10 for code that aims at it.
    const auto first = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
    CHECK(first - shapes.begin() == 10);
    CHECK(bodies.is_skull(10));
    CHECK_FALSE(bodies.is_skull(DrillBodies::shapeCount - 1));
}
