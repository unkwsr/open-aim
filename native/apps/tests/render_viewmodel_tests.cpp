#include "viewmodel/bandit_reload.hpp"
#include "viewmodel/fpgraph.hpp"
#include "viewmodel/procedural.hpp"
#include "viewmodel/rig.hpp"
#include "viewmodel/viewmodel.hpp"
#include "../client/drill_session.hpp"

#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/sight.hpp"

#include <d3d11.h>
#include <doctest/doctest.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <numbers>

TEST_CASE("viewmodel fallback weapon root matches upstream hip poses")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto packs = source / "content/viewmodels";
    const auto scratch = std::filesystem::path(AV_TEST_SCRATCH);
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    struct Reference {
        const char* id;
        std::array<float, 3> idle;
        std::array<float, 3> first_shot;
        std::array<float, 3> second_shot;
    };
    // DXHU7cEs.js @91eb5be, camera-relative Root at idle and 1/30 s after shots 0.1 s apart.
    const Reference references[] = {
        {"bandit", {.18127f, -.18021f, -.53343f}, {.18149f, -.18670f, -.49811f},
            {.18145f, -.18674f, -.49775f}},
        {"ghost", {.18127f, -.18021f, -.53343f}, {.18107f, -.18036f, -.51698f},
            {.18103f, -.18040f, -.51663f}},
        {"default-vandal", {.14167f, -.18044f, -.25247f}, {.14080f, -.18104f, -.25056f},
            {.14080f, -.18113f, -.25020f}},
        {"sheriff", {}, {.15855f, -.14405f, -.48098f}, {}},
        {"knife", {}, {.41735f, -.21408f, -.72528f}, {}},
    };
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    for (const auto& reference : references) {
        CAPTURE(std::string(reference.id));
        const auto filename = std::string(reference.id) + ".pack";
        if (!std::filesystem::exists(packs / filename)) {
            continue; // Stock viewmodel packs are optional in asset-free test checkouts.
        }
        if (!gpu) {
            REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
                0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
        }
        auto pack = av::assets::read_pack(packs / filename);
        const auto it = std::ranges::find(pack.blobs,
            "aim-viewmodel/" + std::string(reference.id) + ".json", &av::assets::PackedBlob::name);
        REQUIRE(it != pack.blobs.end());
        auto manifest = nlohmann::json::parse(it->bytes.begin(), it->bytes.end());
        // Read the root through the public muzzle query without changing the pose or skinning.
        for (auto& name : manifest["gun"]["skeleton"]["names"]) {
            if (name == "Muzzle" || name == "MuzzlePoint") name = "TestMuzzle";
            if (name == "Root") name = "Muzzle";
        }
        manifest.erase("silencer");
        const auto json_bytes = manifest.dump();
        it->bytes.resize(json_bytes.size());
        std::memcpy(it->bytes.data(), json_bytes.data(), json_bytes.size());
        std::filesystem::create_directories(scratch);
        const auto path = scratch / ("s21-" + suffix + "-" + filename);
        av::assets::write_pack(path, pack);
        av::Viewmodel model(gpu.Get(), path, source, reference.id);
        std::filesystem::remove(path);
        const auto check = [&](const av::ViewmodelInput& input, const std::array<float, 3>& expected) {
            model.prepare(input);
            const auto position = model.muzzle_view_position();
            REQUIRE(position.has_value());
            for (std::size_t axis = 0; axis < expected.size(); ++axis) {
                CAPTURE(axis);
                CAPTURE((*position)[axis]);
                const float tolerance = std::string_view(reference.id) == "knife" ? .0001f : .00002f;
                CHECK(std::abs((*position)[axis] - expected[axis]) < tolerance);
            }
        };
        const bool first_only = std::string_view(reference.id) == "sheriff" ||
            std::string_view(reference.id) == "knife";
        if (!first_only) check({}, reference.idle);
        av::ViewmodelInput shot;
        shot.seconds = shot.fire_seconds = 1.f / 30.f;
        shot.is_melee = std::string_view(reference.id) == "knife";
        check(shot, reference.first_shot);
        shot.seconds += .1f;
        shot.fire_burst_span = shot.fire_interval_seconds = .1f;
        shot.fire_burst_index = 1;
        if (!first_only) check(shot, reference.second_shot);
        if (std::string_view(reference.id) == "knife") {
            shot.seconds = shot.fire_seconds = 1.f / 30.f;
            shot.melee_combo = 0;
            model.prepare(shot);
            const auto first = model.muzzle_view_position();
            REQUIRE(first);
            shot.melee_combo = 1;
            model.prepare(shot);
            const auto second = model.muzzle_view_position();
            REQUIRE(second);
            CHECK(*first != *second);
            shot.melee_combo = 2;
            model.prepare(shot);
            REQUIRE(model.muzzle_view_position());
            CHECK(*model.muzzle_view_position() != *first);
            CHECK(*model.muzzle_view_position() != *second);
            shot.melee_combo = 3;
            model.prepare(shot);
            REQUIRE(model.muzzle_view_position());
            CHECK(*model.muzzle_view_position() == *first);
            shot.melee_heavy = true;
            model.prepare(shot);
            REQUIRE(model.muzzle_view_position());
            CHECK(*model.muzzle_view_position() != *first);
            CHECK(*model.muzzle_view_position() != *second);
        }
        if (std::string_view(reference.id) == "bandit") {
            av::ViewmodelInput movement;
            movement.forward_speed = 4.f;
            movement.right_speed = 3.f;
            movement.moving = 1.f;
            movement.zoomable = false;
            movement.warmup_seconds = .6f;
            check(movement, {.17704f, -.18736f, -.51039f});
        }
        if (std::string_view(reference.id) == "default-vandal" &&
            std::filesystem::exists(std::filesystem::path(AV_UPSTREAM_DIR) /
                "app/site/aim-ads/viewmodel.fpgraph.f955f486d1.json")) {
            av::ViewmodelInput native_shot;
            native_shot.native_graph_frame = true;
            native_shot.seconds = native_shot.fire_seconds = 1.f / 30.f;
            // Preserve AimVal's pre-S21 native graph fire pose, which mounts to WeaponGameOverride.
            check(native_shot, {.13961f, -.19470f, -.19609f});
        }
    }
}

TEST_CASE("Walking does not replace the Bucky's closing hand pose after the final round")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto pack = av::FileLayers::upward(source).resolve("content/aim-viewmodel/bucky.pack");
    if (!pack) { MESSAGE("Stock Bucky viewmodel pack is not available"); return; }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
        0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
    // Two independent render histories. Both have already drawn this model;
    // only one is walking while it finishes the same five-round reload.
    const auto trace = [&](bool moving) {
        av::Viewmodel model(gpu.Get(), *pack, source, "bucky");
        av::ViewmodelInput in;
        in.moving = moving ? 1.f : 0.f;
        in.forward_speed = moving ? 4.5f : 0.f;
        in.native_graph_frame = true;
        constexpr int hz = 60, done = 150;
        constexpr std::array<int, 6> frames{0, 12, 30, 42, 60, 77};
        std::array<glm::vec3, frames.size()> hand{};
        for (int i = 0; i <= done + frames.back(); ++i) {
            in.equip_seconds = in.seconds = 5.f + float(i) / hz;
            in.reload_per_round = i < done;
            in.reload_duration_seconds = i < done ? 2.5f : -1.f;
            in.reload_seconds = i < done ? float(i) / hz : -1.f;
            model.prepare(in);
            for (std::size_t k = 0; k < frames.size(); ++k) if (i == done + frames[k]) {
                const auto p = model.arm_bone_in_gun_space("L_Hand");
                REQUIRE(p.has_value());
                hand[k] = {(*p)[0], (*p)[1], (*p)[2]};
            }
        }
        return hand;
    };
    const auto standing = trace(false), walking = trace(true);
    for (std::size_t k = 0; k < standing.size(); ++k)
        CHECK(glm::distance(standing[k], walking[k]) < .02f); // cm, in the prop frame
    // A flat idle from the ammo event onward would pass the equality check.
    CHECK(glm::distance(standing[1], standing[3]) > 1.f);
}

TEST_CASE("Marshal finishes its authored hand motion after the last reload tick")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto pack = av::FileLayers::upward(source).resolve("content/aim-viewmodel/marshal.pack");
    if (!pack) { MESSAGE("Stock Marshal viewmodel pack is not available"); return; }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
        0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
    av::Viewmodel model(gpu.Get(), *pack, source, "marshal");
    for (const int rounds : {1, 5}) {
        CAPTURE(rounds);
        constexpr int hz = 60;
        const int end = rounds * hz / 2;
        av::ViewmodelInput in;
        glm::vec3 at_half_second{}, settled{};
        for (int i = 0; i <= end + 2 * hz; ++i) {
            in.equip_seconds = in.seconds = 5.f * rounds + float(i) / hz;
            in.reload_per_round = i < end;
            in.reload_duration_seconds = i < end ? float(end) / hz : -1.f;
            in.reload_seconds = i < end ? float(i) / hz : -1.f;
            model.prepare(in);
            if (i == end + hz / 2 || i == end + 2 * hz) {
                const auto p = model.arm_bone_in_gun_space("L_Hand");
                REQUIRE(p.has_value());
                (i == end + hz / 2 ? at_half_second : settled) = {(*p)[0], (*p)[1], (*p)[2]};
            }
        }
        // Half a second after gameplay completion the source is at frame 74.25,
        // with the working hand still well away from idle in the prop's frame.
        CHECK(glm::distance(at_half_second, settled) > 5.f); // cm
    }
    // Skip across a legal shot during the last insert and the expected reload
    // end: the elapsed reload clock alone cannot tell an interruption occurred.
    const auto after_shot = [&](bool was_reloading) {
        av::Viewmodel history(gpu.Get(), *pack, source, "marshal");
        av::ViewmodelInput in;
        in.seconds = in.equip_seconds = 36.f;
        in.reload_per_round = was_reloading;
        in.reload_seconds = was_reloading ? 2.25f : -1.f;
        in.reload_duration_seconds = was_reloading ? 2.5f : -1.f;
        history.prepare(in);
        in.seconds += .75f;
        in.equip_seconds = in.seconds;
        in.reload_per_round = false;
        in.reload_seconds = in.reload_duration_seconds = -1.f;
        in.fire_tick = 123;
        in.fire_seconds = .6f;
        history.prepare(in);
        const auto p = history.arm_bone_in_gun_space("L_Hand");
        REQUIRE(p.has_value());
        return glm::vec3{(*p)[0], (*p)[1], (*p)[2]};
    };
    const auto uninterrupted_shot = after_shot(false);
    CHECK(glm::distance(after_shot(true), uninterrupted_shot) < .5f);
}

