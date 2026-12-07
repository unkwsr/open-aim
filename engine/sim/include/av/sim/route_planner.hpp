#pragma once

#include "av/sim/collision.hpp"
#include "av/sim/drill_body.hpp"
#include "av/sim/hitscan.hpp"
#include "av/sim/movement.hpp"
#include "av/sim/scene_doc.hpp"
#include "av/sim/weapons.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace av::sim {

struct RouteBounds {
    double minX = 0.0, maxX = 0.0;
    double minY = 0.0, maxY = 0.0;
    double minZ = 0.0, maxZ = 0.0;
};

struct RouteLink {
    Vec3 from{};
    Vec3 to{};
    double seconds = 0.0;
};

struct RouteGridOptions {
    RouteBounds bounds{};
    double stepUp = 0.5;
    double jumpUp = 1.1;
    double maxDrop = 4.5;
    double runSpeed = 5.4;
    double gravity = 20.214;
    double jumpSeconds = 0.45;
    std::size_t maxNodes = 120000;
    std::vector<RouteLink> links;
};

// Multi-level walkable collision graph ported from upstream Vv(...)
// (app/site/next/js/OkAdunfX.js:841, char offsets 17498..22462 at 91eb5be).
struct RouteGrid {
    double originX = 0.0;
    double originZ = 0.0;
    double cellSize = 0.5;
    int gridW = 0;
    int gridH = 0;
    int start = -1;
    bool truncated = false;

    std::vector<double> x, y, z;
    std::vector<std::int32_t> edgeStart;
    std::vector<std::int32_t> edgeTo;
    std::vector<double> edgeCost;
    std::vector<std::int32_t> revStart;
    std::vector<std::int32_t> revFrom;
    std::vector<double> revCost;

    // Column index tables matching upstream i / h / f for O(1) nearest() lookup.
    std::vector<std::int32_t> cellStart;
    std::vector<std::uint8_t> cellLayers;
    std::vector<std::int32_t> layerNode;

    [[nodiscard]] int count() const noexcept { return static_cast<int>(x.size()); }
    [[nodiscard]] int nearest(Vec3 pos, double maxHoriz, double maxUp, double maxDown) const;
    [[nodiscard]] int closest(Vec3 pos) const;
};

struct RouteTarget {
    std::string spawnerId;
    int index = 0;
    Vec3 feet{};
    Vec3 head{};
    double chestY = 0.0;
    double hipY = 0.0;
    double shinY = 0.0;
    std::vector<Vec3> lanes;
    int root = -1;
};

struct ReverseField {
    std::vector<double> dist;
    std::vector<std::int32_t> next;
};

struct RoutePlannerStats {
    int nodes = 0;
    int seenNodes = 0;
    int sightRays = 0;
    int regionScans = 0;
};

struct RouteStep {
    std::string spawnerId;
    int order = 0; // 1-based kill order
    Vec3 from{};
    Vec3 head{};
    int together = 1;
    bool hidden = false;
    bool unreachable = false;
};

struct RoutePlan {
    std::vector<RouteStep> steps;
    std::unordered_map<std::string, int> numbers;
    std::vector<Vec3> route;
    double seconds = 0.0;
    double penalty = 0.0;
};

struct RouteResume {
    Vec3 position{};
    std::unordered_set<std::string> alive;
    std::optional<Vec3> aim;
};

struct AimDelta {
    double deltaM = 0.0;
    double distH = 0.0;
};

// Computes vertical head-height error and horizontal distance to headPos
// (Py + distH at OkAdunfX.js:841, offsets 35628..35800 and 37737..37765 at 91eb5be).
[[nodiscard]] AimDelta route_aim_delta(Vec3 eye, Vec3 aimDir, Vec3 headPos);

struct RouteBotSnapshot {
    std::uint32_t id = 0;
    std::string spawnerId;
    Vec3 head{};
    std::vector<Vec3> sightPoints;
    bool alive = true;
    bool visible = true;
};

struct RouteSessionOutput {
    bool ready = false;
    int nextOrder = 0;
    std::optional<std::uint32_t> nextActorId;
    std::optional<AimDelta> aim;
    int total = 0;
    int left = 0;
};

// Merged head-height wall guide segment ported from _y(...) / ah(...)
// (app/site/next/js/OkAdunfX.js:540,841 at 91eb5be).
struct HeadWallLine {
    Vec3 start{};
    Vec3 end{};
    double floorStart = 0.0;
    double floorEnd = 0.0;
};

// Converts map ropes into bidirectional graph links (ly(...) at OkAdunfX.js:841, 22605..23011).
[[nodiscard]] std::vector<RouteLink> build_rope_links(std::span<const MapRope> ropes);

