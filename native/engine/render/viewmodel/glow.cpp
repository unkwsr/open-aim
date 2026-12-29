#include "glow.hpp"

#include <d3d11.h>
#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <wrl/client.h>

#include <array>
#include <climits>
#include <stdexcept>
#include <string>
#include <vector>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;

constexpr const char shader[] =
#include "glow_shader.inc"
;

struct Constants {
    std::array<float, 4> texel{};
    std::array<float, 4> mix{};
    std::array<float, 4> flags{};
};

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

struct Target {
    ComPtr<ID3D11Texture2D> texture;  // render target, multisampled like the frame when asked
    ComPtr<ID3D11Texture2D> resolved; // single sample copy for sampling, when multisampled
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    unsigned width{};
    unsigned height{};
    unsigned samples{1};
    DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};
};

Target make_target(ID3D11Device* device, unsigned width, unsigned height, DXGI_FORMAT format,
                   bool render, unsigned samples = 1)
{
    Target target;
    target.width = width;
    target.height = height;
    target.samples = samples;
    target.format = format;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = format;
    desc.SampleDesc.Count = samples;
    desc.BindFlags = (render ? D3D11_BIND_RENDER_TARGET : 0) |
                     (samples == 1 ? D3D11_BIND_SHADER_RESOURCE : 0);
    require(device->CreateTexture2D(&desc, nullptr, &target.texture), "Create glow target");
    if (render) {
        require(device->CreateRenderTargetView(target.texture.Get(), nullptr, &target.rtv),
                "Create glow target view");
    }
    if (samples > 1) {
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&desc, nullptr, &target.resolved), "Create glow resolve");
    }
    require(device->CreateShaderResourceView(
                target.resolved ? target.resolved.Get() : target.texture.Get(), nullptr, &target.srv),
            "Create glow sampler view");
    return target;
}

bool decodes_srgb(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

bool holds_codes(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_B8G8R8A8_UNORM ||
           format == DXGI_FORMAT_R10G10B10A2_UNORM;
}

// Copies a frame target into a single sample texture of the same format.
void copy_frame(ID3D11DeviceContext* context, ID3D11RenderTargetView* view, Target& into)
{
    ComPtr<ID3D11Resource> resource;
    view->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    require(resource.As(&texture), "Read the glow frame");
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    if (desc.SampleDesc.Count > 1) {
        context->ResolveSubresource(into.texture.Get(), 0, texture.Get(), 0, desc.Format);
    } else {
        context->CopyResource(into.texture.Get(), texture.Get());
    }
}

}

struct ViewmodelGlow::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> screen_vs;
    ComPtr<ID3D11PixelShader> threshold_ps;
    ComPtr<ID3D11PixelShader> down_ps;
    ComPtr<ID3D11PixelShader> up_ps;
    ComPtr<ID3D11PixelShader> composite_ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> replace;
    ComPtr<ID3D11BlendState> add;
    ComPtr<ID3D11DepthStencilState> no_depth;
    ComPtr<ID3D11RasterizerState> raster;

    D3D11_TEXTURE2D_DESC frame{};
    Target before;
    Target after;
    Target emissive;
    std::vector<Target> mips;
    bool has_before{};
    bool has_emissive{};

    void prepare(ID3D11RenderTargetView* view)
    {
        ComPtr<ID3D11Resource> resource;
        view->GetResource(&resource);
        ComPtr<ID3D11Texture2D> texture;
        require(resource.As(&texture), "Read the glow frame");
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        if (desc.Width == frame.Width && desc.Height == frame.Height &&
            desc.Format == frame.Format && desc.SampleDesc.Count == frame.SampleDesc.Count &&
            before.texture) {
            return;
        }
        // Typeless or odd frames cannot be copied into a sampled texture of the same format.
        if (!holds_codes(desc.Format) && !decodes_srgb(desc.Format) &&
            desc.Format != DXGI_FORMAT_R16G16B16A16_FLOAT &&
            desc.Format != DXGI_FORMAT_R11G11B10_FLOAT) {
            throw std::runtime_error("Glow: unsupported frame format " +
                                     std::to_string(static_cast<int>(desc.Format)));
        }
        frame = {};
        mips.clear();
        before = make_target(device.Get(), desc.Width, desc.Height, desc.Format, false);
        after = make_target(device.Get(), desc.Width, desc.Height, desc.Format, false);
        emissive = make_target(device.Get(), desc.Width, desc.Height,
                               DXGI_FORMAT_R16G16B16A16_FLOAT, true, desc.SampleDesc.Count);
        for (const auto size : glow::mip_chain(desc.Width, desc.Height)) {
            mips.push_back(make_target(device.Get(), size.width, size.height,
                                       DXGI_FORMAT_R11G11B10_FLOAT, true));
        }
        frame = desc;
    }
};

