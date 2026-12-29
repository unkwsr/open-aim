#include "../../engine/render/viewmodel/buddy_swing.hpp"

#include <doctest/doctest.h>

using namespace av::vm;

namespace {

// A flat gun side at y = `wall`, 20 cm long and high around the origin.
struct Wall {
    std::vector<glm::vec3> positions;
    std::vector<std::uint16_t> indices{0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};
    explicit Wall(float wall)
    {
        for (const float y : {wall, wall - 4.f})
            for (const auto& c : {glm::vec2{-10, -10}, {10, -10}, {10, 10}, {-10, 10}}) positions.push_back({c.x, y, c.y});
    }
    BuddyMeshView view() const { return {positions, indices}; }
};
const glm::mat4 ring = glm::translate(glm::mat4{1}, glm::vec3{0, 0, -1.27f});
const std::vector<glm::vec3> charm{{0, 0, 0}, {0, 1, -3.5f}, {0, -1, -3.5f}, {1, 0, -3.5f}, {-1, 0, -3.5f}, {0, 0, -5}};

float degrees_between(const glm::vec3& a, const glm::vec3& b)
{
    return glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(a), glm::normalize(b)), -1.f, 1.f)));
}

} // namespace

TEST_CASE("A buddy with room keeps the game's place")
{
    const Wall gun(-2.f);
    const auto room = buddy_clearance(gun.view(), glm::mat4{1}, ring, charm, {});
    CHECK(glm::length(room.push) == doctest::Approx(0));
    CHECK(room.lean == doctest::Approx(0));
    CHECK(room.out.y == doctest::Approx(1));
}

TEST_CASE("A buddy inside the gun moves out and rests on the surface")
{
    // The charm is 1 cm deep, the wall 0.3 cm behind the ring: it leans, the holder stays.
    const auto near = buddy_clearance(Wall(-.3f).view(), glm::mat4{1}, ring, charm, {});
    CHECK(glm::length(near.push) == doctest::Approx(0));
    CHECK(near.lean == doctest::Approx(std::atan2(.75f, 3.5f)));
    // The ring 0.6 cm inside: the holder comes out too.
    const auto inside = buddy_clearance(Wall(.6f).view(), glm::mat4{1}, ring, charm, {});
    CHECK(inside.push.y == doctest::Approx(.8f));
    // The push is in the socket's own axes.
    const auto turned = glm::mat4_cast(glm::angleAxis(glm::radians(90.f), glm::vec3{0, 0, 1}));
    const auto side = buddy_clearance(Wall(.6f).view(), turned, ring, charm, {});
    CHECK(side.push.x == doctest::Approx(.8f));
}

TEST_CASE("A turning disc needs its whole circle")
{
    const std::vector<glm::vec3> disc{{1.2f, 0, -3.5f}};
    const std::vector<std::uint8_t> spins{1};
    CHECK(buddy_clearance(Wall(-.5f).view(), glm::mat4{1}, ring, disc, {}).lean == doctest::Approx(0));
    CHECK(buddy_clearance(Wall(-.5f).view(), glm::mat4{1}, ring, disc, spins).lean > .15f);
}

TEST_CASE("The charm hangs down whatever the gun does, also on a mirrored gun")
{
    for (const float mirror : {1.f, -1.f}) {
        const auto gun = glm::scale(glm::mat4{1}, glm::vec3{mirror * .01f, .01f, .01f}) *
            glm::mat4_cast(glm::normalize(glm::quat{.4f, .7f, -.2f, .5f}));
        const auto hung = hang_along(gun, {0, -1, 0});
        CHECK(degrees_between(glm::mat3(hung) * glm::vec3{0, 0, -1}, {0, -1, 0}) < .1f);
        CHECK(glm::length(glm::vec3(hung[3]) - glm::vec3(gun[3])) < 1e-6f);
    }
    BuddySwing swing;
    // Looking up by 30 degrees, down in the view points down and ahead of the camera's back.
    const auto down = swing.step({.seconds = 1, .pitch = glm::radians(30.f)});
    CHECK(down.y == doctest::Approx(-std::cos(glm::radians(30.f))));
    CHECK(down.z == doctest::Approx(std::sin(glm::radians(30.f))));
}

TEST_CASE("The buddy swings after a jerk, comes to rest, and does so at any frame rate")
{
    std::vector<float> peaks;
    for (const int fps : {60, 144, 500}) {
        BuddySwing swing;
        float peak = 0, late = 0;
        for (int i = 0; i <= fps * 4; ++i) {
            const float t = float(i) / float(fps), moved = std::clamp((t - 1.f) / .1f, 0.f, 1.f) * .06f;
            const auto d = swing.step({.seconds = t, .hook = {.1f + moved, -.1f, -.4f}});
            const float angle = degrees_between(d, {0, -1, 0});
            if (t > 1.f && t < 1.6f) peak = std::max(peak, angle);
            if (t > 3.f) late = std::max(late, angle);
        }
        CHECK(peak > 8.f);
        CHECK(peak < 80.f);
        CHECK(late < 4.f);
        peaks.push_back(peak);
    }
    CHECK(peaks[0] == doctest::Approx(peaks[2]).epsilon(.12));
    CHECK(peaks[1] == doctest::Approx(peaks[2]).epsilon(.12));
}

TEST_CASE("The buddy never swings into the gun")
{
    BuddySwing swing;
    const glm::vec3 out{-1, 0, 0};
    float least = 1;
    for (int i = 0; i < 600; ++i) {
        const float t = float(i) / 120.f;
        const auto d = swing.step({.seconds = t, .hook = {.05f * std::sin(t * 9.f), -.1f, -.4f}, .out = out, .lean = .15f,
                                   .yaw = std::sin(t * 5.f)});
        CHECK(glm::length(d) == doctest::Approx(1));
        least = std::min(least, glm::dot(d, out));
    }
    CHECK(least >= std::sin(.15f) - 1e-3f);
}

TEST_CASE("The same moment drawn twice looks the same, a new round starts at rest")
{
    BuddySwing swing;
    for (int i = 0; i < 60; ++i) (void)swing.step({.seconds = float(i) / 60.f, .hook = {float(i % 7) * .01f, 0, 0}});
    const auto a = swing.step({.seconds = 59.f / 60.f, .hook = {.03f, 0, 0}});
    const auto b = swing.step({.seconds = 59.f / 60.f, .hook = {.03f, 0, 0}});
    CHECK(glm::length(a - b) < 1e-6f);
    const auto fresh = swing.step({.seconds = 0, .hook = {0, 0, 0}});
    CHECK(degrees_between(fresh, {0, -1, 0}) < .1f);
}
