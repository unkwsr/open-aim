#pragma once
// wall-spray-v1: port of app/site/aim-sprays/wall-spray.mjs (valorant-spray-v1) for native rounds.
//   PlayerSprayComponent: SprayCooldownSeconds 5, MaxAllowedSprays 1.
//   FXC_Spray_Base: 1.28 m decal, "Reveal" UpperLimit 2 -> 1 in 0.213 s, sprayReveal mask
//   (G = soft sprayed edge, R = streak noise); spraycan spray + rattle (+0.45 s), gains .7/.6.
//   Reach 4 m (the web's). Walls keep the picture upright; floors and ceilings turn it the way the
//   player looks. Native draws one flat quad on the wall (the web projects onto every triangle in a
//   box, so it can wrap corners; here it cannot).
// Only included by frame_loop.cpp.

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/audio/mixer.hpp"
#include "av/core/clock.hpp"
#include "av/core/file_layers.hpp"
#include "av/render/static_map.hpp"
#include "av/sim/collision.hpp"

#include <DirectXMath.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <numbers>
#include <optional>

namespace wall_spray {

using Microsoft::WRL::ComPtr;

inline constexpr std::uint64_t cooldown_ns = 5'000'000'000ULL;
inline constexpr double reveal_ms = 213.02032;
inline constexpr double size = 1.28;
inline constexpr double art_aspect = 194.0 / 259.0;
inline constexpr double reach = 4.0;

// Finds an aim-sprays file the same way map collision files are found (repo layers, upward).
inline std::optional<std::filesystem::path> find_file(const std::filesystem::path& root,
                                                      const char* name)
{
    const auto relative = std::filesystem::path("aim-sprays") / name;
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        if (auto file = av::FileLayers::from_content(dir).resolve(relative)) return file;
        if (dir == dir.root_path()) break;
    }
    return std::nullopt;
}

struct Placement {
    std::array<std::array<float, 3>, 4> corners{}; // top-left, top-right, bottom-left, bottom-right
    std::uint64_t placed_ns = 0;
    std::uint64_t round = 0;
};

// Wall point and normal under the crosshair from the round's collision, within reach. The normal
// comes from two neighbour rays 4 cm right and up of the centre one.
inline std::optional<std::pair<av::sim::Vec3, av::sim::Vec3>> aim_hit(
    const av::sim::CollisionWorld& world, const av::MapCamera& camera)
{
    const auto f = av::map_forward(camera.yaw, camera.pitch);
    const av::sim::Vec3 dir = glm::normalize(av::sim::Vec3(f[0], f[1], f[2]));
    const av::sim::Vec3 eye(camera.eye[0], camera.eye[1], camera.eye[2]);
    const auto centre = world.ray_hit(eye, dir, reach);
    if (!centre) return std::nullopt;
    const av::sim::Vec3 point = eye + dir * *centre;
    av::sim::Vec3 side = glm::cross(dir, av::sim::Vec3(0, 1, 0));
    if (glm::dot(side, side) < 1e-6) side = av::sim::Vec3(1, 0, 0);
    side = glm::normalize(side);
    const av::sim::Vec3 lift = glm::normalize(glm::cross(side, dir));
    const auto sample = [&](av::sim::Vec3 offset) -> std::optional<av::sim::Vec3> {
        const auto origin = eye + offset * .04;
        const auto t = world.ray_hit(origin, dir, reach + .5);
        if (!t) return std::nullopt;
        return origin + dir * *t;
    };
    av::sim::Vec3 normal = -dir;
    const auto a = sample(side), b = sample(lift);
    if (a && b) {
        const auto n = glm::cross(*a - point, *b - point);
        // Neighbour rays on another surface (an edge) give a bent normal: keep facing the player.
        if (glm::dot(n, n) > 1e-12 && glm::distance(*a, point) < .2 && glm::distance(*b, point) < .2)
            normal = glm::normalize(n);
    }
    if (glm::dot(normal, dir) > 0) normal = -normal;
    return std::pair{point, normal};
}

