#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "agents/agent_data.hpp"

#include "av/core/file_layers.hpp"
#include "av/sim/drill_body.hpp"
#include "av/sim/hitscan.hpp"
#include "av/sim/weapons.hpp"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <vector>

namespace {

using av::sim::HitZone;

const av::sim::WeaponRules& rules()
{
    static const auto dir = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";
    static const auto result = av::sim::WeaponRules::load(dir / "upstream-weapons.json",
                                                         dir / "upstream.json");
    return result;
}

// A vandal shot from the front at height y, resolved by the real hitscan.
std::optional<HitZone> zone_at(std::span<const av::sim::HitShape> shapes, double y, double x)
{
    const std::array target{av::sim::ShotTarget{1, shapes}};
    const auto shot = av::sim::hitscan(av::sim::ProjectileWorld{}, rules(),
                                       rules().weapon("vandal"), {x, y, 3}, {0, 0, -1}, target);
    return shot.first ? shot.first->zone : std::nullopt;
}

}

TEST_CASE("KAY/O chin: a shot 1/8 head height below it is a headshot, 1/3 below is not")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack") || !fs::is_regular_file(content / "kayo.pack")) {
        MESSAGE("Chin check requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    const auto mesh = rig.mesh(content / "kayo.pack");
    const auto pose = rig.pose(rig.clip("stand", true, false), 0., 0.f);
    std::array<glm::mat4, max_bones> matrices{};
    rig.matrices(pose, matrices);
    const auto model = stage({}, 0, 1, pose.ground);
    float chin = 1e9f, top = -1e9f;
    glm::vec3 chin_point{};
    for (const auto& vertex : mesh.vertices) {
        unsigned best = 0;
        for (unsigned i = 1; i < 4; ++i) {
            if (vertex.weights[i] > vertex.weights[best]) best = i;
        }
        if (vertex.joints[best] != rig.head() || vertex.weights[best] < .9f) continue;
        const auto joint = vertex.joints[best];
        const auto p = glm::vec3(model * matrices[joint] * mesh.inverse_bind[joint] *
                                 glm::vec4(vertex.position, 1));
        if (p.y < chin) {
            chin = p.y;
            chin_point = p;
        }
        top = std::max(top, p.y);
    }
    const double head_height = top - chin;
    REQUIRE(head_height > .2);

    const auto rules = fs::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream-drills.json";
    const auto bodies = av::sim::DrillBodies::load(rules);
    av::sim::DrillBodies::Shapes buffer;
    const auto shapes = bodies.place(av::sim::ActorBody{.weapon = "vandal"}, {}, buffer);

    const double x = chin_point.x;
    const double eighth_below = chin - head_height / 8;
    const double third_below = chin - head_height / 3;
    INFO("chin y ", chin, " head height ", head_height);
    // Before the Neck shape became a head zone this shot returned body.
    CHECK(zone_at(shapes, chin + head_height / 4, x) == HitZone::head);
    CHECK(zone_at(shapes, eighth_below, x) == HitZone::head);
    CHECK(zone_at(shapes, third_below, x) == HitZone::body);
    CHECK(zone_at(shapes, chin - head_height * .6, x) == HitZone::body);
}

TEST_CASE("Hush head: her drawn skull fills the head volume standing and crouched")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack") || !fs::is_regular_file(content / "hush.pack")) {
        MESSAGE("Hush's pack is not in git: install content/agents/hush.pack to run this test");
        return;
    }
    const Rig rig(content / "rig.pack");
    const auto mesh = rig.mesh(content / "hush.pack");
    CHECK(mesh.vertices.size() > 8000);
    CHECK(mesh.mask.mips.empty()); // no team tint: the outline marks her side, like every human agent
    const auto bodies = av::sim::DrillBodies::load(
        fs::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream-drills.json");
    for (const float crouch : {0.f, 1.f}) {
        CAPTURE(crouch);
        av::sim::DrillBodies::Shapes buffer;
        const auto shapes = bodies.place(av::sim::ActorBody{.weapon = "vandal"}, {{}, 0, 1, crouch}, buffer);
        std::vector<HeadCapsule> caps;
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            if (shapes[i].zone != HitZone::head || !bodies.is_skull(i)) continue;
            const auto axis = shapes[i].orientation * av::sim::Vec3(0, 1, 0);
            caps.push_back({glm::vec3(shapes[i].center), glm::vec3(axis),
                            float(shapes[i].radius), float(shapes[i].halfLength)});
        }
        REQUIRE_FALSE(caps.empty());
        const auto pose = rig.pose(rig.clip("stand", true, false), 0., crouch);
        std::array<glm::mat4, max_bones> matrices{};
        rig.matrices(pose, matrices);
        const auto model = stage({}, 0, 1, pose.ground);
        rig.align_head(model, matrices, caps);
        glm::vec3 low(1e9f), high(-1e9f);
        for (const auto& vertex : mesh.vertices) {
            for (unsigned i = 0; i < 4; ++i) {
                if (vertex.joints[i] != rig.head() || vertex.weights[i] < .9f) continue;
                const auto p = glm::vec3(model * matrices[rig.head()] * mesh.inverse_bind[rig.head()] *
                                         glm::vec4(vertex.position, 1));
                low = glm::min(low, p);
                high = glm::max(high, p);
            }
        }
        const float height = high.y - low.y;
        INFO("chin ", low.y, " top ", high.y, " volume ", caps[0].center.y, " r ", caps[0].radius);
        CHECK(height > .2f);
        CHECK(height < .4f);
        const double x = (low.x + high.x) / 2;
        // Chin, face and forehead all count as the head; the chest does not.
        CHECK(zone_at(shapes, low.y + height * .15, x) == HitZone::head);
        CHECK(zone_at(shapes, low.y + height * .5, x) == HitZone::head);
        CHECK(zone_at(shapes, low.y + height * .8, x) == HitZone::head);
        CHECK(zone_at(shapes, low.y - height, x) != HitZone::head);
    }
}
