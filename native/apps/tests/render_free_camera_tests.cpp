#include "../client/map_session.hpp"

#include "av/core/json.hpp"
#include "av/input/raw_input.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <thread>

namespace {

namespace fs = std::filesystem;

constexpr unsigned key_w = 87;
constexpr unsigned key_space = 32;
constexpr unsigned key_shift = 160;

aimval::FreeCamera make_camera(const av::MapCamera& start)
{
    const fs::path data = fs::path(AV_TEST_SOURCE_ROOT) / "data";
    return aimval::FreeCamera(data, av::read_json(data / "input" / "default-binds.json"), start);
}

av::InputSample keys(std::initializer_list<unsigned> pressed)
{
    av::InputSample sample;
    for (const auto key : pressed) {
        sample.edges.push_back({key, true, 0});
    }
    return sample;
}

float distance(const std::array<float, 3>& a, const std::array<float, 3>& b)
{
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                     (a[2] - b[2]) * (a[2] - b[2]));
}

// The first step starts the clock, so each case steps once, waits and steps again.
void settle(aimval::FreeCamera& camera, double yaw, double pitch)
{
    camera.step({}, yaw, pitch);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

}

TEST_CASE("free camera flies along the view direction from the tuned speed")
{
    av::MapCamera start;
    start.eye = {10, 2, -5};
    auto camera = make_camera(start);
    settle(camera, 90, 0);
    camera.step(keys({key_w}), 90, 0);
    const auto& moved = camera.camera();
    // Yaw 90 degrees faces negative x. Speed 6 m/s for 50 to 100 ms (the step clamps at 100 ms).
    CHECK(moved.eye[0] < 10 - 0.2f);
    CHECK(moved.eye[0] > 10 - 0.7f);
    CHECK(std::abs(moved.eye[1] - 2) < 1e-4f);
    CHECK(std::abs(moved.eye[2] + 5) < 1e-3f);
    CHECK(moved.yaw == doctest::Approx(1.5707964f));
}

TEST_CASE("free camera follows pitch and moves straight up on jump")
{
    av::MapCamera start;
    start.eye = {0, 0, 0};
    auto camera = make_camera(start);
    settle(camera, 0, 45);
    camera.step(keys({key_w}), 0, 45);
    CHECK(camera.camera().eye[1] > 0.1f);
    CHECK(camera.camera().eye[2] < -0.1f);

    auto lifted = make_camera(start);
    settle(lifted, 0, 0);
    lifted.step(keys({key_space}), 0, 0);
    CHECK(lifted.camera().eye[1] > 0.2f);
    CHECK(std::abs(lifted.camera().eye[0]) < 1e-4f);
    CHECK(std::abs(lifted.camera().eye[2]) < 1e-4f);
}

TEST_CASE("free camera shift is faster than walking speed")
{
    av::MapCamera start;
    auto slow = make_camera(start);
    auto fast = make_camera(start);
    // Each camera waits the same time before its own step, so the ratio follows the tuning.
    settle(slow, 0, 0);
    slow.step(keys({key_w}), 0, 0);
    settle(fast, 0, 0);
    fast.step(keys({key_w, key_shift}), 0, 0);
    CHECK(distance(fast.camera().eye, start.eye) > distance(slow.camera().eye, start.eye) * 2);
}
