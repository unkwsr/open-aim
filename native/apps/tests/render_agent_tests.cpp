#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "agents/agent_data.hpp"
#include "agents/agent_motion.hpp"
#include "agents/bandit_reload_exit.hpp"
#include "agents/agent_renderer.hpp"
#include "agents/kayo_face.hpp"
#include "agents/kayo_tints.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/assets/pack.hpp"
#include "av/sim/drill_body.hpp"

#include <doctest/doctest.h>
#include <d3dcompiler.h>
#include <glm/geometric.hpp>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <wrl/client.h>

TEST_CASE("A stationary sample blends the legs without setting the stride clock")
{
    using namespace av::agents;
    const auto loco = Locomotion::load(std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/agents/bot-locomotion.json");
    REQUIRE(loco.has_value());
    constexpr auto legs = Locomotion::Layer::legs;
    auto idle = loco->weights(legs, {0, 0}, 0);
    REQUIRE_FALSE(idle.empty());
    CHECK(loco->cycle_rate(legs, idle) == 0.);
    auto moving = loco->weights(legs, {0, 297}, 0);
    const auto stride = loco->cycle_rate(legs, moving);
    REQUIRE(stride > 0.);
    for (auto& sample : moving) sample.weight *= .5f;
    for (auto sample : idle) { sample.weight *= .5f; moving.push_back(sample); }
    CHECK(loco->cycle_rate(legs, moving) == doctest::Approx(stride));
}

TEST_CASE("Finishing a crouched reload releases only the spine into the live pose")
{
    using namespace av::agents;
    const std::array<std::string, 4> names{"Pelvis", "L_Hand", "Spine4", "Spine1"};
    ReloadPosture blend;
    blend.bind(names);
    Pose reload{}, crouch{};
    reload.joints[0].translation.x = 100.f;
    reload.joints[1].translation.x = 50.f;
    reload.joints[2].rotation = glm::angleAxis(.4f, glm::vec3(1, 0, 0));
    reload.joints[3].translation.x = 8.f;
    blend.capture(reload, 2.);
    auto pose = crouch;
    blend.release(pose, 2.);
    CHECK(pose.joints[3].translation.x == 8.f);
    CHECK(pose.joints[0].translation.x == 0.f);
    CHECK(pose.joints[1].translation.x == 0.f);
    pose = crouch;
    blend.release(pose, 2.06);
    CHECK(pose.joints[3].translation.x == doctest::Approx(4.f));
    CHECK(glm::angle(pose.joints[2].rotation) == doctest::Approx(.2f));
    pose = crouch;
    blend.release(pose, 2.13);
    CHECK(pose.joints[3].translation.x == 0.f);
    blend.capture(reload, 3.);
    blend.reset(); // a new action has priority over the release
    blend.release(pose, 3.01);
    CHECK(pose.joints[3].translation.x == 0.f);
}

TEST_CASE("Standing upper actions carry the weapon's crouch pose without rotating a wrist")
{
    using namespace av::agents;
    const std::array<std::string, 5> names{"Splitter", "Spine1", "Neck", "R_Hand", "R_WeaponPoint"};
    Pose stand{}, low{}, reload{};
    stand.joints[1].rotation = glm::angleAxis(.32f, glm::vec3(0, 0, 1));
    low.joints[1].rotation = -glm::angleAxis(.7f, glm::vec3(1, 0, 0)) * stand.joints[1].rotation;
    low.joints[2].rotation = glm::angleAxis(-.5f, glm::vec3(0, 1, 0));
    low.joints[1].translation.z = 2.f;
    low.joints[3].translation.x = 11.f;
    reload.joints[1].rotation = glm::angleAxis(.15f, glm::vec3(0, 0, 1));
    reload.joints[4].translation.x = 7.f;
    ReloadPosture posture;
    posture.bind(names);
    posture.bases(stand, low);
    auto adjusted = reload;
    posture.apply(adjusted, 1.f);
    CHECK(std::abs(glm::dot(adjusted.joints[1].rotation,
                            glm::angleAxis(.7f, glm::vec3(1, 0, 0)) * reload.joints[1].rotation)) ==
          doctest::Approx(1.f));
    CHECK(adjusted.joints[1].translation.z == 2.f);
    CHECK(adjusted.joints[3].translation.x == 0.f);
    CHECK(adjusted.joints[4].translation.x == 7.f);
    CHECK(adjusted.joints[0].translation == reload.joints[0].translation);
    for (int hz : {60, 165}) {
        double now = 0.;
        ReloadPosture gate;
        CHECK(gate.amount(0.f, now) == 0.f);
        float w{};
        for (int i = 0; i < hz / 6; ++i) w = gate.amount(1.f, now += 1. / hz);
        CHECK(w > .95f);
        const float after = gate.amount(0.f, now += 1. / hz);
        CHECK(after < w);
        CHECK(after > .6f);
        CHECK(gate.amount(1.f, now += 1. / hz) > after);
    }
}

TEST_CASE("The camera waist profile is selected only for verified actual meshes")
{
    using namespace av::self_body;
    for (auto look : {"chamber", "cypher", "iso", "jett", "neon", "raze", "reyna", "smonk"}) {
        CHECK(has_waist_profile(look, true));
        CHECK_FALSE(has_waist_profile(look, false)); // unverified stock fallback
    }
    CHECK(has_waist_profile("sova", false));
    CHECK_FALSE(has_waist_profile("sova", true));
    for (auto look : {"kayo", "default", "unknown"}) {
        CHECK_FALSE(has_waist_profile(look, true));
        CHECK_FALSE(has_waist_profile(look, false));
    }
    CHECK(waist_offset(1.f) == 0.f);
    CHECK(waist_offset(-std::numbers::pi_v<float> / 4) == doctest::Approx(0.f));
    CHECK(waist_offset(-62.5f * std::numbers::pi_v<float> / 180.f) == doctest::Approx(.045f));
    CHECK(waist_offset(-89.f * std::numbers::pi_v<float> / 180.f) == doctest::Approx(.09f));
    CHECK(waist_offset(-std::numbers::pi_v<float> / 2) == doctest::Approx(.09f));
}

TEST_CASE("The camera body starts the falling clip at zero without restarting it each tick")
{
    av::self_body::AirClock clock;
    CHECK(clock.sample(true, 0.).phase == 0);
    clock.tick(true, false, 5.f, 1.);
    CHECK(clock.sample(false, 1.1).phase == 1);
    clock.tick(false, false, -.01f, 1.24);
    CHECK(clock.sample(false, 1.24).phase == 2);
    CHECK(clock.sample(false, 1.24).age == 0.);
    clock.tick(false, false, -2.f, 1.30);
    CHECK(clock.sample(false, 1.30).age == doctest::Approx(.06));
    clock.tick(false, true, 0.f, 1.6);
    CHECK(clock.sample(true, 1.6).phase == 3);
    CHECK(clock.sample(true, 1.85).phase == 0);
    clock.tick(true, false, -2.f, 2.); // stepped off a ledge
    CHECK(clock.sample(false, 2.).phase == 2);
    CHECK(clock.sample(false, 2.).age == 0.);
}

TEST_CASE("Agent inertia takes the shortest rotation and clears stale bones after a hitch")
{
    using namespace av::agents;
    Inertializer blend;
    Pose from{}, to{};
    constexpr std::array<unsigned, 2> bones{255, 256};
    from.joints[255].rotation = -to.joints[255].rotation;
    blend.trigger(from, from, .016, to, .12f, bones);
    CHECK_FALSE(blend.active());
    from.joints[255].translation.x = 2.f;
    blend.trigger(from, from, .016, to, .12f, bones);
    REQUIRE(blend.active());
    blend.apply(to, .06, bones);
    CHECK(to.joints[255].translation.x == doctest::Approx(1.));
    blend.apply(to, .25, bones);
    CHECK_FALSE(blend.active());
    CHECK(Inertializer::quintic_decay(-.1f, 400.f, .01f, .12f) == 0.f);
}

TEST_CASE("agent packs fall back to repo content when the launcher pack root has no agents")
{
    namespace fs = std::filesystem;
    struct Environment {
        std::wstring assets = _wgetenv(L"AIMVAL_ASSETS") ? _wgetenv(L"AIMVAL_ASSETS") : L"";
        std::wstring content = _wgetenv(L"AIMVAL_CONTENT") ? _wgetenv(L"AIMVAL_CONTENT") : L"";
        std::wstring packs = _wgetenv(L"AIMVAL_PACK_ROOT") ? _wgetenv(L"AIMVAL_PACK_ROOT") : L"";
        ~Environment() {
            _wputenv_s(L"AIMVAL_ASSETS", assets.c_str());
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
    _wputenv_s(L"AIMVAL_ASSETS", L"");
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
    std::optional<Rig> kayo_rig;
    if (fs::is_regular_file(content / "kayo-rig.pack")) {
        kayo_rig.emplace(content / "kayo-rig.pack");
    }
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
        } else if (file.path().extension() == ".pack" && id != "rig" && id != "kayo-rig") {
            CAPTURE(id);
            if (id == "core-motion") {
                CHECK(Rig(file.path()).same_skeleton(rig));
                continue;
            }
            if (id == "jett-effects") {
                CHECK_FALSE(av::assets::read_pack(file.path()).blobs.empty());
                continue;
            }
            if (id.ends_with("-local")) {
                Rig local(file.path());
                local.map_from(rig);
                const auto mesh = local.mesh(file.path());
                CHECK_FALSE(mesh.vertices.empty());
                CHECK_FALSE(mesh.indices.empty());
                continue;
            }
            const auto& mesh_rig = id == "kayo" && kayo_rig ? *kayo_rig : rig;
            const auto mesh = mesh_rig.mesh(file.path());
            CHECK(mesh.vertices.size() > 0);
            CHECK(mesh.indices.size() > 0);
            CHECK(mesh.albedo.srgb);
            CHECK_FALSE(mesh.orm.srgb);
            if (id == "jett" || id == "sova") {
                const bool waist = av::self_body::has_waist_profile(id, false);
                const auto legs = mesh_rig.self_body_indices(mesh, waist);
                REQUIRE_FALSE(legs.empty());
                CHECK(legs.size() % 3 == 0);
                CHECK(legs.size() < mesh.indices.size());
                if (waist) {
                    // The profile only adds guarded triangles to the second index
                    // range. The full body and its shadow still use the original.
                    const auto previous = mesh_rig.self_body_indices(mesh, false);
                    std::size_t next = 0;
                    for (std::size_t i = 0; i + 2 < legs.size() && next < previous.size(); i += 3)
                        if (std::equal(legs.begin() + i, legs.begin() + i + 3, previous.begin() + next)) next += 3;
                    CHECK(next == previous.size());
                    CHECK(legs.size() >= previous.size());
                }
                float lowest = 200.f;
                for (auto i : legs) {
                    const float z = mesh.vertices[i].position.z;
                    lowest = std::min(lowest, z);
                    CHECK(z <= 163.f);
                }
                CHECK(lowest < 5.f);
            }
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
        for (std::size_t i = 0; i < shapes.size(); ++i) {
            const auto& shape = shapes[i];
            if (shape.zone == av::sim::HitZone::head && bodies.is_skull(i)) {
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
                for (std::size_t i = 0; i < shapes.size(); ++i) {
                    const auto& shape = shapes[i];
                    if (shape.zone == av::sim::HitZone::head && bodies.is_skull(i)) {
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
#include "agents/agent_shader.inc"
    ;
    Microsoft::WRL::ComPtr<ID3DBlob> compiled, errors;
    const auto result = D3DCompile(shader, sizeof(shader) - 1, "Agent shader", nullptr, nullptr,
                                   "ps", "ps_5_0", 0, 0, &compiled, &errors);
    INFO((errors ? static_cast<const char*>(errors->GetBufferPointer()) : ""));
    CHECK(SUCCEEDED(result));

    Microsoft::WRL::ComPtr<ID3DBlob> xray_compiled, xray_errors;
    const auto xray_result = D3DCompile(shader, sizeof(shader) - 1, "Agent shader", nullptr, nullptr,
                                        "ps_xray", "ps_5_0", 0, 0, &xray_compiled, &xray_errors);
    INFO((xray_errors ? static_cast<const char*>(xray_errors->GetBufferPointer()) : ""));
    CHECK(SUCCEEDED(xray_result));
}

TEST_CASE("Agent nextBotXray occlusion and local player shadow on scene depth")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto packs = find_packs(root);
    if (packs.empty() || !fs::is_regular_file(packs / "default.pack") ||
        !fs::is_regular_file(packs / "rig.pack")) {
        MESSAGE("Agent nextBotXray render test requires content/agents/default.pack");
        return;
    }

    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));

    constexpr unsigned size = 128;
    D3D11_TEXTURE2D_DESC color_desc{size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
                                    D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> color_tex, staging_tex, depth_tex;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&color_desc, nullptr, &color_tex)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(color_tex.Get(), nullptr, &rtv)));
    color_desc.Usage = D3D11_USAGE_STAGING;
    color_desc.BindFlags = 0;
    color_desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&color_desc, nullptr, &staging_tex)));

    D3D11_TEXTURE2D_DESC depth_desc{size, size, 1, 1, DXGI_FORMAT_R32_TYPELESS, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE};
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&depth_desc, nullptr, &depth_tex)));
    D3D11_DEPTH_STENCIL_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_D32_FLOAT;
    view.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    REQUIRE(SUCCEEDED(device->CreateDepthStencilView(depth_tex.Get(), &view, &dsv)));

    // Minimal shader to draw an opaque wall covering the left half of the viewport (NDC x in [-1, 0]).
    constexpr char wall_shader[] = R"(
        float4 vs(uint id : SV_VERTEXID) : SV_POSITION {
            const float2 p[6] = {
                float2(-1, -1), float2(-1, 1), float2(0, 1),
                float2(-1, -1), float2(0, 1), float2(0, -1)
            };
            return float4(p[id], 0.1, 1.0);
        }
        float4 ps() : SV_TARGET { return float4(0.05, 0.10, 0.35, 1.0); }
    )";
    Microsoft::WRL::ComPtr<ID3DBlob> wall_vs_blob, wall_ps_blob;
    REQUIRE(SUCCEEDED(D3DCompile(wall_shader, sizeof(wall_shader) - 1, "wall", nullptr, nullptr,
                                 "vs", "vs_5_0", 0, 0, &wall_vs_blob, nullptr)));
    REQUIRE(SUCCEEDED(D3DCompile(wall_shader, sizeof(wall_shader) - 1, "wall", nullptr, nullptr,
                                 "ps", "ps_5_0", 0, 0, &wall_ps_blob, nullptr)));
    Microsoft::WRL::ComPtr<ID3D11VertexShader> wall_vs;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> wall_ps;
    REQUIRE(SUCCEEDED(device->CreateVertexShader(
        wall_vs_blob->GetBufferPointer(), wall_vs_blob->GetBufferSize(), nullptr, &wall_vs)));
    REQUIRE(SUCCEEDED(device->CreatePixelShader(
        wall_ps_blob->GetBufferPointer(), wall_ps_blob->GetBufferSize(), nullptr, &wall_ps)));

    Renderer renderer(device.Get(), root);
    REQUIRE(renderer.available());
    const av::MapCamera camera{{0.f, 1.0f, 3.0f}, 0.f, 0.f};
    const av::MapEnvironment env{};

    const auto read_pixels = [&] {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging_tex.Get(), color_tex.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging_tex.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::vector<unsigned char> pixels(size * size * 4);
        const auto* src = static_cast<const unsigned char*>(mapped.pData);
        for (unsigned y = 0; y < size; ++y) {
            std::memcpy(&pixels[y * size * 4], src + y * mapped.RowPitch, size * 4);
        }
        context->Unmap(staging_tex.Get(), 0);
        return pixels;
    };

    // Isolate the projected shadow from the camera mesh by toggling only the caster.
    // Looking straight down, a constant depth is a flat floor perpendicular to the view.
    const auto floor_frame = [&](bool cast, float depth) {
        const float white[]{1, 1, 1, 1};
        context->ClearRenderTargetView(rtv.Get(), white);
        context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, depth, 0);
        const av::MapCamera above{{0.f, 3.f, 0.f}, 0.f, -1.57f};
        Instance player{};
        player.id = 2;
        player.look = "default";
        player.motion = "stand";
        player.outline = false;
        player.first_person = true;
        player.local_player = cast;
        renderer.draw(context.Get(), rtv.Get(), dsv.Get(), size, size, above, env, false, 1.0,
                      {&player, 1});
        return read_pixels();
    };
    constexpr float floor_depth = (1.f - .1f / 3.f) * 200.f / (200.f - .1f);
    const auto lit = floor_frame(false, floor_depth);
    const auto shaded = floor_frame(true, floor_depth);
    unsigned darker = 0;
    for (std::size_t i = 0; i < lit.size(); i += 4)
        if (lit[i] == 255 && shaded[i] < 245) ++darker;
    CHECK(darker > 0);
    const auto sky = floor_frame(false, 1.f);
    CHECK((sky == floor_frame(true, 1.f)));

    const auto render_frame = [&](bool xray, unsigned outline_color) {
        const float bg[]{0.f, 0.f, 0.f, 1.f};
        context->ClearRenderTargetView(rtv.Get(), bg);
        context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, 1.f, 0);
        ID3D11RenderTargetView* targets[]{rtv.Get()};
        context->OMSetRenderTargets(1, targets, dsv.Get());
        context->OMSetDepthStencilState(nullptr, 0);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        const D3D11_VIEWPORT vp{0.f, 0.f, float(size), float(size), 0.f, 1.f};
        context->RSSetViewports(1, &vp);
        context->RSSetState(nullptr);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(wall_vs.Get(), nullptr, 0);
        context->PSSetShader(wall_ps.Get(), nullptr, 0);
        context->Draw(6, 0);

        Instance bot{};
        bot.id = 1;
        bot.born = 1;
        bot.position = {0.f, 0.f, -1.5f};
        bot.look = "default";
        bot.motion = "stand";
        bot.weapon = "vandal";
        bot.outline = true;
        bot.outline_color = outline_color;
        bot.xray = xray;
        renderer.draw(context.Get(), rtv.Get(), dsv.Get(), size, size, camera, env, false, 1.0,
                      {&bot, 1});

        return read_pixels();
    };

    const auto baseline = render_frame(false, 0);
    const auto red_xray = render_frame(true, 0);
    const auto purple_xray = render_frame(true, 1);

    // Wall color on the occluded left half should remain untouched when xray is off.
    const unsigned char wall_r = baseline[0];
    const unsigned char wall_g = baseline[1];
    const unsigned char wall_b = baseline[2];
    CHECK(wall_b > wall_r);

    bool left_diff_red = false;
    bool left_red_glow = false;
    bool left_purple_glow = false;
    bool right_bot_drawn = false;
    bool right_identical = true;
    for (unsigned y = 0; y < size; ++y) {
        for (unsigned x = 0; x < size; ++x) {
            const std::size_t idx = (y * size + x) * 4;
            if (x < size / 2 - 1) {
                CHECK(baseline[idx] == wall_r);
                CHECK(baseline[idx + 1] == wall_g);
                CHECK(baseline[idx + 2] == wall_b);
                if (red_xray[idx] != wall_r || red_xray[idx + 1] != wall_g ||
                    red_xray[idx + 2] != wall_b) {
                    left_diff_red = true;
                    if (red_xray[idx] > wall_r + 20 && red_xray[idx] > red_xray[idx + 2]) {
                        left_red_glow = true;
                    }
                    if (purple_xray[idx + 2] > purple_xray[idx + 1] + 20 &&
                        purple_xray[idx] > purple_xray[idx + 1] + 10 &&
                        purple_xray[idx + 2] > red_xray[idx + 2]) {
                        left_purple_glow = true;
                    }
                }
            } else if (x > size / 2 + 1) {
                if (baseline[idx] > 0 || baseline[idx + 1] > 0 || baseline[idx + 2] > 0) {
                    right_bot_drawn = true;
                }
                if (red_xray[idx] != baseline[idx] || red_xray[idx + 1] != baseline[idx + 1] ||
                    red_xray[idx + 2] != baseline[idx + 2]) {
                    right_identical = false;
                }
            }
        }
    }
    CHECK(left_diff_red);
    CHECK(left_red_glow);
    CHECK(left_purple_glow);
    CHECK(right_bot_drawn);
    CHECK(right_identical);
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
    const auto layers = av::FileLayers::upward(AV_TEST_SOURCE_ROOT);
    const auto duels = av::read_json(fs::path(AV_TEST_SOURCE_ROOT) / "data/rulesets/duels.json");
    std::vector<std::string> all_duel_weapons;
    for (const auto& tier : duels.at("loadouts")) {
        for (const auto& w : tier.at("weapons")) {
            const auto id = w.get<std::string>();
            all_duel_weapons.push_back(id);
            INFO("Duel weapon ", id);
            std::vector<Mesh> meshes;
            if (const auto file = layers.resolve("content/equipment/weapon-" + id + ".pack")) {
                auto pack = av::assets::read_pack(*file);
                const Rig equipment(pack);
                REQUIRE(equipment.equipment_for(rig, id));
                meshes.push_back(equipment.mesh(std::move(pack)));
                available.insert(id);
            } else {
                REQUIRE(available.contains(id));
                meshes = rig.weapon(content / ("weapon-" + id + ".pack"));
            }
            CHECK(resolve_weapon_pack(available, id, id) == id);
            CHECK_FALSE(meshes.empty());
            if (id == "warden" || id == "bandit") {
                for (const auto& mesh : meshes) {
                    CHECK_FALSE(mesh.vertices.empty());
                    CHECK_FALSE(mesh.indices.empty());
                    REQUIRE_FALSE(mesh.albedo.mips.empty());
                    CHECK(mesh.albedo.mips.front().width > 1);
                }
            }
        }
    }
    const auto pos = [&](std::string_view id) {
        return std::find(all_duel_weapons.begin(), all_duel_weapons.end(), id);
    };
    REQUIRE(pos("bandit") != all_duel_weapons.end());
    REQUIRE(pos("warden") != all_duel_weapons.end());
    CHECK(pos("ghost") < pos("bandit"));
    CHECK(pos("bandit") < pos("sheriff"));
    CHECK(pos("guardian") < pos("warden"));
    CHECK(pos("warden") < pos("phantom"));
    CHECK(pos("phantom") < pos("vandal"));
    CHECK(resolve_weapon_pack(available, "prelude-chaos-vandal-blue", "vandal") ==
          (available.contains("prelude-chaos-vandal-blue") ? "prelude-chaos-vandal-blue" : "vandal"));
    CHECK(resolve_weapon_pack(available, "prelude-chaos-vandal-blue") ==
          (available.contains("prelude-chaos-vandal-blue") ? "prelude-chaos-vandal-blue" : "vandal"));
    CHECK(resolve_weapon_pack(available, "melee", "classic") == "classic");
    CHECK(resolve_weapon_pack(available, "melee") == "vandal");
    CHECK(resolve_weapon_pack(available, "", "").empty());
}

