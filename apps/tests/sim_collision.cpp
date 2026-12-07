#include <doctest/doctest.h>

#include "av/sim/collision.hpp"
#include "av/sim/hitscan.hpp"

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

TEST_CASE("ProjectileWorld raycast_solid returns closest non-volume hit within limit")
{
    std::vector<ProjectileTriangle> tris;
    // Volume triangle (sightSkip) at z = -1.
    tris.push_back({Triangle{{glm::vec3{-2.f, 0.f, -1.f}, glm::vec3{2.f, 0.f, -1.f}, glm::vec3{0.f, 3.f, -1.f}}},
                    ShotSurface::free, true});
    // Far solid wall at z = -5.
    tris.push_back({Triangle{{glm::vec3{-2.f, 0.f, -5.f}, glm::vec3{2.f, 0.f, -5.f}, glm::vec3{0.f, 3.f, -5.f}}},
                    ShotSurface::concrete, false});
    // Near solid wall at z = -3.
    tris.push_back({Triangle{{glm::vec3{-2.f, 0.f, -3.f}, glm::vec3{2.f, 0.f, -3.f}, glm::vec3{0.f, 3.f, -3.f}}},
                    ShotSurface::concrete, false});

    const ProjectileWorld world(tris);
    const auto hit = world.raycast_solid({0.0, 1.0, 0.0}, {0.0, 0.0, -1.0}, 10.0);
    REQUIRE(hit.has_value());
    CHECK(hit->distance == doctest::Approx(3.0));
    CHECK(std::abs(hit->normal.z) == doctest::Approx(1.0));

    CHECK_FALSE(world.raycast_solid({0.0, 1.0, 0.0}, {0.0, 0.0, -1.0}, 2.5).has_value());
}
