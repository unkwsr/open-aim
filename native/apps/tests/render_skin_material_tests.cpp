#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "agents/skin_material.hpp"
#include "av/core/file_layers.hpp"

#include <doctest/doctest.h>
#include <future>

namespace {

using namespace av::agents;
using namespace av::agents::skin_material_detail;
using namespace av::assets;
using F = TextureFormat;

Texture rgba(unsigned width, unsigned height, std::vector<std::uint8_t> bytes)
{
    return {F::rgba8, false, {{width, height, std::move(bytes)}}};
}

} // namespace

TEST_CASE("Cosmetic mip generation preserves color space, coverage and packed channels")
{
    const auto checker = rgba(2, 2, {0,0,0,255, 255,255,255,255, 255,255,255,255, 0,0,0,255});
    const auto color = prepare(checker, Role::albedo, {});
    const auto orm = prepare(checker, Role::orm, {});
    REQUIRE(color.mips.size() == 2);
    REQUIRE(orm.mips.size() == 2);
    CHECK(color.srgb);
    CHECK_FALSE(orm.srgb);
    CHECK(color.mips.back().bytes == std::vector<std::uint8_t>{188,188,188,255});
    CHECK(orm.mips.back().bytes == std::vector<std::uint8_t>{128,128,128,255});
    const auto transparent = rgba(2, 2, {255,0,0,255, 0,255,0,0, 0,255,0,0, 0,255,0,0});
    CHECK(prepare(transparent, Role::albedo, {}).mips.back().bytes == std::vector<std::uint8_t>{255,0,0,64});
    const auto odd = rgba(3, 1, {0,10,20,255, 0,20,40,255, 255,30,60,255});
    CHECK(prepare(odd, Role::orm, {}).mips.back().bytes == std::vector<std::uint8_t>{85,20,40,255});

    SkinMaterialSpec spec;
    spec.color = {.25f, .5f, 1.f, .5f};
    spec.normal_y = -1.f;
    const auto tinted = prepare_map({}, "", Role::albedo, spec);
    CHECK(tinted.mips.front().bytes == std::vector<std::uint8_t>{137,188,255,128});
    const auto normal = prepare(rgba(1, 1, {70,64,200,255}), Role::normal, spec);
    CHECK(normal.mips.front().bytes == std::vector<std::uint8_t>{70,191,200,255});
    const auto neutral_orm = prepare_map({}, "", Role::orm, spec);
    CHECK(neutral_orm.mips.front().bytes == std::vector<std::uint8_t>{255,133,38,0});
    const auto invalid = rgba(2, 2, {0,1,2,3});
    CHECK_THROWS(prepare(invalid, Role::albedo, {}));
}

TEST_CASE("Cosmetic textures keep authored mips and never upload oversized or unsupported chains")
{
    auto chain = rgba(4, 2, std::vector<std::uint8_t>(32, 255));
    chain.mips.push_back({2, 1, {17,30,55,255, 17,30,55,255}});
    const auto prepared = prepare(chain, Role::orm, {});
    REQUIRE(prepared.mips.size() == 3);
    CHECK(prepared.mips[1].bytes == chain.mips[1].bytes);
    CHECK(prepared.mips[2].bytes == std::vector<std::uint8_t>{17,30,55,255});

    const auto oversized = rgba(2048, 1024, std::vector<std::uint8_t>(2048u * 1024u * 4u, 128));
    const auto bounded = prepare(oversized, Role::albedo, {});
    CHECK(bounded.mips.front().width == 1024);
    CHECK(bounded.mips.front().height == 512);
    CHECK(bounded.mips.back().width == 1);
    CHECK(bounded.mips.back().height == 1);
    CHECK(bounded.mips.front().bytes.front() == 128);
    CHECK(oversized.mips.front().width == 2048);

    Texture bc{F::bc7, false, {{4,4,std::vector<std::uint8_t>(16)},
        {2,2,std::vector<std::uint8_t>(16)}, {1,1,std::vector<std::uint8_t>(16)}}};
    const auto compressed = prepare(bc, Role::albedo, {});
    CHECK(compressed.srgb);
    CHECK(compressed.mips[1].bytes == bc.mips[1].bytes);
    SkinMaterialSpec spec;
    spec.color[0] = .5f;
    CHECK_THROWS(prepare(bc, Role::albedo, spec));
    bc.mips.pop_back();
    CHECK_THROWS(prepare(bc, Role::albedo, {}));
    bc.format = F::bc5;
    CHECK_THROWS(prepare(bc, Role::normal, {}));

    Pack pack;
    pack.images.push_back({"aim-ui/collection/sample.png", rgba(1, 1, {10,20,30,40})});
    CHECK(prepare_map(pack, "../aim-ui/collection/sample.png", Role::albedo, {}).mips.front().bytes[0] == 10);
    CHECK(prepare_map(pack, "/aim-ui/collection/sample.png", Role::albedo, {}).mips.front().bytes[3] == 40);
    CHECK_THROWS(prepare_map(pack, "not-present.png", Role::albedo, {}));
}

