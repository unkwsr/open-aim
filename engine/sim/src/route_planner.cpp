#include "av/sim/route_planner.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>
#include <numbers>
#include <numeric>
#include <queue>
#include <unordered_map>

namespace av::sim {
namespace {

// Upstream constants from app/site/next/js/OkAdunfX.js:841 (offsets 17498..17676, 22463..22604)
// and BiMsX6Xn.js:48,66 at 91eb5be.
constexpr double kCellSize = 0.5;          // mr
constexpr double kGridPhase = 0.173;       // bi
constexpr double kCapRadius = 0.34;        // vr
constexpr double kHeadroomMin = 1.96;      // fu
constexpr double kCapBottomClear = 0.5;    // pu
constexpr double kCapHalfSeg = (kHeadroomMin - kCapBottomClear) / 2.0 - kCapRadius; // ki = 0.39
constexpr int kMaxLayers = 24;             // Uo
constexpr double kLayerStepDown = 0.1;     // Ov
constexpr std::array<double, 2> kClearanceHeights{0.35, 1.25}; // Nv
constexpr std::array<std::array<int, 2>, 8> kNeighbors{{
    {1, 0}, {-1, 0}, {0, 1}, {0, -1},
    {1, 1}, {1, -1}, {-1, 1}, {-1, -1},
}}; // Mi
constexpr double kLinkRadius = 0.75;       // Ai
constexpr double kLinkMaxDy = 1.2;         // Uv
constexpr double kRopeAttachOffset = 0.98; // Ad + Sd = 0.56 + 0.42
constexpr double kRopeBaseSeconds = 0.6;   // ny
constexpr double kSqrt2 = 1.4142135623730950488;
const double kWalkableMinNy = std::cos(44.765 * std::numbers::pi / 180.0); // br

// Constants from hy(...) (OkAdunfX.js:841, offsets 22463..22604) at 91eb5be.
constexpr double kSightMaxRange = 90.0;    // qv
constexpr double kRegionScanRadius = 30.0; // Zv
constexpr double kBoundsPadXZ = 8.0;       // Bo
constexpr double kBoundsPadUp = 3.0;       // Qv
constexpr double kBoundsPadDown = 5.0;     // Jv
constexpr double kMaxDrop = 4.5;           // ey
constexpr double kJumpSeconds = 0.45;      // ty
constexpr double kStepUpExtra = 0.05;      // Td + 0.05
constexpr double kStepHeight = 0.45;       // Td
constexpr double kMaxJumpUp = 1.1;         // Math.min(1.1, a.jumpHeight)
constexpr double kChestRatio = 0.72;       // sy
constexpr double kHipRatio = 0.5;          // oy
constexpr double kShinRatio = 0.2;         // ay
constexpr double kShoulderOffset = 0.22;   // Ho
constexpr double kSightMargin = 0.03;      // Lf (OkAdunfX.js:39)
constexpr double kGroundSnapUp = 2.5;      // eO (BiMsX6Xn.js:4248 db)
constexpr double kGroundSnapDown = 4.0;    // tO (BiMsX6Xn.js:4248 db)

// Beam search constants from OkAdunfX.js:841 (offsets 22463..22604) at 91eb5be.
constexpr int kMaxMaskTargets = 31;        // Gv
constexpr double kGroupBasePenalty = 1.0;  // $v
constexpr double kGroupOrderPenalty = 4.0; // Kv
constexpr double kFirstKillSeconds = 0.35; // Xv
constexpr double kNextKillSeconds = 0.3;   // Yv
constexpr double kFlickDegPerSec = 450.0;  // Ti
constexpr double kHiddenPenalty = 3.0;     // jv
constexpr double kRadToDeg = 180.0 / std::numbers::pi; // ry

// Replanning throttle intervals from Vy(...) (OkAdunfX.js:841, offset 36100) at 91eb5be.
constexpr double kReplanCheckInterval = 0.1;  // By
constexpr double kReplanCooldown = 0.5;       // Hy

// Time-slicing yield intervals and minimum job slice from OkAdunfX.js:841 at 91eb5be.
constexpr int kGridYieldInterval = 32;        // Hv in Vv(...)
constexpr int kBeamYieldInterval = 64;        // fy in hy(...)
constexpr auto kMinJobSlice = std::chrono::microseconds(250); // py = 0.25 ms in job.run()

// Head-height wall line constants from Ey / _y (OkAdunfX.js:841) at 91eb5be.
constexpr std::array<std::array<int, 2>, 4> kHeadLineDirs{{
    {1, 0}, {-1, 0}, {0, 1}, {0, -1},
}}; // sa
constexpr double kHeadWallOffset = 0.06;         // Ci
constexpr double kHeadWallRayMax = 1.35;         // my
constexpr double kHeadWallRayMin = 0.15;         // vy
constexpr double kHeadWallMaxNy = 0.35;          // yy
constexpr double kHeadWallMinFace = 0.3;         // gy
const double kHeadWallCos8 = std::cos(8.0 * std::numbers::pi / 180.0); // Fi
constexpr double kHeadWallPlaneTol = 0.05;       // Ii
constexpr double kHeadWallClusterSpan = 2.0;     // Pr / Wo / xy
constexpr double kHeadWallMaxDy = 0.25;          // zi
constexpr double kHeadWallDirectGap = 0.75;      // wy
constexpr double kHeadWallBridgeStep = 0.4;      // Li
constexpr double kHeadWallDedupU = 0.12;         // by
constexpr double kHeadWallDedupY = 0.05;         // ky
constexpr double kHeadWallProbeStandoff = 0.25;  // Jn
constexpr double kHeadWallExtendMax = 0.9;       // $a
constexpr double kHeadWallExtendStep = 0.1;      // Pi
constexpr int kHeadWallExtendRefineSteps = 4;    // My
constexpr double kHeadWallExtendClearance = 0.05;// Di
constexpr double kHeadWallMinSegLen = 0.02;      // Ay
constexpr int kHeadLineNodeYieldInterval = 64;   // Sy
constexpr int kHeadLineCompYieldInterval = 16;   // Ty

struct WallSample {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double nx = 0.0;
    double nz = 0.0;
};

// Port: app/site/next/js/OkAdunfX.js:841 (Ey(e, t)) at 91eb5be.
int neighbor_dir_mask(const RouteGrid& grid, int node)
{
    int mask = 0;
    for (int s = grid.edgeStart[node]; s < grid.edgeStart[node + 1]; ++s) {
        const int to = grid.edgeTo[s];
        const double dx = grid.x[to] - grid.x[node];
        const double dz = grid.z[to] - grid.z[node];
        for (int u = 0; u < 4; ++u) {
            const double cx = static_cast<double>(kHeadLineDirs[u][0]) * kCellSize;
            const double cz = static_cast<double>(kHeadLineDirs[u][1]) * kCellSize;
            if (std::abs(dx - cx) < 0.01 && std::abs(dz - cz) < 0.01) {
                mask |= (1 << u);
            }
        }
    }
    return mask;
}

// Port: app/site/next/js/OkAdunfX.js:841 (_y.o) at 91eb5be.
std::optional<WallSample> sample_wall(
    const ProjectileWorld& projectiles,
    double ox, double oy, double oz, double dx, double dz, double maxDist)
{
    const auto hit = projectiles.raycast_solid({ox, oy, oz}, {dx, 0.0, dz}, maxDist);
    if (!hit) {
        return std::nullopt;
    }
    const double nLen = std::hypot(hit->normal.x, hit->normal.y, hit->normal.z);
    const double nScale = nLen > 0.0 ? nLen : 1.0;
    if (std::abs(hit->normal.y / nScale) > kHeadWallMaxNy) {
        return std::nullopt;
    }
    const double hLen = std::hypot(hit->normal.x, hit->normal.z);
    const double hScale = hLen > 0.0 ? hLen : 1.0;
    double wx = hit->normal.x / hScale;
    double wz = hit->normal.z / hScale;
    if (wx * dx + wz * dz > 0.0) {
        wx = -wx;
        wz = -wz;
    }
    return WallSample{ox + dx * hit->distance, oy, oz + dz * hit->distance, wx, wz};
}

bool timed_out(RouteJob::Clock::time_point deadline)
{
    return deadline != RouteJob::Clock::time_point::max()
        && RouteJob::Clock::now() >= deadline;
}

int js_round(double v)
{
    return static_cast<int>(std::floor(v + 0.5));
}

Vec3 to_vec3(const ScenePoint& p)
{
    return {p.x, p.y, p.z};
}

template <class BehaviorT>
const BehaviorT* find_behavior(const SceneActor& actor)
{
    for (const auto& b : actor.behaviors) {
        if (const auto* ptr = b.as<BehaviorT>()) {
            return ptr;
        }
    }
    return nullptr;
}

const SceneActor* find_actor(const SceneDoc& doc, std::string_view id)
{
    for (const auto& actor : doc.actors) {
        if (actor.id == id) {
            return &actor;
        }
    }
    return nullptr;
}

// Port: app/site/next/js/BiMsX6Xn.js:4231 (mh) & CnrSARj_.js:26 (pI) at 91eb5be.
struct UpstreamRng {
    std::uint32_t seed = 0;
    std::uint32_t state = 0;

    explicit UpstreamRng(std::uint32_t s) : seed(s), state(s) {}

    double next()
    {
        state += 1831565813u;
        std::uint32_t r = (state ^ (state >> 15)) * (state | 1u);
        r ^= r + (r ^ (r >> 7)) * (r | 61u);
        return static_cast<double>(r ^ (r >> 14)) / 4294967296.0;
    }

