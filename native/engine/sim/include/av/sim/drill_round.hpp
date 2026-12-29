#pragma once

#include "av/sim/abilities.hpp"
#include "av/sim/drill_body.hpp"

#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace av::sim {

struct DrillBot {
    std::uint32_t id = 0;
    std::string_view templateId, spawnerId;
    const ActorBody* body = nullptr;
    Vec3 position{}, home{}, offset{};
    double yaw = 0;
    double scale = 1;
    double crouch = 0;
    double health = 0;
    double armor = 0;
    bool alive = true;
    bool visible = true;
    std::uint64_t bornTick = 0;
    bool armed = false, running = false, airborne = false, reloading = false;
    double pitch = 0;
    bool poseMoving = false, poseRunning = false;
    std::string_view moveDir = "forward";
    double walkTime = 0;
    Vec3 walkVelocity{};
    bool hasWalkVelocity = false;
    int airPhase = 0;
    double airTime = 0;
    // copycat-anim-native-v1 (BiMsX6Xn.js aimReplayMoves): recorded movement state of a copycat
    // (1 Neon sprint, 2 slide, 3 Jett dash, 4 Updraft, 5 glide, 6 satchel launch, 7 shift-walk,
    // 8 Dismiss, 9 Dismiss end, 10 Iso cast) and seconds since it started; 0 = none.
    int ccMs = 0;
    double ccMst = 0;
    // copycat-reyna-iso-native-v1
    bool ccDismiss = false;
    bool isoShield = false;
    // raze-bot-anim-v1 (raze-intercept.mjs bodyState / gunAnim): the COUNTER RAZE ULT bot's body
    // state, launcher shown, and the launcher's own clip (0 idle, 1 equip, 2 fire) and time.
    std::shared_ptr<const RazeAnim> razeAnim;
    bool razeLauncher = false;
    int razeGunClip = 0;
    double razeGunTime = 0;
    std::uint64_t shotSerial = 0;
};

[[nodiscard]] inline DrillBodies::Pose bot_pose(const DrillBot& bot)
{
    return {bot.position + bot.offset, bot.yaw, bot.scale, bot.crouch, bot.pitch,
            bot.walkTime, bot.poseMoving, bot.poseRunning, bot.walkVelocity,
            bot.hasWalkVelocity, bot.moveDir, bot.airPhase, bot.airTime, bot.ccMs, bot.ccMst, bot.razeAnim};
}

// raze-bot-fx-v1 (raze-intercept-display.mjs): what the COUNTER RAZE ULT bot's effects draw.
struct DrillRazeFx {
    struct Satchel { Vec3 position{}; std::uint32_t index = 0; bool armed = false, stuck = false; };
    struct Boom { Vec3 position{}; std::int64_t tick = -1; bool armed = false; };
    struct Rocket { Vec3 position{}, direction{}; std::int64_t born = -1; };
    std::uint32_t actorId = 0;
    int attempt = 0;
    std::vector<Satchel> satchels;
    std::vector<Boom> satchelBooms;
    std::optional<Rocket> rocket;
    std::optional<Boom> rocketBoom;
};

// bot-sounds-native-v1 (copycat-audio.mjs copycatSoundEvents, aim-audio/raze-intercept.mjs observe):
// one ability sound a bot made this tick. cue = aim-audio path without "-N" / ".wav" (a literal);
// variants = how many "-N" files to pick from (1 = no suffix); spatial false = heard flat (no position).
struct DrillBotSound {
    std::string_view cue;
    int variants = 1;
    Vec3 position{};
    double level = .4;
    bool spatial = true;
};

struct DrillSpawn {
    std::uint32_t id;
    std::string_view templateId;
    Vec3 position;
};

struct DrillEnemyShot {
    std::uint32_t id;
    bool hit;
    HitZone zone;
    double damage;
    double distance;
    double healthAfter;
    Vec3 origin{}, direction{};
    std::optional<PelletResult> trace;
    // Why a lethal shot missed: 1 the bot died or respawned while it was held,
    // 2 post-kill grace (openVaim 1.5.0 lethal-grace-v1 "traded").
    int traded = 0;
};

struct DrillHit {
    std::uint32_t id;
    HitZone zone;
    double damage;
};

