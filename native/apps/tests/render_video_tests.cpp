#include "av/render/scene_target.hpp"
#include "av/render/map_profiler.hpp"
#include "../client/live_frame_profile.hpp"
#include "../client/host_snapshot.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "../client/drill_draw.hpp"
#include "../../engine/render/src/map_vfx.hpp"
#include "../../engine/render/src/map_data.hpp" // sunset-blotch-v1

#include "../../engine/render/viewmodel/stock_shader_cache.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <cmath>
#include <d3dcompiler.h>
#include <d3d11sdklayers.h>
#include <doctest/doctest.h>
#include <ostream>
#include <string_view>
#include <vector>

using Microsoft::WRL::ComPtr;

TEST_CASE("Map, arena and agent shaders compile")
{
    constexpr char source[] =
#include "src/ssao_shader.inc"
#include "../../engine/render/src/map_shader.inc"
    ;
    constexpr char arena[] =
#include "src/ssao_shader.inc"
#include "../client/drill_geometry_shader.inc"
    ;
    constexpr char agent[] =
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
    for (const char* entry : {"map_vs", "screen_vs", "map_ps", "cutout_ps", "depth_cutout_ps",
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
    video.ssao = false;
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
    const auto pixels = [&]() {
        CHECK(map.draw(context.Get(), target.Get(), size, size, {}, {}, video, false, -1).drawn == 1);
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
              {}, {}, {}, {}, {}, {}, {}, 1, false, {}, 0, {}, 0, clouds);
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

// sunset-blotch-v1: ported from xBambooz/aimval e5948cfd.
TEST_CASE("Lightmap chart prefilter smooths inside each chart and keeps alpha and padding")
{
    using namespace av::map_detail;
    const auto make_texture = [](unsigned width, unsigned height) {
        av::assets::Texture texture;
        texture.format = av::assets::TextureFormat::rgba8;
        texture.mips.push_back({width, height, std::vector<std::uint8_t>(
            static_cast<std::size_t>(width) * height * 4, 0)});
        return texture;
    };
    const auto metadata = nlohmann::json{
        {"inst", {{"1", {{"a", 0}, {"cs", {0.5, 0.5}}, {"cb", {0.0, 0.0}}}}}}};
    // Constant chart: sRGB prefilter must not sRGB-decode and drop the alpha exponent byte.
    {
        auto source = make_texture(8, 8);
        auto& input = source.mips.front().bytes;
        for (unsigned y = 0; y < 4; ++y) {
            for (unsigned x = 0; x < 4; ++x) {
                const auto at = (y * 8 + x) * 4;
                input[at] = input[at + 1] = input[at + 2] = 128;
                input[at + 3] = 250;
            }
        }
        input[(5 * 8 + 5) * 4] = 9;
        input[3] = 251;
        const auto filtered = prefilter_lightmap_charts(source, metadata, 0, true);
        const auto& bytes = filtered.mips.front().bytes;
        CHECK(bytes[3] == 251);
        CHECK(bytes[(1 * 8 + 1) * 4 + 3] == 250);
        CHECK(bytes[(1 * 8 + 1) * 4] == 128);
        CHECK(bytes[(5 * 8 + 5) * 4] == 9);
    }
    // A single bright texel spreads to its neighbours and leaves other charts and padding alone.
    {
        auto source = make_texture(8, 8);
        auto& bytes = source.mips.front().bytes;
        bytes[(1 * 8 + 1) * 4] = 200;
        bytes[(1 * 8 + 1) * 4 + 3] = 250;
        bytes[(6 * 8 + 6) * 4] = 77;
        bytes[(6 * 8 + 6) * 4 + 3] = 255;
        const auto meta = nlohmann::json{{"inst", {{"1", {{"a", 0}, {"cs", {0.5, 0.5}},
                                                          {"cb", {0.0, 0.0}}}}}}};
        const auto filtered = prefilter_lightmap_charts(source, meta, 0, false);
        const auto& out = filtered.mips.front().bytes;
        CHECK(out[(0 * 8 + 1) * 4] > 0);
        CHECK(out[(1 * 8 + 1) * 4] < 200);
        CHECK(out[(1 * 8 + 1) * 4 + 3] == 250);
        CHECK(out[(6 * 8 + 6) * 4] == 77);
        CHECK(out[(6 * 8 + 6) * 4 + 3] == 255);
        CHECK(prefilter_lightmap_charts(source, meta, 1, false).mips.front().bytes ==
              source.mips.front().bytes);
    }
}



TEST_CASE("Live frame profile limits are strict and bounded")
{
    using namespace aimval;
    CHECK(frame_profile_count("") == 0);
    CHECK(frame_profile_count("on") == 0);
    CHECK(frame_profile_count("-1") == 0);
    CHECK(frame_profile_count("10garbage") == 0);
    CHECK(frame_profile_count("3001") == 0);
    CHECK(frame_profile_count("600") == 600);
    FrameProfileBudget budget{2, 1, 2};
    CHECK(budget.next() == ProfileFrame::warmup);
    CHECK(budget.next() == ProfileFrame::record);
    CHECK(budget.next() == ProfileFrame::record);
    CHECK(budget.next() == ProfileFrame::drain);
    CHECK(budget.next() == ProfileFrame::drain);
    CHECK(budget.next() == ProfileFrame::done);
    CHECK(budget.next() == ProfileFrame::done);
    CHECK(budget.attempts() == 2);
    CHECK(profile_distribution({})["samples"] == 0);
    const auto stats = profile_distribution({3.f, 1.f, 2.f, 9.f});
    CHECK(stats["p50_ms"] == 2.f);
    CHECK(stats["p99_ms"] == 9.f);
}

TEST_CASE("Live frame profile present intervals exclude unrecorded gaps and hidden frames")
{
    struct Environment {
        std::string capture = std::getenv("AIMVAL_FRAME_PROFILE") ? std::getenv("AIMVAL_FRAME_PROFILE") : "";
        std::string warmup = std::getenv("AIMVAL_FRAME_PROFILE_WARMUP") ? std::getenv("AIMVAL_FRAME_PROFILE_WARMUP") : "";
        ~Environment() {
            _putenv_s("AIMVAL_FRAME_PROFILE", capture.c_str());
            _putenv_s("AIMVAL_FRAME_PROFILE_WARMUP", warmup.c_str());
        }
    } environment;
    REQUIRE(_putenv_s("AIMVAL_FRAME_PROFILE", "6") == 0);
    REQUIRE(_putenv_s("AIMVAL_FRAME_PROFILE_WARMUP", "0") == 0);
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)));
    const auto capture = aimval::LiveFrameProfile::from_environment(device.Get());
    REQUIRE(capture);
    const auto frame = [&](bool visible) {
        capture->begin(context.Get());
        capture->finish(context.Get());
        capture->presented(visible);
    };
    const auto samples = [&] { return capture->report().at("present_interval").at("samples").get<unsigned>(); };
    frame(true);
    capture->presented(false); // Menu, preview, or unavailable render target: no capture attempt.
    frame(true);
    CHECK(samples() == 0);
    frame(true);
    CHECK(samples() == 1);
    frame(false); // A recorded draw reached Present, but was not visible.
    frame(true);
    CHECK(samples() == 1);
    frame(true);
    CHECK(samples() == 2);
    const auto report = capture->report();
    CHECK(report.at("attempts") == 6);
    CHECK(report.at("cpu_submit_span").at("samples") == 6);
}
TEST_CASE("Live frame profile keeps CPU and GPU passes distinct and unrecorded passes absent")
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 16;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11RenderTargetView> target;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &texture)));
    REQUIRE(SUCCEEDED(device->CreateRenderTargetView(texture.Get(), nullptr, &target)));
    constexpr float black[]{0, 0, 0, 1};
    constexpr float white[]{1, 1, 1, 1};
    av::MapGpuProfiler profiler(device.Get(), 2);
    REQUIRE(profiler.begin_frame(context.Get()));
    CHECK_FALSE(profiler.begin_frame(context.Get()));
    CHECK(profiler.collect(context.Get(), false) == 0);
    {
        av::MapProfilePassScope pass(&profiler, context.Get(), av::MapPass::agents);
        CHECK_FALSE(profiler.begin_pass(context.Get(), av::MapPass::viewmodel));
        context->ClearRenderTargetView(target.Get(), black);
    }
    {
        av::MapProfilePassScope pass(&profiler, context.Get(), av::MapPass::world_vfx);
        context->ClearRenderTargetView(target.Get(), white);
    }
    profiler.end_frame(context.Get());
    // This is a test-only wait. The live capture uses collect(false) exclusively.
    context->Flush();
    REQUIRE(profiler.collect(context.Get(), true) == 1);
    REQUIRE(profiler.samples().size() == 1);
    const auto& sample = profiler.samples().front();
    const auto agents = static_cast<unsigned>(av::MapPass::agents);
    const auto vfx = static_cast<unsigned>(av::MapPass::world_vfx);
    const auto absent = static_cast<unsigned>(av::MapPass::viewmodel);
    CHECK(sample.cpu_span_ms >= 0.f);
    CHECK(sample.span_ms >= 0.f);
    CHECK(sample.cpu_pass_ms[agents] >= 0.f);
    CHECK(sample.cpu_pass_ms[vfx] >= 0.f);
    CHECK(sample.pass_ms[agents] >= 0.f);
    CHECK(sample.pass_ms[vfx] >= 0.f);
    CHECK(sample.cpu_pass_ms[absent] == -1.f);
    CHECK(sample.pass_ms[absent] == -1.f);
    CHECK(profiler.pending_frames() == 0);
    CHECK(profiler.collect(context.Get(), false) == 0);
}

