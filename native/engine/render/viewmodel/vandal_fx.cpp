#include "vandal_fx.hpp"

#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;
using nlohmann::json;

constexpr char kVandalFxShader[] = R"HLSL(
cbuffer VandalFxCB : register(b0) {
    float4x4 world;
    float4x4 projection;
    float4 color_a;   // rgb = color, a = opacity / gain
    float4 color_b;   // rgb = core color, a = 0
    float4 params;    // x = kind, y = time, z = heat, w = out_srgb
    float4 extra;     // x = sharpness / size.x, y = fade / size.y, z = chamber_shift, w = 0
};

Texture2D tex0 : register(t0);
SamplerState wrap_sampler : register(s0);

struct Vertex {
    float3 p : POSITION;
    float2 uv : TEXCOORD0;
    float3 n : NORMAL;
};

struct Pixel {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float3 local_p : TEXCOORD1;
};

float3 srgb_from_linear(float3 c) {
    c = saturate(c);
    return lerp(12.92 * c, 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055, step(0.0031308, c));
}

float3 linear_from_srgb(float3 c) {
    c = max(c, 0.0);
    return lerp(c / 12.92, pow(max((c + 0.055) / 1.055, 0.0), 2.4), step(0.04045, c));
}

Pixel vs_main(Vertex v) {
    Pixel o;
    int kind = int(params.x + 0.5);
    float3 view_p;
    if (kind == 1 || kind == 4) {
        // Camera-facing sprite/quad in view space (cm or meters).
        float3 center = float3(world[0][3], world[1][3], world[2][3]);
        if (extra.z > 0.5) {
            center *= 1.0 - 0.02 / max(length(center), 1e-4);
        }
        view_p = center + float3((v.uv.x - 0.5) * extra.x, (0.5 - v.uv.y) * extra.y, 0.0);
        o.uv = float2(v.uv.x, 1.0 - v.uv.y);
    } else if (kind == 10) {
        // Aemondir Vandal blade edge aura (legion-glow.mjs:26-38)
        float4 p = mul(world, float4(v.p, 1.0));
        float3 ray = mul((float3x3)world, (v.n - v.p) * (1.0 - 2.0 * v.uv.x));
        float2 across = float2(-ray.y, ray.x);
        across /= max(length(across), 1e-5);
        float unit = length(float3(world[0][0], world[1][0], world[2][0]));
        p.xy += across * unit * 0.55 * v.uv.y;
        view_p = p.xyz;
        o.uv = float2(v.p.x, v.uv.y);
    } else if (kind == 11) {
        // Aemondir Vandal view-space muzzle flash (legion-glow.mjs:88-98)
        float3 center = float3(world[0][3], world[1][3], world[2][3]);
        float unit = length(float3(world[0][0], world[1][0], world[2][0]));
        float life = extra.x;
        float focus = extra.z;
        float sz = unit * 14.0 * lerp(1.0, 0.52, focus) * (0.73 + 0.38 * smoothstep(0.0, 0.32, life));
        view_p = center + float3(v.p.xy * sz, 0.0);
        o.uv = v.p.xy;
    } else {
        view_p = mul(world, float4(v.p, 1.0)).xyz;
        o.uv = float2(v.uv.x, 1.0 - v.uv.y);
    }
    o.local_p = v.p;
    o.clip = mul(projection, float4(view_p, 1.0));
    return o;
}

