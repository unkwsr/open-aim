#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "agents/agent_data.hpp"
#include "agents/ground_shadows.hpp"
#include "agents/kayo_face.hpp"
#include "agents/kayo_tints.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/sim/drill_body.hpp"

#include <doctest/doctest.h>
#include <d3dcompiler.h>
#include <glm/geometric.hpp>
#include <cstdlib>
#include <fstream>
#include <wrl/client.h>

TEST_CASE("Agent shadow config loads and caster uploads follow the selected mode")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto config = load_ground_shadows(root / "data/render/agent-shadow.json");
    CHECK(config.capsules[0].radius == doctest::Approx(.42f));
    CHECK(config.capsules[0].half_height == doctest::Approx(.98f));
    CHECK(config.capsules[1].center_height == doctest::Approx(1.62f));
    CHECK(config.capsules[2].center_height == doctest::Approx(.35f));
    CHECK(config.capsules[2].lateral_offset == -config.capsules[3].lateral_offset);
    CHECK(config.source_angle_degrees == doctest::Approx(.53f));
    CHECK(config.capsule_tuning[0] == doctest::Approx(.4f));
    CHECK(config.capsule_tuning[1] == doctest::Approx(.06f));
    CHECK(config.capsule_tuning[2] == doctest::Approx(.18f));
    CHECK(config.capsule_tuning[3] == doctest::Approx(.35f));
    CHECK(config.blob_diameter == doctest::Approx(1.1f));
    CHECK(config.blob_opacity == doctest::Approx(.35f));
    CHECK(config.blob_soft_edge == doctest::Approx(.35f));
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    GroundShadows shadows(root);
    std::array<Instance, 2> agents{};
    agents[1].position = {100, 0, 0};
    for (const auto mode : {av::AgentShadowMode::capsules, av::AgentShadowMode::blob,
                            av::AgentShadowMode::off}) {
        shadows.prepare(context.Get(), mode, agents, {});
        const auto params = shadows.parameters(.6f, .8f, 0);
        CHECK(params.count == (mode == av::AgentShadowMode::off ? 0 : 1));
        if (params.count) {
            CHECK(params.mode == static_cast<unsigned>(mode));
            CHECK(shadows.view() != nullptr);
            CHECK(params.blob[0] == doctest::Approx(.55f));
        }
    }
}

TEST_CASE("agent packs fall back to repo content when the launcher pack root has no agents")
{
    namespace fs = std::filesystem;
    struct Environment {
        std::wstring content = _wgetenv(L"AIMVAL_CONTENT") ? _wgetenv(L"AIMVAL_CONTENT") : L"";
        std::wstring packs = _wgetenv(L"AIMVAL_PACK_ROOT") ? _wgetenv(L"AIMVAL_PACK_ROOT") : L"";
        ~Environment() {
            _wputenv_s(L"AIMVAL_CONTENT", content.c_str());
            _wputenv_s(L"AIMVAL_PACK_ROOT", packs.c_str());
        }
    } restore;
    const auto root = fs::path(AV_TEST_SCRATCH) / "agent-pack-fallback";
    fs::remove_all(root);
    const auto fallback = root / "content/agents";
    const auto configured = root / "assets-local/content";
    fs::create_directories(fallback);
    fs::create_directories(configured / "agents");
    std::ofstream(fallback / "rig.pack").put('x');
    _wputenv_s(L"AIMVAL_CONTENT", L"");
    _wputenv_s(L"AIMVAL_PACK_ROOT", configured.c_str());

    CHECK(av::agents::find_packs(root / "build/dev/apps/client") == fallback);
    std::ofstream(configured / "agents/rig.pack").put('x');
    CHECK(av::agents::find_packs(root / "build/dev/apps/client") == configured / "agents");
    _wputenv_s(L"AIMVAL_PACK_ROOT", L"");
    CHECK(av::agents::find_packs(root / "build/dev/apps/client") == fallback);
    fs::remove_all(root);
}

TEST_CASE("agent clips follow template motion and actor-relative velocity")
{
    using namespace av::agents;
    CHECK(direction({0, 3}, 0, "left") == "forward");
    CHECK(direction({-3, 0}, 0, "forward") == "right");
    CHECK(direction({3, 0}, 0, "forward") == "left");
    CHECK(direction({0, -3}, 0, "forward") == "back");
    CHECK(direction({-3, 3}, 0, "right") == "right");
    CHECK(motion("stand", true, true, "right") == "runE");
    CHECK(motion("crouch", true, false, "back") == "crouchWalkS");
    CHECK(motion("stand", false, false, "back") == "stand");
    const auto root = stage({1, 2, 3}, 0, 2, .05f);
    const auto tip = root * glm::vec4(0, 0, 100, 1);
    CHECK(tip.x == doctest::Approx(1));
    CHECK(tip.y == doctest::Approx(3.9f));
    CHECK(tip.z == doctest::Approx(3));
}