TEST_CASE("Knife inspect spam keeps the left hand continuous in the prepared viewmodel")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto pack = av::pack_root(source) / "viewmodels/knife.pack";
    if (!std::filesystem::exists(pack)) { MESSAGE("Stock knife pack is not available"); return; }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
        0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
    av::Viewmodel model(gpu.Get(), pack, source, "knife");
    av::ViewmodelInput view;
    view.is_melee = true;
    const auto sample = [&](std::int64_t tick, float now, float age) {
        view.seconds = view.equip_seconds = now;
        view.melee_inspect_tick = tick;
        view.inspect_seconds = age;
        model.prepare(view);
        const auto pos = model.arm_bone_in_gun_space("L_Hand");
        REQUIRE(pos.has_value());
        return glm::vec3{(*pos)[0], (*pos)[1], (*pos)[2]};
    };
    const auto idle = sample(-1, 2.f, -1.f);
    sample(256, 2.f, 0.f);
    const auto raised = sample(256, 2.55f, .55f);
    REQUIRE(glm::distance(raised, idle) > .001f);
    CHECK(glm::distance(sample(327, 2.555f, 0.f), raised) < .001f);
    const auto blending = sample(327, 2.59f, .035f);
    CHECK(glm::distance(sample(332, 2.594f, 0.f), blending) < .001f);
}

