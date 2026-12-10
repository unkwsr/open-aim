#include "av/render/scene_target.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "agents/ground_shadows.hpp"
#include "../client/drill_draw.hpp"
#include "../../engine/render/src/map_vfx.hpp"
#include "../../engine/render/src/shadow_cascades.hpp"

#include <algorithm>
#include <cmath>
#include <d3dcompiler.h>
#include <d3d11sdklayers.h>
#include <doctest/doctest.h>
#include <ostream>
#include <string_view>
#include <vector>

using Microsoft::WRL::ComPtr;

TEST_CASE("Map, arena and agent shadow shaders compile")
{
    constexpr char source[] =
#include "agents/ground_shadow_shader.inc"
#include "src/ssao_shader.inc"
#include "src/sun_shadow_shader.inc"
#include "../../engine/render/src/map_shader.inc"
    ;
    constexpr char arena[] =
#include "agents/ground_shadow_shader.inc"
#include "src/ssao_shader.inc"
#include "../client/drill_geometry_shader.inc"
    ;
    constexpr char agent[] =
#include "src/sun_shadow_shader.inc"
#include "agents/agent_shader.inc"
    ;
    const auto compile = [](std::string_view text, const char* entry, const char* profile) {
        CAPTURE(std::string_view(entry));
        ComPtr<ID3DBlob> code, errors;
        const auto hr = D3DCompile(text.data(), text.size(), nullptr, nullptr, nullptr, entry,
                                   profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
        INFO((errors ? std::string_view(static_cast<const char*>(errors->GetBufferPointer()))
                     : std::string_view{}));
        CHECK(SUCCEEDED(hr));
    };
    for (const char* entry : {"map_vs", "screen_vs", "map_ps", "cutout_ps", "shadow_ps",
                              "copy_ps", "sky_ps", "decode_ps", "ssao_ps", "map_vfx_vs",
                              "map_vfx_ps"}) {
        compile(source, entry, std::string_view(entry).ends_with("_vs") ? "vs_5_0" : "ps_5_0");
    }
    for (const auto shader : {arena, agent}) {
        compile(shader, "vs", "vs_5_0");
        compile(shader, "ps", "ps_5_0");
    }
    compile(arena, "screen_vs", "vs_5_0");
    compile(arena, "ssao_ps", "ps_5_0");
}

namespace {
namespace assets = av::assets;

void fixture_blob(assets::Pack& pack, std::string_view id, std::string_view name,
                  std::string_view data)
{
    const auto bytes = std::as_bytes(std::span(data));
    pack.blobs.push_back({"aim-maps/" + std::string(id) + "." + std::string(name),
                          {bytes.begin(), bytes.end()}});
}

assets::Pack map_fixture(std::string_view id)
{
    assets::Pack pack;
    auto& material = pack.scene.materials.emplace_back();
    material.base_color = {0.1f, 0.1f, 0.1f, 1};
    auto& mesh = pack.scene.meshes.emplace_back();
    mesh.name = "panel";
    auto& primitive = mesh.primitives.emplace_back();
    primitive.material = 0;
    for (const auto vertex : std::array{
            std::array{-5.0f, -5.0f, -4.0f}, std::array{5.0f, -5.0f, -4.0f},
            std::array{5.0f, 5.0f, -4.0f}, std::array{-5.0f, 5.0f, -4.0f}}) {
        auto& v = primitive.vertices.emplace_back();
        v.position = vertex;
        v.normal = {0, 0, 1};
    }
    primitive.indices = {0, 1, 2, 0, 2, 3};
    auto& node = pack.scene.nodes.emplace_back();
    node.name = "panel";
    node.mesh = 0;
    node.local = node.world = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    pack.scene.roots = {0};
    auto& image = pack.images.emplace_back();
    image.name = "aim-maps/mask.png";
    image.texture.mips.push_back({1, 1, {255, 255, 255, 255}});
    fixture_blob(pack, id, "lightmaps.json", R"({"inst":{},"atlases":{}})");
    fixture_blob(pack, id, "pvs.json", R"({"cell":1,"layer":1,"batches":[],"cells":{}})");
    fixture_blob(pack, id, "lights.json", R"({"lights":[],"fogs":[]})");
    return pack;
}
}

TEST_CASE("Sky background leaves map lighting inputs unchanged")
{
    const auto path = std::filesystem::path(AV_TEST_SCRATCH) / "sky-lighting.pack";
    std::filesystem::create_directories(path.parent_path());
    assets::write_pack(path, map_fixture("sky-lighting"));
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    av::StaticMap map(device.Get(), path);
    av::MapVideo video;
    video.skybox = false;
    const auto original = map.viewmodel_lighting({}, {}, video);
    video.skybox = true;
    const auto autumn = map.viewmodel_lighting({}, {}, video);
    CHECK(original.sun_color == autumn.sun_color);
    CHECK(original.sky_color == autumn.sky_color);
    CHECK(original.sun_direction == autumn.sun_direction);
    CHECK(original.local_count == autumn.local_count);
    CHECK_NOTHROW(av::StaticMap(device.Get(), path,
                                path.parent_path() / "missing-sky.jpg"));
}

TEST_CASE("Map VFX cards fade against scene depth and switch off at either sample count")
{
    auto pack = map_fixture("visual-fixture");
    fixture_blob(pack, "visual-fixture", "visual.json", R"({"vfx":[
        {"kind":"card","position":[0,0,-3.5],"size":[2,2,1],"color":[0,5,0,1],
         "depthFade":2,"layers":[{"texture":"mask.png"},{"texture":"mask.png","speed":[0,0.3]}]},
        {"kind":"particle","mesh":"panel","position":[0,0,-6],"size":[0.2,0.2,0.2],
         "velocity":[0,1,0],"rate":4,"lifetime":2,"displacement":0.25,
         "layers":[{"texture":"mask.png"}]}
    ]})");
    av::map_detail::MapVfxSystem effects(pack, "visual-fixture");
    effects.update(1.1f, 0.5f, {}, {0, 0, -1});
    REQUIRE(effects.draws.size() == 5);
    CHECK(effects.draws.front().emitter == 1);
    CHECK(effects.draws.front().position[1] == doctest::Approx(0.1f));
    effects.update(1.3f, 0.5f, {}, {0, 0, -1});
    CHECK(effects.draws.front().position[1] == doctest::Approx(0.3f));
    const auto path = std::filesystem::path(AV_TEST_SCRATCH) / "visual-fixture.pack";
    std::filesystem::create_directories(path.parent_path());
    assets::write_pack(path, pack);

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    av::StaticMap map(device.Get(), path);
    constexpr unsigned size = 32;
    D3D11_TEXTURE2D_DESC desc{size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> texture, staging;
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &texture)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &target)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
    av::MapVideo video;
    video.shadows = video.ssao = false;
    const auto sample_green = [&](float density, bool enabled) {
        video.map_vfx_density = density;
        video.map_vfx = enabled;
        CHECK(map.draw(context.Get(), target.Get(), size, size, {}, {}, video, false, -1).drawn == 1);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        const auto* bytes = static_cast<const unsigned char*>(mapped.pData);
        const unsigned green = bytes[size / 2 * mapped.RowPitch + size / 2 * 4 + 1];
        context->Unmap(staging.Get(), 0);
        return green;
    };
    for (unsigned samples : {1u, 4u}) {
        video.samples = samples;
        const auto baseline = sample_green(1, false);
        const auto half = sample_green(0.5f, true);
        const auto full = sample_green(1, true);
        CHECK(half > baseline);
        CHECK(full > half);
        CHECK(full < 220);
        CHECK(sample_green(0, true) == baseline);
        CHECK(sample_green(1, false) == baseline);
    }
}

