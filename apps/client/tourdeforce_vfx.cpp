#include "tourdeforce_vfx.hpp"

// tourdeforce-vfx-v1: Chamber Tour de Force bullet tracer beam.
// port: original/app/site/aim-tracers/tour-de-force.mjs (createTourTracer)
// port: original/app/site/aim-tracers/tour-de-force-data.mjs

#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <glm/geometric.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <string>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;

constexpr int kCapacity = 16;
constexpr double kLifetime = 1.2;
constexpr float kWidth = 0.4f;
constexpr float kTileDistance = 5.0f;

// port: tour-de-force-data.mjs
struct Table {
    float time_scale;
    int entry_count;
    int entry_stride;
    const float* values;
};

constexpr std::array<float, 48> kSizeValues = {
    0.0f, 0.0f, 0.0f,
    0.33333334f, 0.33333334f, 0.33333334f,
    0.6666667f, 0.6666667f, 0.6666667f,
    0.9905512f, 0.9905512f, 0.9905512f,
    1.0f, 1.0f, 1.0f,
    1.0285714f, 1.0285714f, 1.0285714f,
    1.0857143f, 1.0857143f, 1.0857143f,
    1.1428572f, 1.1428572f, 1.1428572f,
    1.2f, 1.2f, 1.2f,
    1.2571429f, 1.2571429f, 1.2571429f,
    1.3142858f, 1.3142858f, 1.3142858f,
    1.3714286f, 1.3714286f, 1.3714286f,
    1.4285715f, 1.4285715f, 1.4285715f,
    1.4857144f, 1.4857144f, 1.4857144f,
    1.5428572f, 1.5428572f, 1.5428572f,
    1.6f, 1.6f, 1.6f,
};

constexpr std::array<float, 6> kColorValues = {
    0.0f, 0.0f, 0.0f,
    1.0f, 1.0f, 1.0f,
};

constexpr std::array<float, 16> kAlphaValues = {
    0.0f, 0.33333334f, 0.6666667f, 0.9871496f,
    0.88f, 0.76f, 0.64f, 0.52f,
    0.39999998f, 0.27999994f, 0.15999997f, 0.08888887f,
    0.066666655f, 0.044444423f, 0.022222213f, 0.0f,
};

constexpr Table kSizeTable{14.999999f, 16, 3, kSizeValues.data()};
constexpr Table kColorTable{1.6666666f, 2, 3, kColorValues.data()};
constexpr Table kAlphaTable{14.999999f, 16, 1, kAlphaValues.data()};

float sample_table(const Table& table, float t)
{
    const float x = std::max(0.0f, t * table.time_scale);
    const int a = std::min(table.entry_count - 1, static_cast<int>(std::floor(x)));
    const int b = std::min(table.entry_count - 1, a + 1);
    const float u = x - std::floor(x);
    return table.values[a * table.entry_stride] * (1.0f - u) +
           table.values[b * table.entry_stride] * u;
}

constexpr char tour_shader[] = R"(
cbuffer Frame : register(b0) {
    row_major float4x4 view_projection;
    float4 team_color;
};
struct In {
    float3 position : POSITION;
    float3 beam : TEXCOORD0;
    float2 uv : TEXCOORD1;
};
struct Out {
    float4 position : SV_Position;
    float3 beam : TEXCOORD0;
    float2 uv : TEXCOORD1;
};
Out vs(In input) {
    Out o;
    o.position = mul(float4(input.position, 1.0), view_projection);
    o.beam = input.beam;
    o.uv = input.uv;
    return o;
}
float3 linear_to_srgb(float3 c) {
    float3 x = max(c, 0.0);
    return lerp(x * 12.92, 1.055 * pow(x, 1.0 / 2.4) - 0.055, step(0.0031308, x));
}
float4 ps(Out input) : SV_Target {
    float edge = abs(input.uv.y - 0.5);
    float core = 1.0 - smoothstep(0.008, 0.035, edge);
    float wave = sin(input.uv.x * input.beam.z * 6.283185 + input.beam.x * 8.0) * 0.12;
    float ribbon = 1.0 - smoothstep(0.012, 0.055, abs(input.uv.y - 0.5 - wave));
    float halo = exp(-edge * edge * 180.0);
    float a = (core * 0.95 + ribbon * 0.28 + halo * 0.12) * input.beam.y;
    float3 color = team_color.rgb * (core * 0.8 + ribbon * 0.5 + halo * 0.15) + float3(0.5, 0.3, 0.7) * core;
    return float4(linear_to_srgb(color), a);
}
)";

