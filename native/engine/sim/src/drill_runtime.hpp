#pragma once

#include <string>
#include <string_view>

#include "av/sim/drill_round.hpp"
#include "drill_hunter.hpp"

#include <cmath>
#include <optional>

namespace av::sim::drill_detail {

// port: app/site/next/js/BiMsX6Xn.js (beautified 46813-46835) @f74986c
struct Random {
    std::uint32_t seed = 0;
    std::uint32_t state = seed;

    double next()
    {
        state += 1831565813u;
        auto value = (state ^ (state >> 15)) * (state | 1u);
        value ^= value + (value ^ (value >> 7)) * (value | 61u);
        return static_cast<double>(value ^ (value >> 14)) / 4294967296.0;
    }

    [[nodiscard]] Random fork(std::uint32_t salt) const
    {
        return {(seed ^ salt) * 2654435761u ^ (salt << 16)};
    }

    double range(SceneRange range) { return range.min + next() * (range.max - range.min); }
    std::size_t index(std::size_t count) { return static_cast<std::size_t>(next() * count); }
};

// port: app/site/next/js/CnrSARj_.js (beautified 12030-12311, openVaim 1.5.0)
struct MoveDodgeState {
    static constexpr int keep = 64;
    std::array<double, keep> x{}, y{}, z{};
    double t = -1;
    int n = 0;
    int side = 0;
    double sideEnd = -1e9;
    double rev = -1e9;
    std::int64_t dashSince = -1; // The Dash dashHits counts for, by its first tick.
    int dashHits = 0;
};

struct MoveDodgeRules {
    bool enabled = true;
    bool adad = true;
    bool dash = true;
    std::optional<double> adadMiss;
    std::optional<double> strafeMiss;
    double adadWindow = -1; // -1 means use lagT
    double adadGap = 0.15;
    bool adadHeads = false;
    double dashMaxHits = 1;
    double dashLand = 0.5;
};

inline MoveDodgeRules move_dodge_rules(const nlohmann::json& extras)
{
    MoveDodgeRules rules;
    const auto off = [&](const char* key) {
        const auto it = extras.find(key);
        return it != extras.end() && it->is_boolean() && !it->get<bool>();
    };
    const auto number = [&](const char* key, double& out) {
        const auto it = extras.find(key);
        if (it != extras.end() && it->is_number()) out = it->get<double>();
    };
    const auto opt_number = [&](const char* key, std::optional<double>& out) {
        const auto it = extras.find(key);
        if (it != extras.end() && it->is_number()) out = it->get<double>();
    };
    rules.enabled = !off("moveDodge");
    rules.adad = !off("moveDodgeAdad");
    rules.dash = !off("moveDodgeDash");
    opt_number("adadMiss", rules.adadMiss);
    opt_number("strafeMiss", rules.strafeMiss);
    number("adadWindow", rules.adadWindow);
    number("adadGap", rules.adadGap);
    number("dashMaxHits", rules.dashMaxHits);
    number("dashLand", rules.dashLand);
    if (const auto it = extras.find("adadHeads"); it != extras.end() && it->is_boolean()) {
        rules.adadHeads = it->get<bool>();
    }
    return rules;
}

inline double aim_lag_sec(double aimErrorDeg)
{
    constexpr double lagBase = 0.1;
    constexpr double lagPerDeg = 0.025;
    constexpr double lagMin = 0.05;
    constexpr double lagMax = 0.35;
    return std::min(lagMax, std::max(lagMin, lagBase + (aimErrorDeg - 1.1) * lagPerDeg));
}

inline void aim_pos_hist(MoveDodgeState& state, Vec3 pos, double t, int strafe, const MoveDodgeRules& rules)
{
    if (state.t == t) return;
    state.t = t;
    
    // ADAD detection
    const int sd = strafe > 0 ? 1 : strafe < 0 ? -1 : 0;
    if (sd != 0) {
        if (state.side != 0 && sd != state.side 
            && t - state.sideEnd <= rules.adadGap * 128.0) {
            state.rev = t;
        }
        state.side = sd;
        state.sideEnd = t;
    }
    
    const int i = static_cast<int>(t) % MoveDodgeState::keep;
    state.x[i] = pos.x;
    state.y[i] = pos.y;
    state.z[i] = pos.z;
    state.n = std::min(MoveDodgeState::keep, state.n + 1);
}

// port: __aimMDRand. The id is hashed as its decimal string, like String(id).
inline double aim_md_rand(std::int64_t t, std::string_view id, std::uint32_t salt)
{
    std::uint32_t x = static_cast<std::uint32_t>(t) ^ 0x9e3779b9u;
    x *= 0x85ebca6bu;
    x ^= x >> 13;
    x *= 0xc2b2ae35u;
    x ^= x >> 16;
    x ^= salt * 40503u;
    for (const char c : id) {
        x = (x ^ static_cast<unsigned char>(c)) * 16777619u;
    }
    x ^= x >> 15;
    x *= 2246822519u;
    x ^= x >> 13;
    return static_cast<double>(x) / 4294967296.0;
}

struct MoveDodgeShot {
    bool hit;
    HitZone zone;
    int hits;
};

struct MoveDodgeBasis {
    double ux = 0, uy = 0, uz = 0;