TEST_CASE("local upstream agent packs decode and share animated poses")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack")) {
        MESSAGE("Agent pack decode requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    unsigned models = 0;
    for (const auto& file : fs::directory_iterator(content)) {
        const auto id = file.path().stem().string();
        if (file.path().extension() == ".pack" && id.starts_with("weapon-")) {
            const auto meshes = rig.weapon(file.path());
            CHECK_FALSE(meshes.empty());
            for (const auto& mesh : meshes) {
                CHECK_FALSE(mesh.vertices.empty());
                CHECK_FALSE(mesh.indices.empty());
            }
        } else if (file.path().extension() == ".pack" && id != "rig") {
            const auto mesh = rig.mesh(file.path());
            CHECK(mesh.vertices.size() > 0);
            CHECK(mesh.indices.size() > 0);
            CHECK(mesh.albedo.srgb);
            CHECK_FALSE(mesh.orm.srgb);
            ++models;
        }
    }
    REQUIRE(models > 0);
    const auto stand = rig.pose(rig.clip("stand", false, false), 0, 0);
    const auto crouch = rig.pose(rig.clip("stand", false, false), 0, 1);
    const auto mix = rig.pose(rig.clip("stand", false, false), 0, .5f);
    const auto run = rig.clip("runE", true, true);
    CHECK(run == "runE:vandal:ads");
    const auto first = rig.pose(run, 0, 0);
    const auto later = rig.pose(run, .15, 0);
    bool moved = false;
    for (unsigned i = 0; i < max_bones; ++i) {
        moved |= first.joints[i].translation != later.joints[i].translation;
    }
    CHECK(moved);
    std::array<glm::mat4, max_bones> matrices{};
    const auto head_y = [&](const Pose& pose) {
        rig.matrices(pose, matrices);
        return (stage({}, 0, 1, pose.ground) * matrices[rig.head()])[3].y;
    };
    CHECK(head_y(stand) > head_y(mix));
    CHECK(head_y(mix) > head_y(crouch));
}

TEST_CASE("agent idle and crouch head roots match drill head volumes")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack")) {
        MESSAGE("Agent head alignment requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    const auto rules = fs::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/upstream-drills.json";
    const auto bodies = av::sim::DrillBodies::load(rules);
    const auto body = av::sim::ActorBody{.weapon = "vandal"};
    std::array<glm::mat4, max_bones> matrices{};
    for (float crouch : {0.f, .5f, 1.f}) {
        av::sim::DrillBodies::Shapes buffer;
        const auto shapes = bodies.place(body, {{}, 0, 1, crouch}, buffer);
        std::vector<HeadCapsule> caps;
        for (const auto& shape : shapes) {
            if (shape.zone == av::sim::HitZone::head) {
                const auto axis = shape.orientation * av::sim::Vec3(0, 1, 0);
                caps.push_back({glm::vec3(shape.center), glm::vec3(axis),
                                float(shape.radius), float(shape.halfLength)});
            }
        }
        for (const auto gait : {"stand", "walk", "run", "runE", "runW", "runS"}) {
            float closest = 0;
            for (unsigned frame = 0; frame < 20; ++frame) {
                const auto pose = rig.pose(rig.clip(gait, true, false), frame / 40., crouch);
                rig.matrices(pose, matrices);
                const auto model = stage({}, 0, 1, pose.ground);
                rig.align_head(model, matrices, caps);
                const auto head = glm::vec3((model * matrices[rig.head()])[3]);
                float error = 10;
                for (const auto& shape : shapes) {
                    if (shape.zone == av::sim::HitZone::head) {
                        auto offset = glm::inverse(shape.orientation) *
                            (glm::dvec3(head) - shape.center);
                        offset.y -= std::clamp(offset.y, -shape.halfLength, shape.halfLength);
                        error = std::min(error, float(glm::length(offset) - shape.radius));
                    }
                }
                closest = std::max(closest, error);
            }
            INFO(std::string_view(gait), " crouch ", crouch);
            CHECK(closest == doctest::Approx(0).epsilon(.005));
        }
    }
}