TEST_CASE("remote skin uses its own 3P pack, falls back to stock and carries no VFX")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto repo_agents = fs::path(AV_TEST_SOURCE_ROOT) / "content/agents";
    const auto pack_agents = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    const auto rig_folder = fs::is_regular_file(pack_agents / "rig.pack") ? pack_agents
        : fs::is_regular_file(repo_agents / "rig.pack") ? repo_agents : fs::path{};
    if (rig_folder.empty()) {
        MESSAGE("Agent skin audit requires aimval_import --skins");
        return;
    }
    const auto skin_file = [&](const fs::path& folder) {
        return folder / ("weapon-prelude-chaos-vandal-blue.pack");
    };
    const auto pack_file = fs::is_regular_file(skin_file(pack_agents)) ? skin_file(pack_agents)
        : skin_file(repo_agents);
    std::set<std::string, std::less<>> stock;
    for (const auto* id : {"vandal", "phantom", "classic"}) {
        stock.insert(id);
    }
    constexpr std::string_view skin = "prelude-chaos-vandal-blue";

    // A viewer without the opponent's local pack uses the stock weapon silently.
    CHECK(resolve_skin_pack(stock, skin, "vandal", "vandal") == "vandal");
    CHECK(resolve_skin_pack(stock, skin, "classic", "classic") == "classic");
    CHECK(resolve_skin_pack(stock, "", "vandal", "vandal") == "vandal");

    auto available = stock;
    available.insert(std::string(skin));
    CHECK(resolve_skin_pack(available, skin, "vandal", "vandal") == skin);
    // A skin for another slot never replaces that slot's base weapon.
    CHECK(resolve_skin_pack(available, skin, "classic", "classic") == "classic");

    if (!fs::is_regular_file(pack_file)) {
        MESSAGE("Prelude 3P skin pack is not imported; run aimval_import --skins");
        return;
    }
    const auto pack = av::assets::read_pack(pack_file);
    const auto mesh_blob = std::ranges::find(pack.blobs, "mesh.json", &av::assets::PackedBlob::name);
    REQUIRE(mesh_blob != pack.blobs.end());
    const auto text = std::string_view(reinterpret_cast<const char*>(mesh_blob->bytes.data()),
                                      mesh_blob->bytes.size());
    const auto manifest = nlohmann::json::parse(text);
    REQUIRE(manifest.at("parts").size() == 2);
    CHECK(manifest.at("parts")[0].at("name") == "body");
    CHECK(manifest.at("parts")[1].at("name") == "decal");
    CHECK(manifest.at("parts")[1].at("alphaCutoff").get<float>() > 0.f);
    for (const auto& part : manifest.at("parts")) {
        const auto name = part.at("name").get<std::string>();
        CHECK(name.find("emissive") == std::string::npos);
        CHECK(name.find("vfx") == std::string::npos);
    }
    for (const auto& blob : pack.blobs) {
        CHECK(blob.name.find("vfx") == std::string::npos);
        CHECK(blob.name.find("emissive") == std::string::npos);
        CHECK(blob.name.find("audio") == std::string::npos);
        CHECK(blob.name.find("muzzle") == std::string::npos);
        CHECK(blob.name.find("tracer") == std::string::npos);
    }
    const Rig rig(rig_folder / "rig.pack");
    const auto parts = rig.weapon(pack_file);
    REQUIRE(parts.size() == 2);
    CHECK(parts[0].alpha_cutoff == 0.f);
    CHECK_FALSE(parts[0].double_sided);
    CHECK(parts[1].alpha_cutoff == doctest::Approx(.3333f));
    CHECK(parts[1].double_sided);
    CHECK(parts[0].vertices.size() == 13247);
    CHECK(parts[1].vertices.size() == 112);
}

