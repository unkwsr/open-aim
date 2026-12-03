#include "av/sim/drill_body.hpp"

#include <algorithm>
#include <fstream>

namespace av::sim {
namespace {

using nlohmann::json;

Vec3 vector(const json& value)
{
    return {value.at(0), value.at(1), value.at(2)};
}

}

DrillBodies DrillBodies::load(const std::filesystem::path& file)
{
    std::ifstream stream(file);
    if (!stream) {
        throw std::runtime_error("Cannot open drill rules: " + file.string());
    }
    const auto data = json::parse(stream).at("hitboxes");
    DrillBodies result;
    result.sphereRadius_ = data.at("sphereRadius");
    const auto& shapes = data.at("shapes");
    if (shapes.size() != shapeCount) {
        throw std::runtime_error("Invalid humanoid hitbox count");
    }
    for (std::size_t i = 0; i < shapeCount; ++i) {
        const auto& shape = shapes.at(i);
        const auto& kind = shape.at("kind");
        const auto& zone = shape.at("zone");
        auto& local = result.shapes_[i];
        local.kind = kind == "sphere" ? HitShapeKind::sphere
            : kind == "capsule" ? HitShapeKind::capsule : HitShapeKind::box;
        local.zone = zone == "head" ? HitZone::head
            : zone == "body" ? HitZone::body : HitZone::legs;
        local.radius = shape.value("radius", 0.0);
        local.halfLength = shape.value("halfLength", 0.0);
        if (shape.contains("half")) {
            local.halfExtents = vector(shape.at("half"));
        }
    }
    for (const auto& [key, frame] : data.at("poses").items()) {
        auto& pose = result.poses_[key];
        for (std::size_t i = 0; i < shapeCount; ++i) {
            const auto& local = frame.at(i);
            pose[i] = {vector(local), glm::dquat(local.at(6).get<double>(),
                local.at(3).get<double>(), local.at(4).get<double>(), local.at(5).get<double>())};
        }
    }
    return result;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8198-8201, 8219-8264, 48545-48575) @f74986c
std::span<const HitShape> DrillBodies::place(const ActorBody& body, const Pose& pose,
                                            Shapes& output) const
{
    if (body.shape == BodyShape::sphere) {
        output[0] = {HitShapeKind::sphere, HitZone::head, pose.position};
        output[0].radius = body.radius.value_or(sphereRadius_ * body.headSize) * pose.scale;
        return std::span(output).first(1);
    }

    // shortcut: collision uses the stationary upper and lower pose until bot animation lands.
    std::string suffix;
    if (body.weapon && *body.weapon != "melee") {
        suffix = body.weaponPose == "ads" ? ":vandal:ads" : ":vandal";
    }
    const auto& stand = poses_.at("stand" + suffix);
    const auto& crouch = poses_.at("crouch" + suffix);
    const double blend = body.motion == "crouch" ? 1 : std::clamp(pose.crouch, 0.0, 1.0);
    const double scale = pose.scale * body.hitbox_scale();
    const auto yaw = glm::angleAxis(pose.yaw, Vec3{0, 1, 0});
    output = shapes_;
    for (std::size_t i = 0; i < shapeCount; ++i) {
        auto& shape = output[i];
        const auto& a = stand[i];
        const auto& b = crouch[i];
        const auto oriented = glm::dot(a.orientation, b.orientation) < 0
            ? -b.orientation : b.orientation;
        const auto rotation = glm::normalize(a.orientation * (1 - blend) + oriented * blend);
        shape.center = pose.position + yaw * (glm::mix(a.center, b.center, blend) * scale);
        shape.orientation = yaw * rotation;
        shape.radius *= scale;
        shape.halfLength *= scale;
        shape.halfExtents *= scale;
    }
    return output;
}

}