TEST_CASE("KAY/O Vulcan tint table loads 8 teams with 1P and 3P values and 4 enemy highlights")
{
    const auto table = av::agents::load_kayo_tints(AV_TEST_SOURCE_ROOT);
    REQUIRE(table.teams.size() == 8);
    REQUIRE(table.highlights.size() == 4);

    const std::array<std::string_view, 8> expected_ids{
        "purple", "blue", "cyan", "green", "yellow", "orange", "pink", "red"};
    for (int i = 0; i < 8; ++i) {
        const auto* team = table.find_team(i);
        REQUIRE(team != nullptr);
        CHECK(team->id == expected_ids[i]);
        CHECK(table.find_team(expected_ids[i]) == team);
        CHECK_FALSE(team->source_1p.empty());
        CHECK_FALSE(team->source_3p.empty());
    }
    // Teams 2, 6 and 7 (1-based: Blue, Orange, Pink) differ between 1P and 3P.
    CHECK(table.find_team("blue")->tint_1p != table.find_team("blue")->tint_3p);
    CHECK(table.find_team("orange")->tint_1p != table.find_team("orange")->tint_3p);
    CHECK(table.find_team("pink")->tint_1p != table.find_team("pink")->tint_3p);
    // Other 5 teams share 1P and 3P tint values.
    CHECK(table.find_team("purple")->tint_1p == table.find_team("purple")->tint_3p);
    CHECK(table.find_team("red")->tint_1p == table.find_team("red")->tint_3p);

    CHECK(table.find_highlight(0)->id == "red");
    CHECK(table.find_highlight(1)->id == "purple");
    CHECK(table.find_highlight(2)->id == "yellow-deuteranopia");
    CHECK(table.find_highlight(3)->id == "yellow-protanopia");
}

TEST_CASE("Agent enemy highlight selects exact color or yellow HDR source and gain")
{
    const auto table = av::agents::load_kayo_tints(AV_TEST_SOURCE_ROOT);
    constexpr std::array red{1.f, .1f, .1f};
    constexpr std::array purple{.42f, .07f, .7f};
    constexpr std::array olive{.348958f, .19019f, .011042f};
    constexpr std::array yellow{1.f, .838799f, .00091f};
    constexpr std::array source{red, purple, olive, olive};
    constexpr std::array highlight{red, purple, yellow, yellow};
    for (int i = 0; i < 4; ++i) {
        CAPTURE(i);
        const auto* option = table.find_highlight(i);
        REQUIRE(option);
        const bool is_yellow = i >= 2;
        CHECK(option->source_linear == source[i]);
        CHECK(option->highlight_linear == highlight[i]);
        CHECK(option->highlight_gain == (is_yellow ? 6.f : 1.f));

        const auto exact = option->outline(false);
        CHECK(exact.linear == highlight[i]);
        CHECK(exact.gain == 1.f);
        CHECK_FALSE(exact.hdr);

        const auto comparison = option->outline(true);
        CHECK(comparison.linear == source[i]);
        CHECK(comparison.gain == (is_yellow ? 6.f : 1.f));
        CHECK(comparison.hdr == is_yellow);
    }

    constexpr char shader[] =
#include "src/sun_shadow_shader.inc"
#include "agents/agent_shader.inc"
    ;
    Microsoft::WRL::ComPtr<ID3DBlob> compiled, errors;
    const auto result = D3DCompile(shader, sizeof(shader) - 1, "Agent shader", nullptr, nullptr,
                                   "ps", "ps_5_0", 0, 0, &compiled, &errors);
    INFO((errors ? static_cast<const char*>(errors->GetBufferPointer()) : ""));
    CHECK(SUCCEEDED(result));
}