struct BeamVertex {
    float x, y, z;
    float age, alpha, repeats;
    float u, v;
};

struct alignas(16) FrameConstants {
    float view_projection[16];
    float team_color[4];
};

ComPtr<ID3DBlob> compile_shader(const char* source, const char* entry, const char* target)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr,
                                  entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  &code, &errors);
    if (FAILED(hr)) {
        std::string msg = "TourDeForceVfx shader compile failed";
        if (errors) {
            msg.append(": ").append(static_cast<const char*>(errors->GetBufferPointer()),
                                    errors->GetBufferSize());
        }
        throw std::runtime_error(msg);
    }
    return code;
}

XMFLOAT4X4 view_projection(const av::MapCamera& camera, unsigned width, unsigned height)
{
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
                                 XMVectorSet(direction[0], direction[1], direction[2], 0.f),
                                 XMVectorSet(0.f, 1.f, 0.f, 0.f));
    if (camera.roll != 0.f) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2.f,
                                                     float(width) / float(height), .1f, 200.f);
    XMFLOAT4X4 matrix{};
    XMStoreFloat4x4(&matrix, view * projection);
    return matrix;
}

} // namespace

struct TourDeForceVfx::Impl {
    bool ready{false};
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vb, ib, cb;
    ComPtr<ID3D11BlendState> additive;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11RasterizerState> raster;
};