TEST_CASE("melee follows the visible 3P weapon pack into the armed gait clip")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack")) {
        MESSAGE("Agent melee alignment test requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    const std::set<std::string, std::less<>> weapons{"vandal", "classic"};
    // A melee slot with no knife pack draws the stock rifle, so the clip must stay armed.
    const auto drawn = resolve_weapon_pack(weapons, "melee", {});
    REQUIRE(drawn == "vandal");
    GaitState armed;
    CHECK(advance_gait(armed, {0, 0, 0}, {0, 0, 0}, true, true, 0, 0,
        "stand", drawn, false, true, 1, 1, 1.0, rig) == "stand:vandal");
    // A real melee pack keeps the unarmed clip.
    const std::set<std::string, std::less<>> knife_available{"vandal", "melee"};
    REQUIRE(resolve_weapon_pack(knife_available, "melee", {}) == "melee");
    GaitState unarmed;
    CHECK(advance_gait(unarmed, {0, 0, 0}, {0, 0, 0}, true, true, 0, 0,
        "stand", "melee", false, true, 1, 1, 1.0, rig) == "stand");
}

TEST_CASE("local KAY/O pack loads on the runtime rig and carries a team mask")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    const auto local = fs::path(AV_TEST_SOURCE_ROOT) / "assets-local/content/agents/kayo.pack";
    if (!fs::is_regular_file(local)) {
        MESSAGE("Extracted mesh check requires aimval_import --agent-rig");
        return;
    }
    const auto rig = Rig(content / "rig.pack");
    const auto kayo_pack = av::assets::read_pack(local);
    const auto parse_blob = [](const std::vector<std::byte>& bytes) {
        const auto* text = reinterpret_cast<const char*>(bytes.data());
        return nlohmann::json::parse(text, text + bytes.size());
    };
    const auto mesh_blob = std::ranges::find(kayo_pack.blobs, "mesh.json", &av::assets::PackedBlob::name);
    REQUIRE(mesh_blob != kayo_pack.blobs.end());
    const auto description = parse_blob(mesh_blob->bytes);
    if (!description.contains("mask")) {
        MESSAGE("Staged kayo.pack is the upstream mesh without a tint mask");
        return;
    }
    const auto mesh = rig.mesh(local);
    CHECK(mesh.vertices.size() > 8000);
    CHECK_FALSE(mesh.mask.mips.empty());
    CHECK(mesh.mask.mips.front().width > 1);
    CHECK(mesh.mask.mips.front().height > 1);
    CHECK(mesh.inverse_bind.size() <= max_bones);
}

