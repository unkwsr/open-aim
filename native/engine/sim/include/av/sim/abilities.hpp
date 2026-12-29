#pragma once

#include "av/sim/movement.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <nlohmann/json_fwd.hpp>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

class ProjectileWorld;

// upstream-pick-5c298f3: port: app/site/next/js/CnrSARj_.js:26 (CA, oP, YQ) @91eb5be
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

enum class AgentId : std::uint8_t { none, jett, neon, chamber, reyna, iso, raze, cypher, smonk,
    hush };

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

// agent-kits-v1: port: app/site/local/reyna-kit.mjs (reynaTuning)
struct ReynaRules {
    double orbSeconds;
    double orbSearchMeters;
    double orbHeightMeters;
    int devourCharges;
    double devourHeal;
    double devourSeconds;
    double losGraceSeconds;
    double overhealMax;
    double overhealSustainSeconds;
    double overhealDecayPerSecond;
    double dismissSeconds;
    double dismissRecoverySeconds;
    double dismissReleaseAfterSeconds;
    double empressSeconds;
    double empressCastSeconds;
    double empressAutoHeal;
    double empressAutoHealSeconds;
    double fastEquipRatio;
    double gunBackSeconds;
};

// agent-kits-v1: port: app/site/local/iso-kit.mjs (isoTuning)
struct IsoRules {
    double focusSeconds;
    double castSeconds;
    double orbSeconds;
    double orbHitRadius;
    double orbSize;
    double orbMinMeters;
    double orbMaxMeters;
    double victimHeight;
    double angleRange;
    int extraAngles;
    double angleInterval;
    double centerProbability;
    int charges;
    int killsToRecharge;
};

// agent-kits-v1: port: app/site/local/raze-kit.mjs (razeKitTuning) + raze-intercept/tuning.mjs
struct RazeRocketSpeedKey {
    double time = 0;
    double value = 0; // m/s
    bool cubic = false;
    double arrive = 0; // m/s^2
    double leave = 0; // m/s^2
};

struct RazeRules {
    int charges;
    double throwSpeed;
    double throwGravity;
    double throwArcDeg;
    double throwOffset;
    double throwInherit;
    double radius;
    double unequipDelay;
    double throttle;
    double armSeconds;
    double satchelLife;
    double blastRadius;
    double damageInner;
    double damageBase;
    double damageMin;
    double forceSeconds;
    double strength;
    double horizontal;
    double knockUp;
    double knockUpFadeHeight;
    double equipSeconds;
    double quickEquipSeconds;
    double ultSeconds;
    double fireSeconds;
    double afterFireSeconds;
    double timeoutSeconds;
    double ultStrength;
    double ultKnockUp;
    double ultForceSeconds;
    double rocketLife;
    double rocketInner;
    double rocketRadius;
    double rocketMax;
    double rocketMin;
    double runSpeed;
    double capsuleHalf;
    double capsuleRadius;
    std::vector<RazeRocketSpeedKey> rocketSpeed;
};

struct CypherRules {
    int trapwireCharges;
    double trapwireEquipSeconds;
    double trapwireChannelSeconds;
    double trapwireRecoverySeconds;
    double trapwireUnequipSeconds;
    double trapwireRange;
    double trapwireMaxLength;
    double trapwireMinLength;
    double trapwireArmSeconds;
    double trapwireHealth;
    double trapwireTriggerRadius;
    double trapwireStealthRadius;
    double trapwireTetherSeconds;
    double trapwireSlowFactor;
    double trapwireMaxTetherLength;
    double trapwireZapDamage;
    double trapwireZapDuration;
    double trapwireRearmSeconds;
    double trapwirePickupDistance;
    int cageCharges;
    double cageThrowSpeed;
    double cageGravity;
    double cageBounciness;
    double cageFriction;
    double cageStopSpeed;
    double cageStopFloorDeg;
    double cageUnequipSeconds;
    double cageRadius;
    double cageHeight;
    double cageDeploySeconds;
    double cageSustainSeconds;
    double cageContractSeconds;
    double cageActivateConeDeg;
    int cameraCharges;
    double cameraEquipSeconds;
    double cameraChannelSeconds;
    double cameraRecoverySeconds;
    double cameraUnequipSeconds;
    double cameraRange;
    double cameraMaxHeightDiff;
    double cameraHealth;
    double cameraStealthRadius;
    double cameraPickupDistance;
    double cameraPickupCooldown;
    double cameraDestroyCooldown;
    double dartCooldown;
    double dartSpeed;
    double dartRadius;
    double dartPingInterval;
    double dartAssistSeconds;
};