TEST_CASE("DXBC cache refuses malformed archives that merely have DXBC magic")
{
    namespace cache = av::vm::stock_cache;
    const auto path = std::filesystem::path(AV_TEST_SCRATCH) / "shader-cache" / "invalid.dxbc";
    std::error_code ec;
    std::filesystem::remove(path, ec);
    Microsoft::WRL::ComPtr<ID3DBlob> invalid;
    REQUIRE(SUCCEEDED(D3DCreateBlob(64, &invalid)));
    std::memset(invalid->GetBufferPointer(), 0, invalid->GetBufferSize());
    std::memcpy(invalid->GetBufferPointer(), "DXBC", 4);
    cache::write(path, invalid.Get());
    CHECK_FALSE(cache::read(path));
    CHECK_FALSE(std::filesystem::exists(path));
}
TEST_CASE("DXBC cache key separates the complete compilation contract")
{
    namespace cache = av::render::shader_cache;
    const cache::Request a{"float4 main():SV_Target{return 1;}", "test", "main", "ps_5_0", 0, 0};
    const auto original = cache::key(a, "compiler A");
    CHECK(original == cache::key(a, "compiler A"));
    CHECK(original != cache::key(a, "compiler B"));
    auto b = a;
    b.source = "float4 main():SV_Target{return 0;}";
    CHECK(original != cache::key(b, "compiler A"));
    b = a; b.label = "other";
    CHECK(original != cache::key(b, "compiler A"));
    b = a; b.entry = "different";
    CHECK(original != cache::key(b, "compiler A"));
    b = a; b.target = "vs_5_0";
    CHECK(original != cache::key(b, "compiler A"));
    b = a; b.flags1 = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    CHECK(original != cache::key(b, "compiler A"));
    b = a; b.flags2 = 1;
    CHECK(original != cache::key(b, "compiler A"));
}

