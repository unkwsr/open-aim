#include "av/render/scene_target.hpp"

#include <d3dcompiler.h>
#include <stdexcept>

namespace av
{
using Microsoft::WRL::ComPtr;
namespace
{
void require(HRESULT hr)
{
    if (FAILED(hr))
        throw std::runtime_error("Scene target D3D11 operation failed");
}
constexpr char shader[] = R"(
Texture2D image : register(t0);
SamplerState linearClamp : register(s0);
cbuffer Post : register(b0) { float fxaa; float fade; float2 pad; }
struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
Vertex vs(uint id : SV_VertexID) {
    Vertex v; v.uv = float2((id << 1) & 2, id & 2);
    v.position = float4(v.uv * float2(2,-2) + float2(-1,1), 0, 1); return v;
}
float luma(float3 c) { return dot(c, float3(.299,.587,.114)); }
float3 antiAlias(float2 uv, float3 c) {
    uint w,h; image.GetDimensions(w,h); float2 px = 1.0 / float2(w,h);
    float3 nw = image.Sample(linearClamp,uv+float2(-1,-1)*px).rgb;
    float3 ne = image.Sample(linearClamp,uv+float2(1,-1)*px).rgb;
    float3 sw = image.Sample(linearClamp,uv+float2(-1,1)*px).rgb;
    float3 se = image.Sample(linearClamp,uv+float2(1,1)*px).rgb;
    float m=luma(c), a=luma(nw), b=luma(ne), d=luma(sw), e=luma(se);
    float low=min(m,min(min(a,b),min(d,e))), high=max(m,max(max(a,b),max(d,e)));
    if (high-low < max(.0312,high*.125)) return c;
    float2 dir=float2(-((a+b)-(d+e)), (a+d)-(b+e));
    float reduce=max((a+b+d+e)*(.25*.125),1.0/128.0);
    dir=clamp(dir/(min(abs(dir.x),abs(dir.y))+reduce),-8,8)*px;
    float3 ca=.5*(image.Sample(linearClamp,uv+dir*(1.0/3.0-.5)).rgb+
                  image.Sample(linearClamp,uv+dir*(2.0/3.0-.5)).rgb);
    float3 cb=ca*.5+.25*(image.Sample(linearClamp,uv-dir*.5).rgb+
                           image.Sample(linearClamp,uv+dir*.5).rgb);
    float lb=luma(cb); return lb<low || lb>high ? ca : cb;
}
float4 ps(Vertex v) : SV_TARGET {
    float3 c = image.Sample(linearClamp,v.uv).rgb;
    if (fxaa > 0) c = antiAlias(v.uv, c);
    return float4(c * (1.0 - fade), 1);
})";
} // namespace

unsigned target_samples(ID3D11RenderTargetView *target)
{
    ComPtr<ID3D11Resource> resource;
    target->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    require(resource.As(&texture));
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    return desc.SampleDesc.Count;
}

void target_extent(ID3D11RenderTargetView *target, unsigned &width, unsigned &height)
{
    ComPtr<ID3D11Resource> resource;
    target->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    require(resource.As(&texture));
    D3D11_TEXTURE2D_DESC desc{};
    texture->GetDesc(&desc);
    width = desc.Width;
    height = desc.Height;
}

void set_texture_filter(ID3D11Device *device, ComPtr<ID3D11SamplerState> &state, unsigned value)
{
    D3D11_SAMPLER_DESC desc{};
    state->GetDesc(&desc);
    desc.Filter = value > 1 ? D3D11_FILTER_ANISOTROPIC : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    desc.MaxAnisotropy = valid_anisotropy(value) ? value : 1;
    ComPtr<ID3D11SamplerState> next;
    require(device->CreateSamplerState(&desc, &next));
    state = next;
}