// hush-kit-v1: Flow (C), Flashbulb (Q), Displacement (E), Suspension (X). upstream.json
// "abilities.hush" says which values are published and which are estimates.
// Linear between the keys, flat outside them.
[[nodiscard]] double sample_curve(const std::vector<std::array<double, 2>>& curve, double at);

struct HushRules {
    using Curve = std::vector<std::array<double, 2>>;
    bool available = false; // false when the ruleset has no "hush" block: Hush is not offered then
    int killsToRecharge = 2;

    double flowWindupSeconds, flowHandsSeconds, flowJumpCheckSeconds, flowTraceDistance;
    double flowDriveSeconds, flowSpeed, flowAccel, flowLiftSpeed, flowMaxClimbSpeed, flowMaxUpSpeed;
    double flowSideDamping, flowBlockedSpeedScale;
    Curve flowSpeedCurve, flowLiftCurve, flowGravityCurve; // over the seconds of the dash

    double diceEquipSeconds, diceThrowUnequipSeconds, diceRedirectUnequipSeconds;
    double diceThrowSpeed, diceThrowArcDeg, diceGravity, diceBounciness, diceFriction, diceStopSpeed;
    double diceFuseSeconds, diceHoverSeconds, diceRadius, diceSentSpeed, diceAimScale;
    // [0] Flashbulb, [1] Displacement. "Held" is a die prepared with the right button.
    std::array<double, 2> diceSentSeconds, diceHeldSentSeconds, diceSetback, diceAimRange;
    std::array<std::array<double, 2>, 2> diceHeldAimRange;

    double flashWindupSeconds, flashBlindSeconds, flashMinShare;
    Curve flashDistanceCurve, flashPitchCurve, flashYawCurve; // meters, degrees off, degrees off

    double pullWindupSeconds, pullRadius, pullSeconds, pullSpeed, pullCenterDistance, pullSideMove;
    Curve pullBackMove; // by her run speed: how much of walking away from the middle counts
    double pullSlamDistance, pullBumpGap, pullTagSeconds, pullTagMoveScale;
    double concussSeconds;
    Curve concussMoveCurve, concussRateCurve; // over the share of concussSeconds

    double ultEquipSeconds, ultReequipSeconds, ultSeconds, ultTravelSeconds, ultCommitSeconds;
    double ultSpeed, ultSpeedRecovery, ultGravity, ultTurnRate, ultTurnDegPerSec;
    double ultOrbRadius, ultHitRadius, ultRadius;
    double ultWallDistance, ultWallProbeRadius, ultWallNormalShare, ultWallSpeedScale;
    Curve ultSpeedByAngle; // near a wall: degrees off the crosshair, share of ultSpeed
    double ultLiftSeconds, ultLiftHeight, ultLiftMaxStep;
    Curve ultLiftCurve; // seconds, share of the way up
    double ultUnequipSeconds, ultTimeoutUnequipSeconds;
};

struct AbilityRules {
    bool enabled = true;
    JettRules jett;
    NeonRules neon;
    ChamberRules chamber;
    ReynaRules reyna;
    IsoRules iso;
    RazeRules raze;
    CypherRules cypher;
    HushRules hush;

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
    int bladeThrowIndex = 0;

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

