#pragma once

#include "av/sim/drill_round.hpp"

#include <cstdlib>

namespace av::sim::test {

namespace fs = std::filesystem;
inline const fs::path root = AV_TEST_SOURCE_ROOT;
inline const fs::path rules = root / "data/rulesets/upstream-drills.json";

inline fs::path upstream()
{
    const char* path = std::getenv("AIMVAL_UPSTREAM");
    return path && *path ? fs::path(path) : root / ".upstream/open-aim";
}

inline fs::path map_path(const std::string& map)
{
    for (const auto* directory : {"app/site/aim-maps", "base/aim-maps"}) {
        const auto path = upstream() / directory / (map + ".collision.json");
        if (fs::is_regular_file(path)) {
            return path;
        }
    }
    throw std::runtime_error("Missing collision data for map " + map);
}

struct DrillWorld {
    CollisionWorld collision;
    ProjectileWorld projectiles;
    ProjectileWorld ground;
};

inline DrillWorld drill_world(const std::optional<std::string>& map,
                              std::span<const Triangle> pawn,
                              std::span<const Triangle> bullets, double walkableNormal)
{
    if (map) {
        const auto path = map_path(*map);
        return {CollisionWorld::load_map(path, pawn), ProjectileWorld::load_map(path, bullets),
                drill_ground(path, pawn, walkableNormal)};
    }
    std::vector<ProjectileTriangle> triangles;
    for (const auto& triangle : bullets) {
        triangles.push_back({triangle, ShotSurface::impenetrable});
    }
    return {CollisionWorld(pawn), ProjectileWorld(triangles),
            drill_ground({}, pawn, walkableNormal)};
}

inline DrillWorld drill_world(const SceneDoc& doc, double walkableNormal)
{
    return drill_world(doc.environment.map, drill_blocks(doc, false),
                       drill_blocks(doc, true), walkableNormal);
}

struct DrillResources {
    DrillBodies bodies = DrillBodies::load(rules);
    MovementRules movement = MovementRules::load(rules.parent_path() / "upstream.json");
    WeaponRules weapons = WeaponRules::load(rules.parent_path() / "upstream-weapons.json",
                                            rules.parent_path() / "upstream.json");
};

}
