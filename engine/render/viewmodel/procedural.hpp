#pragma once

#include "rig.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace av::vm {

// Per weapon first person tuning from upstream's controller table (graph-runtime.mjs `gn`):
// primary and secondary aim spring, arms fire montage blend and kick back distance.
struct GunMotionTuning {
    float primary_stiffness{600.0f};
    float primary_damping{0.75f};
    float secondary_stiffness{220.0f};
    float secondary_damping{0.68f};
    float fire_blend_in{0.0f};
    float fire_blend_out{0.25f};
    float kick_distance{1.0f};
    // ads-recoil-v1: graph-runtime.mjs gn adsPop and the zoomed shot's adsKickBackDistance (cm).
    float ads_pop_pitch{0.8f};
    float ads_pop_yaw{0.8f};
    float ads_kick_back_cm{0.0f};
};

// Accepts a sim weapon id, a skin id or a graph stem ("viewmodel" is the Vandal).
[[nodiscard]] GunMotionTuning gun_motion_tuning(std::string_view weapon);

// Upstream AdsSession movementAlpha: speed over the current state's top speed. Crouch and walk
// run at 0.35 and 0.6 of the run speed (data/rulesets/upstream.json), scaled while zoomed.
[[nodiscard]] float movement_alpha(float speed_mps, float run_speed_mps, bool crouch, bool walk,
                                   float zoom_move_ratio);

// Damped aim-lag spring matching VALORANT/open-aim (targetScale 0.75, 1/60s RK4 sub-steps).
class AimLagSpring {
public:
    explicit AimLagSpring(float stiffness = 600.0f, float damping = 0.75f);

    void reset();
    void add_delta(float d_yaw_deg, float d_pitch_deg);
    void step(float dt);

    [[nodiscard]] float aim_yaw() const;
    [[nodiscard]] float aim_pitch() const;
    [[nodiscard]] bool active() const { return active_; }

private:
    void rk4(float h);

    float k_{};
    float c_{};
    std::array<float, 2> x_{};
    std::array<float, 2> v_{};
    std::array<float, 2> target_{};
    float acc_{};
    bool active_{};
};

// Upstream drives the two aim blend spaces from separate springs fed by the same look delta.
// Deltas are upstream's last minus current angle on its clockwise yaw (a right turn is negative).
class AimSway {
public:
    // Rebuilds both springs from the weapon's tuning when the weapon changes.
    void configure(std::string_view weapon);
    void reset();
    void add_delta(float d_yaw_deg, float d_pitch_deg);
    void step(float dt);

    [[nodiscard]] const AimLagSpring& primary() const { return primary_; }
    [[nodiscard]] const AimLagSpring& secondary() const { return secondary_; }

private:
    std::string weapon_;
    AimLagSpring primary_{600.0f, 0.75f};
    AimLagSpring secondary_{220.0f, 0.68f};
};

// VALORANT LandingCameraShakeEffect timing: 0.175s (0.05s in, 0.125s out), roll 0.5 deg.
// Scale curve (0,0), (25,0), (200,1), (400,2) in cm/s; eye dip reduced to 2 cm per scale.
class LandingCameraShake {
public:
    struct Sample {
        float eye_y_m{};
        float roll_rad{};
    };

    void reset();
    void trigger(float land_speed_mps);
    void advance(float dt);
    [[nodiscard]] Sample sample() const;
    [[nodiscard]] bool active() const { return active_; }

private:
    float elapsed_{};
    float scale_{};
    bool active_{};
};

// Melee airborne lift and pitch response (melee-landing.mjs).
class MeleeAirborneState {
public:
    void reset();
    void update(float dt, bool grounded, float vertical_velocity_mps);

    [[nodiscard]] float lift() const { return lift_; }
    [[nodiscard]] float pitch() const { return pitch_; }

private:
    float lift_{};
    float pitch_{};
};

struct ProceduralOffset {
    glm::vec3 translation_rig{};
    float pitch_deg{};
    float yaw_deg{};
    float roll_deg{};
    float alpha{};
};

struct RecoilKickResult {
    float kick_alpha{};
    float loco_scale{1.0f};
    float kick_back_cm{};
    float pitch_deg{};
    float yaw_deg{};
    float noise_alpha{};
    glm::vec3 noise_translation_rig{};
    float noise_pitch_deg{};
    float noise_yaw_deg{};
    float noise_roll_deg{};
};

[[nodiscard]] glm::quat ue_rotator_to_rig_quat(float pitch_deg, float yaw_deg, float roll_deg);

[[nodiscard]] ProceduralOffset procedural_lean(float forward_speed_mps, float right_speed_mps,
                                               bool left_handed, bool zoomable);

[[nodiscard]] float procedural_bob_curve(float speed_fraction);

[[nodiscard]] ProceduralOffset procedural_lower(float speed_mps, float run_speed_mps,
                                                bool zoomable, float ads);

[[nodiscard]] ProceduralOffset procedural_idle_breathing(float seconds, float blend);

[[nodiscard]] RecoilKickResult procedural_recoil_kick(float fire_seconds, float recoil_pitch_deg,
                                                      float recoil_yaw_deg, float firing_error_deg,
                                                      std::int64_t fire_tick, bool left_handed,
                                                      float kick_distance = 1.0f);

[[nodiscard]] float fallback_fire_envelope(float elapsed, float burst_span, float last_interval);
[[nodiscard]] glm::mat4 fallback_rig_motion(const glm::vec3& movement_pivot, const glm::vec3& punch_pivot,
    const ProceduralOffset& lean, const ProceduralOffset& lower, float hip_weight,
    float fire_envelope, unsigned burst_index);

struct ArmIkRig {
    int wgo{-1};
    struct Arm {
        int shoulder{-1};
        int elbow{-1};
        int hand{-1};
        int target{-1};
    };
    std::array<Arm, 2> arms{};
    bool valid() const;
};

[[nodiscard]] ArmIkRig find_arm_ik_rig(const Rig& rig);

void apply_wgo_procedural(Pose& pose, const Rig& rig, const ArmIkRig& ik,
                          const ProceduralOffset& lean, const ProceduralOffset& lower,
                          const RecoilKickResult& recoil, float ads);

}