// melee-hits-v1: port of CnrSARj_.js __aimMeleeTick (melee-attacks-v1 / melee-wall-v1). A knife
// swing lands 0.18 s after it starts: on the nearest humanoid bot in reach (actor set, point =
// blood spot), else on a wall within reach (wall set, point = mark spot), else nothing.
struct DrillMeleeHit {
    bool heavy = false;
    std::optional<std::uint32_t> actor;
    bool wall = false;
    Vec3 point{};
    Vec3 normal{};
    Vec3 direction{};
    bool backstab = false;
    double damage = 0;
};

// Anti-flash drills (M5.6). A cross bot throws a Phoenix curveball at a flash stop, and
// the blind depends on where the player is looking when it pops. Port of
// app/site/next/js/BiMsX6Xn.js (beautified 1063921-1065350, 249570-249900) @f74986c.
//
// A curve key matches upstream's `wa(n, e)` cubic sample: the incoming handle is the
// previous key's `leave` and the outgoing handle is the next key's `arrive`, both
// scaled by the span in seconds.
struct FlashCurveKey {
    double t = 0;
    double v = 0;
    double arrive = 0;
    double leave = 0;
    bool cubic = false;
};

struct FlashRules {
    double pop = 0.6;
    double maxBlind = 1.1;
    double minFraction = 0.0675;
    double minSeconds = 0.05;
    double turnAwayDegrees = 120;
    double throwHeight = 1.2;
    double occlusionMargin = 0.05;
    // A flash counts on the results screen when the player looks within this angle and
    // the blind lasts longer than minAffectedSeconds (BiMsX6Xn.js 249877 Z5).
    double blindedDegrees = 70;
    double minAffectedSeconds = 0.07425;
    std::vector<FlashCurveKey> yawCurve, pitchCurve;
    // Phoenix throw arc, `lo` and the LS/PS curves (BiMsX6Xn.js 249620, 249700).
    double arcSpeed = 14;
    double arcTimestep = 0.042857;
    double arcBendTime = 0.6;
    double arcUpDegrees = 6;
    std::array<std::array<double, 2>, 2> arcBend{{{0, -25}, {0.6, 90}}};
    std::array<std::array<double, 2>, 3> arcSpeedCurve{{{0, 1}, {0.5, 1}, {1, 0.7}}};

    [[nodiscard]] static FlashRules load(const nlohmann::json& drillRules);
};

struct DrillFlash {
    std::uint32_t id = 0;
    Vec3 source{};
    double seconds = 0;
    double yawDeg = 0, pitchDeg = 0, angleDeg = 0, fraction = 0;
    // "" for a blind, otherwise "occluded", "turned-away" or "below-threshold".
    std::string_view blocked;
    std::string agent = "phoenix"; // agent-flash-v1
};

struct DrillBlind {
    Vec3 source{};
    double from = -1;
    double until = -1;
    double seconds = 0;
    // The flash agent of the pop, for the whiteout look (web flash event `agent`).
    std::string agent;

    [[nodiscard]] bool active(double seconds) const { return until > seconds; }
    [[nodiscard]] double remaining(double seconds) const
    {
        return until > seconds ? until - seconds : 0;
    }
};

// A flash in flight, from the bot's hand to the detonation point.
struct DrillFlashThrow {
    std::uint32_t id = 0;
    Vec3 origin{};
    Vec3 target{};
    double thrownAt = 0;
    double detonateAt = 0;
    double yaw = 0;
    double scale = 1;
    bool right = true;
    std::string agent; // "phoenix", "kayo", "breach" and so on.
    // agent-flash-v1: the web shot (BiMsX6Xn.js V8). target is the aim point, boom the pop.
    Vec3 boom{};
    double teleAt = 0, endAt = 0;
    Vec3 normal{0, 1, 0};
    double swing = 0;
    bool hasRebound = false;
    Vec3 rebound{};
    bool fizzle = false;
    double brokenAt = -1;     // -1: not destroyed
    bool kUnder = false;
    double kBounce = -1;      // -1: no bounce
    std::vector<double> kpath; // Kayo flight, x y z every 0.05 s
    bool flashed = false;     // the pop blinded for more than 0.1 s (Zh `flashed`)
};

// agent-flash-v1: port of BiMsX6Xn.js cI (launch timings), J5 (flight point), $5 (blind),
// e8 (Reyna view cone) for the non-Phoenix flash agents.
struct FlashAgentLaunch {
    double tele = 0, pop = 0, end = 0;
    Vec3 boom{};
    double maxDuration = 0;
    bool fizzle = false;
};
[[nodiscard]] FlashAgentLaunch flash_agent_launch(std::string_view agent, Vec3 origin, Vec3 target,
                                                  Vec3 normal, double swing,
                                                  const Vec3* rebound);
