#pragma once

#include "agent_data.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace av::agents {

// The authored walk pose has a very different wrist/socket orientation from idle.
// A partial-speed step must not select its full amplitude. Keep the same smooth
// entry as the lower locomotion layer; at full speed/weight keep the authored pose.
[[nodiscard]] inline float melee_navigation_weight(float speed, bool crouch, float navigation_alpha = 1.f)
{
    const float a = std::min(std::clamp(speed / (crouch ? 1.7f : 2.8f), 0.f, 1.f),
                             std::clamp(navigation_alpha, 0.f, 1.f));
    return a * a * (3.f - 2.f * a);
}

// A long cosmetic sword can intersect the moving crouched thigh. Fade its
// standing navigation out before entering the low pose; the lower body and
// authored action overrides continue on their original clocks.
[[nodiscard]] inline float melee_crouch_navigation_weight(float crouch, bool hold_crouch_idle)
{
    if (!hold_crouch_idle) return 1.f;
    const float a = std::clamp(crouch * 2.f, 0.f, 1.f);
    return 1.f - a * a * (3.f - 2.f * a);
}

[[nodiscard]] inline float melee_run_weight(float speed)
{
    const float a = std::clamp((speed - 3.f) / 1.5f, 0.f, 1.f);
    return a * a * (3.f - 2.f * a);
}

// Carry the equipped weapon's authored crouch posture through a standing upper action.
// Both arms keep their authored grip relative to each other; camera pitch is applied later.
class ReloadPosture {
public:
    void bind(std::span<const std::string> names);
    void prepare(const Rig& rig);
    void bases(const Pose& standing, const Pose& crouching);
    [[nodiscard]] float amount(float target, double now);
    void apply(Pose& pose, float weight) const;
    void capture(const Pose& pose, double now);
    void release(Pose& pose, double now);
    void reset() { sampled_ = -1.; }
private:
    std::array<unsigned, 6> spine_{};
    std::array<Joint, 6> last_{}, delta_{};
    std::vector<unsigned> torso_chain_, grip_chain_;
    std::array<unsigned, 2> clavicles_{};
    glm::quat grip_delta_{1, 0, 0, 0};
    float stance_{};
    double stance_at_{-1.};
    unsigned count_{};
    double sampled_{-1.};
};

// Quintic inertialization (David Bollo, GDC 2017):
// smoothly decays pose position/rotation discontinuities after any animation transition
// with zero linear crossfade cost and C2-continuous settling.
class Inertializer {
public:
    void reset() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_; }

    void trigger(const Pose& from, const Pose& prev_from, double from_dt,
                 const Pose& to, float duration_s,
                 std::span<const unsigned> bones) noexcept;

    void apply(Pose& pose, double dt, std::span<const unsigned> bones) noexcept;

    // Pure scalar quintic decay helper exposed for unit testing.
    [[nodiscard]] static float quintic_decay(float x0, float v0, float t, float t1) noexcept;

private:
    struct BoneOffset {
        glm::vec3 x0{};
        glm::vec3 v0{};
        glm::vec3 axis{0.f, 1.f, 0.f};
        float angle0{};
        float av0{};
        float elapsed{};
        float duration{};
        bool active{};
    };

    std::array<BoneOffset, max_bones> bones_{};
    bool active_{};
};

struct MotionQuery {
    glm::vec2 foot_l{};
    glm::vec2 foot_r{};
    glm::vec2 foot_l_vel{};
    glm::vec2 foot_r_vel{};
    glm::vec2 pelvis_vel{};
    glm::vec2 traj_02{};
    glm::vec2 traj_04{};
    float crouch{};
};

struct MotionMatch {
    bool valid{};
    unsigned clip{};
    float phase{};
    float cost{};
};

class MotionMatcher {
public:
    void clear() noexcept { features_.clear(); }
    [[nodiscard]] bool empty() const noexcept { return features_.empty(); }
    [[nodiscard]] std::size_t size() const noexcept { return features_.size(); }

    // Builds compact feature vectors from preloaded Locomotion clips + Rig skeleton.
    void build(std::vector<MotionFeature> features) { features_.swap(features); }

    // Computes feature distance between a live query and one stored frame.
    [[nodiscard]] static float feature_cost(const MotionQuery& query,
                                            const MotionFeature& candidate) noexcept;

    // Picks lowest-cost (clip, phase) with hysteresis to avoid rapid clip chatter.
    [[nodiscard]] MotionMatch match(const MotionQuery& query,
                                    unsigned current_clip, float current_phase,
                                    float hysteresis = 0.15f,
                                    unsigned recently_left = ~0u) const noexcept;

private:
    std::vector<MotionFeature> features_;
};

// Subtle deterministic idle breathing/weight-shift sway on upper spine & head.
void apply_breathing(Pose& pose, std::span<const std::string> names,
                     double seconds, unsigned actor_id, float crouch,
                     float weight = 1.f) noexcept;

// Smooth C1 fade envelope for directional hit-react clips.
[[nodiscard]] float hit_react_weight(double elapsed, double duration = 0.64) noexcept;

} // namespace av::agents
