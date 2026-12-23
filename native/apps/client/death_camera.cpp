#include "death_camera.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aimval {
namespace {

constexpr float ease_out_cubic(double path_age) noexcept
{
    const double u = std::clamp(path_age, 0.0, 1.0);
    const double inv = 1.0 - u;
    return static_cast<float>(1.0 - inv * inv * inv);
}

}

std::array<float, 3> death_camera_offset(float death_yaw, double path_age)
{
    const float e = ease_out_cubic(path_age);
    // map_forward(yaw, 0) is (-sin(yaw), 0, -cos(yaw)), so back is (+sin(yaw), 0, +cos(yaw)).
    return {
        e * (2.5f * std::sin(death_yaw)),
        e * 0.5f,
        e * (2.5f * std::cos(death_yaw)),
    };
}

bool death_body_visible(const std::array<float, 3>& origin, const std::array<float, 3>& eye) noexcept
{
    // At a rear wall the collision-limited camera may stay at the death eye
    // indefinitely. Elapsed time alone is not evidence that the lens is clear.
    constexpr float clearance = .60f;
    const float dx = eye[0] - origin[0], dy = eye[1] - origin[1], dz = eye[2] - origin[2];
    return dx * dx + dy * dy + dz * dz >= clearance * clearance;
}

av::MapCamera death_camera_pose(const DeathCameraInput& in)
{
    constexpr double radians = std::numbers::pi / 180.0;
    constexpr float pitch_limit = static_cast<float>(80.0 * radians);

    const float e = ease_out_cubic(in.path_age);
    const auto desired = death_camera_offset(in.death_yaw, in.path_age);
    const float desired_len = std::sqrt(
        desired[0] * desired[0] + desired[1] * desired[1] + desired[2] * desired[2]);

    std::array<float, 3> eye = in.death_eye;
    if (desired_len > 1e-6f) {
        const float allowed = std::max(0.f, in.allowed_length);
        const float len = std::min(desired_len, allowed);
        const float scale = len / desired_len;
        eye[0] += desired[0] * scale;
        eye[1] += desired[1] * scale;
        eye[2] += desired[2] * scale;
    }

    const float target_x = in.death_eye[0];
    const float target_y = in.death_eye[1] - 0.5f;
    const float target_z = in.death_eye[2];
    const float horiz = std::hypot(target_x - eye[0], target_z - eye[2]);
    const float goal_pitch = horiz > 1e-4f
        ? std::atan2(target_y - eye[1], horiz)
        : in.death_pitch;
    const float path_pitch = std::lerp(in.death_pitch, goal_pitch, e);

    av::MapCamera out;
    out.eye = eye;
    out.yaw = in.death_yaw + static_cast<float>(in.look_yaw_deg * radians);
    out.pitch = std::clamp(path_pitch + static_cast<float>(in.look_pitch_deg * radians),
                           -pitch_limit, pitch_limit);
    out.fov_16_9 = in.fov;
    out.roll = 0.f;
    return out;
}

}