inline std::optional<Placement> place(av::sim::Vec3 point, av::sim::Vec3 normal,
                                      const av::MapCamera& camera)
{
    const auto f = av::map_forward(camera.yaw, camera.pitch);
    const av::sim::Vec3 dir(f[0], f[1], f[2]);
    const av::sim::Vec3 up(0, 1, 0);
    av::sim::Vec3 decal_up = up - normal * glm::dot(normal, up);
    if (glm::dot(decal_up, decal_up) < .04) {
        decal_up = normal.y < 0 ? -dir : dir;
        decal_up -= normal * glm::dot(normal, decal_up);
        if (glm::dot(decal_up, decal_up) < 1e-6) return std::nullopt;
    }
    decal_up = glm::normalize(decal_up);
    const auto right = glm::normalize(glm::cross(decal_up, normal));
    const double half_y = size / 2, half_x = half_y * art_aspect;
    const auto centre = point + normal * .012; // stands in for the web's polygon offset
    Placement out;
    const auto corner = [&](double x, double y) {
        const auto p = centre + right * x + decal_up * y;
        return std::array<float, 3>{float(p.x), float(p.y), float(p.z)};
    };
    out.corners = {corner(-half_x, half_y), corner(half_x, half_y), corner(-half_x, -half_y),
                   corner(half_x, -half_y)};
    return out;
}

inline const char shader[] = R"(
cbuffer SprayCamera : register(b0) { row_major float4x4 view_projection; float upper; float3 pad; };
Texture2D art : register(t0);
Texture2D mask : register(t1);
SamplerState linear_clamp : register(s0);
struct VsIn { float3 pos : POSITION; float2 uv : TEXCOORD0; };
struct VsOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VsOut vs(VsIn input) {
    VsOut output;
    output.pos = mul(float4(input.pos, 1.0), view_projection);
    output.uv = input.uv;
    return output;
}
float4 ps(VsOut input) : SV_Target {
    float4 color = art.Sample(linear_clamp, input.uv);
    float3 m = mask.Sample(linear_clamp, input.uv).rgb;
    float streak = saturate((m.r - .33) / .22);
    float t = 2. - upper;
    float paint = smoothstep(streak - .18, streak, t * 1.18);
    color.a *= m.g * paint;
    return color;
}
)";

class Renderer {
public:
    explicit Renderer(std::filesystem::path root) : root_(std::move(root)) {}

    // Main thread: the wall spray key was pressed.
    void press(const av::sim::CollisionWorld& world, const av::MapCamera& camera,
               std::uint64_t round, av::audio::Mixer* mixer)
    {
        const auto now = av::monotonic_ns();
        if (now < next_ns_) return;
        const auto hit = aim_hit(world, camera);
        if (!hit) return;
        auto spray = place(hit->first, hit->second, camera);
        if (!spray) return;
        next_ns_ = now + cooldown_ns;
        spray->placed_ns = now;
        spray->round = round;
        {
            std::lock_guard lock(mutex_);
            current_ = *spray; // MaxAllowedSprays 1: a new spray replaces the old one.
        }
        if (mixer) {
            if (!sounds_looked) {
                sounds_looked = true;
                spray_sound_ = find_file(root_, "spraycan-spray.wav");
                rattle_sound_ = find_file(root_, "spraycan-rattle.wav");
            }
            if (spray_sound_) (void)mixer->play(*spray_sound_, .7f);
            if (rattle_sound_) (void)mixer->play(*rattle_sound_, .6f, 1, {}, av::audio::VoiceGroup::general, 450);
        }
    }

    void clear()
    {
        std::lock_guard lock(mutex_);
        current_.reset();
        next_ns_ = 0;
    }