    [[nodiscard]] double lateral(double ax, double ay, double az) const
    {
        const double d = ax * ux + ay * uy + az * uz;
        return std::sqrt((ax - d * ux) * (ax - d * ux) + (ay - d * uy) * (ay - d * uy)
                         + (az - d * uz) * (az - d * uz));
    }
};

inline MoveDodgeBasis aim_move_dodge_basis(Vec3 pos, Vec3 botPos)
{
    double ux = pos.x - botPos.x, uy = pos.y + 1.2 - (botPos.y + 1.6), uz = pos.z - botPos.z;
    double L = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (L == 0) L = 1;
    return {ux / L, uy / L, uz / L};
}

// port: __aimSM / strafe-miss-v1 (CnrSARj_.js beautified 12071-12077, 12246-12277, openVaim 1.5.0)
inline double aim_strafe_miss(const MoveDodgeState& state, const MoveDodgeRules& rules,
                              Vec3 pos, std::int64_t t, double aimErrorDeg,
                              const MoveDodgeBasis& basis)
{
    if (!rules.enabled || !rules.adad || state.n < 2) {
        return 0.0;
    }
    constexpr int keep = MoveDodgeState::keep;
    constexpr double hz = 128.0;
    constexpr double smMiss = 0.13, smRef = 0.5, smStep = 0.1, smOldFrom = 5.0;
    constexpr int smWin = 32;
    const double sm = rules.strafeMiss.has_value()
        ? *rules.strafeMiss
        : (rules.adadMiss.has_value() || aimErrorDeg >= smOldFrom ? 0.0 : smMiss);
    if (sm <= 0.0 || state.n <= smWin) {
        return 0.0;
    }
    double smD = 0.0;
    double qx = pos.x, qy = pos.y, qz = pos.z;
    for (int k = 1; k <= smWin; ++k) {
        const int i = static_cast<int>((((t - k) % keep) + keep) % keep);
        smD += std::min(smStep, basis.lateral(qx - state.x[i], qy - state.y[i], qz - state.z[i]));
        qx = state.x[i];
        qy = state.y[i];
        qz = state.z[i];
    }
    return sm * std::min(1.0, smD * hz / smWin / smRef);
}

inline double aim_strafe_miss(const MoveDodgeState& state, const MoveDodgeRules& rules,
                              Vec3 pos, std::int64_t t, double aimErrorDeg, Vec3 botPos)
{
    return aim_strafe_miss(state, rules, pos, t, aimErrorDeg, aim_move_dodge_basis(pos, botPos));
}

// jett-dash-dodge-v1 (port: __aimMoveDodge, the twPhase === 3 branch): all bots together land at most
// dashMaxHits body hits in one Dash, and only a dashLand share of Dashes can be hit at all.
// It replaces aim_move_dodge for a hit while dashing. since is the first tick of the Dash.
inline MoveDodgeShot aim_dash_dodge(MoveDodgeState& state, const MoveDodgeRules& rules,
                                    std::int64_t since, MoveDodgeShot shot)
{
    if (state.dashSince != since) {
        state.dashSince = since;
        state.dashHits = 0;
    }
    if (state.dashHits >= rules.dashMaxHits || aim_md_rand(since, "dash", 1) >= rules.dashLand) {
        return {false, shot.zone, shot.hits};
    }
    ++state.dashHits;
    return {true, HitZone::body, 1};
}

// port: __aimMoveDodge without the Jett Dash branch (aim_dash_dodge).
// botEye is the bot position plus offset; the player's chest is position.y + 1.2.
inline MoveDodgeShot aim_move_dodge(const MoveDodgeState& state, const MoveDodgeRules& rules,
                                    Vec3 pos, std::int64_t t, std::uint32_t botId,
                                    MoveDodgeShot shot, double aimErrorDeg, Vec3 botPos)
{
    if (!shot.hit || !rules.enabled || state.n < 2) {
        return shot;
    }
    constexpr int keep = MoveDodgeState::keep;
    constexpr double hz = 128, body = 0.28, head = 0.12, soft = 0.1, lead = 0.85;
    constexpr int vk = 4;
    const auto id = std::to_string(botId);
    const bool adadOn = rules.adad;
    const double aMiss = rules.adadMiss.value_or(0.5);
    const auto lagT = std::min<std::int64_t>(state.n - 1,
                                             std::llround(aim_lag_sec(aimErrorDeg) * hz));
    const auto win = rules.adadWindow >= 0 ? std::llround(rules.adadWindow * hz) : lagT;
    const auto wrap = [](std::int64_t i) { return static_cast<int>(((i % keep) + keep) % keep); };
    const int j = wrap(t - lagT);
    const double dx = pos.x - state.x[j], dy = pos.y - state.y[j], dz = pos.z - state.z[j];
    const auto basis = aim_move_dodge_basis(pos, botPos);
    const int j2 = wrap(t - lagT - vk);
    const bool ok = state.n > lagT + vk;
    const double Ls = (static_cast<double>(lagT) / hz) * lead * (hz / vk);
    const double ex = ok ? (state.x[j] - state.x[j2]) * Ls : 0;
    const double ey = ok ? (state.y[j] - state.y[j2]) * Ls : 0;
    const double ez = ok ? (state.z[j] - state.z[j2]) * Ls : 0;
    const double off = basis.lateral(dx - ex, dy - ey, dz - ez);
    const auto kept = [&](double r) {
        return off <= r - soft / 2 ? 1.0
             : off >= r + soft / 2 ? 0.0
             : (r + soft / 2 - off) / soft;
    };
    const double smF = aim_strafe_miss(state, rules, pos, t, aimErrorDeg, basis);
    const bool reversing = adadOn && t - state.rev <= win;
    if (shot.hits > 1) {
        const int hits = static_cast<int>(std::llround(
            shot.hits * kept(body) * (reversing ? 1 - aMiss : 1) * (1 - smF)));
        if (hits <= 0) return {false, shot.zone, 1};
        return {shot.hit, shot.zone == HitZone::head && kept(head) < 1 ? HitZone::body : shot.zone,
                hits};
    }
    if (reversing) {
        if (aim_md_rand(t, id, 4) < aMiss) return {false, shot.zone, shot.hits};
        if (shot.zone == HitZone::head && !rules.adadHeads) shot.zone = HitZone::body;
    }
    if (smF > 0 && aim_md_rand(t, id, 7) < smF) {
        return {false, shot.zone, shot.hits};
    }
    const double r = aim_md_rand(t, id, 2);
    if (shot.zone == HitZone::head) {
        if (r < kept(head)) return shot;
        if (aim_md_rand(t, id, 3) < kept(body)) return {shot.hit, HitZone::body, shot.hits};
        return {false, shot.zone, shot.hits};
    }
    return r < kept(body) ? shot : MoveDodgeShot{false, shot.zone, shot.hits};
}

inline Vec3 point(const ScenePoint& point) { return {point.x, point.y, point.z}; }
Vec3 point(const nlohmann::json& object);
SceneRange range(const nlohmann::json& array);
void apply_rank(DrillFile& drill, const nlohmann::json& ranks,
                const DrillOptions& options, DrillResult& result);

struct Settings {
    double health, botHealth, regenDelay, regenRate;
    double eyeStand, eyeCrouch, minTargetDistance, zoneChance, targetRadius, targetHalfHeight;
    double accel, friction, frictionMin, braking, maxSpeed, aboveMaxDecay, gravity, jumpGravity;
    double groundUp, groundDown, groundFollow, stopEpsilon;
    double movingThreshold, turnJump, turnEpsilon;
    double engagedTurnRate, idleTurnRate, engagedTurnEase, idleTurnEase;
    double resumeRunRatio, strafeFireRatio;
    double rankRange;
    int sightGraceTicks;
    SceneRange fireInterval, resumeDelay;
    double crouchTransition, crouchSpeedRatio;
    double smokeRadius, smokeExpansion, smokeLife, smokeFade;
    std::vector<std::array<double, 2>> growCurve, fadeCurve;
    double tagFarMeters;
    std::array<std::array<double, 4>, 3> tag;
    FlashRules flash;
};

struct RouteState {
    std::size_t index = 0;
    double speed = 0;
    double pauseUntil = -1;
    bool finished = false;
    bool airborne = false;
    double vertical = 0;
    // A cross stop whose flash waits for the leg pause to end.
    double pendingFlash = -1;
};

struct MirrorHistory {
    static constexpr std::size_t capacity = 1024;
    struct Sample {
        std::int64_t tick = -1;
        double x = 0, y = 0, z = 0;
        double crouch = 0;
        bool air = false;
        double groundY = 0;
    };
    std::array<Sample, capacity> samples{};

