#include "naru_kami_fx.hpp"

#include "av/core/json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <unordered_map>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;
using nlohmann::json;

// port: app/site/aim-viewmodel/naru-kami-fx.mjs:97-105,157-158 @91eb5be
constexpr char naru_fx_shader[] = R"HLSL(
cbuffer NaruFx : register(b0) {
    float4x4 world;
    float4x4 projection;
    float4 tint;         // rgb color, a opacity
    float4 uv_xform;     // xy repeat, zw offset
    float4 mode;         // x is_sprite, y out_srgb, z water_time, w water_reveal
    float4 sprite_size;  // xy view-space meters
    float4 water_low;
    float4 water_high;
    float4 water_edge;
};

Texture2D tex0 : register(t0);
Texture2D tex1 : register(t1);
SamplerState wrap_sampler : register(s0);

struct BasicVertex {
    float3 p : POSITION;
    float2 uv : TEXCOORD0;
};

struct SweepVertex {
    float3 p : POSITION;
    float2 uv : TEXCOORD0;
    float alpha : TEXCOORD1;
};

struct BasicPixel {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
};

struct WaterPixel {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float blade_along : TEXCOORD1;
};

struct SweepPixel {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float alpha : TEXCOORD1;
};

float3 srgb_from_linear(float3 c) {
    return lerp(12.92 * c, 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055, step(0.0031308, c));
}

float3 linear_from_srgb(float3 c) {
    return lerp(c / 12.92, pow(max((c + 0.055) / 1.055, 0.0), 2.4), step(0.04045, c));
}

BasicPixel vs_basic(BasicVertex v) {
    BasicPixel o;
    float3 view_p;
    float2 uv;
    if (mode.x > 0.5) {
        float3 center = float3(world[0][3], world[1][3], world[2][3]);
        view_p = center + float3((v.uv.x - 0.5) * sprite_size.x,
                                 (0.5 - v.uv.y) * sprite_size.y, 0.0);
        float v_three = 1.0 - v.uv.y;
        uv = float2(v.uv.x * uv_xform.x + uv_xform.z,
                    1.0 - (v_three * uv_xform.y + uv_xform.w));
    } else {
        view_p = mul(world, float4(v.p, 1.0)).xyz;
        uv = float2(v.uv.x * uv_xform.x + uv_xform.z,
                    1.0 - (v.uv.y * uv_xform.y + uv_xform.w));
    }
    o.clip = mul(projection, float4(view_p, 1.0));
    o.uv = uv;
    return o;
}

float4 ps_basic(BasicPixel i) : SV_Target {
    float4 tex = tex0.Sample(wrap_sampler, i.uv);
    float3 c = tint.rgb * tex.rgb;
    float a = saturate(tint.a * tex.a);
    if (mode.y < 0.5) {
        c = srgb_from_linear(c);
    }
    return float4(c, a);
}

WaterPixel vs_water(BasicVertex v) {
    WaterPixel o;
    float3 view_p = mul(world, float4(v.p, 1.0)).xyz;
    o.clip = mul(projection, float4(view_p, 1.0));
    o.uv = v.uv;
    o.blade_along = clamp((v.p.y - 10.71) / 85.02, 0.0, 1.0);
    return o;
}

float4 ps_water(WaterPixel i) : SV_Target {
    float reveal = mode.w >= 1.0
        ? 1.0
        : 1.0 - smoothstep(mode.w - 0.035, mode.w + 0.035, i.blade_along);
    if (reveal <= 0.0) discard;
    float2 p = i.uv;
    float2 u1 = p * float2(1.1, 2.0) + float2(0.012, -0.035) * mode.z;
    float2 u2 = p * float2(2.4, 1.7) + float2(-0.018, 0.026) * mode.z;
    float2 u3 = p * float2(1.5, 1.5) + float2(-0.014, 0.025) * mode.z;
    float n = tex0.Sample(wrap_sampler, float2(u1.x, 1.0 - u1.y)).r;
    float n2 = tex0.Sample(wrap_sampler, float2(u2.x, 1.0 - u2.y)).r;
    float c = tex1.Sample(wrap_sampler, float2(u3.x, 1.0 - u3.y)).r;
    float wave = max(smoothstep(0.025, 0.32, c) * (0.5 + 0.5 * n2),
                     smoothstep(0.25, 0.65, 0.65 * n + 0.35 * n2) * 0.55);
    float edge = 1.0 - smoothstep(0.02, 0.15, min(p.y, 1.0 - p.y));
    float3 base = lerp(water_low.rgb, water_high.rgb, clamp(0.23 + n * 0.60, 0.0, 1.0));
    float3 col = lerp(base, water_high.rgb, clamp(wave * 0.85 + edge * 0.55, 0.0, 0.9))
               + water_edge.rgb * edge;
    if (mode.y > 0.5) {
        col = linear_from_srgb(col);
    }
    return float4(col, 0.88 * reveal);
}