float4 ps_main(Pixel i) : SV_Target {
    int kind = int(params.x + 0.5);
    float t = params.y;
    float heat = params.z;
    float3 c = float3(0, 0, 0);
    float a = 1.0;

    if (kind == 0) {
        // Rogue laser beam (rogue-laser.mjs:14-20)
        float across = pow(max(0.0, 1.0 - abs(i.uv.x * 2.0 - 1.0)), extra.x);
        float along = smoothstep(0.0, 0.03, i.uv.y) * pow(max(0.0, 1.0 - i.uv.y), extra.y);
        c = color_a.rgb * across * along * color_a.a;
    } else if (kind == 1 || kind == 2) {
        // Rogue glow sprite (1) or mesh (2)
        float4 tex = tex0.Sample(wrap_sampler, i.uv);
        c = color_a.rgb * tex.rgb;
        a = tex.a * color_a.a;
    } else if (kind == 3) {
        // Solarstride middle beam (solarstride-fx.mjs:57-65)
        float yc = (i.local_p.y - 12.2) / 1.6;
        float beam = exp(-yc * yc * 0.9);
        float zt = (i.local_p.z + 16.7) / 49.3;
        float env = smoothstep(0.45, 0.6, zt) * smoothstep(1.0, 0.85, zt);
        float n = tex0.Sample(wrap_sampler, float2(i.local_p.z * 0.035 - t * 0.22,
                                                  i.local_p.y * 0.09 + t * 0.05)).r;
        float pulse = 0.85 + 0.15 * sin(t * 2.4);
        float gain = color_a.a;
        c = color_a.rgb * beam * env * (0.6 + 0.9 * n) * pulse * gain * (1.0 + 0.8 * heat)
          + float3(0.25, 0.25, 0.25) * beam * beam * env * gain;
    } else if (kind == 4) {
        // Solarstride chamber disc (solarstride-fx.mjs:131)
        float r = length(i.uv - 0.5) * 2.0;
        float disc = pow(max(0.0, 1.0 - r), 1.6);
        c = color_a.rgb * disc * color_a.a;
    } else if (kind == 5) {
        // Prelude top handguard line (prelude-fx.mjs:10-18)
        float yc = (i.uv.y - 0.5) / 0.16;
        float beam = exp(-yc * yc * 0.9);
        float ends = smoothstep(0.0, 0.12, i.uv.x) * smoothstep(1.0, 0.88, i.uv.x);
        float n = tex0.Sample(wrap_sampler, float2(i.uv.x * 1.2 - t * 0.22,
                                                  i.uv.y * 0.3 + t * 0.05)).r;
        float pulse = 0.85 + 0.15 * sin(t * 2.4);
        float gain = color_a.a;
        float k = beam * ends * pulse * gain * (1.0 + 0.8 * heat);
        c = color_a.rgb * k * (0.6 + 0.9 * n) + float3(0.25, 0.25, 0.25) * beam * beam * ends * gain;
    } else if (kind == 6) {
        // Prelude ring disc (prelude-fx.mjs:23-31)
        float2 p = (i.uv - 0.5) * 2.0;
        float r = length(p);
        float ang = atan2(p.y, p.x);
        float disc = smoothstep(1.0, 0.7, r);
        float swirl = tex0.Sample(wrap_sampler, float2(ang / 6.2832 * 2.0 + t * 0.12 + r * 0.4,
                                                      r * 0.6 - t * 0.05)).r;
        float pulse = 0.85 + 0.15 * sin(t * 2.0);
        c = lerp(color_b.rgb, color_a.rgb, smoothstep(0.2, 0.85, r)) * disc *
            (0.45 + 0.8 * swirl) * pulse * color_a.a * (1.0 + 0.6 * heat);
    } else if (kind == 7) {
        // Champions 2024 Blade turbine rays (champions-blade-vfx.mjs:48-50)
        float uvx = i.uv.x;
        float taper = pow(max(0.0, 1.0 - uvx), 1.7);
        float pulse = 0.65 + 0.35 * sin(t * 2.4);
        a = taper * (0.13 * pulse + 0.24 * extra.x);
        c = lerp(float3(0.65, 0.16, 1.0), float3(1.0, 0.65, 0.12), uvx);
    } else if (kind == 8) {
        // Champions 2024 Blade purple aura (champions-blade-vfx.mjs:71-73)
        float wave = 0.7 + 0.3 * sin(i.uv.y * 31.0 - t * 3.0);
        float core = exp(-pow((i.uv.x - 0.25) * 12.0, 2.0));
        float fade = pow(max(0.0, 1.0 - i.uv.x), 1.7) * smoothstep(0.0, 0.2, i.uv.x);
        c = lerp(float3(0.65, 0.025, 1.1), float3(1.8, 0.65, 0.035), core);
        a = fade * (0.5 + 0.15 * wave + 0.2 * extra.x);
    } else if (kind == 9) {
        // Prime Kunai mesh (prime-kunai.mjs:97-101, 141-142)
        float4 tex = tex0.Sample(wrap_sampler, i.uv);
        c = color_a.rgb * tex.rgb;
        a = tex.g * color_a.a;
    } else if (kind == 10) {
        // Aemondir Vandal blade aura (legion-glow.mjs:39-53)
        float x = i.uv.x;
        float y = abs(i.uv.y);
        float band = frac(x / 62.0 - t * 0.54);
        float sweep = exp(-115.0 * (band - 0.5) * (band - 0.5));
        float tip = smoothstep(38.0, 44.3, x);
        float rim = exp(-y * 18.0);
        float power = color_a.a * smoothstep(2.0, 14.0, x) * (0.65 + 0.35 * sweep + 0.22 * tip);
        float3 glow = sqrt(max(color_a.rgb, 0.0)) * (0.28 * rim)
                    + float3(0.06 * rim, 0.06 * rim, 0.06 * rim);
        c = glow * power;
        a = 1.0;
    } else if (kind == 11) {
        // Aemondir Vandal muzzle flash (legion-glow.mjs:99-117)
        float2 coord = i.uv;
        float r = length(coord);
        float ang = atan2(coord.y, coord.x + 1e-5) + extra.y;
        float life = extra.x;
        float focus = extra.z;
        float fall = 1.0 - smoothstep(0.65, 1.0, r);
        float burn = 1.0 - smoothstep(0.02, 0.65, life);
        float beam = pow(max(0.0, cos(ang * 5.0 + r * 2.0 - life * 3.0)), 12.0);
        float flare = pow(max(0.0, cos(ang * 8.0 - r * 4.0 + life * 6.0)), 24.0);
        float core = exp(-r * r * 58.0) * burn;
        float sparks = fall * (beam * 0.96 + flare * 0.44) * exp(-r * 1.8) * burn;
        float glow = exp(-r * r * 6.0) * pow(max(1.0 - life, 0.0), 2.0);
        float arc = pow(0.5 + 0.5 * cos(ang * 3.0 - r * 10.0 + life * 9.0), 4.0);
        float ring = arc * exp(-120.0 * pow(abs(r - 0.13 - 0.60 * life), 2.0)) * (1.0 - life);
        float3 light = sqrt(max(color_a.rgb, 0.0)) * (1.12 * glow + sparks + 0.48 * ring)
                     + float3(0.95 * core, 0.95 * core, 0.95 * core);
        c = light * lerp(1.0, 0.48, focus);
        a = 1.0;
    }

    if (kind == 10 || kind == 11) {
        // legion-glow.mjs ShaderMaterial writes raw sRGB without colorspace_fragment.
        if (params.w >= 0.5) {
            c = linear_from_srgb(c);
        }
    } else if (params.w < 0.5) {
        c = srgb_from_linear(c);
    }
    return float4(c, saturate(a));
}
)HLSL";

struct Constants {
    glm::mat4 world{1};
    glm::mat4 projection{1};
    glm::vec4 color_a{1};
    glm::vec4 color_b{0};
    glm::vec4 params{0};
    glm::vec4 extra{0};
};

struct Vertex {
    glm::vec3 p;
    glm::vec2 uv;
    glm::vec3 n{0};
};

struct GpuMesh {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    UINT index_count{};
};

struct DrawPart {
    int kind{}; // 0..6 vandal, 7 blade rays, 8 blade aura, 9 prime kunai
    std::string bone{"Root"};
    glm::mat4 local{1};
    glm::vec4 color_a{1};
    glm::vec4 color_b{0};
    glm::vec4 extra{0};
    std::string texture;
    GpuMesh mesh;
    bool use_quad{};
    bool depth_test{true};
    bool is_chamber{};
    bool is_soft{};
    bool is_blade_fx{};
};

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

ComPtr<ID3D11Buffer> make_buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* data)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = bind;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA init{data, 0, 0};
    ComPtr<ID3D11Buffer> out;
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &out), "Create VandalFx buffer");
    return out;
}