    // port: app/site/next/js/BiMsX6Xn.js aimMirrorWrite @91eb5be
    void write(const PlayerState& player, std::int64_t tick)
    {
        const std::size_t idx = static_cast<std::size_t>(tick) & (capacity - 1);
        const bool grounded = player.grounded;
        double gy = player.position.y;
        if (!grounded) {
            const std::size_t prev = static_cast<std::size_t>(tick - 1) & (capacity - 1);
            if (samples[prev].tick == tick - 1) {
                gy = std::min(player.position.y, samples[prev].groundY);
            }
        }
        samples[idx] = {tick, player.position.x, player.position.y, player.position.z,
                        player.crouchAmount, !grounded, gy};
    }
};

struct Bot {
    DrillBot view;
    const SceneActor* actor = nullptr;
    Random rng;
    bool dispatch = false;
    bool snap = false;
    bool face = false;
    bool relocate = false;
    bool facing = false;
    bool moving = false;
    bool combatHold = false;
    bool hasPitch = false;
    double homeYaw = 0;
    std::optional<double> heldYaw;
    std::optional<Vec3> lastFacingPosition;
    std::uint64_t airBorn = 0;
    std::uint64_t walkBorn = 0;
    double walkLastX = 0, walkLastZ = 0, walkRate = 1.0;
    double leaveAt = -1;
    std::int64_t killedTick = -1, expiredTick = -1;
    // bait-before-spawn-v1: which Baiters (sensor owner) already swung off this bot's kill (owner, killedTick).
    mutable std::vector<std::pair<std::string_view, std::int64_t>> baitUsed;
    double respawnAt = -1, crossAt = -1;
    double fullHealth = 0;
    RouteState path, cross, strafe;
    double strafeDirection = 1, strafePoint = 0, strafeCap = 0;
    int duelBurst = 0; // duel-strafe-v1: taps left in the current ADAD burst
    bool duelTapLeg = false; // duel-strafe-v1: last leg was a tap
    double jumpAt = -1, jumpStart = -1;
    double replayClock = 0;
    std::uint64_t replayBorn = 0;
    bool replayFire = true, replayAir = false;
    std::int64_t mirrorAt = -1;
    double mirrorAx = 0, mirrorAz = 0;
    double mirrorOx = 0, mirrorOz = 0;
    bool mirrorHasOrigin = false;
    double mirrorVy = 0;
    bool hunt = false;
    HunterBotState hunter;
    HunterH2State hunter2;
    IsoDuelBotState isoDuel; // iso-duel-bot-native-v1
    std::int64_t cypherHoldTick = -1; // cypher-trap-stun-v1: tethered/zapped this tick -> no moving
    bool cypherDazed = false;          // zapped: no shooting either
    // hush-kit-v1: Displacement and Suspension move the bot by a shift on top of its own behavior, so
    // its route stays intact; when they end it walks (or falls) back onto it.
    struct HushEffect {
        std::uint64_t born = 0;
        Vec3 shift{};
        Vec3 pullTo{};
        std::int64_t pullUntil = -1;
        bool pullDone = false; // in the middle or against something; others can still hit it
        std::int64_t concussUntil = -1;
        double moveScale = 1, fireScale = 1; // while concussed or thrown off balance
        std::int64_t liftAt = -1, liftUntil = -1;
        double liftFrom = 0, liftHeight = 0, fall = 0;
        std::int64_t holdUntil = -1;   // no moving
        std::int64_t noFireUntil = -1; // no shooting (flashed, pulled or levitating)
    } hush;
    double reactScale = 1; // iso-duel-bot-v2: replay.reactScale on the shooter's reaction
    double replayVy = 0;
    // copycat-anim-native-v1: replay.moves ([ms, age, look, dir] per frame) read once per behavior.
    const void* replayMovesOf = nullptr;
    std::vector<double> replayMoves;
    struct Smoke {
        Vec3 position{};
        std::int64_t tick = -1;
    };
    std::array<Smoke, 3> smokes;
    double replayPrevious = 0;
    bool strafeWaiting = false;
    bool peeked = false;
    std::int64_t seenTick = -1, readyTick = -1, nextFireTick = 0, resumeTick = -1;
    std::int64_t reloadTick = -1;
    int magazine = -1;
    std::optional<Vec3> shooterPosition;
    WeaponState shooterWeapon;
    ShotRandom shooterSpray{0};
    std::optional<DrillEnemyShot> pendingShot;
    double crouchNext = -1, crouchEnd = -1;
    std::uint64_t crouchBorn = 0;
    bool crouchLow = false;
    double speedScale = 1;
    int tagType = -1;
    double tagTime = 0;
    double swayPhase = 0;