    // Render thread, inside the map's opaque pass (map depth bound).
    void draw(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const av::MapCamera& camera, std::uint64_t round)
    {
        std::optional<Placement> spray;
        {
            std::lock_guard lock(mutex_);
            spray = current_;
        }
        if (!spray || spray->round != round || !depth || width == 0 || height == 0) return;
        if (!ready_ && !failed_) init(device);
        if (!ready_) return;

        const float upper = float(2.0 - std::min(1.0,
            double(av::monotonic_ns() - spray->placed_ns) / 1e6 / reveal_ms));
        struct Vertex { float x, y, z, u, v; };
        const auto& c = spray->corners;
        const Vertex vertices[4]{{c[0][0], c[0][1], c[0][2], 0, 0}, {c[1][0], c[1][1], c[1][2], 1, 0},
                                 {c[2][0], c[2][1], c[2][2], 0, 1}, {c[3][0], c[3][1], c[3][2], 1, 1}};
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(vertex_buffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
        std::memcpy(mapped.pData, vertices, sizeof(vertices));
        context->Unmap(vertex_buffer_.Get(), 0);

        struct Constants { DirectX::XMFLOAT4X4 view_projection; float upper; float pad[3]; } constants{};
        constants.view_projection = view_projection(camera, width, height);
        constants.upper = upper;
        context->UpdateSubresource(constant_buffer_.Get(), 0, nullptr, &constants, 0, 0);

        const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->OMSetRenderTargets(1, &target, depth);
        const float blend_factor[4]{};
        context->OMSetBlendState(blend_.Get(), blend_factor, 0xffffffff);
        context->OMSetDepthStencilState(depth_state_.Get(), 0);
        context->RSSetState(raster_.Get());
        const UINT stride = sizeof(Vertex), offset = 0;
        context->IASetInputLayout(layout_.Get());
        context->IASetVertexBuffers(0, 1, vertex_buffer_.GetAddressOf(), &stride, &offset);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        context->VSSetShader(vs_.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, constant_buffer_.GetAddressOf());
        context->PSSetShader(ps_.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, constant_buffer_.GetAddressOf());
        ID3D11ShaderResourceView* views[2]{art_.Get(), mask_.Get()};
        context->PSSetShaderResources(0, 2, views);
        context->PSSetSamplers(0, 1, sampler_.GetAddressOf());
        context->Draw(4, 0);
        ID3D11ShaderResourceView* none[2]{};
        context->PSSetShaderResources(0, 2, none);
        context->OMSetBlendState(nullptr, blend_factor, 0xffffffff);
        context->OMSetDepthStencilState(nullptr, 0);
        context->RSSetState(nullptr);
    }

private:
    // Same projection as drill_draw.cpp camera_view_projection.
    static DirectX::XMFLOAT4X4 view_projection(const av::MapCamera& camera, unsigned width,
                                               unsigned height)
    {
        using namespace DirectX;
        const auto direction = av::map_forward(camera.yaw, camera.pitch);
        auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
                                     XMVectorSet(direction[0], direction[1], direction[2], 0.f),
                                     XMVectorSet(0.f, 1.f, 0.f, 0.f));
        if (camera.roll != 0.f) view = view * XMMatrixRotationZ(camera.roll);
        const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
        const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2.f,
                                                         float(width) / float(height), .1f, 200.f);
        XMFLOAT4X4 matrix{};
        XMStoreFloat4x4(&matrix, view * projection);
        return matrix;
    }

    ComPtr<ID3D11ShaderResourceView> texture(ID3D11Device* device, const std::filesystem::path& file)
    {
        const auto bytes = av::assets::read_asset_bytes(file);
        const auto decoded = av::assets::decode_image(bytes, file.filename().string(),
                                                      av::assets::ImageUsage::color);
        const auto& mip = decoded.mips.front();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = mip.width;
        desc.Height = mip.height;
        desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
        ComPtr<ID3D11Texture2D> image;
        ComPtr<ID3D11ShaderResourceView> view;
        if (FAILED(device->CreateTexture2D(&desc, &data, &image)) ||
            FAILED(device->CreateShaderResourceView(image.Get(), nullptr, &view)))
            throw std::runtime_error("wall spray texture upload failed");
        return view;
    }

    void init(ID3D11Device* device)
    {
        failed_ = true; // stays set if anything below throws or fails
        try {
            const auto art_file = find_file(root_, "snow-leopard.jpg");
            const auto mask_file = find_file(root_, "spray-reveal.png");
            if (!art_file || !mask_file) return;
            art_ = texture(device, *art_file);
            mask_ = texture(device, *mask_file);
            ComPtr<ID3DBlob> vs_code, ps_code;
            if (FAILED(D3DCompile(shader, sizeof(shader) - 1, "wall spray", nullptr, nullptr, "vs",
                                  "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs_code, nullptr)) ||
                FAILED(D3DCompile(shader, sizeof(shader) - 1, "wall spray", nullptr, nullptr, "ps",
                                  "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps_code, nullptr)))
                return;
            if (FAILED(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(),
                                                  nullptr, &vs_)) ||
                FAILED(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(),
                                                 nullptr, &ps_)))
                return;
            const D3D11_INPUT_ELEMENT_DESC elements[]{
                {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
                {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}};
            if (FAILED(device->CreateInputLayout(elements, 2, vs_code->GetBufferPointer(),
                                                 vs_code->GetBufferSize(), &layout_)))
                return;
            D3D11_BUFFER_DESC vb{};
            vb.ByteWidth = 4 * 5 * sizeof(float);
            vb.Usage = D3D11_USAGE_DYNAMIC;
            vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            D3D11_BUFFER_DESC cb{};
            cb.ByteWidth = 80;
            cb.Usage = D3D11_USAGE_DEFAULT;
            cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            if (FAILED(device->CreateBuffer(&vb, nullptr, &vertex_buffer_)) ||
                FAILED(device->CreateBuffer(&cb, nullptr, &constant_buffer_)))
                return;
            D3D11_BLEND_DESC blend{};
            auto& rt = blend.RenderTarget[0];
            rt.BlendEnable = TRUE;
            rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
            rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
            rt.BlendOp = D3D11_BLEND_OP_ADD;
            rt.SrcBlendAlpha = D3D11_BLEND_ZERO;
            rt.DestBlendAlpha = D3D11_BLEND_ONE;
            rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
            rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
            D3D11_DEPTH_STENCIL_DESC depth{};
            depth.DepthEnable = TRUE;
            depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
            depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
            D3D11_RASTERIZER_DESC raster{};
            raster.FillMode = D3D11_FILL_SOLID;
            raster.CullMode = D3D11_CULL_NONE;
            raster.DepthClipEnable = TRUE;
            D3D11_SAMPLER_DESC sampler{};
            sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.MaxLOD = D3D11_FLOAT32_MAX;
            if (FAILED(device->CreateBlendState(&blend, &blend_)) ||
                FAILED(device->CreateDepthStencilState(&depth, &depth_state_)) ||
                FAILED(device->CreateRasterizerState(&raster, &raster_)) ||
                FAILED(device->CreateSamplerState(&sampler, &sampler_)))
                return;
            ready_ = true;
            failed_ = false;
        } catch (...) {
        }
    }

    std::filesystem::path root_;
    std::mutex mutex_;
    std::optional<Placement> current_;
    std::uint64_t next_ns_ = 0;
    bool sounds_looked = false;
    std::optional<std::filesystem::path> spray_sound_, rattle_sound_;
    bool ready_ = false, failed_ = false;
    ComPtr<ID3D11ShaderResourceView> art_, mask_;
    ComPtr<ID3D11VertexShader> vs_;
    ComPtr<ID3D11PixelShader> ps_;
    ComPtr<ID3D11InputLayout> layout_;
    ComPtr<ID3D11Buffer> vertex_buffer_, constant_buffer_;
    ComPtr<ID3D11BlendState> blend_;
    ComPtr<ID3D11DepthStencilState> depth_state_;
    ComPtr<ID3D11RasterizerState> raster_;
    ComPtr<ID3D11SamplerState> sampler_;
};

} // namespace wall_spray