    UpstreamRng fork(std::uint32_t salt) const
    {
        return UpstreamRng{(seed ^ salt) * 2654435761u ^ (salt << 16)};
    }
};

// Port: app/site/next/js/OkAdunfX.js:841 (cy, offsets 23054..23278) at 91eb5be.
Vec3 spawner_feet(const SceneSpawner& spawner, const SceneActor& actor,
                  const CollisionWorld& collision)
{
    if (const auto* cross = find_behavior<CrossBehavior>(actor)) {
        if (!cross->waypoints.empty()) {
            return to_vec3(cross->waypoints.front());
        }
    }
    Vec3 pos = to_vec3(spawner.position);
    if (spawner.groundSnap.value_or(false)) {
        const Vec3 probe{pos.x, pos.y + kGroundSnapUp, pos.z};
        if (const auto hit = collision.ray_hit(
                probe, {0.0, -1.0, 0.0}, kGroundSnapUp + kGroundSnapDown, kWalkableMinNy)) {
            pos.y = probe.y - *hit;
        }
    }
    return pos;
}

// Port: app/site/next/js/OkAdunfX.js:841 (uy, offsets 23279..23558) at 91eb5be.
std::vector<Vec3> strafe_lanes(const SceneSpawner& spawner, const SceneActor& actor, Vec3 feet)
{
    if (actor.body.shape != BodyShape::humanoid) {
        return {};
    }
    const auto* strafe = find_behavior<StrafeBehavior>(actor);
    if (!strafe) {
        return {};
    }
    const double half = std::max(strafe->travel.min, strafe->travel.max) / 2.0;
    if (!(half > 0.3)) {
        return {};
    }
    const double rotY = spawner.rotationY.value_or(0.0);
    const double c = std::cos(rotY);
    const double s = -std::sin(rotY);
    return {
        {feet.x + c * half, feet.y, feet.z + s * half},
        {feet.x - c * half, feet.y, feet.z - s * half},
    };
}

// Port: app/site/next/js/OkAdunfX.js:841 (_i, offsets 24174..24515) at 91eb5be.
ReverseField reverse_dijkstra(const RouteGrid& grid, std::span<const int> seeds)
{
    const int n = grid.count();
    ReverseField field;
    field.dist.assign(n, std::numeric_limits<double>::infinity());
    field.next.assign(n, -1);

    struct Entry {
        double cost;
        int node;
        bool operator>(const Entry& other) const noexcept { return cost > other.cost; }
    };
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> heap;
    for (const int seed : seeds) {
        if (seed >= 0 && seed < n) {
            field.dist[seed] = 0.0;
            heap.push({0.0, seed});
        }
    }
    while (!heap.empty()) {
        const auto [curDist, node] = heap.top();
        heap.pop();
        if (curDist > field.dist[node]) {
            continue;
        }
        for (int e = grid.revStart[node]; e < grid.revStart[node + 1]; ++e) {
            const int from = grid.revFrom[e];
            const double nextDist = curDist + grid.revCost[e];
            if (nextDist < field.dist[from]) {
                field.dist[from] = nextDist;
                field.next[from] = node;
                heap.push({nextDist, from});
            }
        }
    }
    return field;
}

} // namespace

// Port: app/site/next/js/OkAdunfX.js:841 (ly, char offsets 22605..23011) at 91eb5be.
std::vector<RouteLink> build_rope_links(std::span<const MapRope> ropes)
{
    std::vector<RouteLink> links;
    for (const auto& rope : ropes) {
        if (rope.points.size() < 2) {
            continue;
        }
        double length = 0.0;
        for (std::size_t i = 1; i < rope.points.size(); ++i) {
            const Vec3 d = rope.points[i] - rope.points[i - 1];
            length += std::hypot(d.x, d.y, d.z);
        }
        const double speed = std::max(1.0, rope.runSpeed / 100.0);
        const double seconds = kRopeBaseSeconds + length / speed;
        const Vec3 p{rope.points.front().x, rope.points.front().y - kRopeAttachOffset,
                     rope.points.front().z};
        const Vec3 v{rope.points.back().x, rope.points.back().y - kRopeAttachOffset,
                     rope.points.back().z};
        links.push_back({p, v, seconds});
        links.push_back({v, p, seconds});
    }
    return links;
}

// Port: app/site/next/js/OkAdunfX.js:841 (nearest on Vv result, offsets 21950..22462) at 91eb5be.
int RouteGrid::nearest(Vec3 pos, double maxHoriz, double maxUp, double maxDown) const
{
    if (gridW <= 0 || gridH <= 0 || cellSize <= 0.0) {
        return -1;
    }
    const int radiusCells = static_cast<int>(std::ceil(maxHoriz / cellSize));
    const int cx = js_round((pos.x - originX) / cellSize);
    const int cz = js_round((pos.z - originZ) / cellSize);
    int best = -1;
    double bestDist = std::numeric_limits<double>::infinity();
    for (int dx = -radiusCells; dx <= radiusCells; ++dx) {
        for (int dz = -radiusCells; dz <= radiusCells; ++dz) {
            const int gx = cx + dx;
            const int gz = cz + dz;
            if (gx < 0 || gz < 0 || gx >= gridW || gz >= gridH) {
                continue;
            }
            const int cell = gx * gridH + gz;
            const int startIdx = cellStart[cell];
            if (startIdx < 0) {
                continue;
            }
            const int layers = cellLayers[cell];
            for (int layer = 0; layer < layers; ++layer) {
                const int node = layerNode[startIdx + layer];
                if (node < 0) {
                    continue;
                }
                const double dy = y[node] - pos.y;
                if (dy > maxUp || dy < -maxDown) {
                    continue;
                }
                const double horiz = std::hypot(x[node] - pos.x, z[node] - pos.z);
                if (horiz > maxHoriz) {
                    continue;
                }
                const double dist = std::hypot(horiz, dy);
                if (dist < bestDist) {
                    bestDist = dist;
                    best = node;
                }
            }
        }
    }
    return best;
}

// Port: app/site/next/js/OkAdunfX.js:841 (Ei, offsets 24038..24173) at 91eb5be.
int RouteGrid::closest(Vec3 pos) const
{
    int best = -1;
    double bestDist = std::numeric_limits<double>::infinity();
    for (int i = 0; i < count(); ++i) {
        const double dist = std::hypot(x[i] - pos.x, y[i] - pos.y, z[i] - pos.z);
        if (dist < bestDist) {
            bestDist = dist;
            best = i;
        }
    }
    return best;
}

// Resumable multi-level grid builder ported from Vv(...) (OkAdunfX.js:841 at 91eb5be).
struct RouteGridBuilder {
    struct Edge {
        std::int32_t to;
        double cost;
    };

    const CollisionWorld* collision = nullptr;
    Vec3 start{};
    RouteGridOptions options;

    double r = 0.0;
    double u = 0.0;
    int c = 1;
    int l = 1;
    std::size_t maxNodes = 0;

    std::vector<std::int32_t> i;
    std::vector<std::uint8_t> h;
    std::vector<double> d;
    std::vector<double> p;
    std::vector<std::uint8_t> v;
    std::vector<std::int32_t> f;

    std::vector<double> m;
    std::vector<double> A;
    std::vector<double> b;
    std::vector<std::int32_t> C;
    std::vector<std::int32_t> E;
    std::vector<std::vector<Edge>> y;
    std::unordered_map<std::uint64_t, bool> clearCache;
    std::unordered_map<std::int32_t, std::vector<std::size_t>> linkMap;
    std::vector<int> P;
    int startNode = -1;
    std::size_t qIdx = 0;
    bool initialized = false;
    bool truncated = false;
    bool done = false;
    bool failed = false;
    RouteGrid grid;

    RouteGridBuilder(const CollisionWorld& col, Vec3 startPos, RouteGridOptions opts)
        : collision(&col), start(startPos), options(std::move(opts))
    {
    }

    void ensure_column(int cell)
    {
        if (i[cell] != -1) {
            return;
        }
        const int gx = cell / l;
        const int gz = cell - gx * l;
        const double wx = r + gx * kCellSize;
        const double wz = u + gz * kCellSize;
        i[cell] = static_cast<std::int32_t>(d.size());
        double ne = options.bounds.maxY;
        std::uint8_t ie = 0;
        double K = std::numeric_limits<double>::infinity();
        while (ie < kMaxLayers && ne > options.bounds.minY) {
            const auto hit = collision->ray_hit(
                {wx, ne, wz}, {0.0, -1.0, 0.0}, ne - options.bounds.minY, kWalkableMinNy);
            if (!hit) {
                break;
            }
            const double pe = ne - *hit;
            ie += 1;
            ne = pe - kLayerStepDown;
            d.push_back(pe);
            p.push_back(K - pe);
            v.push_back(0);
            f.push_back(-1);
            K = pe;
        }
        h[cell] = ie;
    }

    bool valid(int cell, int layerIdx)
    {
        const std::uint8_t state = v[layerIdx];
        if (state != 0) {
            return state == 1;
        }
        bool ok = p[layerIdx] >= kHeadroomMin;
        if (ok) {
            const int gx = cell / l;
            const int gz = cell - gx * l;
            const double wx = r + gx * kCellSize;
            const double wz = u + gz * kCellSize;
            const double wy = d[layerIdx];
            ok = !collision->overlaps_capsule(
                     {wx, wy + kCapBottomClear + kCapRadius + kCapHalfSeg, wz},
                     kCapRadius, kCapHalfSeg)
                && !collision->in_kill_volume({wx, wy + 0.5, wz});
        }
        v[layerIdx] = ok ? 1 : 2;
        return ok;
    }

    int make_node(int cell, int layer)
    {
        const int layerIdx = i[cell] + layer;
        const int existing = f[layerIdx];
        if (existing >= 0) {
            return existing;
        }
        if (m.size() >= maxNodes) {
            truncated = true;
            return -1;
        }
        const int node = static_cast<int>(m.size());
        const int gx = cell / l;
        const int gz = cell - gx * l;
        m.push_back(r + gx * kCellSize);
        A.push_back(d[layerIdx]);
        b.push_back(u + gz * kCellSize);
        C.push_back(cell);
        E.push_back(layerIdx);
        y.emplace_back();
        f[layerIdx] = node;
        P.push_back(node);
        return node;
    }

    bool clear_horiz(double ax, double az, double bx, double bz, double baseY) const
    {
        const double dx = bx - ax;
        const double dz = bz - az;
        const double len = std::hypot(dx, dz);
        if (len < 1e-9) {
            return true;
        }
        const double nx = dx / len;
        const double nz = dz / len;
        for (const double ch : kClearanceHeights) {
            if (collision->ray_blocked({ax, baseY + ch, az}, {nx, 0.0, nz}, len)) {
                return false;
            }
        }
        return true;
    }

    struct StepMatch {
        int walk = -1;
        int jump = -1;
    };

    StepMatch match_layer(int cell, double fromY)
    {
        ensure_column(cell);
        const int base = i[cell];
        const int layers = h[cell];
        int walk = -1;
        int jump = -1;
        int firstJump = -1;
        for (int layer = 0; layer < layers; ++layer) {
            const double floorY = d[base + layer];
            if (floorY <= fromY + options.stepUp) {
                if (floorY >= fromY - options.maxDrop && valid(cell, base + layer)) {
                    walk = layer;
                }
                break;
            }
            if (floorY <= fromY + options.jumpUp && firstJump < 0) {
                firstJump = layer;
            }
        }
        if (firstJump >= 0 && valid(cell, base + firstJump)) {
            jump = firstJump;
        }
        return {walk, jump};
    }

    double edge_cost(double dist, double dy) const
    {
        double cost = dist / options.runSpeed;
        if (dy > options.stepUp) {
            cost += options.jumpSeconds;
        } else if (dy < -0.5) {
            cost += std::sqrt(2.0 * (-dy) / options.gravity);
        }
        return cost;
    }

    bool try_connect(int fromNode, int toCell, int toLayer, double dist)
    {
        const int toLayerIdx = i[toCell] + toLayer;
        const double toY = d[toLayerIdx];
        const double fromY = A[fromNode];
        if (std::abs(toY - fromY) > options.stepUp || dist > kCellSize * kSqrt2) {
            const std::uint64_t a = static_cast<std::uint64_t>(E[fromNode]);
            const std::uint64_t bIdx = static_cast<std::uint64_t>(toLayerIdx);
            const std::uint64_t key = a < bIdx ? ((a << 32) | bIdx) : ((bIdx << 32) | a);
            auto it = clearCache.find(key);
            if (it == clearCache.end()) {
                const int gx = toCell / l;
                const int gz = toCell - gx * l;
                const bool ok = clear_horiz(
                    m[fromNode], b[fromNode], r + gx * kCellSize, u + gz * kCellSize,
                    std::max(fromY, toY));
                it = clearCache.emplace(key, ok).first;
            }
            if (!it->second) {
                return false;
            }
        }
        const int toNode = make_node(toCell, toLayer);
        if (toNode < 0) {
            return false;
        }
        y[fromNode].push_back({toNode, edge_cost(dist, toY - fromY)});
        return true;
    }

    int seed_point(Vec3 pos)
    {
        const int cx = js_round((pos.x - r) / kCellSize);
        const int cz = js_round((pos.z - u) / kCellSize);
        for (int ring = 0; ring <= 3; ++ring) {
            int bestCell = -1;
            int bestLayer = -1;
            double bestScore = std::numeric_limits<double>::infinity();
            for (int dx = -ring; dx <= ring; ++dx) {
                for (int dz = -ring; dz <= ring; ++dz) {
                    if (std::max(std::abs(dx), std::abs(dz)) != ring) {
                        continue;
                    }
                    const int gx = cx + dx;
                    const int gz = cz + dz;
                    if (gx < 0 || gz < 0 || gx >= c || gz >= l) {
                        continue;
                    }
                    const int cell = gx * l + gz;
                    ensure_column(cell);
                    for (int layer = 0; layer < h[cell]; ++layer) {
                        const double floorY = d[i[cell] + layer];
                        const double dy = pos.y - floorY;
                        if (dy < -1.0 || dy > 1.5) {
                            continue;
                        }
                        const double score = std::abs(dy) + std::hypot(dx, dz) * kCellSize;
                        if (score < bestScore && valid(cell, i[cell] + layer)) {
                            bestScore = score;
                            bestCell = cell;
                            bestLayer = layer;
                        }
                    }
                }
            }
            if (bestCell >= 0) {
                return make_node(bestCell, bestLayer);
            }
        }
        return -1;
    }