void SceneTarget::reset(ID3D11Device *device, unsigned w, unsigned h, unsigned samples, bool fxaa)
{
    if (samples != 1 && samples != 2 && samples != 4 && samples != 8)
        samples = 1;
    for (auto format : {DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_D24_UNORM_S8_UINT,
                        DXGI_FORMAT_D32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT})
    {
        UINT levels{};
        if (FAILED(device->CheckMultisampleQualityLevels(format, samples, &levels)) || !levels)
            samples = 1;
    }
    if (width_ == w && height_ == h && samples_ == samples && fxaa_ == fxaa)
        return;
    width_ = w;
    height_ = h;
    samples_ = samples;
    fxaa_ = fxaa;
    target_.Reset();
    color_.Reset();
    resolved_.Reset();
    view_.Reset();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = samples;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | (samples == 1 ? D3D11_BIND_SHADER_RESOURCE : 0);
    require(device->CreateTexture2D(&desc, nullptr, &color_));
    require(device->CreateRenderTargetView(color_.Get(), nullptr, &target_));
    if (samples > 1)
    {
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&desc, nullptr, &resolved_));
    }
    require(device->CreateShaderResourceView(resolved_ ? resolved_.Get() : color_.Get(), nullptr,
                                             &view_));
    if (!vs_)
    {
        ComPtr<ID3DBlob> code;
        require(D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr, "vs", "vs_5_0", 0, 0,
                           &code, nullptr));
        require(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                           &vs_));
        code.Reset();
        require(D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr, "ps", "ps_5_0", 0, 0,
                           &code, nullptr));
        require(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                          &ps_));
        D3D11_SAMPLER_DESC sampling{};
        sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampling.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&sampling, &sampler_));
        D3D11_BUFFER_DESC post{};
        post.ByteWidth = 4 * sizeof(float);
        post.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        require(device->CreateBuffer(&post, nullptr, &post_constants_));
    }
}

void SceneTarget::finish(ID3D11DeviceContext *context, ID3D11RenderTargetView *output, float fade,
                         const D3D11_VIEWPORT *frame)
{
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (resolved_)
        context->ResolveSubresource(resolved_.Get(), 0, color_.Get(), 0,
                                    DXGI_FORMAT_R8G8B8A8_UNORM);
    unsigned output_width{}, output_height{};
    target_extent(output, output_width, output_height);
    if (!output_width || !output_height)
    {
        output_width = width_;
        output_height = height_;
    }
    // A 3D render scale below or above 1 leaves the scene size different from
    // the back buffer, so the copy is only valid when both match.
    const bool full_frame = !frame || (frame->TopLeftX <= 0 && frame->TopLeftY <= 0 &&
                                       frame->Width >= float(output_width) &&
                                       frame->Height >= float(output_height));
    const bool same_size = output_width == width_ && output_height == height_ && full_frame;
    if (!full_frame)
    {
        const float black[]{0, 0, 0, 1};
        context->ClearRenderTargetView(output, black);
    }
    if (!fxaa_ && fade == 0 && same_size)
    {
        ComPtr<ID3D11Resource> resource;
        output->GetResource(&resource);
        context->CopyResource(resource.Get(), resolved_ ? resolved_.Get() : color_.Get());
    }
    else
    {
        context->OMSetRenderTargets(1, &output, nullptr);
        const D3D11_VIEWPORT viewport = full_frame
            ? D3D11_VIEWPORT{0, 0, float(output_width), float(output_height), 0, 1}
            : *frame;
        context->RSSetViewports(1, &viewport);
        context->RSSetState(nullptr);
        context->OMSetDepthStencilState(nullptr, 0);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs_.Get(), nullptr, 0);
        context->PSSetShader(ps_.Get(), nullptr, 0);
        const float post[]{fxaa_ ? 1.f : 0.f, fade, 0, 0};
        context->UpdateSubresource(post_constants_.Get(), 0, nullptr, post, 0, 0);
        context->PSSetConstantBuffers(0, 1, post_constants_.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler_.GetAddressOf());
        context->PSSetShaderResources(0, 1, view_.GetAddressOf());
        context->Draw(3, 0);
        ID3D11ShaderResourceView *none{};
        context->PSSetShaderResources(0, 1, &none);
    }
    context->OMSetRenderTargets(1, &output, nullptr);
}
} // namespace av