TourDeForceVfx::TourDeForceVfx(ID3D11Device* device)
    : impl_(std::make_unique<Impl>())
{
    const auto vs = compile_shader(tour_shader, "vs", "vs_5_0");
    const auto ps = compile_shader(tour_shader, "ps", "ps_5_0");
    device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &impl_->vs);
    device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &impl_->ps);
    const D3D11_INPUT_ELEMENT_DESC desc[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(BeamVertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(BeamVertex, age), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(BeamVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    device->CreateInputLayout(desc, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &impl_->layout);

    D3D11_BUFFER_DESC vb{};
    vb.ByteWidth = sizeof(BeamVertex) * kCapacity * 4;
    vb.Usage = D3D11_USAGE_DYNAMIC;
    vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device->CreateBuffer(&vb, nullptr, &impl_->vb);

    std::array<std::uint16_t, kCapacity * 6> indices{};
    for (int i = 0; i < kCapacity; ++i) {
        const auto v = static_cast<std::uint16_t>(i * 4);
        indices[i * 6 + 0] = v;
        indices[i * 6 + 1] = v + 1;
        indices[i * 6 + 2] = v + 2;
        indices[i * 6 + 3] = v + 2;
        indices[i * 6 + 4] = v + 1;
        indices[i * 6 + 5] = v + 3;
    }
    D3D11_BUFFER_DESC ib{};
    ib.ByteWidth = sizeof(indices);
    ib.Usage = D3D11_USAGE_IMMUTABLE;
    ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA ib_data{indices.data(), 0, 0};
    device->CreateBuffer(&ib, &ib_data, &impl_->ib);

    D3D11_BUFFER_DESC cb{sizeof(FrameConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&cb, nullptr, &impl_->cb);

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
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    device->CreateDepthStencilState(&dd, &impl_->depth_state);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    device->CreateRasterizerState(&rd, &impl_->raster);

    impl_->ready = true;
}

TourDeForceVfx::~TourDeForceVfx() = default;

bool TourDeForceVfx::ready() const
{
    return impl_->ready;
}

void TourDeForceVfx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                          ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                          const av::MapCamera& camera, std::span<const TourDeForceTrail> trails,
                          double now)
{
    if (!impl_->ready || trails.empty() || width == 0 || height == 0) {
        return;
    }

    const glm::vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const auto dir = av::map_forward(camera.yaw, camera.pitch);
    const glm::vec3 fwd{dir[0], dir[1], dir[2]};
    const glm::vec3 cam_right = glm::normalize(glm::cross(fwd, glm::vec3{0.f, 1.f, 0.f}));
    const glm::vec3 cam_up = glm::cross(cam_right, fwd);

    std::array<BeamVertex, kCapacity * 4> verts{};
    int count = 0;

    for (const auto& trail : trails) {
        if (count >= kCapacity) {
            break;
        }
        const double age_d = now - trail.at;
        if (age_d < 0.0 || age_d >= kLifetime) {
            continue;
        }
        const float life = static_cast<float>(age_d / kLifetime);
        const float alpha = sample_table(kAlphaTable, life);
        if (alpha < 0.001f) {
            continue;
        }
        const glm::vec3 start{float(trail.start.x), float(trail.start.y), float(trail.start.z)};
        const glm::vec3 end{float(trail.end.x), float(trail.end.y), float(trail.end.z)};
        const glm::vec3 delta = end - start;
        const float dist = glm::length(delta);
        if (dist * dist < 0.001f) {
            continue;
        }
        const glm::vec3 axis = delta / dist;
        const float half_width = kWidth * 0.5f * sample_table(kSizeTable, life);
        glm::vec3 side = glm::cross(axis, eye - start);
        if (glm::dot(side, side) < 1e-9f) {
            side = cam_up;
        }
        side = glm::normalize(side) * half_width;

        const float age = static_cast<float>(age_d);
        const float color_ramp = sample_table(kColorTable, life);
        const float beam_alpha = alpha * color_ramp;
        const float repeats = dist / kTileDistance;
        const int base = count * 4;
        verts[base + 0] = {start.x + side.x, start.y + side.y, start.z + side.z, age, beam_alpha, repeats, 0.f, 0.f};
        verts[base + 1] = {start.x - side.x, start.y - side.y, start.z - side.z, age, beam_alpha, repeats, 0.f, 1.f};
        verts[base + 2] = {end.x + side.x, end.y + side.y, end.z + side.z, age, beam_alpha, repeats, 1.f, 0.f};
        verts[base + 3] = {end.x - side.x, end.y - side.y, end.z - side.z, age, beam_alpha, repeats, 1.f, 1.f};
        ++count;
    }

    if (count == 0) {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(impl_->vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, verts.data(), static_cast<std::size_t>(count * 4) * sizeof(BeamVertex));
        context->Unmap(impl_->vb.Get(), 0);
    }

    const XMFLOAT4X4 vp = view_projection(camera, width, height);
    FrameConstants fc{};
    std::memcpy(fc.view_projection, &vp, sizeof(fc.view_projection));
    fc.team_color[0] = 0.37984f;
    fc.team_color[1] = 0.16f;
    fc.team_color[2] = 4.0f;
    fc.team_color[3] = 1.0f;
    context->UpdateSubresource(impl_->cb.Get(), 0, nullptr, &fc, 0, 0);

    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(impl_->additive.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(impl_->depth_state.Get(), 0);
    context->RSSetState(impl_->raster.Get());
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride = sizeof(BeamVertex);
    const UINT offset = 0;
    context->IASetInputLayout(impl_->layout.Get());
    context->IASetVertexBuffers(0, 1, impl_->vb.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(impl_->ib.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->VSSetShader(impl_->vs.Get(), nullptr, 0);
    context->PSSetShader(impl_->ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, impl_->cb.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, impl_->cb.GetAddressOf());
    context->DrawIndexed(static_cast<UINT>(count * 6), 0, 0);
}

} // namespace aimval