GpuMesh upload_mesh(ID3D11Device* device, std::span<const Vertex> verts, std::span<const std::uint16_t> idx)
{
    GpuMesh m;
    m.vb = make_buffer(device, static_cast<UINT>(verts.size() * sizeof(Vertex)),
                       D3D11_BIND_VERTEX_BUFFER, verts.data());
    m.ib = make_buffer(device, static_cast<UINT>(idx.size() * sizeof(std::uint16_t)),
                       D3D11_BIND_INDEX_BUFFER, idx.data());
    m.index_count = static_cast<UINT>(idx.size());
    return m;
}

GpuMesh make_plane_mesh(ID3D11Device* device, float w, float h)
{
    const float hw = w * 0.5f, hh = h * 0.5f;
    // Note: in vs_main, o.uv.y = 1 - v.uv.y, so set v.uv.y = 1 at bottom and 0 at top
    // to match Three.js PlaneGeometry (uv=(0,0) bottom-left, (1,1) top-right).
    const std::array<Vertex, 4> verts{{
        {{-hw, -hh, 0.f}, {0.f, 1.f}},
        {{ hw, -hh, 0.f}, {1.f, 1.f}},
        {{ hw,  hh, 0.f}, {1.f, 0.f}},
        {{-hw,  hh, 0.f}, {0.f, 0.f}},
    }};
    const std::array<std::uint16_t, 6> idx{0, 1, 2, 0, 2, 3};
    return upload_mesh(device, verts, idx);
}

GpuMesh make_ribbon_mesh(ID3D11Device* device, float length, float width)
{
    const float h = width * 0.5f;
    std::vector<Vertex> verts;
    std::vector<std::uint16_t> idx;
    for (const auto [ax, ay] : {std::pair{1.f, 0.f}, {0.f, 1.f}}) {
        const auto first = static_cast<std::uint16_t>(verts.size());
        verts.push_back({{-h * ax, -h * ay, 0.f}, {0.f, 1.f}});
        verts.push_back({{ h * ax,  h * ay, 0.f}, {1.f, 1.f}});
        verts.push_back({{ h * ax,  h * ay, length}, {1.f, 0.f}});
        verts.push_back({{-h * ax, -h * ay, length}, {0.f, 0.f}});
        idx.insert(idx.end(), {first, static_cast<std::uint16_t>(first + 1),
                               static_cast<std::uint16_t>(first + 2), first,
                               static_cast<std::uint16_t>(first + 2),
                               static_cast<std::uint16_t>(first + 3)});
    }
    return upload_mesh(device, verts, idx);
}

GpuMesh load_bin_mesh(ID3D11Device* device, std::span<const std::byte> bin,
                      std::size_t offset, std::size_t vert_count, std::size_t index_count)
{
    const std::size_t required = offset + vert_count * 20 + index_count * 2;
    if (vert_count == 0 || index_count == 0 || required > bin.size()) {
        throw std::runtime_error("Invalid vandal-fx mesh range");
    }
    const auto* base = bin.data() + offset;
    std::vector<Vertex> verts(vert_count);
    for (std::size_t i = 0; i < vert_count; ++i) {
        std::memcpy(&verts[i].p, base + i * 12, sizeof(glm::vec3));
        std::memcpy(&verts[i].uv, base + vert_count * 12 + i * 8, sizeof(glm::vec2));
    }
    std::vector<std::uint16_t> idx(index_count);
    std::memcpy(idx.data(), base + vert_count * 20, index_count * sizeof(std::uint16_t));
    return upload_mesh(device, verts, idx);
}

ComPtr<ID3D11ShaderResourceView> upload_rgba8(ID3D11Device* device, unsigned w, unsigned h,
                                              const void* pixels, bool srgb)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = w;
    desc.Height = h;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    const D3D11_SUBRESOURCE_DATA init{pixels, w * 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    require(device->CreateTexture2D(&desc, &init, &tex), "Create VandalFx texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    require(device->CreateShaderResourceView(tex.Get(), nullptr, &srv), "View VandalFx texture");
    return srv;
}

ComPtr<ID3D11ShaderResourceView> make_radial_texture(ID3D11Device* device, float mid_alpha)
{
    constexpr unsigned size = 64;
    std::array<std::uint8_t, size * size * 4> pixels{};
    for (unsigned y = 0; y < size; ++y) {
        for (unsigned x = 0; x < size; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - 32.f;
            const float dy = (static_cast<float>(y) + 0.5f) - 32.f;
            const float r = std::clamp(std::hypot(dx, dy) / 32.f, 0.f, 1.f);
            const float a = r <= 0.25f
                ? 1.f - (1.f - mid_alpha) * (r / 0.25f)
                : mid_alpha * (1.f - (r - 0.25f) / 0.75f);
            const std::size_t idx = (std::size_t{y} * size + x) * 4;
            pixels[idx + 0] = pixels[idx + 1] = pixels[idx + 2] = 255;
            pixels[idx + 3] = static_cast<std::uint8_t>(std::lround(std::clamp(a, 0.f, 1.f) * 255.f));
        }
    }
    return upload_rgba8(device, size, size, pixels.data(), false);
}

ComPtr<ID3D11ShaderResourceView> make_soft_texture(ID3D11Device* device)
{
    constexpr unsigned size = 64;
    constexpr float pi = std::numbers::pi_v<float>;
    std::array<std::uint8_t, size * size * 4> pixels{};
    for (unsigned y = 0; y < size; ++y) {
        for (unsigned x = 0; x < size; ++x) {
            const float sx = std::sin(pi * (static_cast<float>(x) + 0.5f) / 64.f);
            const float sy = std::sin(pi * (static_cast<float>(y) + 0.5f) / 64.f);
            const float v = sx * sx * sy * sy;
            const auto b = static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
            const std::size_t idx = (std::size_t{y} * size + x) * 4;
            pixels[idx + 0] = pixels[idx + 1] = pixels[idx + 2] = b;
            pixels[idx + 3] = 255;
        }
    }
    return upload_rgba8(device, size, size, pixels.data(), false);
}

int find_bone_idx(std::span<const std::string> names, std::string_view target)
{
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == target) return static_cast<int>(i);
    }
    return -1;
}

