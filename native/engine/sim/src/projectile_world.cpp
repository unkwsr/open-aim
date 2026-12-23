#include "av/sim/hitscan.hpp"

#include "av/core/path_text.hpp"
#include "av/core/json.hpp"
#include "collision_math.hpp"
#include "terrain_load.hpp"

#include <algorithm>
#include <future>
#include <numeric>
#include <stdexcept>

namespace av::sim {
namespace {

using collision_math::cross;
using collision_math::dot;
using nlohmann::json;

// port: app/site/next/js/BiMsX6Xn.js (beautified 3897-3970) @f74986c
bool intersects_bounds(Vec3 origin, Vec3 direction, Vec3 low, Vec3 high, double limit)
{
    double enter = 0;
    double exit = limit;
    for (int axis = 0; axis < 3; ++axis) {
        if (direction[axis] == 0) {
            if (origin[axis] < low[axis] || origin[axis] > high[axis]) {
                return false;
            }
            continue;
        }
        const double reciprocal = 1 / direction[axis];
        const double a = (low[axis] - origin[axis]) * reciprocal;
        const double b = (high[axis] - origin[axis]) * reciprocal;
        enter = std::max(enter, std::min(a, b));
        exit = std::min(exit, std::max(a, b));
        if (exit < enter) {
            return false;
        }
    }
    return enter < limit;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3931-3960) @f74986c
std::optional<SurfaceCrossing> intersect_triangle(Vec3 origin, Vec3 direction, double limit,
                                                 const ProjectileTriangle& face,
                                                 std::uint32_t index)
{
    const Vec3 a = face.vertices[0];
    const Vec3 ab = Vec3(face.vertices[1]) - a;
    const Vec3 ac = Vec3(face.vertices[2]) - a;
    const Vec3 crossDirection = cross(direction, ac);
    const double determinant = dot(ab, crossDirection);
    if (std::abs(determinant) < 1e-12) {
        return {};
    }
    const double inverse = 1 / determinant;
    const Vec3 relative = origin - a;
    const double u = dot(relative, crossDirection) * inverse;
    const Vec3 crossRelative = cross(relative, ab);
    const double v = dot(direction, crossRelative) * inverse;
    const double distance = dot(ac, crossRelative) * inverse;
    if (u < 0 || u > 1 || v < 0 || u + v > 1 || distance <= 1e-7 || distance >= limit) {
        return {};
    }
    const Vec3 normal = cross(ab, ac);
    return SurfaceCrossing{distance, face.surface, determinant > 0, index,
                           normal / std::sqrt(collision_math::square_length(normal))};
}

// corrode-sheets-v1, port: app/site/next/js/map-collision-fixes.mjs isPartitionSheet. Corrode's
// projectile set has 16 invisible SuperGrid_Box sheets (4.7 m up, ~85 m tall, < 0.5 m thick) along
// the building lines; they stop head-height shots and leave bullet holes in the air.
bool corrode_partition_sheet(const json& primitive, const double* m,
                             const std::vector<double>& vertices)
{
    if (primitive.value("name", std::string{}) != "SuperGrid_Box" || vertices.empty()) {
        return false;
    }
    std::array<double, 3> lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
    for (std::size_t v = 0; v + 2 < vertices.size(); v += 3) {
        for (int k = 0; k < 3; ++k) {
            const auto* row = m + k * 4;
            const double w = row[0] * vertices[v] + row[1] * vertices[v + 1]
                + row[2] * vertices[v + 2] + row[3];
            lo[k] = std::min(lo[k], w);
            hi[k] = std::max(hi[k], w);
        }
    }
    return hi[1] - lo[1] > 40.0 && std::min(hi[0] - lo[0], hi[2] - lo[2]) < 0.5;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42145-42215, 7210-7235) @f74986c
void append_collision_set(std::vector<ProjectileTriangle>& output, const json& map,
                          const json& set, std::span<const ShotSurface> surfaces,
                          bool isVolume = false)
{
    const auto indices = set.at("prim").get<std::vector<std::size_t>>();
    const auto matrices = set.at("m").get<std::vector<double>>();
    if (indices.size() != set.at("count").get<std::size_t>() || matrices.size() % 12 != 0
        || matrices.size() / 12 != indices.size()) {
        throw std::runtime_error("Invalid projectile collision set");
    }
    const auto begin = output.size();
    const bool drop_sheets = isVolume && map.value("map", std::string{}) == "rook";
    std::size_t dropped = 0;
    for (std::size_t instance = 0; instance < indices.size(); ++instance) {
        const auto& primitive = map.at("prims").at(indices[instance]);
        const auto vertices = primitive.at("pos").get<std::vector<double>>();
        const auto triangles = primitive.at("idx").get<std::vector<std::size_t>>();
        if (vertices.size() % 3 != 0 || triangles.size() % 3 != 0
            || triangles.size() / 3 != primitive.at("tris").get<std::size_t>()) {
            throw std::runtime_error("Invalid projectile collision primitive");
        }
        const auto* m = matrices.data() + instance * 12;
        if (drop_sheets && corrode_partition_sheet(primitive, m, vertices)) {
            dropped += triangles.size() / 3;
            continue;
        }
        const double det = m[0] * (m[5] * m[10] - m[6] * m[9])
            - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
        const std::array<std::size_t, 3> winding{0, det > 0 ? 2u : 1u, det > 0 ? 1u : 2u};
        const auto surface = surfaces.empty() ? ShotSurface::concrete : surfaces[instance];
        for (std::size_t i = 0; i < triangles.size(); i += 3) {
            Triangle triangle{};
            for (std::size_t v = 0; v < 3; ++v) {
                const auto index = triangles[i + winding[v]];
                if (index >= vertices.size() / 3) {
                    throw std::runtime_error("Invalid projectile collision vertex index");
                }
                const auto* p = vertices.data() + index * 3;
                for (int axis = 0; axis < 3; ++axis) {
                    const auto* row = m + axis * 4;
                    triangle[v][axis] = static_cast<float>(
                        row[0] * p[0] + row[1] * p[1] + row[2] * p[2] + row[3]);
                }
            }
            output.push_back({triangle, surface, isVolume});
        }
    }
    if (output.size() - begin + dropped != set.at("tris").get<std::size_t>()) {
        throw std::runtime_error("Projectile collision triangle count mismatch");
    }
}

std::vector<ShotSurface> volume_surfaces(const std::filesystem::path& path, const json& map,
                                        const json& set)
{
    if (!std::filesystem::exists(path)) {
        return {};
    }
    try {
        const auto doc = read_json(path);
        const auto& codes = doc.at("projectile");
        if (doc.at("v") != 1 || doc.at("map") != map.at("map") || !codes.is_array()
            || codes.size() != set.at("count").get<std::size_t>()) {
            return {};
        }
        std::vector<ShotSurface> surfaces;
        for (const auto& code : codes) {
            if (!code.is_number_integer() || code < 0 || code > 7) {
                return {};
            }
            surfaces.push_back(static_cast<ShotSurface>(code.get<unsigned>()));
        }
        return surfaces;
    } catch (const json::exception&) {
        return {};
    } catch (const std::runtime_error&) {
        return {};
    }
}

}

ProjectileWorld::ProjectileWorld(std::span<const ProjectileTriangle> triangles)
{
    if (triangles.size() > std::numeric_limits<std::uint32_t>::max() / 2) {
        throw std::invalid_argument("Projectile BVH exceeds 32-bit capacity");
    }
    triangles_.reserve(triangles.size());
    for (const auto& triangle : triangles) {
        if (triangle.surface == ShotSurface::ignored) {
            continue;
        }
        if (triangle.surface > ShotSurface::impenetrable
            || !std::ranges::all_of(triangle.vertices, [](Vec3 v) {
                return collision_math::finite(v);
            })) {
            throw std::invalid_argument("Invalid projectile triangle");
        }
        triangles_.push_back(triangle);
    }
    order_.resize(triangles_.size());
    std::iota(order_.begin(), order_.end(), 0u);
    if (!order_.empty()) {
        nodes_.reserve(triangles_.size() / 2 + 1);
        std::vector<Vec3> centroids;
        centroids.reserve(triangles_.size());
        for (const auto& tri : triangles_) {
            centroids.push_back((Vec3(tri.vertices[0]) + Vec3(tri.vertices[1])
                                 + Vec3(tri.vertices[2])) / 3.0);
        }
        auto build_bvh = [&](auto&& self, std::vector<Node>& out, std::uint32_t first,
                             std::uint32_t last, int depth) -> void {
            Node node{triangles_[order_[first]].vertices[0],
                      triangles_[order_[first]].vertices[0], first, last, 0};
            for (auto i = first; i < last; ++i) {
                for (const Vec3 point : triangles_[order_[i]].vertices) {
                    for (int axis = 0; axis < 3; ++axis) {
                        node.low[axis] = std::min(node.low[axis], point[axis]);
                        node.high[axis] = std::max(node.high[axis], point[axis]);
                    }
                }
            }
            const auto nodeIndex = out.size();
            out.push_back(node);
            if (last - first <= 4) {
                return;
            }
            const Vec3 width = node.high - node.low;
            const int axis = width.x > width.y ? (width.x > width.z ? 0 : 2)
                                              : (width.y > width.z ? 1 : 2);
            const double midpoint = (node.low[axis] + node.high[axis]) / 2;
            const auto middle = std::partition(order_.begin() + first, order_.begin() + last,
                [&](std::uint32_t id) {
                    return centroids[id][axis] < midpoint;
                });
            auto split = static_cast<std::uint32_t>(middle - order_.begin());
            if (split == first || split == last) {
                split = first + (last - first) / 2;
            }
            if (depth < 3 && last - first >= 65536) {
                std::vector<Node> leftNodes;
                std::vector<Node> rightNodes;
                leftNodes.reserve((split - first) / 2 + 1);
                rightNodes.reserve((last - split) / 2 + 1);
                auto fut = std::async(std::launch::async, [&] {
                    self(self, rightNodes, split, last, depth + 1);
                });
                self(self, leftNodes, first, split, depth + 1);
                fut.get();
                const auto leftBase = static_cast<std::uint32_t>(out.size());
                for (auto& n : leftNodes) {
                    if (n.right != 0) n.right += leftBase;
                }
                out.insert(out.end(), leftNodes.begin(), leftNodes.end());
                const auto rightBase = static_cast<std::uint32_t>(out.size());
                out[nodeIndex].right = rightBase;
                for (auto& n : rightNodes) {
                    if (n.right != 0) n.right += rightBase;
                }
                out.insert(out.end(), rightNodes.begin(), rightNodes.end());
            } else {
                self(self, out, first, split, depth + 1);
                out[nodeIndex].right = static_cast<std::uint32_t>(out.size());
                self(self, out, split, last, depth + 1);
            }
        };
        build_bvh(build_bvh, nodes_, 0, static_cast<std::uint32_t>(order_.size()), 0);
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42340-42369),
// CnrSARj_.js (beautified 553-577) @f74986c
ProjectileWorld ProjectileWorld::load_map(const std::filesystem::path& path,
                                          std::span<const Triangle> blocks)
{
    const auto map = read_json(path);
    if (map.at("space") != "studio-m") {
        throw std::runtime_error("Unsupported projectile collision space in " + av::path_text(path));
    }
    constexpr std::string_view suffix = ".collision.json";
    const auto filename = path.filename().string();
    if (!filename.ends_with(suffix)) {
        throw std::invalid_argument("Expected a .collision.json projectile sidecar");
    }
    const auto stem = path.parent_path() / filename.substr(0, filename.size() - suffix.size());
    auto artPath = stem;
    artPath += ".glb";
    std::optional<TerrainArt> art;
    if (std::filesystem::exists(artPath)) {
        art = load_terrain_art(path, map);
    }
    return load_map(path, map, blocks, art ? &*art : nullptr);
}

ProjectileWorld ProjectileWorld::load_map(const std::filesystem::path& path, const json& map,
                                          std::span<const Triangle> blocks, const TerrainArt* art)
{
    if (map.at("space") != "studio-m") {
        throw std::runtime_error("Unsupported projectile collision space in " + av::path_text(path));
    }
    constexpr std::string_view suffix = ".collision.json";
    const auto filename = path.filename().string();
    if (!filename.ends_with(suffix)) {
        throw std::invalid_argument("Expected a .collision.json projectile sidecar");
    }
    const auto stem = path.parent_path() / filename.substr(0, filename.size() - suffix.size());
    auto surfacePath = stem;
    surfacePath += ".surfaces.json";
    std::vector<ProjectileTriangle> geometry;
    for (const auto& block : blocks) {
        geometry.push_back({block, ShotSurface::impenetrable});
    }
    if (art) {
        geometry.reserve(geometry.size() + art->triangles.size());
        for (std::size_t i = 0; i < art->triangles.size(); ++i) {
            const auto surface = art->surfaces.empty() ? ShotSurface::concrete
                : static_cast<ShotSurface>(art->surfaces[i]);
            geometry.push_back({art->triangles[i], surface});
        }
    } else {
        for (const auto& set : map.value("walkSets", std::vector<std::string>{"pawn", "greybox"})) {
            if (map.at("sets").contains(set)) {
                append_collision_set(geometry, map, map.at("sets").at(set), {});
            }
        }
    }
    if (const auto& sets = map.at("sets"); sets.contains("projectile")) {
        const auto& projectile = sets.at("projectile");
        const auto surfaces = volume_surfaces(surfacePath, map, projectile);
        append_collision_set(geometry, map, projectile, surfaces, true);
    }
    return ProjectileWorld(geometry);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3579-3634) @f74986c
void ProjectileWorld::build(std::uint32_t first, std::uint32_t last)
{
    Node node{triangles_[order_[first]].vertices[0], triangles_[order_[first]].vertices[0],
              first, last, 0};
    for (auto i = first; i < last; ++i) {
        for (const Vec3 point : triangles_[order_[i]].vertices) {
            for (int axis = 0; axis < 3; ++axis) {
                node.low[axis] = std::min(node.low[axis], point[axis]);
                node.high[axis] = std::max(node.high[axis], point[axis]);
            }
        }
    }
    const auto index = nodes_.size();
    nodes_.push_back(node);
    if (last - first <= 4) {
        return;
    }
    const Vec3 width = node.high - node.low;
    const int axis = width.x > width.y ? (width.x > width.z ? 0 : 2)
                                      : (width.y > width.z ? 1 : 2);
    const double midpoint = (node.low[axis] + node.high[axis]) / 2;
    const auto middle = std::partition(order_.begin() + first, order_.begin() + last,
        [&](std::uint32_t id) {
            const auto& v = triangles_[id].vertices;
            return (static_cast<double>(v[0][axis]) + v[1][axis] + v[2][axis]) / 3 < midpoint;
        });
    auto split = static_cast<std::uint32_t>(middle - order_.begin());
    if (split == first || split == last) {
        split = first + (last - first) / 2;
    }
    build(first, split);
    nodes_[index].right = static_cast<std::uint32_t>(nodes_.size());
    build(split, last);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3897-3985) @f74986c
std::vector<SurfaceCrossing> ProjectileWorld::crossings(Vec3 origin, Vec3 direction,
                                                       double limit) const
{
    std::vector<SurfaceCrossing> result;
    if (nodes_.empty()) {
        return result;
    }
    std::array<std::uint32_t, 128> pending;
    std::size_t size = 0;
    pending[size++] = 0;
    while (size > 0) {
        const auto index = pending[--size];
        const auto& node = nodes_[index];
        if (!intersects_bounds(origin, direction, node.low, node.high, limit)) {
            continue;
        }
        if (node.right != 0) {
            if (size + 2 > pending.size()) {
                throw std::runtime_error("Projectile BVH traversal stack overflow");
            }
            pending[size++] = index + 1;
            pending[size++] = node.right;
        } else {
            for (auto i = node.first; i < node.last; ++i) {
                const auto id = order_[i];
                if (!disabled_.empty() && disabled_[id]) {
                    continue;
                }
                if (auto hit = intersect_triangle(origin, direction, limit, triangles_[id], id)) {
                    result.push_back(*hit);
                }
            }
        }
    }
    std::ranges::sort(result, [](const SurfaceCrossing& a, const SurfaceCrossing& b) {
        return a.distance < b.distance || (a.distance == b.distance && a.triangle < b.triangle);
    });
    return result;
}

// port: app/site/next/js/BiMsX6Xn.js:48 (Al with sightSkip) and OkAdunfX.js:841 at 91eb5be.
std::optional<ProjectileHit> ProjectileWorld::raycast_solid(
    Vec3 origin, Vec3 direction, double limit) const
{
    if (nodes_.empty() || limit <= 0.0) {
        return std::nullopt;
    }
    std::array<std::uint32_t, 128> pending{};
    std::size_t size = 0;
    pending[size++] = 0;
    double bestLimit = limit;
    std::optional<ProjectileHit> best;
    while (size > 0) {
        const auto index = pending[--size];
        const auto& node = nodes_[index];
        if (!intersects_bounds(origin, direction, node.low, node.high, bestLimit)) {
            continue;
        }
        if (node.right != 0) {
            if (size + 2 > pending.size()) {
                throw std::runtime_error("Projectile BVH traversal stack overflow");
            }
            pending[size++] = index + 1;
            pending[size++] = node.right;
        } else {
            for (auto i = node.first; i < node.last; ++i) {
                const auto id = order_[i];
                if (!disabled_.empty() && disabled_[id]) {
                    continue;
                }
                const auto& tri = triangles_[id];
                if (tri.isVolume) {
                    continue;
                }
                if (auto hit = intersect_triangle(origin, direction, bestLimit, tri, id)) {
                    bestLimit = hit->distance;
                    best = ProjectileHit{hit->distance, hit->normal};
                }
            }
        }
    }
    return best;
}

// port: app/site/next/js/OkAdunfX.js:39 (Fs, offset 7732) at 91eb5be
bool ProjectileWorld::sight_clear(Vec3 from, Vec3 to, double margin, SightMode mode) const
{
    const Vec3 delta = to - from;
    const double length = std::sqrt(collision_math::square_length(delta));
    const double limit = length - margin;
    if (limit <= 0.0 || nodes_.empty()) {
        return true;
    }
    const Vec3 direction = delta / length;
    std::array<std::uint32_t, 128> pending{};
    std::size_t size = 0;
    pending[size++] = 0;
    while (size > 0) {
        const auto index = pending[--size];
        const auto& node = nodes_[index];
        if (!intersects_bounds(from, direction, node.low, node.high, limit)) {
            continue;
        }
        if (node.right != 0) {
            if (size + 2 > pending.size()) {
                throw std::runtime_error("Projectile BVH traversal stack overflow");
            }
            pending[size++] = index + 1;
            pending[size++] = node.right;
        } else {
            for (auto i = node.first; i < node.last; ++i) {
                const auto id = order_[i];
                if (!disabled_.empty() && disabled_[id]) {
                    continue;
                }
                const auto& tri = triangles_[id];
                if (mode == SightMode::bot
                        ? (tri.surface == ShotSurface::ignored || tri.surface == ShotSurface::free)
                        : tri.isVolume) {
                    continue;
                }
                if (intersect_triangle(from, direction, limit, tri, id)) {
                    return false;
                }
            }
        }
    }
    return true;
}

// preaim-native-v1: port of OkAdunfX.js Cr (ls on the projectile mesh, sight volumes skipped).
std::optional<SurfaceCrossing> ProjectileWorld::first_sight_hit(Vec3 origin, Vec3 direction,
                                                                double limit) const
{
    std::optional<SurfaceCrossing> best;
    if (nodes_.empty()) {
        return best;
    }
    std::array<std::uint32_t, 128> pending{};
    std::size_t size = 0;
    pending[size++] = 0;
    while (size > 0) {
        const auto index = pending[--size];
        const auto& node = nodes_[index];
        if (!intersects_bounds(origin, direction, node.low, node.high, limit)) {
            continue;
        }
        if (node.right != 0) {
            if (size + 2 > pending.size()) {
                throw std::runtime_error("Projectile BVH traversal stack overflow");
            }
            pending[size++] = index + 1;
            pending[size++] = node.right;
        } else {
            for (auto i = node.first; i < node.last; ++i) {
                const auto& tri = triangles_[order_[i]];
                if (tri.isVolume) {
                    continue;
                }
                if (auto hit = intersect_triangle(origin, direction, limit, tri, order_[i])) {
                    limit = hit->distance;
                    best = hit;
                }
            }
        }
    }
    return best;
}

void ProjectileWorld::set_block_range_enabled(std::size_t first, std::size_t end, bool enabled)
{
    end = std::min(end, triangles_.size());
    if (first >= end) {
        return;
    }
    if (!enabled && disabled_.empty()) {
        disabled_.assign(triangles_.size(), 0);
    }
    if (!disabled_.empty()) {
        std::fill(disabled_.begin() + static_cast<std::ptrdiff_t>(first),
                  disabled_.begin() + static_cast<std::ptrdiff_t>(end),
                  static_cast<std::uint8_t>(enabled ? 0 : 1));
    }
}

}