[[nodiscard]] Vec3 flash_agent_point(const DrillFlashThrow& shot, double t);
[[nodiscard]] Vec3 flash_agent_point(std::string_view agent, Vec3 origin, Vec3 target, Vec3 normal,
                                     double swing, const Vec3* rebound, double t);
struct FlashBlindAgent {
    double seconds = 0, yawDeg = 0, pitchDeg = 0, angleDeg = 0, fraction = 0;
    std::string_view blocked;
};
[[nodiscard]] FlashBlindAgent flash_blind_agent(std::string_view agent, Vec3 eye, double yaw,
                                                double pitch, Vec3 source, bool blocked,
                                                double maxBlind);
[[nodiscard]] bool reyna_in_view(Vec3 eye, double yaw, double pitch, Vec3 source);
struct FlashViewAngles {
    double yawDeg = 0, pitchDeg = 0, angleDeg = 0, distance = 0;
};
[[nodiscard]] FlashViewAngles flash_view_angles(Vec3 eye, double yaw, double pitch, Vec3 source);

struct FlashBlindInput {
    Vec3 eye{};
    double yaw = 0;
    double pitch = 0;
    Vec3 source{};
    bool blocked = false;
};

struct FlashBlind {
    double seconds = 0;
    double yawDeg = 0, pitchDeg = 0, angleDeg = 0, fraction = 0;
    std::string_view blocked;
};

[[nodiscard]] FlashBlind flash_blind(const FlashRules& rules, const FlashBlindInput& input);
// hush-kit-v2: Flashbulb. The game multiplies its distance curve by the weaker of the yaw and pitch curves.
[[nodiscard]] double flash_blind_hush(const HushRules& rules, Vec3 eye, double yaw, double pitch, Vec3 source);
[[nodiscard]] bool flash_counts_as_blind(const FlashRules& rules, const DrillFlash& flash);
[[nodiscard]] Vec3 flash_arc_point(const FlashRules& rules, Vec3 origin, double yaw,
                                   bool right, double scale, double seconds);
// Solves the bend and distance scale that land the arc on `target` (kS, 249655).
void flash_throw_curve(const FlashRules& rules, Vec3 origin, Vec3 target, bool right,
                       double& yaw, double& scale);

struct DrillKill {
    std::uint32_t id = 0;
    std::uint64_t missesBefore = 0;
    std::optional<std::int64_t> reactionTicks; // Empty arena only.
};

struct DrillResult {
    std::string rank;
    double score = 0;
    double time = 0;
    std::uint64_t kills = 0, shots = 0, hits = 0;
    bool playerDied = false;
    bool fell = false; // The player entered a kill volume.
    bool complete = false;
    // "time", "cleared" (no spawner can produce another target) or "died", set on completion.
    std::string endReason;
    double healthLeft = 0;
    std::optional<std::uint64_t> targetsTotal;
    std::uint64_t humanoidHits = 0, headshots = 0, expired = 0;
    std::uint64_t enemyShotsFaced = 0, enemyShotsHit = 0;
    double damageTaken = 0;
    std::vector<DrillKill> killLog;
    std::optional<int> stars; // Moment drills only, 0 to 3.

    // Anti-flash drill counters, shown on the results screen when nonzero.
    std::uint64_t flashesFaced = 0, flashesBlinded = 0;
    double flashBlindSeconds = 0;

    // Tracking drill counters, matching OkAdunfX.js av() / Dc().
    std::uint64_t covered = 0, coveredHead = 0;
    bool trackingZones = false, trackPct = false, trackMs = false;

    struct ErrorSample {
        std::uint64_t tick;
        double movement, firing;

        // app/shooting-error.js:30-38 at 91eb5be.
        [[nodiscard]] static ErrorSample from_shot(std::uint64_t tick, const WeaponShot& shot)
        {
            const double total = std::max(0.0, shot.spreadDegrees);
            const double firing = std::clamp(shot.firingDegrees, 0.0, total);
            return {tick, total - firing, firing};
        }
    };
    std::vector<ErrorSample> shootingErrors;

    [[nodiscard]] double hit_rate() const
    {
        return shots ? static_cast<double>(hits) / static_cast<double>(shots) : 0;
    }
};

