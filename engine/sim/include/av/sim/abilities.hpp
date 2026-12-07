#pragma once

#include "av/sim/movement.hpp"

#include <array>
#include <cstdint>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

class ProjectileWorld;

// port: app/site/next/js/CnrSARj_.js:26 (CA, oP, YQ) @91eb5be
struct CloudburstRules {
    int commitTicks, castBlockTicks, fuseTicks, expandTicks, lifeTicks, telegraphTicks;
    int maxCharges;
    double speed, gravityScale, arcDeg, shiftUp, shiftForward, normalOffset;
    double bendGain, bendCapDegPerSec, radius;
    std::vector<std::array<double, 2>> expandCurve, contractCurve;
};

struct CloudburstZone {
    Vec3 position{};
    std::int64_t bornTick = -1;
};

struct CloudburstState {
    int phase = 0;
    int charges = 2;
    std::int64_t since = 0, blockUntil = 0;
    bool bending = false;
    Vec3 position{}, velocity{};
    std::array<CloudburstZone, 3> zones{};
};

[[nodiscard]] double cloudburst_scale(const CloudburstRules&, std::int64_t age);
void step_cloudburst(CloudburstState&, const CloudburstRules&, bool unlimited,
                     std::int64_t tick, bool pressed, bool held, Vec3 eye,
                     ViewAngles view, double gravity, const ProjectileWorld& world);

// M8 shared ability contract. One deterministic state per simulated player, driven by
// edge/held actions and ticked beside movement and weapon state. Values live in
// data/rulesets/upstream.json under "abilities"; no gameplay number is compiled in.
//
// port: app/site/local/jett-kit.mjs, jett-glide.mjs, jett-movement-tuning.mjs,
//       app/site/local/neon-kit.mjs, app/site/local/chamber-kit.mjs @f74986c
// port: app/site/next/js/CnrSARj_.js (Tailwind EP/IP/PP, Blade Storm YD, Chamber
//       chamber-kit-v1, step order) @f74986c

enum class AgentId : std::uint8_t { none, jett, neon, chamber };

[[nodiscard]] AgentId agent_from_string(std::string_view id);
[[nodiscard]] std::string_view agent_name(AgentId id);

enum class AbilitySlot : std::uint8_t {
    c = 0, // ability1, Jett Cloudburst
    q = 1, // ability2, Jett Updraft / Chamber Headhunter
    e = 2, // ability3, Jett Tailwind / Neon High Gear
    x = 3, // ultimate, Jett Blade Storm / Chamber Tour de Force
};

// A normalized action set. Presses are edges valid for one simulation tick; held flags
// describe the current physical button state. The sim never reads platform input.
struct AbilityInput {
    bool cPressed = false;
    bool qPressed = false;
    bool ePressed = false;
    bool xPressed = false;
    bool alternatePressed = false;
    bool alternateHeld = false;
    bool glideHeld = false; // Jump held, Jett glide.
    bool weaponKeyPressed = false; // 1, 2 or 3, ends an ability weapon.
    bool fireHeld = false;
};

// port: app/site/next/js/CnrSARj_.js (SA, UA, CA) @f74986c
// Every value comes from data/rulesets/upstream.json; no gameplay number is compiled in.
struct TailwindRules {
    int primingTicks;
    int primedTicks;
    int bonusTicks;
    int dashStateTicks;
    int forceTicks;
    double brakingStart;
    double stopSeconds;
    double baseSpeed;
    double accel;
    double stopAccel;
    double stopLateralDecel;
    double minAngleToStopDeg;
    int maxCharges;
    int killsToRecharge;
    double gain;
    std::vector<std::array<double, 2>> speedCurve;
    bool enabled;
};

// port: app/site/local/jett-kit.mjs (stepJettMovement, updraft-bp-v1) @f74986c
struct UpdraftRules {
    double recoverySeconds;
    double startSeconds;
    double endSeconds;
    double groundSpeed;
    double airSpeed;
    double heightMeters;
    double maxImpulse;
    double horizontalForce;
    int maxCharges;
    bool enabled;
    // Curve_Wushu_Q_CycloneBoost_VelocityZ control points.
    double curveMidTime;
    double curveMidValue;
    double curveStartTangent;
    double curveEndTangent;
};

// port: app/site/local/jett-glide.mjs (glide-bp-v1) @f74986c
struct GlideRules {
    double gravityScale;
    double maxSpeedRatio;
    double baseSpeed;
    double maxDownwardSpeed;
    double maxAcceleration;
    double response;
    double minimumFloorDistance;
    double wallDisableSeconds;
    double floorRayMeters;
    double floorRayOffset;
    double floorRayMinNormal;
    bool enabled;
};

struct JettRules {
    CloudburstRules cloudburst;
    TailwindRules tailwind;
    UpdraftRules updraft;
    GlideRules glide;
    std::string bladestormWeapon;
    int bladestormKnives;
    bool bladestorm;
    bool unlimited; // Upstream forces unlimited for the trainer.
};

// port: app/site/local/neon-kit.mjs (neonTuning, stepNeon) @f74986c
struct NeonRules {
    double sprintSpeed;
    double unarmedRunSpeed;
    double equipSeconds;
    double unequipSeconds;
    double slideSpeed;
    double slideSeconds;
    double slideMinSpeed;
    double slideBufferSeconds;
    bool sprint;
    bool slide;
    bool unlimited;
};

// port: app/site/local/chamber-kit.mjs @f74986c
struct ChamberRules {
    std::string headhunterWeapon;
    std::string tourdeforceWeapon;
    bool headhunter;
    bool tourdeforce;
    bool unlimited;
};

