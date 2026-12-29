#pragma once

#include "av/core/melee_motion.hpp"
#include "av/sim/movement.hpp"

#include <array>
#include <algorithm>
#include <limits>
#include <memory>
#include <optional>

namespace av::sim {

enum class HitZone { head, body, legs };

struct DamageBand {
    double endMeters;
    std::array<double, 3> damage;
};

struct Penetration {
    double stopping = 0;
    double power = 0;
};

struct ZoomLevel {
    double magnification = 1;
    double viewmodelFovDegrees = 0;
    bool scoped = false;
};

struct WeaponDefinition;

// tools/patch-scope-zoom2.cjs:35 and app/site/next/js/OkAdunfX.js:540 @91eb5be.
[[nodiscard]] inline int scope_click_zoom(int current, int levels, bool key_only,
                                          double now, double& opened_at)
{
    if (levels <= 0) return 0;
    if (!key_only && current == 1 && levels > 1 && now - opened_at < .2) return current;
    const int next = key_only ? (current > 0 ? 0 : 1) : (current + 1) % (levels + 1);
    if (next == 1) opened_at = now;
    return next;
}

[[nodiscard]] inline int scope_second_zoom(int current, int levels, bool toggle)
{
    if (levels <= 0) return 0;
    const int target = std::min(2, levels);
    return toggle && current == target ? 0 : target;
}

// semi-auto-v2: trigger rules read from the game files (FiringTriggerInputs and
// AutoPrimaryRefireDelay on each gun blueprint, inherited from Guns/_Core/Gun = WentDown+IsDown,
// Gun_Zoomable and Gun_Sniper = WentDown only). Semi-auto guns fire on the press; with a held
// refire delay, keeping the trigger down fires again after that many seconds (slower than clicking).
struct TriggerRule {
    bool semiAuto = false;
    double heldRefireSeconds = 0; // 0 = holding never fires again
};

[[nodiscard]] inline TriggerRule trigger_rule(std::string_view id) noexcept
{
    if (id == "classic" || id == "ghost" || id == "bandit") return {true, .24};   // BasePistol, Luger, Compact
    if (id == "sheriff" || id == "headhunter") return {true, .46};                // RevolverPistol, Gun_Deadeye_Q_Pistol
    if (id == "guardian") return {true, .33};                                     // DMR (hip and zoom)
    if (id == "shorty" || id == "bucky" || id == "marshal" || id == "outlaw" ||
        id == "operator" || id == "tourdeforce") return {true, 0};                // Slim, PumpShotgun, snipers
    return {};                                                                    // IsDown: automatic
}

// replay-rules-v1 (19 Dec 2026): a recorded run only plays back right under the rules it was played
// with. Raise this whenever a change alters how a round plays, and keep the old way for lower numbers.
// 1: up to 1.6.1 (recordings without a number). 2: player-hit-slow-v1 and exact-fire-v1.
// 3: jett-dash-dodge-v1.
inline constexpr int round_rules_version = 3;

class WeaponRules {
public:
    [[nodiscard]] static WeaponRules load(const std::filesystem::path& weapons,
                                          const std::filesystem::path& movement,
                                          int rulesVersion = round_rules_version);
    [[nodiscard]] const WeaponDefinition& weapon(std::string_view id) const;
    [[nodiscard]] double penetration_budget(Penetration profile) const;
    [[nodiscard]] double penetration_cost(unsigned surface, double meters) const;
    [[nodiscard]] double penetration_damage(Penetration profile, double used) const;
    [[nodiscard]] double surface_merge_meters() const;

    struct Data;

private:
    explicit WeaponRules(std::shared_ptr<const Data> data) : data_(std::move(data)) {}
    std::shared_ptr<const Data> data_;
};

struct WeaponDefinition {
    std::string id;
    double runSpeed = 0;
    int magazineSize = 0;
    int reserveAmmo = 0;
    double reloadSeconds = 0;
    double fireRate = 0;
    double zoomFireRate = 0;
    bool exactFire = false; // exact-fire-v1
    double zoomMoveRatio = 1;
    double zoomInSeconds = 0;
    double zoomOutSeconds = 0;
    double successiveZoomSeconds = 0;
    double zoomLockSeconds = 0;
    bool unscopeAfterShot = false;
    bool canFire = false;
    // Upstream aim-viewmodel equip: readySeconds gates firing, the clip only drives the pose.
    double equipReadySeconds = 0;
    std::vector<ZoomLevel> levels;
    std::vector<DamageBand> damage;
    Penetration penetration;