TEST_CASE("KAY/O face config loads and atlas UV math maps frames to grid cells")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto config = load_kayo_face_config(root);
    CHECK(config.columns == 8);
    CHECK(config.rows == 4);
    CHECK(config.visor_uv_seed.x == doctest::Approx(0.806f));
    CHECK(config.visor_uv_seed.y == doctest::Approx(0.4165f));
    CHECK(config.visor_triangles == 67);
    CHECK(config.visor_vertices == 44);
    CHECK(config.sphere_center.x == doctest::Approx(0.f));
    CHECK(config.sphere_center.y == doctest::Approx(-4.97f));
    CHECK(config.sphere_center.z == doctest::Approx(6.78f));
    CHECK(config.sphere_radius == doctest::Approx(9.35f));
    CHECK(config.face_arc.x == doctest::Approx(13.5f));
    CHECK(config.face_arc.y == doctest::Approx(10.0f));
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

TEST_CASE("KAY/O face visor projection extracts 67-triangle island and maps spherical UVs")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const fs::path root = AV_TEST_SOURCE_ROOT;
    const auto content = find_packs(root);
    if (content.empty() || !fs::is_regular_file(content / "kayo.pack")) {
        MESSAGE("KAY/O visor projection requires content/agents/kayo.pack");
        return;
    }
    const Rig rig(content / "rig.pack");
    const auto mesh = rig.mesh(content / "kayo.pack");
    const auto config = load_kayo_face_config(root);
    const auto visor = build_visor_face(mesh, rig.head(), config);
    REQUIRE(visor.has_value());
    CHECK(visor->indices.size() == 67u * 3u);
    CHECK(visor->vertices.size() == 44u);

    const glm::vec3 target(0.f, -5.0f, 6.78f + 9.35f);
    std::size_t nearest = 0;
    float best_d2 = 1e9f;
    float min_x = 1e9f, max_x = -1e9f, min_y = 1e9f, max_y = -1e9f;
    std::size_t left_most = 0, right_most = 0, top_most = 0, bottom_most = 0;
    for (std::size_t i = 0; i < visor->vertices.size(); ++i) {
        const auto& v = visor->vertices[i];
        float hw = 0.f;
        for (std::size_t k = 0; k < 4; ++k) {
            if (v.joints[k] == rig.head()) {
                hw += v.weights[k];
            }
        }
        CHECK(hw == doctest::Approx(1.f).epsilon(0.01f));
        const glm::vec3 local =
            glm::vec3(mesh.inverse_bind[rig.head()] * glm::vec4(v.position, 1.f));
        const glm::vec3 delta = local - target;
        const float d2 = glm::dot(delta, delta);
        if (d2 < best_d2) {
            best_d2 = d2;
            nearest = i;
        }
        if (local.x < min_x) { min_x = local.x; left_most = i; }
        if (local.x > max_x) { max_x = local.x; right_most = i; }
        if (local.y < min_y) { min_y = local.y; top_most = i; }
        if (local.y > max_y) { max_y = local.y; bottom_most = i; }
    }
    CHECK(visor->vertices[nearest].uv.x == doctest::Approx(0.5f).epsilon(0.05f));
    CHECK(visor->vertices[nearest].uv.y == doctest::Approx(0.5f).epsilon(0.05f));
    CHECK(visor->vertices[right_most].uv.x > visor->vertices[left_most].uv.x);
    CHECK(visor->vertices[bottom_most].uv.y > visor->vertices[top_most].uv.y);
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