const assets::PackedBlob* find_blob(const assets::Pack& pack, std::string_view name)
{
    const auto it = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
    return it == pack.blobs.end() ? nullptr : &*it;
}

bool is_srgb_target(ID3D11RenderTargetView* target)
{
    if (!target) return false;
    ComPtr<ID3D11Resource> res;
    target->GetResource(&res);
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(res.As(&tex))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    tex->GetDesc(&desc);
    return desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
           desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

glm::vec3 vec3_from(const json& arr)
{
    const auto v = arr.get<std::array<float, 3>>();
    return {v[0], v[1], v[2]};
}

} // namespace

struct VandalFx::Impl {
    std::vector<DrawPart> parts;
    bool has_skin_flash{false};
    std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> textures;
    ComPtr<ID3D11ShaderResourceView> white_tex;
    ComPtr<ID3D11ShaderResourceView> radial_tex;
    ComPtr<ID3D11ShaderResourceView> soft_tex;
    GpuMesh sprite_quad;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> wrap_sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth_test_state;
    ComPtr<ID3D11DepthStencilState> depth_none_state;
    ComPtr<ID3D11BlendState> additive_blend;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;

    ID3D11ShaderResourceView* tex_for(const DrawPart& part) const
    {
        if (part.texture.empty()) {
            if (part.is_soft) return soft_tex.Get();
            return part.use_quad ? radial_tex.Get() : white_tex.Get();
        }
        const auto it = textures.find(part.texture);
        if (it != textures.end()) return it->second.Get();
        return part.use_quad ? radial_tex.Get() : white_tex.Get();
    }
};