ViewmodelGlow::ViewmodelGlow(ID3D11Device* device) : impl_(std::make_unique<Impl>())
{
    auto& s = *impl_;
    s.device = device;
    const auto compile = [&](const char* entry, const char* profile) {
        ComPtr<ID3DBlob> code;
        ComPtr<ID3DBlob> errors;
        const auto status = av::render::cached_compile(shader, sizeof(shader) - 1, "glow_shader.inc", nullptr,
                                       nullptr, entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                       &code, &errors);
        if (FAILED(status)) {
            std::string message = "Compile glow shader ";
            message += entry;
            if (errors) {
                message += ": ";
                message.append(static_cast<const char*>(errors->GetBufferPointer()),
                               errors->GetBufferSize());
            }
            throw std::runtime_error(message);
        }
        return code;
    };
    const auto vs = compile("vs_screen", "vs_5_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr,
                                       &s.screen_vs), "Create glow vertex shader");
    const auto pixel = [&](const char* entry, ComPtr<ID3D11PixelShader>& out) {
        const auto code = compile(entry, "ps_5_0");
        require(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                          &out), "Create glow pixel shader");
    };
    pixel("ps_threshold", s.threshold_ps);
    pixel("ps_down", s.down_ps);
    pixel("ps_up", s.up_ps);
    pixel("ps_composite", s.composite_ps);

    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(Constants);
    buffer.Usage = D3D11_USAGE_DEFAULT;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    require(device->CreateBuffer(&buffer, nullptr, &s.constants), "Create glow constants");

    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampling, &s.sampler), "Create glow sampler");

    D3D11_BLEND_DESC blending{};
    auto& target = blending.RenderTarget[0];
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blending, &s.replace), "Create glow copy blend");
    target.BlendEnable = TRUE;
    target.SrcBlend = target.DestBlend = D3D11_BLEND_ONE;
    target.SrcBlendAlpha = D3D11_BLEND_ZERO;
    target.DestBlendAlpha = D3D11_BLEND_ONE;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_GREEN |
                                   D3D11_COLOR_WRITE_ENABLE_BLUE;
    require(device->CreateBlendState(&blending, &s.add), "Create glow add blend");

    D3D11_DEPTH_STENCIL_DESC flat{};
    require(device->CreateDepthStencilState(&flat, &s.no_depth), "Create glow depth state");
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = TRUE;
    require(device->CreateRasterizerState(&rasterizer, &s.raster), "Create glow rasterizer");
}

ViewmodelGlow::~ViewmodelGlow() = default;

void ViewmodelGlow::snapshot(ID3D11DeviceContext* context, ID3D11RenderTargetView* target)
{
    auto& s = *impl_;
    if (!target) return;
    s.prepare(target);
    // Copy with the frame unbound, then put the caller's targets back.
    ID3D11RenderTargetView* views[1]{};
    ID3D11DepthStencilView* depth{};
    context->OMGetRenderTargets(1, views, &depth);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    copy_frame(context, target, s.before);
    context->OMSetRenderTargets(1, views, depth);
    if (views[0]) views[0]->Release();
    if (depth) depth->Release();
    s.has_before = true;
}

ID3D11RenderTargetView* ViewmodelGlow::emissive_layer(ID3D11DeviceContext* context,
                                                      ID3D11RenderTargetView* target)
{
    auto& s = *impl_;
    if (!target) return nullptr;
    s.prepare(target);
    const float clear[4]{0, 0, 0, 0};
    context->ClearRenderTargetView(s.emissive.rtv.Get(), clear);
    s.has_emissive = true;
    return s.emissive.rtv.Get();
}

void ViewmodelGlow::cancel() noexcept
{
    impl_->has_before = false;
    impl_->has_emissive = false;
}