TEST_CASE("Map without visual sidecar preserves the pre-section 6 WARP pixels")
{
    bool baked = false;
    SUBCASE("Unbaked textured emission") { baked = false; }
    SUBCASE("Baked textured material") { baked = true; }

    auto pack = map_fixture("legacy-visual-fixture");
    auto& material = pack.scene.materials.front();
    material.emissive = {.12f, .25f, .06f};
    material.emissive_texture.texture = 0;
    pack.scene.textures.emplace_back().mips.push_back({1, 1, {127, 211, 31, 255}});
    if (baked) {
        material.metallic_roughness_texture.texture = 1;
        pack.scene.textures.emplace_back().mips.push_back({1, 1, {255, 100, 200, 255}});
        pack.scene.nodes.front().name = "panel#1";
        pack.blobs.erase(pack.blobs.begin()); // Replace the fixture's empty lightmaps.
        fixture_blob(pack, "legacy-visual-fixture", "lightmaps.json", R"({
            "inst":{"1":{"a":0,"cs":[1,1],"cb":[0,0]}},
            "atlases":{"0":{"irr":"irr.png","sh":"sh.png"}},
            "K":2,"shRange":1,"shL0":1
        })");
        pack.images.push_back({"aim-maps/irr.png", {}});
        pack.images.back().texture.mips.push_back({1, 1, {90, 100, 110, 255}});
        pack.images.push_back({"aim-maps/sh.png", {}});
        pack.images.back().texture.mips.push_back({1, 1, {127, 127, 127, 255}});
    }
    const auto path = std::filesystem::path(AV_TEST_SCRATCH) / "legacy-visual-fixture.pack";
    std::filesystem::create_directories(path.parent_path());
    assets::write_pack(path, pack);

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    av::StaticMap map(device.Get(), path);
    constexpr unsigned size = 32;
    D3D11_TEXTURE2D_DESC desc{size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> texture, staging;
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &texture)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &target)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));

    av::MapVideo video;
    const auto pixels = [&](const av::agents::GroundShadows* shadows = nullptr) {
        CHECK(map.draw(context.Get(), target.Get(), size, size, {}, {}, video, false, -1,
                       {}, shadows).drawn == 1);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        // FNV-1a over the tightly packed RGBA8 pixels, excluding row padding.
        std::uint64_t hash = 14695981039346656037ull;
        const auto* bytes = static_cast<const unsigned char*>(mapped.pData);
        for (unsigned y = 0; y < size; ++y) {
            for (unsigned x = 0; x < size * 4; ++x) {
                hash = (hash ^ bytes[y * mapped.RowPitch + x]) * 1099511628211ull;
            }
        }
        const auto center = bytes[size / 2 * mapped.RowPitch + size / 2 * 4 + 1];
        context->Unmap(staging.Get(), 0);
        return std::pair{hash, center};
    };
    // Captured with the StaticMap renderer and shader at b641eab, before visual sidecars.
    const auto pre_section_6 = baked ? 788411573228901157ull : 15259778034869050149ull;
    video.map_vfx = false;
    CHECK(pixels().first == pre_section_6);
    video.map_vfx = true;
    const auto unshadowed = pixels();
    CHECK(unshadowed.first == pre_section_6);

    if (baked) {
        return;
    }
    av::agents::GroundShadows shadows(AV_TEST_SOURCE_ROOT);
    av::agents::Instance caster{.position = {.25f, -.5f, -3.55f}};
    shadows.prepare(context.Get(), av::AgentShadowMode::blob, {&caster, 1}, {});
    CHECK(pixels(&shadows).first == pre_section_6);
    {
        aimval::DrillDraw drill_draw(device.Get(), std::filesystem::path(AV_TEST_SOURCE_ROOT));
        const std::array floor{
            av::sim::Triangle{av::sim::Vec3{-4, 0, -4}, av::sim::Vec3{4, 0, -4},
                              av::sim::Vec3{4, 0, 4}},
            av::sim::Triangle{av::sim::Vec3{-4, 0, -4}, av::sim::Vec3{4, 0, 4},
                              av::sim::Vec3{-4, 0, 4}},
        };
        const av::MapCamera floor_cam{{0, 2.f, 0}, 0, -.78539816f};
        const auto floor_center = [&](av::AgentShadowMode mode, float caster_y) {
            av::agents::Instance foot_caster{.position = {0.f, caster_y, -2.f}};
            drill_draw.prepare_agent_shadows(context.Get(), mode, {&foot_caster, 1}, floor_cam);
            constexpr float sky[]{.07f, .10f, .13f, 1};
            context->ClearRenderTargetView(target.Get(), sky);
            drill_draw.draw(context.Get(), target.Get(), nullptr, size, size, floor_cam, {}, floor,
                            {}, 0, {}, {}, {}, {}, {}, {}, {}, 1, false);
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(staging.Get(), texture.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
            const auto* bytes = static_cast<const unsigned char*>(mapped.pData);
            const unsigned green = bytes[size / 2 * mapped.RowPitch + size / 2 * 4 + 1];
            context->Unmap(staging.Get(), 0);
            return green;
        };
        const int baseline_green = static_cast<int>(floor_center(av::AgentShadowMode::off, 0.f));
        CHECK(baseline_green > 50);
        for (const float height : {0.f, 0.5f}) {
            const float t = std::clamp((height - .1f) / 1.4f, 0.f, 1.f);
            const float fade = 1.f - t * t * (3.f - 2.f * t);
            const int expected = static_cast<int>(std::lround(baseline_green * (1.f - .35f * fade)));
            const int actual = static_cast<int>(floor_center(av::AgentShadowMode::blob, height));
            CHECK(std::abs(actual - expected) <= 2);
        }
    }
    const auto passes = [&](float x) {
        av::MapCamera camera;
        camera.eye[0] = x;
        return map.draw(context.Get(), target.Get(), size, size, camera, {}, video, false)
            .shadow_passes;
    };
    (void)passes(0);
    // An unchanged view reuses every cascade; any move refits and redraws the near two.
    CHECK(passes(0) == 0);
    CHECK(passes(.5f) == 2);
    CHECK(passes(1.5f) == 3);
    CHECK(passes(1.5f) == 0);
    CHECK(passes(2.f) == 2);
    video.cache_far_shadow = false;
    CHECK(passes(2.f) == 1);
    CHECK(passes(2.f) == 0);
    CHECK(passes(3.f) == 3);
}