    void expand(int node)
    {
        const int cell = C[node];
        const int gx = cell / l;
        const int gz = cell - gx * l;
        const double nodeY = A[node];
        std::array<bool, 4> cardinalOk{false, false, false, false};
        for (int dirIdx = 0; dirIdx < 8; ++dirIdx) {
            const int ox = kNeighbors[dirIdx][0];
            const int oz = kNeighbors[dirIdx][1];
            const int nx = gx + ox;
            const int nz = gz + oz;
            if (nx < 0 || nz < 0 || nx >= c || nz >= l) {
                continue;
            }
            if (dirIdx >= 4) {
                const int cxIdx = ox > 0 ? 0 : 1;
                const int czIdx = oz > 0 ? 2 : 3;
                if (!cardinalOk[cxIdx] || !cardinalOk[czIdx]) {
                    continue;
                }
            }
            const int nextCell = nx * l + nz;
            const auto [walkLayer, jumpLayer] = match_layer(nextCell, nodeY);
            const double dist = kCellSize * (dirIdx >= 4 ? kSqrt2 : 1.0);
            if (walkLayer >= 0 && try_connect(node, nextCell, walkLayer, dist) && dirIdx < 4) {
                cardinalOk[dirIdx] = true;
            }
            const bool jumpOk = jumpLayer >= 0 && try_connect(node, nextCell, jumpLayer, dist);
            if (dirIdx < 4 && walkLayer < 0 && !jumpOk) {
                const int gx2 = gx + 2 * ox;
                const int gz2 = gz + 2 * oz;
                if (gx2 >= 0 && gz2 >= 0 && gx2 < c && gz2 < l) {
                    const int gapCell = gx2 * l + gz2;
                    const auto gap = match_layer(gapCell, nodeY);
                    if (gap.jump >= 0) {
                        try_connect(node, gapCell, gap.jump, 2.0 * kCellSize);
                    } else if (gap.walk >= 0 && d[i[gapCell] + gap.walk] < nodeY - options.stepUp) {
                        try_connect(node, gapCell, gap.walk, 2.0 * kCellSize);
                    }
                }
            }
        }
        if (const auto it = linkMap.find(cell); it != linkMap.end()) {
            for (const std::size_t linkIdx : it->second) {
                const RouteLink& link = options.links[linkIdx];
                if (std::abs(nodeY - link.from.y) > kLinkMaxDy
                    || std::hypot(m[node] - link.from.x, b[node] - link.from.z) > kLinkRadius) {
                    continue;
                }
                const int toNode = seed_point(link.to);
                if (toNode >= 0 && toNode != node) {
                    y[node].push_back({toNode, link.seconds});
                }
            }
        }
    }

    void init()
    {
        if (initialized) {
            return;
        }
        initialized = true;
        const RouteBounds& s = options.bounds;
        r = std::floor(s.minX) + kGridPhase;
        u = std::floor(s.minZ) + kGridPhase;
        c = std::max(1, static_cast<int>(std::ceil((s.maxX - r) / kCellSize)) + 1);
        l = std::max(1, static_cast<int>(std::ceil((s.maxZ - u) / kCellSize)) + 1);
        maxNodes = options.maxNodes;

        i.assign(static_cast<std::size_t>(c) * l, -1);
        h.assign(static_cast<std::size_t>(c) * l, 0);

        for (std::size_t linkIdx = 0; linkIdx < options.links.size(); ++linkIdx) {
            const auto& link = options.links[linkIdx];
            const int gx0 = js_round((link.from.x - r) / kCellSize);
            const int gz0 = js_round((link.from.z - u) / kCellSize);
            const int rad = static_cast<int>(std::ceil(kLinkRadius / kCellSize));
            for (int dx = -rad; dx <= rad; ++dx) {
                for (int dz = -rad; dz <= rad; ++dz) {
                    const int gx = gx0 + dx;
                    const int gz = gz0 + dz;
                    if (gx < 0 || gz < 0 || gx >= c || gz >= l) {
                        continue;
                    }
                    linkMap[gx * l + gz].push_back(linkIdx);
                }
            }
        }

        startNode = seed_point(start);
        if (startNode < 0) {
            done = true;
            failed = true;
        }
    }

    void finalize()
    {
        const int H = static_cast<int>(m.size());
        grid.originX = r;
        grid.originZ = u;
        grid.cellSize = kCellSize;
        grid.gridW = c;
        grid.gridH = l;
        grid.start = startNode;
        grid.truncated = truncated;
        grid.x = std::move(m);
        grid.y = std::move(A);
        grid.z = std::move(b);
        grid.cellStart = std::move(i);
        grid.cellLayers = std::move(h);
        grid.layerNode = std::move(f);

        grid.edgeStart.assign(H + 1, 0);
        for (int idx = 0; idx < H; ++idx) {
            grid.edgeStart[idx + 1] = grid.edgeStart[idx] + static_cast<std::int32_t>(y[idx].size());
        }
        const int totalEdges = grid.edgeStart[H];
        grid.edgeTo.resize(totalEdges);
        grid.edgeCost.resize(totalEdges);
        std::vector<std::int32_t> inDeg(H + 1, 0);
        for (int idx = 0; idx < H; ++idx) {
            int write = grid.edgeStart[idx];
            for (const auto& edge : y[idx]) {
                grid.edgeTo[write] = edge.to;
                grid.edgeCost[write] = edge.cost;
                inDeg[edge.to + 1] += 1;
                write += 1;
            }
        }
        grid.revStart.assign(H + 1, 0);
        for (int idx = 0; idx < H; ++idx) {
            grid.revStart[idx + 1] = grid.revStart[idx] + inDeg[idx + 1];
        }
        grid.revFrom.resize(totalEdges);
        grid.revCost.resize(totalEdges);
        auto revWrite = std::vector<std::int32_t>(grid.revStart.begin(), grid.revStart.begin() + H);
        for (int idx = 0; idx < H; ++idx) {
            for (int eIdx = grid.edgeStart[idx]; eIdx < grid.edgeStart[idx + 1]; ++eIdx) {
                const int to = grid.edgeTo[eIdx];
                grid.revFrom[revWrite[to]] = idx;
                grid.revCost[revWrite[to]] = grid.edgeCost[eIdx];
                revWrite[to] += 1;
            }
        }
        done = true;
    }

    bool step_chunk()
    {
        if (done) {
            return true;
        }
        if (!initialized) {
            init();
            if (done) {
                return true;
            }
        }
        for (int step = 0; step < kGridYieldInterval && qIdx < P.size(); ++step, ++qIdx) {
            expand(P[qIdx]);
        }
        if (qIdx >= P.size()) {
            finalize();
        }
        return done;
    }
};

// Port: app/site/next/js/OkAdunfX.js:841 (Vv, char offsets 17677..22462) at 91eb5be.
std::optional<RouteGrid> build_route_grid(
    const CollisionWorld& collision, Vec3 start, const RouteGridOptions& options)
{
    RouteGridBuilder builder(collision, start, options);
    while (!builder.step_chunk()) {
    }
    if (builder.failed) {
        return std::nullopt;
    }
    return std::move(builder.grid);
}

// Port: app/site/next/js/CnrSARj_.js:26 (pI, salt VI = 24301) at 91eb5be.
std::optional<std::unordered_set<std::string>> select_route_spawners(
    const SceneDoc& doc, std::optional<std::uint32_t> seedOverride)
{
    if (!doc.rules.spawnerPick) {
        return std::nullopt;
    }
    const auto& pick = *doc.rules.spawnerPick;
    const std::unordered_set<std::string_view> poolSet(pick.pool.begin(), pick.pool.end());
    std::unordered_set<std::string> selected;
    std::vector<std::string> candidates;
    for (const auto& spawner : doc.spawners) {
        if (poolSet.contains(spawner.id)) {
            candidates.push_back(spawner.id);
        } else {
            selected.insert(spawner.id);
        }
    }
    const std::size_t count = std::min(
        candidates.size(), static_cast<std::size_t>(std::max<std::int64_t>(0, pick.count)));
    const std::uint32_t seed = seedOverride.value_or(static_cast<std::uint32_t>(doc.meta.seed));
    auto rng = UpstreamRng(seed).fork(24301u);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t swapIdx = i + static_cast<std::size_t>(
            std::floor(rng.next() * static_cast<double>(candidates.size() - i)));
        std::swap(candidates[i], candidates[swapIdx]);
        selected.insert(candidates[i]);
    }
    return selected;
}

namespace {

struct BeamState {
    std::uint32_t mask = 0u;
    int node = -1;
    double cost = 0.0;
    double penalty = 0.0;
    int parent = -1;
    std::vector<int> kills;
    int together = 0;
    bool forced = false;
    std::vector<int> path;
    std::optional<Vec3> aim;
};

struct GroupOrder {
    std::vector<int> order;
    double seconds = 0.0;
    double penalty = 0.0;
};

Vec3 unit_aim_dir(const RouteGrid& grid, double eyeHeight, int node, const RouteTarget& target)
{
    const double dx = target.head.x - grid.x[node];
    const double dy = target.head.y - (grid.y[node] + eyeHeight);
    const double dz = target.head.z - grid.z[node];
    const double len = std::hypot(dx, dy, dz);
    return len > 0.0 ? Vec3{dx / len, dy / len, dz / len} : Vec3{0.0, 0.0, -1.0};
}

double aim_angle_deg(Vec3 a, Vec3 b)
{
    const double d = std::clamp(a.x * b.x + a.y * b.y + a.z * b.z, -1.0, 1.0);
    return std::acos(d) * kRadToDeg;
}

GroupOrder order_kill_group(
    const RouteGrid& grid, std::span<const RouteTarget> targets, double eyeHeight,
    int node, std::span<const int> group, const std::optional<Vec3>& curAim)
{
    const int re = static_cast<int>(group.size());
    std::vector<Vec3> dirs;
    dirs.reserve(re);
    for (const int idx : group) {
        dirs.push_back(unit_aim_dir(grid, eyeHeight, node, targets[idx]));
    }
    auto evalOrder = [&](std::span<const int> q) -> std::pair<double, double> {
        double sec = 0.0;
        double pen = kGroupBasePenalty * static_cast<double>(re - 1);
        for (int k = 0; k < re; ++k) {
            const double shot = k == 0
                ? kFirstKillSeconds
                    + (curAim ? aim_angle_deg(*curAim, dirs[q[0]]) / kFlickDegPerSec : 0.0)
                : kNextKillSeconds
                    + aim_angle_deg(dirs[q[k - 1]], dirs[q[k]]) / kFlickDegPerSec;
            sec += shot;
            pen += kGroupOrderPenalty * shot * static_cast<double>(re - k - 1);
        }
        return {sec, pen};
    };

    std::vector<int> bestSeq;
    double bestSec = std::numeric_limits<double>::infinity();
    double bestPen = 0.0;
    if (re <= 5) {
        std::vector<int> q(re);
        for (int k = 0; k < re; ++k) {
            q[k] = k;
        }
        auto search = [&](auto& self, int depth) -> void {
            if (depth == re) {
                const auto [sec, pen] = evalOrder(q);
                if (sec + pen < bestSec + bestPen - 1e-12) {
                    bestSec = sec;
                    bestPen = pen;
                    bestSeq = q;
                }
                return;
            }
            for (int k = depth; k < re; ++k) {
                std::swap(q[depth], q[k]);
                self(self, depth + 1);
                std::swap(q[depth], q[k]);
            }
        };
        search(search, 0);
    } else {
        std::vector<int> rem(re);
        for (int k = 0; k < re; ++k) {
            rem[k] = k;
        }
        int first = 0;
        if (curAim) {
            for (int k = 1; k < re; ++k) {
                if (aim_angle_deg(*curAim, dirs[k]) < aim_angle_deg(*curAim, dirs[first])) {
                    first = k;
                }
            }
        }
        int cur = rem[first];
        rem.erase(rem.begin() + first);
        bestSeq.push_back(cur);
        while (!rem.empty()) {
            int bestNext = 0;
            double bestAng = aim_angle_deg(dirs[cur], dirs[rem[0]]);
            for (int k = 1; k < static_cast<int>(rem.size()); ++k) {
                const double ang = aim_angle_deg(dirs[cur], dirs[rem[k]]);
                if (ang < bestAng) {
                    bestAng = ang;
                    bestNext = k;
                }
            }
            cur = rem[bestNext];
            rem.erase(rem.begin() + bestNext);
            bestSeq.push_back(cur);
        }
        std::tie(bestSec, bestPen) = evalOrder(bestSeq);
    }
    std::vector<int> outOrder;
    outOrder.reserve(re);
    for (const int pos : bestSeq) {
        outOrder.push_back(group[pos]);
    }
    return {std::move(outOrder), bestSec, bestPen};
}

} // namespace

