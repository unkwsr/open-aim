#include "av/render/scene_target.hpp"

#include <d3d11sdklayers.h>
#include <doctest/doctest.h>
#include <vector>

using Microsoft::WRL::ComPtr;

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