    // Reyna (agent-kits-v1: reyna-kit.mjs reynaFields).
    struct SoulOrb {
        std::uint64_t id = 0;
        Vec3 position{};
        std::int64_t untilTick = 0;
    };
    std::vector<SoulOrb> reOrbs;
    int reCharges = 2;
    bool reHealActive = false;
    Vec3 reHealPos{};
    std::int64_t reHealUntil = 0;
    std::int64_t reHealLostAt = -1;
    double reOverheal = 0;
    std::int64_t reOverhealUntil = -1;
    std::int64_t reDismissAt = -1;
    std::int64_t reDismissUntil = 0;
    std::int64_t reRecoveryUntil = 0;
    std::int64_t reEmpressUntil = 0;
    std::int64_t reEmpressCastUntil = 0;
    std::int64_t reAutoHealUntil = 0;
    double reAutoHealLeft = 0;
    std::int64_t reDevourAt = -1;
    std::int64_t reEmpressAt = -1;
    bool reEquipPending = false;
    std::int64_t reEquipFastAt = -1;
    double reHealth = 100; // Mirrored when caller does not supply playerHealth.

    // Iso (agent-kits-v1: iso-kit.mjs isoFields).
    struct IsoOrb {
        std::uint64_t id = 0;
        Vec3 position{};
        std::int64_t untilTick = 0;
    };
    int isoCharges = 1;
    int isoKills = 0;
    std::int64_t isoFocusAt = -1;
    std::int64_t isoFocusUntil = -1;
    bool isoShield = false;
    std::int64_t isoShieldAt = -1;
    std::int64_t isoBreakAt = -1;
    std::vector<IsoOrb> isoOrbs;
    std::uint64_t isoOrbN = 0;
    std::int64_t isoCastUntil = -1;

    // Raze (agent-kits-v1: raze-kit.mjs razeFields).
    struct RazeSatchel {
        std::uint64_t id = 0;
        std::int64_t born = 0;
        Vec3 position{};
        Vec3 velocity{};
        Vec3 normal{0, 1, 0};
        bool stuck = false;
        std::int64_t stuckAt = 0;
        bool armed = false;
    };
    struct RazeRocket {
        std::uint64_t id = 0;
        std::int64_t born = 0;
        double age = 0;
        Vec3 position{};
        Vec3 direction{};
    };
    struct RazeMod {
        bool ult = false; // false = Q satchel, true = X rocket
        std::int64_t at = 0;
    };
    int rzCharges = 2;
    std::optional<RazeSatchel> rzSat;
    std::optional<RazeRocket> rzRocket;
    std::int64_t rzThrowAt = -1;
    std::int64_t rzBoomAt = -1;
    std::vector<RazeMod> rzMods;
    std::int64_t rzUntil = -1;
    std::int64_t rzEquipAt = -1;
    bool rzQuick = false;
    std::int64_t rzFireAt = -1;
    std::int64_t rzAwayAt = -1;
    bool rzHeld = false;
    std::uint64_t rzN = 0;
    bool rzBack = false;
    std::int64_t rzPressAt = -1;
    std::int64_t rzUltAt = -1;
    bool rzUltUsed = false;
    std::optional<Vec3> rzRocketBoom;
    std::int64_t rzRocketBoomTick = -1;
    std::optional<Vec3> rzSatchelBoom;
    std::int64_t rzSatchelBoomTick = -1;
    bool rzSatchelBoomArmed = false; // studio-take-native-v1: armed state of the last satchel blast.

