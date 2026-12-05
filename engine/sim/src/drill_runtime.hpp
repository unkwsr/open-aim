#pragma once

#include <string>
#include <string_view>

#include "av/sim/drill_round.hpp"

#include <cmath>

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

// port: app/site/next/js/CnrSARj_.js (beautified 10038-10220) @f74986c
struct MoveDodgeState {
    static constexpr int keep = 64;
    std::array<double, keep> x{}, y{}, z{};
    double t = -1;
    int n = 0;
    int side = 0;
    double sideEnd = -1e9;
    double rev = -1e9;
};

struct MoveDodgeRules {
    bool enabled = true;
    bool adad = true;
    bool dash = true;
    double adadMiss = 0.5;
    double adadWindow = -1; // -1 means use lagT
    double adadGap = 0.15;
    bool adadHeads = false;
    int dashMaxHits = 1;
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
    rules.enabled = !off("moveDodge");
    rules.adad = !off("moveDodgeAdad");
    rules.dash = !off("moveDodgeDash");
    number("adadMiss", rules.adadMiss);
    number("adadWindow", rules.adadWindow);
    number("adadGap", rules.adadGap);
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

// port: __aimMoveDodge without the Jett Dash branch (the drill sim has no Dash state).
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
    const auto lagT = std::min<std::int64_t>(state.n - 1,
                                             std::llround(aim_lag_sec(aimErrorDeg) * hz));
    const auto win = rules.adadWindow >= 0 ? std::llround(rules.adadWindow * hz) : lagT;
    const auto wrap = [](std::int64_t i) { return static_cast<int>(((i % keep) + keep) % keep); };
    const int j = wrap(t - lagT);
    const double dx = pos.x - state.x[j], dy = pos.y - state.y[j], dz = pos.z - state.z[j];
    double ux = pos.x - botPos.x, uy = pos.y + 1.2 - (botPos.y + 1.6), uz = pos.z - botPos.z;
    double L = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (L == 0) L = 1;
    ux /= L;
    uy /= L;
    uz /= L;
    const auto lat = [&](double ax, double ay, double az) {
        const double d = ax * ux + ay * uy + az * uz;
        return std::sqrt((ax - d * ux) * (ax - d * ux) + (ay - d * uy) * (ay - d * uy)
                         + (az - d * uz) * (az - d * uz));
    };
    const int j2 = wrap(t - lagT - vk);
    const bool ok = state.n > lagT + vk;
    const double Ls = (static_cast<double>(lagT) / hz) * lead * (hz / vk);
    const double ex = ok ? (state.x[j] - state.x[j2]) * Ls : 0;
    const double ey = ok ? (state.y[j] - state.y[j2]) * Ls : 0;
    const double ez = ok ? (state.z[j] - state.z[j2]) * Ls : 0;
    const double off = lat(dx - ex, dy - ey, dz - ez);
    const auto kept = [&](double r) {
        return off <= r - soft / 2 ? 1.0
             : off >= r + soft / 2 ? 0.0
             : (r + soft / 2 - off) / soft;
    };
    const bool reversing = adadOn && t - state.rev <= win;
    if (shot.hits > 1) {
        const int hits = static_cast<int>(std::llround(
            shot.hits * kept(body) * (reversing ? 1 - rules.adadMiss : 1)));
        if (hits <= 0) return {false, shot.zone, 1};
        return {shot.hit, shot.zone == HitZone::head && kept(head) < 1 ? HitZone::body : shot.zone,
                hits};
    }
    if (reversing) {
        if (aim_md_rand(t, id, 4) < rules.adadMiss) return {false, shot.zone, shot.hits};
        if (shot.zone == HitZone::head && !rules.adadHeads) shot.zone = HitZone::body;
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
    double homeYaw = 0;
    std::optional<double> heldYaw;
    std::optional<Vec3> lastFacingPosition;
    double leaveAt = -1;
    std::int64_t killedTick = -1, expiredTick = -1;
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

    // A flash thrown from a cross stop (M5.6). Pop is in the settings' flash rules.
    struct FlashThrow {
        bool active = false;
        bool resolved = false;
        double thrownAt = -1, detonateAt = -1;
        Vec3 origin{}, target{};
        double yaw = 0, scale = 1;
        bool right = true;
    } flashThrow;
};

struct SmokeSpec {
    std::int64_t expandTicks = 0, lifeTicks = 0, contractTicks = 0, telegraphTicks = 0;
    double radius = 0;
    bool contractInTelegraph = false;
    std::vector<std::array<double, 2>> expandCurve, contractCurve;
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
};

void initialize(Bot& bot, const Frame& frame);
void update_bot(Bot& bot, const Frame& frame);
void update_facing(Bot& bot, const Frame& frame);
void update_shooter(Bot& bot, const ShooterBehavior& behavior, const Frame& frame);
bool smoke_blocks(Vec3 from, Vec3 to, const Frame& frame);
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
};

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
    int maxAlive, total;
    bool face, repeat;
    int emitted = 0, current = -1, remaining = 0;
    double nextAt = -1;
    std::vector<int> bag;
};

std::vector<Spawner> make_spawners(const SceneDoc& doc, Random random);
std::vector<Dispatcher> make_dispatchers(const SceneDoc& doc, Random random);
std::optional<std::uint64_t> targets_total(const SceneDoc& doc,
                                           const std::vector<Dispatcher>& dispatchers);
bool targets_exhausted(const std::vector<Bot>& bots, const std::vector<Spawner>& spawners,
                       const std::vector<Dispatcher>& dispatchers);
void spawn_bots(std::vector<Bot>& bots, std::vector<Spawner>& spawners,
                std::vector<Dispatcher>& dispatchers, std::uint32_t& lastId,
                std::vector<DrillSpawn>& events, const Frame& frame);

}