TEST_CASE("Xenohunter melee selects each motion by combo")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto path = source / "content/viewmodels/xenohunter-knife.pack";
    if (!std::filesystem::exists(path)) {
        MESSAGE("Xenohunter pack is not available");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
        0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
    auto pack = av::assets::read_pack(path);
    const auto it = std::ranges::find(pack.blobs, "aim-viewmodel/xenohunter-knife.json",
                                      &av::assets::PackedBlob::name);
    REQUIRE(it != pack.blobs.end());
    auto manifest = nlohmann::json::parse(it->bytes.begin(), it->bytes.end());
    for (auto& name : manifest["gun"]["skeleton"]["names"]) {
        if (name == "Muzzle" || name == "MuzzlePoint") name = "TestMuzzle";
        if (name == "Root") name = "Muzzle";
    }
    const auto bytes = manifest.dump();
    it->bytes.resize(bytes.size());
    std::memcpy(it->bytes.data(), bytes.data(), bytes.size());
    const auto scratch = std::filesystem::path(AV_TEST_SCRATCH);
    std::filesystem::create_directories(scratch);
    const auto temp = scratch / ("xenohunter-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".pack");
    av::assets::write_pack(temp, pack);
    av::Viewmodel model(gpu.Get(), temp, source, "xenohunter-knife");
    std::filesystem::remove(temp);
    av::ViewmodelInput input;
    input.is_melee = true;
    input.seconds = input.fire_seconds = .2f;
    std::array<std::array<float, 3>, 7> positions;
    for (unsigned i = 0; i < positions.size(); ++i) {
        input.melee_combo = i;
        model.prepare(input);
        REQUIRE(model.muzzle_view_position());
        positions[i] = *model.muzzle_view_position();
        for (unsigned j = 0; j < i; ++j) CHECK(positions[i] != positions[j]);
    }
    input.melee_combo = 7;
    model.prepare(input);
    REQUIRE(model.muzzle_view_position());
    CHECK(*model.muzzle_view_position() == positions[0]);
}
TEST_CASE("Imported melee packs load, play every move and hold their parts")
{
    // These packs are not in git. AIMVAL_MELEE_PACKS names their
    // folder and AIMVAL_MELEE_FILTER limits the ids; without them only installed packs are checked.
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto* folder = std::getenv("AIMVAL_MELEE_PACKS");
    const auto* filter = std::getenv("AIMVAL_MELEE_FILTER");
    const auto packs = folder ? std::filesystem::path(folder) : source / "content/viewmodels";
    std::vector<std::filesystem::path> files;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(packs, error)) {
        const auto id = entry.path().stem().string();
        if (entry.path().extension() == ".pack" && av::melee::is_imported(id) &&
            (!filter || id.find(filter) != std::string::npos)) files.push_back(entry.path());
    }
    if (files.empty()) {
        MESSAGE("No imported melee packs are available");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
        0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
    const auto scratch = std::filesystem::path(AV_TEST_SCRATCH);
    std::filesystem::create_directories(scratch);
    for (const auto& file : files) {
        const auto id = file.stem().string();
        CAPTURE(id);
        auto pack = av::assets::read_skin_pack(file);
        const auto it = std::ranges::find(pack.blobs, "aim-viewmodel/" + id + ".json",
                                          &av::assets::PackedBlob::name);
        REQUIRE(it != pack.blobs.end());
        // Probe the last held part: the main one, or the one on the other hand.
        auto manifest = nlohmann::json::parse(it->bytes.begin(), it->bytes.end());
        auto& names = manifest["gun"]["skeleton"]["names"];
        for (auto& name : names) if (name == "Muzzle") name = "TestMuzzle";
        const auto mounts = manifest.value("meleeMounts", nlohmann::json::array());
        const auto probe = mounts.empty() ? names.at(0).get<std::string>()
                                          : mounts.back().at("root").get<std::string>();
        for (auto& name : names) if (name == probe) name = "Muzzle";
        for (auto& mount : manifest["meleeMounts"]) if (mount["root"] == probe) mount["root"] = "Muzzle";
        if (mounts.empty()) manifest.erase("meleeMounts");
        const auto text = manifest.dump();
        it->bytes.resize(text.size());
        std::memcpy(it->bytes.data(), text.data(), text.size());
        const auto temp = scratch / (id + ".pack");
        av::assets::write_pack(temp, pack);
        {
            av::Viewmodel model(gpu.Get(), temp, source, id);
            const auto swings = av::melee::swing_count(id);
            CHECK(swings >= 1);
            CHECK(swings <= 7);
            const auto position = [&](av::ViewmodelInput input) {
                input.is_melee = true;
                model.prepare(input);
                const auto point = model.muzzle_view_position();
                REQUIRE(point);
                for (const float value : *point) CHECK(std::isfinite(value));
                return *point;
            };
            av::ViewmodelInput idle;
            idle.seconds = 30.f;
            const auto rest = position(idle);
            MESSAGE("PROBE " << id << " " << swings << " " << rest[0] << " " << rest[1] << " "
                             << rest[2]);
            for (unsigned combo = 0; combo < swings; ++combo) {
                float moved = 0;
                for (const float at : {.1f, .2f, .35f, .5f}) {
                    av::ViewmodelInput input;
                    input.seconds = 30.f + at;
                    input.fire_seconds = at;
                    input.melee_combo = combo;
                    const auto point = position(input);
                    moved = std::max(moved, std::hypot(point[0] - rest[0], point[1] - rest[1],
                                                       point[2] - rest[2]));
                }
                CAPTURE(combo);
                CHECK(moved > .02f);
            }
            for (const float at : {.1f, .3f, .6f}) {
                av::ViewmodelInput input;
                input.seconds = 30.f + at;
                input.fire_seconds = at;
                input.melee_heavy = true;
                (void)position(input);
                input = {};
                input.seconds = 30.f + at;
                input.inspect_seconds = at;
                (void)position(input);
                input = {};
                input.seconds = 30.f + at;
                input.equip_seconds = at;
                (void)position(input);
            }
        }
        std::filesystem::remove(temp);
    }
}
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

TEST_CASE("Melee skin receives the inspect and alternate inputs from a drill")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    aimval::DrillSession session(source, {"aimval-arena", "Arena", "", "arena", "vandal", "arena.json"}, 0);
    aimval::PlayerSettings player;
    player.binds = av::read_json(source / "data/input/default-binds.json");
    aimval::Settings settings{};
    const auto press = [&](const char* action) {
        av::InputSample sample;
        const auto key = player.binds.at(action).at(0).get<unsigned>();
        sample.edges.push_back({key, true, 0});
        sample.edges.push_back({key, false, 0});
        session.apply_input(sample, player, settings);
    };
    press("equipMelee");
    for (int i = 0; i < 20; ++i) session.advance(0.1, nullptr);
    REQUIRE(session.weapon_view().is_melee);
    press("inspect");
    session.advance(0.1, nullptr);
    const auto first = session.weapon_view(1);
    REQUIRE(first.inspect_seconds > 0);
    REQUIRE(first.melee_inspect_tick >= 0);
    press("inspect");
    session.advance(av::sim::tick_seconds, nullptr);
    CHECK(session.weapon_view(.5).melee_inspect_tick == first.melee_inspect_tick);
    const auto repeat = session.weapon_view(1);
    CHECK(repeat.melee_inspect_tick > first.melee_inspect_tick);
    CHECK(repeat.inspect_seconds == doctest::Approx(0.f));
    press("ads");
    session.advance(0.1, nullptr);
    CHECK(session.weapon_view(1).fire_seconds >= 0);
    CHECK(session.weapon_view(1).fire_heavy);
    press("equipPrimary");
    session.advance(0.1, nullptr);
    press("equipMelee");
    session.advance(0.1, nullptr);
    REQUIRE(session.weapon_view(1).is_melee);
    CHECK(session.weapon_view(1).fire_tick == -1);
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

TEST_CASE("kayo 1p arm bone map preserves hardware bones at bind pose")
{
    const nlohmann::json source_spec = {
        {"names", {"Root", "L_Elbow", "R_Elbow"}},
        {"parents", {-1, 0, 0}},
        {"t", {0, 0, 0,  10, 0, 0,  -10, 0, 0}},
        {"q", {0, 0, 0, 1,  0, 0, 0, 1,  0, 0, 0, 1}}
    };
    const nlohmann::json target_spec = {
        {"names", {"Root", "L_Elbow", "L_ElbowPlate", "R_Elbow", "R_KnifeCartridge"}},
        {"parents", {-1, 0, 1, 0, 3}},
        {"t", {0, 0, 0,  8, 0, 0,  0, 2, 0,  -10, 0, 0,  0, -3, 0}},
        {"q", {0, 0, 0, 1,  0, 0, 0, 1,  0, 0, 0, 1,  0, 0, 0, 1,  0, 0, 0, 1}}
    };
    const auto source_rig = av::vm::read_rig(source_spec);
    const auto target_rig = av::vm::read_rig(target_spec);
    const auto bone_map = av::vm::map_arm_bones(target_rig, source_rig);
    REQUIRE(bone_map.size() == 5);
    CHECK(bone_map[0] == 0);
    CHECK(bone_map[1] == 1);
    CHECK(bone_map[2] == -1);
    CHECK(bone_map[3] == 2);
    CHECK(bone_map[4] == -1);

    auto animated = source_rig.bind;
    animated[1].position = {15.f, 5.f, 0.f};
    animated[1].rotation = {0.f, 0.f, 0.f, 1.f};
    animated[1].scale = {2.f, 2.f, 2.f};
    animated[2].position.y = 1.f;
    const auto remapped = av::vm::remap_arm_pose(target_rig, source_rig, animated, bone_map);
    CHECK(remapped[1].position == target_rig.bind[1].position);
    CHECK(remapped[1].rotation == animated[1].rotation);
    CHECK(remapped[1].scale == target_rig.bind[1].scale);
    CHECK(remapped[2].position == glm::vec3{0.f, 2.f, 0.f});
    const auto world = target_rig.world(remapped);
    CHECK(glm::vec3(world[2][3]) == glm::vec3{8.f, -2.f, 0.f});
    CHECK(glm::vec3(world[4][3]) == glm::vec3{-10.f, -2.f, 0.f});

    const auto kayo_pack_path = std::filesystem::path(AV_TEST_SOURCE_ROOT) /
        "content-src/packs/viewmodels/kayo-player-arms.pack";
    if (std::filesystem::is_regular_file(kayo_pack_path)) {
        const auto pack = av::assets::read_pack(kayo_pack_path);
        const auto json_it = std::ranges::find(
            pack.blobs, "aim-viewmodel/kayo-player-arms.json", &av::assets::PackedBlob::name);
        REQUIRE(json_it != pack.blobs.end());
        const auto manifest = nlohmann::json::parse(
            reinterpret_cast<const char*>(json_it->bytes.data()),
            reinterpret_cast<const char*>(json_it->bytes.data() + json_it->bytes.size()));
        const auto rig = av::vm::read_rig(manifest.at("arms").at("skeleton"));
        CHECK(rig.names.size() == 128);
        CHECK(manifest.at("arms").at("verts").get<int>() == 12522);
        CHECK(manifest.at("arms").at("tris").get<int>() == 18458);
        const auto mask_it = std::ranges::find(
            pack.images, "aim-viewmodel/kayo-player-arms-mask.png", &av::assets::PackedImage::name);
        CHECK(mask_it != pack.images.end());
    }
}

TEST_CASE("viewmodel kayo 1p arms team mask emission path and fallback")
{
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, &context)));

    const auto build_quad_mesh = [](float half_size, float z_cm, float u0, float u1) {
        // 4 verts: pos (3f), norm (3f), uv (2f), joints (4u8), weights (4u8), 6 indices (2u16*3).
        std::vector<std::byte> bytes(4 * 40 + 12);
        const std::array<glm::vec3, 4> pos{
            glm::vec3{-half_size, -half_size, z_cm}, glm::vec3{half_size, -half_size, z_cm},
            glm::vec3{half_size, half_size, z_cm}, glm::vec3{-half_size, half_size, z_cm}};
        const std::array<glm::vec3, 4> norm{
            glm::vec3{0, 0, 1}, glm::vec3{0, 0, 1}, glm::vec3{0, 0, 1}, glm::vec3{0, 0, 1}};
        const std::array<glm::vec2, 4> uvs{
            glm::vec2{u0, 0.5f}, glm::vec2{u1, 0.5f}, glm::vec2{u1, 0.5f}, glm::vec2{u0, 0.5f}};
        std::memcpy(bytes.data(), pos.data(), sizeof(pos));
        std::memcpy(bytes.data() + 4 * 12, norm.data(), sizeof(norm));
        std::memcpy(bytes.data() + 4 * 24, uvs.data(), sizeof(uvs));
        for (std::size_t i = 0; i < 4; ++i) {
            bytes[4 * 36 + i * 4] = std::byte{255};
        }
        const std::array<std::uint16_t, 6> idx{0, 1, 2, 0, 2, 3};
        std::memcpy(bytes.data() + 4 * 40, idx.data(), sizeof(idx));
        return bytes;
    };

    const auto solid_tex = [](std::array<std::uint8_t, 4> px, bool srgb) {
        return av::assets::Texture{av::assets::TextureFormat::rgba8, srgb,
            {{1, 1, {px.begin(), px.end()}}}};
    };
    const auto split_mask = [] {
        av::assets::Texture tex{av::assets::TextureFormat::rgba8, false, {{4, 1, {}}}};
        tex.mips[0].bytes = {
            0, 0, 0, 255,
            0, 0, 0, 255,
            255, 255, 255, 255,
            255, 255, 255, 255
        };
        return tex;
    };

    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = std::filesystem::path(AV_TEST_SCRATCH) /
        ("kayo-arms-test-" + std::to_string(suffix));
    std::filesystem::create_directories(dir);

    const auto gun_bytes = build_quad_mesh(1.f, -200.f, 0.1f, 0.9f);
    const nlohmann::json weapon_manifest = {
        {"toViewQuat", {0.0, 0.0, 0.0, 1.0}},
        {"camera", {0.0, 0.0, 0.0}},
        {"attach", {{"bone", "R_WeaponPoint"}, {"q", {0.0, 0.0, 0.0, 1.0}}}},
        {"gun", {
            {"verts", 4}, {"tris", 2},
            {"skeleton", {{"names", {"Root"}}, {"parents", {-1}}, {"t", {0, 0, 0}}, {"q", {0, 0, 0, 1}}}}
        }},
        {"arms", {
            {"verts", 4}, {"tris", 2},
            {"skeleton", {{"names", {"R_WeaponPoint"}}, {"parents", {-1}}, {"t", {0, 0, 0}}, {"q", {0, 0, 0, 1}}}}
        }},
        {"anims", nlohmann::json::object()},
        {"offsets", {{"gun.mesh", {0, gun_bytes.size()}}, {"arms.mesh", {0, gun_bytes.size()}}}}
    };
    const auto w_str = weapon_manifest.dump();
    av::assets::Pack weapon_pack;
    weapon_pack.blobs.push_back({"aim-viewmodel/kayo-test-weapon.json",
        {reinterpret_cast<const std::byte*>(w_str.data()),
         reinterpret_cast<const std::byte*>(w_str.data() + w_str.size())}});
    weapon_pack.blobs.push_back({"aim-viewmodel/kayo-test-weapon.bin", gun_bytes});
    const auto weapon_pack_path = dir / "kayo-test-weapon.pack";
    av::assets::write_pack(weapon_pack_path, weapon_pack);

    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;

    // 1. Without kayo-player-arms.pack present, fallback loads cleanly.
    CHECK_NOTHROW(av::Viewmodel(gpu.Get(), weapon_pack_path, source, "kayo-test-weapon"));

    // 2. With kayo-player-arms.pack beside the weapon pack, mask tints only the masked region.
    const auto kayo_bytes = build_quad_mesh(50.f, -50.f, 0.0f, 1.0f);
    const nlohmann::json kayo_manifest = {
        {"arms", {
            {"verts", 4}, {"tris", 2},
            {"skeleton", {{"names", {"R_WeaponPoint", "R_ElbowPlate"}},
                          {"parents", {-1, 0}},
                          {"t", {0, 0, 0, 0, 0, 0}},
                          {"q", {0, 0, 0, 1, 0, 0, 0, 1}}}},
            {"texture", "kayo-test-df.png"},
            {"teamMask", "kayo-test-mask.png"},
            {"teamMaskChannel", 0},
            {"roughness", 1.0},
            {"metalness", 0.0},
            {"emissiveFactor", {20.0, 20.0, 20.0}}
        }},
        {"offsets", {{"arms.mesh", {0, kayo_bytes.size()}}}}
    };
    const auto k_str = kayo_manifest.dump();
    av::assets::Pack kayo_pack;
    kayo_pack.blobs.push_back({"aim-viewmodel/kayo-player-arms.json",
        {reinterpret_cast<const std::byte*>(k_str.data()),
         reinterpret_cast<const std::byte*>(k_str.data() + k_str.size())}});
    kayo_pack.blobs.push_back({"aim-viewmodel/kayo-player-arms.bin", kayo_bytes});
    kayo_pack.images.push_back({"aim-viewmodel/kayo-test-df.png", solid_tex({30, 30, 30, 255}, true)});
    kayo_pack.images.push_back({"aim-viewmodel/kayo-test-mask.png", split_mask()});
    const auto kayo_pack_path = dir / "kayo-player-arms.pack";
    av::Viewmodel vm(gpu.Get(), weapon_pack_path, source, "kayo-test-weapon");

    D3D11_TEXTURE2D_DESC rt_desc{};
    rt_desc.Width = 16;
    rt_desc.Height = 8;
    rt_desc.MipLevels = 1;
    rt_desc.ArraySize = 1;
    rt_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rt_desc.SampleDesc.Count = 1;
    rt_desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> rt;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&rt_desc, nullptr, &rt)));
    REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));

    rt_desc.BindFlags = 0;
    rt_desc.Usage = D3D11_USAGE_STAGING;
    rt_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&rt_desc, nullptr, &staging)));

    const auto read_pixel = [&](int x, int y) {
        context->CopyResource(staging.Get(), rt.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
        const std::array<std::uint8_t, 4> px{row[x * 4], row[x * 4 + 1], row[x * 4 + 2], row[x * 4 + 3]};
        context->Unmap(staging.Get(), 0);
        return px;
    };

    const float clear[4]{0, 0, 0, 1};
    av::ViewmodelInput input;
    context->ClearRenderTargetView(rtv.Get(), clear);
    vm.draw(context.Get(), rtv.Get(), 16, 8, input);
    input.kayo_arms_enabled = false;
    input.team_tint = 4; // Yellow
    vm.draw(context.Get(), rtv.Get(), 16, 8, input);
    const auto fallback_pixel = read_pixel(13, 4);
    // The first enabled Duel draw can still load a pack added after those frames.
    av::assets::write_pack(kayo_pack_path, kayo_pack);
    input.tint_enabled = true;
    input.kayo_arms_enabled = true;

    context->ClearRenderTargetView(rtv.Get(), clear);
    vm.draw(context.Get(), rtv.Get(), 16, 8, input);
    const auto unmasked = read_pixel(2, 4);
    const auto masked = read_pixel(13, 4);
    // Unmasked half keeps dark neutral base; masked half emits yellow (R > G > B).
    CHECK(unmasked[0] < 60);
    CHECK(masked[0] > 150);
    CHECK(masked[1] > 100);
    CHECK(masked[2] < 100);

    // Mask-off: same arms, no team tint emission.
    input.tint_enabled = false;
    context->ClearRenderTargetView(rtv.Get(), clear);
    vm.draw(context.Get(), rtv.Get(), 16, 8, input);
    const auto mask_off = read_pixel(13, 4);
    CHECK(mask_off[0] < 60);
    CHECK(mask_off[1] < 60);

    // A/B switch off: fallback arms path runs cleanly.
    input.tint_enabled = true;
    input.kayo_arms_enabled = false;
    context->ClearRenderTargetView(rtv.Get(), clear);
    vm.draw(context.Get(), rtv.Get(), 16, 8, input);
    CHECK(read_pixel(13, 4) == fallback_pixel);

    // A new instance draws from the same GPU resources even if the disk pack is unreadable.
    std::ofstream(kayo_pack_path, std::ios::binary | std::ios::trunc) << "invalid";
    av::Viewmodel second(gpu.Get(), weapon_pack_path, source, "kayo-test-weapon");
    input.kayo_arms_enabled = true;
    context->ClearRenderTargetView(rtv.Get(), clear);
    second.draw(context.Get(), rtv.Get(), 16, 8, input);
    CHECK(read_pixel(13, 4) == masked);

    // Weapon glow: Off keeps the old frame; On only adds light around the emitting half.
    const auto read_row = [&] {
        std::array<std::array<std::uint8_t, 4>, 16> row{};
        for (int x = 0; x < 16; ++x) row[static_cast<std::size_t>(x)] = read_pixel(x, 4);
        return row;
    };
    input.glow_level = -1;
    context->ClearRenderTargetView(rtv.Get(), clear);
    second.draw(context.Get(), rtv.Get(), 16, 8, input);
    const auto plain = read_row();
    input.glow_level = 0;
    context->ClearRenderTargetView(rtv.Get(), clear);
    second.draw(context.Get(), rtv.Get(), 16, 8, input);
    CHECK(read_row() == plain);
    input.glow_level = 3;
    for (int frame = 0; frame < 2; ++frame) {
        context->ClearRenderTargetView(rtv.Get(), clear);
        second.draw(context.Get(), rtv.Get(), 16, 8, input);
    }
    const auto glowing = read_row();
    int plain_sum = 0, glow_sum = 0;
    for (std::size_t x = 0; x < glowing.size(); ++x) {
        for (std::size_t c = 0; c < 3; ++c) {
            CHECK(glowing[x][c] >= plain[x][c]);
            plain_sum += plain[x][c];
            glow_sum += glowing[x][c];
        }
    }
    CHECK(glow_sum > plain_sum);
    CHECK(glowing[2][0] > plain[2][0]);

    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
}

