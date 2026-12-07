#include "av/sim/route_planner.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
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

// Port: app/site/next/js/OkAdunfX.js:841 (Vv, char offsets 17677..22462) at 91eb5be.
std::optional<RouteGrid> build_route_grid(
    const CollisionWorld& collision, Vec3 start, const RouteGridOptions& options)
{
    const RouteBounds& s = options.bounds;
    const double r = std::floor(s.minX) + kGridPhase;
    const double u = std::floor(s.minZ) + kGridPhase;
    const int c = std::max(1, static_cast<int>(std::ceil((s.maxX - r) / kCellSize)) + 1);
    const int l = std::max(1, static_cast<int>(std::ceil((s.maxZ - u) / kCellSize)) + 1);
    const std::size_t maxNodes = options.maxNodes;

    std::vector<std::int32_t> i(static_cast<std::size_t>(c) * l, -1);
    std::vector<std::uint8_t> h(static_cast<std::size_t>(c) * l, 0);
    std::vector<double> d;
    std::vector<double> p;
    std::vector<std::uint8_t> v;
    std::vector<std::int32_t> f;

    std::vector<double> m;
    std::vector<double> A;
    std::vector<double> b;
    std::vector<std::int32_t> C;
    std::vector<std::int32_t> E;
    struct Edge {
        std::int32_t to;
        double cost;
    };
    std::vector<std::vector<Edge>> y;
    std::unordered_map<std::uint64_t, bool> clearCache;
    std::unordered_map<std::int32_t, std::vector<const RouteLink*>> linkMap;

    for (const auto& link : options.links) {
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
                linkMap[gx * l + gz].push_back(&link);
            }
        }
    }

    auto g = [&](int cell) {
        if (i[cell] != -1) {
            return;
        }
        const int gx = cell / l;
        const int gz = cell - gx * l;
        const double wx = r + gx * kCellSize;
        const double wz = u + gz * kCellSize;
        i[cell] = static_cast<std::int32_t>(d.size());
        double ne = s.maxY;
        std::uint8_t ie = 0;
        double K = std::numeric_limits<double>::infinity();
        while (ie < kMaxLayers && ne > s.minY) {
            const auto hit = collision.ray_hit(
                {wx, ne, wz}, {0.0, -1.0, 0.0}, ne - s.minY, kWalkableMinNy);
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
    };

    auto valid = [&](int cell, int layerIdx) -> bool {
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
            ok = !collision.overlaps_capsule(
                     {wx, wy + kCapBottomClear + kCapRadius + kCapHalfSeg, wz},
                     kCapRadius, kCapHalfSeg)
                && !collision.in_kill_volume({wx, wy + 0.5, wz});
        }
        v[layerIdx] = ok ? 1 : 2;
        return ok;
    };

    std::vector<int> P;
    bool truncated = false;
    auto makeNode = [&](int cell, int layer) -> int {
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
    };

    auto clearHoriz = [&](double ax, double az, double bx, double bz, double baseY) -> bool {
        const double dx = bx - ax;
        const double dz = bz - az;
        const double len = std::hypot(dx, dz);
        if (len < 1e-9) {
            return true;
        }
        const double nx = dx / len;
        const double nz = dz / len;
        for (const double ch : kClearanceHeights) {
            if (collision.ray_blocked({ax, baseY + ch, az}, {nx, 0.0, nz}, len)) {
                return false;
            }
        }
        return true;
    };

    struct StepMatch {
        int walk = -1;
        int jump = -1;
    };
    auto matchLayer = [&](int cell, double fromY) -> StepMatch {
        g(cell);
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
    };

    auto edgeCost = [&](double dist, double dy) -> double {
        double cost = dist / options.runSpeed;
        if (dy > options.stepUp) {
            cost += options.jumpSeconds;
        } else if (dy < -0.5) {
            cost += std::sqrt(2.0 * (-dy) / options.gravity);
        }
        return cost;
    };

    auto tryConnect = [&](int fromNode, int toCell, int toLayer, double dist) -> bool {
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
                const bool ok = clearHoriz(
                    m[fromNode], b[fromNode], r + gx * kCellSize, u + gz * kCellSize,
                    std::max(fromY, toY));
                it = clearCache.emplace(key, ok).first;
            }
            if (!it->second) {
                return false;
            }
        }
        const int toNode = makeNode(toCell, toLayer);
        if (toNode < 0) {
            return false;
        }
        y[fromNode].push_back({toNode, edgeCost(dist, toY - fromY)});
        return true;
    };

    auto seedPoint = [&](Vec3 pos) -> int {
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
                    g(cell);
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
                return makeNode(bestCell, bestLayer);
            }
        }
        return -1;
    };

    const int startNode = seedPoint(start);
    if (startNode < 0) {
        return std::nullopt;
    }

    auto expand = [&](int node) {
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
            const auto [walkLayer, jumpLayer] = matchLayer(nextCell, nodeY);
            const double dist = kCellSize * (dirIdx >= 4 ? kSqrt2 : 1.0);
            if (walkLayer >= 0 && tryConnect(node, nextCell, walkLayer, dist) && dirIdx < 4) {
                cardinalOk[dirIdx] = true;
            }
            const bool jumpOk = jumpLayer >= 0 && tryConnect(node, nextCell, jumpLayer, dist);
            if (dirIdx < 4 && walkLayer < 0 && !jumpOk) {
                const int gx2 = gx + 2 * ox;
                const int gz2 = gz + 2 * oz;
                if (gx2 >= 0 && gz2 >= 0 && gx2 < c && gz2 < l) {
                    const int gapCell = gx2 * l + gz2;
                    const auto gap = matchLayer(gapCell, nodeY);
                    if (gap.jump >= 0) {
                        tryConnect(node, gapCell, gap.jump, 2.0 * kCellSize);
                    } else if (gap.walk >= 0 && d[i[gapCell] + gap.walk] < nodeY - options.stepUp) {
                        tryConnect(node, gapCell, gap.walk, 2.0 * kCellSize);
                    }
                }
            }
        }
        if (const auto it = linkMap.find(cell); it != linkMap.end()) {
            for (const RouteLink* link : it->second) {
                if (std::abs(nodeY - link->from.y) > kLinkMaxDy
                    || std::hypot(m[node] - link->from.x, b[node] - link->from.z) > kLinkRadius) {
                    continue;
                }
                const int toNode = seedPoint(link->to);
                if (toNode >= 0 && toNode != node) {
                    y[node].push_back({toNode, link->seconds});
                }
            }
        }
    };

    for (std::size_t qIdx = 0; qIdx < P.size(); ++qIdx) {
        expand(P[qIdx]);
    }

    const int H = static_cast<int>(m.size());
    RouteGrid grid;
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
    return grid;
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

