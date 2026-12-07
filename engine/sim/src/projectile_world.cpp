#include "av/sim/hitscan.hpp"
#include "av/core/json.hpp"
#include "collision_math.hpp"
#include "terrain_load.hpp"

#include <algorithm>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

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
    for (std::size_t instance = 0; instance < indices.size(); ++instance) {
        const auto& primitive = map.at("prims").at(indices[instance]);
        const auto vertices = primitive.at("pos").get<std::vector<double>>();
        const auto triangles = primitive.at("idx").get<std::vector<std::size_t>>();
        if (vertices.size() % 3 != 0 || triangles.size() % 3 != 0
            || triangles.size() / 3 != primitive.at("tris").get<std::size_t>()) {
            throw std::runtime_error("Invalid projectile collision primitive");
        }
        const auto* m = matrices.data() + instance * 12;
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
    if (output.size() - begin != set.at("tris").get<std::size_t>()) {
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

const std::shared_ptr<const ProjectileWorld::Data>& ProjectileWorld::empty_data()
{
    static const std::shared_ptr<const Data> empty = std::make_shared<Data>();
    return empty;
}

void ProjectileWorld::Data::init(std::span<const ProjectileTriangle> source)
{
    if (source.size() > std::numeric_limits<std::uint32_t>::max() / 2) {
        throw std::invalid_argument("Projectile BVH exceeds 32-bit capacity");
    }
    triangles.clear();
    triangles.reserve(source.size());
    for (const auto& triangle : source) {
        if (triangle.surface == ShotSurface::ignored) {
            continue;
        }
        if (triangle.surface > ShotSurface::impenetrable
            || !std::ranges::all_of(triangle.vertices, [](Vec3 v) {
                return collision_math::finite(v);
            })) {
            throw std::invalid_argument("Invalid projectile triangle");
        }
        triangles.push_back(triangle);
    }
    order.resize(triangles.size());
    std::iota(order.begin(), order.end(), 0u);
    nodes.clear();
    if (!order.empty()) {
        std::vector<Vec3> centroids;
        centroids.reserve(triangles.size());
        for (const auto& tri : triangles) {
            const auto& v = tri.vertices;
            centroids.push_back((Vec3(v[0]) + Vec3(v[1]) + Vec3(v[2])) / 3.0);
        }
        nodes.reserve(triangles.size() / 2 + 1);
        build(0, static_cast<std::uint32_t>(order.size()), centroids);
    }
}

ProjectileWorld::ProjectileWorld(std::span<const ProjectileTriangle> triangles)
    : map_(empty_data())
{
    blocks_.init(triangles);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42340-42369),
// CnrSARj_.js (beautified 553-577) @f74986c
ProjectileWorld ProjectileWorld::load_map(const std::filesystem::path& path,
                                         std::span<const Triangle> blocks)
{
    std::vector<ProjectileTriangle> blockTriangles;
    blockTriangles.reserve(blocks.size());
    for (const auto& block : blocks) {
        blockTriangles.push_back({block, ShotSurface::impenetrable});
    }

    auto mtime = [](const std::filesystem::path& p) -> std::int64_t {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(p, ec);
        return ec ? -1 : t.time_since_epoch().count();
    };
    std::error_code ec;
    const auto canon = std::filesystem::weakly_canonical(path, ec);
    const std::string stemPath = (ec ? path : canon).string();
    constexpr std::string_view suffix = ".collision.json";
    const auto filename = path.filename().string();
    const auto stem = filename.ends_with(suffix)
        ? path.parent_path() / filename.substr(0, filename.size() - suffix.size())
        : path;
    auto artPath = stem;
    artPath += ".glb";
    auto surfacePath = stem;
    surfacePath += ".surfaces.json";
    const std::string cacheKey = stemPath + "|" + std::to_string(mtime(path)) + "|"
        + std::to_string(mtime(artPath)) + "|" + std::to_string(mtime(surfacePath));

    static std::mutex cacheMutex;
    static std::unordered_map<std::string, std::shared_ptr<const Data>> cache;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (const auto it = cache.find(cacheKey); it != cache.end()) {
            ProjectileWorld world;
            world.blocks_.init(blockTriangles);
            world.map_ = it->second;
            return world;
        }
    }

    const auto map = read_json(path);
    if (map.at("space") != "studio-m") {
        throw std::runtime_error("Unsupported projectile collision space in " + path.string());
    }
    if (!filename.ends_with(suffix)) {
        throw std::invalid_argument("Expected a .collision.json projectile sidecar");
    }
    std::vector<ProjectileTriangle> geometry;
    if (std::filesystem::exists(artPath)) {
        const auto art = load_terrain_art_cached(path, map);
        geometry.reserve(art->triangles.size());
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
    auto builtMap = std::make_shared<Data>();
    builtMap->init(geometry);
    std::shared_ptr<const Data> sharedMap;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto [it, _] = cache.emplace(cacheKey, std::move(builtMap));
        sharedMap = it->second;
    }
    ProjectileWorld world;
    world.blocks_.init(blockTriangles);
    world.map_ = std::move(sharedMap);
    return world;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3579-3634) @f74986c
void ProjectileWorld::Data::build(std::uint32_t first, std::uint32_t last,
                                  std::span<const Vec3> centroids)
{
    const ProjectileTriangle* triPtr = triangles.data();
    std::uint32_t* orderPtr = order.data();
    const Vec3* centPtr = centroids.data();
    Node node{triPtr[orderPtr[first]].vertices[0], triPtr[orderPtr[first]].vertices[0],
              first, last, 0};
    for (auto i = first; i < last; ++i) {
        const auto& verts = triPtr[orderPtr[i]].vertices;
        for (int corner = 0; corner < 3; ++corner) {
            const Vec3 point(verts[corner]);
            node.low.x = std::min(node.low.x, point.x);
            node.low.y = std::min(node.low.y, point.y);
            node.low.z = std::min(node.low.z, point.z);
            node.high.x = std::max(node.high.x, point.x);
            node.high.y = std::max(node.high.y, point.y);
            node.high.z = std::max(node.high.z, point.z);
        }
    }
    const auto index = nodes.size();
    nodes.push_back(node);
    if (last - first <= 4) {
        return;
    }
    const Vec3 width = node.high - node.low;
    const int axis = width.x > width.y ? (width.x > width.z ? 0 : 2)
                                      : (width.y > width.z ? 1 : 2);
    const double midpoint = (node.low[axis] + node.high[axis]) / 2;
    std::uint32_t split = first;
    std::uint32_t right = last;
    while (split < right) {
        if (centPtr[orderPtr[split]][axis] < midpoint) {
            ++split;
        } else {
            --right;
            std::swap(orderPtr[split], orderPtr[right]);
        }
    }
    if (split == first || split == last) {
        split = first + (last - first) / 2;
    }
    build(first, split, centroids);
    nodes[index].right = static_cast<std::uint32_t>(nodes.size());
    build(split, last, centroids);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3897-3985) @f74986c
std::vector<SurfaceCrossing> ProjectileWorld::crossings(Vec3 origin, Vec3 direction,
                                                       double limit) const
{
    std::vector<SurfaceCrossing> result;
    const auto traverse = [&](const Data& data, std::uint32_t indexOffset) {
        if (data.nodes.empty()) {
            return;
        }
        std::array<std::uint32_t, 128> pending;
        std::size_t size = 0;
        pending[size++] = 0;
        while (size > 0) {
            const auto index = pending[--size];
            const auto& node = data.nodes[index];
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
                    const auto id = data.order[i];
                    if (auto hit = intersect_triangle(
                            origin, direction, limit, data.triangles[id], indexOffset + id)) {
                        result.push_back(*hit);
                    }
                }
            }
        }
    };
    traverse(blocks_, 0u);
    traverse(*map_, static_cast<std::uint32_t>(blocks_.triangles.size()));
    std::ranges::sort(result, [](const SurfaceCrossing& a, const SurfaceCrossing& b) {
        return a.distance < b.distance || (a.distance == b.distance && a.triangle < b.triangle);
    });
    return result;
}

// port: app/site/next/js/OkAdunfX.js:39 (Fs, offset 7732) at 91eb5be
bool ProjectileWorld::sight_clear(Vec3 from, Vec3 to, double margin) const
{
    const Vec3 delta = to - from;
    const double length = std::sqrt(collision_math::square_length(delta));
    const double limit = length - margin;
    if (limit <= 0.0 || (blocks_.nodes.empty() && map_->nodes.empty())) {
        return true;
    }
    const Vec3 direction = delta / length;
    const auto clear = [&](const Data& data) {
        if (data.nodes.empty()) {
            return true;
        }
        std::array<std::uint32_t, 128> pending{};
        std::size_t size = 0;
        pending[size++] = 0;
        while (size > 0) {
            const auto index = pending[--size];
            const auto& node = data.nodes[index];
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
                    const auto& tri = data.triangles[data.order[i]];
                    if (tri.isVolume) {
                        continue;
                    }
                    if (intersect_triangle(from, direction, limit, tri, data.order[i])) {
                        return false;
                    }
                }
            }
        }
        return true;
    };
    return clear(blocks_) && clear(*map_);
}

}