SweepPixel vs_sweep(SweepVertex v) {
    SweepPixel o;
    o.clip = mul(projection, float4(v.p, 1.0));
    o.uv = v.uv;
    o.alpha = v.alpha;
    return o;
}

float4 ps_sweep(SweepPixel i) : SV_Target {
    float n = tex0.Sample(wrap_sampler, float2(i.uv.x * 2.0, 1.0 - i.uv.y)).r;
    float edge = smoothstep(0.0, 0.12, i.uv.y) * (1.0 - smoothstep(0.88, 1.0, i.uv.y));
    float3 c = tint.rgb * (0.5 + 0.5 * n);
    if (mode.y < 0.5) {
        c = srgb_from_linear(c);
    }
    return float4(c, i.alpha * edge * 0.48);
}
)HLSL";

struct Constants {
    glm::mat4 world{1};
    glm::mat4 projection{1};
    glm::vec4 tint{1};
    glm::vec4 uv_xform{1, 1, 0, 0};
    glm::vec4 mode{0};
    glm::vec4 sprite_size{0};
    glm::vec4 water_low{0};
    glm::vec4 water_high{0};
    glm::vec4 water_edge{0};
};

struct BasicVertex {
    glm::vec3 p;
    glm::vec2 uv;
};

struct SweepVertex {
    glm::vec3 p;
    glm::vec2 uv;
    float alpha;
};

struct GpuMesh {
    ComPtr<ID3D11Buffer> vertices;
    ComPtr<ID3D11Buffer> indices;
    UINT index_count{};
};

struct FxPart {
    std::string set;
    std::string system;
    std::string emitter;
    std::string mesh_name;
    std::string texture;
    bool is_mesh{};
    bool is_water{};
    bool character_owner{};
    std::string attach;
    glm::mat4 local_matrix{1};
    glm::vec3 color{1};
    float delay{};
    float life{};
    std::optional<float> fade;
    bool trail{};
    glm::vec2 size{1, 1};
    glm::vec2 uv_repeat{1, 1};
    std::size_t bin_offset{};
    std::size_t verts{};
    std::size_t indices{};
};

struct TrailSample {
    float t{};
    glm::vec3 base{0};
    glm::vec3 tip{0};
};

enum class Chroma { standard, purple, white, black };

// port: app/site/aim-viewmodel/naru-kami-fx.mjs:29 @91eb5be
Chroma chroma_of(std::string_view skin_id)
{
    if (skin_id.ends_with("-purple")) return Chroma::purple;
    if (skin_id.ends_with("-white")) return Chroma::white;
    if (skin_id.ends_with("-black")) return Chroma::black;
    return Chroma::standard;
}

const char* chroma_key(Chroma c)
{
    switch (c) {
    case Chroma::purple: return "purple";
    case Chroma::white: return "white";
    case Chroma::black: return "black";
    case Chroma::standard: default: return "standard";
    }
}

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> error;
    if (FAILED(av::render::cached_compile(naru_fx_shader, sizeof(naru_fx_shader) - 1, "naru_fx", nullptr, nullptr,
                          entry, profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error))) {
        throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer())
                                       : "Failed to compile naru-kami-fx shader");
    }
    return code;
}

ComPtr<ID3D11Buffer> make_buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* data,
                                 bool dynamic = false)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = bind;
    desc.Usage = dynamic ? D3D11_USAGE_DYNAMIC : (data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT);
    desc.CPUAccessFlags = dynamic ? D3D11_CPU_ACCESS_WRITE : 0;
    D3D11_SUBRESOURCE_DATA init{data, 0, 0};
    ComPtr<ID3D11Buffer> out;
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &out), "Create NaruFx buffer");
    return out;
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
    require(device->CreateTexture2D(&desc, &init, &tex), "Create NaruFx texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    require(device->CreateShaderResourceView(tex.Get(), nullptr, &srv), "View NaruFx texture");
    return srv;
}

