#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "av/assets/scene.hpp"
#include "av/assets/material_cache.hpp"
#include "av/core/asset_trace.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <bit>
#include <stdexcept>

namespace av::render {
struct CookedTextureViews {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> base, mipped;
};

inline bool bc7_supported(ID3D11Device* device, bool /*color*/) {
    // BC7 UNORM and sRGB 2D sampling are mandatory at the 11.0 feature level.
    // Avoid querying optional driver capabilities for every image on a live device.
    return device && device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_0;
}

// A validated full mip chain can be initialized with compressed blocks directly.
// A legacy material samples the same resource through a one-level view.
inline CookedTextureViews create_bc7_views(ID3D11Device* device,const assets::Texture& texture,bool color,bool flip)
{
    const auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    require(device && !flip && color==texture.srgb && texture.format==assets::TextureFormat::bc7 && !texture.mips.empty(),"Incompatible cooked viewmodel texture");
    const auto& base=texture.mips.front();
    require(base.width>0 && base.height>0 && base.width<=16384 && base.height<=16384 &&
            base.width%4==0 && base.height%4==0 && texture.mips.size()==std::bit_width(std::max(base.width,base.height)),"Invalid cooked viewmodel mip chain");
    const auto format=color?DXGI_FORMAT_BC7_UNORM_SRGB:DXGI_FORMAT_BC7_UNORM;
    require(bc7_supported(device,color),"BC7 texture sampling unavailable");
    D3D11_TEXTURE2D_DESC desc{base.width,base.height,static_cast<UINT>(texture.mips.size()),1,format,{1,0},D3D11_USAGE_IMMUTABLE,D3D11_BIND_SHADER_RESOURCE,0,0};
    std::vector<D3D11_SUBRESOURCE_DATA> levels;levels.reserve(texture.mips.size());
    unsigned w=base.width,h=base.height;
    for(const auto& mip:texture.mips) {
        const UINT pitch=((w+3)/4)*16;
        require(mip.width==w && mip.height==h && mip.bytes.size()==std::size_t(pitch)*((h+3)/4),"Invalid cooked viewmodel mip level");
        levels.push_back({mip.bytes.data(),pitch,0});w=std::max(1u,w/2);h=std::max(1u,h/2);
    }
    Microsoft::WRL::ComPtr<ID3D11Texture2D> gpu;
    asset_trace::event("texture.material-bc7-upload", std::format("{}x{} levels={} srgb={}", base.width, base.height, texture.mips.size(), color));
    const auto start=asset_trace::now();
    require(SUCCEEDED(device->CreateTexture2D(&desc,levels.data(),&gpu)),"Create cooked viewmodel texture");
    asset_trace::elapsed("texture.material-bc7-create-cpu",start);
    CookedTextureViews result;
    require(SUCCEEDED(device->CreateShaderResourceView(gpu.Get(),nullptr,&result.mipped)),"View cooked viewmodel texture");
    D3D11_SHADER_RESOURCE_VIEW_DESC base_desc{};result.mipped->GetDesc(&base_desc);base_desc.Texture2D.MipLevels=1;
    require(SUCCEEDED(device->CreateShaderResourceView(gpu.Get(),&base_desc,&result.base)),"View cooked legacy base mip");
    return result;
}

// Several legacy skin effects expect one RGBA8 level and even inspect its alpha bytes.
// Never hand compressed blocks to a RGBA8 upload: their byte length is much smaller.
inline const assets::TextureMip& legacy_rgba_material_base(const assets::Pack& pack,
    const assets::PackedImage& image, bool color)
{
    const auto& texture = assets::material_cache::for_use(pack, image, color, false, false);
    if (texture.format != assets::TextureFormat::rgba8 || texture.mips.empty())
        throw std::runtime_error("Expected a raw legacy material base image");
    const auto& mip = texture.mips.front();
    if (!mip.width || !mip.height || mip.width > 16384 || mip.height > 16384 ||
        mip.bytes.size() != std::size_t(mip.width) * mip.height * 4)
        throw std::runtime_error("Invalid legacy material base image");
    return mip;
}

inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> create_fx_material_base_view(
    ID3D11Device* device, const assets::Pack& pack, const assets::PackedImage& image, bool color)
{
    const auto& texture = assets::material_cache::for_use(pack, image, color, false,
                                                         bc7_supported(device, color));
    if (texture.format == assets::TextureFormat::bc7) {
        try { return create_bc7_views(device, texture, color, false).base; }
        catch (const std::exception&) {
            if (pack.cached_source.empty()) throw;
        }
    }
    const auto& mip = legacy_rgba_material_base(pack, image, color);
    const auto format = color ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    D3D11_TEXTURE2D_DESC desc{mip.width, mip.height, 1, 1, format, {1,0}, D3D11_USAGE_IMMUTABLE,
                             D3D11_BIND_SHADER_RESOURCE, 0, 0};
    const D3D11_SUBRESOURCE_DATA init{mip.bytes.data(), mip.width * 4, 0};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> gpu;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device->CreateTexture2D(&desc, &init, &gpu)) ||
        FAILED(device->CreateShaderResourceView(gpu.Get(), nullptr, &view)))
        throw std::runtime_error("Create legacy effect material view");
    return view;
}
}