TEST_CASE("snapshot-driven gait selects walk, run, crouch, jump, fall, and land clips")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack")) {
        MESSAGE("Agent gait test requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    GaitState state;
    CHECK(advance_gait(state, {0, 0, 0}, {0, 0, 0}, true, true, 0, 0,
        "stand", "vandal", false, true, 1, 1, 1.0, rig) == "stand:vandal");
    CHECK(advance_gait(state, {0, 0, 0}, {0, 0, 2.5f}, true, true, 0, 0,
        "stand", "vandal", false, true, 1, 1, 1.05, rig) == "walk:vandal");
    CHECK(advance_gait(state, {0, 0, 0}, {-5.4f, 0, 0}, true, true, 0, 0,
        "stand", "vandal", false, true, 1, 1, 1.10, rig) == "runE:vandal");
    CHECK(advance_gait(state, {0, 0, 0}, {0, 0, -5.0f}, true, true, 0, 0,
        "stand", "vandal", true, true, 1, 1, 1.15, rig) == "runS:vandal:ads");

    const auto jump_clip = advance_gait(state, {0, 0, 0}, {0, 4.0f, 0}, true, false, 0, 0,
        "stand", "vandal", false, true, 1, 1, 1.20, rig);
    CHECK(jump_clip == "jump:vandal");
    CHECK_NOTHROW((void)rig.pose(jump_clip, 0.1, 0.f));
    CHECK_NOTHROW((void)rig.pose(jump_clip, 0.1, 1.f));

    const auto fall_clip = advance_gait(state, {0, 0, 0}, {0, -3.5f, 0}, true, false, 0, 1.f,
        "stand", "vandal", false, true, 1, 1, 1.25, rig);
    CHECK(fall_clip == "crouchFall:vandal");
    CHECK_NOTHROW((void)rig.pose(fall_clip, 0.1, 1.f));

    CHECK(advance_gait(state, {0, 0, 0}, {0, 0, 0}, true, true, 0, 0,
        "stand", "vandal", false, true, 1, 1, 1.30, rig) == "land:vandal");

    // Legacy A/B switch falls back to position-delta velocity.
    GaitState legacy;
    (void)advance_gait(legacy, {0, 0, 0}, {0, 0, 0}, true, true, 0, 0,
        "stand", "vandal", false, false, 1, 1, 1.0, rig);
    CHECK(advance_gait(legacy, {0, 0, 0.25f}, {0, 0, 0}, true, true, 0, 0,
        "stand", "vandal", false, false, 1, 1, 1.05, rig) == "run:vandal");
}

TEST_CASE("upper-body aim pitch tilts head and weapon bone without moving feet")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack")) {
        MESSAGE("Agent pitch test requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    const auto pose = rig.pose(rig.clip("stand", true, false), 0, 0);
    std::array<glm::mat4, max_bones> flat{}, up{}, down{};
    rig.matrices(pose, flat);
    up = flat;
    down = flat;
    rig.apply_pitch(up, 0.6f);
    rig.apply_pitch(down, -0.6f);

    const auto world_pos = [&](const std::array<glm::mat4, max_bones>& j, unsigned bone) {
        return glm::vec3(stage({}, 0, 1, pose.ground) * j[bone][3]);
    };
    // Looking up lifts the weapon bone and tilts the head back (-Z in +Z-forward space).
    CHECK(world_pos(up, rig.weapon_bone()).y > world_pos(flat, rig.weapon_bone()).y);
    CHECK(world_pos(down, rig.weapon_bone()).y < world_pos(flat, rig.weapon_bone()).y);
    CHECK(world_pos(up, rig.head()).z < world_pos(flat, rig.head()).z);
    CHECK(world_pos(down, rig.head()).z > world_pos(flat, rig.head()).z);
    // Root/Splitter (index 2) stays stationary.
    CHECK(world_pos(up, 2).y == doctest::Approx(world_pos(flat, 2).y));
}

TEST_CASE("all Duel weapons have 3P packs and missing weapon or skin falls back to stock")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack")) {
        MESSAGE("Agent weapon audit requires aimval_import --agents");
        return;
    }
    std::set<std::string, std::less<>> available;
    for (const auto& entry : fs::directory_iterator(content)) {
        const auto name = entry.path().stem().string();
        if (entry.path().extension() == ".pack" && name.starts_with("weapon-")) {
            available.insert(name.substr(7));
        }
    }
    const Rig rig(content / "rig.pack");
    const auto duels = av::read_json(fs::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/duels.json");
    for (const auto& tier : duels.at("loadouts")) {
        for (const auto& w : tier.at("weapons")) {
            const auto id = w.get<std::string>();
            INFO("Duel weapon ", id);
            CHECK(available.contains(id));
            CHECK(resolve_weapon_pack(available, id, id) == id);
            CHECK_FALSE(rig.weapon(content / ("weapon-" + id + ".pack")).empty());
        }
    }
    CHECK(resolve_weapon_pack(available, "prelude-chaos-vandal-blue", "vandal") == "vandal");
    CHECK(resolve_weapon_pack(available, "prelude-chaos-vandal-blue") == "vandal");
    CHECK(resolve_weapon_pack(available, "melee", "classic") == "classic");
    CHECK(resolve_weapon_pack(available, "melee") == "vandal");
    CHECK(resolve_weapon_pack(available, "", "").empty());
}

