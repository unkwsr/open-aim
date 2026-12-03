#include <doctest/doctest.h>

#include "av/sim/collision.hpp"

#include <cmath>
#include <numbers>
#include <vector>

namespace {

using namespace av::sim;

const Capsule capsule{0.42, 0.98, 0.45, std::cos(44.765 * std::numbers::pi / 180)};

void quad(std::vector<Triangle>& triangles, glm::vec3 a, glm::vec3 b,
          glm::vec3 c, glm::vec3 d)
{
    triangles.push_back({a, b, c});
    triangles.push_back({a, c, d});
}

std::vector<Triangle> floor()
{
    std::vector<Triangle> triangles;
    quad(triangles, {-3, 0, -3}, {-3, 0, 3}, {3, 0, 3}, {3, 0, -3});
    return triangles;
}

}

TEST_CASE("Capsule snaps down and clears its grounded flag on upward motion")
{
    const CollisionWorld world(floor());
    const auto snapped = world.move({0, 1.08, 0}, {}, capsule, true);
    CHECK(snapped.grounded);
    CHECK(snapped.center.y == doctest::Approx(0.9801));
    const auto jumps = world.move(snapped.center, {0, 0.01, 0}, capsule, true);
    CHECK_FALSE(jumps.grounded);
    CHECK(jumps.center.y == doctest::Approx(0.9901));
}

TEST_CASE("Capsule advances along a wall and returns an outward normal")
{
    auto triangles = floor();
    quad(triangles, {0, 0, -3}, {0, 0, 3}, {0, 3, 3}, {0, 3, -3});
    const CollisionWorld world(triangles);
    const auto hit = world.move({-0.43, 0.9801, 1}, {0.04, 0, 0.1}, capsule, true);
    CHECK(hit.grounded);
    CHECK(hit.hitWall);
    CHECK(hit.wallNormal.x == doctest::Approx(-1));
    CHECK(hit.center.x == doctest::Approx(-0.4201));
    CHECK(hit.center.z == doctest::Approx(1.1));
}

TEST_CASE("Capsule takes a step only when the lifted route advances")
{
    auto triangles = floor();
    quad(triangles, {0, 0, -2}, {0, 0, 2}, {0, 0.25f, 2}, {0, 0.25f, -2});
    quad(triangles, {0, 0.25f, -2}, {0, 0.25f, 2}, {2, 0.25f, 2}, {2, 0.25f, -2});
    const CollisionWorld world(triangles);
    const auto step = world.move({-0.43, 0.9801, 0}, {0.21, 0, 0}, capsule, true);
    CHECK(step.grounded);
    CHECK_FALSE(step.hitWall);
    CHECK(step.center.x == doctest::Approx(-0.22));
    CHECK(step.center.y > 1.1);
}