struct RouteJobImpl {
    using Clock = RouteJob::Clock;
    enum class Phase { grid, fields, beam, finalize, done };
    enum class FieldStage { check_root, scan_nodes };

    RoutePlanner* planner = nullptr;
    std::optional<std::unordered_set<std::string>> allowedSpawners;
    std::optional<RouteResume> resume;

    Phase phase = Phase::grid;
    std::vector<const RouteTarget*> activeAll;
    std::vector<const RouteTarget*> reachable;
    std::uint32_t targetMask = 0u;
    int totalCount = 0;
    int startNode = -1;
    Vec3 resumeOrigin{};
    bool setupDone = false;

    // Field build state (D(B, V))
    std::size_t fieldTargetIdx = 0;
    FieldStage fieldStage = FieldStage::check_root;
    bool scanNearPass = true;
    int scanNode = 0;
    std::vector<int> scanSeeds;

    // Beam search state (ee + L)
    std::vector<BeamState> arena;
    std::vector<std::unordered_map<std::uint64_t, int>> buckets;
    int bestComplete = -1;
    int bestPartial = 0;
    int level = 0;
    bool levelPrepared = false;
    std::vector<int> layerStates;
    std::size_t layerStatePos = 0;
    bool stateBestUpdated = false;
    std::size_t targetPos = 0;
    int expansionCount = 0;

    std::optional<RoutePlan> result;

    void prepare_search()
    {
        if (setupDone) {
            return;
        }
        setupDone = true;
        activeAll.clear();
        reachable.clear();
        targetMask = 0u;
        for (const auto& t : planner->targets_) {
            if (allowedSpawners && !allowedSpawners->contains(t.spawnerId)) {
                continue;
            }
            if (resume && !resume->alive.contains(t.spawnerId)) {
                continue;
            }
            activeAll.push_back(&t);
            if (t.root >= 0 && t.index < kMaxMaskTargets) {
                reachable.push_back(&t);
                targetMask |= (1u << t.index);
            }
        }
        totalCount = std::popcount(targetMask);
        startNode = planner->grid_.start;
        if (resume) {
            startNode = planner->grid_.nearest(resume->position, 1.2, 1.0, 1.6);
            if (startNode < 0) {
                startNode = planner->grid_.closest(resume->position);
            }
        }
        resumeOrigin = resume ? resume->position : planner->startPos_;
    }

    void init_beam()
    {
        arena.clear();
        arena.push_back(BeamState{
            0u, startNode, 0.0, 0.0, -1, {}, 0, false, {},
            resume ? resume->aim : std::nullopt});
        buckets.assign(static_cast<std::size_t>(totalCount + 1), {});
        buckets[0][0] = 0;
        bestComplete = totalCount == 0 ? 0 : -1;
        bestPartial = 0;
        level = 0;
        levelPrepared = false;
        layerStates.clear();
        layerStatePos = 0;
        stateBestUpdated = false;
        targetPos = 0;
        expansionCount = 0;
    }

    // Returns false when timed out (yields); true when step produced `out` (possibly nullopt).
    bool expand_beam_step(int stateIdx, const RouteTarget& target, std::uint32_t remMask,
                          Clock::time_point deadline, std::optional<BeamState>& out)
    {
        out.reset();
        const BeamState& st = arena[stateIdx];
        const ReverseField& field = *planner->fields_[target.index];
        if (!std::isfinite(field.dist[st.node])) {
            return true;
        }
        int se = st.node;
        double travel = 0.0;
        std::vector<int> path;
        auto seenOpt = planner->try_visible_mask(se, remMask, deadline);
        if (!seenOpt) {
            return false;
        }
        std::uint32_t seenMask = *seenOpt;
        bool forced = false;
        while (seenMask == 0u) {
            if (field.dist[se] == 0.0) {
                forced = true;
                seenMask = (1u << target.index);
                break;
            }
            const int nextNode = field.next[se];
            if (nextNode < 0) {
                return true;
            }
            travel += field.dist[se] - field.dist[nextNode];
            se = nextNode;
            path.push_back(se);
            seenOpt = planner->try_visible_mask(se, remMask, deadline);
            if (!seenOpt) {
                return false;
            }
            seenMask = *seenOpt;
        }
        std::vector<int> group;
        for (std::uint32_t m = seenMask; m != 0u; m &= (m - 1u)) {
            group.push_back(std::countr_zero(m));
        }
        const auto ord = order_kill_group(
            planner->grid_, planner->targets_, planner->eyeHeight_,
            se, group, path.empty() ? st.aim : std::nullopt);
        const double stepPenalty = ord.penalty + (forced ? kHiddenPenalty : 0.0);
        out = BeamState{
            st.mask | seenMask,
            se,
            st.cost + travel + ord.seconds + stepPenalty,
            st.penalty + stepPenalty,
            stateIdx,
            std::move(ord.order),
            static_cast<int>(group.size()),
            forced,
            std::move(path),
            std::nullopt,
        };
        return true;
    }

    void finalize_plan()
    {
        const int winnerIdx = bestComplete >= 0 ? bestComplete : bestPartial;
        std::vector<int> chain;
        for (int cur = winnerIdx; cur >= 0 && arena[cur].parent >= 0; cur = arena[cur].parent) {
            chain.push_back(cur);
        }
        std::reverse(chain.begin(), chain.end());

        auto nodePos = [&](int node) -> Vec3 {
            return {planner->grid_.x[node], planner->grid_.y[node], planner->grid_.z[node]};
        };

        RoutePlan plan;
        plan.route.push_back(resumeOrigin);
        if (startNode >= 0) {
            plan.route.push_back(nodePos(startNode));
        }
        double prevCost = 0.0;
        double prevPenalty = 0.0;
        for (const int stIdx : chain) {
            const BeamState& st = arena[stIdx];
            for (const int pNode : st.path) {
                plan.route.push_back(nodePos(pNode));
            }
            const Vec3 fromPos = nodePos(st.node);
            for (const int targetIdx : st.kills) {
                const RouteTarget& target = planner->targets_[targetIdx];
                const int orderNum = static_cast<int>(plan.steps.size()) + 1;
                plan.steps.push_back({
                    target.spawnerId, orderNum, fromPos, target.head,
                    st.together, st.forced, false});
                plan.numbers[target.spawnerId] = orderNum;
            }
            plan.seconds += st.cost - prevCost - (st.penalty - prevPenalty);
            prevCost = st.cost;
            prevPenalty = st.penalty;
        }
        plan.penalty = arena[winnerIdx].penalty;

        const Vec3 endPos = plan.route.back();
        std::vector<const RouteTarget*> leftover;
        for (const RouteTarget* t : activeAll) {
            if (!plan.numbers.contains(t->spawnerId)) {
                leftover.push_back(t);
            }
        }
        std::sort(leftover.begin(), leftover.end(), [&](const RouteTarget* a, const RouteTarget* b) {
            const double da = std::hypot(a->feet.x - endPos.x, a->feet.z - endPos.z);
            const double db = std::hypot(b->feet.x - endPos.x, b->feet.z - endPos.z);
            return da < db || (da == db && a->index < b->index);
        });
        for (const RouteTarget* t : leftover) {
            const int orderNum = static_cast<int>(plan.steps.size()) + 1;
            plan.steps.push_back({t->spawnerId, orderNum, endPos, t->head, 1, false, true});
            plan.numbers[t->spawnerId] = orderNum;
        }
        result = std::move(plan);
        phase = Phase::done;
    }