    // Cypher (Gumshoe) C Trapwire, Q Cyber Cage, E Spycam (no ultimate).
    struct CypherTrapwire {
        std::uint64_t id = 0;
        Vec3 a{}, b{};
        Vec3 normalA{0, 1, 0};
        std::int64_t bornTick = 0;
        std::int64_t armedAtTick = 0;
        std::int64_t triggeredAtTick = -1;
        std::uint32_t triggeredBotId = 0;
        std::int64_t zappedAtTick = -1;
        std::int64_t rearmAtTick = -1;
        double health = 20.0;
        bool active = true;
    };
    struct CypherCage {
        std::uint64_t id = 0;
        Vec3 position{}, velocity{};
        bool landed = false;
        bool activated = false;
        std::int64_t bornTick = 0;
        std::int64_t activateTick = -1;
    };
    struct CypherCamera {
        bool active = false;
        Vec3 position{};
        Vec3 normal{0, 0, 1};
        double baseYaw = 0;
        double basePitch = 0;
        double yaw = 0;
        double pitch = 0;
        std::int64_t bornTick = 0;
        double health = 1.0;
    };
    struct CypherDartPing {
        std::uint32_t botId = 0;
        std::int64_t taggedTick = 0;
        std::int64_t nextPingTick = 0;
        std::int64_t lastPingTick = -1;
        int pingsRemaining = 0;
    };
    int cyTrapCharges = 2;
    int cyCageCharges = 2;
    std::int64_t cyCamCooldownUntilTick = -1;
    int cyEquipping = 0; // 0 none, 1 trapwire, 3 camera
    std::int64_t cyEquipAtTick = -1;
    std::int64_t cyEquipReadyTick = -1;
    std::int64_t cyHandsFreeTick = -1;
    bool cyCamPossessed = false;
    std::int64_t cyDartCooldownUntilTick = -1;
    std::int64_t cyDartShotTick = -1;
    Vec3 cyDartShotFrom{}, cyDartShotTo{};
    std::int64_t cyCageThrowAt = -1;
    std::int64_t cyTrapPlaceAt = -1;
    std::int64_t cyCamPlaceAt = -1;
    bool cyTrapPreviewAim = false;
    bool cyTrapPreviewValid = false;
    Vec3 cyTrapPreviewA{}, cyTrapPreviewB{};
    bool cyCamPreviewAim = false;
    bool cyCamPreviewValid = false;
    Vec3 cyCamPreviewPos{}, cyCamPreviewNormal{0, 0, 1};
    std::vector<CypherTrapwire> cyTraps;
    std::vector<CypherCage> cyCages;
    CypherCamera cyCam;
    std::vector<CypherDartPing> cyDartPings;
    std::uint64_t cyNextId = 1;