// Builds the multi-level walkable graph seeded at start (Vv(...) at OkAdunfX.js:841, 17677..22462).
[[nodiscard]] std::optional<RouteGrid> build_route_grid(
    const CollisionWorld& collision, Vec3 start, const RouteGridOptions& options);

// Evaluates spawnerPick selection (pI / l0 at CnrSARj_.js:26) for a drill doc.
// Returns nullopt when doc.rules.spawnerPick is unset (all spawners active).
[[nodiscard]] std::optional<std::unordered_set<std::string>> select_route_spawners(
    const SceneDoc& doc, std::optional<std::uint32_t> seedOverride = std::nullopt);

class RoutePlanner;
struct RouteGridBuilder;
struct RouteJobImpl;
struct HeadLineJobImpl;

// Time-sliced head-height wall line builder ported from _y(...)
// (app/site/next/js/OkAdunfX.js:841 at 91eb5be).
class HeadLineJob {
public:
    using Clock = std::chrono::steady_clock;

    ~HeadLineJob();
    HeadLineJob(HeadLineJob&&) noexcept;
    HeadLineJob& operator=(HeadLineJob&&) noexcept;
    HeadLineJob(const HeadLineJob&) = delete;
    HeadLineJob& operator=(const HeadLineJob&) = delete;

    // Runs at least one yield step and continues until `deadline` or completion
    // (port: R(g) do/while loop at app/site/next/js/OkAdunfX.js:841 at 91eb5be).
    bool run(Clock::time_point deadline);
    [[nodiscard]] bool done() const noexcept;
    [[nodiscard]] std::vector<HeadWallLine> take_lines();

private:
    friend class RoutePlanner;
    friend std::vector<HeadWallLine> build_route_head_lines(
        const RouteGrid&, const ProjectileWorld&, double);
    explicit HeadLineJob(std::unique_ptr<HeadLineJobImpl> impl);
    std::unique_ptr<HeadLineJobImpl> impl_;
};

// Synchronously builds merged head-height wall segments from a route grid
// (port: _y(grid, t) at app/site/next/js/OkAdunfX.js:841 at 91eb5be).
[[nodiscard]] std::vector<HeadWallLine> build_route_head_lines(
    const RouteGrid& grid, const ProjectileWorld& projectiles, double headHeight);

// Time-sliced planning job ported from hy.job / ee(...) (OkAdunfX.js:841) at 91eb5be.
class RouteJob {
public:
    using Clock = std::chrono::steady_clock;

    ~RouteJob();
    RouteJob(RouteJob&&) noexcept;
    RouteJob& operator=(RouteJob&&) noexcept;
    RouteJob(const RouteJob&) = delete;
    RouteJob& operator=(const RouteJob&) = delete;

    // Advances the planning job until `deadline` (with at least 0.25 ms per finite
    // slice, matching upstream py = 0.25) or completion. Returns true when done.
    bool run(Clock::time_point deadline);
    [[nodiscard]] bool done() const noexcept;
    [[nodiscard]] std::optional<RoutePlan> take_plan();

private:
    friend class RoutePlanner;
    explicit RouteJob(std::unique_ptr<RouteJobImpl> impl);
    std::unique_ptr<RouteJobImpl> impl_;
};

// Route planner visibility & reverse Dijkstra fields (hy(...) at OkAdunfX.js:841, 24697..35600).
class RoutePlanner {
public:
    ~RoutePlanner();
    RoutePlanner(const RoutePlanner&);
    RoutePlanner& operator=(const RoutePlanner&);
    RoutePlanner(RoutePlanner&&) noexcept;
    RoutePlanner& operator=(RoutePlanner&&) noexcept;

    [[nodiscard]] static std::optional<RoutePlanner> create(
        const SceneDoc& doc, const CollisionWorld& collision,
        const ProjectileWorld& projectiles, const DrillBodies& bodies,
        const MovementRules& movement, const WeaponRules& weapons,
        int beamWidth = 384, bool eagerGrid = true);

    void rebind(const CollisionWorld& collision, const ProjectileWorld& projectiles);

    [[nodiscard]] bool grid_ready() const noexcept { return gridBuilt_; }
    [[nodiscard]] bool grid_failed() const noexcept { return gridFailed_; }
    [[nodiscard]] const RouteGrid& grid() const noexcept { return grid_; }
    [[nodiscard]] std::span<const RouteTarget> targets() const noexcept { return targets_; }
    [[nodiscard]] double eye_height() const noexcept { return eyeHeight_; }
    [[nodiscard]] double head_height() const noexcept { return headHeight_; }
    [[nodiscard]] std::shared_ptr<const std::vector<HeadWallLine>> head_lines() const noexcept
    {
        return headLines_;
    }
    [[nodiscard]] bool head_lines_ready() const noexcept { return headLines_ != nullptr; }
    [[nodiscard]] bool line_job_pending() const noexcept { return lineJob_ != nullptr; }

