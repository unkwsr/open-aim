#include "drill_draw.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;
using namespace av::sim;

constexpr char shader[] = R"(
    cbuffer Camera : register(b0) { row_major float4x4 camera; };
    struct Vertex { float4 position : SV_POSITION; float4 color : COLOR; };
    Vertex vs(float3 position : POSITION, float4 color : COLOR) {
        Vertex output;
        output.position = mul(float4(position, 1), camera);
        output.color = color;
        return output;
    }
    float4 ps(Vertex vertex) : SV_TARGET { return vertex.color; }
)";

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) {
        throw std::runtime_error(operation);
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code;
    require(D3DCompile(shader, sizeof(shader) - 1, "Drill geometry", nullptr, nullptr,
                       entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, nullptr),
            "Cannot compile drill geometry shader");
    return code;
}

}

DrillDraw::DrillDraw(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), agents_(device, root)
{
    const auto vs = compile("vs", "vs_5_0");
    const auto ps = compile("ps", "ps_5_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(),
                                       nullptr, &vs_), "Create drill vertex shader");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(),
                                      nullptr, &ps_), "Create drill pixel shader");
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(layout, static_cast<UINT>(std::size(layout)),
        vs->GetBufferPointer(), vs->GetBufferSize(), &layout_), "Create drill input layout");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &raster_), "Create drill rasterizer");
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &effect_blend_), "Create drill effects blend");
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&depth, &effect_depth_), "Create drill effects depth");
    const D3D11_BUFFER_DESC constants{sizeof(XMFLOAT4X4), D3D11_USAGE_DEFAULT,
                                      D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&constants, nullptr, &transform_), "Create drill transform");
}

void DrillDraw::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                     ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                     const av::MapCamera& camera, const av::MapEnvironment& environment,
                     std::span<const Triangle> blocks, std::span<const HitShape> shapes,
                     double seconds, std::span<const av::agents::Instance> agents,
                     std::span<const DrillTracer> tracers, std::span<const DrillDecal> decals)
{
    const bool mapped = depth != nullptr;
    if (!depth) {
        if (!arena_depth_ || width != arena_width_ || height != arena_height_) {
            const D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_D32_FLOAT,
                {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL};
            ComPtr<ID3D11Texture2D> texture;
            require(device_->CreateTexture2D(&desc, nullptr, &texture), "Create arena depth");
            require(device_->CreateDepthStencilView(texture.Get(), nullptr,
                arena_depth_.ReleaseAndGetAddressOf()), "Create arena depth view");
            arena_width_ = width;
            arena_height_ = height;
        }
        depth = arena_depth_.Get();
        context->ClearDepthStencilView(depth, D3D11_CLEAR_DEPTH, 1, 0);
    }

    mesh_.clear();
    const auto vertex = [&](const Vec3& p, const Vec3& color, float alpha = 1.f) {
        mesh_.push_back({{float(p.x), float(p.y), float(p.z)},
                         {float(color.x), float(color.y), float(color.z), alpha}});
    };
    for (const auto& block : blocks) {
        const auto normal = glm::normalize(glm::cross(block[1] - block[0], block[2] - block[0]));
        const auto color = Vec3{.24, .32, .39} * (.6 + .4 * std::abs(normal.y));
        for (const auto& p : block) {
            vertex(p, color);
        }
    }
    for (const auto& shape : shapes) {
        const Vec3 color = shape.zone == HitZone::head ? Vec3{1, .57, .24}
                                                       : Vec3{.87, .24, .17};
        if (shape.kind == HitShapeKind::box) {
            constexpr unsigned corners[]{0, 2, 3, 0, 3, 1, 4, 5, 7, 4, 7, 6,
                0, 1, 5, 0, 5, 4, 2, 6, 7, 2, 7, 3, 0, 4, 6, 0, 6, 2, 1, 3, 7, 1, 7, 5};
            for (const auto i : corners) {
                const Vec3 p{i & 1 ? 1. : -1., i & 2 ? 1. : -1., i & 4 ? 1. : -1.};
                vertex(shape.center + shape.orientation * (p * shape.halfExtents), color);
            }
            continue;
        }
        constexpr int slices = 12, hemi = 4;
        const double half = shape.kind == HitShapeKind::capsule ? shape.halfLength : 0;
        const auto ring = [&](int r, int i) {
            const double latitude = (r <= hemi ? r - hemi : r - hemi - 1) *
                                    (std::numbers::pi / 2 / hemi);
            const double longitude = i * (2 * std::numbers::pi / slices);
            const double rim = std::cos(latitude);
            const Vec3 normal{rim * std::cos(longitude), std::sin(latitude),
                             rim * std::sin(longitude)};
            const Vec3 p = normal * shape.radius + Vec3{0, r <= hemi ? -half : half, 0};
            const auto shade = .72 + .28 * std::max(0.0, .6 * normal.y + .8 * normal.z);
            vertex(shape.center + shape.orientation * p, color * shade);
        };
        for (int r = 0; r <= 2 * hemi; ++r) {
            for (int i = 0; i < slices; ++i) {
                ring(r, i);
                ring(r, i + 1);
                ring(r + 1, i + 1);
                ring(r, i);
                ring(r + 1, i + 1);
                ring(r + 1, i);
            }
        }
    }
    if (!mesh_.empty()) {
        draw_geometry(context, target, depth, width, height, camera, false);
    }
    agents_.draw(context, target, depth, width, height, camera, environment, mapped, seconds,
                 agents);

    mesh_.clear();
    const Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    for (const auto& decal : decals) {
        const auto& [point, normal] = decal.impact;
        if (glm::dot(eye - point, normal) <= 0) {
            continue;
        }
        const Vec3 axis = std::abs(normal.y) < .9 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
        const auto tangent = glm::normalize(glm::cross(axis, normal));
        const auto bitangent = glm::cross(normal, tangent);
        const auto center = point + normal * .002;
        const double flash = std::clamp(
            1 - (seconds - decal.seconds) / DrillShotEffects::impact_flash_lifetime, 0., 1.);
        const auto core = Vec3{.018, .014, .012} + Vec3{1, .72, .44} * flash;
        constexpr double rim[]{1.0, .73, 1.08, .87, .97, .77, 1.02, .92};
        const auto edge = [&](std::size_t index) {
            const double angle = index * (2 * std::numbers::pi / std::size(rim));
            return center + (tangent * std::cos(angle) + bitangent * std::sin(angle))
                * (.034 * rim[index]);
        };
        for (std::size_t i = 0; i < std::size(rim); ++i) {
            const auto a = edge(i);
            const auto b = edge((i + 1) % std::size(rim));
            const Vec3 charred{.056, .044, .035};
            vertex(center, core, .98f);
            vertex(glm::mix(center, a, .62), charred, .85f);
            vertex(glm::mix(center, b, .62), charred, .85f);
            vertex(glm::mix(center, a, .62), charred, .85f);
            vertex(a, charred, 0.f);
            vertex(b, charred, 0.f);
            vertex(glm::mix(center, a, .62), charred, .85f);
            vertex(b, charred, 0.f);
            vertex(glm::mix(center, b, .62), charred, .85f);
        }
    }
    for (const auto& tracer : tracers) {
        const auto side = glm::cross(tracer.end - tracer.start, eye - tracer.start);
        if (glm::dot(side, side) < 1e-10) {
            continue;
        }
        const auto width = glm::normalize(side) * .009;
        const float opacity = float(std::clamp(
            1 - (seconds - tracer.seconds) / DrillShotEffects::tracer_lifetime, 0., 1.));
        const Vec3 gold{1, .72, .35};
        vertex(tracer.start - width, gold, .35f * opacity);
        vertex(tracer.start + width, gold, .35f * opacity);
        vertex(tracer.end + width, gold, opacity);
        vertex(tracer.start - width, gold, .35f * opacity);
        vertex(tracer.end + width, gold, opacity);
        vertex(tracer.end - width, gold, opacity);
    }
    if (!mesh_.empty()) {
        draw_geometry(context, target, depth, width, height, camera, true);
    }
}