TEST_CASE("Third-person weapon muzzle sits at the barrel tip, well away from the neck")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto content = av::pack_root(AV_TEST_SOURCE_ROOT) / "agents";
    if (!fs::is_regular_file(content / "rig.pack") ||
        !fs::is_regular_file(content / "weapon-vandal.pack")) {
        MESSAGE("Muzzle check requires aimval_import --agents");
        return;
    }
    const Rig rig(content / "rig.pack");
    const auto parts = rig.weapon(content / "weapon-vandal.pack");
    const auto muzzle = weapon_muzzle(parts);
    REQUIRE(muzzle);

    const auto pose = rig.pose(rig.clip("stand", true, false), 0., 0.f);
    std::array<glm::mat4, max_bones> matrices{};
    rig.matrices(pose, matrices);
    const auto model = stage({}, 0, 1, pose.ground);
    const auto world = glm::vec3(model * matrices[rig.weapon_bone()] * glm::vec4(*muzzle, 1));
    const auto grip = glm::vec3((model * matrices[rig.weapon_bone()])[3]);
    const auto neck = glm::vec3((model * matrices[rig.head()])[3]);
    INFO("muzzle ", world.x, " ", world.y, " ", world.z, " grip ", grip.x, " ", grip.y, " ", grip.z,
         " head ", neck.x, " ", neck.y, " ", neck.z);
    // A Vandal barrel tip is 0.4 to 1.0 m from the grip and at least 0.4 m from the head joint.
    CHECK(glm::distance(world, grip) > .4f);
    CHECK(glm::distance(world, grip) < 1.0f);
    CHECK(glm::distance(world, neck) > .4f);
    // Actor space is +Z forward: the muzzle is in front of the body.
    CHECK(world.z > .3f);
}

// bot-locomotion-v1: VALORANT leg blendspace. The planted foot must slide back at the actor's speed and
// opposite to its direction, diagonals included, or bots read as floating.
TEST_CASE("bot locomotion legs plant the feet at the actor's speed and direction")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto folder = find_packs(AV_TEST_SOURCE_ROOT);
    const auto data = fs::path(AV_TEST_SOURCE_ROOT) / "data/agents/bot-locomotion.json";
    if (folder.empty() || !fs::is_regular_file(data)) {
        MESSAGE("Bot locomotion check requires the agent packs and data/agents/bot-locomotion.json");
        return;
    }
    const Rig rig(folder / "rig.pack");
    const auto loco = Locomotion::load(data);
    REQUIRE(loco);
    CHECK(loco->clip_count(Locomotion::Layer::legs) > 40);
    CHECK(loco->clip_count(Locomotion::Layer::upper) > 20);
    const auto base = rig.pose(rig.clip("run", true, false), 0, 0);
    struct Case { glm::vec2 local; float crouch; };
    for (const auto& c : {Case{{0, 540}, 0}, Case{{540, 0}, 0}, Case{{-382, 382}, 0}, Case{{382, -382}, 0},
                          Case{{0, -540}, 0}, Case{{0, 297}, 0}, Case{{210, 210}, 0}, Case{{0, 162}, 1}}) {
        const auto weights = loco->weights(Locomotion::Layer::legs, c.local, c.crouch);
        float total = 0;
        for (const auto& w : weights) total += w.weight;
        CHECK(total == doctest::Approx(1).epsilon(.001));
        const double rate = loco->cycle_rate(Locomotion::Layer::legs, weights);
        REQUIRE(rate > 0);
        // Track every joint over one cycle; the planted foot is the lowest swinging bone near its lowest point.
        const int n = 240;
        std::vector<std::array<glm::vec3, max_bones>> at(n + 1);
        for (int i = 0; i <= n; ++i) {
            auto pose = base;
            loco->apply(Locomotion::Layer::legs, pose, rig.animated(), weights, double(i) / n, 1);
            std::array<glm::mat4, max_bones> m{};
            rig.matrices(pose, m);
            const auto model = stage({0, 0, 0}, 0, 1, pose.ground);
            for (unsigned b = 0; b < max_bones; ++b) at[i][b] = glm::vec3(model * m[b] * glm::vec4(0, 0, 0, 1));
        }
        const double cycle = 1 / rate;
        glm::vec2 travel{};
        double stance = 0;
        for (unsigned b = 0; b < max_bones; ++b) {
            float lo = 1e9f, hi = -1e9f;
            for (int i = 0; i <= n; ++i) { lo = std::min(lo, at[i][b].y); hi = std::max(hi, at[i][b].y); }
            if (!(hi - lo > .06f && lo < .12f && lo > -1.f)) continue;
            for (int i = 0; i < n; ++i) {
                if (at[i][b].y > lo + .025f) continue;
                const auto d = at[i + 1][b] - at[i][b];
                travel += glm::vec2(d.x, d.z);
                stance += cycle / n;
            }
        }
        REQUIRE(stance > 0);
        // Actor space: +Z forward, -X right. Foot velocity points backward from the motion.
        const glm::vec2 foot = travel / float(stance);
        const glm::vec2 motion_world{-c.local.x / 100.f, c.local.y / 100.f};
        const float speed = glm::length(motion_world);
        const float foot_speed = glm::length(foot);
        const float cosine = glm::dot(-foot, motion_world) / std::max(1e-4f, foot_speed * speed);
        MESSAGE("local " << c.local.x << "," << c.local.y << " crouch " << c.crouch << " clips " << weights.size()
                << " foot " << foot_speed << " m/s vs " << speed << " m/s, direction cos " << cosine);
        CHECK(cosine > .94f);                             // within ~20 degrees
        CHECK(foot_speed == doctest::Approx(speed).epsilon(.3));
    }
}