    // Hush (hush-kit-v1). Dice: [0] Flashbulb (Q), [1] Displacement (E).
    enum class HushDiePhase : std::uint8_t { none, thrown, held, directed, windup };
    struct HushDie {
        HushDiePhase phase = HushDiePhase::none;
        std::int64_t since = 0;
        Vec3 position{}, velocity{};
        double sentSeconds = 0; // how long it still flies once sent
        // Thrown: where the second press would send it, and how far along a wall stops it (-1: nothing does).
        Vec3 guide{};
        double guideWall = -1;
    };
    struct HushOrb {
        Vec3 position{}, velocity{};
        std::int64_t born = 0;
    };
    struct HushBurst {
        Vec3 position{};
        std::int64_t tick = -1;
    };
    enum class HushFlowPhase : std::uint8_t { none, windup, dash };
    int huFlowCharges = 1;
    std::array<int, 2> huDiceCharges{1, 1};
    int huUltCharges = 1;
    int huKills = 0;
    HushFlowPhase huFlow = HushFlowPhase::none;
    std::int64_t huFlowSince = -1;
    Vec3 huFlowAnchor{};              // the point in the world she aims the dash at
    Vec3 huFlowFrom{}, huFlowWay{};   // where her body started the dash, and its fixed direction
    std::int64_t huFlowHandsUntil = -1;
    bool huFlowJumpChecked = false;
    std::array<HushDie, 2> huDice{};
    int huEquip = 0; // 0 none, 1 Flashbulb, 2 Displacement, 3 Suspension
    std::int64_t huEquipAt = -1;
    std::int64_t huUltUntil = -1; // Suspension in the hands or put away, not fired yet
    std::optional<HushOrb> huOrb;
    std::int64_t huHandsFreeTick = -1;
    bool huWaitRelease = false; // the click that cast must not also fire the gun
    bool huFireLast = false;
    int huQueued = 0; // pressed while still equipping: 1 fire, 2 alternate, played once she is ready
    std::int64_t huPullUntil = -1; // Hush is caught by her own Displacement
    Vec3 huPullTo{};
    bool huPullDone = false; // she reached the middle or a wall, but others can still hit her
    std::int64_t huPullTagUntil = -1;
    std::int64_t huConcussUntil = -1;
    std::array<HushBurst, 3> huBursts{}; // last flash, pull and lift, for the effects
    std::int64_t huFlowDashAt = -1;
    // What her hands did last, for their clips. Equipping is huEquip and huEquipAt.
    enum class HushAct : std::uint8_t { none, flow, dash, toss, hold, redirect, fire, pop };
    HushAct huAct = HushAct::none;
    int huActDie = 0; // toss, hold, redirect: 0 Flashbulb, 1 Displacement
    std::int64_t huActAt = -1;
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
    int bladeThrowIndex = 1;
    bool bladeBurst = false;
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
    // ability-ring-v1: the HUD ring around the E slot, 0..1, < 0 = no ring.
    // Jett: OkAdunfX.js tailwind.ring (priming fills up, primed counts down; warn = last 3 s).
    // Neon: neon-hud.mjs (equip progress while High Gear is on but not yet sprinting).
    float tailwindRing = -1.f;
    bool tailwindRingWarn = false;
    float highGearRing = -1.f;

    // Reyna (agent-kits-v1: reyna-hud.mjs / reyna-kit.mjs).
    int reynaCharges = 0;
    bool reynaDevouring = false;
    bool reynaDismissing = false;
    float reynaDismissSeconds = 0.f;
    double reynaHealth = 100;
    double reynaOverheal = 0;
    int reynaOrbCount = 0;
    float reynaSoonestOrbSeconds = 0.f;
    std::vector<AbilityState::SoulOrb> reynaOrbs;
    bool reynaHandsBusy = false;
    std::int64_t reynaDevourAt = -1;
    std::int64_t reynaDismissAt = -1;
    std::int64_t reynaDismissUntil = 0;
    Vec3 reynaHealPos{};

    // Iso (agent-kits-v1: iso-hud.mjs / iso-kit.mjs).
    int isoCharges = 0;
    int isoKills = 0;
    int isoKillsToRecharge = 2;
    float isoFocusSeconds = 0.f;
    float isoFocusTotalSeconds = 12.f;
    bool isoShield = false;
    bool isoHandsBusy = false;
    std::int64_t isoCastAt = -1;
    int isoOrbCount = 0;
    std::vector<AbilityState::IsoOrb> isoOrbs;

    // Raze (agent-kits-v1: raze-kit.mjs razeSnapshot).
    int razeCharges = 0;
    bool razeLauncher = false;
    float razeUltSeconds = 0.f;
    bool razeHandsBusy = false;
    bool razeSatchelActive = false;
    bool razeSatchelArmed = false;
    bool razeUltUsed = false;
    std::int64_t razeThrowAt = -1;
    std::int64_t razeEquipAt = -1;
    bool razeQuick = false;
    std::int64_t razeFireAt = -1;
    std::optional<Vec3> razeSatchelPos;
    std::optional<Vec3> razeRocketPos;
    std::optional<Vec3> razeSatchelBoomPos;
    std::int64_t razeSatchelBoomTick = -1;
    std::optional<Vec3> razeRocketBoomPos;
    std::int64_t razeRocketBoomTick = -1;

