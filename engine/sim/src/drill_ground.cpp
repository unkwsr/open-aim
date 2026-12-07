#include "av/sim/drill_round.hpp"
#include "terrain_load.hpp"

#include <av/core/json.hpp>
#include <glm/geometric.hpp>
#include <mutex>
#include <unordered_map>

namespace av::sim {

// port: app/site/next/js/BiMsX6Xn.js (beautified 42145-42215, 42338-42362) @f74986c
ProjectileWorld drill_ground(const std::filesystem::path& collision,
                             std::span<const Triangle> blocks, double walkableNormal)
{
    const auto add = [&](std::vector<ProjectileTriangle>& floors, Triangle triangle) {
        const auto normal = glm::cross(Vec3(triangle[1]) - Vec3(triangle[0]),
                                       Vec3(triangle[2]) - Vec3(triangle[0]));
        const double length = glm::length(normal);
        if (length <= 0 || std::abs(normal.y) < length * walkableNormal) {
            return;
        }
        if (normal.y < 0) {
            std::swap(triangle[1], triangle[2]);
        }
        floors.push_back({triangle, ShotSurface::impenetrable});
    };
    std::vector<ProjectileTriangle> blockFloors;
    blockFloors.reserve(blocks.size());
    for (const auto& block : blocks) {
        add(blockFloors, block);
    }
    if (collision.empty()) {
        return ProjectileWorld(blockFloors);
    }

    auto mtime = [](const std::filesystem::path& p) -> std::int64_t {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(p, ec);
        return ec ? -1 : t.time_since_epoch().count();
    };
    std::error_code ec;
    const auto canon = std::filesystem::weakly_canonical(collision, ec);
    const std::string stemPath = (ec ? collision : canon).string();
    constexpr std::string_view suffix = ".collision.json";
    const auto filename = collision.filename().string();
    const auto glb = filename.ends_with(suffix)
        ? collision.parent_path() / (filename.substr(0, filename.size() - suffix.size()) + ".glb")
        : collision;
    const std::string key = stemPath + "|" + std::to_string(mtime(collision)) + "|"
        + std::to_string(mtime(glb)) + "|" + std::to_string(walkableNormal);

    static std::mutex cacheMutex;
    static std::unordered_map<std::string, std::shared_ptr<const ProjectileWorld::Data>> cache;
    std::shared_ptr<const ProjectileWorld::Data> sharedMap;
    {
        std::lock_guard<std::mutex> lock(cacheMutex);
        if (const auto it = cache.find(key); it != cache.end()) {
            sharedMap = it->second;
        }
    }
    if (!sharedMap) {
        std::vector<Triangle> terrain;
        const auto doc = av::read_json(collision);
        if (doc.at("space") != "studio-m") {
            throw std::runtime_error("Unsupported bot collision space " + collision.string());
        }
        for (const auto& name : doc.value("walkSets", std::vector<std::string>{"pawn"})) {
            const auto& set = doc.at("sets").at(name);
            const auto prim = set.at("prim").get<std::vector<std::size_t>>();
            const auto matrices = set.at("m").get<std::vector<double>>();
            if (matrices.size() != prim.size() * 12) {
                throw std::runtime_error("Invalid bot collision transforms");
            }
            for (std::size_t i = 0; i < prim.size(); ++i) {
                const auto& mesh = doc.at("prims").at(prim[i]);
                const auto vertices = mesh.at("pos").get<std::vector<double>>();
                const auto indices = mesh.at("idx").get<std::vector<std::size_t>>();
                if (indices.size() % 3 || vertices.size() % 3) {
                    throw std::runtime_error("Invalid bot collision mesh");
                }
                for (std::size_t part = 0; part < indices.size(); part += 3) {
                    Triangle triangle;
                    for (std::size_t j = 0; j < 3; ++j) {
                        const auto vertex = indices[part + j];
                        if (vertex >= vertices.size() / 3) {
                            throw std::runtime_error("Invalid bot collision vertex index");
                        }
                        const double* p = vertices.data() + vertex * 3;
                        for (int axis = 0; axis < 3; ++axis) {
                            const double* row = matrices.data() + i * 12 + axis * 4;
                            triangle[j][axis] = static_cast<float>(
                                row[0] * p[0] + row[1] * p[1] + row[2] * p[2] + row[3]);
                        }
                    }
                    terrain.push_back(triangle);
                }
            }
        }
        const double clearance = std::max(0.2, doc.value("slopeClearanceUp", 0.35));
        const double margin = std::max(0.0, doc.value("slopeEdgeMargin", 0.1));
        terrain = filter_terrain_art_cached(collision, doc, terrain, clearance, margin);
        std::vector<ProjectileTriangle> mapFloors;
        mapFloors.reserve(terrain.size());
        for (const auto& triangle : terrain) {
            add(mapFloors, triangle);
        }
        auto built = std::make_shared<ProjectileWorld::Data>();
        built->init(mapFloors);
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto [it, _] = cache.emplace(key, std::move(built));
        sharedMap = it->second;
    }

    ProjectileWorld world;
    world.blocks_.init(blockFloors);
    world.map_ = std::move(sharedMap);
    return world;
}

}