// bot-locomotion-v4: VALORANT's Movement state (TP_Core_AnimGraph_v2): the torso keeps the Vandal's still UB pose
// facing in component space (no hip twist), only the gun bone sways, and both hands keep their grip on the gun.
TEST_CASE("bot locomotion upper body holds the still pose, sways the gun and keeps the hands on it")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto folder = find_packs(AV_TEST_SOURCE_ROOT);
    const auto data = fs::path(AV_TEST_SOURCE_ROOT) / "data/agents/bot-locomotion.json";
    if (folder.empty() || !fs::is_regular_file(data)) {
        MESSAGE("Bot locomotion check requires the agent packs and data/agents/bot-locomotion.json");
        return;
    }
    const Rig rig(folder / "rig.pack");
    const auto loco = Locomotion::load(data);
    REQUIRE(loco);
    REQUIRE(loco->has_upper_body());
    std::ifstream in(data, std::ios::binary);
    const auto doc = nlohmann::json::parse(in);
    const auto bone = [&](const char* name) { return rig.animated()[doc.at("ub").at("bones").at(name).get<unsigned>()]; };
    const auto spine1 = bone("Spine1");
    using Layer = Locomotion::Layer;
    const auto base = rig.pose(rig.clip("run", true, false), 0, 0);
    const auto matrices = [&](const Pose& pose) {
        std::array<glm::mat4, max_bones> m{};
        rig.matrices(pose, m);
        return m;
    };
    const auto at = [](const std::array<glm::mat4, max_bones>& m, unsigned b) { return glm::vec3(m[b][3]); };
    // Each hand's grip on the gun (hand in MasterWeapon space) in the still pose, IK off.
    const auto grip = [&](float crouch) {
        auto pose = base;
        loco->upper_body(pose, rig.parents(), rig.animated(), loco->weights(Layer::upper, {0, 0}, crouch), 0, crouch, 1, false);
        const auto m = matrices(pose);
        const auto weapon = glm::inverse(m[bone("MasterWeapon")]);
        return std::array<glm::mat4, 2>{weapon * m[bone("R_Hand")], weapon * m[bone("L_Hand")]};
    };
    for (const auto local : {glm::vec2{0, 540}, glm::vec2{540, 0}, glm::vec2{-382, 382}, glm::vec2{0, -540},
                             glm::vec2{0, 297}, glm::vec2{0, 162}}) {
        const float crouch = local.y == 162 ? 1.f : 0.f;
        const auto legs = loco->weights(Layer::legs, local, crouch);
        const auto upper = loco->weights(Layer::upper, local, crouch);
        const auto held = grip(crouch);
        float head_lo = 1e9f, head_hi = -1e9f, hand_err = 0, hand_turn = 0, twist = 0, gun_lo = 1e9f, gun_hi = -1e9f;
        glm::mat3 first{};
        for (int i = 0; i < 60; ++i) {
            auto pose = base;
            loco->apply(Layer::legs, pose, rig.animated(), legs, i / 60.0, 1);
            loco->upper_body(pose, rig.parents(), rig.animated(), upper, i / 60.0, crouch, 1);
            const auto m = matrices(pose);
            const auto head = at(m, rig.head());
            head_lo = std::min(head_lo, head.y);
            head_hi = std::max(head_hi, head.y);
            const auto weapon = glm::inverse(m[bone("MasterWeapon")]);
            for (int h = 0; h < 2; ++h) {
                const auto now = weapon * m[bone(h ? "L_Hand" : "R_Hand")];
                hand_err = std::max(hand_err, glm::length(glm::vec3(now[3] - held[h][3])));
                for (int axis = 0; axis < 3; ++axis) {
                    const float c = glm::dot(glm::normalize(glm::vec3(now[axis])), glm::normalize(glm::vec3(held[h][axis])));
                    hand_turn = std::max(hand_turn, std::acos(std::clamp(c, -1.f, 1.f)) * 57.2958f);
                }
            }
            const glm::mat3 r(m[spine1]);
            if (i == 0) first = r;
            const float c = (glm::dot(glm::normalize(r[0]), glm::normalize(first[0])) +
                             glm::dot(glm::normalize(r[1]), glm::normalize(first[1])) +
                             glm::dot(glm::normalize(r[2]), glm::normalize(first[2])) - 1) / 2;
            twist = std::max(twist, std::acos(std::clamp(c, -1.f, 1.f)) * 57.2958f);
            const auto gun = at(m, bone("MasterWeaponAim")) - at(m, spine1);
            gun_lo = std::min(gun_lo, gun.y);
            gun_hi = std::max(gun_hi, gun.y);
        }
        MESSAGE("local " << local.x << "," << local.y << " crouch " << crouch << ": head bob " << (head_hi - head_lo)
                << " cm, torso turn " << twist << " deg, gun sway vs torso " << (gun_hi - gun_lo)
                << " cm, hands off their grip max " << hand_err << " cm / " << hand_turn << " deg");
        CHECK(twist < .5f);                    // Spine1 keeps one component-space facing over the stride
        CHECK(hand_err < .5f);                 // hands keep the still pose's grip on the gun (rig units: cm)
        CHECK(hand_turn < 1.f);
        // Running and crouch-walking sway the gun against the torso; VALORANT's walk additive
        // (TP_Core_WalkAddN_UB) leaves MasterWeaponAim still, so walking does not.
        if (glm::length(local) > 500 || crouch > 0) CHECK(gun_hi - gun_lo > .2f);
        CHECK(gun_hi - gun_lo < 6.f);
        CHECK(head_hi - head_lo > (crouch > 0 ? .3f : 1.f)); // the legs' Splitter bob carries the torso
    }
}

// bot-blend-in-v6: VALORANT's blend timings come from the export, and UE's blendspace input filter and weight
// speed behave as in the engine (cubic window 0.368 s, legs 7.5 weight/s).
TEST_CASE("bot locomotion blends in with VALORANT's timings")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    const auto data = fs::path(AV_TEST_SOURCE_ROOT) / "data/agents/bot-locomotion.json";
    if (!fs::is_regular_file(data)) {
        MESSAGE("Bot blend-in check requires data/agents/bot-locomotion.json");
        return;
    }
    const auto loco = Locomotion::load(data);
    REQUIRE(loco);
    using Layer = Locomotion::Layer;
    CHECK(loco->blend().enter == doctest::Approx(.2f));
    CHECK(loco->blend().exit == doctest::Approx(.075f));
    CHECK(loco->blend().reset_on_enter);
    const auto& legs = loco->smoothing(Layer::legs, false);
    CHECK(legs.time[0] == doctest::Approx(.3684f).epsilon(.01));
    CHECK(legs.type[0] == 2);
    CHECK(legs.weight_speed == doctest::Approx(7.5f));
    CHECK(loco->smoothing(Layer::upper, false).time[0] == 0);
    CHECK(loco->smoothing(Layer::legs, true).time[1] == doctest::Approx(.1f));

    // Step 0 -> 540 cm/s forward at 120 Hz: the cubic window favours new input, so it reaches the step well
    // before 0.368 s and exactly at it.
    BlendFilter filter;
    float at_100ms = 0, at_368ms = 0;
    for (int i = 0; i <= 60; ++i) {
        const double t = i / 120.0;
        const auto out = filter.update(t, i == 0 ? glm::vec2{0, 0} : glm::vec2{0, 540}, legs);
        if (i == 12) at_100ms = out.y;
        if (i == 45) at_368ms = out.y;
    }
    MESSAGE("filtered forward input after 0.1 s " << at_100ms << " cm/s, after 0.375 s " << at_368ms);
    CHECK(at_100ms > 400);
    CHECK(at_100ms < 540);
    CHECK(at_368ms == doctest::Approx(540));

    // Weights: switching run N -> run E moves each sample at most 7.5 per second, then normalizes (UE), so the
    // switch takes about 0.1 s instead of snapping.
    SampleWeights weights;
    const auto north = loco->set_weights(Layer::legs, false, {0, 540});
    const auto east = loco->set_weights(Layer::legs, false, {540, 0});
    weights.update(north, legs.weight_speed, 1 / 120.0);
    float east_weight = 0;
    for (int i = 0; i < 6; ++i) {
        east_weight = 0;
        for (const auto& w : weights.update(east, legs.weight_speed, 1 / 120.0)) {
            if (std::ranges::find(east, w.clip, &LocomotionWeight::clip) != east.end()) east_weight += w.weight;
        }
    }
    MESSAGE("run N -> E: east weight after 50 ms " << east_weight);
    CHECK(east_weight > .3f);
    CHECK(east_weight < .9f);
}

