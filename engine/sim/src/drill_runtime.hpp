#pragma once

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
    int adadHeads = false;
    int dashMaxHits = 1;
    double dashLand = 0.5;
};

inline MoveDodgeRules move_dodge_rules(const nlohmann::json& extras)
{
    MoveDodgeRules rules;
    if (extras.contains("moveDodge")) {
        rules.enabled = extras.at("moveDodge").get<bool>();
    }
    if (extras.contains("moveDodgeAdad")) {
        rules.adad = extras.at("moveDodgeAdad").get<bool>();
    }
    if (extras.contains("moveDodgeDash")) {
        rules.dash = extras.at("moveDodgeDash").get<bool>();
    }
    if (extras.contains("adadMiss")) {
        rules.adadMiss = extras.at("adadMiss").get<double>();
    }
    if (extras.contains("adadWindow")) {
        rules.adadWindow = extras.at("adadWindow").get<double>();
    }
    if (extras.contains("adadGap")) {
        rules.adadGap = extras.at("adadGap").get<double>();
    }
    if (extras.contains("adadHeads")) {
        rules.adadHeads = extras.at("adadHeads").get<bool>() ? 1 : 0;
    }
    if (extras.contains("dashMaxHits")) {
        rules.dashMaxHits = extras.at("dashMaxHits").get<int>();
    }
    if (extras.contains("dashLand")) {
        rules.dashLand = extras.at("dashLand").get<double>();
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

inline double aim_md_rand(int t, int id, int salt)
{
    // port: app/site/next/js/CnrSARj_.js (__aimMDRand) @f74986c
    auto h = static_cast<std::uint32_t>((t ^ 0x9e3779b9) * 0x85ebca6b);
    h ^= h >> 13;
    h *= 0xc2b2ae35;
    h ^= h >> 16;
    h = (h ^ static_cast<std::uint32_t>(salt * 40503));
    
    // Hash the id string
    const auto* s = reinterpret_cast<const char*>(&id);
    for (int i = 0; i < sizeof(id); i++) {
        h = static_cast<std::uint32_t>((h ^ static_cast<std::uint32_t>(s[i])) * 16777619);
    }
    
    h ^= h >> 15;
    h *= 2246822519;
    h ^= h >> 13;
    return static_cast<double>(h) / 4294967296.0;
}

inline bool aim_move_dodge(MoveDodgeState& state, const MoveDodgeRules& rules, Vec3 pos, double t,
                           int botId, HitZone zone, bool hit, int hits, double aimErrorDeg, 
                           bool dashing, double twPhase, double twSince, Vec3 botPos)
{
    if (!hit || !rules.enabled) {
        return hit;
    }
    
    const bool adadOn = rules.adad;
    const double aMiss = rules.adadMiss;
    const bool aHeads = rules.adadHeads != 0;
    const int dMax = rules.dashMaxHits;
    const double dLand = rules.dashLand;
    
    // Dash check (Jett State_Dashing)
    if (twPhase == 3 && adadOn && rules.dash) {
        static std::map<int, std::pair<double, int>> dashState;
        auto& [lastSince, count] = dashState[botId];
        
        if (lastSince != twSince) {
            lastSince = twSince;
            count = 0;
        }
        
        if (count >= dMax || aim_md_rand(static_cast<int>(twSince), 1, 1) >= dLand) {
            return false; // Miss during dash
        }
        count++;
        return true; // Hit during dash (body zone)
    }
    
    if (state.n < 2) {
        return hit;
    }
    
    const int lagT = std::min(state.n - 1, 
                              static_cast<int>(std::round(aim_lag_sec(aimErrorDeg) * 128.0)));
    const int win = rules.adadWindow >= 0 
        ? static_cast<int>(std::round(rules.adadWindow * 128.0))
        : lagT;
    
    const int j = (((static_cast<int>(t) - lagT) % MoveDodgeState::keep) + MoveDodgeState::keep) 
                  % MoveDodgeState::keep;
    
    const double dx = pos.x - state.x[j];
    const double dy = pos.y - state.y[j];
    const double dz = pos.z - state.z[j];
    
    // Bot position from actual bot data
    const double bx = botPos.x;
    const double by = botPos.y + 1.6; // eye height
    const double bz = botPos.z;
    
    double ux = pos.x - bx;
    double uy = pos.y + 1.2 - by;
    double uz = pos.z - bz;
    
    const double L = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (L > 0) {
        ux /= L;
        uy /= L;
        uz /= L;
    }
    
    // Calculate lateral offset
    auto lat = [&](double ax, double ay, double az) {
        const double d = ax * ux + ay * uy + az * uz;
        return std::sqrt(std::pow(ax - d * ux, 2) + 
                        std::pow(ay - d * uy, 2) + 
                        std::pow(az - d * uz, 2));
    };
    
    // Lead calculation
    constexpr int vTicks = 4;
    const int j2 = (((static_cast<int>(t) - lagT - vTicks) % MoveDodgeState::keep) 
                    + MoveDodgeState::keep) % MoveDodgeState::keep;
    const double s = 128.0 / vTicks;
    const bool ok = state.n > lagT + vTicks;
    const double Ls = (lagT / 128.0) * 0.85 * s;
    
    const double ex = ok ? (state.x[j] - state.x[j2]) * Ls : 0;
    const double ey = ok ? (state.y[j] - state.y[j2]) * Ls : 0;
    const double ez = ok ? (state.z[j] - state.z[j2]) * Ls : 0;
    
    const double off = lat(dx - ex, dy - ey, dz - ez);
    
    auto keepFn = [&](double r) {
        constexpr double soft = 0.1;
        return off <= r - soft / 2 ? 1.0
             : off >= r + soft / 2 ? 0.0
             : (r + soft / 2 - off) / soft;
    };
    
    if (hits > 1) {
        hits = static_cast<int>(std::round(hits * keepFn(0.28) * 
                                           (adadOn && t - state.rev <= win ? 1 - aMiss : 1)));
        return hits > 0;
    }
    
    // ADAD check
    if (adadOn && t - state.rev <= win) {
        if (aim_md_rand(static_cast<int>(t), botId, 4) < aMiss) {
            return false;
        }
        if (zone == HitZone::head && !aHeads) {
            zone = HitZone::body;
        }
    }
    
    const double r = aim_md_rand(static_cast<int>(t), botId, 2);
    
    if (zone == HitZone::head) {
        const double kh = keepFn(0.12);
        if (r < kh) return true;
        return aim_md_rand(static_cast<int>(t), botId, 3) < keepFn(0.28);
    }
    
    return r < keepFn(0.28);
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
