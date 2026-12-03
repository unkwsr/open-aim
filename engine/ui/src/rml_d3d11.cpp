#include "rml_d3d11.hpp"

#include "av/assets/image.hpp"
#include "av/core/log.hpp"

#include <RmlUi/Core.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char shader[] = R"(
cbuffer Draw : register(b0) {
    column_major float4x4 transform;
    float2 translation;
    float2 scale;
};
struct Vertex {
    float4 position : SV_Position;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
};
Vertex vs(float2 position : POSITION, float4 color : COLOR0, float2 uv : TEXCOORD0) {
    Vertex result;
    float4 p = mul(transform, float4(position + translation, 0, 1));
    result.position = float4(p.xy * scale + float2(-p.w, p.w), 0, p.w);
    result.color = color;
    result.uv = uv;
    return result;
}
Texture2D image : register(t0);
SamplerState image_sampler : register(s0);
float4 ps(Vertex input) : SV_Target {
    return input.color * image.Sample(image_sampler, input.uv);
}
)";

struct Geometry {
    ComPtr<ID3D11Buffer> vertices, indices;
    UINT count{};
};

void require(HRESULT result)
{
    if (FAILED(result)) {
        throw std::runtime_error("Could not initialize the RmlUi D3D11 pipeline");
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    const auto result = D3DCompile(shader, sizeof(shader) - 1, "RmlUi", nullptr, nullptr,
                                   entry, profile, 0, 0, &code, &errors);
    if (errors) {
        log(LogLevel::warning, static_cast<const char*>(errors->GetBufferPointer()));
    }
    require(result);
    return code;
}

}

RmlD3D11::RmlD3D11(ID3D11Device* device, ID3D11DeviceContext* gpu) : device_(device)
{
    ComPtr<ID3D11Device1> device1;
    require(device->QueryInterface(IID_PPV_ARGS(&device1)));
    require(gpu->QueryInterface(IID_PPV_ARGS(&context_)));
    const auto level = device->GetFeatureLevel();
    require(device1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION,
                                              __uuidof(ID3D11Device), nullptr, &ui_state_));

    const auto vs = compile("vs", "vs_4_0");
    const auto ps = compile("ps", "ps_4_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(),
                                        nullptr, &vertex_shader_));
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(),
                                       nullptr, &pixel_shader_));
    constexpr D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Rml::Vertex, position)},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, offsetof(Rml::Vertex, colour)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Rml::Vertex, tex_coord)},
    };
    require(device->CreateInputLayout(elements, UINT(std::size(elements)),
                                       vs->GetBufferPointer(), vs->GetBufferSize(), &layout_));

    const D3D11_BUFFER_DESC draw{80, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&draw, nullptr, &constants_));

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.ScissorEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &raster_));

    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blend, &blend_));

    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
    require(device->CreateDepthStencilState(&depth, &depth_));

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
    require(device->CreateSamplerState(&sampler, &sampler_));

    static constexpr Rml::byte white[] = {255, 255, 255, 255};
    white_.Attach(reinterpret_cast<ID3D11ShaderResourceView*>(
        GenerateTexture({white, std::size(white)}, {1, 1})));
    require(white_ ? S_OK : E_FAIL);
}

void RmlD3D11::begin(int width, int height)
{
    ComPtr<ID3D11RenderTargetView> target;
    context_->OMGetRenderTargets(1, &target, nullptr);
    context_->SwapDeviceContextState(ui_state_.Get(), &prior_state_);
    context_->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
    width_ = width;
    height_ = height;
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context_->RSSetViewports(1, &viewport);
    context_->RSSetState(raster_.Get());
    context_->OMSetBlendState(blend_.Get(), nullptr, UINT_MAX);
    context_->OMSetDepthStencilState(depth_.Get(), 0);
    context_->IASetInputLayout(layout_.Get());
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vertex_shader_.Get(), nullptr, 0);
    context_->VSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context_->PSSetShader(pixel_shader_.Get(), nullptr, 0);
    context_->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    EnableScissorRegion(false);
    SetTransform(nullptr);
}

void RmlD3D11::end()
{
    ID3D11ShaderResourceView* empty{};
    context_->PSSetShaderResources(0, 1, &empty);
    context_->OMSetRenderTargets(0, nullptr, nullptr);
    context_->SwapDeviceContextState(prior_state_.Get(), nullptr);
    prior_state_.Reset();
}