TEST_CASE("Bandit third-person reload settles into idle without shortening its visual clock")
{
    using namespace av::agents;
    constexpr double duration = 1.5;
    CHECK(bandit_reload_exit_weight(duration - 1.304) == doctest::Approx(1));
    CHECK(bandit_reload_exit_weight(.085) == doctest::Approx(1));
    CHECK(bandit_reload_exit_weight(.0425) == doctest::Approx(.5));
    CHECK(bandit_reload_exit_weight(0) == 0);
    const auto path = std::filesystem::path(AV_TEST_SOURCE_ROOT) /
        "assets-local/content/equipment/weapon-bandit.pack";
    if (!std::filesystem::is_regular_file(path)) return;
    const Rig rig(path);
    REQUIRE(rig.has_clip("TP_reload"));
    REQUIRE(rig.has_clip("GN_reload"));
    REQUIRE(rig.reload_time() == doctest::Approx(duration));
    const auto names = rig.names();
    const auto joint = [&](std::string_view name) {
        const auto it = std::ranges::find(names, name);
        REQUIRE(it != names.end());
        return static_cast<unsigned>(it - names.begin());
    };
    const auto hand = joint("L_Hand"), right = joint("R_Hand"), socket = joint("R_WeaponPoint");
    const auto length = rig.duration("TP_reload");
    auto idle = rig.rest();
    rig.overlay(idle, "TP_idle", 0, Rig::Layer::upper, true);
    std::array<glm::mat4, max_bones> rest{};
    rig.matrices(idle, rest);
    for (const int hz : {60, 165}) {
        // The last rendered frame still belongs to the unchanged 1.5s gameplay span.
        const auto age = (std::ceil(duration * hz) - 1.) / hz;
        const double phase = age / duration;
        auto raw = idle;
        rig.overlay(raw, "TP_reload", phase * length, Rig::Layer::upper);
        auto settled = rig.blend(idle, raw, bandit_reload_exit_weight(duration - age));
        std::array<glm::mat4, max_bones> before{}, after{};
        rig.matrices(raw, before);
        rig.matrices(settled, after);
        for (const auto i : {hand, right, socket}) {
            const auto prior = glm::length(glm::vec3(before[i][3] - rest[i][3]));
            const auto next = glm::length(glm::vec3(after[i][3] - rest[i][3]));
            CAPTURE(hz); CAPTURE(i);
            CHECK(std::isfinite(next));
            CHECK(prior > 1.f); // the authored final pose alone has a visible mismatch
            CHECK(next < .6f);
            CHECK(next < prior * .18f);
        }
    }
}

TEST_CASE("Crouching through a reload carries both hands in the same grip frame")
{
    using namespace av::agents;
    const auto dir = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "assets-local/content/equipment";
    for (auto file : {"weapon-outlaw.pack", "weapon-classic.pack"}) {
        const auto path = dir / file;
        if (!std::filesystem::is_regular_file(path)) { MESSAGE("Local rig not staged: " << file); continue; }
        const Rig rig(path);
        REQUIRE(rig.has_clip("TP_reload"));
        const auto names = rig.names();
        const auto joint = [&](std::string_view n) {
            return unsigned(std::ranges::find(names, n) - names.begin());
        };
        const auto hand = joint("L_Hand"), socket = joint("R_WeaponPoint");
        REQUIRE(hand < names.size());
        REQUIRE(socket < names.size());
        using Palette = std::array<glm::mat4, max_bones>;
        const auto sample = [&](std::string_view clip, double t) {
            auto pose = rig.rest();
            rig.overlay(pose, clip, t, Rig::Layer::upper);
            return pose;
        };
        Palette stand{}, low{};
        rig.matrices(sample("TP_idle", 0.), stand);
        rig.matrices(sample("TP_crouch", 0.), low);
        const auto rotation = [](const glm::mat4& m) { return glm::normalize(glm::quat_cast(glm::mat3(m))); };
        auto delta = glm::normalize(rotation(low[socket]) * glm::inverse(rotation(stand[socket])));
        if (delta.w < 0.f) delta = -delta;
        ReloadPosture posture;
        posture.prepare(rig);
        for (auto phase : {.1, .5, .95}) for (float weight : {.25f, .5f, 1.f}) {
            INFO(file, " phase ", phase, " weight ", weight);
            auto pose = sample("TP_reload", phase * rig.duration("TP_reload"));
            Palette before{}, after{};
            rig.matrices(pose, before);
            posture.apply(pose, weight);
            rig.matrices(pose, after);
            const auto rel_before = glm::inverse(before[socket]) * before[hand];
            const auto rel_after = glm::inverse(after[socket]) * after[hand];
            CHECK(glm::length(glm::vec3(rel_after[3] - rel_before[3])) < .01f);
            CHECK(std::abs(glm::dot(rotation(rel_before), rotation(rel_after))) > .99999f);
            const auto want = glm::slerp(glm::quat(1,0,0,0), delta, weight) * rotation(before[socket]);
            CHECK(std::abs(glm::dot(want, rotation(after[socket]))) > .99999f);
        }
    }
}

TEST_CASE("Knife navigation enters at partial visual speed and crosses walk/run without a step")
{
    using namespace av::agents;
    CHECK(melee_navigation_weight(0.f, false) == 0.f);
    CHECK(melee_navigation_weight(.287109f, false, 0.f) == 0.f);
    CHECK(melee_navigation_weight(.287109f, false, 1.f) < .03f);
    CHECK(melee_navigation_weight(.83f, false, .1667f) < .08f);
    CHECK(melee_navigation_weight(2.8f, false) == 1.f);
    CHECK(melee_navigation_weight(1.7f, true) == 1.f);
    CHECK(melee_run_weight(2.8f) == 0.f);
    CHECK(melee_run_weight(3.f) == 0.f);
    CHECK(melee_run_weight(4.5f) == 1.f);
    CHECK(std::abs(melee_run_weight(3.001f) - melee_run_weight(2.999f)) < .002f);
}

TEST_CASE("Only opted-in long swords fade the upper navigation out during crouch")
{
    using namespace av::agents;
    for (float crouch : {0.f, .25f, .5f, 1.f}) CHECK(melee_crouch_navigation_weight(crouch, false) == 1.f);
    CHECK(melee_crouch_navigation_weight(0.f, true) == 1.f);
    CHECK(melee_crouch_navigation_weight(.25f, true) == .5f);
    CHECK(melee_crouch_navigation_weight(.5f, true) == 0.f);
    CHECK(melee_crouch_navigation_weight(1.f, true) == 0.f);
    CHECK(melee_crouch_navigation_weight(.499f, true) < .001f);
    CHECK(melee_crouch_navigation_weight(.001f, true) > .999f);
}

