#include "av/render/scene_target.hpp"
#include "../../engine/render/src/shadow_cascades.hpp"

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
#include "../../engine/render/src/map_shader.inc"
    ;
    constexpr char arena[] =
#include "agents/ground_shadow_shader.inc"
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
    for (const char* entry : {"map_vs", "screen_vs", "map_ps", "cutout_ps", "shadow_ps",
                              "copy_ps", "sky_ps", "decode_ps", "ssao_ps"}) {
        compile(source, entry, std::string_view(entry).ends_with("_vs") ? "vs_5_0" : "ps_5_0");
    }
    for (const auto shader : {arena, agent}) {
        compile(shader, "vs", "vs_5_0");
        compile(shader, "ps", "ps_5_0");
    }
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
        const auto fit = fit_shadow_cascade(index, view, projection, sun, map_bounds);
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
            CHECK(fit.casters.Intersects(BoundingBox{caster_center, {.1f, .1f, .1f}}));
        }
    }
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