// port: app/site/aim-viewmodel/naru-kami-fx.mjs:17-27 @91eb5be
ComPtr<ID3D11ShaderResourceView> make_radial_texture(ID3D11Device* device)
{
    constexpr unsigned size = 64;
    std::array<std::uint8_t, size * size * 4> pixels{};
    for (unsigned y = 0; y < size; ++y) {
        for (unsigned x = 0; x < size; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - 32.f;
            const float dy = (static_cast<float>(y) + 0.5f) - 32.f;
            const float r = std::clamp(std::hypot(dx, dy) / 32.f, 0.f, 1.f);
            const float a = r <= 0.3f
                ? 1.f - 0.5f * (r / 0.3f)
                : 0.5f * (1.f - (r - 0.3f) / 0.7f);
            const std::size_t idx = (std::size_t{y} * size + x) * 4;
            pixels[idx + 0] = 255;
            pixels[idx + 1] = 255;
            pixels[idx + 2] = 255;
            pixels[idx + 3] = static_cast<std::uint8_t>(std::lround(std::clamp(a, 0.f, 1.f) * 255.f));
        }
    }
    return upload_rgba8(device, size, size, pixels.data(), false);
}

int find_bone(std::span<const std::string> names, std::string_view name)
{
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name) return static_cast<int>(i);
    }
    return -1;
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

const assets::PackedBlob& find_blob(const assets::Pack& pack, std::string_view name)
{
    const auto it = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
    if (it == pack.blobs.end()) {
        throw std::runtime_error("Missing Naru Kami FX blob: " + std::string(name));
    }
    return *it;
}

glm::vec3 vec3_from(const json& arr)
{
    const auto v = arr.get<std::array<float, 3>>();
    return {v[0], v[1], v[2]};
}

glm::quat quat_from(const json& arr)
{
    const auto v = arr.get<std::array<float, 4>>();
    return {v[3], v[0], v[1], v[2]};
}

struct ActiveDraw {
    const FxPart* part{};
    float opacity{};
    float uv_offset_y{};
    float water_reveal{1.f};
    glm::mat4 world{1};
};

} // namespace

struct NaruKamiFx::Impl {
    Chroma chroma{Chroma::standard};
    glm::vec3 water_low{0.165f, 0.298f, 0.569f};
    glm::vec3 water_high{0.72f, 1.02f, 1.08f};
    glm::vec3 water_edge{0.f, 0.f, 0.f};
    glm::vec3 sweep_tint{0.18f, 0.72f, 1.0f};

    std::unordered_map<std::string, std::vector<FxPart>> sets;
    std::unordered_map<std::size_t, GpuMesh> meshes;
    std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> textures;
    ComPtr<ID3D11ShaderResourceView> white_tex;
    ComPtr<ID3D11ShaderResourceView> radial_tex;
    GpuMesh sprite_quad;
    ComPtr<ID3D11Buffer> sweep_vb;
    ComPtr<ID3D11Buffer> sweep_ib;

    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> wrap_sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11BlendState> additive_blend;
    ComPtr<ID3D11BlendState> normal_blend;

    ComPtr<ID3D11VertexShader> vs_basic;
    ComPtr<ID3D11PixelShader> ps_basic;
    ComPtr<ID3D11InputLayout> layout_basic;
    ComPtr<ID3D11VertexShader> vs_water;
    ComPtr<ID3D11PixelShader> ps_water;
    ComPtr<ID3D11VertexShader> vs_sweep;
    ComPtr<ID3D11PixelShader> ps_sweep;
    ComPtr<ID3D11InputLayout> layout_sweep;

    std::vector<TrailSample> trail;
    std::int64_t sweep_tick{-1};
    float sweep_event_at{-1.f};
    float sweep_last{-std::numeric_limits<float>::infinity()};

    std::vector<ActiveDraw> pending_draws;

    ID3D11ShaderResourceView* tex_for(const std::string& name, bool is_sprite) const
    {
        if (name.empty()) {
            return is_sprite ? radial_tex.Get() : white_tex.Get();
        }
        const auto it = textures.find(name);
        if (it != textures.end()) {
            return it->second.Get();
        }
        return is_sprite ? radial_tex.Get() : white_tex.Get();
    }

    std::optional<glm::mat4> part_world(const FxPart& part, const NaruKamiFrame& frame) const
    {
        if (part.character_owner) {
            int bone = find_bone(frame.arms_bones, part.attach);
            if (bone < 0) bone = find_bone(frame.arms_bones, "Root");
            if (bone < 0 || static_cast<std::size_t>(bone) >= frame.arms_world.size()) {
                return std::nullopt;
            }
            return frame.mount * frame.arms_world[static_cast<std::size_t>(bone)] * part.local_matrix;
        }
        int bone = find_bone(frame.gun_bones, part.attach);
        if (bone < 0) bone = find_bone(frame.gun_bones, "Root");
        if (bone < 0 || static_cast<std::size_t>(bone) >= frame.gun_world.size()) {
            return std::nullopt;
        }
        return frame.gun_mount * frame.gun_world[static_cast<std::size_t>(bone)] * part.local_matrix;
    }