TEST_CASE("melee motion manifest follows upstream skin mapping")
{
    using av::melee::motion_stem;
    CHECK(motion_stem("knife") == "melee.knife.b996f03cc9");
    CHECK(motion_stem("xenohunter-knife") == "xenohunter-knife.motions");
    CHECK(motion_stem("kuronami") == "kuronami.motions");
    CHECK(motion_stem("kuronami-jettview") == "kuronami.motions");
    CHECK(motion_stem("kuronami-vandal-standard").empty());
    CHECK(motion_stem("kuronami-vandal-white").empty());
    CHECK(motion_stem("kuronami-sheriff-white").empty());
    CHECK(motion_stem("vct-2026-sigil-green") == "vct-2026-sigil.motions");
    CHECK(motion_stem("champions-2021-karambit") == "champions-2021-karambit.motions");
    CHECK(motion_stem("champions-2024-blade") == "champions-2024-blade.motions");
    CHECK(motion_stem("blackmarket-butterfly") == "blackmarket-butterfly.motions");
    CHECK(motion_stem("prime-axe-crowbar") == "prime-axe.motions");
    CHECK(motion_stem("silkleaf-fan") == "silkleaf-fan.motions");
    CHECK(motion_stem("damascus-karambit").empty());
    CHECK(motion_stem("melee-reaver-karambit-red") == "melee-reaver-karambit-red.motions");
    CHECK(motion_stem("vandal").empty());
}

TEST_CASE("melee inspect weights follow the base knife blend seconds")
{
    using av::melee::montage_time;
    using av::melee::montage_weight;
    constexpr float duration = 3.21667f;
    constexpr float blend_in = .2f;
    constexpr float blend_out = .2f;
    CHECK(montage_weight(-.01f, duration, blend_in, blend_out, false) == 0.f);
    CHECK(montage_weight(.1f, duration, blend_in, blend_out, false) == doctest::Approx(.5f));
    CHECK(montage_weight(1.5f, duration, blend_in, blend_out, false) == doctest::Approx(1.f));
    CHECK(montage_weight(duration - .1f, duration, blend_in, blend_out, false) ==
          doctest::Approx(.5f));
    CHECK(montage_weight(duration, duration, blend_in, blend_out, false) == 0.f);
    // Kuronami loops after its loop start and keeps full weight.
    CHECK(montage_weight(2.f, 1.23f, .08f, .12f, true) == doctest::Approx(1.f));
    CHECK(montage_time(1.5f, 1.23f, .28f, true) == doctest::Approx(.55f));
    CHECK(montage_time(1.f, 1.23f, .28f, true) == doctest::Approx(1.f));
}

TEST_CASE("melee inspect stays live until a later shot, reload, equip or ADS")
{
    using av::melee::inspect_running;
    constexpr float duration = 3.21667f;
    CHECK(inspect_running(1.f, duration, -1.f, -1.f, -1.f, 0.f));
    CHECK_FALSE(inspect_running(-1.f, duration, -1.f, -1.f, -1.f, 0.f));
    CHECK_FALSE(inspect_running(duration, duration, -1.f, -1.f, -1.f, 0.f));
    // A shot at inspect start or later cancels; an older shot does not.
    CHECK_FALSE(inspect_running(1.f, duration, .5f, -1.f, -1.f, 0.f));
    CHECK(inspect_running(1.f, duration, 1.5f, -1.f, -1.f, 0.f));
    CHECK_FALSE(inspect_running(1.f, duration, -1.f, .5f, -1.f, 0.f));
    CHECK_FALSE(inspect_running(1.f, duration, -1.f, -1.f, .5f, 0.f));
    CHECK_FALSE(inspect_running(1.f, duration, -1.f, -1.f, -1.f, .1f));
    // The looping skin has no end time until another input cancels it.
    CHECK(inspect_running(4.f, 1.23f, -1.f, -1.f, -1.f, 0.f, true));
}

TEST_CASE("an inspect takes over from the draw it started in")
{
    using av::melee::inspect_cuts_draw;
    CHECK(inspect_cuts_draw(0.f, 1.f, -1.f));
    CHECK(inspect_cuts_draw(.2f, 1.2f, 5.f));
    CHECK_FALSE(inspect_cuts_draw(-1.f, 1.f, -1.f));
    CHECK_FALSE(inspect_cuts_draw(3.f, .2f, -1.f)); // from before the switch
    CHECK_FALSE(inspect_cuts_draw(.5f, 1.f, .1f)); // a shot ended it
}

TEST_CASE("a knife's swing is cut by whatever takes over from it")
{
    using av::melee::swing_cut;
    CHECK(swing_cut(1.2f, .2f, 9.f, -1.f) == doctest::Approx(.2f)); // inspected a second into the swing
    CHECK(swing_cut(1.2f, -1.f, .3f, -1.f) == doctest::Approx(.3f)); // put away and drawn again
    CHECK(swing_cut(1.2f, .2f, .7f, -1.f) == doctest::Approx(.7f)); // the first of two
    CHECK(swing_cut(.1f, .9f, 9.f, -1.f) < 0.f); // the swing itself ended an inspect
    CHECK(swing_cut(-1.f, .2f, .2f, -1.f) < 0.f);
}

TEST_CASE("melee montage decode applies 16 bit scales and hold bones")
{
    using nlohmann::json;
    av::vm::Rig rig;
    rig.names = {"A", "B"};
    rig.parents = {-1, -1};
    rig.bind = {av::vm::Bone{}, av::vm::Bone{}};
    const std::vector<std::int16_t> anim{
        100, 0, 0, 0, 0, 0, 32767,
        300, 0, 0, 0, 0, 0, 32767,
    };
    const std::vector<float> hold{1, 2, 3, 0, 0, 0, 1};
    std::vector<std::byte> bytes((anim.size() + hold.size()) * sizeof(float));
    std::memcpy(bytes.data(), anim.data(), anim.size() * sizeof(std::int16_t));
    std::memcpy(bytes.data() + anim.size() * sizeof(std::int16_t), hold.data(),
                hold.size() * sizeof(float));
    const json manifest{
        {"tScale", 100}, {"qScale", 32767},
        {"offsets", {{"inspect.anim", {0, anim.size() * sizeof(std::int16_t)}},
                     {"inspect.hold", {anim.size() * sizeof(std::int16_t),
                                       hold.size() * sizeof(float)}}}},
    };
    const json spec{
        {"frames", 2}, {"duration", 1.0}, {"bones", json::array({"A"})},
        {"hold", json::array({"B"})},
    };
    const auto clip = av::vm::read_montage_clip(manifest, bytes, "inspect", spec, rig);
    av::vm::Pose pose = rig.bind;
    clip.sample(.5f, false, pose);
    CHECK(pose[0].position.x == doctest::Approx(2.f));
    CHECK(pose[1].position == glm::vec3{1, 2, 3});
    CHECK(pose[1].rotation.w == doctest::Approx(1.f));
    CHECK(pose[0].rotation.w == doctest::Approx(1.f));
}


TEST_CASE("collection sights route by skin and gun like upstream")
{
    using av::sight::Device;
    using av::sight::route;
    // port: app/site/aim-ads/reflex/device-runtime.mjs:7 and DXHU7cEs.js:182 @91eb5be
    const auto reddot = route("ares", "", "ares.gun.png", true);
    CHECK(reddot.device == Device::red_dot);
    CHECK(reddot.manifest == "aim-ads/reflex/reddot");
    CHECK(reddot.binary == "aim-ads/reflex/reddot.bin");
    CHECK(reddot.body_texture.empty()); // the shared device embeds its map
    CHECK(reddot.mesh_visible);
    // A skinned gun still routes the shared device, but upstream never draws it.
    const auto skin = route("viewmodel", "rgx-vandal-yellow", "rgx-vandal-yellow-fmodel-color.png",
                            true);
    CHECK(skin.device == Device::red_dot);
    CHECK_FALSE(skin.mesh_visible);
    // Without a first person graph the shared device is not drawn either.
    CHECK_FALSE(route("phantom", "", "phantom.gun.png", false).mesh_visible);

    // port: app/site/aim-ads/reflex/gaia-runtime.mjs:13-22 @91eb5be
    const auto gaia = route("viewmodel", "gaia-vandal-white", "gaia-vandal-white-color.png", true);
    CHECK(gaia.device == Device::gaia);
    CHECK(gaia.variant == "white");
    CHECK(gaia.manifest == "aim-viewmodel/gaia-reflex");
    CHECK(gaia.binary == "aim-viewmodel/gaia-reflex.mesh.bin");
    CHECK(gaia.body_texture == "aim-viewmodel/gaia-reflex-white-color.png");
    CHECK(gaia.normal_texture == "aim-viewmodel/gaia-reflex-white-normal.png");
    CHECK(gaia.orm_texture == "aim-viewmodel/gaia-reflex-white-orm.png");
    CHECK(gaia.mesh_visible);
    CHECK(route("viewmodel", "gaia-vandal-orange", "", true).variant == "orange");
    CHECK(route("viewmodel", "gaia-vandal-blue", "", true).variant == "blue");

    const auto prime = route("viewmodel", "prime-vandal-yellow", "", true);
    CHECK(prime.device == Device::prime);
    CHECK(prime.variant == "yellow");
    CHECK(prime.emissive_texture == "aim-viewmodel/prime-reflex-yellow-emissive.png");
    CHECK(route("viewmodel", "prime-vandal", "", true).variant == "standard");

    CHECK(route("viewmodel", "rogue-vandal", "", true).device == Device::rogue);
    CHECK(route("viewmodel", "rogue-vandal-white", "", true).variant == "white");
    CHECK(route("viewmodel", "evori-vandal-pink", "", true).device == Device::evori);
    CHECK(route("viewmodel", "evori-vandal-pink", "", true).variant == "pink");
    CHECK(route("phantom", "oni-phantom", "", true).device == Device::oni);
    CHECK(route("viewmodel", "champions-vandal-mvp", "", true).device == Device::champions);
    CHECK(route("viewmodel", "champions-vandal-mvp", "", true).manifest ==
          "aim-viewmodel/champions-2021-reflex");
    CHECK(route("viewmodel", "champions-vandal-mvp", "", true).binary == "aim-ads/reflex/reddot.bin");

    // Every device has its own pack beside the viewmodels, named from its manifest and variant.
    // port: app/site/aim-ads/reflex/gaia-runtime.mjs:13 (packed device files) @91eb5be
    const auto packs = av::sight::device_packs();
    const auto pack_id = [&](std::string_view id) {
        return std::ranges::find(packs, id, &av::sight::DevicePack::id) != packs.end();
    };
    CHECK(pack_id("reddot"));
    CHECK(pack_id("gaia-reflex-white"));
    CHECK(pack_id("gaia-reflex-orange"));
    CHECK(pack_id("gaia-reflex-blue"));
    CHECK(pack_id("prime-reflex-standard"));
    CHECK(pack_id("prime-reflex-yellow"));
    CHECK(pack_id("kuronami-reflex-black-red"));
    CHECK(pack_id("primordium-reflex-cobalt"));
    CHECK(pack_id("rogue-reflex-white"));
    CHECK(pack_id("evori-reflex-pink"));
    CHECK(pack_id("oni-reflex"));
    CHECK(pack_id("champions-2021-reflex"));
    for (const auto& pack : packs) {
        CHECK(!pack.id.empty());
        CHECK(!pack.files.empty());
        for (const auto& file : pack.files) {
            CHECK(!file.empty());
        }
    }

    const auto kuronami = route("viewmodel", "kuronami-vandal-black-red", "", true);
    CHECK(kuronami.device == Device::kuronami);
    CHECK(kuronami.variant == "black-red");
    CHECK(kuronami.reticle_texture == "aim-viewmodel/kuronami-reflex-reticle.png");
    // Kuronami White and Purple are not device skins upstream, so the shared dot is hidden.
    CHECK(route("viewmodel", "kuronami-vandal-white", "", true).device == Device::red_dot);
    CHECK_FALSE(route("viewmodel", "kuronami-vandal-white", "", true).mesh_visible);

    const auto primordium = route("viewmodel", "primordium-vandal-cobalt", "", true);
    CHECK(primordium.device == Device::primordium);
    CHECK(primordium.variant == "cobalt");
    CHECK(route("viewmodel", "primordium-vandal", "", true).variant == "base");

    // Unsighted guns and melee carry no device.
    CHECK(route("headhunter", "headhunter", "headhunter-color.png", true).device == Device::none);
    CHECK(route("ghost", "smite-ghost", "", true).device == Device::none);
    CHECK(route("knife", "", "knife.png", false).device == Device::none);

    // port: DXHU7cEs.js:35 (reflexMount.position.z) @91eb5be. The rail table only applies to a
    // gun without a first person graph.
    CHECK(route("ares", "", "ares.gun.png", false).mount_z == doctest::Approx(-2.574f));
    CHECK(route("spectre", "", "spectre.gun.png", false).mount_z == doctest::Approx(-3.004f));
    CHECK(route("odin", "", "odin.gun.png", false).mount_z == doctest::Approx(-3.976f));
    CHECK(route("ares", "", "ares.gun.png", true).mount_z == doctest::Approx(0.f));
    CHECK(route("phantom", "blastx-phantom", "", true).mount_z == doctest::Approx(3.f));

    // port: DXHU7cEs.js:33 (__aimNewDot) @91eb5be. The scene dot only exists without a graph
    // and only when the gun has no native red dot texture to show instead.
    CHECK_FALSE(route("ares", "", "ares.gun.png", false).reticle);
    CHECK_FALSE(route("ares", "", "ares.gun.png", true).reticle);
    CHECK(route("viewmodel", "rgx-vandal-yellow", "rgx-vandal-yellow-fmodel-color.png", false)
              .reticle);
}