// round-record-v1 (8 Dec 2026): what the web results screen and History read besides DrillResult.
// Ports of OkAdunfX.js cp()/lp() (per-life shot stats), Fv() (kill feed), Dv() (layout),
// av() path/jerk/frames (smoothness), and local/round-timeline.mjs (replay). Filled by DrillRound.
struct DrillLife {
    struct Approach {
        double amplitudeDeg = 0, radiusDeg = 0, stopAlongDeg = 0;
        std::string_view stop = "on"; // "over", "under" or "on"
        double straightness = 1;
    };
    std::uint32_t actorId = 0;
    std::uint64_t bornTick = 0;
    std::optional<std::int64_t> seenTick, killTick, killFromTick;
    std::optional<bool> firstHit, secondHit, firstMoving;
    std::optional<Approach> approach;
    // aim-telemetry-v1 (21 Dec 2026): per-target aim data for external coaches (drill_record.hpp).
    std::optional<double> spawnAngleDeg; // Crosshair to head center when first seen (deg).
    std::optional<std::int64_t> reactionTick; // First tick the view turns toward the target after seen.
    std::optional<std::int64_t> firstHitTick; // Tick of the first shot that hit it.
    std::uint32_t shots = 0, hits = 0;   // Shots attributed to this life (hits plus misses within 10 deg).
    std::optional<double> missErrDeg;    // Median crosshair to head center angle of those misses (deg).
    std::uint64_t onTargetTicks = 0, aliveTicks = 0; // Tracking drills only.
    // aim-detail-v2 (21 Dec 2026): flick shape and finish per life (drill_record.hpp has the thresholds).
    // Screen directions: x right, y up; offsets are crosshair minus head center.
    std::optional<double> flickDirDeg;   // Direction of the first flick on screen, 0 right, 90 up (0..360).
    std::optional<double> peakSpeedDps;  // Peak view speed during the first flick (deg/s).
    std::optional<double> distanceM;     // Eye to head center when first seen (m).
    std::optional<bool> movingWhenSeen;  // Head moved faster than 0.5 m/s on the tick it was seen.
    std::optional<std::int64_t> onTargetTick, settleTick; // First on its hit shape; first of 4 steady ticks on it.
    std::optional<std::uint32_t> corrections; // View reversals after the first flick stopped (set when it stops).
    std::optional<double> missYawDeg, missPitchDeg; // Mean signed miss offset, + right of / above the head.
    std::uint32_t headHits = 0, rushedShots = 0; // Shots on the head; attributed shots fired at > 60 deg/s.
};

struct DrillKillMark {
    std::int64_t tick = 0;
    std::uint32_t id = 0;
    std::string templateId;
    bool headshot = false;
    double x = 0, z = 0;
};

struct DrillRecord {
    double path = 0, jerk = 0;  // Sum of per-tick view turn (deg) and of its change.
    std::uint64_t frames = 0;   // Tracking drills: ticks with fire held.
    std::vector<DrillLife> lives;
    std::vector<DrillKillMark> kills;
    std::optional<std::uint32_t> killerId; // Bot whose shot killed the player.
    std::string killerTemplate;
    // Replay timeline v1 (round-timeline.mjs), sampled every 13 ticks.
    std::int64_t firstTick = -1, lastTick = -1;
    std::vector<std::uint32_t> sampleTick, enemyStart, shots;
    std::vector<float> player, enemies; // player: x, z, yaw; enemies: id, x, z
    nlohmann::json preaim; // preaim-native-v1: OkAdunfX.js mv() result, null when not tracked
    // aim-detail-v2: tracking drills: median signed lag (+ trails the target, ms) and median time from a
    // target direction change back onto it (ms). accuracyHalves: hits/shots in each half of the round.
    std::optional<double> trackingLagMs, trackingReacquireMs;
    std::array<std::optional<double>, 2> accuracyHalves{};
};

struct DrillInput {
    unsigned meleeSwingCount = 3;
    MovementInput movement;
    bool fire = false;
    bool reload = false;
    bool alternate = false;
    bool inspect = false;
    bool inspectHeld = false;
    bool naruKami = false;
    std::array<double, 2> formSwap{};
    bool kuronamiMelee = false;
    std::optional<int> zoom;
    // M8 ability actions. Presses are edges; glide is the held jump button.
    bool ability1 = false; // C
    bool ability1Held = false;
    bool ability2 = false; // Q
    bool ability3 = false; // E
    bool ultimate = false; // X
    bool glide = false;
    bool weaponSelect = false; // 1, 2 or 3 pressed.
    bool use = false; // player-ropes-v1: Use (F) pressed.
};