    bool run(Clock::time_point requestedDeadline)
    {
        if (phase == Phase::done) {
            return true;
        }
        const Clock::time_point deadline = requestedDeadline == Clock::time_point::max()
            ? requestedDeadline
            : std::max(requestedDeadline, Clock::now() + kMinJobSlice);

        for (;;) {
            switch (phase) {
            case Phase::grid: {
                if (planner->gridFailed_) {
                    result.reset();
                    phase = Phase::done;
                    return true;
                }
                while (!planner->gridBuilt_) {
                    auto& builder = *planner->gridBuilder_;
                    if (builder.step_chunk()) {
                        if (builder.failed) {
                            planner->gridFailed_ = true;
                            planner->gridBuilder_.reset();
                            result.reset();
                            phase = Phase::done;
                            return true;
                        }
                        planner->grid_ = std::move(builder.grid);
                        planner->gridBuilder_.reset();
                        planner->gridBuilt_ = true;
                        planner->assign_target_roots();
                        planner->seenCache_.assign(static_cast<std::size_t>(planner->grid_.count()), 0);
                        planner->testedCache_.assign(static_cast<std::size_t>(planner->grid_.count()), 0);
                        break;
                    }
                    if (timed_out(deadline)) {
                        return false;
                    }
                }
                prepare_search();
                fieldTargetIdx = 0;
                fieldStage = FieldStage::check_root;
                phase = Phase::fields;
                break;
            }
            case Phase::fields: {
                while (fieldTargetIdx < reachable.size()) {
                    const int targetIdx = reachable[fieldTargetIdx]->index;
                    if (planner->fields_[targetIdx]) {
                        ++fieldTargetIdx;
                        fieldStage = FieldStage::check_root;
                        continue;
                    }
                    const RouteTarget& target = planner->targets_[targetIdx];
                    const std::uint32_t bit = 1u << target.index;
                    if (fieldStage == FieldStage::check_root) {
                        if (target.root >= 0) {
                            const auto vis = planner->try_visible_mask(target.root, bit, deadline);
                            if (!vis) {
                                return false;
                            }
                            if (*vis != 0u) {
                                const std::array<int, 1> seed{target.root};
                                planner->fields_[targetIdx] = reverse_dijkstra(planner->grid_, seed);
                                ++fieldTargetIdx;
                                if (timed_out(deadline)) {
                                    return false;
                                }
                                continue;
                            }
                        }
                        planner->regionScans_ += 1;
                        fieldStage = FieldStage::scan_nodes;
                        scanNearPass = true;
                        scanNode = 0;
                        scanSeeds.clear();
                    }
                    if (fieldStage == FieldStage::scan_nodes) {
                        const int gridCount = planner->grid_.count();
                        bool donePasses = false;
                        while (!donePasses) {
                            while (scanNode < gridCount) {
                                const double dist = std::hypot(
                                    planner->grid_.x[scanNode] - target.feet.x,
                                    planner->grid_.y[scanNode] - target.feet.y,
                                    planner->grid_.z[scanNode] - target.feet.z);
                                if ((dist <= kRegionScanRadius) != scanNearPass) {
                                    ++scanNode;
                                    continue;
                                }
                                const auto vis = planner->try_visible_mask(scanNode, bit, deadline);
                                if (!vis) {
                                    return false;
                                }
                                if (*vis != 0u) {
                                    scanSeeds.push_back(scanNode);
                                }
                                ++scanNode;
                            }
                            if (scanNearPass && !scanSeeds.empty()) {
                                donePasses = true;
                            } else if (scanNearPass) {
                                scanNearPass = false;
                                scanNode = 0;
                            } else {
                                donePasses = true;
                            }
                        }
                        if (scanSeeds.empty() && target.root >= 0) {
                            scanSeeds.push_back(target.root);
                        }
                        planner->fields_[targetIdx] = reverse_dijkstra(planner->grid_, scanSeeds);
                        fieldStage = FieldStage::check_root;
                        ++fieldTargetIdx;
                        if (timed_out(deadline)) {
                            return false;
                        }
                    }
                }
                init_beam();
                phase = totalCount == 0 ? Phase::finalize : Phase::beam;
                break;
            }
            case Phase::beam: {
                while (level < totalCount) {
                    if (!levelPrepared) {
                        layerStates.clear();
                        layerStates.reserve(buckets[level].size());
                        for (const auto& [key, idx] : buckets[level]) {
                            layerStates.push_back(idx);
                        }
                        buckets[level].clear();
                        std::stable_sort(layerStates.begin(), layerStates.end(),
                            [&](int a, int b) { return arena[a].cost < arena[b].cost; });
                        if (static_cast<int>(layerStates.size()) > planner->beamWidth_) {
                            layerStates.resize(planner->beamWidth_);
                        }
                        layerStatePos = 0;
                        targetPos = 0;
                        stateBestUpdated = false;
                        levelPrepared = true;
                    }
                    while (layerStatePos < layerStates.size()) {
                        const int stIdx = layerStates[layerStatePos];
                        if (!stateBestUpdated) {
                            const int stPop = std::popcount(arena[stIdx].mask);
                            const int partialPop = std::popcount(arena[bestPartial].mask);
                            if (stPop > partialPop
                                || (stPop == partialPop
                                    && arena[stIdx].cost < arena[bestPartial].cost)) {
                                bestPartial = stIdx;
                            }
                            stateBestUpdated = true;
                        }
                        const std::uint32_t remMask = targetMask & ~arena[stIdx].mask;
                        while (targetPos < reachable.size()) {
                            const RouteTarget* target = reachable[targetPos];
                            if ((remMask & (1u << target->index)) == 0u) {
                                ++targetPos;
                                continue;
                            }
                            std::optional<BeamState> nextState;
                            if (!expand_beam_step(stIdx, *target, remMask, deadline, nextState)) {
                                return false;
                            }
                            ++targetPos;
                            expansionCount += 1;
                            if (nextState) {
                                const int nextPop = std::popcount(nextState->mask & targetMask);
                                if (nextPop == totalCount) {
                                    if (bestComplete < 0
                                        || nextState->cost < arena[bestComplete].cost) {
                                        bestComplete = static_cast<int>(arena.size());
                                        arena.push_back(std::move(*nextState));
                                    }
                                } else {
                                    const std::uint64_t key =
                                        (static_cast<std::uint64_t>(nextState->mask) << 20)
                                        | static_cast<std::uint64_t>(nextState->node);
                                    auto& bucket = buckets[nextPop];
                                    auto it = bucket.find(key);
                                    if (it == bucket.end()) {
                                        bucket.emplace(key, static_cast<int>(arena.size()));
                                        arena.push_back(std::move(*nextState));
                                    } else if (nextState->cost < arena[it->second].cost) {
                                        it->second = static_cast<int>(arena.size());
                                        arena.push_back(std::move(*nextState));
                                    }
                                }
                            }
                            if ((expansionCount % kBeamYieldInterval) == 0 && timed_out(deadline)) {
                                return false;
                            }
                        }
                        ++layerStatePos;
                        targetPos = 0;
                        stateBestUpdated = false;
                    }
                    ++level;
                    levelPrepared = false;
                }
                phase = Phase::finalize;
                break;
            }
            case Phase::finalize:
                finalize_plan();
                return true;
            case Phase::done:
                return true;
            }
        }
    }
};

RouteJob::RouteJob(std::unique_ptr<RouteJobImpl> impl) : impl_(std::move(impl)) {}
RouteJob::~RouteJob() = default;
RouteJob::RouteJob(RouteJob&&) noexcept = default;
RouteJob& RouteJob::operator=(RouteJob&&) noexcept = default;

bool RouteJob::run(Clock::time_point deadline)
{
    return impl_->run(deadline);
}

bool RouteJob::done() const noexcept
{
    return impl_ && impl_->phase == RouteJobImpl::Phase::done;
}

std::optional<RoutePlan> RouteJob::take_plan()
{
    return std::move(impl_->result);
}

// Port: app/site/next/js/OkAdunfX.js:841 (_y(e, t)) at 91eb5be.
struct HeadLineJobImpl {
    using Clock = HeadLineJob::Clock;
    enum class Phase { sample_nodes, cluster, segments, done };

    const RouteGrid* grid = nullptr;
    const ProjectileWorld* projectiles = nullptr;
    double headHeight = 1.5;

    Phase phase = Phase::sample_nodes;
    int nodeIndex = 0;
    std::vector<WallSample> samples;
    std::vector<double> sampleFloors;
    std::vector<std::vector<int>> components;
    std::size_t compIndex = 0;
    bool resumedCompYield = false;
    std::vector<HeadWallLine> lines;

    std::optional<WallSample> probe_wall(
        double x, double y, double z, double avgNx, double avgNz, double planeOffset) const
    {
        const auto hit = sample_wall(
            *projectiles,
            x + avgNx * kHeadWallProbeStandoff, y, z + avgNz * kHeadWallProbeStandoff,
            -avgNx, -avgNz, kHeadWallProbeStandoff + 0.15);
        if (!hit || hit->nx * avgNx + hit->nz * avgNz < kHeadWallCos8) {
            return std::nullopt;
        }
        if (std::abs(hit->nx * hit->x + hit->nz * hit->z - planeOffset) > kHeadWallPlaneTol) {
            return std::nullopt;
        }
        return hit;
    }

    bool can_bridge(
        const WallSample& a, const WallSample& b,
        double avgNx, double avgNz, double planeOffset) const
    {
        const double dist = std::hypot(b.x - a.x, b.z - a.z);
        if (dist < 1e-9) {
            return true;
        }
        const double dirX = (b.x - a.x) / dist;
        const double dirZ = (b.z - a.z) / dist;
        if (projectiles->raycast_solid(
                {a.x + avgNx * kHeadWallProbeStandoff, a.y, a.z + avgNz * kHeadWallProbeStandoff},
                {dirX, 0.0, dirZ}, dist)) {
            return false;
        }
        for (double w = kHeadWallBridgeStep; w < dist; w += kHeadWallBridgeStep) {
            const double frac = w / dist;
            const double y = a.y + (b.y - a.y) * frac;
            if (!probe_wall(a.x + dirX * w, y, a.z + dirZ * w, avgNx, avgNz, planeOffset)) {
                return false;
            }
        }
        return true;
    }

    WallSample extend_end(
        const WallSample& s, double dirX, double dirZ,
        double avgNx, double avgNz, double planeOffset) const
    {
        const auto blocker = projectiles->raycast_solid(
            {s.x + avgNx * kHeadWallProbeStandoff, s.y, s.z + avgNz * kHeadWallProbeStandoff},
            {dirX, 0.0, dirZ}, kHeadWallExtendMax + kHeadWallExtendClearance);
        const double maxReach = std::min(
            kHeadWallExtendMax,
            blocker ? blocker->distance - kHeadWallExtendClearance : kHeadWallExtendMax);
        double goodDist = 0.0;
        WallSample best = s;
        double badDist = -1.0;
        for (double u = std::min(kHeadWallExtendStep, maxReach); u > 0.0;
             u = u >= maxReach ? 0.0 : std::min(maxReach, u + kHeadWallExtendStep)) {
            const auto probed = probe_wall(
                s.x + dirX * u, s.y, s.z + dirZ * u, avgNx, avgNz, planeOffset);
            if (!probed) {
                badDist = u;
                break;
            }
            goodDist = u;
            best = *probed;
        }
        if (badDist > 0.0) {
            double lo = goodDist;
            double hi = badDist;
            for (int iter = 0; iter < kHeadWallExtendRefineSteps; ++iter) {
                const double mid = (lo + hi) * 0.5;
                if (const auto probed = probe_wall(
                        s.x + dirX * mid, s.y, s.z + dirZ * mid, avgNx, avgNz, planeOffset)) {
                    lo = mid;
                    best = *probed;
                } else {
                    hi = mid;
                }
            }
        }
        return best;
    }

    void emit_segment(
        const WallSample& p0, const WallSample& p1, double floor0, double floor1,
        double avgNx, double avgNz)
    {
        if (std::hypot(p1.x - p0.x, p1.y - p0.y, p1.z - p0.z) < kHeadWallMinSegLen) {
            return;
        }
        const double ox = avgNx * kHeadWallOffset;
        const double oz = avgNz * kHeadWallOffset;
        lines.push_back({
            {p0.x + ox, p0.y, p0.z + oz},
            {p1.x + ox, p1.y, p1.z + oz},
            floor0,
            floor1,
        });
    }

    void process_component(const std::vector<int>& comp)
    {
        double sumNx = 0.0;
        double sumNz = 0.0;
        double sumPlane = 0.0;
        for (const int idx : comp) {
            sumNx += samples[idx].nx;
            sumNz += samples[idx].nz;
        }
        const double normLen = std::hypot(sumNx, sumNz);
        const double normScale = normLen > 0.0 ? normLen : 1.0;
        const double avgNx = sumNx / normScale;
        const double avgNz = sumNz / normScale;
        const double tangX = -avgNz;
        const double tangZ = avgNx;
        for (const int idx : comp) {
            sumPlane += avgNx * samples[idx].x + avgNz * samples[idx].z;
        }
        const double planeOffset = sumPlane / static_cast<double>(comp.size());
        auto projTangent = [&](int idx) {
            return tangX * samples[idx].x + tangZ * samples[idx].z;
        };

        std::vector<int> sorted = comp;
        std::stable_sort(sorted.begin(), sorted.end(), [&](int a, int b) {
            const double wa = projTangent(a);
            const double wb = projTangent(b);
            if (wa != wb) {
                return wa < wb;
            }
            return samples[a].y < samples[b].y;
        });

        std::vector<int> dedup;
        dedup.reserve(sorted.size());
        for (const int idx : sorted) {
            if (!dedup.empty()) {
                const int prev = dedup.back();
                if (projTangent(idx) - projTangent(prev) < kHeadWallDedupU
                    && std::abs(samples[idx].y - samples[prev].y) < kHeadWallDedupY) {
                    continue;
                }
            }
            dedup.push_back(idx);
        }

        std::vector<std::vector<int>> spans;
        std::vector<int> curSpan;
        for (const int idx : dedup) {
            if (!curSpan.empty()) {
                const int prev = curSpan.back();
                const double du = projTangent(idx) - projTangent(prev);
                const bool canJoin = std::abs(samples[idx].y - samples[prev].y) <= kHeadWallMaxDy
                    && (du <= kHeadWallDirectGap
                        || (du <= kHeadWallClusterSpan
                            && can_bridge(samples[prev], samples[idx], avgNx, avgNz, planeOffset)));
                if (!canJoin) {
                    spans.push_back(std::move(curSpan));
                    curSpan.clear();
                }
            }
            curSpan.push_back(idx);
        }
        if (!curSpan.empty()) {
            spans.push_back(std::move(curSpan));
        }

        for (const auto& span : spans) {
            const int firstIdx = span.front();
            const int lastIdx = span.back();
            const WallSample startExt = extend_end(
                samples[firstIdx], -tangX, -tangZ, avgNx, avgNz, planeOffset);
            const WallSample endExt = extend_end(
                samples[lastIdx], tangX, tangZ, avgNx, avgNz, planeOffset);
            emit_segment(
                startExt, samples[firstIdx], sampleFloors[firstIdx], sampleFloors[firstIdx],
                avgNx, avgNz);
            for (std::size_t v = 1; v < span.size(); ++v) {
                const int aIdx = span[v - 1];
                const int bIdx = span[v];
                emit_segment(
                    samples[aIdx], samples[bIdx], sampleFloors[aIdx], sampleFloors[bIdx],
                    avgNx, avgNz);
            }
            emit_segment(
                samples[lastIdx], endExt, sampleFloors[lastIdx], sampleFloors[lastIdx],
                avgNx, avgNz);
        }
    }