    struct CrosshairSensor {
        std::optional<CrosshairTrigger> config;
        double dwellAccum = 0.0;
        std::optional<double> dwellTarget;
        std::optional<double> readyAt;
        bool fired = false;
        std::uint64_t armedBorn = 0;
        std::string_view owner; // bait-before-spawn-v1: spawner/dispatcher id of the Baiter (stays across respawns)
    } crosshairSensor;

    // bot-orbit-v1 / bot-tracking-v1 (stopGo)
    enum class StopGoPhase { none, move, stop } stopGoPhase = StopGoPhase::none;
    double stopGoUntil = 0;
    std::vector<ScenePoint> orbitWaypoints;

    // bot-airhop-v1
    struct AirHopState {
        bool active = false;
        double x = 0, z = 0, y = 0;
        double vx = 0, vz = 0, vy = 0;
        double turn = 0;
        bool hasPad = false;
        double padX = 0, padZ = 0;
        double since = 0;
        // hush-flow-bot-v1: 0 hopping, 1 levitating before the dash, 2 dashing and flying on.
        int flow = 0;
        double flowAt = -1; // next cast, or the end of the running phase
        double flowX = 0, flowY = 0, flowZ = 0; // the direction of the push
        int flowAge = 0; // ticks into the dash
    } airHop;