// port: app/site/next/js/CnrSARj_.js:14 @91eb5be
struct DrillWaves {
    enum class Phase { gap, live, done } phase = Phase::gap;
    double next = 0;
    int wave = 1, waves = 1, group = 1, groups = 1, play = 1, plays = 1, round = 1;
    bool first = true;
};

// iso-arena-native-v1: Kill Contract duel clock (web snapshot.isoDuel t / dropAt).
struct DrillIsoDuel {
    double t = 0.0;      // seconds since the duel bot spawned
    double dropAt = 4.3; // covers drop at this duel time
    double timeout = 13.0;
    std::string result;  // "", "win", "loss" or "timeout" (iso-duel-result-native-v1)
    double resultAt = 0.0;
    std::uint32_t duels = 0; // duels started so far
};

// raze-ult-hud-native-v1 (port: raze-intercept.mjs state read by aim-audio/raze-intercept.mjs observe):
// the COUNTER RAZE ULT attempt, its result and the session totals.
struct DrillRazeIntercept {
    enum class Hold : std::uint8_t { wait, hold, free, left };
    Hold hold = Hold::wait;
    double t = 0.0;       // seconds since the hold was met
    double launchT = 0.0; // first satchel blast
    bool fired = false;
    bool killed = false;
    bool winAir = false;  // killed in the air before her rocket
    std::string result;   // "", "win", "hit", "early-kill", "no-dismiss" or "missed"
    int attempt = 0;
    int wins = 0, tries = 0, streak = 0, best = 0;
};

// hold-dot-native-v1 (port: app/site/local/hold-dot.mjs, hold-dot-display.mjs)
struct DrillHoldDot {
    Vec3 position{};
    double deg = 1.5;
    bool wait = true;
    bool go = false;
    bool visible = true;
};

struct DrillOptions {
    std::optional<std::uint32_t> seed;
    std::optional<std::string> rank;
    bool ownDrill = false;
    const ProjectileWorld* botGround = nullptr; // Optional pawn-surface ray scene.
    std::optional<AgentId> agent; // Player preference; a scene agent overrides it.
    int rulesVersion = round_rules_version; // replay-rules-v1: older for a recorded run.
};

class DrillRound {
public:
    // The four rule/world inputs must outlive the round.
    DrillRound(DrillFile drill, const std::filesystem::path& drillRules,
               const DrillBodies& bodies, const MovementRules& movement,
               const WeaponRules& weapons, const CollisionWorld& collision,
               const ProjectileWorld& projectiles, DrillOptions options = {});
    ~DrillRound();