TEST_CASE("Shadow cascade projections cover the camera slices and blend overlap")
{
    using namespace av::map_detail;
    CHECK(cascade_splits == std::array{8.f, 24.f, 60.f});
    CHECK(cascade_blend_start(0) == doctest::Approx(7.21f));
    CHECK(cascade_blend_start(1) == doctest::Approx(22.4f));
    CHECK(cascade_blend_start(2) == doctest::Approx(56.4f));
    const auto eye = XMVectorSet(3, 5, -4, 1);
    const auto view = XMMatrixLookToRH(eye, XMVectorSet(.4f, -.1f, 1, 0),
                                       XMVectorSet(0, 1, 0, 0)) * XMMatrixRotationZ(.3f);
    const auto projection = XMMatrixPerspectiveFovRH(1, 2, camera_near, 200);
    const auto sun = XMVector3Normalize(XMVectorSet(1, 2, 1, 0));
    const BoundingBox map_bounds{{0, 0, 0}, {100, 100, 100}};
    for (unsigned index = 0; index < cascade_splits.size(); ++index) {
        const auto fit = fit_shadow_cascade(index, view, projection, shadow_light_view(sun), map_bounds);
        BoundingFrustum slice;
        BoundingFrustum::CreateFromMatrix(slice, projection, true);
        slice.Near = index ? cascade_blend_start(index - 1) : camera_near;
        slice.Far = cascade_splits[index];
        std::array<XMFLOAT3, 8> corners;
        slice.GetCorners(corners.data());
        for (const auto& corner : corners) {
            const auto world = XMVector3TransformCoord(XMLoadFloat3(&corner),
                                                       XMMatrixInverse(nullptr, view));
            const auto clip = XMVector3TransformCoord(world, XMLoadFloat4x4(&fit.matrix));
            CHECK(std::abs(XMVectorGetX(clip)) < 1.f);
            CHECK(std::abs(XMVectorGetY(clip)) < 1.f);
            CHECK(XMVectorGetZ(clip) > 0.f);
            CHECK(XMVectorGetZ(clip) < 1.f);
            XMFLOAT3 caster_center;
            XMStoreFloat3(&caster_center, world + sun * 10);
            BoundingBox caster_light_space;
            BoundingBox{caster_center, {.1f, .1f, .1f}}.Transform(caster_light_space,
                                                                 shadow_light_view(sun));
            CHECK(fit.casters.Intersects(caster_light_space));
        }
    }
}