    // Cypher.
    int cypherTrapCharges = 0;
    int cypherCageCharges = 0;
    bool cypherCamReady = false;
    bool cypherCamPlaced = false;
    bool cypherCamPossessed = false;
    float cypherCamCooldownSeconds = 0.f;
    float cypherCamDartCooldownSeconds = 0.f;
    bool cypherHandsBusy = false;
    int cypherEquipping = 0;
    std::int64_t cypherEquipAt = -1;
    std::int64_t cypherCageThrowAt = -1;
    std::int64_t cypherTrapPlaceAt = -1;
    std::int64_t cypherCamPlaceAt = -1;
    Vec3 cypherCamPos{};
    double cypherCamYaw = 0;
    double cypherCamPitch = 0;

    // Hush.
    bool hushHandsBusy = false;
    int hushEquipping = 0;
    int hushFlowCharges = 0;
    bool hushFlowActive = false;
    float hushFlowRing = -1.f; // 0..1 until the dash starts
    std::array<int, 2> hushDiceCharges{};
    std::array<bool, 2> hushDiceOut{};     // thrown or held, a press sends it to the crosshair
    int hushUltCharges = 0;
    bool hushUltOut = false;
    float hushUltSeconds = 0.f;
};

enum class AbilityWeaponRequest : std::uint8_t { none, bladeStorm, chamberHeadhunter, chamberTourdeForce };