TEST_CASE("DXBC cache recompiles missing and corrupt files without altering shader bytecode")
{
    namespace cache = av::render::shader_cache;
    using Microsoft::WRL::ComPtr;
    const auto root = std::filesystem::path(AV_TEST_SCRATCH) / "shader-cache";
    const cache::Request request{"float4 main():SV_Target{return float4(1,0,0,1);}",
                                 "fixture", "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3};
    const auto path = cache::file_in(request, root);
    REQUIRE_FALSE(path.empty());
    std::error_code ec;
    std::filesystem::remove(path, ec);
    ComPtr<ID3DBlob> reference, cold, warm, recovered, errors;
    REQUIRE(SUCCEEDED(cache::compile(request, &reference, &errors, false)));
    REQUIRE(SUCCEEDED(cache::compile_in(request, root, &cold, &errors)));
    REQUIRE(std::filesystem::is_regular_file(path));
    REQUIRE(SUCCEEDED(cache::compile_in(request, root, &warm, &errors)));
    REQUIRE(reference->GetBufferSize() == cold->GetBufferSize());
    REQUIRE(cold->GetBufferSize() == warm->GetBufferSize());
    CHECK(std::memcmp(reference->GetBufferPointer(), cold->GetBufferPointer(), cold->GetBufferSize()) == 0);
    CHECK(std::memcmp(cold->GetBufferPointer(), warm->GetBufferPointer(), warm->GetBufferSize()) == 0);
    {
        std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
        REQUIRE(file.good());
        file.seekg(-1, std::ios::end);
        char byte{};
        file.read(&byte, 1);
        byte = static_cast<char>(byte ^ 1);
        file.seekp(-1, std::ios::end);
        file.write(&byte, 1);
    }
    CHECK_FALSE(cache::read(path));
    REQUIRE(SUCCEEDED(cache::compile_in(request, root, &recovered, &errors)));
    REQUIRE(reference->GetBufferSize() == recovered->GetBufferSize());
    CHECK(std::memcmp(reference->GetBufferPointer(), recovered->GetBufferPointer(), recovered->GetBufferSize()) == 0);
    REQUIRE(cache::read(path));
    const auto other = root / "renamed.dxbc";
    std::filesystem::copy_file(path, other, std::filesystem::copy_options::overwrite_existing);
    CHECK_FALSE(cache::read(other));
    std::filesystem::remove(other, ec);
    std::filesystem::remove(path, ec);
}

TEST_CASE("DXBC cache compilation is optional for unwritable paths")
{
    namespace cache = av::render::shader_cache;
    const auto root = std::filesystem::path(AV_TEST_SCRATCH) / "shader-cache";
    std::filesystem::create_directories(root);
    const auto blocker = root / "not-a-directory";
    std::ofstream(blocker).put('x');
    const cache::Request request{"float4 main():SV_Target{return 1;}", "fixture", "main", "ps_5_0", 0};
    Microsoft::WRL::ComPtr<ID3DBlob> code, errors;
    CHECK(SUCCEEDED(cache::compile_in(request, blocker, &code, &errors)));
    CHECK(code);
    CHECK_FALSE(std::filesystem::exists(cache::file_in(request, blocker)));
    std::error_code ec;
    std::filesystem::remove(blocker, ec);
}

TEST_CASE("DXBC cache retries a device-rejected entry and only persists accepted bytecode")
{
    namespace cache = av::render::shader_cache;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)));
    const auto root = std::filesystem::path(AV_TEST_SCRATCH) / "shader-cache-retry";
    const cache::Request vs{"float4 main():SV_Position{return 0;}", "retry-vs", "main", "vs_5_0", 0};
    const cache::Request ps{"float4 main():SV_Target{return 1;}", "retry-ps", "main", "ps_5_0", 0};
    const auto path = cache::file_in(ps, root);
    REQUIRE_FALSE(path.empty());
    std::error_code ec;
    std::filesystem::remove(path, ec);
    ComPtr<ID3DBlob> vertex, code, errors;
    REQUIRE(SUCCEEDED(cache::compile(vs, &vertex, &errors, false)));
    cache::write(path, vertex.Get());
    REQUIRE(cache::read(path));
    ComPtr<ID3D11PixelShader> shader;
    unsigned attempts = 0;
    const auto create = [&](ID3DBlob* bytes) {
        ++attempts;
        return device->CreatePixelShader(bytes->GetBufferPointer(), bytes->GetBufferSize(), nullptr,
                                          shader.ReleaseAndGetAddressOf());
    };
    HRESULT creation{};
    REQUIRE(SUCCEEDED(cache::compile_checked_in(ps, root, &code, &errors, create, creation)));
    REQUIRE(SUCCEEDED(creation));
    CHECK(shader);
    CHECK(attempts == 2);
    auto accepted = cache::read(path);
    REQUIRE(accepted);
    REQUIRE(accepted->GetBufferSize() == code->GetBufferSize());
    CHECK(std::memcmp(accepted->GetBufferPointer(), code->GetBufferPointer(), code->GetBufferSize()) == 0);
    attempts = 0;
    REQUIRE(SUCCEEDED(cache::compile_checked_in(ps, root, &code, &errors, create, creation)));
    CHECK(SUCCEEDED(creation));
    CHECK(attempts == 1);

    // Compilation may succeed even when device creation does not. Do not write that result.
    std::filesystem::remove(path, ec);
    ComPtr<ID3D11VertexShader> wrong_stage;
    REQUIRE(SUCCEEDED(cache::compile_checked_in(ps, root, &code, &errors, [&](ID3DBlob* bytes) {
        return device->CreateVertexShader(bytes->GetBufferPointer(), bytes->GetBufferSize(), nullptr,
                                           wrong_stage.ReleaseAndGetAddressOf());
    }, creation)));
    CHECK(FAILED(creation));
    CHECK_FALSE(std::filesystem::exists(path));
}

TEST_CASE("Host snapshot limits live copies but always refreshes previews and resizes")
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
        nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context)));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 16;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> back;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &back)));
    aimval::HostSnapshot snapshot;
    const auto capture = [&](int frame, bool preview = false) {
        const auto t = aimval::HostSnapshot::Clock::time_point{} +
            std::chrono::duration_cast<aimval::HostSnapshot::Clock::duration>(
                std::chrono::nanoseconds(frame * 1'000'000'000LL / 240));
        return snapshot.capture(device.Get(), context.Get(), back.Get(), preview, t);
    };
    int copies = 0;
    for (int i = 0; i < 240; ++i) copies += capture(i);
    CHECK(copies == 60);
    REQUIRE(capture(240));
    CHECK_FALSE(capture(241));
    REQUIRE(capture(241, true));
    REQUIRE(capture(242));
    desc.Width = 32;
    REQUIRE(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, back.ReleaseAndGetAddressOf())));
    REQUIRE(capture(243));
    REQUIRE(snapshot.texture());
    D3D11_TEXTURE2D_DESC result{};
    snapshot.texture()->GetDesc(&result);
    CHECK(result.Width == 32);
}