    // Creates a standalone resumable head-line job for the built route grid
    // (port: _y(grid, t) at app/site/next/js/OkAdunfX.js:841 at 91eb5be).
    [[nodiscard]] HeadLineJob create_head_line_job() const;

    // Starts/resumes the cached head-line job within `deadline`
    // (port: As.headLines / As.lineJob / R(g) at app/site/next/js/OkAdunfX.js:841 at 91eb5be).
    bool advance_head_lines(RouteJob::Clock::time_point deadline);

    // Tests line of sight from eye to target using upstream w(B) sample points
    // (head, chest, shoulders, hip, shin, and strafe lanes) and Fs(n, g, I).
    [[nodiscard]] bool can_see(Vec3 eye, const RouteTarget& target);

    // Memoized visibility bitmask from grid node `node` restricted to `mask`
    // (O(B, V, ae) at OkAdunfX.js:841, 26700..27100).
    [[nodiscard]] std::uint32_t visible_mask(int node, std::uint32_t mask);

    // Computes or returns cached reverse Dijkstra distance/next field for `targetIndex`
    // (D(B, V) + _i at OkAdunfX.js:841, 24174..24515, 28000..28500).
    [[nodiscard]] const ReverseField& target_field(int targetIndex);

    // Creates a resumable time-sliced planning job (a.job(B, V) at OkAdunfX.js:841).
    [[nodiscard]] RouteJob create_job(
        const std::optional<std::unordered_set<std::string>>& allowedSpawners = std::nullopt,
        const std::optional<RouteResume>& resume = std::nullopt);

    // Plans the kill order route over active targets via beam search
    // (ee + L + k + oe at OkAdunfX.js:841, 27100..31500).
    [[nodiscard]] RoutePlan plan(
        const std::optional<std::unordered_set<std::string>>& allowedSpawners = std::nullopt,
        const std::optional<RouteResume>& resume = std::nullopt);

    [[nodiscard]] const std::vector<std::string>& spawner_ids() const noexcept { return spawnerIds_; }

    [[nodiscard]] RoutePlannerStats stats() const noexcept
    {
        return {grid_.count(), seenNodes_, sightRays_, regionScans_};
    }

private:
    friend struct RouteJobImpl;
    friend struct HeadLineJobImpl;
    RoutePlanner(const ProjectileWorld& projectiles, RouteGrid grid,
                 std::vector<RouteTarget> targets, Vec3 startPos, double eyeHeight,
                 double headHeight, int beamWidth);
    RoutePlanner(const ProjectileWorld& projectiles, std::unique_ptr<RouteGridBuilder> gridBuilder,
                 std::vector<RouteTarget> targets, Vec3 startPos, double eyeHeight,
                 double headHeight, int beamWidth);

    [[nodiscard]] std::optional<std::uint32_t> try_visible_mask(
        int node, std::uint32_t mask, RouteJob::Clock::time_point deadline);
    void assign_target_roots();
    void ensure_grid();

    const ProjectileWorld* projectiles_ = nullptr;
    RouteGrid grid_;
    std::unique_ptr<RouteGridBuilder> gridBuilder_;
    bool gridBuilt_ = true;
    bool gridFailed_ = false;
    std::vector<RouteTarget> targets_;
    std::vector<std::string> spawnerIds_;
    Vec3 startPos_{};
    double eyeHeight_ = 1.75;
    double headHeight_ = 1.5;
    int beamWidth_ = 384;

    std::vector<std::uint32_t> seenCache_;
    std::vector<std::uint32_t> testedCache_;
    std::vector<std::optional<ReverseField>> fields_;
    std::shared_ptr<const std::vector<HeadWallLine>> headLines_;
    std::unique_ptr<HeadLineJobImpl> lineJob_;
    int seenNodes_ = 0;
    int sightRays_ = 0;
    int regionScans_ = 0;
};

// Module cache key matching Ny(doc) plus terrain identity (OkAdunfX.js:841 at 91eb5be).
[[nodiscard]] std::string route_planner_cache_key(
    const SceneDoc& doc, std::string_view terrainKey = {});

