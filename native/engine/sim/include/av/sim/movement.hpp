#pragma once

#include "av/sim/collision.hpp"
#include "av/sim/player_input.hpp"

#include <cstdint>
#include <nlohmann/json_fwd.hpp>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

inline constexpr int tick_rate = 128;
inline constexpr double tick_seconds = 1.0 / tick_rate;

enum class MoveButton : std::uint32_t {
    jump = 1u << 0, // A jump edge, valid for this tick only.
    crouch = 1u << 1,
    walk = 1u << 2,
};

struct ViewAngles {
    double yaw = 0;
    double pitch = 0;
};

struct MovementInput {
    double forward = 0;
    double strafe = 0;
    ViewAngles view{};
    bool jump = false;
    bool crouch = false;
    bool walk = false;
};

struct PlayerState {
    Vec3 position{}; // Feet in Studio meters.
    Vec3 velocity{};
    ViewAngles view{};
    double crouchAmount = 0;
    bool grounded = true;
    std::uint64_t stationaryTicks = 0;
    double jumpStartY = 0;
    double jumpHighY = 0;
    double landSlowElapsed = 0;
    double landSlowIntensity = 0;
    bool inKillVolume = false;
    // Set by the last movement step for ability wall handling.
    bool hitWall = false;
    Vec3 wallNormal{};
};

struct MovementPose {
    Vec3 feet{};
    Vec3 eye{};
    ViewAngles view{};
};

// port: app/site/local/jett-glide.mjs (glide-bp-v1) @f74986c
// Glide force values, filled from data/rulesets/upstream.json by the ability tick.
struct GlideForce {
    bool gliding = false;
    bool active = false;
    double baseSpeed = 0;
    double maxSpeedRatio = 0;
    double maxDownwardSpeed = 0;
    double maxAcceleration = 0;
    double response = 0;
};

struct MovementBlocker {
    Vec3 position;
    double scale;
};

struct MovementModifiers {
    double weaponRunSpeed;
    double zoomMoveRatio = 1;
    // Abilities may scale gravity (Jett glide) or hand movement a fixed velocity
    // (Neon slide). Both stay deterministic and are ignored by ordinary ticks.
    double gravityScale = 1;
    bool forceVelocity = false;
    GlideForce glide;
    // agent-kits-v1: Reyna Dismiss (accelMultiplier) & Raze Blast Pack / Showstopper mods.
    double accelMultiplier = 1;
    double frictionMultiplier = 1;
    double brakingMultiplier = 1;
    std::optional<double> aboveMaxDecayOverride;
    // reyna-dismiss-cap-v1: never above the speed cap (the web's _5 steps toward the wish
    // velocity and cannot pass runSpeed * p); without it a raised accelMultiplier outruns
    // the slow above-max decay (Dismiss reached 24.7 m/s instead of 10.8).
    bool hardSpeedCap = false;
    // upstream-pick-29d486c: humanoid bot blockers (BiMsX6Xn.js __aimBotClip).
    std::span<const MovementBlocker> blockers;
};

class MovementRules {
public:
    // An override recursively replaces only the keys it supplies.
    [[nodiscard]] static MovementRules load(const std::filesystem::path& upstream,
                                            const std::filesystem::path& overrides = {});
    // "upstream" loads upstream.json. "valorant" applies valorant.json over it.
    // Any other name is rejected so a damaged setting cannot change movement silently.
    [[nodiscard]] static MovementRules load_ruleset(const std::filesystem::path& rulesets,
                                                    std::string_view name);
    [[nodiscard]] static MovementRules from_json(const nlohmann::json& doc);

    [[nodiscard]] double weapon_run_speed(std::string_view id) const;
    // Readable rule value so settings and tests can confirm the selected ruleset.
    [[nodiscard]] bool min_friction_while_moving() const { return minFrictionWhileMoving_; }
    // The merged document the rules were parsed from, for callers that need the
    // same stance and jump values (drill bot tuning uses the selected ruleset).
    [[nodiscard]] const nlohmann::json& document() const { return *document_; }
    [[nodiscard]] const Capsule& capsule() const { return capsule_; }
    // player-ropes-v1: values the rope ride needs (web runSpeed, jumpLaunchSpeed, crouchTransitionSec).
    [[nodiscard]] double run_speed() const { return base_.maxSpeed * run_.maxSpeed; }
    [[nodiscard]] double jump_launch_speed() const { return launch_; }
    [[nodiscard]] double crouch_transition() const { return crouchTransition_; }
    [[nodiscard]] ViewAngles mouse_look(ViewAngles view, double dx, double dy,
                                        double sensitivity) const;
    void step(PlayerState& player, const MovementInput& input, const CollisionWorld& world,
              MovementModifiers modifiers) const;
    void step(PlayerState& player, const PlayerInput& input, const CollisionWorld& world,
              MovementModifiers modifiers) const;
    [[nodiscard]] MovementPose interpolate(const PlayerState& previous, const PlayerState& current,
                                            double alpha) const;

private:
    struct Mode {
        double accel;
        double friction;
        double frictionMin;
        double braking;
        double maxSpeed;
    };
    struct Key {
        double time;
        double value;
        bool cubic;
        double arrive;
        double leave;
    };

    MovementRules() = default;
    static double curve(std::span<const Key> keys, double time);
    double speed_cap(const Mode& mode, double multiplier, const MovementModifiers& modifiers) const;
    void ground_velocity(PlayerState& player, Vec3 wish, bool moving, const Mode& mode,
                         double multiplier, bool crouch, const MovementModifiers& modifiers) const;
    void air_velocity(PlayerState& player, Vec3 wish, bool moving, bool diagonal,
                      double multiplier, const MovementModifiers& modifiers) const;

    Mode base_, walk_, run_, air_, crouch_;
    Capsule capsule_;
    std::shared_ptr<const nlohmann::json> document_;
    std::map<std::string, double, std::less<>> weaponSpeeds_;
    std::vector<Key> landIntensity_, landCurve_;
    // When false, the friction floor is skipped while movement input is held, so
    // it never opposes active acceleration. The default keeps the upstream curve.
    bool minFrictionWhileMoving_ = true;
    double aboveMaxDecay_;
    double launch_, gravity_, crouchHop_, airSpeedLimit_;
    double diagonalAngleCos_, counterSteerCos_, counterSteerMult_;
    double boostThreshold_, boostMultiplier_, airControl_, diagonalAxisMin_;
    double minFallForSlow_, landSlowDuration_;
    double crouchTransition_;
    double eyeStand_, eyeCrouch_;
    double degreesPerCount_, pitchLimit_;
};

// Consumes fixed ticks and drops whole overdue ticks after the per-frame limit.
class TickAccumulator {
public:
    [[nodiscard]] int advance(double seconds);
    [[nodiscard]] double alpha() const { return remainder_ / tick_seconds; }
    void reset() { remainder_ = 0; }

private:
    double remainder_ = 0;
};

}