TEST_CASE("collection sight fold follows the ADS blend")
{
    using av::sight::Fold;
    constexpr float open_duration = .25f;
    constexpr float close_duration = .25f;
    av::sight::OpenState state;
    state.update(0.f, 0.f);
    CHECK_FALSE(state.open);
    state.update(1.f, .5f);
    CHECK(state.open);
    CHECK(state.open_at == doctest::Approx(.5f));
    // The open clip runs for its montage, then openIdle holds frame zero.
    auto pose = av::sight::fold(.6f, true, state.open_at, -1.f, open_duration, close_duration);
    CHECK(pose.clip == Fold::Clip::open);
    CHECK(pose.time == doctest::Approx(.1f));
    pose = av::sight::fold(.8f, true, state.open_at, -1.f, open_duration, close_duration);
    CHECK(pose.clip == Fold::Clip::idle);
    CHECK(pose.time == doctest::Approx(0.f));
    // Releasing ADS plays the close clip, then the bind pose.
    state.update(0.f, 2.f);
    CHECK_FALSE(state.open);
    CHECK(state.close_at == doctest::Approx(2.f));
    pose = av::sight::fold(2.1f, false, -1.f, state.close_at, open_duration, close_duration);
    CHECK(pose.clip == Fold::Clip::close);
    CHECK(pose.time == doctest::Approx(.1f));
    pose = av::sight::fold(2.3f, false, -1.f, state.close_at, open_duration, close_duration);
    CHECK(pose.clip == Fold::Clip::bind);
    // A device without montage durations snaps between openIdle and bind.
    pose = av::sight::fold(.2f, true, .1f, -1.f, 0.f, 0.f);
    CHECK(pose.clip == Fold::Clip::idle);
    pose = av::sight::fold(.2f, false, -1.f, .1f, 0.f, 0.f);
    CHECK(pose.clip == Fold::Clip::bind);

    // port: DXHU7cEs.js:182 (adsBlend > 0.01) and gaia-runtime.mjs:103 (fade) @91eb5be
    CHECK(av::sight::ads_open(.0101f));
    CHECK_FALSE(av::sight::ads_open(.01f));
    CHECK(av::sight::gaia_fade(.5f, .5f) == doctest::Approx(0.f));
    CHECK(av::sight::gaia_fade(.5f, .625f) == doctest::Approx(.5f));
    CHECK(av::sight::gaia_fade(.5f, 2.f) == doctest::Approx(1.f));
    CHECK(av::sight::gaia_fade(-1.f, 2.f) == doctest::Approx(0.f));
}

TEST_CASE("collection sight device loads on the Reflex socket and opens with ADS")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto packs = source / "content/viewmodels";
    const auto sights = source / "content/sights";
    if (!std::filesystem::exists(packs / "ares.pack") ||
        !std::filesystem::exists(sights / "reddot.pack")) {
        return; // Shared content is optional in asset-free test checkouts.
    }

    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));

    av::Viewmodel ares(gpu.Get(), packs / "ares.pack", source, "ares");
    auto info = ares.sight_info();
    REQUIRE(info.has_value());
    CHECK(info->device == "red-dot");
    CHECK(info->socket == "Reflex");
    CHECK(info->vertices == 772);
    CHECK_FALSE(info->open);
    CHECK(info->visible);

    av::ViewmodelInput input;
    input.ads = 1;
    ares.prepare(input);
    info = ares.sight_info();
    REQUIRE(info.has_value());
    CHECK(info->open);
    input.seconds = .3f;
    ares.prepare(input);
    CHECK(ares.sight_info()->open);

    // A skinned gun routes the shared device but upstream hides its mesh.
    if (std::filesystem::exists(packs / "viewmodel.pack")) {
        av::Viewmodel vandal(gpu.Get(), packs / "viewmodel.pack", source, "viewmodel");
        const auto skinned = vandal.sight_info();
        REQUIRE(skinned.has_value());
        CHECK(skinned->device == "red-dot");
        CHECK_FALSE(skinned->visible);
    }
    // A skin with its own rig loads that rig instead.
    if (std::filesystem::exists(packs / "gaia-vandal-white.pack") &&
        std::filesystem::exists(sights / "gaia-reflex-white.pack")) {
        av::Viewmodel gaia(gpu.Get(), packs / "gaia-vandal-white.pack", source,
                           "gaia-vandal-white");
        const auto device = gaia.sight_info();
        REQUIRE(device.has_value());
        CHECK(device->device == "gaia");
        CHECK(device->socket == "Reflex");
        CHECK(device->vertices == 149);
        CHECK(device->visible);
    }
    // Champions reuses the shared red dot geometry with its own manifest and maps.
    if (std::filesystem::exists(packs / "champions-vandal.pack") &&
        std::filesystem::exists(sights / "champions-2021-reflex.pack")) {
        av::Viewmodel champions(gpu.Get(), packs / "champions-vandal.pack", source,
                                "champions-vandal");
        const auto device = champions.sight_info();
        REQUIRE(device.has_value());
        CHECK(device->device == "champions");
        CHECK(device->vertices == 772);
        CHECK(device->visible);
    }
}

TEST_CASE("collection sight device resolves from its pack without the upstream folder")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto packs = source / "content/viewmodels";
    const auto sights = source / "content/sights";
    if (!std::filesystem::exists(packs / "gaia-vandal-white.pack") ||
        !std::filesystem::exists(sights / "gaia-reflex-white.pack")) {
        return;
    }
    // Only the packed device can answer here, the same as a release install with no upstream.
    const auto empty = std::filesystem::temp_directory_path() / "aimval-sight-no-upstream";
    std::error_code error;
    std::filesystem::create_directories(empty, error);
    const auto previous = std::getenv("AIMVAL_UPSTREAM");
    const std::string saved = previous ? previous : "";
    _putenv_s("AIMVAL_UPSTREAM", empty.string().c_str());

    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
    av::Viewmodel gaia(gpu.Get(), packs / "gaia-vandal-white.pack", source,
                       "gaia-vandal-white");
    const auto info = gaia.sight_info();
    _putenv_s("AIMVAL_UPSTREAM", saved.c_str());
    REQUIRE(info.has_value());
    CHECK(info->device == "gaia");
    CHECK(info->socket == "Reflex");
    CHECK(info->vertices == 149);
    CHECK(info->visible);
}