TEST_CASE("Melee locomotion preserves the authored S0 weapon axis across grips and strides")
{
    using namespace av::agents;
    namespace fs = std::filesystem;
    auto path = av::pack_root(AV_TEST_SOURCE_ROOT) / "equipment/weapon-melee.pack";
    if (!fs::is_regular_file(path)) path = fs::path(AV_TEST_SOURCE_ROOT) / "assets-local/content/equipment/weapon-melee.pack";
    if (!fs::is_regular_file(path)) { MESSAGE("Local melee rig not staged"); return; }
    const Rig rig(path);
    const auto mesh = rig.mesh(path);
    REQUIRE_FALSE(mesh.vertices.empty());
    const auto [heel, tip] = std::ranges::minmax_element(mesh.vertices, {}, [](const Vertex& v) { return v.position.z; });
    REQUIRE(tip->position.z - heel->position.z > 20.f);
    using Palette = std::array<glm::mat4, max_bones>;
    Palette mechanism{};
    rig.matrices(rig.rest(), mechanism);
    const auto point = [&](const Vertex& v) {
        glm::vec4 p(0.f);
        for (unsigned i = 0; i < 4; ++i)
            p += v.weights[i] * (mechanism[v.joints[i]] * mesh.inverse_bind[v.joints[i]] * glm::vec4(v.position, 1.f));
        return p;
    };
    const auto h = point(*heel), t = point(*tip);
    const auto stage_matrix = stage({}, 0.f, 1.f, -.02f);
    const auto axis = [&](const Pose& pose) {
        Palette bones{};
        rig.matrices(pose, bones);
        const auto mount = stage_matrix * bones[rig.weapon_bone()] * glm::mat4_cast(glm::quat(.5f, .5f, -.5f, .5f));
        return glm::normalize(glm::vec3(mount * (t - h)));
    };
    constexpr std::array<std::string_view, 7> clips{
        "TP_RunN", "TP_WalkN", "TP_CrouchWalkN", "TP_RunE", "TP_RunW", "TP_RunE", "TP_Jump"};
    // Include a different grip's idle to check that the sampler itself never adds
    // a reference delta on top of that pose; the selection checks below protect
    // foreign authored grips from ever choosing the S0 fallback in this case.
    for (std::string_view idle : {"TP_Idle", "TP_Aggressive_Idle", "TP_Fury_Idle"}) for (auto clip : clips) {
        REQUIRE(rig.has_clip(idle));
        REQUIRE(rig.has_clip(clip));
        for (unsigned frame = 0; frame <= 10; ++frame) {
            const double phase = frame / 10.;
            INFO(idle, " / ", clip, " phase ", phase);
            auto shown = rig.rest();
            rig.overlay(shown, idle, 0., Rig::Layer::upper);
            if (clip == "TP_CrouchWalkN") rig.overlay(shown, "TP_CrouchIdle", 0., Rig::Layer::upper);
            const auto before = shown;
            auto authored = shown;
            rig.overlay(authored, clip, phase * rig.duration(clip), Rig::Layer::upper);
            rig.melee_navigation(shown, clip, phase);
            const auto actual_axis = axis(shown), authored_axis = axis(authored);
            CHECK(glm::dot(actual_axis, authored_axis) > .99999f);
            for (auto i : rig.animated()) {
                CHECK(glm::length(shown.joints[i].translation - authored.joints[i].translation) < .001f);
                CHECK(std::abs(glm::dot(glm::normalize(shown.joints[i].rotation),
                                        glm::normalize(authored.joints[i].rotation))) > .99999f);
                if (!rig.upper_joint(i)) CHECK(shown.joints[i].translation == before.joints[i].translation);
            }
        }
    }
    // Keep an actual S0 single-tick target on the authored idle side of the swing.
    // The full Walk clip can invert the socket axis in a single frame when given
    // even .287 m/s (one 128 Hz movement tick).
    for (auto clip : {"WalkN", "WalkS", "WalkE", "WalkW"}) {
        auto idle = rig.rest();
        rig.overlay(idle, "TP_Idle", 0., Rig::Layer::upper);
        auto moving = idle;
        rig.melee_navigation(moving, rig.melee_navigation_clip("", clip, false), 0.);
        auto tapped = rig.blend(idle, moving, melee_navigation_weight(.287109f, false, 1.f));
        CHECK(glm::dot(axis(idle), axis(tapped)) > .995f);
        auto held = rig.blend(idle, moving, melee_navigation_weight(2.8f, false, 1.f));
        CHECK(glm::dot(axis(held), axis(moving)) > .99999f);
    }
    // Each exported family uses its own authored pose even when the static and
    // animated suffixes are different. Stock keeps its original two-stage base.
    for (std::string_view style : {"Aggressive", "Aggressive_Staff", "Fury", "Macaron", "Tactical"}) {
        const auto prefix = "TP_" + std::string(style) + "_";
        const auto idle = prefix + (style == "Tactical" ? "idle" : "Idle");
        CHECK(rig.melee_body_clip(style, "idle") == idle);
        CHECK(rig.melee_body_clip(style, "Idle") == idle);
        CHECK(rig.melee_body_clip(style, "crouch") == prefix + "CrouchIdle");
        CHECK(rig.melee_body_clip(style, "CrouchIdle") == prefix + "CrouchIdle");
        for (auto action : {"equip", "EquipFast", "Attack01", "Attack02"}) {
            const auto clip = rig.melee_body_clip(style, action);
            CHECK(clip == prefix + action);
            CHECK(rig.has_clip(clip));
            CHECK(rig.melee_action_span(action, clip) == rig.duration(clip));
        }
        const auto alt = rig.melee_body_clip(style, "Alt_Attack");
        REQUIRE(rig.has_clip(alt));
        if (style == "Aggressive_Staff") {
            CHECK(alt == prefix + "Attack02"); // No authored staff alternate.
            CHECK(rig.melee_action_span("Alt_Attack", alt) == rig.duration("TP_Alt_Attack"));
            CHECK(rig.melee_action_span("Attack02", alt) == rig.duration(alt));
        } else {
            CHECK(alt == prefix + "Alt_Attack");
            CHECK(rig.melee_action_span("Alt_Attack", alt) == rig.duration(alt));
        }
    }
    CHECK(rig.melee_body_clip("", "idle") == "TP_idle");
    CHECK(rig.melee_body_clip("", "Idle") == "TP_Idle");
    CHECK(rig.melee_body_clip("", "CrouchIdle") == "TP_CrouchIdle");
    CHECK(rig.melee_body_clip("unknown", "Idle") == "TP_Idle");
    CHECK(rig.melee_body_clip("unknown", "Alt_Attack") == "TP_Alt_Attack");
    CHECK(rig.melee_navigation_clip("Tactical", "Jump", false) == "TP_Jump");
    for (auto clip : {"RunN", "WalkN", "RunW", "RunE", "Jump"})
        CHECK(rig.melee_navigation_clip("", clip, false) == "TP_" + std::string(clip));
    CHECK(rig.melee_navigation_clip("Aggressive", "WalkN", false) == "TP_Aggressive_WalkN");
    CHECK(rig.melee_navigation_clip("Aggressive", "RunS", false) == "TP_Aggressive_SprintS");
    CHECK(rig.melee_navigation_clip("Aggressive", "Jump", false).empty());
    for (auto grip : {"Fury", "Macaron", "Aggressive_Staff"}) {
        CHECK(rig.melee_navigation_clip(grip, "RunN", false).empty());
        CHECK(rig.melee_navigation_clip(grip, "CrouchWalkN", true).empty());
    }
    CHECK(rig.melee_navigation_clip("Tactical", "RunN", false) == "TP_RunN");
    CHECK(rig.melee_navigation_clip("Tactical", "CrouchWalkN", true).empty());
    CHECK(rig.melee_navigation_clip("Tactical", "Jump", true).empty());
    CHECK(rig.melee_navigation_clip("unknown-style", "RunN", false) == "TP_RunN");
    auto hold = rig.rest();
    rig.overlay(hold, "TP_Fury_Idle", 0., Rig::Layer::upper);
    const auto held_axis = axis(hold);
    rig.melee_navigation(hold, rig.melee_navigation_clip("Fury", "RunN", false), .5);
    CHECK(glm::dot(held_axis, axis(hold)) > .99999f);
}
