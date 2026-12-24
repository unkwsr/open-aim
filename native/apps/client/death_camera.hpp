#pragma once

#include "av/render/static_map.hpp"

#include <array>
#include <limits>

namespace aimval {

struct DeathCameraInput {
    std::array<float, 3> death_eye{};
    float death_yaw{};
    float death_pitch{};
    float fov{103.f};
    double path_age{};
    double look_yaw_deg{};
    double look_pitch_deg{};
    float allowed_length{std::numeric_limits<float>::infinity()};
};

[[nodiscard]] bool death_body_visible(const std::array<float, 3>& origin, const std::array<float, 3>& eye) noexcept;
[[nodiscard]] av::MapCamera death_camera_pose(const DeathCameraInput&);
[[nodiscard]] std::array<float, 3> death_camera_offset(float death_yaw, double path_age);

}
