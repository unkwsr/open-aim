#include "av/sim/drill_round.hpp"
#include "terrain_load.hpp"

#include <av/core/json.hpp>
#include <glm/geometric.hpp>

namespace av::sim {

namespace {

ProjectileWorld build_ground_world(std::span<const Triangle> blocks,
                                   std::span<const Triangle> terrain, double walkableNormal)
{
    std::vector<ProjectileTriangle> floors;
    const auto add = [&](Triangle triangle) {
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
    for (const auto& block : blocks) {
        add(block);
    }
    for (const auto& triangle : terrain) {
        add(triangle);
    }
    return ProjectileWorld(floors);
}

} // namespace

// port: app/site/next/js/BiMsX6Xn.js (beautified 42145-42215, 42338-42362) @f74986c
ProjectileWorld drill_ground(const std::filesystem::path& collision,
                             std::span<const Triangle> blocks, double walkableNormal)
{
    std::vector<Triangle> terrain;
    if (!collision.empty()) {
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
        auto art = load_terrain_art(collision, doc);
        terrain = filter_terrain_art(terrain, std::move(art.triangles), art.surfaces,
                                     clearance, margin);
    }
    return build_ground_world(blocks, terrain, walkableNormal);
}

DrillMapWorlds load_drill_map_worlds(
    const std::filesystem::path& collisionPath,
    std::span<const Triangle> blocks,
    std::span<const Triangle> projectileBlocks,
    double walkableNormal)
{
    const auto doc = av::read_json(collisionPath);
    if (doc.at("space") != "studio-m") {
        throw std::runtime_error("Unsupported map collision space in " + collisionPath.string());
    }
    const auto art = load_terrain_art(collisionPath, doc);
    auto collision = CollisionWorld::load(collisionPath, doc, blocks, &art);
    auto projectiles = ProjectileWorld::load_map(collisionPath, doc, projectileBlocks, &art);
    auto ground = build_ground_world(blocks, collision.terrain_triangles(), walkableNormal);
    return {std::move(collision), std::move(projectiles), std::move(ground)};
}

}