TEST_CASE("Arena SSAO darkens a junction and can be switched off again")
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    aimval::DrillDraw draw(device.Get(), std::filesystem::path(AV_TEST_SCRATCH));
    constexpr unsigned width = 161, height = 103;
    D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> texture, staging;
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &texture)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &target)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
    using av::sim::Triangle;
    using av::sim::Vec3;
    const Vec3 left{-4, 0, -3}, right{4, 0, -3};
    const std::array blocks{
        Triangle{left, right, Vec3{4, 0, 2}}, Triangle{left, Vec3{4, 0, 2}, Vec3{-4, 0, 2}},
        Triangle{left, right, Vec3{4, 3, -3}}, Triangle{left, Vec3{4, 3, -3}, Vec3{-4, 3, -3}},
    };
    const av::MapCamera camera{{0, 1.3f, .25f}, 0, -.2f};
    const auto render = [&](bool ssao) {
        constexpr float sky[]{.07f, .10f, .13f, 1};
        context->ClearRenderTargetView(target.Get(), sky);
        draw.draw(context.Get(), target.Get(), nullptr, width, height, camera, {}, blocks, {}, 0,
                  {}, {}, {}, {}, {}, {}, {}, 1, ssao);
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(staging.Get(), texture.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        std::vector<unsigned char> pixels;
        for (unsigned y = 0; y < height; ++y) {
            const auto* row = static_cast<const unsigned char*>(mapped.pData) + y * mapped.RowPitch;
            pixels.insert(pixels.end(), row, row + width * 4);
        }
        context->Unmap(staging.Get(), 0);
        return pixels;
    };
    const auto baseline = render(false);
    const auto occluded = render(true);
    unsigned changed = 0;
    for (std::size_t i = 0; i < baseline.size(); i += 4) {
        changed += baseline[i] > occluded[i];
    }
    CHECK(changed > width);
    CHECK(render(false) == baseline);
}