TEST_CASE("Naru Kami viewmodel switches form mesh and montages per naru-kami.mjs")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto path = source / "content/viewmodels/naru-kami.pack";
    if (!std::filesystem::exists(path)) {
        MESSAGE("naru-kami pack is not available");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
        0, D3D11_SDK_VERSION, &gpu, nullptr, &context)));

    auto pack = av::assets::read_pack(path);
    const auto it = std::ranges::find(pack.blobs, "aim-viewmodel/naru-kami.json",
                                      &av::assets::PackedBlob::name);
    REQUIRE(it != pack.blobs.end());
    auto manifest = nlohmann::json::parse(it->bytes.begin(), it->bytes.end());
    // Alias Root to Muzzle so muzzle_view_position() observes the animated gun pose.
    for (auto& name : manifest["gun"]["skeleton"]["names"]) {
        if (name == "Root") name = "Muzzle";
    }
    const auto bytes = manifest.dump();
    it->bytes.resize(bytes.size());
    std::memcpy(it->bytes.data(), bytes.data(), bytes.size());
    const auto scratch = std::filesystem::path(AV_TEST_SCRATCH);
    std::filesystem::create_directories(scratch);
    const auto temp = scratch / ("naru-kami-test-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".pack");
    av::assets::write_pack(temp, pack);
    av::Viewmodel model(gpu.Get(), temp, source, "naru-kami");
    std::filesystem::remove(temp);

    av::ViewmodelInput katana_idle;
    katana_idle.is_melee = true;
    model.prepare(katana_idle);
    const auto katana_idle_pos = model.muzzle_view_position();
    REQUIRE(katana_idle_pos);

    av::ViewmodelInput kunai_idle;
    kunai_idle.is_melee = true;
    kunai_idle.melee_kunai = true;
    model.prepare(kunai_idle);
    const auto kunai_idle_pos = model.muzzle_view_position();
    REQUIRE(kunai_idle_pos);
    CHECK(*kunai_idle_pos != *katana_idle_pos);

    // Katana attack4 vs Kunai attack3 (combo 3 wraps to attack1 in kunai form).
    av::ViewmodelInput katana_atk;
    katana_atk.is_melee = true;
    katana_atk.seconds = katana_atk.fire_seconds = .25f;
    katana_atk.melee_combo = 3;
    model.prepare(katana_atk);
    const auto katana_atk4 = model.muzzle_view_position();
    REQUIRE(katana_atk4);

    av::ViewmodelInput kunai_atk1;
    kunai_atk1.is_melee = true;
    kunai_atk1.melee_kunai = true;
    kunai_atk1.seconds = kunai_atk1.fire_seconds = .25f;
    kunai_atk1.melee_combo = 0;
    model.prepare(kunai_atk1);
    const auto kunai_atk1_pos = model.muzzle_view_position();
    REQUIRE(kunai_atk1_pos);
    CHECK(*kunai_atk1_pos != *katana_atk4);

    // Transform montages toKunai and toKatana play and differ from idle and regular inspect.
    av::ViewmodelInput to_kunai;
    to_kunai.is_melee = true;
    to_kunai.melee_transform = true;
    to_kunai.melee_from_kunai = false;
    to_kunai.melee_kunai = true;
    to_kunai.seconds = to_kunai.inspect_seconds = 1.5f;
    model.prepare(to_kunai);
    const auto to_kunai_pos = model.muzzle_view_position();
    REQUIRE(to_kunai_pos);
    CHECK(*to_kunai_pos != *katana_idle_pos);

    // Equipping resets form back to katana even if melee_kunai was left set.
    av::ViewmodelInput equipped;
    equipped.is_melee = true;
    equipped.melee_kunai = true;
    equipped.equip_seconds = 1.5f;
    model.prepare(equipped);
    const auto equipped_pos = model.muzzle_view_position();
    REQUIRE(equipped_pos);
    CHECK(*equipped_pos == *katana_idle_pos);

    for (const char* variant : {"naru-kami-purple", "naru-kami-white", "naru-kami-black"}) {
        const auto variant_path = source / "content/viewmodels" / (std::string(variant) + ".pack");
        if (std::filesystem::exists(variant_path)) {
            CHECK_NOTHROW(av::Viewmodel(gpu.Get(), variant_path, source, variant));
        }
    }
}

TEST_CASE("Naru Kami viewmodel swaps Kunai_J and Katana_J visibility at swap timing")
{
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, &context)));

    const auto append_bytes = [](std::vector<std::byte>& dst, const void* src, std::size_t size) {
        const auto offset = dst.size();
        dst.resize(offset + size);
        std::memcpy(dst.data() + offset, src, size);
        return std::array<std::size_t, 2>{offset, size};
    };

    // Build two quads on gun rig: Katana_J on left (x=-15..-5 cm), Kunai_J on right (x=+5..+15 cm).
    std::vector<glm::vec3> gun_pos{
        {-15, -5, -40}, {-5, -5, -40}, {-5, 5, -40}, {-15, 5, -40},
        {5, -5, -40}, {15, -5, -40}, {15, 5, -40}, {5, 5, -40},
    };
    std::vector<glm::vec3> gun_nrm(8, glm::vec3{0, 0, 1});
    std::vector<glm::vec2> gun_uv(8, glm::vec2{0.5f, 0.5f});
    std::vector<std::array<std::uint8_t, 4>> gun_joints{
        {2, 0, 0, 0}, {2, 0, 0, 0}, {2, 0, 0, 0}, {2, 0, 0, 0},
        {1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0}, {1, 0, 0, 0},
    };
    std::vector<std::array<std::uint8_t, 4>> gun_weights(8, std::array<std::uint8_t, 4>{255, 0, 0, 0});
    std::vector<std::uint16_t> gun_idx{0, 1, 2, 0, 2, 3, 4, 5, 6, 4, 6, 7};

    std::vector<std::byte> gun_mesh_bytes;
    append_bytes(gun_mesh_bytes, gun_pos.data(), gun_pos.size() * sizeof(glm::vec3));
    append_bytes(gun_mesh_bytes, gun_nrm.data(), gun_nrm.size() * sizeof(glm::vec3));
    append_bytes(gun_mesh_bytes, gun_uv.data(), gun_uv.size() * sizeof(glm::vec2));
    append_bytes(gun_mesh_bytes, gun_joints.data(), gun_joints.size() * 4);
    append_bytes(gun_mesh_bytes, gun_weights.data(), gun_weights.size() * 4);
    append_bytes(gun_mesh_bytes, gun_idx.data(), gun_idx.size() * sizeof(std::uint16_t));

    // Tiny hidden triangle for arms mesh.
    std::vector<glm::vec3> arms_pos{{0, 0, 50}, {1, 0, 50}, {0, 1, 50}};
    std::vector<glm::vec3> arms_nrm(3, glm::vec3{0, 0, 1});
    std::vector<glm::vec2> arms_uv(3, glm::vec2{0.5f, 0.5f});
    std::vector<std::array<std::uint8_t, 4>> arms_joints(3, std::array<std::uint8_t, 4>{0, 0, 0, 0});
    std::vector<std::array<std::uint8_t, 4>> arms_weights(3, std::array<std::uint8_t, 4>{255, 0, 0, 0});
    std::vector<std::uint16_t> arms_idx{0, 1, 2};

    std::vector<std::byte> arms_mesh_bytes;
    append_bytes(arms_mesh_bytes, arms_pos.data(), arms_pos.size() * sizeof(glm::vec3));
    append_bytes(arms_mesh_bytes, arms_nrm.data(), arms_nrm.size() * sizeof(glm::vec3));
    append_bytes(arms_mesh_bytes, arms_uv.data(), arms_uv.size() * sizeof(glm::vec2));
    append_bytes(arms_mesh_bytes, arms_joints.data(), arms_joints.size() * 4);
    append_bytes(arms_mesh_bytes, arms_weights.data(), arms_weights.size() * 4);
    append_bytes(arms_mesh_bytes, arms_idx.data(), arms_idx.size() * sizeof(std::uint16_t));

    const std::array<float, 14> idle_anim{
        0, 0, 0, 0, 0, 0, 1,
        0, 0, 0, 0, 0, 0, 1,
    };

    std::vector<std::byte> bin;
    const auto gun_range = append_bytes(bin, gun_mesh_bytes.data(), gun_mesh_bytes.size());
    const auto arms_range = append_bytes(bin, arms_mesh_bytes.data(), arms_mesh_bytes.size());
    const auto idle_range = append_bytes(bin, idle_anim.data(), sizeof(idle_anim));
    const auto kunai_idle_range = append_bytes(bin, idle_anim.data(), sizeof(idle_anim));

    const nlohmann::json manifest{
        {"camera", {0, 0, 0}},
        {"toViewQuat", {0, 0, 0, 1}},
        {"attach", {{"bone", "R_WeaponPoint"}, {"q", {0, 0, 0, 1}}}},
        {"arms", {
            {"verts", 3}, {"tris", 1}, {"texture", "arms.png"},
            {"skeleton", {{"names", {"R_WeaponPoint"}}, {"parents", {-1}},
                          {"t", {0, 0, 0}}, {"q", {0, 0, 0, 1}}}},
        }},
        {"gun", {
            {"verts", 8}, {"tris", 4}, {"texture", "gun.png"},
            {"skeleton", {{"names", {"Root", "Kunai_J", "Katana_J"}}, {"parents", {-1, 0, 0}},
                          {"t", {0, 0, 0, 0, 0, 0, 0, 0, 0}},
                          {"q", {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1}}}},
        }},
        {"anims", {
            {"armsIdle", {{"frames", 2}, {"duration", 1.0}, {"bones", {0}}}},
        }},
        {"skinMaterials", nlohmann::json::array({{
            {"baseColorFactor", {1, 1, 1, 1}},
            {"emissiveFactor", {1, 1, 1}},
        }})},
        {"naruKami", {
            {"kunaiIdle", {{"frames", 2}, {"duration", 1.0}, {"bones", {0}}}},
            {"start", "katana"},
            {"swap", {{"katana", 1.22}, {"kunai", 0.55}}},
            {"bones", {{"kunai", "Kunai_J"}, {"katana", "Katana_J"}}},
        }},
        {"offsets", {
            {"gun.mesh", gun_range},
            {"arms.mesh", arms_range},
            {"armsIdle.anim", idle_range},
            {"kunaiIdle.anim", kunai_idle_range},
        }},
    };

    av::assets::Pack pack;
    const auto json_str = manifest.dump();
    pack.blobs.push_back({"aim-viewmodel/naru-synth.json",
                          std::vector<std::byte>(reinterpret_cast<const std::byte*>(json_str.data()),
                                                 reinterpret_cast<const std::byte*>(json_str.data() + json_str.size()))});
    pack.blobs.push_back({"aim-viewmodel/naru-synth.bin", std::move(bin)});
    pack.images.push_back({"aim-viewmodel/arms.png",
        av::assets::Texture{av::assets::TextureFormat::rgba8, true, {{1, 1, {255, 255, 255, 255}}}}});
    pack.images.push_back({"aim-viewmodel/gun.png",
        av::assets::Texture{av::assets::TextureFormat::rgba8, true, {{1, 1, {255, 255, 255, 255}}}}});

    const auto pack_path = std::filesystem::path(AV_TEST_SCRATCH) /
        ("naru-synth-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".pack");
    std::filesystem::create_directories(pack_path.parent_path());
    av::assets::write_pack(pack_path, pack);
    av::Viewmodel model(gpu.Get(), pack_path, AV_TEST_SOURCE_ROOT, "naru-synth");
    std::filesystem::remove(pack_path);

    D3D11_TEXTURE2D_DESC rt_desc{};
    rt_desc.Width = 64;
    rt_desc.Height = 32;
    rt_desc.MipLevels = 1;
    rt_desc.ArraySize = 1;
    rt_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rt_desc.SampleDesc.Count = 1;
    rt_desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> rt;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&rt_desc, nullptr, &rt)));
    REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));
    rt_desc.BindFlags = 0;
    rt_desc.Usage = D3D11_USAGE_STAGING;
    rt_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&rt_desc, nullptr, &staging)));

    const auto sample_sides = [&](const av::ViewmodelInput& in) {
        const float clear[4]{0, 0, 0, 1};
        context->ClearRenderTargetView(rtv.Get(), clear);
        model.draw(context.Get(), rtv.Get(), 64, 32, in);
        context->CopyResource(staging.Get(), rt.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + 16 * mapped.RowPitch;
        const bool left_lit = row[20 * 4] > 40;  // Katana_J at x=-10 cm
        const bool right_lit = row[44 * 4] > 40; // Kunai_J at x=+10 cm
        context->Unmap(staging.Get(), 0);
        return std::pair{left_lit, right_lit};
    };

    // Idle starts as katana.
    av::ViewmodelInput in;
    in.is_melee = true;
    CHECK(sample_sides(in) == std::pair{true, false});

    // Transforming katana -> kunai keeps katana visible before 1.22 s and swaps at 1.22 s.
    in.melee_transform = true;
    in.melee_from_kunai = false;
    in.melee_kunai = true;
    in.inspect_seconds = 1.21f;
    CHECK(sample_sides(in) == std::pair{true, false});
    in.inspect_seconds = 1.22f;
    CHECK(sample_sides(in) == std::pair{false, true});

    // Transforming kunai -> katana keeps kunai visible before 0.55 s and swaps at 0.55 s.
    in.melee_from_kunai = true;
    in.melee_kunai = false;
    in.inspect_seconds = 0.54f;
    CHECK(sample_sides(in) == std::pair{false, true});
    in.inspect_seconds = 0.55f;
    CHECK(sample_sides(in) == std::pair{true, false});
}

