#include "headhunter_sight.hpp"

// headhunter-ads-v1: Chamber Headhunter ADS reflex sight.
// port: original/app/site/aim-ads/reflex/headhunter-sight.mjs (createHeadhunterSight)

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;

constexpr float kDistance = 0.35f;

constexpr char sight_shader[] = R"(
cbuffer Layer : register(b0) {
    float4x4 mvp;
    float4 colorA; // xyz, w power
    float4 colorB; // xyz, w multiply
    float4 params; // x alpha, y fade, z kind (0 frame, 1 dots)
};
Texture2D map : register(t0);
Texture2D mask : register(t1);
SamplerState smp : register(s0);
struct In {
    float3 position : POSITION;
    float2 uv : TEXCOORD0;
};
struct Out {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};
Out vs(In input) {
    Out o;
    o.position = mul(mvp, float4(input.position, 1.0));
    o.uv = input.uv;
    return o;
}
float3 linear_to_srgb(float3 c) {
    float3 x = max(c, 0.0);
    return lerp(x * 12.92, 1.055 * pow(x, 1.0 / 2.4) - 0.055, step(0.0031308, x));
}
float4 ps(Out input) : SV_Target {
    if (params.z < 0.5) {
        float2 m = mask.Sample(smp, input.uv).rg;
        float v = pow(max(0.0, map.Sample(smp, input.uv).r), colorA.w) * colorB.w * (1.0 - m.g);
        float3 c = lerp(colorA.xyz, colorB.xyz, v * v) * (params.x * 0.42);
        return float4(linear_to_srgb(c * v * params.y), 1.0);
    } else {
        float v = map.Sample(smp, input.uv).r;
        float3 c = lerp(colorA.xyz, colorB.xyz, v) * v * params.x * params.y * 3.0;
        return float4(linear_to_srgb(c), 1.0);
    }
}
)";

struct Vertex {
    float x, y, z;
    float u, v;
};

struct alignas(16) LayerConstants {
    glm::mat4 mvp;
    std::array<float, 4> color_a;
    std::array<float, 4> color_b;
    std::array<float, 4> params;
};

struct SightMesh {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    UINT index_count{};
};

struct SightLayer {
    std::string mesh_key;
    int kind{0}; // 0 frame, 1 dots
    glm::mat4 local_model{1.f};
    std::array<float, 3> color_a{1.f, 1.f, 1.f};
    std::array<float, 3> color_b{1.f, 1.f, 1.f};
    float power{1.f};
    float multiply{1.f};
    float alpha{1.f};
};

ComPtr<ID3DBlob> compile_shader(const char* source, const char* entry, const char* target)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = av::render::cached_compile(source, std::strlen(source), nullptr, nullptr, nullptr,
                                  entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  &code, &errors);
    if (FAILED(hr)) {
        std::string msg = "HeadhunterSight shader compile failed";
        if (errors) {
            msg.append(": ").append(static_cast<const char*>(errors->GetBufferPointer()),
                                    errors->GetBufferSize());
        }
        throw std::runtime_error(msg);
    }
    return code;
}

ComPtr<ID3D11ShaderResourceView> upload_texture(ID3D11Device* device, const std::filesystem::path& file)
{
    const auto bytes = assets::read_asset_bytes(file);
    const auto decoded = assets::decode_image(bytes, file.filename().string(), assets::ImageUsage::linear);
    const auto& mip = decoded.mips.front();
    D3D11_TEXTURE2D_DESC td{};
    td.Width = mip.width;
    td.Height = mip.height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{mip.bytes.data(), mip.width * 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(device->CreateTexture2D(&td, &init, &tex)) ||
        FAILED(device->CreateShaderResourceView(tex.Get(), nullptr, &srv))) {
        throw std::runtime_error("Create HeadhunterSight texture failed");
    }
    return srv;
}

} // namespace

struct HeadhunterSight::Impl {
    bool ready{false};
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> cb;
    ComPtr<ID3D11ShaderResourceView> map_srv;
    ComPtr<ID3D11ShaderResourceView> mask_srv;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> additive;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11RasterizerState> raster;
    std::unordered_map<std::string, SightMesh> meshes;
    std::vector<SightLayer> layers;
};

