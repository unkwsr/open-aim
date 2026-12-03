#pragma once

#include "av/sim/hitscan.hpp"
#include "av/sim/scene_doc.hpp"

#include <array>
#include <map>

namespace av::sim {

class DrillBodies {
public:
    [[nodiscard]] static DrillBodies load(const std::filesystem::path& file);

    // Position is the centre of a sphere or the feet of a humanoid.
    struct Pose {
        Vec3 position{};
        double yaw = 0;
        double scale = 1;
        double crouch = 0;
    };

    static constexpr std::size_t shapeCount = 22;
    using Shapes = std::array<HitShape, shapeCount>;

    [[nodiscard]] std::span<const HitShape> place(const ActorBody& body, const Pose& pose,
                                                  Shapes& output) const;

private:
    struct LocalPose {
        Vec3 center;
        glm::dquat orientation;
    };
    using PoseTable = std::array<LocalPose, shapeCount>;

    Shapes shapes_;
    std::map<std::string, PoseTable, std::less<>> poses_;
    double sphereRadius_ = 0;
};

}