VandalFx::VandalFx(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
VandalFx::~VandalFx() = default;

bool VandalFx::has_skin_flash() const noexcept
{
    return impl_ && impl_->has_skin_flash;
}

float VandalFx::champions_blade_activity(const VandalFxFrame& frame)
{
    if (!frame.visible) return 0.f;
    float intensity = 0.f;
    if (frame.equip_seconds >= 0.f && frame.equip_seconds < 1.27f) {
        intensity = std::sin(std::numbers::pi_v<float> * frame.equip_seconds / 1.27f) * 0.65f;
    }
    if (frame.inspect_seconds >= 0.f &&
        (frame.fire_seconds < 0.f || frame.inspect_seconds <= frame.fire_seconds)) {
        constexpr float life = 5.333333f;
        if (frame.inspect_seconds < life) {
            intensity = std::max(intensity,
                std::sin(std::numbers::pi_v<float> * frame.inspect_seconds / life) * 0.55f);
        }
    } else if (frame.fire_seconds >= 0.f) {
        const float life = frame.melee_heavy ? 1.f : 0.65f;
        if (frame.fire_seconds < life) {
            intensity = std::max(intensity,
                std::sin(std::numbers::pi_v<float> * frame.fire_seconds / life));
        }
    }
    return intensity;
}

std::unique_ptr<VandalFx> VandalFx::create(ID3D11Device* device, const assets::Pack& pack,
                                           const json& manifest,
                                           std::span<const std::byte> payload,
                                           const glm::mat4& root_inverse)
{
    const bool has_rogue = manifest.contains("rogueLaser") && manifest["rogueLaser"].is_object();
    const bool has_solar = manifest.contains("solarstrideFx") && manifest["solarstrideFx"].is_object();
    const bool has_prime_kunai = manifest.contains("primeKunai") && manifest["primeKunai"].is_object();
    const auto skin_id = manifest.contains("skin") && manifest["skin"].is_object()
        ? manifest["skin"].value("id", std::string{})
        : std::string{};
    const bool is_prelude = skin_id == "prelude-vandal";
    const bool is_champions_blade = skin_id == "champions-2024-blade" &&
        (!manifest["skin"].contains("bladeVfx") || manifest["skin"]["bladeVfx"] != false);
    glm::vec3 legion_tint{0.f};
    bool is_legion = false;
    if (manifest.contains("skinMaterials") && manifest["skinMaterials"].is_array() &&
        manifest["skinMaterials"].size() > 2 && manifest["skinMaterials"][2].is_object()) {
        const auto& blade_mat = manifest["skinMaterials"][2];
        if (blade_mat.value("kuronamiMaps", std::string{}) == "legion-edge" &&
            blade_mat.contains("emissiveFactor")) {
            is_legion = true;
            legion_tint = vec3_from(blade_mat.at("emissiveFactor"));
        }
    }
    if (!device || (!has_rogue && !has_solar && !is_prelude && !is_champions_blade &&
                    !has_prime_kunai && !is_legion)) {
        return nullptr;
    }

    auto impl = std::make_unique<Impl>();

    if (has_rogue) {
        const auto& spec = manifest["rogueLaser"];
        const glm::vec3 origin = vec3_from(spec.at("origin"));
        const glm::vec3 glow = vec3_from(spec.at("glow"));
        const glm::vec3 core = vec3_from(spec.at("core"));
        const glm::mat4 base_m = glm::translate(glm::mat4{1}, origin);

        const auto add_beam = [&](const json& bs, const glm::vec3& col) {
            DrawPart p;
            p.kind = 0;
            p.local = base_m;
            p.color_a = {col, bs.at("opacity").get<float>()};
            p.extra = {bs.at("sharpness").get<float>(), bs.at("fade").get<float>(), 0.f, 0.f};
            p.mesh = make_ribbon_mesh(device, bs.at("length").get<float>(), bs.at("width").get<float>());
            impl->parts.push_back(std::move(p));
        };
        add_beam(spec.at("glowBeam"), glow);
        add_beam(spec.at("coreBeam"), core);

        const auto add_dot = [&](float size, const glm::vec3& col, float op) {
            DrawPart p;
            p.kind = 1;
            p.local = base_m;
            p.color_a = {col, op};
            p.extra = {size, size, 0.f, 0.f};
            p.use_quad = true;
            impl->parts.push_back(std::move(p));
        };
        add_dot(spec.at("flareSize").get<float>(), glow, 0.9f);
        add_dot(spec.at("dotSize").get<float>(), core, 1.f);

        const auto glow_pack = spec.value("glowPack", std::string{});
        const auto variant = spec.value("glowVariant", std::string{"standard"});
        if (!glow_pack.empty()) {
            const auto* jblob = find_blob(pack, "aim-viewmodel/" + glow_pack + ".json");
            const auto* bblob = find_blob(pack, "aim-viewmodel/" + glow_pack + ".bin");
            if (jblob && bblob) {
                const auto fx_doc = json::parse(jblob->bytes.begin(), jblob->bytes.end());
                for (const auto& part : fx_doc.at("parts")) {
                    const glm::vec3 col = vec3_from(part.at("color").at(variant));
                    DrawPart dp;
                    dp.color_a = {col, 1.f};
                    if (part.contains("texture") && part["texture"].is_string()) {
                        dp.texture = part["texture"].get<std::string>();
                    }
                    if (part.at("kind").get<std::string>() == "mesh") {
                        dp.kind = 2;
                        dp.mesh = load_bin_mesh(device, bblob->bytes,
                            part.at("offset").get<std::size_t>(),
                            part.at("verts").get<std::size_t>(),
                            part.at("indices").get<std::size_t>());
                    } else {
                        dp.kind = 1;
                        dp.local = glm::translate(glm::mat4{1}, vec3_from(part.at("position")));
                        const auto sz = part.at("size").get<std::array<float, 2>>();
                        dp.extra = {sz[0], sz[1], 0.f, 0.f};
                        dp.use_quad = true;
                    }
                    impl->parts.push_back(std::move(dp));
                }
            }
        }
    }

    if (has_solar) {
        const auto& spec = manifest["solarstrideFx"];
        const auto fx_stem = spec.value("pack", std::string{});
        const auto variant = spec.value("variant", std::string{});
        const auto* jblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".json");
        const auto* bblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".bin");
        if (jblob && bblob) {
            const auto fx_doc = json::parse(jblob->bytes.begin(), jblob->bytes.end());
            const auto& variants = fx_doc.at("variants");
            if (variants.contains(variant)) {
                const auto& flames = variants.at(variant).at("flames");
                const json* middle = nullptr;
                const json* flame = nullptr;
                for (const auto& f : flames) {
                    const auto kind = f.value("kind", std::string{});
                    if (kind == "plane" && !middle) middle = &f;
                    if (kind == "flame" && !flame) flame = &f;
                }
                if (middle && flame && flame->contains("layers") && flame->at("layers").size() >= 3) {
                    const bool blue = variant.ends_with("-blue");
                    const auto src = vec3_from(flame->at("layers").at(blue ? 0 : 2).at("color"));
                    const float k = blue ? 1.4f : 0.55f;
                    const glm::vec3 col{1.f - std::exp(-src.x * k),
                                        1.f - std::exp(-src.y * k),
                                        1.f - std::exp(-src.z * k)};
                    DrawPart mp;
                    mp.kind = 3;
                    mp.color_a = {col, 3.2f};
                    mp.texture = flame->value("noise", std::string{});
                    mp.mesh = load_bin_mesh(device, bblob->bytes,
                        middle->at("offset").get<std::size_t>(),
                        middle->at("verts").get<std::size_t>(),
                        middle->at("indices").get<std::size_t>());
                    impl->parts.push_back(std::move(mp));

                    DrawPart cp;
                    cp.kind = 4;
                    cp.local = glm::translate(glm::mat4{1}, {-6.f, 5.3f, 34.f});
                    cp.color_a = {col, 0.9f};
                    cp.extra = {0.07f, 0.07f, 1.f, 0.f};
                    cp.use_quad = true;
                    cp.depth_test = false;
                    cp.is_chamber = true;
                    impl->parts.push_back(std::move(cp));
                }
            }
        }
    }

    if (is_prelude) {
        const auto& sfx = manifest.value("skinFx", json::object());
        const std::string noise_tex = sfx.value("noise", std::string{"solarstride-fx-t-noise-1-003.png"});
        const float gain = sfx.value("gain", 1.4f);
        const glm::vec3 line_col = sfx.contains("color")
            ? vec3_from(sfx["color"])
            : glm::vec3{0.62f, 0.06f, 1.f};

        constexpr float half_pi = std::numbers::pi_v<float> * 0.5f;
        const auto rot_xyz = [](float rx, float ry, float rz) {
            return glm::rotate(glm::mat4{1}, rx, {1, 0, 0}) *
                   glm::rotate(glm::mat4{1}, ry, {0, 1, 0}) *
                   glm::rotate(glm::mat4{1}, rz, {0, 0, 1});
        };

        DrawPart line;
        line.kind = 5;
        line.local = glm::translate(glm::mat4{1}, {0.f, 10.45f, 47.f}) * rot_xyz(-half_pi, 0.f, -half_pi);
        line.color_a = {line_col, gain};
        line.texture = noise_tex;
        line.mesh = make_plane_mesh(device, 30.f, 2.6f);
        impl->parts.push_back(std::move(line));

        struct RingSpec { glm::vec3 at; float size; glm::vec3 color; glm::vec3 core; float gain; };
        for (const auto& r : {
                 RingSpec{{0.f, 11.5f, 22.f}, 9.4f, {0.62f, 0.2f, 1.f}, {0.85f, 0.75f, 1.f}, 0.55f},
                 RingSpec{{0.f, 12.3f, -1.6f}, 6.f, {0.7f, 0.08f, 1.f}, {0.3f, 0.8f, 1.f}, 0.8f},
             }) {
            DrawPart rp;
            rp.kind = 6;
            rp.local = glm::translate(glm::mat4{1}, r.at) * rot_xyz(-half_pi, 0.f, 0.f);
            rp.color_a = {r.color, r.gain};
            rp.color_b = {r.core, 0.f};
            rp.texture = noise_tex;
            rp.mesh = make_plane_mesh(device, r.size, r.size);
            impl->parts.push_back(std::move(rp));
        }
    }

    if (is_champions_blade) {
        // 12 turbine rays on Turbine bone (champions-blade-vfx.mjs:41-52)
        {
            std::vector<Vertex> rv;
            std::vector<std::uint16_t> ri;
            for (int i = 0; i < 12; ++i) {
                const float angle = static_cast<float>(i) * std::numbers::pi_v<float> / 6.f;
                const float c = std::cos(angle), s = std::sin(angle);
                const float r0 = 2.2f, r1 = 5.6f, width = 0.16f;
                const auto base = static_cast<std::uint16_t>(rv.size());
                rv.push_back({{c * r0 + s * width, s * r0 - c * width, 0.16f}, {0.f, 1.f}});
                rv.push_back({{c * r1, s * r1, 0.16f}, {1.f, 0.5f}});
                rv.push_back({{c * r0 - s * width, s * r0 + c * width, 0.16f}, {0.f, 0.f}});
                ri.insert(ri.end(), {base, static_cast<std::uint16_t>(base + 1),
                                     static_cast<std::uint16_t>(base + 2)});
            }
            DrawPart rays;
            rays.kind = 7;
            rays.bone = "Turbine";
            rays.is_blade_fx = true;
            rays.mesh = upload_mesh(device, rv, ri);
            impl->parts.push_back(std::move(rays));
        }
        // Contour purple aura on Root bone (champions-blade-vfx.mjs:56-75)
        if (!payload.empty() && manifest.contains("gun") && manifest.contains("offsets") &&
            manifest["offsets"].contains("gun.mesh")) {
            const auto& gspec = manifest["gun"];
            const auto off_arr = manifest["offsets"]["gun.mesh"].get<std::array<std::size_t, 2>>();
            const auto count = gspec.at("verts").get<std::size_t>();
            if (off_arr[0] + count * 12 <= payload.size() && gspec.contains("groups")) {
                const auto* pos_ptr = reinterpret_cast<const glm::vec3*>(payload.data() + off_arr[0]);
                const std::size_t idx_off = off_arr[0] + count * (12 + 12 + 8 + 4 + 4);
                const auto tris = gspec.at("tris").get<std::size_t>();
                if (idx_off + tris * 6 <= payload.size()) {
                    const auto* idx_ptr = reinterpret_cast<const std::uint16_t*>(payload.data() + idx_off);
                    std::vector<std::array<float, 2>> pts;
                    for (const auto& grp : gspec["groups"]) {
                        if (grp.value("materialIndex", -1) != 2) continue;
                        const auto start = grp.at("start").get<std::size_t>();
                        const auto gcnt = grp.at("count").get<std::size_t>();
                        for (std::size_t k = start; k < start + gcnt && k < tris * 3; ++k) {
                            const auto vi = idx_ptr[k];
                            if (vi < count) pts.push_back({pos_ptr[vi].x, pos_ptr[vi].z});
                        }
                    }
                    if (pts.size() >= 3) {
                        std::sort(pts.begin(), pts.end(), [](const auto& a, const auto& b) {
                            return a[0] != b[0] ? a[0] < b[0] : a[1] < b[1];
                        });
                        const auto cross2 = [](const auto& a, const auto& b, const auto& c) {
                            return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
                        };
                        const auto half_hull = [&](const auto& seq) {
                            std::vector<std::array<float, 2>> h;
                            for (const auto& p : seq) {
                                while (h.size() > 1 && cross2(h[h.size() - 2], h.back(), p) <= 0.001f) {
                                    h.pop_back();
                                }
                                h.push_back(p);
                            }
                            return h;
                        };
                        auto lower = half_hull(pts);
                        std::reverse(pts.begin(), pts.end());
                        auto upper = half_hull(pts);
                        std::vector<std::array<float, 2>> hull;
                        if (!lower.empty()) hull.insert(hull.end(), lower.begin(), lower.end() - 1);
                        if (!upper.empty()) hull.insert(hull.end(), upper.begin(), upper.end() - 1);
                        if (hull.size() >= 3) {
                            std::vector<Vertex> av;
                            std::vector<std::uint16_t> ai;
                            const std::size_t n = hull.size();
                            for (std::size_t i = 0; i < n; ++i) {
                                const auto& prev = hull[(i + n - 1) % n];
                                const auto& cur = hull[i];
                                const auto& next = hull[(i + 1) % n];
                                float ax = cur[1] - prev[1], az = prev[0] - cur[0];
                                float bx = next[1] - cur[1], bz = cur[0] - next[0];
                                const float al = std::hypot(ax, az), bl = std::hypot(bx, bz);
                                if (al > 1e-6f) { ax /= al; az /= al; }
                                if (bl > 1e-6f) { bx /= bl; bz /= bl; }
                                float nx = ax + bx, nz = az + bz;
                                const float nl = std::hypot(nx, nz);
                                if (nl > 1e-6f) { nx /= nl; nz /= nl; }
                                const float miter = 1.f / std::max(0.5f, nx * bx + nz * bz);
                                for (const auto [dist, u] : {std::pair{-0.2f, 0.f}, {0.04f, 0.25f}, {0.95f, 1.f}}) {
                                    const glm::vec4 pt{cur[0] + nx * dist * miter, 0.f,
                                                       cur[1] + nz * dist * miter, 1.f};
                                    const glm::vec3 lp = glm::vec3(root_inverse * pt);
                                    av.push_back({lp, {u, 1.f - cur[1] / 100.f}});
                                }
                                const auto a = static_cast<std::uint16_t>(i * 3);
                                const auto b = static_cast<std::uint16_t>(((i + 1) % n) * 3);
                                for (std::uint16_t strip = 0; strip < 2; ++strip) {
                                    ai.insert(ai.end(), {
                                        static_cast<std::uint16_t>(a + strip),
                                        static_cast<std::uint16_t>(b + strip),
                                        static_cast<std::uint16_t>(a + strip + 1),
                                        static_cast<std::uint16_t>(b + strip),
                                        static_cast<std::uint16_t>(b + strip + 1),
                                        static_cast<std::uint16_t>(a + strip + 1),
                                    });
                                }
                            }
                            DrawPart aura;
                            aura.kind = 8;
                            aura.bone = "Root";
                            aura.is_blade_fx = true;
                            aura.mesh = upload_mesh(device, av, ai);
                            impl->parts.push_back(std::move(aura));
                        }
                    }
                }
            }
        }
    }

    if (has_prime_kunai) {
        const auto& spec = manifest["primeKunai"];
        const auto fx_stem = spec.value("fx", std::string{});
        const auto chroma = spec.value("chroma", std::string{"standard"});
        const auto* jblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".json");
        const auto* bblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".bin");
        if (jblob && bblob) {
            const auto fx_doc = json::parse(jblob->bytes.begin(), jblob->bytes.end());
            const auto& sets = fx_doc.at("sets");
            if (sets.contains("idle")) {
                for (const auto& part : sets.at("idle")) {
                    if (part.value("owner", std::string{"weapon"}) != "weapon") continue;
                    // PR 43: particle-sim parts (Kogitsune, Ayakashi; kogitsune-sim.mjs) and Reaver shader
                    // parts (reaver-fx-material.mjs) are not drawn by this static-glow path.
                    if (part.contains("sim") || part.contains("fx") || !part.contains("position")) continue;
                    const auto& cols = part.at("color");
                    const auto& col_arr = cols.contains(chroma) ? cols.at(chroma) : cols.at("standard");
                    const glm::vec3 col = vec3_from(col_arr);
                    const bool is_soft = part.value("soft", false);
                    const float op = 0.55f * (is_soft ? 0.5f : 1.f);
                    const auto soff = vec3_from(part.at("spawnOffset"));
                    const auto sq = part.at("spawnRotation").get<std::array<float, 4>>();
                    const auto pos = vec3_from(part.at("position"));
                    const glm::quat rot{sq[3], sq[0], sq[1], sq[2]};
                    DrawPart kp;
                    kp.kind = 9;
                    kp.bone = part.value("attach", std::string{"Root"});
                    kp.local = glm::translate(glm::mat4{1}, soff) * glm::mat4_cast(rot) *
                               glm::translate(glm::mat4{1}, pos);
                    kp.color_a = {col, op};
                    kp.is_soft = is_soft;
                    if (part.contains("texture") && part["texture"].is_string()) {
                        kp.texture = part["texture"].get<std::string>();
                    }
                    kp.mesh = load_bin_mesh(device, bblob->bytes,
                        part.at("offset").get<std::size_t>(),
                        part.at("verts").get<std::size_t>(),
                        part.at("indices").get<std::size_t>());
                    impl->parts.push_back(std::move(kp));
                }
            }
        }
    }

    if (is_legion) {
        // Aemondir Vandal blade edge aura + muzzle flash (legion-glow.mjs)
        const std::array<std::pair<glm::vec3, glm::vec3>, 3> edges{{
            {{1.3f, 0.f, -11.32f}, {39.65f, 0.f, -8.05f}},
            {{39.65f, 0.f, -8.05f}, {44.3f, 0.f, -0.8f}},
            {{5.f, 0.f, -0.78f}, {44.3f, 0.f, -0.8f}},
        }};
        std::vector<Vertex> lv;
        std::vector<std::uint16_t> li;
        for (const auto& [ea, eb] : edges) {
            const auto base_i = static_cast<std::uint16_t>(lv.size());
            for (const int end : {0, 1}) {
                for (const int side : {-1, 1}) {
                    lv.push_back({end ? eb : ea, {static_cast<float>(end), static_cast<float>(side)},
                                  end ? ea : eb});
                }
            }
            li.insert(li.end(), {base_i, static_cast<std::uint16_t>(base_i + 1),
                                 static_cast<std::uint16_t>(base_i + 2),
                                 static_cast<std::uint16_t>(base_i + 1),
                                 static_cast<std::uint16_t>(base_i + 3),
                                 static_cast<std::uint16_t>(base_i + 2)});
        }
        DrawPart lg;
        lg.kind = 10;
        lg.bone = "Blade";
        lg.color_a = {legion_tint, 1.f};
        lg.mesh = upload_mesh(device, lv, li);
        impl->parts.push_back(std::move(lg));

        const std::array<Vertex, 4> fv{{
            {{-1.f, -1.f, 0.f}, {0.f, 0.f}},
            {{ 1.f, -1.f, 0.f}, {1.f, 0.f}},
            {{ 1.f,  1.f, 0.f}, {1.f, 1.f}},
            {{-1.f,  1.f, 0.f}, {0.f, 1.f}},
        }};
        const std::array<std::uint16_t, 6> fi{0, 1, 2, 0, 2, 3};
        DrawPart sf;
        sf.kind = 11;
        sf.bone = "Muzzle";
        sf.color_a = {legion_tint, 1.f};
        sf.mesh = upload_mesh(device, fv, fi);
        impl->parts.push_back(std::move(sf));
        impl->has_skin_flash = true;
    }

    if (impl->parts.empty()) {
        return nullptr;
    }

    const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    impl->white_tex = upload_rgba8(device, 1, 1, white.data(), true);
    impl->radial_tex = make_radial_texture(device, 0.55f);
    impl->soft_tex = make_soft_texture(device);

    for (const auto& img : pack.images) {
        if (!img.name.starts_with("aim-viewmodel/") || img.texture.mips.empty()) continue;
        const auto rel = img.name.substr(std::string_view("aim-viewmodel/").size());
        const auto& mip = img.texture.mips.front();
        impl->textures.emplace(rel, upload_rgba8(device, mip.width, mip.height, mip.bytes.data(), true));
    }

    const std::array<Vertex, 4> quad_verts{{
        {{0, 0, 0}, {0, 0}},
        {{0, 0, 0}, {1, 0}},
        {{0, 0, 0}, {0, 1}},
        {{0, 0, 0}, {1, 1}},
    }};
    const std::array<std::uint16_t, 6> quad_idx{0, 1, 2, 2, 1, 3};
    impl->sprite_quad = upload_mesh(device, quad_verts, quad_idx);
    impl->constants = make_buffer(device, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, nullptr);

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&samp, &impl->wrap_sampler), "Create VandalFx sampler");

    D3D11_RASTERIZER_DESC rast{};
    rast.FillMode = D3D11_FILL_SOLID;
    rast.CullMode = D3D11_CULL_NONE;
    rast.DepthClipEnable = TRUE;
    rast.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&rast, &impl->raster), "Create VandalFx rasterizer");

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&ds, &impl->depth_test_state), "Create VandalFx depth state");
    ds.DepthEnable = FALSE;
    require(device->CreateDepthStencilState(&ds, &impl->depth_none_state), "Create VandalFx no-depth state");

    D3D11_BLEND_DESC add{};
    add.RenderTarget[0].BlendEnable = TRUE;
    add.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    add.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    add.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    add.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    add.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    add.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    add.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&add, &impl->additive_blend), "Create VandalFx blend");

    ComPtr<ID3DBlob> vs_code, ps_code, err;
    if (FAILED(av::render::cached_compile(kVandalFxShader, sizeof(kVandalFxShader) - 1, "vandal_fx", nullptr, nullptr,
                          "vs_main", "vs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &vs_code, &err))) {
        throw std::runtime_error(err ? static_cast<const char*>(err->GetBufferPointer()) : "VandalFx VS failed");
    }
    if (FAILED(av::render::cached_compile(kVandalFxShader, sizeof(kVandalFxShader) - 1, "vandal_fx", nullptr, nullptr,
                          "ps_main", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &ps_code, &err))) {
        throw std::runtime_error(err ? static_cast<const char*>(err->GetBufferPointer()) : "VandalFx PS failed");
    }
    require(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(), nullptr, &impl->vs),
            "Create VandalFx VS");
    require(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(), nullptr, &impl->ps),
            "Create VandalFx PS");

    constexpr D3D11_INPUT_ELEMENT_DESC elems[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, p)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv)},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, n)},
    };
    require(device->CreateInputLayout(elems, 3, vs_code->GetBufferPointer(), vs_code->GetBufferSize(),
                                      &impl->layout), "Create VandalFx layout");

    return std::unique_ptr<VandalFx>(new VandalFx(std::move(impl)));
}