TEST_CASE("Cloudburst shader renders a visible zone")
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto textures = av::pack_root(root) / "effects/local/jett-smoke";
    if (!std::filesystem::exists(textures / "puff.png") ||
        !std::filesystem::exists(textures / "wind.png")) {
        MESSAGE("Cloudburst masks are not imported");
        return;
    }
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, &context)));
    aimval::DrillDraw draw(device.Get(), root);
    constexpr unsigned size = 32;
    D3D11_TEXTURE2D_DESC desc{size, size, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET};
    ComPtr<ID3D11Texture2D> texture, staging;
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &texture)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &target)));
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &staging)));
    constexpr float black[]{0, 0, 0, 1};
    context->ClearRenderTargetView(target.Get(), black);
    const std::array clouds{aimval::CloudburstVisual{{0, 0, -5}, 2, 1, 0, false}};
    draw.draw(context.Get(), target.Get(), nullptr, size, size, {}, {}, {}, {}, 0,
              {}, {}, {}, {}, {}, {}, {}, 1, false, false, {}, 0, {}, 0, clouds);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    context->CopyResource(staging.Get(), texture.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    REQUIRE(SUCCEEDED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
    const auto* center = static_cast<const unsigned char*>(mapped.pData)
        + size / 2 * mapped.RowPitch + size / 2 * 4;
    CHECK(center[0] > 0);
    context->Unmap(staging.Get(), 0);
}

TEST_CASE("Scene AA resolves all sample modes, resizes and switches FXAA live")
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                   D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION,
                                   &device, nullptr, &context);
    if (FAILED(hr))
    {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                               D3D11_SDK_VERSION, &device, nullptr, &context);
    }
    REQUIRE(SUCCEEDED(hr));
    ComPtr<ID3D11InfoQueue> debug;
    device.As(&debug);
    av::SceneTarget scene;
    for (unsigned size : {32u, 64u})
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = desc.Height = size;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> output;
        REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &output)));
        ComPtr<ID3D11RenderTargetView> target;
        REQUIRE(SUCCEEDED(device->CreateRenderTargetView(output.Get(), nullptr, &target)));
        for (int mode : {0, 3, 1, 2, 0})
        {
            scene.reset(device.Get(), size, size, av::aa_samples(mode), mode == 1);
            CHECK(scene.samples() == av::aa_samples(mode));
            CHECK(av::target_samples(scene.target()) == scene.samples());
            const float color[]{.25f, .5f, .75f, 1};
            context->ClearRenderTargetView(scene.target(), color);
            scene.finish(context.Get(), target.Get());
            desc.Usage = D3D11_USAGE_STAGING;
            desc.BindFlags = 0;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> readback;
            REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &readback)));
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(readback.Get(), output.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            REQUIRE(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
            const auto *pixel = static_cast<const unsigned char *>(mapped.pData);
            CHECK(pixel[0] == 64);
            CHECK(pixel[1] == 128);
            CHECK(pixel[2] == 191);
            context->Unmap(readback.Get(), 0);
            context->ClearRenderTargetView(scene.target(), color);
            scene.finish(context.Get(), target.Get(), .5f);
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(readback.Get(), output.Get());
            REQUIRE(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
            pixel = static_cast<const unsigned char *>(mapped.pData);
            CHECK(pixel[0] == 32);
            CHECK(pixel[1] == 64);
            CHECK(pixel[2] == 96);
            context->Unmap(readback.Get(), 0);
            context->ClearRenderTargetView(scene.target(), color);
            scene.finish(context.Get(), target.Get(), 1);
            context->OMSetRenderTargets(0, nullptr, nullptr);
            context->CopyResource(readback.Get(), output.Get());
            REQUIRE(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
            pixel = static_cast<const unsigned char *>(mapped.pData);
            CHECK(pixel[0] == 0);
            CHECK(pixel[1] == 0);
            CHECK(pixel[2] == 0);
            context->Unmap(readback.Get(), 0);
            desc.Usage = D3D11_USAGE_DEFAULT;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            desc.CPUAccessFlags = 0;
        }
    }
    if (debug)
    {
        for (UINT64 i = 0; i < debug->GetNumStoredMessages(); ++i)
        {
            SIZE_T size{};
            debug->GetMessage(i, nullptr, &size);
            std::vector<unsigned char> storage(size);
            auto *message = reinterpret_cast<D3D11_MESSAGE *>(storage.data());
            REQUIRE(SUCCEEDED(debug->GetMessage(i, message, &size)));
            INFO(message->pDescription);
            CHECK(message->Severity > D3D11_MESSAGE_SEVERITY_WARNING);
        }
    }
}

TEST_CASE("Scene render scale upscales to the full back buffer")
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                   D3D11_CREATE_DEVICE_DEBUG, nullptr, 0, D3D11_SDK_VERSION,
                                   &device, nullptr, &context);
    if (FAILED(hr))
    {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                               D3D11_SDK_VERSION, &device, nullptr, &context);
    }
    REQUIRE(SUCCEEDED(hr));
    struct Fit
    {
        unsigned scene_width, scene_height, output_width, output_height;
    };
    for (const Fit fit : {Fit{16, 8, 32, 32}, Fit{24, 24, 32, 32}, Fit{64, 64, 32, 32}})
    {
        CAPTURE(fit.scene_width);
        CAPTURE(fit.output_width);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = fit.output_width;
        desc.Height = fit.output_height;
        desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> output;
        REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &output)));
        ComPtr<ID3D11RenderTargetView> target;
        REQUIRE(SUCCEEDED(device->CreateRenderTargetView(output.Get(), nullptr, &target)));
        unsigned width{}, height{};
        av::target_extent(target.Get(), width, height);
        CHECK(width == fit.output_width);
        CHECK(height == fit.output_height);

        av::SceneTarget scene;
        scene.reset(device.Get(), fit.scene_width, fit.scene_height, 1, false);
        const float color[]{.25f, .5f, .75f, 1};
        context->ClearRenderTargetView(scene.target(), color);
        const float black[]{0, 0, 0, 1};
        context->ClearRenderTargetView(target.Get(), black);
        scene.finish(context.Get(), target.Get());

        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> readback;
        REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &readback)));
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->CopyResource(readback.Get(), output.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{};
        REQUIRE(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped)));
        const auto* base = static_cast<const unsigned char*>(mapped.pData);
        const auto pixel = [&](unsigned x, unsigned y) {
            return base + y * mapped.RowPitch + x * 4;
        };
        for (const auto [px, py] : {std::pair{0u, 0u},
                                    std::pair{fit.output_width - 1, 0u},
                                    std::pair{0u, fit.output_height - 1},
                                    std::pair{fit.output_width - 1, fit.output_height - 1},
                                    std::pair{fit.output_width / 2, fit.output_height / 2}})
        {
            CAPTURE(px);
            CAPTURE(py);
            const auto* value = pixel(px, py);
            CHECK(std::abs(int(value[0]) - 64) <= 1);
            CHECK(std::abs(int(value[1]) - 128) <= 1);
            CHECK(std::abs(int(value[2]) - 191) <= 1);
        }
        context->Unmap(readback.Get(), 0);
    }
}

TEST_CASE("Texture filtering changes preserve addressing and mip limits")
{
    ComPtr<ID3D11Device> device;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                        D3D11_SDK_VERSION, &device, nullptr, nullptr)));
    D3D11_SAMPLER_DESC desc{};
    desc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    desc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    desc.AddressV = D3D11_TEXTURE_ADDRESS_MIRROR;
    desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    desc.MaxLOD = D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> state;
    REQUIRE(SUCCEEDED(device->CreateSamplerState(&desc, &state)));
    for (unsigned value : {16u, 8u, 4u, 2u, 1u})
    {
        av::set_texture_filter(device.Get(), state, value);
        state->GetDesc(&desc);
        CHECK((desc.MaxAnisotropy == value || (value == 1 && desc.MaxAnisotropy == 0)));
        CHECK(desc.Filter ==
              (value == 1 ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_ANISOTROPIC));
        CHECK(desc.AddressU == D3D11_TEXTURE_ADDRESS_WRAP);
        CHECK(desc.AddressV == D3D11_TEXTURE_ADDRESS_MIRROR);
        CHECK(desc.AddressW == D3D11_TEXTURE_ADDRESS_CLAMP);
        CHECK(desc.MaxLOD == D3D11_FLOAT32_MAX);
    }
}