    void update_state(const NaruKamiFrame& frame, NaruKamiSnapshot& snap)
    {
        snap = {};
        pending_draws.clear();

        // port: app/site/aim-viewmodel/naru-kami-fx.mjs:193-207 @91eb5be
        float reveal = 1.f;
        const FxPart* water_part = nullptr;
        if (const auto it = sets.find("katanaIdle"); it != sets.end()) {
            for (const auto& p : it->second) {
                if (p.is_water) {
                    water_part = &p;
                    break;
                }
            }
        }
        if (!frame.visual_kunai && frame.equip_seconds >= 0.f && frame.equip_seconds < 0.7f) {
            reveal = 0.f;
            if (frame.equip_seconds >= 0.44f && water_part) {
                const auto blade_world = part_world(*water_part, frame);
                const int finger_bone = find_bone(frame.arms_bones, "L_Index3");
                if (blade_world && finger_bone >= 0 &&
                    static_cast<std::size_t>(finger_bone) < frame.arms_world.size()) {
                    const glm::vec3 finger_world{
                        (frame.mount * frame.arms_world[static_cast<std::size_t>(finger_bone)])[3]};
                    const glm::vec3 finger_local{
                        glm::inverse(*blade_world) * glm::vec4(finger_world, 1.f)};
                    reveal = std::clamp((finger_local.y - 10.71f) / 85.02f, 0.f, 1.f);
                }
            }
        }
        snap.water_reveal = reveal;

        // port: app/site/aim-viewmodel/naru-kami-fx.mjs:165-187 @91eb5be
        const bool attacking = frame.visible && !frame.visual_kunai &&
            frame.fire_seconds >= 0.f && frame.fire_seconds < 0.8f &&
            !frame.melee_transform &&
            (frame.inspect_seconds < 0.f || frame.fire_seconds < frame.inspect_seconds);
        const float event_at = frame.seconds - frame.fire_seconds;
        const bool same_event = frame.fire_tick >= 0
            ? (frame.fire_tick == sweep_tick)
            : (sweep_tick < 0 && std::abs(event_at - sweep_event_at) <= 0.02f);
        if (!attacking || !same_event || frame.seconds < sweep_last ||
            frame.seconds - sweep_last > 0.12f) {
            trail.clear();
            sweep_tick = attacking ? frame.fire_tick : -1;
            sweep_event_at = attacking ? event_at : -1.f;
        }
        if (attacking && water_part) {
            if (const auto blade_world = part_world(*water_part, frame)) {
                const glm::vec3 base{(*blade_world) * glm::vec4(0.f, 10.71f, 0.f, 1.f)};
                const glm::vec3 tip{(*blade_world) * glm::vec4(0.f, 95.73f, 0.f, 1.f)};
                if (frame.seconds > sweep_last || trail.empty()) {
                    trail.push_back({frame.seconds, base, tip});
                }
                while (trail.size() > 24 ||
                       (!trail.empty() && frame.seconds - trail.front().t > 0.14f)) {
                    trail.erase(trail.begin());
                }
            }
        }
        sweep_last = frame.seconds;
        snap.sweep_active = attacking && trail.size() > 1;
        snap.sweep_samples = trail.size();

        if (!frame.visible) {
            return;
        }

        // port: app/site/aim-viewmodel/naru-kami-fx.mjs:208-218 @91eb5be
        const std::string idle_name = frame.visual_kunai ? "kunaiIdle" : "katanaIdle";
        snap.active_idle_set = idle_name;
        if (const auto it = sets.find(idle_name); it != sets.end()) {
            const float scroll_y = -std::fmod(frame.seconds * 0.25f, 1.f);
            for (const auto& part : it->second) {
                const bool blade_part = !frame.visual_kunai &&
                    part.system == "Melee_Ninja2_Aggressive_Idle";
                const bool on = !blade_part || (part.is_water ? reveal > 0.f : reveal >= 0.95f);
                if (!on) continue;
                const float base_fade = part.fade.value_or(1.f);
                const float op = part.is_water
                    ? 0.88f * reveal
                    : (frame.visual_kunai
                        ? base_fade
                        : std::min(base_fade, !part.is_mesh ? 0.14f : 0.18f) *
                              (blade_part ? reveal : 1.f));
                const float off_y = (part.trail && !part.texture.empty()) ? scroll_y : 0.f;
                if (const auto w = part_world(part, frame)) {
                    pending_draws.push_back({&part, op, off_y, reveal, *w});
                }
                snap.parts.push_back({idle_name, part.system, part.emitter, part.mesh_name,
                                      op, off_y, part.is_water});
            }
        }

        // port: app/site/aim-viewmodel/naru-kami-fx.mjs:229-249 @91eb5be
        const bool inspect_active = frame.inspect_seconds >= 0.f &&
            (frame.fire_seconds < 0.f || frame.inspect_seconds <= frame.fire_seconds);
        if (!inspect_active) {
            return;
        }
        const bool kunai_set = frame.melee_transform
            ? frame.melee_from_kunai : frame.melee_kunai;
        const std::string set_name = kunai_set ? "kunai" : "katana";
        snap.active_inspect_set = set_name;
        if (const auto it = sets.find(set_name); it != sets.end()) {
            const float t = frame.inspect_seconds;
            for (const auto& part : it->second) {
                const float local = t - part.delay;
                if (local < 0.f || local > part.life) continue;
                const float u = part.life > 0.f ? local / part.life : 1.f;
                const float op = std::min(1.f, u / 0.15f) *
                    std::min(1.f, (1.f - u) / 0.35f) * part.fade.value_or(1.f);
                const float off_y = (part.trail && !part.texture.empty()) ? -u : 0.f;
                if (const auto w = part_world(part, frame)) {
                    pending_draws.push_back({&part, op, off_y, 1.f, *w});
                }
                snap.parts.push_back({set_name, part.system, part.emitter, part.mesh_name,
                                      op, off_y, false});
            }
        }
    }
};