HeadhunterSight::HeadhunterSight(ID3D11Device* device, const std::filesystem::path& root)
    : impl_(std::make_unique<Impl>())
{
    const auto layers_fs = FileLayers::from_content(root);
    const auto sight_file = layers_fs.resolve("aim-ads/reflex/headhunter-sight/sight.json");
    const auto center_file = layers_fs.resolve("aim-ads/reflex/headhunter-sight/Deadeye_ADS_Center.png");
    const auto mask_file = layers_fs.resolve("aim-ads/reflex/headhunter-sight/Deadeye_ADS_Mask.png");
    if (!sight_file || !center_file || !mask_file) {
        return;
    }

    const auto doc = read_json(*sight_file);
    for (const auto& [key, m] : doc.at("meshes").items()) {
        const auto& pos = m.at("position");
        const auto& uv = m.at("uv");
        const auto& idx = m.at("index");
        const std::size_t vcount = pos.size() / 3;
        std::vector<Vertex> verts(vcount);
        for (std::size_t i = 0; i < vcount; ++i) {
            verts[i] = {
                pos.at(i * 3 + 0).get<float>(),
                pos.at(i * 3 + 1).get<float>(),
                pos.at(i * 3 + 2).get<float>(),
                uv.at(i * 2 + 0).get<float>(),
                uv.at(i * 2 + 1).get<float>(),
            };
        }
        std::vector<std::uint16_t> indices(idx.size());
        for (std::size_t i = 0; i < idx.size(); ++i) {
            indices[i] = idx.at(i).get<std::uint16_t>();
        }
        SightMesh sm;
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth = static_cast<UINT>(verts.size() * sizeof(Vertex));
        vb.Usage = D3D11_USAGE_IMMUTABLE;
        vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vb_data{verts.data(), 0, 0};
        device->CreateBuffer(&vb, &vb_data, &sm.vb);

        D3D11_BUFFER_DESC ib{};
        ib.ByteWidth = static_cast<UINT>(indices.size() * sizeof(std::uint16_t));
        ib.Usage = D3D11_USAGE_IMMUTABLE;
        ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA ib_data{indices.data(), 0, 0};
        device->CreateBuffer(&ib, &ib_data, &sm.ib);
        sm.index_count = static_cast<UINT>(indices.size());
        impl_->meshes.emplace(key, std::move(sm));
    }

    for (const auto& item : doc.at("layers")) {
        SightLayer layer;
        layer.mesh_key = item.at("mesh").get<std::string>();
        const auto kind = item.at("kind").get<std::string>();
        layer.kind = (kind == "dots") ? 1 : 0;
        const float scale = item.value("scale", 1.0f);
        const float unit = 0.01f * scale;
        const auto size = item.at("size").get<std::array<float, 2>>();
        const auto offset = item.value("offset", std::array<float, 3>{0.f, 0.f, 0.f});
        const float turn = item.value("turn", 0.0f);
        const glm::mat4 mesh_mat =
            glm::rotate(glm::mat4{1.f}, glm::half_pi<float>(), {0.f, 1.f, 0.f}) *
            glm::scale(glm::mat4{1.f}, {unit, unit * size[0], unit * size[1]});
        const glm::mat4 holder_mat =
            glm::translate(glm::mat4{1.f}, {offset[0] * 0.01f, offset[1] * 0.01f, offset[2] * 0.01f}) *
            glm::rotate(glm::mat4{1.f}, turn * glm::two_pi<float>(), {0.f, 0.f, 1.f});
        const glm::mat4 group_mat = glm::translate(glm::mat4{1.f}, {0.f, 0.f, -kDistance});
        layer.local_model = group_mat * holder_mat * mesh_mat;
        if (item.contains("colorA")) layer.color_a = item.at("colorA").get<std::array<float, 3>>();
        if (item.contains("colorB")) layer.color_b = item.at("colorB").get<std::array<float, 3>>();
        layer.power = item.value("power", 1.0f);
        layer.multiply = item.value("multiply", 1.0f);
        layer.alpha = item.at("alpha").get<float>();
        impl_->layers.push_back(std::move(layer));
    }

    impl_->map_srv = upload_texture(device, *center_file);
    impl_->mask_srv = upload_texture(device, *mask_file);

    const auto vs = compile_shader(sight_shader, "vs", "vs_5_0");
    const auto ps = compile_shader(sight_shader, "ps", "ps_5_0");
    device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &impl_->vs);
    device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &impl_->ps);
    const D3D11_INPUT_ELEMENT_DESC desc[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    device->CreateInputLayout(desc, 2, vs->GetBufferPointer(), vs->GetBufferSize(), &impl_->layout);

    D3D11_BUFFER_DESC cb{sizeof(LayerConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&cb, nullptr, &impl_->cb);

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &impl_->sampler);

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bd, &impl_->additive);

    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = FALSE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    device->CreateDepthStencilState(&dd, &impl_->depth_state);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = FALSE;
    rd.MultisampleEnable = TRUE;
    device->CreateRasterizerState(&rd, &impl_->raster);

    impl_->ready = true;
}

HeadhunterSight::~HeadhunterSight() = default;

bool HeadhunterSight::ready() const
{
    return impl_->ready;
}

void HeadhunterSight::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                           unsigned width, unsigned height, const glm::mat4& projection, float fade)
{
    if (!impl_->ready || fade <= 1e-4f || width == 0 || height == 0) {
        return;
    }
    const float clamped = std::clamp(fade, 0.f, 1.f);
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(impl_->additive.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(impl_->depth_state.Get(), 0);
    context->RSSetState(impl_->raster.Get());
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->IASetInputLayout(impl_->layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(impl_->vs.Get(), nullptr, 0);
    context->PSSetShader(impl_->ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, impl_->cb.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, impl_->cb.GetAddressOf());
    const std::array<ID3D11ShaderResourceView*, 2> srvs{impl_->map_srv.Get(), impl_->mask_srv.Get()};
    context->PSSetShaderResources(0, 2, srvs.data());
    ID3D11SamplerState* smp = impl_->sampler.Get();
    context->PSSetSamplers(0, 1, &smp);

    const UINT stride = sizeof(Vertex);
    const UINT offset = 0;
    for (const auto& layer : impl_->layers) {
        const auto it = impl_->meshes.find(layer.mesh_key);
        if (it == impl_->meshes.end()) {
            continue;
        }
        const auto& mesh = it->second;
        LayerConstants lc{};
        lc.mvp = projection * layer.local_model;
        lc.color_a = {layer.color_a[0], layer.color_a[1], layer.color_a[2], layer.power};
        lc.color_b = {layer.color_b[0], layer.color_b[1], layer.color_b[2], layer.multiply};
        lc.params = {layer.alpha, clamped, float(layer.kind), 0.f};
        context->UpdateSubresource(impl_->cb.Get(), 0, nullptr, &lc, 0, 0);
        context->IASetVertexBuffers(0, 1, mesh.vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(mesh.ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->DrawIndexed(mesh.index_count, 0, 0);
    }
}

} // namespace av