RoutePlanner::RoutePlanner(
    const ProjectileWorld& projectiles, RouteGrid grid,
    std::vector<RouteTarget> targets, double eyeHeight, int beamWidth)
    : projectiles_(&projectiles),
      grid_(std::move(grid)),
      targets_(std::move(targets)),
      eyeHeight_(eyeHeight),
      beamWidth_(std::max(1, beamWidth)),
      seenCache_(static_cast<std::size_t>(grid_.count()), 0),
      testedCache_(static_cast<std::size_t>(grid_.count()), 0),
      fields_(targets_.size())
{
}

// Port: app/site/next/js/OkAdunfX.js:841 (hy setup + E(m), offsets 24697..25990) at 91eb5be.
std::optional<RoutePlanner> RoutePlanner::create(
    const SceneDoc& doc, const CollisionWorld& collision,
    const ProjectileWorld& projectiles, const DrillBodies& bodies,
    const MovementRules& movement, const WeaponRules& weapons, int beamWidth)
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

    auto grid = build_route_grid(collision, startPos, opts);
    if (!grid) {
        return std::nullopt;
    }

    for (auto& t : targets) {
        t.root = grid->nearest(t.feet, 1.2, 0.8, 1.4);
        if (t.root < 0) {
            t.root = grid->nearest(t.feet, 6.0, 2.0, 6.0);
        }
        if (t.root < 0) {
            t.root = grid->closest(t.feet);
        }
    }

    return RoutePlanner(projectiles, std::move(*grid), std::move(targets), eyeHeight, beamWidth);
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
std::uint32_t RoutePlanner::visible_mask(int node, std::uint32_t mask)
{
    std::uint32_t todo = mask & ~testedCache_[node];
    if (todo != 0u) {
        if (testedCache_[node] == 0u) {
            seenNodes_ += 1;
        }
        const Vec3 eye{grid_.x[node], grid_.y[node] + eyeHeight_, grid_.z[node]};
        while (todo != 0u) {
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

// Port: app/site/next/js/OkAdunfX.js:841 (D(B, V), offsets 28000..28500) at 91eb5be.
const ReverseField& RoutePlanner::target_field(int targetIndex)
{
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

} // namespace av::sim