    // Executes until the next upstream yield point (or completion). Returns true when done.
    bool step_once()
    {
        switch (phase) {
        case Phase::sample_nodes: {
            while (nodeIndex < grid->count()) {
                const int n = nodeIndex++;
                const int mask = neighbor_dir_mask(*grid, n);
                if (mask != 15) {
                    const double floorY = grid->y[n];
                    const double rayY = floorY + headHeight;
                    const double gx = grid->x[n];
                    const double gz = grid->z[n];
                    for (int dir = 0; dir < 4; ++dir) {
                        if ((mask & (1 << dir)) != 0) {
                            continue;
                        }
                        const double dx = static_cast<double>(kHeadLineDirs[dir][0]);
                        const double dz = static_cast<double>(kHeadLineDirs[dir][1]);
                        const auto s = sample_wall(
                            *projectiles, gx, rayY, gz, dx, dz, kHeadWallRayMax);
                        if (!s || std::hypot(s->x - gx, s->z - gz) < kHeadWallRayMin
                            || -(s->nx * dx + s->nz * dz) < kHeadWallMinFace) {
                            continue;
                        }
                        samples.push_back(*s);
                        sampleFloors.push_back(floorY);
                    }
                }
                if (nodeIndex < grid->count() && (nodeIndex % kHeadLineNodeYieldInterval) == 0) {
                    return false;
                }
            }
            phase = Phase::cluster;
            return false;
        }
        case Phase::cluster: {
            const int nSamples = static_cast<int>(samples.size());
            std::vector<int> parent(static_cast<std::size_t>(nSamples));
            std::iota(parent.begin(), parent.end(), 0);
            auto findRoot = [&](int x) {
                while (parent[x] != x) {
                    parent[x] = parent[parent[x]];
                    x = parent[x];
                }
                return x;
            };
            auto cellKey = [](int cx, int cz) -> std::uint64_t {
                return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cx)) << 32)
                    | static_cast<std::uint64_t>(static_cast<std::uint32_t>(cz));
            };
            std::unordered_map<std::uint64_t, std::vector<int>> cells;
            cells.reserve(static_cast<std::size_t>(nSamples));
            for (int i = 0; i < nSamples; ++i) {
                const int cx = static_cast<int>(std::floor(samples[i].x / kHeadWallClusterSpan));
                const int cz = static_cast<int>(std::floor(samples[i].z / kHeadWallClusterSpan));
                cells[cellKey(cx, cz)].push_back(i);
            }
            auto sameWall = [&](const WallSample& a, const WallSample& b) -> bool {
                if (a.nx * b.nx + a.nz * b.nz < kHeadWallCos8
                    || std::abs(a.y - b.y) > kHeadWallMaxDy) {
                    return false;
                }
                const double rx = b.x - a.x;
                const double rz = b.z - a.z;
                if (std::abs(a.nx * rx + a.nz * rz) > kHeadWallPlaneTol) {
                    return false;
                }
                return std::abs(-a.nz * rx + a.nx * rz) <= kHeadWallClusterSpan;
            };
            for (int i = 0; i < nSamples; ++i) {
                const WallSample& s = samples[i];
                const int cx = static_cast<int>(std::floor(s.x / kHeadWallClusterSpan));
                const int cz = static_cast<int>(std::floor(s.z / kHeadWallClusterSpan));
                for (int ix = cx - 1; ix <= cx + 1; ++ix) {
                    for (int iz = cz - 1; iz <= cz + 1; ++iz) {
                        const auto it = cells.find(cellKey(ix, iz));
                        if (it == cells.end()) {
                            continue;
                        }
                        for (const int j : it->second) {
                            if (j <= i || !sameWall(s, samples[j])) {
                                continue;
                            }
                            const int ri = findRoot(i);
                            const int rj = findRoot(j);
                            if (ri != rj) {
                                parent[std::max(ri, rj)] = std::min(ri, rj);
                            }
                        }
                    }
                }
            }
            std::vector<int> rootToComp(static_cast<std::size_t>(nSamples), -1);
            components.clear();
            for (int i = 0; i < nSamples; ++i) {
                const int r = findRoot(i);
                if (rootToComp[r] < 0) {
                    rootToComp[r] = static_cast<int>(components.size());
                    components.emplace_back();
                }
                components[rootToComp[r]].push_back(i);
            }
            compIndex = 0;
            resumedCompYield = false;
            phase = Phase::segments;
            return false;
        }
        case Phase::segments: {
            while (compIndex < components.size()) {
                if (compIndex > 0 && ((compIndex + 1) % kHeadLineCompYieldInterval) == 0
                    && !resumedCompYield) {
                    resumedCompYield = true;
                    return false;
                }
                resumedCompYield = false;
                process_component(components[compIndex]);
                ++compIndex;
            }
            phase = Phase::done;
            return true;
        }
        case Phase::done:
            return true;
        }
        return true;
    }

    bool run(Clock::time_point deadline)
    {
        if (phase == Phase::done) {
            return true;
        }
        if (!grid || !projectiles) {
            phase = Phase::done;
            return true;
        }
        do {
            if (step_once()) {
                return true;
            }
        } while (deadline == Clock::time_point::max() || Clock::now() < deadline);
        return false;
    }
};

HeadLineJob::HeadLineJob(std::unique_ptr<HeadLineJobImpl> impl) : impl_(std::move(impl)) {}
HeadLineJob::~HeadLineJob() = default;
HeadLineJob::HeadLineJob(HeadLineJob&&) noexcept = default;
HeadLineJob& HeadLineJob::operator=(HeadLineJob&&) noexcept = default;

bool HeadLineJob::run(Clock::time_point deadline)
{
    return impl_->run(deadline);
}

bool HeadLineJob::done() const noexcept
{
    return impl_ && impl_->phase == HeadLineJobImpl::Phase::done;
}

std::vector<HeadWallLine> HeadLineJob::take_lines()
{
    return std::move(impl_->lines);
}

std::vector<HeadWallLine> build_route_head_lines(
    const RouteGrid& grid, const ProjectileWorld& projectiles, double headHeight)
{
    auto impl = std::make_unique<HeadLineJobImpl>();
    impl->grid = &grid;
    impl->projectiles = &projectiles;
    impl->headHeight = headHeight;
    HeadLineJob job(std::move(impl));
    job.run(HeadLineJob::Clock::time_point::max());
    return job.take_lines();
}

RoutePlanner::RoutePlanner(
    const ProjectileWorld& projectiles, RouteGrid grid,
    std::vector<RouteTarget> targets, Vec3 startPos, double eyeHeight,
    double headHeight, int beamWidth)
    : projectiles_(&projectiles),
      grid_(std::move(grid)),
      gridBuilt_(true),
      targets_(std::move(targets)),
      startPos_(startPos),
      eyeHeight_(eyeHeight),
      headHeight_(headHeight),
      beamWidth_(std::max(1, beamWidth)),
      seenCache_(static_cast<std::size_t>(grid_.count()), 0),
      testedCache_(static_cast<std::size_t>(grid_.count()), 0),
      fields_(targets_.size())
{
    spawnerIds_.reserve(targets_.size());
    for (const auto& t : targets_) {
        spawnerIds_.push_back(t.spawnerId);
    }
}

RoutePlanner::RoutePlanner(
    const ProjectileWorld& projectiles, std::unique_ptr<RouteGridBuilder> gridBuilder,
    std::vector<RouteTarget> targets, Vec3 startPos, double eyeHeight,
    double headHeight, int beamWidth)
    : projectiles_(&projectiles),
      gridBuilder_(std::move(gridBuilder)),
      gridBuilt_(false),
      targets_(std::move(targets)),
      startPos_(startPos),
      eyeHeight_(eyeHeight),
      headHeight_(headHeight),
      beamWidth_(std::max(1, beamWidth)),
      fields_(targets_.size())
{
    spawnerIds_.reserve(targets_.size());
    for (const auto& t : targets_) {
        spawnerIds_.push_back(t.spawnerId);
    }
}

RoutePlanner::~RoutePlanner() = default;
RoutePlanner::RoutePlanner(RoutePlanner&&) noexcept = default;
RoutePlanner& RoutePlanner::operator=(RoutePlanner&&) noexcept = default;

RoutePlanner::RoutePlanner(const RoutePlanner& other)
    : projectiles_(other.projectiles_),
      grid_(other.grid_),
      gridBuilder_(other.gridBuilder_ ? std::make_unique<RouteGridBuilder>(*other.gridBuilder_) : nullptr),
      gridBuilt_(other.gridBuilt_),
      gridFailed_(other.gridFailed_),
      targets_(other.targets_),
      spawnerIds_(other.spawnerIds_),
      startPos_(other.startPos_),
      eyeHeight_(other.eyeHeight_),
      headHeight_(other.headHeight_),
      beamWidth_(other.beamWidth_),
      seenCache_(other.seenCache_),
      testedCache_(other.testedCache_),
      fields_(other.fields_),
      headLines_(other.headLines_),
      lineJob_(other.lineJob_ ? std::make_unique<HeadLineJobImpl>(*other.lineJob_) : nullptr),
      seenNodes_(other.seenNodes_),
      sightRays_(other.sightRays_),
      regionScans_(other.regionScans_)
{
    if (lineJob_) {
        lineJob_->grid = &grid_;
        lineJob_->projectiles = projectiles_;
    }
}

RoutePlanner& RoutePlanner::operator=(const RoutePlanner& other)
{
    if (this == &other) {
        return *this;
    }
    projectiles_ = other.projectiles_;
    grid_ = other.grid_;
    gridBuilder_ = other.gridBuilder_ ? std::make_unique<RouteGridBuilder>(*other.gridBuilder_) : nullptr;
    gridBuilt_ = other.gridBuilt_;
    gridFailed_ = other.gridFailed_;
    targets_ = other.targets_;
    spawnerIds_ = other.spawnerIds_;
    startPos_ = other.startPos_;
    eyeHeight_ = other.eyeHeight_;
    headHeight_ = other.headHeight_;
    beamWidth_ = other.beamWidth_;
    seenCache_ = other.seenCache_;
    testedCache_ = other.testedCache_;
    fields_ = other.fields_;
    headLines_ = other.headLines_;
    lineJob_ = other.lineJob_ ? std::make_unique<HeadLineJobImpl>(*other.lineJob_) : nullptr;
    if (lineJob_) {
        lineJob_->grid = &grid_;
        lineJob_->projectiles = projectiles_;
    }
    seenNodes_ = other.seenNodes_;
    sightRays_ = other.sightRays_;
    regionScans_ = other.regionScans_;
    return *this;
}

void RoutePlanner::rebind(const CollisionWorld& collision, const ProjectileWorld& projectiles)
{
    projectiles_ = &projectiles;
    if (gridBuilder_) {
        gridBuilder_->collision = &collision;
    }
    if (lineJob_) {
        lineJob_->projectiles = &projectiles;
    }
}

void RoutePlanner::assign_target_roots()
{
    for (auto& t : targets_) {
        t.root = grid_.nearest(t.feet, 1.2, 0.8, 1.4);
        if (t.root < 0) {
            t.root = grid_.nearest(t.feet, 6.0, 2.0, 6.0);
        }
        if (t.root < 0) {
            t.root = grid_.closest(t.feet);
        }
    }
}