TEST_CASE("KAY/O face config loads and atlas UV math maps frames to grid cells")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto config = load_kayo_face_config(root);
    CHECK(config.columns == 8);
    CHECK(config.rows == 4);
    CHECK(config.glitch_hz == doctest::Approx(10.f));
    CHECK(config.glitch_uv_scale == doctest::Approx(0.015f));
    CHECK(find_kayo_face_atlas(root, config.atlas_path).has_value());

    const auto uv0 = face_frame_uv(0, config.columns, config.rows);
    CHECK(uv0.x == doctest::Approx(0.f));
    CHECK(uv0.y == doctest::Approx(0.f));

    const auto uv9 = face_frame_uv(9, config.columns, config.rows);
    CHECK(uv9.x == doctest::Approx(1.f / 8.f));
    CHECK(uv9.y == doctest::Approx(1.f / 4.f));

    const auto uv31 = face_frame_uv(31, config.columns, config.rows);
    CHECK(uv31.x == doctest::Approx(7.f / 8.f));
    CHECK(uv31.y == doctest::Approx(3.f / 4.f));

    const auto& idle = config.state(FaceState::idle);
    CHECK(face_frame_index(idle, 0.0) == idle.start_frame);
    CHECK(face_frame_index(idle, 1.0 / idle.fps) == idle.start_frame + 1);
    const auto& death = config.state(FaceState::death);
    CHECK(face_frame_index(death, 10.0) == death.start_frame + death.frame_count - 1);

    const auto g0 = face_glitch_uv(idle, config.glitch_hz, config.glitch_uv_scale, 0.01, 1);
    const auto g1 = face_glitch_uv(idle, config.glitch_hz, config.glitch_uv_scale, 0.05, 1);
    const auto g2 = face_glitch_uv(idle, config.glitch_hz, config.glitch_uv_scale, 0.11, 1);
    CHECK(g0.x == doctest::Approx(g1.x));
    CHECK(g0.y == doctest::Approx(g1.y));
    CHECK((g0.x != g2.x || g0.y != g2.y));
}

TEST_CASE("KAY/O face state machine transitions across idle, fire, ADS, hit react and death")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto config = load_kayo_face_config(root);
    FaceRuntime rt;

    CHECK(step_face_state(rt, config, 1.00, 1, false, false, false, false) == FaceState::idle);
    CHECK(step_face_state(rt, config, 1.10, 1, true, false, false, false) == FaceState::ads);
    CHECK(step_face_state(rt, config, 1.20, 1, true, true, false, false) == FaceState::fire);
    CHECK(step_face_state(rt, config, 1.40, 1, true, false, false, false) == FaceState::fire);
    CHECK(step_face_state(rt, config, 1.56, 1, true, false, false, false) == FaceState::ads);

    CHECK(step_face_state(rt, config, 1.60, 1, true, false, true, false) == FaceState::hit_react);
    CHECK(step_face_state(rt, config, 1.75, 1, true, false, false, false) == FaceState::hit_react);
    CHECK(step_face_state(rt, config, 1.81, 1, false, false, false, false) == FaceState::idle);

    CHECK(step_face_state(rt, config, 2.00, 1, false, true, true, true) == FaceState::death);
    CHECK(step_face_state(rt, config, 2.50, 1, false, false, false, true) == FaceState::death);

    // New round (born changes) resets state back to idle.
    CHECK(step_face_state(rt, config, 3.00, 2, false, false, false, false) == FaceState::idle);
}

TEST_CASE("KAY/O face supports separate flipbooks for ADS fire and hides on death")
{
    using namespace av::agents;
    const auto file = std::filesystem::temp_directory_path() / "aimval-face-state-test.json";
    const auto state = nlohmann::json{{"startFrame", 0}, {"frameCount", 6}, {"fps", 12},
        {"loop", true}, {"atlas", "idle.png"}, {"columns", 3}, {"rows", 2}, {"holdSeconds", .3}};
    auto states = nlohmann::json{{"idle", state}, {"fire", state}, {"ads", state},
        {"ads_fire", state}, {"hit_react", state}, {"death", state}};
    states["ads_fire"]["atlas"] = "scoped-fire.png";
    states["death"]["visible"] = false;
    {
        std::ofstream output(file);
        output << nlohmann::json{{"mesh", "visor.glb"}, {"localOffset", {0, -4.5, 11}},
            {"localRotationDeg", {0, 0, 0}}, {"states", states}};
    }
    const auto config = read_kayo_face_config(file);
    std::filesystem::remove(file);
    CHECK(config.state(FaceState::idle).columns == 3);
    CHECK(config.state(FaceState::idle).rows == 2);
    CHECK(config.state(FaceState::ads_fire).atlas_path == "scoped-fire.png");
    CHECK_FALSE(config.state(FaceState::death).visible);
    FaceRuntime runtime;
    CHECK(step_face_state(runtime, config, 0, 1, true, true, false, false) == FaceState::ads_fire);
    CHECK(step_face_state(runtime, config, 1, 1, false, true, false, false) == FaceState::fire);
    CHECK(step_face_state(runtime, config, 2, 1, false, false, false, true) == FaceState::death);
}