// Output of the pre-movement ability tick.
struct AbilityStep {
    bool forceSlide = false;
    bool blockFire = false;
    bool blockAlternate = false; // right-click taken by the ability this tick (Neon slide press)
    bool blockJump = false;
    bool forceCrouch = false;
    double gravityScale = 1;
    double runSpeedMultiplier = 1;
    double accelMultiplier = 1;
    double runSpeedOverride = -1;
    std::optional<double> aboveMaxDecay; // how fast speed above the run speed fades (Hush's dash: not at all)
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

// agent-kits-v1: Reyna kit helpers matching app/site/local/reyna-kit.mjs and CnrSARj_.js.
struct ReynaMovementMod {
    double speed = 1;
    double acceleration = 1;
};

void reyna_on_kill(AbilityState& state, const AbilityRules& rules, std::uint64_t actorId,
                   Vec3 actorPos, std::int64_t tick, std::vector<AbilityEvent>& events);
void reyna_damage(AbilityState& state, const AbilityRules& rules, double damage,
                  double& playerHealth, std::int64_t tick);
[[nodiscard]] bool reyna_protected(const AbilityState& state, std::int64_t tick);
[[nodiscard]] bool reyna_hands_busy(const AbilityState& state, std::int64_t tick);
[[nodiscard]] bool reyna_fire_blocked(const AbilityState& state, const AbilityRules& rules,
                                      std::int64_t tick);
[[nodiscard]] ReynaMovementMod reyna_movement(const AbilityState& state, const AbilityRules& rules,
                                              std::int64_t tick);
void step_reyna(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
                bool devourPressed, bool dismissPressed, Vec3 eye,
                const std::function<bool(Vec3, Vec3)>& sight, double& playerHealth,
                std::vector<AbilityEvent>& events);

// agent-kits-v1: Iso Double Tap helpers matching app/site/local/iso-kit.mjs.
struct IsoShotRay {
    Vec3 origin{};
    Vec3 direction{};
    bool hitActor = false;
    bool hasHitPoint = false;
    Vec3 hitPoint{};
};

struct IsoKillTarget {
    std::uint64_t actorId = 0;
    Vec3 position{};
};

void step_iso(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
              bool activatePressed, double playerHealth, std::vector<AbilityEvent>& events);
[[nodiscard]] bool iso_hands_busy(const AbilityState& state, std::int64_t tick);
[[nodiscard]] bool iso_focused(const AbilityState& state, std::int64_t tick);
[[nodiscard]] bool iso_absorb(AbilityState& state, std::int64_t tick, double damage);
// Returns indices into `shots` that popped an orb without hitting an actor (`isoOrb` tag).
std::vector<std::size_t> iso_after_tick(
    AbilityState& state, const AbilityRules& rules, std::int64_t tick,
    std::span<const IsoShotRay> shots, std::span<const IsoKillTarget> kills, Vec3 eye,
    const std::function<bool(Vec3, Vec3)>& sight,
    const std::function<std::optional<double>(Vec3, Vec3, double)>& ray,
    std::vector<AbilityEvent>& events);

// agent-kits-v1: Raze Blast Pack (Q) and Showstopper (X) helpers matching app/site/local/raze-kit.mjs.
struct RazeRayHit {
    double t = 0;
    Vec3 normal{0, 1, 0};
};

struct RazeMoveMods {
    double accel = 1;
    double friction = 1;
    double braking = 1;
    double decay = 1;
};

[[nodiscard]] double raze_rocket_speed(const RazeRules& rules, double ageSeconds);
[[nodiscard]] bool raze_hands_busy(const AbilityState& state, const AbilityRules& rules,
                                   std::int64_t tick);
[[nodiscard]] bool raze_holster(AbilityState& state);
[[nodiscard]] std::optional<RazeMoveMods> raze_mods(const AbilityState& state,
                                                      const AbilityRules& rules, std::int64_t tick);
void step_raze(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
               bool qPressed, bool xPressed, bool fireHeld, bool limited,
               PlayerState& player, Vec3 eye,
               const std::function<std::optional<RazeRayHit>(Vec3, Vec3, double)>& ray,
               const std::function<void(Vec3, double radius, double inner, double maxDmg, double minDmg)>& hurt,
               std::vector<AbilityEvent>& events);

// Cypher (Gumshoe) C Trapwire, Q Cyber Cage, E Spycam helpers.
struct CypherBotTarget {
    std::uint32_t id = 0;
    Vec3 feet{};
    double height = 1.8;
    double radius = 0.42;
};

struct CypherBotEffect {
    std::uint32_t botId = 0;
    double speedMultiplier = 1.0;
    double damage = 0.0;
    bool revealed = false;
    bool concussed = false;
    std::optional<Vec3> pullTo;
};

[[nodiscard]] bool cypher_hands_busy(const AbilityState& state, std::int64_t tick);
[[nodiscard]] bool cypher_holster(AbilityState& state);
void step_cypher(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
                 bool cPressed, bool qPressed, bool ePressed,
                 bool firePressed, bool usePressed, bool weaponKeyPressed,
                 Vec3 eye, ViewAngles view,
                 const ProjectileWorld& world,
                 std::span<const CypherBotTarget> bots,
                 std::vector<CypherBotEffect>& botEffects,
                 std::vector<AbilityEvent>& events);

// Hush (hush-kit-v1). The kit moves its projectiles and reports what went off; DrillRound decides who
// is in range and in sight, because bots, smokes and the flash curves live there.
enum class HushBlastKind : std::uint8_t { flash, pull, lift };
struct HushBlast {
    HushBlastKind kind = HushBlastKind::flash;
    Vec3 position{};
};

[[nodiscard]] bool hush_hands_busy(const AbilityState& state, std::int64_t tick);
// How far Displacement throws a body off balance: true when a wall stands right behind it.
[[nodiscard]] bool hush_slammed(const HushRules& rules, Vec3 center, Vec3 to, double bodyRadius,
                                const ProjectileWorld& world);
void hush_concuss(AbilityState& state, const HushRules& rules, std::int64_t tick, std::vector<AbilityEvent>& events);
void hush_refill(AbilityState& state);
void step_hush(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
               const AbilityInput& input, const MovementInput& move, double runSpeed, bool limited,
               PlayerState& player, Vec3 eye, const ProjectileWorld& world,
               std::span<const CypherBotTarget> bots, std::vector<HushBlast>& blasts, AbilityStep& step);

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