void RoutePlanner::ensure_grid()
{
    if (gridBuilt_ || gridFailed_ || !gridBuilder_) {
        return;
    }
    while (!gridBuilder_->step_chunk()) {
    }
    if (gridBuilder_->failed) {
        gridFailed_ = true;
        gridBuilder_.reset();
        return;
    }
    grid_ = std::move(gridBuilder_->grid);
    gridBuilder_.reset();
    gridBuilt_ = true;
    assign_target_roots();
    seenCache_.assign(static_cast<std::size_t>(grid_.count()), 0);
    testedCache_.assign(static_cast<std::size_t>(grid_.count()), 0);
}

// Port: app/site/next/js/OkAdunfX.js:841 (hy setup + E(m), offsets 24697..25990) at 91eb5be.
std::optional<RoutePlanner> RoutePlanner::create(
    const SceneDoc& doc, const CollisionWorld& collision,
    const ProjectileWorld& projectiles, const DrillBodies& bodies,
    const MovementRules& movement, const WeaponRules& weapons,
    int beamWidth, bool eagerGrid)
{
    std::vector<RouteTarget> targets;
    DrillBodies::Shapes shapeBuffer;
    for (const auto& spawner : doc.spawners) {
        const SceneActor* actor = find_actor(doc, spawner.actorTemplateId);
        if (!actor || spawner.maxAlive < 1) {
            continue;
        }
        const Vec3 feet = spawner_feet(spawner, *actor, collision);
        Vec3 head = feet;
        if (actor->body.shape != BodyShape::sphere) {
            const auto placed = bodies.place(actor->body, {feet, 0.0, 1.0, 0.0}, shapeBuffer);
            const auto it = std::ranges::find(placed, HitZone::head, &HitShape::zone);
            if (it != placed.end()) {
                head.y = it->center.y;
            }
        }
        const double height = head.y - feet.y;
        RouteTarget target;
        target.spawnerId = spawner.id;
        target.index = static_cast<int>(targets.size());
        target.feet = feet;
        target.head = head;
        target.chestY = feet.y + height * kChestRatio;
        target.hipY = feet.y + height * kHipRatio;
        target.shinY = feet.y + height * kShinRatio;
        target.lanes = strafe_lanes(spawner, *actor, feet);
        targets.push_back(std::move(target));
    }
    if (targets.empty()) {
        return std::nullopt;
    }

    const Vec3 startPos = to_vec3(doc.playerSpawn.position);
    RouteBounds bounds{
        startPos.x, startPos.x, startPos.y, startPos.y, startPos.z, startPos.z};
    for (const auto& t : targets) {
        bounds.minX = std::min(bounds.minX, t.feet.x);
        bounds.maxX = std::max(bounds.maxX, t.feet.x);
        bounds.minY = std::min(bounds.minY, t.feet.y);
        bounds.maxY = std::max(bounds.maxY, t.feet.y);
        bounds.minZ = std::min(bounds.minZ, t.feet.z);
        bounds.maxZ = std::max(bounds.maxZ, t.feet.z);
    }
    bounds.minX -= kBoundsPadXZ;
    bounds.maxX += kBoundsPadXZ;
    bounds.minY -= kBoundsPadDown;
    bounds.maxY += kBoundsPadUp;
    bounds.minZ -= kBoundsPadXZ;
    bounds.maxZ += kBoundsPadXZ;

    const auto& moveDoc = movement.document();
    const double eyeHeight = moveDoc.at("eye").at("stand").get<double>();
    // Xn in OkAdunfX.js:841 at 91eb5be: standing vandal humanoid head height.
    ActorBody refBody;
    refBody.shape = BodyShape::humanoid;
    refBody.headSize = 1.0;
    refBody.weapon = "vandal";
    const auto refPlaced = bodies.place(refBody, {}, shapeBuffer);
    const auto refHead = std::ranges::find(refPlaced, HitZone::head, &HitShape::zone);
    const double headHeight = refHead != refPlaced.end() ? refHead->center.y : 1.5;
    const auto& jumpDoc = moveDoc.at("jump");
    const double jumpHeight = jumpDoc.at("height").get<double>();
    const double halfJump = jumpDoc.at("duration").get<double>() / 2.0;
    const double gravity = 2.0 * jumpHeight / (halfJump * halfJump);
    const double runSpeed = weapons.weapon(doc.rules.weapon).runSpeed;

    RouteGridOptions opts;
    opts.bounds = bounds;
    opts.stepUp = kStepHeight + kStepUpExtra;
    opts.jumpUp = std::min(kMaxJumpUp, jumpHeight);
    opts.maxDrop = kMaxDrop;
    opts.runSpeed = runSpeed;
    opts.gravity = gravity;
    opts.jumpSeconds = kJumpSeconds;
    opts.links = build_rope_links(collision.ropes());

    if (!eagerGrid) {
        auto builder = std::make_unique<RouteGridBuilder>(collision, startPos, std::move(opts));
        return RoutePlanner(
            projectiles, std::move(builder), std::move(targets), startPos,
            eyeHeight, headHeight, beamWidth);
    }

    auto grid = build_route_grid(collision, startPos, opts);
    if (!grid) {
        return std::nullopt;
    }

    RoutePlanner planner(
        projectiles, std::move(*grid), std::move(targets), startPos,
        eyeHeight, headHeight, beamWidth);
    planner.assign_target_roots();
    return planner;
}

// Port: app/site/next/js/OkAdunfX.js:841 (w(B), offsets 26100..26700) at 91eb5be.
bool RoutePlanner::can_see(Vec3 eye, const RouteTarget& target)
{
    const Vec3 delta = target.head - eye;
    if (std::hypot(delta.x, delta.y, delta.z) > kSightMaxRange) {
        return false;
    }
    auto check = [&](Vec3 pt) {
        sightRays_ += 1;
        return projectiles_->sight_clear(eye, pt, kSightMargin);
    };
    const Vec3& feet = target.feet;
    if (check(target.head) || check({feet.x, target.chestY, feet.z})) {
        return true;
    }
    const double horiz = std::hypot(delta.x, delta.z);
    const double sx = horiz > 1e-6 ? -delta.z / horiz : 1.0;
    const double sz = horiz > 1e-6 ? delta.x / horiz : 0.0;
    if (check({feet.x + sx * kShoulderOffset, target.chestY, feet.z + sz * kShoulderOffset})
        || check({feet.x - sx * kShoulderOffset, target.chestY, feet.z - sz * kShoulderOffset})
        || check({feet.x, target.hipY, feet.z})
        || check({feet.x, target.shinY, feet.z})) {
        return true;
    }
    const double headDy = target.head.y - feet.y;
    const double chestDy = target.chestY - feet.y;
    for (const Vec3& lane : target.lanes) {
        if (check({lane.x, lane.y + headDy, lane.z})
            || check({lane.x, lane.y + chestDy, lane.z})) {
            return true;
        }
    }
    return false;
}

// Port: app/site/next/js/OkAdunfX.js:841 (O(B, V, ae), offsets 26700..27100) at 91eb5be.
std::optional<std::uint32_t> RoutePlanner::try_visible_mask(
    int node, std::uint32_t mask, RouteJob::Clock::time_point deadline)
{
    std::uint32_t todo = mask & ~testedCache_[node];
    if (todo != 0u) {
        const Vec3 eye{grid_.x[node], grid_.y[node] + eyeHeight_, grid_.z[node]};
        while (todo != 0u) {
            if (timed_out(deadline)) {
                return std::nullopt;
            }
            if (testedCache_[node] == 0u) {
                seenNodes_ += 1;
            }
            const std::uint32_t lsb = todo & (~todo + 1u);
            todo ^= lsb;
            const int idx = std::countr_zero(lsb);
            if (can_see(eye, targets_[idx])) {
                seenCache_[node] |= lsb;
            }
            testedCache_[node] |= lsb;
        }
    }
    return seenCache_[node] & mask;
}

std::uint32_t RoutePlanner::visible_mask(int node, std::uint32_t mask)
{
    ensure_grid();
    return *try_visible_mask(node, mask, RouteJob::Clock::time_point::max());
}

// Port: app/site/next/js/OkAdunfX.js:841 (D(B, V), offsets 28000..28500) at 91eb5be.
const ReverseField& RoutePlanner::target_field(int targetIndex)
{
    ensure_grid();
    if (fields_[targetIndex]) {
        return *fields_[targetIndex];
    }
    const RouteTarget& target = targets_[targetIndex];
    const std::uint32_t bit = 1u << target.index;
    if (target.root >= 0 && visible_mask(target.root, bit) != 0u) {
        const std::array<int, 1> seed{target.root};
        fields_[targetIndex] = reverse_dijkstra(grid_, seed);
        return *fields_[targetIndex];
    }
    regionScans_ += 1;
    std::vector<int> seeds;
    for (const bool nearPass : {true, false}) {
        for (int n = 0; n < grid_.count(); ++n) {
            const double dist = std::hypot(
                grid_.x[n] - target.feet.x,
                grid_.y[n] - target.feet.y,
                grid_.z[n] - target.feet.z);
            if ((dist <= kRegionScanRadius) != nearPass) {
                continue;
            }
            if (visible_mask(n, bit) != 0u) {
                seeds.push_back(n);
            }
        }
        if (!seeds.empty()) {
            break;
        }
    }
    if (seeds.empty() && target.root >= 0) {
        seeds.push_back(target.root);
    }
    fields_[targetIndex] = reverse_dijkstra(grid_, seeds);
    return *fields_[targetIndex];
}

// Port: app/site/next/js/OkAdunfX.js:841 (Py + y, offsets 35628..35800, 37737..37765) at 91eb5be.
AimDelta route_aim_delta(Vec3 eye, Vec3 aimDir, Vec3 headPos)
{
    const double distH = std::hypot(headPos.x - eye.x, headPos.z - eye.z);
    const double flatAim = std::hypot(aimDir.x, aimDir.z);
    const double deltaM = flatAim < 1e-6
        ? (aimDir.y > 0.0 ? std::numeric_limits<double>::infinity()
                          : -std::numeric_limits<double>::infinity())
        : eye.y + (aimDir.y / flatAim) * distH - headPos.y;
    return {deltaM, distH};
}

RouteJob RoutePlanner::create_job(
    const std::optional<std::unordered_set<std::string>>& allowedSpawners,
    const std::optional<RouteResume>& resume)
{
    auto impl = std::make_unique<RouteJobImpl>();
    impl->planner = this;
    impl->allowedSpawners = allowedSpawners;
    impl->resume = resume;
    return RouteJob(std::move(impl));
}

// Port: app/site/next/js/OkAdunfX.js:841 (U, k, L, H, ee, oe, offsets 27100..31500) at 91eb5be.
RoutePlan RoutePlanner::plan(
    const std::optional<std::unordered_set<std::string>>& allowedSpawners,
    const std::optional<RouteResume>& resume)
{
    auto job = create_job(allowedSpawners, resume);
    job.run(RouteJob::Clock::time_point::max());
    return job.take_plan().value_or(RoutePlan{});
}

HeadLineJob RoutePlanner::create_head_line_job() const
{
    auto impl = std::make_unique<HeadLineJobImpl>();
    impl->grid = gridBuilt_ ? &grid_ : nullptr;
    impl->projectiles = projectiles_;
    impl->headHeight = headHeight_;
    return HeadLineJob(std::move(impl));
}

// Port: app/site/next/js/OkAdunfX.js:841 (Vy.R(g) + As.headLines / As.lineJob) at 91eb5be.
bool RoutePlanner::advance_head_lines(RouteJob::Clock::time_point deadline)
{
    if (headLines_) {
        return true;
    }
    if (!gridBuilt_ || !projectiles_) {
        return false;
    }
    if (!lineJob_) {
        lineJob_ = std::make_unique<HeadLineJobImpl>();
        lineJob_->grid = &grid_;
        lineJob_->projectiles = projectiles_;
        lineJob_->headHeight = headHeight_;
    } else {
        lineJob_->grid = &grid_;
        lineJob_->projectiles = projectiles_;
    }
    if (!lineJob_->run(deadline)) {
        return false;
    }
    headLines_ = std::make_shared<const std::vector<HeadWallLine>>(std::move(lineJob_->lines));
    lineJob_.reset();
    return true;
}

