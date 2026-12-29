#pragma once
// buddy-swing-v1 (23 Dec 2026): how a gun buddy hangs. The charm is a pendulum on the holder's ring: it hangs
// down whatever the gun does (inspect, reload), swings when the gun or the player moves, and rests against the gun
// instead of going into it. Plain maths without a GPU, so it is tested on its own (apps/tests/buddy_swing_tests.cpp).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace av::vm {

// Room for the holder and the charm beside this gun, found once on the bind pose. All in the Gun_Buddy socket's space.
struct BuddyClearance {
    glm::vec3 out{0};  // unit vector away from the gun
    glm::vec3 push{0}; // cm, moves holder and charm out when the ring would sit inside the gun
    float lean{};      // radians, how far the charm has to lean away from the gun to rest on its surface
};

struct BuddyMeshView {
    std::span<const glm::vec3> positions;
    std::span<const std::uint16_t> indices;
};

// gun: opaque triangles in gun space (cm; +y the gun's left, +z up). socket: the bind pose of Gun_Buddy there.
// ring: the holder's Ring in the socket's space. charm: its vertices in the ring's space, hanging along -z;
// `spins` marks the ones on the turning disc, which need their whole circle.
[[nodiscard]] inline BuddyClearance buddy_clearance(BuddyMeshView gun, const glm::mat4& socket, const glm::mat4& ring,
                                                    std::span<const glm::vec3> charm, std::span<const std::uint8_t> spins)
{
    constexpr float ring_gap = .2f, charm_gap = .05f;   // cm of air
    constexpr float ring_reach = 2.f, charm_reach = 1.6f; // a surface further out than this is another part, not the wall
    constexpr float push_max = 1.6f, lean_max = .35f;
    BuddyClearance result;
    if (gun.positions.empty() || gun.indices.size() < 3) return result;

    const glm::vec3 at{socket[3]};
    float low = 1e9f, high = -1e9f;
    for (const auto& p : gun.positions) {
        const float dx = p.x - at.x, dz = p.z - at.z;
        if (dx * dx + dz * dz > 36.f) continue;
        low = std::min(low, p.y);
        high = std::max(high, p.y);
    }
    const float side = low <= high && at.y < (low + high) * .5f ? -1.f : 1.f;
    const glm::mat3 turn{socket};
    result.out = glm::normalize(glm::inverse(turn) * glm::vec3{0, side, 0});

    const glm::mat4 hang = socket * ring;
    const glm::vec3 hook{hang[3]};
    // Triangles near the charm, as (x, z) with the height along `side`.
    std::vector<std::array<glm::vec3, 3>> wall;
    for (std::size_t i = 0; i + 2 < gun.indices.size(); i += 3) {
        std::array<glm::vec3, 3> t{};
        bool valid = true;
        for (std::size_t k = 0; k < 3; ++k) {
            const auto v = gun.indices[i + k];
            if (v >= gun.positions.size()) { valid = false; break; }
            const auto& p = gun.positions[v];
            t[k] = {p.x, p.z, p.y * side};
        }
        if (!valid) continue;
        const auto lo = glm::min(t[0], glm::min(t[1], t[2])), hi = glm::max(t[0], glm::max(t[1], t[2]));
        if (hi.x < hook.x - 3.f || lo.x > hook.x + 3.f || hi.y < hook.z - 7.f || lo.y > hook.z + 1.f) continue;
        wall.push_back(t);
    }
    const auto surface = [&](float x, float z, float limit) {
        float best = -1e9f;
        for (const auto& t : wall) {
            const glm::vec2 a{t[0]}, b{t[1]}, c{t[2]}, p{x, z};
            const float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
            if (std::abs(area) < 1e-7f) continue;
            const float u = ((b.x - p.x) * (c.y - p.y) - (c.x - p.x) * (b.y - p.y)) / area;
            const float v = ((c.x - p.x) * (a.y - p.y) - (a.x - p.x) * (c.y - p.y)) / area;
            if (u < 0.f || v < 0.f || u + v > 1.f) continue;
            const float height = u * t[0].z + v * t[1].z + (1.f - u - v) * t[2].z;
            if (height <= limit) best = std::max(best, height);
        }
        return best;
    };

    const float hook_height = hook.y * side;
    float push = 0.f;
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j)
            push = std::max(push, surface(hook.x + .25f * float(i), hook.z + .25f * float(j), hook_height + ring_reach) +
                                      ring_gap - hook_height);
    push = std::min(push, push_max);
    const float most = std::tan(lean_max);
    float further = 0.f;
    for (std::size_t i = 0; i < charm.size(); ++i) {
        const auto local = glm::vec3{hang * glm::vec4{charm[i], 1.f}} - hook;
        const float drop = -local.z;
        if (drop < .8f) continue;
        const bool turning = i < spins.size() && spins[i] != 0;
        const float inward = turning ? -std::hypot(local.x, local.y) : local.y * side;
        const float height = hook_height + push + inward;
        const float need = surface(hook.x + (turning ? 0.f : local.x), hook.z + local.z, height + charm_reach) + charm_gap - height;
        if (need <= 0.f) continue;
        result.lean = std::max(result.lean, std::atan2(need, drop));
        further = std::max(further, need - drop * most); // more than the charm may lean: the holder moves out as well
    }
    result.lean = std::min(result.lean, lean_max);
    push = std::min(push + further, push_max);
    result.push = glm::inverse(turn) * glm::vec3{0, side * push, 0};
    return result;
}