void VandalFx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                    ID3D11DepthStencilView* /*depth*/, const VandalFxFrame& frame)
{
    if (!frame.visible || !context || !target) return;
    auto& s = *impl_;
    const float out_srgb = is_srgb_target(target) ? 1.f : 0.f;
    const float heat = frame.fire_seconds >= 0.f ? std::exp(-frame.fire_seconds / 0.35f) : 0.f;
    const float blade_act = champions_blade_activity(frame);
    const float chamber_alpha = (0.75f + 0.15f * std::sin(frame.seconds * 2.4f) + 0.3f * heat) *
        (1.f - std::clamp(frame.ads * 2.f, 0.f, 1.f));

    context->RSSetState(s.raster.Get());
    context->OMSetBlendState(s.additive_blend.Get(), nullptr, UINT_MAX);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetInputLayout(s.layout.Get());
    context->VSSetShader(s.vs.Get(), nullptr, 0);
    context->PSSetShader(s.ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetSamplers(0, 1, s.wrap_sampler.GetAddressOf());

    for (const auto& part : s.parts) {
        if (part.kind == 11 && !(frame.fire_seconds >= 0.f && frame.fire_seconds < 0.092f)) {
            continue;
        }
        const int bi = find_bone_idx(frame.gun_names, part.bone);
        const glm::mat4 bone_w = bi >= 0 && static_cast<std::size_t>(bi) < frame.gun_world.size()
            ? frame.gun_mount * frame.gun_world[static_cast<std::size_t>(bi)]
            : frame.gun_mount;
        const glm::mat4 world = bone_w * part.local;
        Constants cb{};
        cb.world = world;
        cb.projection = frame.projection;
        cb.color_a = part.color_a;
        if (part.is_chamber) {
            cb.color_a.a = chamber_alpha;
        }
        cb.color_b = part.color_b;
        cb.params = {static_cast<float>(part.kind), frame.seconds, heat, out_srgb};
        cb.extra = part.extra;
        if (part.kind == 10) {
            // aemondir-inspect-glow-v1 (16 Dec 2026, user): the blade aura shows only while inspecting
            // (was always on, brighter on inspect/draw). Fades in 0.25 s, out over the last 0.5 s.
            constexpr float inspect_life = 4.167f;
            const float t = frame.inspect_seconds;
            const bool inspect = t >= 0.f && t < inspect_life &&
                (frame.fire_seconds < 0.f || t <= frame.fire_seconds);
            if (!inspect) continue;
            const float fade = std::clamp(t / 0.25f, 0.f, 1.f) *
                std::clamp((inspect_life - t) / 0.5f, 0.f, 1.f);
            const float pulse = 0.94f + 0.115f * std::sin(frame.seconds * 3.1f);
            const float energy = pulse * 1.42f * fade *
                (1.f - 0.62f * std::clamp(frame.ads, 0.f, 1.f));
            cb.color_a.a = energy;
            cb.params.y = std::fmod(frame.seconds, 50.f);
        } else if (part.kind == 11) {
            const float life = frame.fire_seconds / 0.092f;
            const float shot = frame.seconds - frame.fire_seconds;
            const float turn = std::fmod(shot * 61.7f, 2.f * std::numbers::pi_v<float>);
            cb.extra = {life, turn, std::clamp(frame.ads, 0.f, 1.f), 0.f};
        } else if (part.is_blade_fx) {
            cb.extra.x = blade_act;
        } else if (part.use_quad && !part.is_chamber) {
            const float sx = glm::length(glm::vec3{world[0]});
            const float sy = glm::length(glm::vec3{world[1]});
            cb.extra.x *= sx;
            cb.extra.y *= sy;
        }
        context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);
        context->OMSetDepthStencilState(part.depth_test ? s.depth_test_state.Get()
                                                        : s.depth_none_state.Get(), 0);
        ID3D11ShaderResourceView* tex = s.tex_for(part);
        context->PSSetShaderResources(0, 1, &tex);

        const auto& gm = part.use_quad ? s.sprite_quad : part.mesh;
        const UINT stride = sizeof(Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, gm.vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(gm.ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->DrawIndexed(gm.index_count, 0, 0);
    }

    ID3D11ShaderResourceView* none = nullptr;
    context->PSSetShaderResources(0, 1, &none);
}

} // namespace av
