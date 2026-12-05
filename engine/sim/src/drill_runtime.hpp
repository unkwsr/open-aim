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