    // A flash thrown from a cross stop (M5.6). Pop is in the settings' flash rules.
    struct FlashThrow {
        bool active = false;
        bool resolved = false;
        double thrownAt = -1, detonateAt = -1;
        Vec3 origin{}, target{};
        double yaw = 0, scale = 1;
        bool right = true;
        // The flash agent of the stop (web Z.fa). Phoenix when the stop names none.
        std::string agent = "phoenix";
        // agent-flash-v1: the web cross fields (boom, tele/end, normal, swing, rebound, Kayo).
        Vec3 boom{};
        double teleAt = -1, endAt = -1, maxBlind = 0, swing = 0, brokenAt = -1;
        Vec3 normal{0, 1, 0};
        bool hasNormal = false, hasRebound = false, fizzle = false, kUnder = false, kayoFlown = false;
        Vec3 rebound{};
        double kBounce = -1;
        std::vector<double> kpath;
        int nearTicks = 0;
        double eyeHp = -1; // reyna-eye-shot-v1 (gHp), set on the first hit
        bool flashed = false;
    } flashThrow;
};

struct SmokeSpec {
    std::int64_t expandTicks = 0, lifeTicks = 0, contractTicks = 0, telegraphTicks = 0;
    double radius = 0;
    bool contractInTelegraph = false;
    std::vector<std::array<double, 2>> expandCurve, contractCurve;
    bool cylinder = false;
    double height = 0;
};

// A smoke from the scene's props list. It hides bots from the player's eye like a replay smoke.
struct PropSmoke {
    Vec3 position{};
    std::int64_t bornTick = 0;
    SmokeSpec spec;
};

struct Frame {
    std::int64_t tick;
    double elapsed;
    Vec3 eye;
    const Settings& settings;
    const CollisionWorld& collision;
    const ProjectileWorld& projectiles;
    const ProjectileWorld& ground;
    const WeaponRules& weapons;
    std::span<const Bot> actors;
    bool botSmokes;
    std::span<const PropSmoke> props;
    const MirrorHistory* mirror = nullptr;
    double playerYaw = 0.0;
    HunterSharedState* hunter = nullptr;
    // bot-face-v1 (CnrSARj_.js): no-gun tracking drills turn every bot straight at you.
    bool faceAlways = false;
    double playerPitch = 0.0;
    const DrillBodies* bodies = nullptr;
};

void initialize(Bot& bot, const Frame& frame);
void update_bot(Bot& bot, const Frame& frame);
void update_facing(Bot& bot, const Frame& frame);
void update_shooter(Bot& bot, const ShooterBehavior& behavior, const Frame& frame);
bool smoke_blocks(Vec3 from, Vec3 to, const Frame& frame);
bool sight_clear(const Frame& frame, Vec3 origin);
std::vector<PropSmoke> make_prop_smokes(const SceneDoc& doc, const nlohmann::json& rules);
double tag_scale(const Bot& bot, const Settings& settings);
std::optional<double> ground(const Frame& frame, Vec3 position, double up, double down);

struct SpawnGate {
    std::optional<SpawnerTrigger> trigger;
    std::optional<Vec3> lastEye;
    bool crossed = false;
    std::vector<std::string> afterKill;
    std::optional<SceneRange> firstKillDelay;
    std::optional<double> killWait;
    std::int64_t killSeen = -1;
    bool initialized = false;
    Bot::CrosshairSensor crosshair;
};

bool step_crosshair_sensor(Bot::CrosshairSensor& state, Random& rng,
                           std::span<const Bot> bots, const Frame& frame,
                           bool consume = false);

struct Spawner {
    const SceneSpawner* node;
    const SceneActor* actor;
    Random rng;
    SpawnGate gate;
    double nextAt;
    double lastShow = -1;
};

struct DispatchRoute {
    const SceneActor* actor;
    Vec3 position;
    double yaw;
    SceneRange streak;
    std::optional<SceneRange> stay;
    bool point;
};

struct Dispatcher {
    std::string id, order;
    std::vector<DispatchRoute> routes;
    Random pick, time;
    SpawnGate gate;
    SceneRange interval, spawnDelay;
    std::optional<SceneRange> killDelay;
    std::optional<SceneRange> firstDelay; // aim-dispatch-first: when the first appearance comes
    int maxAlive, total;
    bool face, repeat, wave = false;
    std::string tradeDispatcher;
    int emitted = 0, current = -1, remaining = 0;
    double nextAt = -1;
    std::vector<int> bag;
};

std::vector<Spawner> make_spawners(const SceneDoc& doc, Random random);
std::vector<Dispatcher> make_dispatchers(const SceneDoc& doc, Random random);
std::optional<std::uint64_t> targets_total(const SceneDoc& doc,
                                           const std::vector<Dispatcher>& dispatchers);
bool targets_exhausted(const std::vector<Bot>& bots, const std::vector<Spawner>& spawners,
                       const std::vector<Dispatcher>& dispatchers, bool skipWaves = false);
void spawn_bots(std::vector<Bot>& bots, std::vector<Spawner>& spawners,
                std::vector<Dispatcher>& dispatchers, std::uint32_t& lastId,
                std::vector<DrillSpawn>& events, const Frame& frame,
                const std::vector<std::string>& armedWaves = {});

}