Rml::CompiledGeometryHandle RmlD3D11::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                    Rml::Span<const int> indices)
{
    if (vertices.empty() || indices.empty() ||
        vertices.size() > UINT_MAX / sizeof(Rml::Vertex) ||
        indices.size() > UINT_MAX / sizeof(int)) {
        return 0;
    }
    auto geometry = std::make_unique<Geometry>();
    const D3D11_BUFFER_DESC vb{UINT(vertices.size() * sizeof(Rml::Vertex)),
                               D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
    const D3D11_BUFFER_DESC ib{UINT(indices.size() * sizeof(int)),
                               D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA vertex_data{vertices.data()};
    const D3D11_SUBRESOURCE_DATA index_data{indices.data()};
    if (FAILED(device_->CreateBuffer(&vb, &vertex_data, &geometry->vertices)) ||
        FAILED(device_->CreateBuffer(&ib, &index_data, &geometry->indices))) {
        return 0;
    }
    geometry->count = UINT(indices.size());
    return reinterpret_cast<Rml::CompiledGeometryHandle>(geometry.release());
}

void RmlD3D11::RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation,
                              Rml::TextureHandle texture)
{
    auto* geometry = reinterpret_cast<Geometry*>(handle);
    if (!geometry) {
        return;
    }
    const struct {
        Rml::Matrix4f transform;
        Rml::Vector2f translation, scale;
    } draw{transform_, translation, {2.0f / width_, -2.0f / height_}};
    const UINT stride = sizeof(Rml::Vertex), offset = 0;
    auto* srv = texture ? reinterpret_cast<ID3D11ShaderResourceView*>(texture) : white_.Get();
    context_->UpdateSubresource(constants_.Get(), 0, nullptr, &draw, 0, 0);
    context_->IASetVertexBuffers(0, 1, geometry->vertices.GetAddressOf(), &stride, &offset);
    context_->IASetIndexBuffer(geometry->indices.Get(), DXGI_FORMAT_R32_UINT, 0);
    context_->PSSetShaderResources(0, 1, &srv);
    context_->DrawIndexed(geometry->count, 0, 0);
}

void RmlD3D11::ReleaseGeometry(Rml::CompiledGeometryHandle handle)
{
    delete reinterpret_cast<Geometry*>(handle);
}

Rml::TextureHandle RmlD3D11::LoadTexture(Rml::Vector2i& dimensions, const Rml::String& name)
{
    Rml::String bytes;
    if (!Rml::GetFileInterface()->LoadFile(name, bytes)) {
        return 0;
    }
    try {
        auto image = assets::decode_image(std::as_bytes(std::span(bytes)), name,
                                          assets::ImageUsage::color);
        auto& mip = image.mips.at(0);
        for (size_t index = 0; index < mip.bytes.size(); index += 4) {
            const auto alpha = mip.bytes[index + 3];
            for (size_t component = 0; component < 3; ++component) {
                auto& channel = mip.bytes[index + component];
                channel = Rml::byte((unsigned(channel) * alpha + 127) / 255);
            }
        }
        dimensions = {int(mip.width), int(mip.height)};
        return GenerateTexture(mip.bytes, dimensions);
    } catch (const std::exception& error) {
        log(LogLevel::warning, error.what());
        return 0;
    }
}

Rml::TextureHandle RmlD3D11::GenerateTexture(Rml::Span<const Rml::byte> bytes, Rml::Vector2i size)
{
    constexpr int limit = D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION;
    if (size.x < 1 || size.y < 1 || size.x > limit || size.y > limit ||
        bytes.size() != size_t(size.x) * size.y * 4) {
        return 0;
    }
    const D3D11_TEXTURE2D_DESC desc{UINT(size.x), UINT(size.y), 1, 1,
        DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE};
    const D3D11_SUBRESOURCE_DATA data{bytes.data(), UINT(size.x) * 4};
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11ShaderResourceView> view;
    if (FAILED(device_->CreateTexture2D(&desc, &data, &texture)) ||
        FAILED(device_->CreateShaderResourceView(texture.Get(), nullptr, &view))) {
        return 0;
    }
    return reinterpret_cast<Rml::TextureHandle>(view.Detach());
}

void RmlD3D11::ReleaseTexture(Rml::TextureHandle handle)
{
    if (handle) {
        reinterpret_cast<ID3D11ShaderResourceView*>(handle)->Release();
    }
}

void RmlD3D11::EnableScissorRegion(bool enable)
{
    clip_ = enable;
    const D3D11_RECT full{0, 0, width_, height_};
    context_->RSSetScissorRects(1, clip_ ? &scissor_ : &full);
}

void RmlD3D11::SetScissorRegion(Rml::Rectanglei rectangle)
{
    const int left = std::clamp(rectangle.Left(), 0, width_);
    const int top = std::clamp(rectangle.Top(), 0, height_);
    const int right = std::clamp(rectangle.Right(), left, width_);
    const int bottom = std::clamp(rectangle.Bottom(), top, height_);
    scissor_ = {left, top, right, bottom};
    if (clip_) {
        context_->RSSetScissorRects(1, &scissor_);
    }
}

void RmlD3D11::SetTransform(const Rml::Matrix4f* transform)
{
    transform_ = transform ? *transform : Rml::Matrix4f::Identity();
}

}
