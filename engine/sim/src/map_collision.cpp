#include "av/sim/collision.hpp"
#include "av/sim/studio.hpp"
#include "av/core/json.hpp"
#include "collision_math.hpp"
#include "terrain_load.hpp"

#include <mutex>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>

namespace av::sim {

namespace {

using nlohmann::json;

// port: app/site/next/js/BiMsX6Xn.js (beautified 42145-42193) @f74986c
std::vector<Triangle> expand_primitive(const json& primitive, const double* m)
{
    const auto pos = primitive.at("pos").get<std::vector<double>>();
    const auto idx = primitive.at("idx").get<std::vector<std::size_t>>();
    if (pos.size() % 3 != 0 || idx.size() % 3 != 0
        || idx.size() / 3 != primitive.at("tris").get<std::size_t>()) {
        throw std::runtime_error("Invalid collision primitive");
    }
    const double determinant = m[0] * (m[5] * m[10] - m[6] * m[9])
        - m[1] * (m[4] * m[10] - m[6] * m[8]) + m[2] * (m[4] * m[9] - m[5] * m[8]);
    const std::array<std::size_t, 3> winding{0, determinant > 0 ? 2u : 1u,
                                              determinant > 0 ? 1u : 2u};
    std::vector<Triangle> triangles;
    triangles.reserve(idx.size() / 3);
    for (std::size_t i = 0; i < idx.size(); i += 3) {
        Triangle triangle{};
        for (std::size_t v = 0; v < 3; ++v) {
            const auto index = idx[i + winding[v]];
            if (index >= pos.size() / 3) {
                throw std::runtime_error("Collision vertex index out of range");
            }
            const auto* p = pos.data() + 3 * index;
            for (int axis = 0; axis < 3; ++axis) {
                const auto* row = m + 4 * axis;
                triangle[v][axis] = static_cast<float>(
                    row[0] * p[0] + row[1] * p[1] + row[2] * p[2] + row[3]);
            }
            if (!collision_math::finite(Vec3(triangle[v]))) {
                throw std::runtime_error("Nonfinite transformed collision vertex");
            }
        }
        triangles.push_back(triangle);
    }
    return triangles;
}

bool primitive_name_contains(const json& primitive, std::string_view filter)
{
    const auto name = primitive.value("name", std::string{});
    return !std::ranges::search(name, filter, {}, [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    }).empty();
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42145-42215) @f74986c
void expand_set(const json& doc, const std::string& name, auto&& consume,
                std::string_view name_filter = {})
{
    const auto& set = doc.at("sets").at(name);
    const auto prim = set.at("prim").get<std::vector<std::size_t>>();
    const auto matrices = set.at("m").get<std::vector<double>>();
    if (prim.size() != set.at("count").get<std::size_t>()
        || matrices.size() % 12 != 0 || matrices.size() / 12 != prim.size()) {
        throw std::runtime_error("Invalid collision set " + name);
    }
    std::size_t count = 0;
    for (std::size_t i = 0; i < prim.size(); ++i) {
        const auto& primitive = doc.at("prims").at(prim[i]);
        if (!name_filter.empty() && !primitive_name_contains(primitive, name_filter)) {
            count += primitive.at("tris").get<std::size_t>();
            continue;
        }
        auto triangles = expand_primitive(primitive, matrices.data() + i * 12);
        count += triangles.size();
        consume(std::move(triangles), primitive);
    }
    if (count != set.at("tris").get<std::size_t>()) {
        throw std::runtime_error("Collision triangle count mismatch in set " + name);
    }
}

}

// Port: app/studio/map-data.js:81-111, 513-516 @91eb5be.
StudioLevels CollisionWorld::load_studio_levels(const std::filesystem::path& file)
{
    const auto doc = read_json(file);
    if (doc.at("space") != "studio-m") {
        throw std::runtime_error("Unsupported map collision space in " + file.string());
    }
    std::vector<Triangle> walls, solids, volumes, nav;
    const auto append = [](auto& dest, const auto& tris) {
        dest.insert(dest.end(), tris.begin(), tris.end());
    };
    const auto& sets = doc.at("sets");
    if (sets.contains("gameplay")) {
        expand_set(doc, "gameplay", [&](const auto& tris, const auto&) { append(nav, tris); },
                   "navmesh");
    }
    const auto addSolid = [&](const auto& tris, const json& primitive) {
        append(!nav.empty() && primitive_name_contains(primitive, "volume") ? volumes : solids, tris);
    };
    for (const auto& set : doc.value("walkSets", std::vector<std::string>{"pawn"})) {
        if (sets.contains(set)) {
            expand_set(doc, set, [&](const auto& tris, const json& primitive) {
                append(walls, tris);
                addSolid(tris, primitive);
            });
        }
    }
    if (sets.contains("greybox")) {
        expand_set(doc, "greybox", addSolid);
    }
    return studio_levels(std::move(walls), std::move(solids), std::move(volumes), std::move(nav));
}

CollisionWorld CollisionWorld::load(const std::filesystem::path& file,
                                    std::span<const Triangle> blocks)
{
    return load(file, blocks, false);
}

CollisionWorld CollisionWorld::load_map(const std::filesystem::path& file,
                                        std::span<const Triangle> blocks)
{
    return load(file, blocks, true);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42340-42370) @f74986c
CollisionWorld CollisionWorld::load(const std::filesystem::path& file,
                                    std::span<const Triangle> blocks, bool withArt)
{
    auto mtime = [](const std::filesystem::path& p) -> std::int64_t {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(p, ec);
        return ec ? -1 : t.time_since_epoch().count();
    };
    std::error_code ec;
    const auto canon = std::filesystem::weakly_canonical(file, ec);
    const std::string stemPath = (ec ? file : canon).string();
    const std::string filename = file.filename().string();
    constexpr std::string_view suffix = ".collision.json";
    const auto stem = filename.ends_with(suffix)
        ? file.parent_path() / filename.substr(0, filename.size() - suffix.size())
        : file;
    auto glbPath = stem;
    glbPath += ".glb";
    auto ropePath = stem;
    ropePath += ".ropes.json";
    const std::string cacheKey = stemPath + "|" + std::to_string(mtime(file)) + "|"
        + (withArt ? std::to_string(mtime(glbPath)) : std::string("noart")) + "|"
        + std::to_string(mtime(ropePath));

    static std::mutex mapCacheMutex;
    static std::unordered_map<std::string, std::shared_ptr<const MapTerrain>> mapCache;
    {
        std::lock_guard<std::mutex> lock(mapCacheMutex);
        if (const auto it = mapCache.find(cacheKey); it != mapCache.end()) {
            CollisionWorld world(blocks);
            world.map_ = it->second;
            return world;
        }
    }

    const auto doc = read_json(file);
    if (doc.at("space") != "studio-m") {
        throw std::runtime_error("Unsupported map collision space in " + file.string());
    }
    std::vector<Triangle> terrain;
    for (const auto& set : doc.value("walkSets", std::vector<std::string>{"pawn"})) {
        expand_set(doc, set, [&](std::vector<Triangle> triangles, const auto&) {
            terrain.insert(terrain.end(), triangles.begin(), triangles.end());
        });
    }
    if (withArt) {
        const double clearance = std::max(0.2, doc.value("slopeClearanceUp", 0.35));
        const double margin = std::max(0.0, doc.value("slopeEdgeMargin", 0.1));
        terrain = filter_terrain_art_cached(file, doc, terrain, clearance, margin);
    }
    auto builtMap = std::make_shared<MapTerrain>();
    if (std::filesystem::exists(ropePath)) {
        const auto ropeDoc = read_json(ropePath);
        if (ropeDoc.contains("ropes") && ropeDoc["ropes"].is_array()) {
            for (const auto& entry : ropeDoc["ropes"]) {
                if (!entry.contains("points") || !entry["points"].is_array()) {
                    continue;
                }
                MapRope rope;
                for (const auto& pt : entry["points"]) {
                    if (pt.is_array() && pt.size() >= 3) {
                        rope.points.push_back(
                            {pt[0].get<double>(), pt[1].get<double>(), pt[2].get<double>()});
                    }
                }
                if (entry.contains("tuning") && entry["tuning"].is_object()) {
                    rope.runSpeed = entry["tuning"].value("runSpeed", 675.0);
                }
                if (rope.points.size() >= 2) {
                    builtMap->ropes.push_back(std::move(rope));
                }
            }
        }
    }
    builtMap->terrain = Tree(std::move(terrain));

    for (const auto& set : doc.value("killSets", std::vector<std::string>{})) {
        expand_set(doc, set, [&](std::vector<Triangle> triangles, const auto&) {
            if (triangles.empty()) {
                return;
            }
            Bounds bounds{triangles.front()[0], triangles.front()[0]};
            for (const auto& tri : triangles) {
                for (const auto& point : tri) {
                    for (int axis = 0; axis < 3; ++axis) {
                        bounds.min[axis] = std::min(bounds.min[axis], point[axis]);
                        bounds.max[axis] = std::max(bounds.max[axis], point[axis]);
                    }
                }
            }
            builtMap->killVolumes.push_back({bounds, std::move(triangles)});
        });
    }
    {
        std::lock_guard<std::mutex> lock(mapCacheMutex);
        auto [it, _] = mapCache.emplace(cacheKey, std::move(builtMap));
        CollisionWorld world(blocks);
        world.map_ = it->second;
        return world;
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42223-42269) @f74986c
bool CollisionWorld::in_kill_volume(Vec3 feet) const
{
    constexpr Vec3 ray{0.2873, 0.9219, 0.2601};
    for (const auto& volume : map_->killVolumes) {
        const auto& [min, max] = volume.bounds;
        if (feet.x < min.x || feet.y < min.y || feet.z < min.z
            || feet.x > max.x || feet.y > max.y || feet.z > max.z) {
            continue;
        }
        bool inside = false;
        for (const auto& triangle : volume.triangles) {
            if (collision_math::ray_triangle(feet, ray, triangle, 1e-12) > 0) {
                inside = !inside;
            }
        }
        if (inside) {
            return true;
        }
    }
    return false;
}

}
