#include "viewmodel/fpgraph.hpp"

#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#include <doctest/doctest.h>
#include <cstdlib>

TEST_CASE("fpgraph matches upstream bone transforms")
{
    const auto* fixture = std::getenv("AIMVAL_FPGRAPH_FIXTURE");
    if (!fixture) {
        return; // The Node-backed CTest case supplies the fixture.
    }
    const auto reference = av::read_json(fixture);
    const auto base = reference.at("graph").get<std::string>();
    const auto* upstream = std::getenv("AIMVAL_UPSTREAM");
    const auto root = upstream ? std::filesystem::path(upstream)
                               : std::filesystem::path(AV_UPSTREAM_DIR);
    const auto model = av::read_json(root / "app/site/aim-viewmodel/default-vandal.json");
    const auto rig = av::vm::read_rig(model.at("arms").at("skeleton"));
    const auto manifest = av::read_json(base + ".json");
    const auto bytes = av::assets::read_asset_bytes(base + ".bin");
    const av::vm::FpGraph graph(manifest, bytes, rig, false);
    const auto compare = [&](const av::vm::Pose& pose, const nlohmann::json& expected) {
        REQUIRE(pose.size() == expected.size());
        for (std::size_t i = 0; i < pose.size(); ++i) {
            const auto v = expected.at(i).get<std::array<float, 10>>();
            CAPTURE(rig.names[i]);
            CHECK(glm::length(pose[i].position - glm::vec3{v[0], v[1], v[2]}) < .0002f);
            auto q = glm::quat{v[6], v[3], v[4], v[5]};
            if (glm::dot(pose[i].rotation, q) < 0) {
                q = -q;
            }
            CHECK(glm::length(pose[i].rotation - q) < .00002f);
            CHECK(glm::length(pose[i].scale - glm::vec3{v[7], v[8], v[9]}) < .00001f);
        }
    };

    for (const auto& test : reference.at("cases")) {
        CAPTURE(test.value("name", test.value("space", "")));
        av::vm::Pose pose;
        if (test.contains("space")) {
            const auto input = test.at("input").get<std::array<float, 2>>();
            pose = graph.aim(test.at("space").get<std::string>(), {input[0], input[1]});
        } else {
            pose = graph.clip(test.at("name").get<std::string>(), test.at("time").get<float>());
        }
        compare(pose, test.at("bones"));
        auto local = rig.bind;
        av::vm::apply_delta(local, pose, rig, test.at("weight").get<float>());
        compare(local, test.at("localPose"));
    }
}