TEST_CASE("Immutable cosmetic material uploads all mips on a D3D11 worker")
{
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                 D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, nullptr))) {
        MESSAGE("D3D11 WARP unavailable");
        return;
    }
    Pack pack;
    pack.images.push_back({"aim-viewmodel/test.png", rgba(2,2,std::vector<std::uint8_t>(16,255))});
    SkinMaterialSpec spec;
    spec.albedo = "test.png";
    auto worker = std::async(std::launch::async, [&] { return make_skin_material(device.Get(), pack, spec); });
    const auto material = worker.get();
    CHECK(material.bytes == 28); // RGBA8 albedo 2x2 + 1x1, two 1x1 linear defaults
    REQUIRE(material.albedo.Get());
    REQUIRE(material.normal.Get());
    REQUIRE(material.orm.Get());
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    material.albedo->GetDesc(&view);
    CHECK(view.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB);
    CHECK(view.Texture2D.MipLevels == 2);
    material.orm->GetDesc(&view);
    CHECK(view.Format == DXGI_FORMAT_R8G8B8A8_UNORM);
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;
    material.albedo->GetResource(resource.GetAddressOf());
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    REQUIRE(SUCCEEDED(resource.As(&texture)));
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    CHECK(desc.Usage == D3D11_USAGE_IMMUTABLE);
    CHECK(desc.MiscFlags == 0);
    spec.normal = "missing.png";
    CHECK_THROWS(make_skin_material(device.Get(), pack, spec));
}

TEST_CASE("A staged Holoflare cosmetic keeps every full RGB map bounded")
{
    const auto path = av::pack_root(AV_TEST_SOURCE_ROOT) / "viewmodels/holoflare.pack";
    if (!std::filesystem::is_regular_file(path)) { MESSAGE("Optional local Holoflare pack not staged"); return; }
    const auto pack = read_skin_pack(path);
    SkinMaterialSpec spec;
    spec.albedo = "../aim-ui/collection/holoflare-color.png";
    spec.normal = "../aim-ui/collection/holoflare-normal.png";
    spec.orm = "../aim-ui/collection/holoflare-orm.png";
    for (const auto& [map, role] : {std::pair{spec.albedo,Role::albedo}, {spec.normal,Role::normal}, {spec.orm,Role::orm}}) {
        const auto tex = prepare_map(pack, map, role, spec);
        REQUIRE_FALSE(tex.mips.empty());
        CHECK(tex.mips.front().width <= max_size);
        CHECK(tex.mips.front().height <= max_size);
        CHECK(tex.mips.back().width == 1);
        CHECK(tex.mips.back().height == 1);
        CHECK(tex.srgb == (role == Role::albedo));
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    if (SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                    D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, nullptr))) {
        auto worker = std::async(std::launch::async, [&] { return make_skin_material(device.Get(), pack, spec); });
        const auto material = worker.get();
        CHECK(material.bytes <= 16u * 1024u * 1024u);
        REQUIRE(material.albedo.Get());
        REQUIRE(material.normal.Get());
        REQUIRE(material.orm.Get());
    } else MESSAGE("D3D11 WARP unavailable for local pack upload");
}