NaruKamiFx::NaruKamiFx(ID3D11Device* device, const assets::Pack& pack,
                       std::string_view stem, std::string_view skin_id)
    : impl_(std::make_unique<Impl>())
{
    auto& s = *impl_;
    s.chroma = chroma_of(skin_id);
    const char* key = chroma_key(s.chroma);

    // port: app/site/aim-viewmodel/naru-kami-fx.mjs:92-94,153 @91eb5be
    switch (s.chroma) {
    case Chroma::purple:
        s.water_low = {0.016f, 0.008f, 0.18f};
        s.water_high = {0.357f, 0.365f, 0.596f};
        s.water_edge = {0.28f, 0.25f, 0.65f};
        s.sweep_tint = {0.48f, 0.36f, 1.0f};
        break;
    case Chroma::white:
        s.water_low = {0.341f, 0.365f, 0.569f};
        s.water_high = {1.08f, 1.10f, 1.13f};
        s.water_edge = {0.22f, 0.23f, 0.27f};
        s.sweep_tint = {0.68f, 0.82f, 1.0f};
        break;
    case Chroma::black:
        s.water_low = {0.086f, 0.090f, 0.110f};
        s.water_high = {0.243f, 0.247f, 0.302f};
        s.water_edge = {0.f, 0.f, 0.f};
        s.sweep_tint = {0.43f, 0.53f, 0.7f};
        break;
    case Chroma::standard:
    default:
        s.water_low = {0.165f, 0.298f, 0.569f};
        s.water_high = {0.72f, 1.02f, 1.08f};
        s.water_edge = {0.f, 0.f, 0.f};
        s.sweep_tint = {0.18f, 0.72f, 1.0f};
        break;
    }

    const std::string prefix = "aim-viewmodel/" + std::string(stem);
    const auto& json_blob = find_blob(pack, prefix + ".json");
    const auto& bin_blob = find_blob(pack, prefix + ".bin");
    const auto doc = json::parse(json_blob.bytes.begin(), json_blob.bytes.end());
    const auto& sets_json = doc.at("sets");

    for (const char* set_name : {"katana", "kunai", "katanaIdle", "kunaiIdle"}) {
        if (!sets_json.contains(set_name)) continue;
        std::vector<FxPart> parts;
        bool water_body_seen = false;
        for (const auto& entry : sets_json.at(set_name)) {
            const auto sys = entry.value("system", std::string{});
            const auto mesh_name = entry.value("mesh", std::string{});
            // port: app/site/aim-viewmodel/naru-kami-fx.mjs:74-77 @91eb5be
            if (std::string_view(set_name) == "katanaIdle" &&
                sys == "Melee_Ninja2_Aggressive_Idle" && mesh_name == "body_VFX_v2") {
                if (water_body_seen) continue;
                water_body_seen = true;
            }
            FxPart part;
            part.set = set_name;
            part.system = sys;
            part.emitter = entry.value("emitter", std::string{});
            part.mesh_name = mesh_name;
            if (entry.contains("texture") && entry.at("texture").is_string()) {
                part.texture = entry.at("texture").get<std::string>();
            }
            part.is_mesh = entry.at("kind").get<std::string>() == "mesh";
            part.is_water = std::string_view(set_name) == "katanaIdle" &&
                mesh_name == "body_VFX_v2";
            part.character_owner = entry.value("owner", std::string{"weapon"}) == "character";
            part.attach = entry.value("attach", std::string{"Root"});

            const glm::vec3 spawn_offset = vec3_from(entry.at("spawnOffset"));
            const glm::quat spawn_rot = quat_from(entry.at("spawnRotation"));
            const glm::vec3 pos = vec3_from(entry.at("position"));
            part.local_matrix = glm::translate(glm::mat4{1}, spawn_offset) *
                glm::mat4_cast(spawn_rot) * glm::translate(glm::mat4{1}, pos);

            part.color = vec3_from(entry.at("color").at(key));
            // port: app/site/aim-viewmodel/naru-kami-fx.mjs:81-85 @91eb5be
            if (std::string_view(set_name) == "katanaIdle" &&
                sys == "Melee_Ninja2_Aggressive_Idle" && s.chroma != Chroma::standard) {
                if (s.chroma == Chroma::purple) part.color = {0.29f, 0.27f, 0.55f};
                else if (s.chroma == Chroma::white) part.color = {0.72f, 0.76f, 1.0f};
                else if (s.chroma == Chroma::black) part.color = {0.21f, 0.22f, 0.26f};
            }

            part.delay = entry.value("delay", 0.f);
            part.life = entry.value("life", 0.f);
            if (entry.contains("fade") && entry.at("fade").is_number()) {
                part.fade = entry.at("fade").get<float>();
            }
            part.trail = entry.value("trail", false);
            if (!part.is_mesh) {
                const auto sz = entry.at("size").get<std::array<float, 2>>();
                part.size = {sz[0], sz[1]};
                if (entry.contains("subUV") && entry.at("subUV").is_array()) {
                    const auto sub = entry.at("subUV").get<std::array<float, 2>>();
                    part.uv_repeat = {sub[0] > 0.f ? 1.f / sub[0] : 1.f,
                                      sub[1] > 0.f ? 1.f / sub[1] : 1.f};
                }
            } else {
                part.bin_offset = entry.at("offset").get<std::size_t>();
                part.verts = entry.at("verts").get<std::size_t>();
                part.indices = entry.at("indices").get<std::size_t>();
                const std::size_t required = part.bin_offset + part.verts * 20 + part.indices * 2;
                if (part.verts == 0 || part.indices == 0 || required > bin_blob.bytes.size()) {
                    throw std::runtime_error("Invalid naru-kami-fx mesh range");
                }
                if (device && !s.meshes.contains(part.bin_offset)) {
                    const auto* base = bin_blob.bytes.data() + part.bin_offset;
                    std::vector<BasicVertex> verts(part.verts);
                    for (std::size_t i = 0; i < part.verts; ++i) {
                        std::memcpy(&verts[i].p, base + i * 12, sizeof(glm::vec3));
                        std::memcpy(&verts[i].uv, base + part.verts * 12 + i * 8, sizeof(glm::vec2));
                    }
                    const auto* idx = base + part.verts * 20;
                    GpuMesh gm;
                    gm.vertices = make_buffer(device,
                        static_cast<UINT>(verts.size() * sizeof(BasicVertex)),
                        D3D11_BIND_VERTEX_BUFFER, verts.data());
                    gm.indices = make_buffer(device,
                        static_cast<UINT>(part.indices * sizeof(std::uint16_t)),
                        D3D11_BIND_INDEX_BUFFER, idx);
                    gm.index_count = static_cast<UINT>(part.indices);
                    s.meshes.emplace(part.bin_offset, std::move(gm));
                }
            }
            parts.push_back(std::move(part));
        }
        s.sets.emplace(set_name, std::move(parts));
    }

    if (!device) {
        return;
    }

    const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    s.white_tex = upload_rgba8(device, 1, 1, white.data(), true);
    s.radial_tex = make_radial_texture(device);

    for (const auto& img : pack.images) {
        if (!img.name.starts_with("aim-viewmodel/") || img.texture.mips.empty()) continue;
        const auto rel = img.name.substr(std::string_view("aim-viewmodel/").size());
        const auto& mip = img.texture.mips.front();
        s.textures.emplace(rel, upload_rgba8(device, mip.width, mip.height, mip.bytes.data(), true));
    }

    const std::array<BasicVertex, 4> quad_verts{
        BasicVertex{{0, 0, 0}, {0, 0}},
        BasicVertex{{0, 0, 0}, {1, 0}},
        BasicVertex{{0, 0, 0}, {0, 1}},
        BasicVertex{{0, 0, 0}, {1, 1}},
    };
    const std::array<std::uint16_t, 6> quad_idx{0, 1, 2, 2, 1, 3};
    s.sprite_quad.vertices = make_buffer(device, sizeof(quad_verts), D3D11_BIND_VERTEX_BUFFER,
                                         quad_verts.data());
    s.sprite_quad.indices = make_buffer(device, sizeof(quad_idx), D3D11_BIND_INDEX_BUFFER,
                                        quad_idx.data());
    s.sprite_quad.index_count = 6;

    s.sweep_vb = make_buffer(device, sizeof(SweepVertex) * 48, D3D11_BIND_VERTEX_BUFFER,
                             nullptr, true);
    std::vector<std::uint16_t> sweep_indices;
    sweep_indices.reserve(23 * 6);
    for (std::uint16_t i = 0; i < 23; ++i) {
        sweep_indices.insert(sweep_indices.end(),
            {static_cast<std::uint16_t>(i * 2), static_cast<std::uint16_t>(i * 2 + 1),
             static_cast<std::uint16_t>(i * 2 + 2), static_cast<std::uint16_t>(i * 2 + 1),
             static_cast<std::uint16_t>(i * 2 + 3), static_cast<std::uint16_t>(i * 2 + 2)});
    }
    s.sweep_ib = make_buffer(device, static_cast<UINT>(sweep_indices.size() * sizeof(std::uint16_t)),
                             D3D11_BIND_INDEX_BUFFER, sweep_indices.data());

    s.constants = make_buffer(device, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, nullptr);

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&samp, &s.wrap_sampler), "Create NaruFx sampler");

    D3D11_RASTERIZER_DESC rast{};
    rast.FillMode = D3D11_FILL_SOLID;
    rast.CullMode = D3D11_CULL_NONE;
    rast.DepthClipEnable = TRUE;
    rast.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&rast, &s.raster), "Create NaruFx rasterizer");

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&ds, &s.depth_state), "Create NaruFx depth state");

    D3D11_BLEND_DESC add{};
    add.RenderTarget[0].BlendEnable = TRUE;
    add.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    add.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    add.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    add.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ZERO;
    add.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    add.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    add.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&add, &s.additive_blend), "Create NaruFx additive blend");

    D3D11_BLEND_DESC norm = add;
    norm.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    norm.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    norm.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    require(device->CreateBlendState(&norm, &s.normal_blend), "Create NaruFx normal blend");

    const auto vb_code = compile("vs_basic", "vs_5_0");
    const auto pb_code = compile("ps_basic", "ps_5_0");
    const auto vw_code = compile("vs_water", "vs_5_0");
    const auto pw_code = compile("ps_water", "ps_5_0");
    const auto vs_code = compile("vs_sweep", "vs_5_0");
    const auto ps_code = compile("ps_sweep", "ps_5_0");
    require(device->CreateVertexShader(vb_code->GetBufferPointer(), vb_code->GetBufferSize(),
                                       nullptr, &s.vs_basic), "Create NaruFx basic VS");
    require(device->CreatePixelShader(pb_code->GetBufferPointer(), pb_code->GetBufferSize(),
                                      nullptr, &s.ps_basic), "Create NaruFx basic PS");
    require(device->CreateVertexShader(vw_code->GetBufferPointer(), vw_code->GetBufferSize(),
                                       nullptr, &s.vs_water), "Create NaruFx water VS");
    require(device->CreatePixelShader(pw_code->GetBufferPointer(), pw_code->GetBufferSize(),
                                      nullptr, &s.ps_water), "Create NaruFx water PS");
    require(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(),
                                       nullptr, &s.vs_sweep), "Create NaruFx sweep VS");
    require(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(),
                                      nullptr, &s.ps_sweep), "Create NaruFx sweep PS");

    constexpr D3D11_INPUT_ELEMENT_DESC basic_elems[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(BasicVertex, p)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(BasicVertex, uv)},
    };
    require(device->CreateInputLayout(basic_elems, 2, vb_code->GetBufferPointer(),
                                      vb_code->GetBufferSize(), &s.layout_basic),
            "Create NaruFx basic layout");
    constexpr D3D11_INPUT_ELEMENT_DESC sweep_elems[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(SweepVertex, p)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SweepVertex, uv)},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, offsetof(SweepVertex, alpha)},
    };
    require(device->CreateInputLayout(sweep_elems, 3, vs_code->GetBufferPointer(),
                                      vs_code->GetBufferSize(), &s.layout_sweep),
            "Create NaruFx sweep layout");
}

