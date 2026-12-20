#pragma once

#include "av/sim/weapons.hpp"

#include <glm/gtc/quaternion.hpp>
#include <limits>
#include <nlohmann/json_fwd.hpp>

namespace av::sim {

struct TerrainArt;
struct DrillMapWorlds;

enum class ShotSurface : std::uint8_t {
    ignored, free, glass, dirt, wood, concrete, metal, impenetrable,
};

struct ProjectileTriangle {
    Triangle vertices;
    ShotSurface surface;
    bool isVolume = false;
};

struct SurfaceCrossing {
    double distance;
    ShotSurface surface;
    bool entering;
    std::uint32_t triangle;
    Vec3 normal{};
};

struct ProjectileHit {
    double distance = 0.0;
    Vec3 normal{};
};

class ProjectileWorld {
public:
    explicit ProjectileWorld(std::span<const ProjectileTriangle> triangles = {});
    // Loads the authored projectile volumes and, when present, the sibling map art.
    [[nodiscard]] static ProjectileWorld load_map(const std::filesystem::path& collision,
                                                  std::span<const Triangle> blocks = {});
    [[nodiscard]] std::size_t triangle_count() const { return triangles_.size(); }
    [[nodiscard]] std::vector<SurfaceCrossing> crossings(Vec3 origin, Vec3 direction,
                                                        double limit) const;
    // Closest non-volume triangle hit within `limit` (port: app/site/next/js/BiMsX6Xn.js:48 Al
    // with sightSkip at OkAdunfX.js:841 at 91eb5be).
    [[nodiscard]] std::optional<ProjectileHit> raycast_solid(
        Vec3 origin, Vec3 direction,
        double limit = std::numeric_limits<double>::infinity()) const;
    // Fast sight-line check matching upstream Fs(...) (OkAdunfX.js:39 at 91eb5be),
    // skipping projectile volume triangles (sightSkip).
    // Bot sight includes projectile volumes and ignores free/ignored surfaces.
    enum class SightMode { standard, bot };
    [[nodiscard]] bool sight_clear(Vec3 from, Vec3 to, double margin = 0.03,
                                   SightMode mode = SightMode::standard) const;
    // preaim-native-v1: nearest non-volume triangle along the ray, either face; matches the
    // pre-aim tracker's Cr(...) (OkAdunfX.js, ls(e.projectile, ..., If=150, sightSkip)).
    [[nodiscard]] std::optional<SurfaceCrossing> first_sight_hit(Vec3 origin, Vec3 direction,
                                                                 double limit) const;
    void set_block_range_enabled(std::size_t first, std::size_t end, bool enabled);

private:
    friend DrillMapWorlds load_drill_map_worlds_uncached(
        const std::filesystem::path&, std::span<const Triangle>,
        std::span<const Triangle>, double);
    static ProjectileWorld load_map(const std::filesystem::path& path, const nlohmann::json& map,
                                    std::span<const Triangle> blocks, const TerrainArt* art);
    struct Node {
        Vec3 low, high;
        std::uint32_t first, last, right;
    };
    void build(std::uint32_t first, std::uint32_t last);

    std::vector<ProjectileTriangle> triangles_;
    std::vector<std::uint32_t> order_;
    std::vector<Node> nodes_;
    std::vector<std::uint8_t> disabled_;
};

enum class HitShapeKind { sphere, capsule, box };

struct HitShape {
    HitShapeKind kind;
    HitZone zone;
    Vec3 center{};
    glm::dquat orientation{1, 0, 0, 0};
    double radius = 0;
    double halfLength = 0;
    Vec3 halfExtents{};
};

struct ShotTarget {
    std::uint32_t id; // Must be unique among targets in the query.
    std::span<const HitShape> shapes;
    bool passThrough = true; // Humanoid targets allow a bullet to continue.
};

struct ShotImpact {
    Vec3 point{};
    double distance = 0;
    std::optional<std::uint32_t> actor;
    std::optional<HitZone> zone;
    double damage = 0;
    double wallMultiplier = 1;
};

struct WallImpact {
    Vec3 point{};
    Vec3 normal{};
    ShotSurface surface = ShotSurface::ignored;
};

struct PelletResult {
    Vec3 origin{};
    Vec3 direction{};
    std::optional<ShotImpact> first;
    std::vector<ShotImpact> additional;
    std::vector<WallImpact> holes;
    double range = std::numeric_limits<double>::infinity();
    ShotSurface firstWallSurface = ShotSurface::ignored;
};

struct ResolvedShot {
    std::vector<PelletResult> pellets;
    std::size_t primary = 0;
};

// Directions must have unit length. Hitboxes use world-space poses supplied by the caller.
[[nodiscard]] std::optional<double> ray_hit_shape(Vec3 origin, Vec3 direction, const HitShape& shape);
[[nodiscard]] PelletResult hitscan(const ProjectileWorld& world, const WeaponRules& rules,
                                   const WeaponDefinition& weapon, Vec3 origin, Vec3 direction,
                                   std::span<const ShotTarget> targets);
[[nodiscard]] ResolvedShot resolve_weapon_shot(const ProjectileWorld& world,
                                               const WeaponRules& rules,
                                               const WeaponDefinition& weapon,
                                               const WeaponShot& shot,
                                               std::span<const ShotTarget> targets);

}
