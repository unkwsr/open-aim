#pragma once

#include "av/render/d3d11_renderer.hpp"

#include <DirectXMath.h>
#include <array>
#include <stdexcept>

namespace av::map_detail {

struct SsaoParams {
    std::array<float, 4> projection{};
    std::array<float, 4> extent{};
};

struct SsaoTargets {
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> depth_view;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    unsigned width{}, height{};

    void reset(ID3D11Device* device, unsigned w, unsigned h)
    {
        if (w == width && h == height) {
            return;
        }
        D3D11_TEXTURE2D_DESC desc{w, h, 1, 1, DXGI_FORMAT_R32_TYPELESS, {1, 0},
            D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE};
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        require(device->CreateTexture2D(&desc, nullptr, &texture), "Create SSAO depth");
        D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
        dsv.Format = DXGI_FORMAT_D32_FLOAT;
        dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        require(device->CreateDepthStencilView(texture.Get(), &dsv, depth.ReleaseAndGetAddressOf()),
                "Create SSAO depth DSV");
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R32_FLOAT;
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = 1;
        require(device->CreateShaderResourceView(texture.Get(), &srv,
                depth_view.ReleaseAndGetAddressOf()), "Create SSAO depth SRV");
        desc.Format = DXGI_FORMAT_R8_UNORM;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&desc, nullptr, texture.ReleaseAndGetAddressOf()),
                "Create SSAO texture");
        require(device->CreateRenderTargetView(texture.Get(), nullptr, target.ReleaseAndGetAddressOf()),
                "Create SSAO RTV");
        require(device->CreateShaderResourceView(texture.Get(), nullptr, view.ReleaseAndGetAddressOf()),
                "Create SSAO SRV");
        width = w;
        height = h;
    }

    [[nodiscard]] SsaoParams parameters(const DirectX::XMFLOAT4X4& projection,
                                        unsigned output_width, unsigned output_height) const
    {
        return {{1 / projection._11, 1 / projection._22, projection._33, projection._43},
                {static_cast<float>(width), static_cast<float>(height),
                 1.f / output_width, 1.f / output_height}};
    }

private:
    static void require(HRESULT result, const char* operation)
    {
        if (FAILED(result)) {
            throw std::runtime_error(operation);
        }
    }
};

}
