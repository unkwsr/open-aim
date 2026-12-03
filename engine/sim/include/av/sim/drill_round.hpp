#pragma once

#include "av/sim/drill_body.hpp"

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
    bool alive = true;
    bool visible = true;
    std::uint64_t bornTick = 0;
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
};

struct DrillHit {
    std::uint32_t id;
    HitZone zone;
    double damage;
};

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

    struct ErrorSample {
        std::uint64_t tick;
        double movement, firing;
    };
    std::vector<ErrorSample> shootingErrors;

    [[nodiscard]] double hit_rate() const
    {
        return shots ? static_cast<double>(hits) / static_cast<double>(shots) : 0;
    }
};

struct DrillInput {
    MovementInput movement;
    bool fire = false;
    bool reload = false;
    bool alternate = false;
    std::optional<int> zoom;
};

struct DrillOptions {
    std::optional<std::uint32_t> seed;
    std::optional<std::string> rank;
    bool ownDrill = false;
    const ProjectileWorld* botGround = nullptr; // Optional pawn-surface ray scene.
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
    [[nodiscard]] std::uint64_t tick() const;
    [[nodiscard]] const PlayerState& player() const;
    [[nodiscard]] const WeaponState& weapon_state() const;
    [[nodiscard]] const WeaponDefinition& weapon() const;
    [[nodiscard]] MovementPose pose() const;
    [[nodiscard]] const DrillResult& result() const;
    [[nodiscard]] std::span<const DrillBot> bots() const;
    [[nodiscard]] std::span<const DrillSpawn> spawns() const;
    [[nodiscard]] std::span<const DrillEnemyShot> enemy_shots() const;
    [[nodiscard]] std::span<const DrillHit> hits() const;
    [[nodiscard]] std::span<const PelletResult> pellets() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

[[nodiscard]] std::vector<Triangle> drill_blocks(const SceneDoc& doc, bool projectiles);
[[nodiscard]] ProjectileWorld drill_ground(const std::filesystem::path& collision,
                                           std::span<const Triangle> blocks,
                                           double walkableNormal);

}