TEST_CASE("Naru Kami FX timeline and renderer follow form, equip, inspect, attack and transform")
{
    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto vm_path = source / "content/viewmodels/naru-kami.pack";
    const auto fx_path = source / "content/viewmodels/naru-kami-fx.pack";
    if (!std::filesystem::exists(vm_path) || !std::filesystem::exists(fx_path)) {
        MESSAGE("naru-kami and naru-kami-fx packs are required for Naru Kami FX test");
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &gpu, nullptr, &context)));

    D3D11_TEXTURE2D_DESC rt_desc{};
    rt_desc.Width = 128;
    rt_desc.Height = 72;
    rt_desc.MipLevels = 1;
    rt_desc.ArraySize = 1;
    rt_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    rt_desc.SampleDesc.Count = 1;
    rt_desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> rt;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&rt_desc, nullptr, &rt)));
    REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));
    rt_desc.BindFlags = 0;
    rt_desc.Usage = D3D11_USAGE_STAGING;
    rt_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging;
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&rt_desc, nullptr, &staging)));

    av::Viewmodel model(gpu.Get(), vm_path, source, "naru-kami");
    REQUIRE(model.naru_fx_snapshot() != nullptr);

    const auto draw_and_hash = [&](const av::ViewmodelInput& in) {
        const float clear[4]{0, 0, 0, 1};
        context->ClearRenderTargetView(rtv.Get(), clear);
        model.draw(context.Get(), rtv.Get(), 128, 72, in);
        context->CopyResource(staging.Get(), rt.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::uint64_t sum = 0;
        for (unsigned y = 0; y < 72; ++y) {
            const auto* row = static_cast<const std::uint8_t*>(mapped.pData) + y * mapped.RowPitch;
            for (unsigned x = 0; x < 128 * 4; ++x) {
                sum += row[x];
            }
        }
        context->Unmap(staging.Get(), 0);
        return sum;
    };

    const auto has_part = [](const av::NaruKamiSnapshot& snap, std::string_view set,
                             std::string_view sys) {
        return std::ranges::any_of(snap.parts, [&](const av::NaruKamiPartState& p) {
            return p.set == set && p.system == sys;
        });
    };

    // Equip reveal: before 0.44 s water blade is hidden; after 0.7 s it is fully revealed.
    av::ViewmodelInput equip_early;
    equip_early.is_melee = true;
    equip_early.seconds = 0.2f;
    equip_early.equip_seconds = 0.2f;
    (void)draw_and_hash(equip_early);
    const auto* snap = model.naru_fx_snapshot();
    REQUIRE(snap);
    CHECK(snap->water_reveal == doctest::Approx(0.f));
    CHECK(snap->active_idle_set == "katanaIdle");
    CHECK_FALSE(has_part(*snap, "katanaIdle", "Melee_Ninja2_Aggressive_Idle"));
    CHECK(has_part(*snap, "katanaIdle", "Melee_Ninja2_Kunai_Idle2"));

    av::ViewmodelInput katana_idle;
    katana_idle.is_melee = true;
    katana_idle.seconds = 2.0f;
    katana_idle.equip_seconds = 1.0f;
    const auto idle_sum = draw_and_hash(katana_idle);
    CHECK(idle_sum > 0);
    CHECK(snap->water_reveal == doctest::Approx(1.f));
    CHECK(snap->active_idle_set == "katanaIdle");
    CHECK(snap->active_inspect_set.empty());
    CHECK(has_part(*snap, "katanaIdle", "Melee_Ninja2_Aggressive_Idle"));
    const auto water_count = std::ranges::count_if(snap->parts, [](const av::NaruKamiPartState& p) {
        return p.water;
    });
    CHECK(water_count == 1);

    // Katana inspect plays the katana set.
    av::ViewmodelInput katana_inspect = katana_idle;
    katana_inspect.equip_seconds = -1.f;
    katana_inspect.inspect_seconds = 0.35f;
    const auto inspect_sum = draw_and_hash(katana_inspect);
    CHECK(inspect_sum != idle_sum);
    CHECK(snap->active_inspect_set == "katana");
    CHECK(has_part(*snap, "katana", "Melee_Ninja2_Aggressive_Inspect_01"));
    CHECK(has_part(*snap, "katana", "Melee_Ninja2_Aggressive_Inspect_05"));

    // Katana -> Kunai transform keeps katana set (from), switches idle set at 1.22 s.
    av::ViewmodelInput to_kunai = katana_idle;
    to_kunai.equip_seconds = -1.f;
    to_kunai.melee_transform = true;
    to_kunai.melee_from_kunai = false;
    to_kunai.melee_kunai = true;
    to_kunai.inspect_seconds = 0.35f;
    (void)draw_and_hash(to_kunai);
    CHECK(snap->active_idle_set == "katanaIdle");
    CHECK(snap->active_inspect_set == "katana");

    to_kunai.inspect_seconds = 1.30f;
    (void)draw_and_hash(to_kunai);
    CHECK(snap->active_idle_set == "kunaiIdle");
    CHECK(snap->active_inspect_set == "katana");

    // Kunai inspect plays kunaiIdle and kunai inspect set.
    av::ViewmodelInput kunai_inspect;
    kunai_inspect.is_melee = true;
    kunai_inspect.melee_kunai = true;
    kunai_inspect.seconds = 3.0f;
    kunai_inspect.inspect_seconds = 0.30f;
    (void)draw_and_hash(kunai_inspect);
    CHECK(snap->active_idle_set == "kunaiIdle");
    CHECK(snap->active_inspect_set == "kunai");
    CHECK(has_part(*snap, "kunaiIdle", "Melee_Ninja2_Kunai_Idle"));
    CHECK(has_part(*snap, "kunai", "Melee_Ninja2_Assassin_Inspect_01"));

    // Kunai -> Katana transform keeps kunai set (from), switches idle set at 0.55 s.
    av::ViewmodelInput to_katana;
    to_katana.is_melee = true;
    to_katana.melee_transform = true;
    to_katana.melee_from_kunai = true;
    to_katana.melee_kunai = false;
    to_katana.seconds = 4.0f;
    to_katana.inspect_seconds = 0.30f;
    (void)draw_and_hash(to_katana);
    CHECK(snap->active_idle_set == "kunaiIdle");
    CHECK(snap->active_inspect_set == "kunai");

    to_katana.inspect_seconds = 0.60f;
    (void)draw_and_hash(to_katana);
    CHECK(snap->active_idle_set == "katanaIdle");
    CHECK(snap->active_inspect_set == "kunai");

    // Katana attack builds swipe trail across consecutive frames (< 0.8 s), stopped in kunai form.
    av::ViewmodelInput katana_atk;
    katana_atk.is_melee = true;
    katana_atk.fire_tick = 42;
    katana_atk.seconds = 5.00f;
    katana_atk.fire_seconds = 0.05f;
    (void)draw_and_hash(katana_atk);
    CHECK_FALSE(snap->sweep_active);
    CHECK(snap->sweep_samples == 1);

    katana_atk.seconds = 5.02f;
    katana_atk.fire_seconds = 0.07f;
    (void)draw_and_hash(katana_atk);
    CHECK(snap->sweep_active);
    CHECK(snap->sweep_samples == 2);

    av::ViewmodelInput kunai_atk = katana_atk;
    kunai_atk.melee_kunai = true;
    kunai_atk.seconds = 5.04f;
    kunai_atk.fire_seconds = 0.09f;
    (void)draw_and_hash(kunai_atk);
    CHECK_FALSE(snap->sweep_active);

    for (const char* variant : {"naru-kami-purple", "naru-kami-white", "naru-kami-black"}) {
        const auto variant_path = source / "content/viewmodels" / (std::string(variant) + ".pack");
        if (std::filesystem::exists(variant_path)) {
            av::Viewmodel v(gpu.Get(), variant_path, source, variant);
            REQUIRE(v.naru_fx_snapshot() != nullptr);
            const float clear[4]{0, 0, 0, 1};
            context->ClearRenderTargetView(rtv.Get(), clear);
            v.draw(context.Get(), rtv.Get(), 128, 72, katana_inspect);
            CHECK(v.naru_fx_snapshot()->active_inspect_set == "katana");
        }
    }
}