// Port: app/site/next/js/OkAdunfX.js:841 (Ny(e)) at 91eb5be.
std::string route_planner_cache_key(const SceneDoc& doc, std::string_view terrainKey)
{
    const auto full = to_json(doc);
    nlohmann::json key = nlohmann::json::array({
        doc.environment.map ? nlohmann::json(*doc.environment.map) : nlohmann::json(nullptr),
        full.at("blocks"),
        full.at("playerSpawn"),
        full.at("spawners"),
        full.at("actors"),
        doc.rules.weapon,
        terrainKey,
    });
    return key.dump();
}

// Port: app/site/next/js/OkAdunfX.js:841 (Uy(e, t, n) + As) at 91eb5be.
std::shared_ptr<RoutePlanner> cached_route_planner(
    const SceneDoc& doc, const CollisionWorld& collision,
    const ProjectileWorld& projectiles, const DrillBodies& bodies,
    const MovementRules& movement, const WeaponRules& weapons,
    std::string_view terrainKey, int beamWidth)
{
    struct CacheEntry {
        std::string key;
        int beamWidth = 384;
        std::shared_ptr<RoutePlanner> planner;
    };
    static std::mutex cacheMutex;
    static std::optional<CacheEntry> cache;

    std::string key = route_planner_cache_key(doc, terrainKey);
    std::lock_guard<std::mutex> lock(cacheMutex);
    if (cache && cache->key == key && cache->beamWidth == beamWidth) {
        if (cache->planner) {
            cache->planner->rebind(collision, projectiles);
        }
        return cache->planner;
    }
    auto created = RoutePlanner::create(
        doc, collision, projectiles, bodies, movement, weapons, beamWidth, /*eagerGrid=*/false);
    auto shared = created ? std::make_shared<RoutePlanner>(std::move(*created)) : nullptr;
    cache = CacheEntry{std::move(key), beamWidth, shared};
    return shared;
}

RouteSession::RouteSession(
    RoutePlanner planner, std::optional<std::unordered_set<std::string>> allowedSpawners)
    : RouteSession(std::make_shared<RoutePlanner>(std::move(planner)), std::move(allowedSpawners))
{
}

RouteSession::RouteSession(
    std::shared_ptr<RoutePlanner> planner,
    std::optional<std::unordered_set<std::string>> allowedSpawners,
    const CollisionWorld* collision, const ProjectileWorld* projectiles)
    : planner_(std::move(planner)),
      collision_(collision),
      projectiles_(projectiles),
      allowed_(std::move(allowedSpawners))
{
    if (planner_) {
        if (collision_ && projectiles_) {
            planner_->rebind(*collision_, *projectiles_);
        }
        job_ = planner_->create_job(allowed_);
        jobIsReplan_ = false;
    }
}

RouteSession::~RouteSession() = default;
RouteSession::RouteSession(RouteSession&&) noexcept = default;
RouteSession& RouteSession::operator=(RouteSession&&) noexcept = default;

void RouteSession::finish_job(std::optional<RoutePlan> nextPlan)
{
    if (!nextPlan) {
        return;
    }
    if (!jobIsReplan_) {
        apply_plan(*nextPlan, 0);
        pendingInitialKillCheck_ = !killed_set().empty();
        return;
    }
    const auto killed = killed_set();
    const bool stale = std::ranges::any_of(jobRemaining_, [&](const std::string& id) {
        return killed.contains(id);
    });
    if (!stale) {
        apply_plan(*nextPlan, jobKilledOffset_);
        replanCount_ += 1;
    }
}

void RouteSession::advance()
{
    advance(std::numeric_limits<double>::infinity());
}

// Port: app/site/next/js/OkAdunfX.js:841 (Vy.advance(g) + R(g)) at 91eb5be.
void RouteSession::advance(double budget_ms)
{
    if (!planner_) {
        return;
    }
    const bool hasWork = job_.has_value() || (plan_.has_value() && !planner_->head_lines_ready());
    if (!hasWork) {
        return;
    }
    ++advanceCount_;
    lastBudgetMs_ = budget_ms;
    if (std::isfinite(budget_ms)) {
        totalBudgetMs_ += std::max(0.0, budget_ms);
    }
    if (collision_ && projectiles_) {
        planner_->rebind(*collision_, *projectiles_);
    }
    const auto deadline = std::isfinite(budget_ms)
        ? RouteJob::Clock::now() + std::chrono::duration_cast<RouteJob::Clock::duration>(
            std::chrono::duration<double, std::milli>(std::max(0.0, budget_ms)))
        : RouteJob::Clock::time_point::max();
    if (plan_ && !planner_->head_lines_ready()) {
        if (!planner_->advance_head_lines(deadline)) {
            return;
        }
    }
    if (job_) {
        if (!job_->run(deadline)) {
            return;
        }
        auto finished = job_->take_plan();
        job_.reset();
        finish_job(std::move(finished));
    }
    if (plan_ && !planner_->head_lines_ready()) {
        (void)planner_->advance_head_lines(deadline);
    }
}

int RouteSession::number_of(std::string_view spawnerId) const
{
    const auto it = numbers_.find(std::string(spawnerId));
    return it != numbers_.end() ? it->second : 0;
}

std::unordered_set<std::string> RouteSession::killed_set() const
{
    std::unordered_set<std::string> out;
    for (const auto& id : seen_) {
        if (!live_.contains(id) && numbers_.contains(id)) {
            out.insert(id);
        }
    }
    return out;
}

// Port: app/site/next/js/OkAdunfX.js:841 (Vy.b, offsets 36500..36700) at 91eb5be.
void RouteSession::apply_plan(const RoutePlan& nextPlan, int killedOffset)
{
    plan_ = nextPlan;
    for (const auto& step : nextPlan.steps) {
        numbers_[step.spawnerId] = killedOffset + step.order;
    }
    const auto killed = killed_set();
    orderQueue_.clear();
    orderQueue_.reserve(nextPlan.steps.size());
    for (const auto& step : nextPlan.steps) {
        if (!killed.contains(step.spawnerId)) {
            orderQueue_.push_back(step.spawnerId);
        }
    }
}

// Port: app/site/next/js/OkAdunfX.js:841 (Vy.E, offsets 36950..37550) at 91eb5be.
void RouteSession::check_replan(
    double seconds, Vec3 playerPos, Vec3 eye, Vec3 aimDir,
    std::span<const RouteBotSnapshot> actors, const ProjectileWorld& projectiles)
{
    if (!planner_ || job_) {
        return;
    }
    if (seconds < lastCheckSeconds_) {
        lastCheckSeconds_ = -std::numeric_limits<double>::infinity();
    }
    if (seconds < lastReplanSeconds_) {
        lastReplanSeconds_ = -std::numeric_limits<double>::infinity();
    }
    if (seconds - lastCheckSeconds_ < kReplanCheckInterval
        || seconds - lastReplanSeconds_ < kReplanCooldown) {
        return;
    }
    lastCheckSeconds_ = seconds;

    const auto killed = killed_set();
    std::vector<std::string> remaining;
    std::vector<std::size_t> killedPositions;
    for (std::size_t idx = 0; idx < orderQueue_.size(); ++idx) {
        const auto& id = orderQueue_[idx];
        if (killed.contains(id)) {
            killedPositions.push_back(idx);
        } else {
            remaining.push_back(id);
        }
    }
    const bool outOfOrderKill = std::ranges::any_of(killedPositions, [&](std::size_t idx) {
        return idx >= killedPositions.size();
    });

    std::vector<std::string> visibleSpawners;
    for (const auto& actor : actors) {
        if (!actor.alive || !actor.visible || !numbers_.contains(actor.spawnerId)) {
            continue;
        }
        bool vis = false;
        if (!actor.sightPoints.empty()) {
            vis = std::ranges::any_of(actor.sightPoints, [&](const Vec3& pt) {
                return projectiles.sight_clear(eye, pt, kSightMargin);
            });
        } else {
            vis = projectiles.sight_clear(eye, actor.head, kSightMargin);
        }
        if (vis) {
            visibleSpawners.push_back(actor.spawnerId);
        }
    }

    const std::size_t frontCount = std::min(visibleSpawners.size(), remaining.size());
    std::unordered_set<std::string_view> frontSet;
    for (std::size_t idx = 0; idx < frontCount; ++idx) {
        frontSet.insert(remaining[idx]);
    }
    const bool visibleOutOfOrder = std::ranges::any_of(visibleSpawners, [&](const std::string& id) {
        return !frontSet.contains(id);
    });

    if (!outOfOrderKill && !visibleOutOfOrder && !pendingInitialKillCheck_) {
        return;
    }
    pendingInitialKillCheck_ = false;

    std::vector<std::string> sortedVis = visibleSpawners;
    std::sort(sortedVis.begin(), sortedVis.end());
    std::string signature;
    for (std::size_t idx = 0; idx < remaining.size(); ++idx) {
        if (idx > 0) {
            signature += ',';
        }
        signature += remaining[idx];
    }
    signature += '|';
    for (std::size_t idx = 0; idx < sortedVis.size(); ++idx) {
        if (idx > 0) {
            signature += ',';
        }
        signature += sortedVis[idx];
    }
    if (signature == lastSignature_) {
        return;
    }
    lastSignature_ = std::move(signature);
    lastReplanSeconds_ = seconds;

    const double aimLen = std::hypot(aimDir.x, aimDir.y, aimDir.z);
    const Vec3 unitAim = aimLen > 1e-6
        ? Vec3{aimDir.x / aimLen, aimDir.y / aimLen, aimDir.z / aimLen}
        : Vec3{0.0, 0.0, -1.0};
    RouteResume resume;
    resume.position = playerPos;
    resume.alive.insert(remaining.begin(), remaining.end());
    resume.aim = unitAim;

    jobRemaining_ = resume.alive;
    jobKilledOffset_ = static_cast<int>(killed.size());
    jobIsReplan_ = true;
    job_ = planner_->create_job(allowed_, std::move(resume));
}

// Port: app/site/next/js/OkAdunfX.js:841 (Vy.write, offsets 38300..39500) at 91eb5be.
RouteSessionOutput RouteSession::update(
    double seconds, Vec3 playerPos, Vec3 eye, Vec3 aimDir,
    std::span<const RouteBotSnapshot> actors, const ProjectileWorld& projectiles)
{
    if (planner_ && collision_ && projectiles_) {
        planner_->rebind(*collision_, *projectiles_);
    }
    live_.clear();
    for (const auto& actor : actors) {
        if (actor.alive && actor.visible) {
            live_.insert(actor.spawnerId);
            seen_.insert(actor.spawnerId);
        }
    }

    RouteSessionOutput out;
    out.ready = plan_.has_value();
    out.total = static_cast<int>(numbers_.size());
    for (const auto& actor : actors) {
        if (actor.alive && actor.visible && numbers_.contains(actor.spawnerId)) {
            out.left += 1;
        }
    }
    if (!plan_) {
        return out;
    }

    check_replan(seconds, playerPos, eye, aimDir, actors, projectiles);
    out.total = static_cast<int>(numbers_.size());

    const RouteBotSnapshot* nextBot = nullptr;
    int minOrder = 0;
    for (const auto& actor : actors) {
        if (!actor.alive || !actor.visible) {
            continue;
        }
        const int order = number_of(actor.spawnerId);
        if (order <= 0) {
            continue;
        }
        if (minOrder == 0 || order < minOrder) {
            minOrder = order;
            nextBot = &actor;
        }
    }
    out.nextOrder = minOrder;
    if (nextBot) {
        out.nextActorId = nextBot->id;
        out.aim = route_aim_delta(eye, aimDir, nextBot->head);
    }
    return out;
}

} // namespace av::sim