NaruKamiFx::~NaruKamiFx() = default;

void NaruKamiFx::evaluate(const NaruKamiFrame& frame)
{
    impl_->update_state(frame, snapshot_);
}

void NaruKamiFx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                      const NaruKamiFrame& frame)
{
    auto& s = *impl_;
    s.update_state(frame, snapshot_);
    if (s.pending_draws.empty() && !snapshot_.sweep_active) {
        return;
    }

    const float out_srgb = is_srgb_target(target) ? 1.f : 0.f;
    context->RSSetState(s.raster.Get());
    context->OMSetDepthStencilState(s.depth_state.Get(), 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetSamplers(0, 1, s.wrap_sampler.GetAddressOf());

    context->IASetInputLayout(s.layout_basic.Get());
    for (const auto& draw_item : s.pending_draws) {
        const auto& part = *draw_item.part;
        Constants cb{};
        cb.world = draw_item.world;
        cb.projection = frame.projection;
        cb.tint = {part.color, draw_item.opacity};
        cb.uv_xform = {part.uv_repeat.x, part.uv_repeat.y, 0.f, draw_item.uv_offset_y};
        cb.mode = {part.is_mesh ? 0.f : 1.f, out_srgb, frame.seconds, draw_item.water_reveal};
        const float sx = glm::length(glm::vec3{draw_item.world[0]});
        const float sy = glm::length(glm::vec3{draw_item.world[1]});
        cb.sprite_size = {part.size.x * sx, part.size.y * sy, 0.f, 0.f};
        cb.water_low = {s.water_low, 0.f};
        cb.water_high = {s.water_high, 0.f};
        cb.water_edge = {s.water_edge, 0.f};
        context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);

        if (part.is_water) {
            context->OMSetBlendState(s.normal_blend.Get(), nullptr, UINT_MAX);
            context->VSSetShader(s.vs_water.Get(), nullptr, 0);
            context->PSSetShader(s.ps_water.Get(), nullptr, 0);
            std::array<ID3D11ShaderResourceView*, 2> views{
                s.tex_for("naru-fx-noise-highcontrast-tex.png", false),
                s.tex_for("naru-fx-caustics-tex.png", false),
            };
            context->PSSetShaderResources(0, 2, views.data());
        } else {
            context->OMSetBlendState(s.additive_blend.Get(), nullptr, UINT_MAX);
            context->VSSetShader(s.vs_basic.Get(), nullptr, 0);
            context->PSSetShader(s.ps_basic.Get(), nullptr, 0);
            ID3D11ShaderResourceView* view = s.tex_for(part.texture, !part.is_mesh);
            context->PSSetShaderResources(0, 1, &view);
        }

        const auto& gm = part.is_mesh ? s.meshes.at(part.bin_offset) : s.sprite_quad;
        const UINT stride = sizeof(BasicVertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, gm.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(gm.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->DrawIndexed(gm.index_count, 0, 0);
    }

    if (snapshot_.sweep_active) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context->Map(s.sweep_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            auto* out = static_cast<SweepVertex*>(mapped.pData);
            const std::size_t n = std::min<std::size_t>(s.trail.size(), 24);
            for (std::size_t i = 0; i < n; ++i) {
                const auto& e = s.trail[i];
                const float alpha = std::max(0.f, 1.f - (frame.seconds - e.t) / 0.14f);
                const float u = static_cast<float>(i) / 23.f;
                out[i * 2 + 0] = {e.base, {u, 0.f}, alpha};
                out[i * 2 + 1] = {e.tip, {u, 1.f}, alpha};
            }
            context->Unmap(s.sweep_vb.Get(), 0);

            Constants cb{};
            cb.projection = frame.projection;
            cb.tint = {s.sweep_tint, 1.f};
            cb.mode = {0.f, out_srgb, 0.f, 0.f};
            context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);

            context->OMSetBlendState(s.additive_blend.Get(), nullptr, UINT_MAX);
            context->IASetInputLayout(s.layout_sweep.Get());
            context->VSSetShader(s.vs_sweep.Get(), nullptr, 0);
            context->PSSetShader(s.ps_sweep.Get(), nullptr, 0);
            ID3D11ShaderResourceView* noise = s.tex_for("naru-fx-noise-highcontrast-tex.png", false);
            context->PSSetShaderResources(0, 1, &noise);
            const UINT stride = sizeof(SweepVertex);
            const UINT offset = 0;
            context->IASetVertexBuffers(0, 1, s.sweep_vb.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(s.sweep_ib.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexed(static_cast<UINT>((n - 1) * 6), 0, 0);
        }
    }
    std::array<ID3D11ShaderResourceView*, 2> none{};
    context->PSSetShaderResources(0, 2, none.data());
}

}