// Turns the charm's own "down" (-z) to `down`, given in the space `origin` maps to. Also right for a mirrored gun.
[[nodiscard]] inline glm::mat4 hang_along(const glm::mat4& origin, const glm::vec3& down)
{
    const glm::vec3 from{0, 0, -1}, to = glm::normalize(glm::inverse(glm::mat3{origin}) * down);
    const float c = glm::dot(from, to);
    const glm::quat q = c < -.9999f ? glm::quat{0.f, 1.f, 0.f, 0.f}
                                    : glm::normalize(glm::quat{1.f + c, glm::cross(from, to)});
    return origin * glm::mat4_cast(q);
}

class BuddySwing {
public:
    struct Input {
        float seconds{};
        glm::vec3 hook{0};     // the ring in view space, metres
        glm::vec3 out{0};      // away from the gun, view space
        float lean{};          // BuddyClearance::lean
        float yaw{}, pitch{};  // camera, radians (map_forward)
        glm::vec3 speed{0};    // the player's speed in view axes: right, up, forward (m/s)
    };

    void reset() { primed_ = false; }

    // The direction the charm hangs in, view space. The same time twice gives the same answer.
    glm::vec3 step(const Input& in)
    {
        const glm::quat camera = glm::angleAxis(in.yaw, glm::vec3{0, 1, 0}) * glm::angleAxis(in.pitch, glm::vec3{1, 0, 0});
        const glm::quat heading = glm::angleAxis(in.yaw, glm::vec3{0, 1, 0});
        const glm::vec3 hook = camera * in.hook, out = camera * in.out;
        const glm::vec3 walk = heading * glm::vec3{in.speed.x, in.speed.y, -in.speed.z};
        const float dt = primed_ ? in.seconds - at_ : 0.f;
        if (!primed_ || dt < 0.f || dt > .25f) {
            down_ = glm::vec3{0, -1, 0};
            turn_ = glm::vec3{0};
            keep_out(out, in.lean);
            carried_ = walk;
        } else if (dt > 0.f) {
            const glm::vec3 moved = (hook - hook_) / dt + walk;
            const int steps = std::clamp(static_cast<int>(std::ceil(dt * 480.f)), 1, 120);
            const float h = dt / static_cast<float>(steps);
            for (int i = 0; i < steps; ++i) {
                // The hook's acceleration from a short running mean of its speed: the same at any frame rate.
                glm::vec3 pull = (moved - carried_) / lag;
                carried_ += (moved - carried_) * (1.f - std::exp(-h / lag));
                if (const float size = glm::length(pull); size > pull_max) pull *= pull_max / size;
                glm::vec3 force = glm::vec3{0, -gravity, 0} - pull;
                force += camera * glm::vec3{idle * std::sin((at_ + h * float(i)) * 1.6f), 0, 0};
                force -= down_ * glm::dot(force, down_);
                turn_ += (force / length - turn_ * damping) * h;
                turn_ -= down_ * glm::dot(turn_, down_);
                down_ = glm::normalize(down_ + turn_ * h);
                keep_out(out, in.lean);
            }
        }
        primed_ = true;
        at_ = in.seconds;
        hook_ = hook;
        return glm::conjugate(camera) * down_;
    }

private:
    static constexpr float gravity = 9.81f, length = .045f, damping = 5.f, lag = .03f, pull_max = 14.f, idle = .35f;

    // Never closer to the gun than its surface allows; what hits the gun stops there.
    void keep_out(const glm::vec3& out, float lean)
    {
        if (glm::dot(out, out) < .5f) return;
        const float least = std::sin(lean), now = glm::dot(down_, out);
        if (now >= least) return;
        glm::vec3 along = down_ - out * now;
        if (glm::dot(along, along) < 1e-4f) along = glm::cross(out, std::abs(out.y) < .9f ? glm::vec3{0, 1, 0} : glm::vec3{1, 0, 0});
        down_ = glm::normalize(along) * std::cos(lean) + out * least;
        if (const float inward = glm::dot(turn_, out); inward < 0.f) turn_ -= out * inward;
    }

    bool primed_{};
    float at_{};
    glm::vec3 hook_{0}, down_{0, -1, 0}, turn_{0}, carried_{0};
};

} // namespace av::vm