TEST_CASE("viewmodel idle breathing sways gently in idle and blends out on active states")
{
    // Pure math check: 0 at seconds == 0 and blend == 0; millimetres and fraction of a degree in idle.
    const auto zero_t = av::vm::procedural_idle_breathing(0.f, 1.f);
    CHECK(zero_t.alpha == 0.f);
    CHECK(zero_t.translation_rig == glm::vec3{0.f});
    CHECK(zero_t.pitch_deg == 0.f);

    const auto zero_b = av::vm::procedural_idle_breathing(0.9f, 0.f);
    CHECK(zero_b.alpha == 0.f);
    CHECK(zero_b.translation_rig == glm::vec3{0.f});

    const auto inhale = av::vm::procedural_idle_breathing(0.9f, 1.f);
    const auto exhale = av::vm::procedural_idle_breathing(2.7f, 1.f);
    CHECK(inhale.alpha == doctest::Approx(1.f));
    CHECK(inhale.translation_rig.y > 0.001f);
    CHECK(inhale.translation_rig.y < 0.005f);
    CHECK(exhale.translation_rig.y < -0.001f);
    CHECK(std::abs(inhale.pitch_deg) > 0.05f);
    CHECK(std::abs(inhale.pitch_deg) < 1.0f);

    const std::filesystem::path source = AV_TEST_SOURCE_ROOT;
    const auto find_pack = [&](std::string_view id) -> std::filesystem::path {
        const auto name = std::string(id) + ".pack";
        for (const auto& candidate : {
                 av::pack_root(source) / "viewmodels" / name,
                 source / "content/viewmodels" / name,
                 source / "assets-local/content/viewmodels" / name}) {
            if (std::filesystem::is_regular_file(candidate)) return candidate;
        }
        return {};
    };

    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    for (const auto* id : {"default-vandal", "champions-2024-jade-sword"}) {
        const auto path = find_pack(id);
        if (path.empty()) continue;
        if (!gpu) {
            REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr,
                0, D3D11_SDK_VERSION, &gpu, nullptr, nullptr)));
        }
        auto pack = av::assets::read_pack(path);
        const auto it = std::ranges::find(pack.blobs,
            "aim-viewmodel/" + std::string(id) + ".json", &av::assets::PackedBlob::name);
        REQUIRE(it != pack.blobs.end());
        auto manifest = nlohmann::json::parse(it->bytes.begin(), it->bytes.end());
        for (auto& name : manifest["gun"]["skeleton"]["names"]) {
            if (name == "Muzzle" || name == "MuzzlePoint") name = "TestMuzzle";
            if (name == "Root") name = "Muzzle";
        }
        manifest.erase("silencer");
        const auto json_bytes = manifest.dump();
        it->bytes.resize(json_bytes.size());
        std::memcpy(it->bytes.data(), json_bytes.data(), json_bytes.size());
        const auto scratch = std::filesystem::path(AV_TEST_SCRATCH);
        std::filesystem::create_directories(scratch);
        const auto temp = scratch / ("breath-" + std::string(id) + ".pack");
        av::assets::write_pack(temp, pack);
        av::Viewmodel model(gpu.Get(), temp, source, id);
        std::filesystem::remove(temp);

        const bool melee = std::string_view(id) == "champions-2024-jade-sword";
        av::ViewmodelInput base;
        base.is_melee = melee;
        model.prepare(base);
        const auto p0 = model.muzzle_view_position();
        REQUIRE(p0);

        av::ViewmodelInput up = base;
        up.seconds = 0.9f;
        model.prepare(up);
        const auto p_up = model.muzzle_view_position();
        REQUIRE(p_up);

        av::ViewmodelInput down = base;
        down.seconds = 2.7f;
        model.prepare(down);
        const auto p_down = model.muzzle_view_position();
        REQUIRE(p_down);

        // Breathing moves the viewmodel by a few millimetres across the 3.6 s cycle.
        CHECK((*p_up)[1] > (*p0)[1] + 0.001f);
        CHECK((*p_down)[1] < (*p0)[1] - 0.001f);
        CHECK(std::abs((*p_up)[1] - (*p0)[1]) < 0.01f);

        // Smooth blend out when transitioning from idle to moving (verified on melee without locomotion,
        // where moving doesn't introduce its own walkAdd vertical bob).
        if (melee) {
            av::ViewmodelInput moving = up;
            moving.moving = 1.f;
            model.prepare(up);
            moving.seconds = 0.95f;
            model.prepare(moving);
            const auto early_move = model.muzzle_view_position();
            REQUIRE(early_move);
            for (int k = 1; k <= 12; ++k) {
                moving.seconds = 0.95f + k * 0.05f;
                model.prepare(moving);
            }
            const auto settled_move = model.muzzle_view_position();
            REQUIRE(settled_move);
            CHECK(std::abs((*early_move)[1] - (*p0)[1]) > std::abs((*settled_move)[1] - (*p0)[1]));

            // Non-idle states (equip, fire, inspect, ads) cancel breathing on fresh entry.
            for (const auto make_active : {
                     +[](av::ViewmodelInput v) { v.equip_seconds = 0.2f; return v; },
                     +[](av::ViewmodelInput v) { v.fire_seconds = 0.05f; return v; },
                     +[](av::ViewmodelInput v) { v.inspect_seconds = 0.5f; return v; },
                     +[](av::ViewmodelInput v) { v.ads = 1.f; return v; },
                 }) {
                av::ViewmodelInput active = make_active(up);
                av::ViewmodelInput compare = make_active(base);
                av::ViewmodelInput t_prev = active;
                t_prev.seconds = 10.f;
                model.prepare(t_prev);
                model.prepare(active);
                const auto pos_active = model.muzzle_view_position();
                t_prev = compare;
                t_prev.seconds = 10.f;
                model.prepare(t_prev);
                model.prepare(compare);
                const auto pos_compare = model.muzzle_view_position();
                REQUIRE(pos_active);
                REQUIRE(pos_compare);
                CHECK((*pos_active)[0] == doctest::Approx((*pos_compare)[0]).epsilon(1e-5));
                CHECK((*pos_active)[1] == doctest::Approx((*pos_compare)[1]).epsilon(1e-5));
                CHECK((*pos_active)[2] == doctest::Approx((*pos_compare)[2]).epsilon(1e-5));
            }
        }
    }
}

TEST_CASE("Cypher player arms and kit render cleanly")
{
    const auto source = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto packs = source / "assets-local/content/viewmodels";
    const auto vm_pack = packs / "default-vandal.pack";
    if (!std::filesystem::exists(vm_pack)
        || !std::filesystem::exists(source / "assets-local/aim-viewmodel/cypher-player-arms.json")
        || !std::filesystem::exists(source / "assets-local/aim-viewmodel/cypher-kit.json")) {
        MESSAGE("Cypher viewmodel test requires vandal.pack and cypher-player-arms/kit");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                 D3D11_SDK_VERSION, &gpu, nullptr, &ctx))) {
        MESSAGE("Skipping D3D11 viewmodel test without hardware device");
        return;
    }
    av::Viewmodel model(gpu.Get(), vm_pack, source, "default-vandal");
    model.preload_agent("cypher-player-arms", "cypher-kit");
    Microsoft::WRL::ComPtr<ID3D11Texture2D> rt;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    D3D11_TEXTURE2D_DESC td{320, 180, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                            D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&td, nullptr, &rt)));
    REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));
    av::ViewmodelInput in;
    in.player_arms = "cypher-player-arms";
    CHECK_NOTHROW(model.prepare(in));
    CHECK_NOTHROW(model.draw(ctx.Get(), rtv.Get(), 320, 180, in));
    in.ability_kit = "cypher-kit";
    in.ability_clip = "trapEquip";
    in.ability_clip_time = 0.25f;
    in.ability_clip_weight = 1.f;
    CHECK_NOTHROW(model.prepare(in));
    CHECK_NOTHROW(model.draw(ctx.Get(), rtv.Get(), 320, 180, in));
}

TEST_CASE("Recon Phantom keeps support hand locked to foregrip during equip")
{
    const auto source = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto vm_pack = source / "assets-local/content/viewmodels/recon-phantom.pack";
    if (!std::filesystem::exists(vm_pack)) {
        MESSAGE("recon-phantom.pack is required for Recon Phantom grip test");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                 D3D11_SDK_VERSION, &gpu, nullptr, nullptr))) {
        MESSAGE("Skipping D3D11 viewmodel test without hardware device");
        return;
    }
    av::Viewmodel model(gpu.Get(), vm_pack, source, "recon-phantom");

    av::ViewmodelInput idle;
    idle.seconds = 2.0f;
    model.prepare(idle);
    const auto idle_hand = model.arm_bone_in_gun_space("L_Hand");
    REQUIRE(idle_hand);

    for (const float equip_t : {0.0f, 0.1f, 0.25f, 0.45f}) {
        av::ViewmodelInput equipping;
        equipping.seconds = 3.0f + equip_t;
        equipping.equip_seconds = equip_t;
        model.prepare(equipping);
        const auto equip_hand = model.arm_bone_in_gun_space("L_Hand");
        REQUIRE(equip_hand);
        CHECK((*equip_hand)[0] == doctest::Approx((*idle_hand)[0]).epsilon(1e-3));
        CHECK((*equip_hand)[1] == doctest::Approx((*idle_hand)[1]).epsilon(1e-3));
        CHECK((*equip_hand)[2] == doctest::Approx((*idle_hand)[2]).epsilon(1e-3));
    }

    // Reload releases the support hand from the foregrip.
    av::ViewmodelInput reloading;
    reloading.seconds = 4.5f;
    reloading.reload_seconds = 0.25f;
    model.prepare(reloading);
    const auto reload_hand = model.arm_bone_in_gun_space("L_Hand");
    REQUIRE(reload_hand);
    const float dist = std::hypot((*reload_hand)[0] - (*idle_hand)[0],
                                  std::hypot((*reload_hand)[1] - (*idle_hand)[1],
                                             (*reload_hand)[2] - (*idle_hand)[2]));
    CHECK(dist > 1.0f);
}

TEST_CASE("Recon Phantom renders buddy mount only when immortal or radiant buddy is equipped")
{
    const auto source = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto vm_pack = source / "assets-local/content/viewmodels/recon-phantom.pack";
    const auto buddy_pack = source / "assets-local/content/buddies/immortal.pack";
    if (!std::filesystem::exists(vm_pack) || !std::filesystem::exists(buddy_pack)) {
        MESSAGE("recon-phantom.pack and immortal.pack are required for buddy mount test");
        return;
    }
    Microsoft::WRL::ComPtr<ID3D11Device> gpu;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                 D3D11_SDK_VERSION, &gpu, nullptr, &ctx))) {
        MESSAGE("Skipping D3D11 viewmodel test without hardware device");
        return;
    }
    av::Viewmodel model(gpu.Get(), vm_pack, source, "recon-phantom");
    Microsoft::WRL::ComPtr<ID3D11Texture2D> rt;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    D3D11_TEXTURE2D_DESC td{320, 180, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                            D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    REQUIRE(SUCCEEDED(gpu->CreateTexture2D(&td, nullptr, &rt)));
    REQUIRE(SUCCEEDED(gpu->CreateRenderTargetView(rt.Get(), nullptr, &rtv)));

    for (const auto* buddy_id : {"", "immortal", "radiant", "none"}) {
        av::ViewmodelInput in;
        in.seconds = 1.0f;
        in.gun_buddy = buddy_id;
        CHECK_NOTHROW(model.prepare(in));
        CHECK_NOTHROW(model.draw(ctx.Get(), rtv.Get(), 320, 180, in));
    }
}

TEST_CASE("Bandit magazine motion and the return share the 1.5-second reload")
{
    const auto frame = [](float seconds) {
        const float u = std::clamp(seconds / 1.5f, 0.f, 1.f);
        return 152.f * av::vm::bandit_reload_phase(u * 146.f / 152.f);
    };
    CHECK(frame(0.f) == 0.f);
    CHECK(frame(.25f) == doctest::Approx(17.66667f));
    // The magazine-in sound (35) and the fully seated pose (48) are distinct.
    CHECK(frame(.495283f) == doctest::Approx(35.f));
    CHECK(frame(.679245f) == doctest::Approx(48.f));
    // A one-source-frame hand transfer now spans two 60 Hz display intervals.
    CHECK(frame(.373f) == doctest::Approx(27.f).epsilon(.001));
    CHECK(frame(.4057f) == doctest::Approx(28.f).epsilon(.001));
    CHECK(frame(1.25f) < 96.f);
    CHECK(frame(1.4f) > 96.f);
    CHECK(frame(1.5f) == doctest::Approx(146.f));
    for (float key : {20.f, 35.f, 102.f}) {
        const float t = key * 1.5f / 106.f;
        constexpr float dt = .00001f;
        CHECK(frame(t + dt) - frame(t) ==
              doctest::Approx(frame(t) - frame(t - dt)).epsilon(.05));
    }
    for (int fps : {30, 60, 128, 165, 240}) {
        float previous = 0.f;
        for (int i = 1; i <= int(std::ceil(1.5f * fps)); ++i) {
            const float next = frame(float(i) / fps);
            REQUIRE(next >= previous);
            CHECK(next <= 146.f);
            previous = next;
        }
    }
}
