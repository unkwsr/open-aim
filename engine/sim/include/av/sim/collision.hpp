#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <span>
#include <vector>

#include <glm/vec3.hpp>
#include <nlohmann/json_fwd.hpp>

namespace av::sim {

using Vec3 = glm::dvec3;
using Triangle = std::array<glm::vec3, 3>;
struct StudioLevels;
struct TerrainArt;
struct DrillMapWorlds;

struct MapRope {
    std::vector<Vec3> points;
    double runSpeed = 675.0;
    // player-ropes-v1: the rest of the rope's tuning (cm, cm/s, seconds as in the sidecar).
    std::string label;
    double walkSpeed = 345.0, accelerationForce = 3500.0, brakingForce = 3500.0;
    double lateralForce = 10000.0, minimumAttachTime = 0.6, minimumDetachTime = 0.6;
    double useDistance = 800.0;
    bool allowDetachAnywhere = true;
    // Oriented box the player capsule must touch before Use works (Pearl), and the
    // line the crosshair is tested against instead of the cable.
    struct Volume { Vec3 center{}; std::array<Vec3, 3> axes{}; Vec3 half{}; };
    std::optional<Volume> attachVolume;
    std::vector<Vec3> interactionPoints;
};

struct Capsule {
    double radius;
    double halfHeight; // From center to foot, including the end cap.
    double stepHeight;
    double walkableNormal;
};

struct CollisionResult {
    Vec3 center{};
    Vec3 wallNormal{};
    bool grounded = false;
    bool hitWall = false;
};

class CollisionWorld {
public:
    // Scenario blocks are a separate BVH and are checked before map terrain.
    explicit CollisionWorld(std::span<const Triangle> blocks = {});
    [[nodiscard]] static CollisionWorld load(const std::filesystem::path& file,
                                             std::span<const Triangle> blocks = {});
    // Loads the collision sidecar and sibling GLB, with optional surface and rope sidecars.
    [[nodiscard]] static CollisionWorld load_map(const std::filesystem::path& file,
                                                 std::span<const Triangle> blocks = {});
    [[nodiscard]] static StudioLevels load_studio_levels(const std::filesystem::path& file);

    [[nodiscard]] CollisionResult move(Vec3 center, Vec3 displacement, const Capsule& capsule,
                                       bool snapToGround) const;
    // Distance to the first walkable floor under origin, clamped to reach when nothing hits.
    [[nodiscard]] double floor_distance(Vec3 origin, double reach, double minNormal) const
    {
        return floor_hit(origin, reach, minNormal);
    }
    [[nodiscard]] bool in_kill_volume(Vec3 feet) const;
    [[nodiscard]] std::optional<double> ray_hit(
        Vec3 origin, Vec3 direction, double maxDistance,
        double minAbsNy = -std::numeric_limits<double>::infinity()) const;
    [[nodiscard]] bool ray_blocked(Vec3 origin, Vec3 direction, double maxDistance) const;
    [[nodiscard]] bool overlaps_capsule(Vec3 center, double radius, double halfSegment) const;
    [[nodiscard]] std::span<const MapRope> ropes() const { return ropes_; }
    [[nodiscard]] std::size_t triangle_count() const;
    [[nodiscard]] std::span<const Triangle> terrain_triangles() const { return terrain_.triangles; }
    void set_block_range_enabled(std::size_t first, std::size_t end, bool enabled);

private:
    friend DrillMapWorlds load_drill_map_worlds_uncached(
        const std::filesystem::path&, std::span<const Triangle>,
        std::span<const Triangle>, double);
    static CollisionWorld load(const std::filesystem::path& file,
                               std::span<const Triangle> blocks, bool withArt);
    static CollisionWorld load(const std::filesystem::path& file, const nlohmann::json& doc,
                               std::span<const Triangle> blocks, const TerrainArt* art);

    struct Bounds {
        // The extrema come from stored float vertices. Comparisons promote them to double.
        glm::vec3 min;
        glm::vec3 max;
    };
    struct Node {
        Bounds bounds;
        std::uint32_t first;
        std::uint32_t end;
        std::uint32_t right = 0;
    };
    struct Tree {
        explicit Tree(std::vector<Triangle> source);
        std::size_t build(std::size_t first, std::size_t end, std::span<const Vec3> centroids);
        template<class Visit>
        bool traverse(const Visit& overlaps, auto&& visit) const;

        std::vector<Triangle> triangles;
        std::vector<std::uint32_t> order;
        std::vector<Node> nodes;
        std::vector<std::uint8_t> disabled;
    };
    static StudioLevels studio_levels(std::vector<Triangle> walls, std::vector<Triangle> solids,
                                      std::vector<Triangle> volumes, std::vector<Triangle> nav);
    struct KillVolume {
        Bounds bounds;
        std::vector<Triangle> triangles;
    };
    struct Contact {
        Vec3 normal;
        double depth;
        double faceY;
        double faceDistance;
        bool atFoot;
    };

    static constexpr std::size_t contactLimit = 32;
    using Contacts = std::array<Contact, contactLimit>;

    bool query_capsule(Vec3 center, double radius, double halfSegment,
                       Contacts* contacts, std::size_t& count) const;
    double floor_hit(Vec3 origin, double reach, double minNormal) const;
    CollisionResult depenetrate(Vec3 center, const Capsule& capsule) const;
    CollisionResult snap_down(Vec3 center, const Capsule& capsule, double reach) const;

    Tree blocks_;
    Tree terrain_;
    std::vector<KillVolume> killVolumes_;
    std::vector<MapRope> ropes_;
};

}