// Module cache Uy(...) / As (OkAdunfX.js:841 at 91eb5be): reuses the RoutePlanner
// (including its lazily built grid, sight cache, and Dijkstra fields) when key and
// terrain match, rebinding the caller's live collision and projectile worlds.
[[nodiscard]] std::shared_ptr<RoutePlanner> cached_route_planner(
    const SceneDoc& doc, const CollisionWorld& collision,
    const ProjectileWorld& projectiles, const DrillBodies& bodies,
    const MovementRules& movement, const WeaponRules& weapons,
    std::string_view terrainKey = {}, int beamWidth = 384);

// Live route tracking and kill/visibility replanning ported from Vy(...)
// (app/site/next/js/OkAdunfX.js:841, char offsets 36124..39500 at 91eb5be).
class RouteSession {
public:
    RouteSession(
        RoutePlanner planner,
        std::optional<std::unordered_set<std::string>> allowedSpawners = std::nullopt);
    RouteSession(
        std::shared_ptr<RoutePlanner> planner,
        std::optional<std::unordered_set<std::string>> allowedSpawners = std::nullopt,
        const CollisionWorld* collision = nullptr,
        const ProjectileWorld* projectiles = nullptr);
    ~RouteSession();
    RouteSession(RouteSession&&) noexcept;
    RouteSession& operator=(RouteSession&&) noexcept;
    RouteSession(const RouteSession&) = delete;
    RouteSession& operator=(const RouteSession&) = delete;

    // Runs the active planning job to completion (used by synchronous unit tests).
    void advance();
    // Runs the active planning job up to `budget_ms` (Oy = 3 ms running, Dy = 8 ms otherwise).
    void advance(double budget_ms);

    [[nodiscard]] bool ready() const noexcept { return plan_.has_value(); }
    [[nodiscard]] bool job_pending() const noexcept { return job_.has_value(); }
    [[nodiscard]] bool head_lines_ready() const noexcept
    {
        return planner_ && planner_->head_lines_ready();
    }
    [[nodiscard]] bool head_lines_pending() const noexcept
    {
        return planner_ && planner_->line_job_pending();
    }
    [[nodiscard]] std::shared_ptr<const std::vector<HeadWallLine>> head_lines() const noexcept
    {
        return planner_ ? planner_->head_lines() : nullptr;
    }

    [[nodiscard]] RouteSessionOutput update(
        double seconds, Vec3 playerPos, Vec3 eye, Vec3 aimDir,
        std::span<const RouteBotSnapshot> actors, const ProjectileWorld& projectiles);

    [[nodiscard]] int number_of(std::string_view spawnerId) const;
    [[nodiscard]] const RoutePlan* current_plan() const noexcept
    {
        return plan_ ? &*plan_ : nullptr;
    }
    [[nodiscard]] int replan_count() const noexcept { return replanCount_; }
    [[nodiscard]] std::uint64_t advance_count() const noexcept { return advanceCount_; }
    [[nodiscard]] double last_budget_ms() const noexcept { return lastBudgetMs_; }
    [[nodiscard]] double total_budget_ms() const noexcept { return totalBudgetMs_; }
    [[nodiscard]] const RoutePlanner& planner() const noexcept { return *planner_; }

private:
    std::unordered_set<std::string> killed_set() const;
    void apply_plan(const RoutePlan& nextPlan, int killedOffset);
    void check_replan(
        double seconds, Vec3 playerPos, Vec3 eye, Vec3 aimDir,
        std::span<const RouteBotSnapshot> actors, const ProjectileWorld& projectiles);
    void finish_job(std::optional<RoutePlan> nextPlan);

    std::shared_ptr<RoutePlanner> planner_;
    const CollisionWorld* collision_ = nullptr;
    const ProjectileWorld* projectiles_ = nullptr;
    std::optional<std::unordered_set<std::string>> allowed_;
    std::optional<RouteJob> job_;
    bool jobIsReplan_ = false;
    std::unordered_set<std::string> jobRemaining_;
    int jobKilledOffset_ = 0;
    std::optional<RoutePlan> plan_;
    std::unordered_map<std::string, int> numbers_;
    std::vector<std::string> orderQueue_;
    std::unordered_set<std::string> seen_;
    std::unordered_set<std::string> live_;
    double lastCheckSeconds_ = -std::numeric_limits<double>::infinity();
    double lastReplanSeconds_ = -std::numeric_limits<double>::infinity();
    std::string lastSignature_;
    bool pendingInitialKillCheck_ = false;
    int replanCount_ = 0;
    std::uint64_t advanceCount_ = 0;
    double lastBudgetMs_ = 0.0;
    double totalBudgetMs_ = 0.0;
};

} // namespace av::sim