    void step(const DrillInput& input);
    // win-coast-v1: movement-only tick after a cleared round (no-op otherwise).
    void coast(const DrillInput& input);
    // port: app/site/local/weapon-loadout.mjs (select) @f74986c
    // port: app/site/next/js/CnrSARj_.js (switch request and equipTick) @f74986c
    // Apply a slot switch at a tick boundary. The caller owns the inactive slots.
    void equip(std::string_view weapon, WeaponState state, double readySeconds);
    // Put a temporary ability weapon away and restore the saved loadout weapon.
    void cancel_ability_weapon();
    [[nodiscard]] std::uint64_t tick() const;
    [[nodiscard]] const PlayerState& player() const;
    [[nodiscard]] const WeaponState& weapon_state() const;
    [[nodiscard]] const WeaponDefinition& weapon() const;
    [[nodiscard]] std::uint32_t equip_count() const;
    [[nodiscard]] MovementPose pose() const;
    [[nodiscard]] const DrillResult& result() const;
    // pause-timer-native-v1 (OkAdunfX.js timerPaused: G += ve each tick): while on, ticks do not
    // count toward rules.duration, so the round never ends on time. paused_seconds() = ticks held.
    void set_timer_paused(bool on);
    [[nodiscard]] bool timer_paused() const;
    [[nodiscard]] double paused_seconds() const;
    // Per-shot data for the results screen; lives are complete only after the round ends.
    [[nodiscard]] const DrillRecord& record() const;
    [[nodiscard]] std::optional<DrillWaves> wave_state() const;
    [[nodiscard]] std::optional<DrillHoldDot> hold_dot() const;
    [[nodiscard]] std::optional<DrillIsoDuel> iso_duel() const; // iso-arena-native-v1
    // raze-ult-hud-native-v1: nullopt in other drills and before the first Raze.
    [[nodiscard]] std::optional<DrillRazeIntercept> raze_intercept() const;
    [[nodiscard]] std::vector<Vec3> copycat_rockets() const;
    // copycat-smoke-native-v1 (OkAdunfX.js __aimCopycatZones): live copycat Cloudburst smokes
    // (landing spot, tick thrown) for the Jett cloud renderer.
    struct CopycatSmoke { Vec3 position{}; std::int64_t bornTick = -1; std::uint32_t owner = 0; };
    [[nodiscard]] std::vector<CopycatSmoke> copycat_smokes() const;
    [[nodiscard]] std::vector<std::pair<Vec3, std::int64_t>> copycat_booms() const;
    [[nodiscard]] std::vector<Vec3> intercept_satchels() const;
    // raze-bot-fx-v1: COUNTER RAZE ULT bot's satchels, blasts and rocket for the effects.
    [[nodiscard]] DrillRazeFx raze_intercept_fx() const;
    [[nodiscard]] bool track_enemy_outline() const;
    [[nodiscard]] bool has_drop_blocks() const;
    // studio-take-native-v1: rows recorded since the last call while the scene has
    // rules.studioRecord, in the web worker's "studio-take" message shape
    // ({dt, last, reset, rows:[tick,row,...], smokes:[tick,[x,y,z]|null,...]}); nullopt when none.
    [[nodiscard]] std::optional<nlohmann::json> take_drain();
    // bot-tracking-v1: the bot and part the crosshair held on the last tick of a tracking drill
    // while firing (OkAdunfX.js av: R = f(E)); nullopt when off target or not firing.
    struct TrackOn {
        std::uint32_t id = 0;
        bool head = false;
    };
    [[nodiscard]] std::optional<TrackOn> track_on() const;
    [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> hidden_block_ranges() const;
    [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> hidden_projectile_block_ranges() const;
    [[nodiscard]] std::span<const DrillBot> bots() const;
    [[nodiscard]] std::span<const DrillSpawn> spawns() const;
    [[nodiscard]] std::span<const DrillEnemyShot> enemy_shots() const;
    [[nodiscard]] std::span<const DrillBotSound> bot_sounds() const;
    [[nodiscard]] double health() const;
    [[nodiscard]] std::optional<double> armor() const;
    [[nodiscard]] double armor_max() const;
    // buy-menu-v1: web buy menu armor (light, heavy, regen). False for an unknown kind.
    bool buy_armor(std::string_view kind);
    [[nodiscard]] std::string_view armor_kind() const; // Empty when the round has no armor.
    [[nodiscard]] std::span<const DrillHit> hits() const;
    [[nodiscard]] std::span<const DrillMeleeHit> melee_hits() const; // this tick only
    // player-ropes-v1: web snapshot.rope (yP): a rope you can grab, or the one you ride.
    struct RopeHint { bool attached = false; bool canDetach = false; };
    [[nodiscard]] std::optional<RopeHint> rope_hint() const;
    [[nodiscard]] std::span<const PelletResult> pellets() const;
    [[nodiscard]] std::span<const DrillFlash> flashes() const;
    [[nodiscard]] std::span<const DrillFlashThrow> flash_throws() const;
    [[nodiscard]] const DrillBlind& blind() const;
    // agent-flash-v1: a Reyna eye is in view this tick (web player.nearsight).
    [[nodiscard]] bool nearsight() const;
    [[nodiscard]] const FlashRules& flash_rules() const;
    [[nodiscard]] const AbilityView& abilities() const;
    [[nodiscard]] const AbilityState& ability_state() const;
    [[nodiscard]] const CloudburstRules& cloudburst_rules() const;
    [[nodiscard]] std::span<const AbilityEvent> ability_events() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

struct DrillMapWorlds {
    CollisionWorld collision;
    ProjectileWorld projectiles;
    ProjectileWorld ground;
};

[[nodiscard]] std::vector<Triangle> drill_blocks(const SceneDoc& doc, bool projectiles);
[[nodiscard]] ProjectileWorld drill_ground(const std::filesystem::path& collision,
                                           std::span<const Triangle> blocks,
                                           double walkableNormal);
// Loads collision, projectile, and bot ground worlds from a map sidecar in one GLB pass.
[[nodiscard]] DrillMapWorlds load_drill_map_worlds(
    const std::filesystem::path& collisionPath,
    std::span<const Triangle> blocks,
    std::span<const Triangle> projectileBlocks,
    double walkableNormal);

}