    struct Model;
    std::shared_ptr<const Model> model;
};

// One stream per round. Upstream forks the shot stream separately from actor/spawner RNG.
class ShotRandom {
public:
    explicit ShotRandom(std::uint32_t roundSeed);
    double next();

private:
    std::uint32_t state_;
};

enum class WeaponEase { linear, quadraticIn, quadraticOut, quadraticInOut, immediate };

struct WeaponInterpolation {
    double start = 0;
    double target = 0;
    double remaining = 0;
    double duration = 0;
    WeaponEase ease = WeaponEase::linear;
};

struct WeaponDecay {
    double value = 0;
    double time = 0;
};

struct SprayState {
    WeaponInterpolation progress, spread, pitch, yaw, switchChance, yawSign;
    WeaponDecay pitchScale, yawScale;
    double time = 0;
    double bank = 0;
    double recovery = 0;
};

struct WeaponShotBurst {
    std::int64_t last_tick{-1};
    std::int64_t first_tick{-1};
    std::int64_t interval_ticks{};
    unsigned index{};
    bool heavy{};
    // muzzle-port-v1 (aimval 43c1487): shot-time ADS and spread pick the muzzle flash system.
    bool zoomed{};
    float spread_degrees{};
    float firing_degrees{};
    // ads-recoil-v1: graph-runtime.mjs lastShotRecovery = u(gun.recovery, shadow progress target),
    // the hip model's recovery seconds at the shot. Visual only.
    float recovery_seconds{};
};

struct MeleeEvent {
    std::int64_t tick{-1};
    std::int64_t light_tick{std::numeric_limits<std::int64_t>::lowest() / 2};
    std::int64_t heavy_tick{std::numeric_limits<std::int64_t>::lowest() / 2};
    unsigned combo{};
    bool heavy{};
    bool inspect{};
    bool transform{};
    av::melee::NaruForm from{av::melee::NaruForm::katana};
    av::melee::NaruForm form{av::melee::NaruForm::katana};
};

// port: app/site/next/js/OkAdunfX.js:948 (window.__aimNaru) @91eb5be
struct NaruKamiState {
    av::melee::NaruForm form{av::melee::NaruForm::katana};
    std::int64_t committed_tick{-1};
    bool was_melee{false};
    bool keeps{false}; // knife-forms-v1: the shape stays when the knife is put away
};

struct WeaponState {
    std::int64_t tick = 0;
    std::int64_t lastFireTick = std::numeric_limits<std::int64_t>::lowest() / 2;
    // exact-fire-v1: when the last shot was due, in ticks with the fraction (Vandal and Phantom).
    double lastFireAt = -1e15;
    WeaponShotBurst viewmodel_burst;
    MeleeEvent melee;
    NaruKamiState naru;
    std::int64_t reloadEndTick = 0;
    std::int64_t reloadRoundEndTick = 0; // next magazine or individual round insertion
    double reloadDurationSeconds = 0;
    bool reloadEmpty = false;
    bool reloadPerRound = false;
    std::int64_t zoomUnlockTick = 0;
    std::int64_t equipReadyTick = 0; // Firing waits for this tick after an equip.
    int magazine = 0;
    int burstRemaining = 0;
    int zoomLevel = 0;
    bool firedThisPress = false;
    double adsAmount = 0;
    double zoomMagnification = 1;
    double zoomFrom = 1;
    double zoomTarget = 1;
    double zoomAmount = 1;
    double zoomDuration = 0;
    double lastRun = -1;
    double runStart = -1;
    WeaponDecay movementHip, movementZoom;
    double movementError = 0;
    double landingTime = -1;
    double landingSpeed = 0;
    bool wasGrounded = true;
    unsigned stance = 0;
    SprayState hip, zoom;
    ViewAngles shotRecoil{}, cameraRecoil{}; // Radians.
};

struct WeaponInput {
    unsigned meleeSwingCount = 3;
    bool fire = false;
    bool reload = false;
    bool alternate = false; // Edge.
    bool inspect = false; // Edge.
    bool inspectHeld = false;
    bool naruKami = false;
    std::array<double, 2> formSwap{}; // av::melee::Forms::swap, 0: a knife with one shape
    bool kuronamiMelee = false;
    bool holdFire = true;
    bool limitedAmmo = true; // Upstream drills can opt into unlimited ammo.
    bool perfectAccuracy = false;
    bool movable = true;
    bool blocked = false;
    bool crouchHeld = false;
    std::optional<double> ropeSpeed;
    std::optional<double> landingSpeed; // Speed before movement clears vertical velocity.
    std::optional<unsigned> taggedStance;
    double taggedSpeed = 0;
};

struct ShotPellet {
    Vec3 direction{};
    double angleSample = 0; // Bucky's secondary cone is aimed along the lead pellet.
    double radiusSample = 0;
};

struct WeaponShot {
    Vec3 origin{};
    double spreadDegrees = 0;
    double firingDegrees = 0;
    std::array<ShotPellet, 16> pellets{};
    std::size_t pelletCount = 0;
    bool buckyAlternate = false;
    bool knifeBurst = false;
};

[[nodiscard]] WeaponState equip_weapon(const WeaponDefinition& weapon);
// Apply an optional zoom request before mouse look and movement. Levels start at 1.
void update_weapon_zoom(WeaponState& state, const WeaponDefinition& weapon,
                        std::optional<int> level = {});
[[nodiscard]] double weapon_sensitivity(const WeaponState& state, const WeaponDefinition& weapon,
                                        double adsMultiplier = 1, double scopedMultiplier = 1);
// Look scale for this frame. A zoom level the player has just asked for counts from the frame
// the key is read, not from the next sim tick (upstream applies it on the input frame).
[[nodiscard]] double look_sensitivity(const WeaponState& state, const WeaponDefinition& weapon,
                                      std::optional<int> requestedZoom,
                                      double adsMultiplier = 1, double scopedMultiplier = 1);
[[nodiscard]] double weapon_movement_ratio(const WeaponState& state,
                                           const WeaponDefinition& weapon);
// Step after movement, once per sim tick. The caller supplies the post-movement eye pose.
[[nodiscard]] std::optional<WeaponShot> step_weapon(
    WeaponState& state, const WeaponDefinition& weapon, const WeaponInput& input,
    const PlayerState& player, Vec3 eye, ShotRandom& random);
void refill_weapon_on_kill(WeaponState& state, const WeaponDefinition& weapon,
                           const WeaponShot& shot);

[[nodiscard]] double weapon_damage(const WeaponDefinition& weapon, HitZone zone, double meters);

}
