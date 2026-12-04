#include "viewmodel/fpgraph.hpp"
#include "viewmodel/procedural.hpp"
#include "viewmodel/viewmodel.hpp"
#include "../client/drill_session.hpp"

#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#include <d3d11.h>
#include <doctest/doctest.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <numbers>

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

TEST_CASE("viewmodel aim-lag spring converges, clamps, and mirrors")
{
    av::vm::AimLagSpring spring;
    CHECK(spring.aim_yaw() == doctest::Approx(0.0f));
    CHECK(spring.aim_pitch() == doctest::Approx(0.0f));

    spring.add_delta(20.0f, -10.0f);
    CHECK(spring.active());
    CHECK(spring.aim_yaw() == doctest::Approx(-15.0f));
    CHECK(spring.aim_pitch() == doctest::Approx(7.5f));

    for (int i = 0; i < 120; ++i) {
        spring.step(1.0f / 60.0f);
    }
    CHECK_FALSE(spring.active());
    CHECK(spring.aim_yaw() == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(spring.aim_pitch() == doctest::Approx(0.0f).epsilon(0.01));

    spring.add_delta(500.0f, -500.0f);
    CHECK(spring.aim_yaw() == doctest::Approx(-89.0f));
    CHECK(spring.aim_pitch() == doctest::Approx(89.0f));
}

TEST_CASE("viewmodel procedural lean, lowering curve, ADS attenuation, and left-handed mirror")
{
    CHECK(av::vm::procedural_bob_curve(0.0f) == doctest::Approx(0.0f));
    CHECK(av::vm::procedural_bob_curve(0.2f) == doctest::Approx(0.0f));
    CHECK(av::vm::procedural_bob_curve(0.6f) > 0.0f);
    CHECK(av::vm::procedural_bob_curve(0.6f) < 1.0f);
    CHECK(av::vm::procedural_bob_curve(1.0f) == doctest::Approx(1.0f));

    const auto lower_hip = av::vm::procedural_lower(5.4f, 5.4f, false, 0.0f);
    CHECK(lower_hip.alpha == doctest::Approx(0.8f));
    CHECK(lower_hip.translation_rig.x == doctest::Approx(-5.0f));
    CHECK(lower_hip.translation_rig.z == doctest::Approx(-1.25f));
    CHECK(lower_hip.pitch_deg == doctest::Approx(0.5f));

    const auto lower_zoomable = av::vm::procedural_lower(5.4f, 5.4f, true, 0.0f);
    CHECK(lower_zoomable.alpha == doctest::Approx(1.0f));

    const auto lower_half_ads = av::vm::procedural_lower(5.4f, 5.4f, true, 0.5f);
    CHECK(lower_half_ads.alpha == doctest::Approx(0.5f));
    CHECK(av::vm::procedural_lower(5.4f, 5.4f, true, 1.0f).alpha == doctest::Approx(0.0f));

    const auto lean_rh = av::vm::procedural_lean(2.0f, 4.0f, false, false);
    const auto lean_lh = av::vm::procedural_lean(2.0f, 4.0f, true, true);
    CHECK(lean_rh.alpha == doctest::Approx(0.67f));
    CHECK(lean_lh.alpha == doctest::Approx(1.0f));
    CHECK(lean_lh.translation_rig.y == doctest::Approx(-lean_rh.translation_rig.y));
    CHECK(lean_lh.roll_deg == doctest::Approx(-lean_rh.roll_deg));
    CHECK(lean_lh.pitch_deg == doctest::Approx(lean_rh.pitch_deg));
}

TEST_CASE("viewmodel landing camera shake envelope and melee airborne dip")
{
    av::vm::LandingCameraShake shake;
    shake.trigger(0.20f);
    CHECK_FALSE(shake.active());

    shake.trigger(2.0f);
    REQUIRE(shake.active());
    shake.advance(0.05f);
    const auto peak = shake.sample();
    CHECK(peak.eye_y_m == doctest::Approx(-0.02f));
    CHECK(peak.roll_rad == doctest::Approx(0.5f * std::numbers::pi_v<float> / 180.0f));

    shake.advance(0.0625f);
    const auto mid = shake.sample();
    CHECK(mid.eye_y_m == doctest::Approx(-0.01f));

    shake.advance(0.07f);
    CHECK_FALSE(shake.active());
    CHECK(shake.sample().eye_y_m == doctest::Approx(0.0f));

    av::vm::MeleeAirborneState melee;
    for (int i = 0; i < 20; ++i) {
        melee.update(0.02f, false, -5.0f);
    }
    CHECK(melee.lift() > 0.02f);
    CHECK(melee.pitch() > 0.04f);
    for (int i = 0; i < 40; ++i) {
        melee.update(0.02f, true, 0.0f);
    }
    CHECK(melee.lift() == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(melee.pitch() == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("viewmodel landing camera dip stays within four centimetres for jumps and high falls")
{
    for (const float speed : {5.0f, 30.0f}) {
        CAPTURE(speed);
        av::vm::LandingCameraShake shake;
        shake.trigger(speed);
        REQUIRE(shake.active());
        shake.advance(0.025f);
        CHECK(shake.sample().eye_y_m == doctest::Approx(-0.02f));
        shake.advance(0.025f);
        CHECK(shake.sample().eye_y_m == doctest::Approx(-0.04f));
        CHECK(shake.sample().roll_rad == doctest::Approx(std::numbers::pi_v<float> / 180.0f));
        shake.advance(0.0625f);
        CHECK(shake.sample().eye_y_m == doctest::Approx(-0.02f));
        shake.advance(0.0625f);
        CHECK_FALSE(shake.active());
        CHECK(shake.sample().eye_y_m == 0.0f);
        CHECK(shake.sample().roll_rad == 0.0f);
    }
}

TEST_CASE("DrillSession full jump camera arc at 240 Hz has only a subtle landing dip")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const aimval::Drill arena{"aimval-arena", "Arena", "", "arena", "vandal", "arena.json"};
    aimval::DrillSession session(source, arena, 0);
    aimval::PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    aimval::Settings settings{};
    settings.pitch_limit = 89;
    constexpr double frame = 1.0 / 240.0;
    for (int i = 0; i < 120; ++i) {
        session.advance(frame, nullptr);
    }
    const float standing = session.camera(103).eye[1];
    av::InputSample down, up;
    const auto jump = player.binds.at("jump").at(0).get<unsigned>();
    down.edges.push_back({jump, true, 0});
    up.edges.push_back({jump, false, 0});
    session.apply_input(down, player, settings);
    session.apply_input(up, player, settings);
    float previous = standing;
    float highest = standing;
    float lowest = standing;
    float largest_step = 0.0f;
    for (int i = 0; i < 480; ++i) {
        session.advance(frame, nullptr);
        const float eye = session.camera(103).eye[1];
        highest = std::max(highest, eye);
        lowest = std::min(lowest, eye);
        largest_step = std::max(largest_step, std::abs(eye - previous));
        previous = eye;
    }
    CHECK(highest > standing + 0.8f);
    CHECK(lowest >= standing - 0.0401f);
    CHECK(lowest < standing - 0.035f);
    CHECK(largest_step < 0.06f);
    CHECK(previous == doctest::Approx(standing));
}

TEST_CASE("viewmodel recoil kick-back decays over 0.25s")
{
    CHECK(av::vm::procedural_recoil_kick(-0.1f, 2.0f, 1.0f, 5.0f, 10, false).kick_alpha ==
          doctest::Approx(0.0f));

    const auto start = av::vm::procedural_recoil_kick(0.0f, 2.0f, 1.0f, 5.0f, 10, false);
    CHECK(start.kick_alpha == doctest::Approx(1.0f));
    CHECK(start.loco_scale == doctest::Approx(0.4f));
    CHECK(start.kick_back_cm == doctest::Approx(-4.0f));
    CHECK(start.pitch_deg == doctest::Approx(0.56f));
    CHECK(start.yaw_deg == doctest::Approx(0.6f));

    const auto mirrored = av::vm::procedural_recoil_kick(0.0f, 2.0f, 1.0f, 5.0f, 10, true);
    CHECK(mirrored.yaw_deg == doctest::Approx(-0.6f));

    const auto mid = av::vm::procedural_recoil_kick(0.125f, 2.0f, 1.0f, 5.0f, 10, false);
    CHECK(mid.kick_alpha == doctest::Approx(0.75f));

    const auto end = av::vm::procedural_recoil_kick(0.25f, 2.0f, 1.0f, 5.0f, 10, false);
    CHECK(end.kick_alpha == doctest::Approx(0.0f));
    CHECK(end.loco_scale == doctest::Approx(1.0f));
}

TEST_CASE("viewmodel motion tuning follows upstream's weapon table and movement states")
{
    const auto vandal = av::vm::gun_motion_tuning("prelude-chaos-vandal");
    CHECK(vandal.fire_blend_out == doctest::Approx(0.25f));
    CHECK(vandal.secondary_stiffness == doctest::Approx(220.0f));
    const auto phantom = av::vm::gun_motion_tuning("phantom");
    CHECK(phantom.fire_blend_out == doctest::Approx(0.1f));
    CHECK(phantom.kick_distance == doctest::Approx(0.5f));
    CHECK(av::vm::gun_motion_tuning("guardian").secondary_stiffness == doctest::Approx(775.0f));
    CHECK(av::vm::gun_motion_tuning("classic").primary_stiffness == doctest::Approx(600.0f));

    CHECK(av::vm::procedural_recoil_kick(0.0f, 2.0f, 1.0f, 5.0f, 10, false, 3.0f).kick_back_cm ==
          doctest::Approx(-12.0f));

    // Walking and crouching reach full movement weight at their own top speed.
    CHECK(av::vm::movement_alpha(5.4f, 5.4f, false, false, 1.0f) == doctest::Approx(1.0f));
    CHECK(av::vm::movement_alpha(5.4f * 0.6f, 5.4f, false, true, 1.0f) == doctest::Approx(1.0f));
    CHECK(av::vm::movement_alpha(5.4f * 0.35f, 5.4f, true, false, 1.0f) == doctest::Approx(1.0f));
    CHECK(av::vm::movement_alpha(5.4f * 0.76f, 5.4f, false, false, 0.76f) ==
          doctest::Approx(1.0f));
    CHECK(av::vm::movement_alpha(1.0f, 0.0f, false, false, 1.0f) == doctest::Approx(0.0f));
}

TEST_CASE("viewmodel aim sway secondary spring trails the primary")
{
    av::vm::AimSway sway;
    sway.configure("vandal");
    // A right turn: upstream's last minus current yaw is negative, which drives the east pose.
    sway.add_delta(-10.0f, 0.0f);
    CHECK(sway.primary().aim_yaw() == doctest::Approx(7.5f));
    CHECK(sway.secondary().aim_yaw() == doctest::Approx(7.5f));
    for (int i = 0; i < 6; ++i) {
        sway.step(1.0f / 60.0f);
    }
    CHECK(sway.secondary().aim_yaw() > sway.primary().aim_yaw() + 1.0f);

    sway.configure("vandal");
    CHECK(sway.secondary().active());
    sway.configure("phantom");
    CHECK_FALSE(sway.secondary().active());
}

TEST_CASE("fpgraph fire montage is additive and blends out")
{
    const std::filesystem::path root = AV_UPSTREAM_DIR;
    const auto base = root / "app/site/aim-ads/viewmodel.fpgraph.f955f486d1";
    const auto model_path = root / "app/site/aim-viewmodel/default-vandal.json";
    if (!std::filesystem::exists(base.string() + ".json") || !std::filesystem::exists(model_path)) {
        return;
    }
    const auto rig = av::vm::read_rig(av::read_json(model_path).at("arms").at("skeleton"));
    const auto bytes = av::assets::read_asset_bytes(base.string() + ".bin");
    const av::vm::FpGraph graph(av::read_json(base.string() + ".json"), bytes, rig, false);
    REQUIRE(graph.has_fire());

    const auto moved = [&](float seconds) {
        auto pose = rig.bind;
        graph.apply_fire(pose, rig, seconds, 0.0f, 0.25f);
        float largest = 0.0f;
        for (std::size_t i = 0; i < pose.size(); ++i) {
            largest = std::max(largest, glm::length(pose[i].position - rig.bind[i].position));
            largest = std::max(largest, 1.0f - std::abs(glm::dot(pose[i].rotation,
                                                                 rig.bind[i].rotation)));
        }
        return largest;
    };
    CHECK(moved(0.05f) > 1e-4f);
    CHECK(moved(0.4f) == doctest::Approx(0.0f));
    CHECK(moved(-1.0f) == doctest::Approx(0.0f));
}

TEST_CASE("DrillSession interpolates sub-tick alpha between 0 and 1")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const aimval::Drill arena{"aimval-arena", "Arena", "", "arena", "vandal", "arena.json"};
    aimval::DrillSession session(source, arena, 0);

    session.advance(0.01, nullptr);
    const double first_alpha = session.alpha();
    CHECK(first_alpha > 0.0);
    CHECK(first_alpha < 1.0);

    const auto v0 = session.weapon_view(0.0);
    const auto v_mid = session.weapon_view(0.5);
    const auto v1 = session.weapon_view(1.0);
    CHECK(v1.seconds > v0.seconds);
    CHECK(v_mid.seconds == doctest::Approx(0.5f * (v0.seconds + v1.seconds)));
}

TEST_CASE("Viewmodel treats null materialMaps entries as absent")
{
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, &context)));

    // 3 verts * (12 + 12 + 8 + 4 + 4) + 3 indices * 2 = 126 bytes per mesh.
    constexpr std::size_t mesh_bytes = 3 * (12 + 12 + 8 + 4 + 4) + 6;
    std::vector<std::byte> bin(mesh_bytes * 2);
    const auto write_indices = [&](std::size_t offset) {
        const std::array<std::uint16_t, 3> idx{0, 1, 2};
        std::memcpy(bin.data() + offset + mesh_bytes - 6, idx.data(), sizeof(idx));
    };
    write_indices(0);
    write_indices(mesh_bytes);

    const nlohmann::json manifest = {
        {"toViewQuat", {0.0, 0.0, 0.0, 1.0}},
        {"camera", {0.0, 0.0, 0.0}},
        {"attach", {{"bone", "R_WeaponPoint"}, {"q", {0.0, 0.0, 0.0, 1.0}}}},
        {"gun", {
            {"verts", 3}, {"tris", 1},
            {"skeleton", {{"names", {"Root"}}, {"parents", {-1}}, {"t", {0, 0, 0}}, {"q", {0, 0, 0, 1}}}},
            {"groups", {{{"start", 0}, {"count", 3}, {"materialIndex", 0}},
                        {{"start", 0}, {"count", 3}, {"materialIndex", 1}}}}
        }},
        {"arms", {
            {"verts", 3}, {"tris", 1},
            {"skeleton", {{"names", {"R_WeaponPoint"}}, {"parents", {-1}}, {"t", {0, 0, 0}}, {"q", {0, 0, 0, 1}}}}
        }},
        {"anims", nlohmann::json::object()},
        {"offsets", {{"gun.mesh", {0, mesh_bytes}}, {"arms.mesh", {mesh_bytes, mesh_bytes}}}},
        {"skinMaterials", {
            {{"alphaMode", "OPAQUE"}, {"materialMaps", {
                {"map", nullptr}, {"normalMap", nullptr}, {"roughnessMap", nullptr},
                {"metalnessMap", nullptr}, {"aoMap", nullptr}
            }}},
            {{"alphaMode", "BLEND"},
             {"iridescence", {{"mode", nullptr}, {"intensity", nullptr}}},
             {"materialMaps", {
                {"roughnessMap", nullptr}, {"metalnessMap", nullptr}, {"aoMap", nullptr},
                {"emissiveMap", nullptr}, {"iridescenceMask", nullptr}, {"iridescenceGradient", nullptr}
            }}}
        }}
    };
    const auto text = manifest.dump();
    std::vector<std::byte> json_bytes(text.size());
    std::memcpy(json_bytes.data(), text.data(), text.size());

    av::assets::Pack pack;
    pack.blobs.push_back({"aim-viewmodel/null-maps-test.json", std::move(json_bytes)});
    pack.blobs.push_back({"aim-viewmodel/null-maps-test.bin", std::move(bin)});

    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto pack_path = std::filesystem::path(AV_TEST_SCRATCH) /
        ("null-maps-viewmodel-" + std::to_string(suffix) + ".pack");
    std::filesystem::create_directories(pack_path.parent_path());
    av::assets::write_pack(pack_path, pack);

    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    CHECK_NOTHROW(av::Viewmodel(gpu.Get(), pack_path, source, "null-maps-test"));

    std::error_code ignored;
    std::filesystem::remove(pack_path, ignored);
}