void ViewmodelGlow::finish(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                           const glow::Look& look, float strength)
{
    auto& s = *impl_;
    const bool emissive = s.has_emissive;
    const bool effects = s.has_before && look.fx > 0;
    s.has_before = s.has_emissive = false;
    if (!target || !(strength > 0) || look.strength <= 0 || (!emissive && !effects)) return;
    s.prepare(target);
    if (s.mips.empty()) return;

    // Keep the caller's bindings; the viewmodel and the frame loop draw on after this.
    ID3D11RenderTargetView* old_views[1]{};
    ID3D11DepthStencilView* old_depth{};
    context->OMGetRenderTargets(1, old_views, &old_depth);
    UINT viewport_count = 1;
    D3D11_VIEWPORT old_viewport{};
    context->RSGetViewports(&viewport_count, &old_viewport);

    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (effects) copy_frame(context, target, s.after);
    if (emissive && s.emissive.resolved) {
        context->ResolveSubresource(s.emissive.resolved.Get(), 0, s.emissive.texture.Get(), 0,
                                    s.emissive.format);
    }

    const bool codes = holds_codes(s.frame.Format);
    const auto set_constants = [&](const Target& source) {
        Constants c;
        c.texel = {1.f / static_cast<float>(source.width), 1.f / static_cast<float>(source.height),
                   look.threshold, look.knee};
        c.mix = {look.fx, look.radius, look.strength * strength, codes ? 1.f : 0.f};
        c.flags = {emissive ? 1.f : 0.f, effects ? 1.f : 0.f, 0.f, 0.f};
        context->UpdateSubresource(s.constants.Get(), 0, nullptr, &c, 0, 0);
    };
    const auto pass = [&](ID3D11PixelShader* ps, ID3D11RenderTargetView* destination,
                          unsigned width, unsigned height) {
        const D3D11_VIEWPORT port{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        context->RSSetViewports(1, &port);
        context->OMSetRenderTargets(1, &destination, nullptr);
        context->PSSetShader(ps, nullptr, 0);
        context->Draw(3, 0);
        ID3D11ShaderResourceView* none[4]{};
        context->PSSetShaderResources(0, 4, none);
        context->OMSetRenderTargets(0, nullptr, nullptr);
    };

    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(s.screen_vs.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetSamplers(0, 1, s.sampler.GetAddressOf());
    context->OMSetDepthStencilState(s.no_depth.Get(), 0);
    context->RSSetState(s.raster.Get());
    context->OMSetBlendState(s.replace.Get(), nullptr, UINT_MAX);

    // Threshold at half size, then down the chain.
    set_constants(s.emissive);
    {
        ID3D11ShaderResourceView* inputs[3]{emissive ? s.emissive.srv.Get() : nullptr,
                                            effects ? s.before.srv.Get() : nullptr,
                                            effects ? s.after.srv.Get() : nullptr};
        context->PSSetShaderResources(0, 3, inputs);
        pass(s.threshold_ps.Get(), s.mips[0].rtv.Get(), s.mips[0].width, s.mips[0].height);
    }
    for (std::size_t i = 1; i < s.mips.size(); ++i) {
        set_constants(s.mips[i - 1]);
        context->PSSetShaderResources(0, 1, s.mips[i - 1].srv.GetAddressOf());
        pass(s.down_ps.Get(), s.mips[i].rtv.Get(), s.mips[i].width, s.mips[i].height);
    }
    // Up the chain, each level adding its blurred wider neighbour.
    context->OMSetBlendState(s.add.Get(), nullptr, UINT_MAX);
    for (std::size_t i = s.mips.size() - 1; i > 0; --i) {
        set_constants(s.mips[i]);
        context->PSSetShaderResources(0, 1, s.mips[i].srv.GetAddressOf());
        pass(s.up_ps.Get(), s.mips[i - 1].rtv.Get(), s.mips[i - 1].width, s.mips[i - 1].height);
    }
    // Add onto the frame. The current color comes from the after copy (made above when effects
    // bloom, else made here).
    if (codes && !effects) copy_frame(context, target, s.after);
    set_constants(s.after);
    {
        ID3D11ShaderResourceView* inputs[4]{nullptr, nullptr, s.after.srv.Get(),
                                            s.mips[0].srv.Get()};
        context->PSSetShaderResources(0, 4, inputs);
        pass(s.composite_ps.Get(), target, s.frame.Width, s.frame.Height);
    }

    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->OMSetRenderTargets(1, old_views, old_depth);
    if (viewport_count) context->RSSetViewports(1, &old_viewport);
    if (old_views[0]) old_views[0]->Release();
    if (old_depth) old_depth->Release();
}

}