struct AbilityRules {
    bool enabled = true;
    JettRules jett;
    NeonRules neon;
    ChamberRules chamber;

    // Reads the "abilities" object. A missing object is a data error, not a silent
    // disable, because every ability rule value has to come from this file.
    [[nodiscard]] static AbilityRules load(const nlohmann::json& ruleset);
};

// port: app/site/local/jett-kit.mjs (jettFields), neon-kit.mjs (neonFields),
// chamber-kit.mjs (chamberFields) @f74986c
struct AbilityState {
    AgentId agent = AgentId::none;
    bool enabled = false;

    // Jett.
    CloudburstState cloudburst;
    int tailwindPhase = 0; // 0 ready, 1 priming, 2 primed, 3 dashing.
    std::int64_t tailwindSince = 0;
    int tailwindCharges = 1;
    int tailwindKills = 0;
    double tailwindDirX = 0, tailwindDirZ = 0;
    double tailwindStopAt = -1;
    bool tailwindForce = false;
    std::int64_t updraftAt = -1;
    std::int64_t updraftUntil = 0;
    int updraftCharges = 1;
    double updraftSpeed = 11.5;
    bool gliding = false;
    bool glideForce = false;
    std::int64_t glideBlockedUntil = 0;
    bool bladestormActive = false;
    int blades = 5;
    bool bladeBurst = false;

    // Neon.
    bool highGear = false;
    std::int64_t highGearAt = 0;
    std::int64_t highGearOff = -1;
    std::int64_t highGearAwayAt = 0;
    std::int64_t slideAt = -1;
    std::int64_t slideBuffer = -1;
    double slideDirX = 0, slideDirZ = 0;
    bool crouchHeld = false;
    bool groundLast = true;
    std::int64_t jumpAt = -1, landAt = -1, crouchAt = -1;

    // Chamber.
    bool chamberActive = false;
    int headhunterAmmo = 8;
    int tourdeforceAmmo = 5;
};

enum class AbilityEventType : std::uint8_t {
    accepted,
    rejected,
    start,
    end,
    shot,
    kill,
    refill,
    swap,
    charge,
};

struct AbilityEvent {
    AbilityEventType type = AbilityEventType::accepted;
    AbilitySlot slot = AbilitySlot::q;
    int amount = 0;
    std::string_view reason; // Stable token, "" when not needed.
};

// A mutable view for HUD and traces. Presentation reads it; it never drives gameplay.
struct AbilityView {
    AgentId agent = AgentId::none;
    bool enabled = false;
    bool tailwindPrimed = false;
    bool tailwindDashing = false;
    bool updraftActive = false;
    bool gliding = false;
    bool bladestormActive = false;
    int blades = 0;
    bool highGear = false;
    bool sprinting = false;
    bool sliding = false;
    bool holstered = false;
    bool chamberActive = false;
    std::string_view chamberWeapon;
    int headhunterAmmo = 0;
    int tourdeforceAmmo = 0;
    bool fireBlocked = false;
    std::string_view abilityWeapon;
};

enum class AbilityWeaponRequest : std::uint8_t { none, bladeStorm, chamberHeadhunter, chamberTourdeForce };

// Output of the pre-movement ability tick.
struct AbilityStep {
    bool forceSlide = false;
    bool blockFire = false;
    bool blockJump = false;
    bool forceCrouch = false;
    double gravityScale = 1;
    double runSpeedMultiplier = 1;
    double runSpeedOverride = -1;
    GlideForce glide;
    AbilityWeaponRequest weapon = AbilityWeaponRequest::none;
    std::vector<AbilityEvent> events;
};

// Tanked before movement. `player` may be mutated (velocity, grounded); the caller then
// runs movement with the returned modifiers. `previousGrounded` is the contact state
// from the prior tick, which matches upstream's pre-movement reads.
[[nodiscard]] AbilityStep ability_before_movement(
    AbilityState& state, const AbilityRules& rules, std::int64_t tick,
    const AbilityInput& input, const MovementInput& movement, PlayerState& player,
    bool previousGrounded, bool hitWall, Vec3 wallNormal, double floorDistance,
    double weaponRunSpeed);

// Runs after movement and collision. Detects dash wall stops and glide blocks, and
// advances phase timers that upstream applies after the movement step.
void ability_after_movement(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
                            const AbilityInput& input, const PlayerState& player,
                            bool hitWall, Vec3 wallNormal, std::vector<AbilityEvent>& events);

// Applies kill-triggered recharge. `kills` is this tick's confirmed kill count.
void ability_on_kill(AbilityState& state, const AbilityRules& rules, int kills,
                     std::vector<AbilityEvent>& events);

[[nodiscard]] AbilityView ability_view(const AbilityState& state, const AbilityRules& rules,
                                       std::int64_t tick);

// Convenience for a player simulation driven by a button bitfield (Duel bot). Ability
// bits sit above the movement bits so a Duel bot can emit them without a new protocol.
inline constexpr std::uint32_t abilityButtonC = 1u << 8;
inline constexpr std::uint32_t abilityButtonQ = 1u << 9;
inline constexpr std::uint32_t abilityButtonE = 1u << 10;
inline constexpr std::uint32_t abilityButtonX = 1u << 11;
inline constexpr std::uint32_t abilityButtonAlternate = 1u << 12;
inline constexpr std::uint32_t abilityButtonFire = 1u << 13;

[[nodiscard]] AbilityInput ability_input_from_buttons(std::uint32_t buttons,
                                                     std::uint32_t previousButtons);

} // namespace av::sim