void DrillDraw::draw_geometry(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                              const av::MapCamera& camera, bool effects)
{
    if (mesh_.size() > vertex_capacity_) {
        vertex_capacity_ = static_cast<unsigned>(mesh_.size() * 2);
        const D3D11_BUFFER_DESC desc{vertex_capacity_ * static_cast<UINT>(sizeof(Vertex)),
            D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE};
        require(device_->CreateBuffer(&desc, nullptr, vertices_.ReleaseAndGetAddressOf()),
                "Create drill vertex buffer");
    }
    D3D11_MAPPED_SUBRESOURCE mapping{};
    require(context->Map(vertices_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping),
            "Map drill vertices");
    std::memcpy(mapping.pData, mesh_.data(), mesh_.size() * sizeof(Vertex));
    context->Unmap(vertices_.Get(), 0);

    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1),
        XMVectorSet(direction[0], direction[1], direction[2], 0), XMVectorSet(0, 1, 0, 0));
    if (camera.roll != 0) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
                                                     float(width) / height, .1f, 200);
    XMFLOAT4X4 matrix;
    XMStoreFloat4x4(&matrix, view * projection);
    context->UpdateSubresource(transform_.Get(), 0, nullptr, &matrix, 0, 0);
    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(effects ? effect_blend_.Get() : nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(effects ? effect_depth_.Get() : nullptr, 0);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(raster_.Get());
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, vertices_.GetAddressOf(), &stride, &offset);
    context->IASetInputLayout(layout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, transform_.GetAddressOf());
    context->PSSetShader(ps_.Get(), nullptr, 0);
    context->Draw(static_cast<UINT>(mesh_.size()), 0);
}

}
