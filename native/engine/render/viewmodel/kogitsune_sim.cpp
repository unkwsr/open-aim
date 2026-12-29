#include "av/render/material_texture.hpp"
#include "kogitsune_sim.hpp"

#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;
using nlohmann::json;

constexpr float kDt = 1.f / 60.f;
constexpr float kWarmup = 2.f;
constexpr int kMaxSteps = 900;

constexpr char kKogitsuneShader[] = R"HLSL(
cbuffer KogitsuneCB : register(b0) {
    float4x4 world;
    float4x4 projection;
    float4 uHas;        // shape, shape2, mask, noise
    float4 uHas2;       // distort, lut, shapeA, add
    float4 uParams0;    // lutRow, soft, edge, alphaI
    float4 uParams1;    // maskPow, gradPow, distortI, colorPow
    float4 uParams2;    // time, dissInv, maskBurn, tint
    float4 uOffsets;    // offset.xy, offset2.xy
    float4 uTilePan;    // tile.xy, shape2Pan.xy
    float4 uDistNoise;  // distortPan.xy, noisePan.xy
    float4 uColor;      // particle rgb, alpha
    float4 uDyn;        // dissolve, U offset, V offset, glow
    float4 uSub;        // cols, rows, frame, on
    float4 uFresRamp;   // fresnel.xy, ramp.xy
    float4 uSprite;     // size.xy, rot, align
    float4 uSprite2;    // vel.xyz, camOff
    float4 uExtra;      // side, isSprite, out_srgb, 0
};

Texture2D uShape : register(t0);
Texture2D uShape2 : register(t1);
Texture2D uMask : register(t2);
Texture2D uNoise : register(t3);
Texture2D uDistort : register(t4);
Texture2D uLut : register(t5);

SamplerState sShape : register(s0);
SamplerState sShape2 : register(s1);
SamplerState sMask : register(s2);
SamplerState sNoise : register(s3);
SamplerState sDistort : register(s4);
SamplerState sLut : register(s5);

struct Vertex {
    float3 p : POSITION;
    float3 n : NORMAL;
    float2 uv : TEXCOORD0;
};

struct Pixel {
    float4 clip : SV_Position;
    float2 uv : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 view_dir : TEXCOORD2;
    float fade : TEXCOORD3;
};

float3 srgb_from_linear(float3 c) {
    c = saturate(c);
    return lerp(12.92 * c, 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055, step(0.0031308, c));
}

Pixel vs_main(Vertex v) {
    Pixel o;
    if (uExtra.y > 0.5) {
        o.uv = float2(v.uv.x, 1.0 - v.uv.y);
        o.normal = float3(0.0, 0.0, 1.0);
        o.view_dir = float3(0.0, 0.0, 1.0);
        float4 mv = mul(world, float4(0.0, 0.0, 0.0, 1.0));
        float side = uExtra.x;
        if (side == 0.0) {
            o.fade = 1.0;
        } else {
            float3 sx = mul(world, float4(side, 0.0, 0.0, 0.0)).xyz;
            float sl = length(sx);
            float ml = length(mv.xyz);
            o.fade = (sl > 1e-6 && ml > 1e-6)
                ? smoothstep(-0.1, 0.35, dot(sx / sl, -mv.xyz / ml))
                : 1.0;
        }
        float k = length(float3(world[0][0], world[1][0], world[2][0]));
        float2 q = v.p.xy * uSprite.xy * k;
        if (uSprite.w > 0.5) {
            float3 ax = mul(world, float4(uSprite2.xyz, 0.0)).xyz;
            float2 a = length(ax.xy) > 1e-6 ? normalize(ax.xy) : float2(0.0, 1.0);
            mv.xy += float2(a.y, -a.x) * q.x + a * q.y;
        } else {
            float c = cos(uSprite.z), s = sin(uSprite.z);
            mv.xy += float2(c * q.x - s * q.y, s * q.x + c * q.y);
        }
        float ml = length(mv.xyz);
        if (ml > 1e-6) {
            mv.xyz -= (mv.xyz / ml) * uSprite2.w * k;
        }
        o.clip = mul(projection, mv);
    } else {
        o.uv = v.uv;
        o.fade = 1.0;
        float4 mv = mul(world, float4(v.p, 1.0));
        o.normal = mul((float3x3)world, v.n);
        o.view_dir = -mv.xyz;
        o.clip = mul(projection, mv);
    }
    return o;
}

float win(float2 p) {
    return smoothstep(0.0, 0.25, p.x) * smoothstep(0.0, 0.25, 1.0 - p.x) *
           smoothstep(0.0, 0.25, p.y) * smoothstep(0.0, 0.25, 1.0 - p.y);
}

float4 ps_main(Pixel i) : SV_Target {
    float2 uv = i.uv;
    if (uSub.w > 0.5) {
        uv = (float2(fmod(uSub.z, uSub.x), floor(uSub.z / uSub.x)) + uv) / uSub.xy;
    }
    if (uHas2.x > 0.5) {
        uv += (uDistort.Sample(sDistort, i.uv + uDistNoise.xy * uParams2.x).r - 0.5) * uParams1.z;
    }
    float rim = win(i.uv);
    if (uFresRamp.x > 0.0) {
        float nl = length(i.normal);
        float vl = length(i.view_dir);
        if (nl > 1e-6 && vl > 1e-6) {
            float fres = max(1.0 - abs(dot(i.normal / nl, i.view_dir / vl)), 1e-5);
            rim = clamp(pow(fres, uFresRamp.x) * max(uFresRamp.y, 1.0), 0.0, 1.0);
        } else {
            rim = 0.0;
        }
    }
    float4 st = uShape.Sample(sShape, uv * uTilePan.xy + uOffsets.xy + uDyn.yz);
    float shape = uHas.x > 0.5 ? lerp(st.r, st.a, uHas2.z) : rim;
    float glow = uHas.y > 0.5 ? uShape2.Sample(sShape2, uv + uOffsets.zw + uTilePan.zw * uParams2.x).r : 1.0;
    if (uHas.z > 0.5) {
        shape *= uMask.Sample(sMask, uv).r;
    }
    shape = shape > 0.0 ? pow(min(shape, 1.0), max(uParams1.x, 0.05)) : 0.0;
    float a = shape;
    float edge = 0.0;
    if (uHas.w > 0.5) {
        float w = max(uParams0.y * 0.2, 0.02);
        float x;
        if (uParams2.y > 0.5) {
            float n = uNoise.Sample(sNoise, uv * float2(2.2, 0.45) + uDistNoise.zw * uParams2.x).r;
            float h = 1.0 - clamp(uv.y, 0.0, 1.0);
            x = 0.85 * n + 0.75 - 2.1 * h - 1.6 * uDyn.x;
            w = 0.15;
        } else if (uParams2.z > 0.5) {
            x = shape * uDyn.x - 0.75 * uNoise.Sample(sNoise, uv * 1.5 + uDistNoise.zw * uParams2.x).r;
            a = 1.0;
            w = 0.08;
        } else {
            x = uDyn.x - uNoise.Sample(sNoise, uv).r;
        }
        a *= smoothstep(-w, w, x);
        edge = (1.0 - smoothstep(0.0, uParams2.y > 0.5 ? 0.12 : w * max(uParams0.z, 0.1) * 2.0, abs(x))) * step(0.0, x);
    } else {
        a *= clamp(uDyn.x, 0.0, 1.0);
    }
    a *= i.fade;

    bool smoky = (uParams2.y > 0.5) || (uParams2.z > 0.5);
    float sg = max(shape * glow, 0.0);
    float sg_pow = sg > 0.0 ? pow(sg, max(uParams1.y, 0.05)) : 0.0;
    float g = lerp(uFresRamp.z, uFresRamp.w,
        smoky ? clamp(0.5 * edge + (uParams2.y > 0.5 ? 0.3 * (1.0 - uv.y) : 0.15), 0.0, 1.0)
              : clamp(sg_pow + 0.35 * edge, 0.0, 1.0));
    float3 hue = uHas2.y > 0.5 ? uLut.Sample(sLut, float2(g, (uParams0.x + 0.5) / 4.0)).rgb : float3(1.0, 1.0, 1.0);
    float3 rgb = hue * lerp(float3(1.0, 1.0, 1.0), uColor.rgb, uParams2.w) * uDyn.w * uParams1.w;
    float peak = max(rgb.r, max(rgb.g, rgb.b));
    if (peak > 1.0) {
        rgb *= min(1.0 + 0.3 * log2(peak), 1.8) / peak;
    }
    rgb = min(rgb, float3(1.0, 1.0, 1.0));
    float opacity = uHas2.w > 0.5 ? 0.0 : clamp(a * uColor.a * (smoky ? 0.85 : uParams0.w), 0.0, smoky ? 0.85 : 1.0);
    float3 out_rgb = rgb * (uHas2.w > 0.5 ? clamp(a, 0.0, 1.0) : opacity);
    if (uExtra.z < 0.5) {
        out_rgb = srgb_from_linear(out_rgb);
    }
    return float4(out_rgb, opacity);
}
)HLSL";

struct Constants {
    glm::mat4 world{1};
    glm::mat4 projection{1};
    glm::vec4 uHas{0};
    glm::vec4 uHas2{0};
    glm::vec4 uParams0{0};
    glm::vec4 uParams1{0};
    glm::vec4 uParams2{0};
    glm::vec4 uOffsets{0};
    glm::vec4 uTilePan{0};
    glm::vec4 uDistNoise{0};
    glm::vec4 uColor{1};
    glm::vec4 uDyn{1, 0, 0, 1};
    glm::vec4 uSub{1, 1, 0, 0};
    glm::vec4 uFresRamp{0, 0, 0.45f, 0.98f};
    glm::vec4 uSprite{1, 1, 0, 0};
    glm::vec4 uSprite2{0};
    glm::vec4 uExtra{0};
};

struct Vertex {
    glm::vec3 p;
    glm::vec3 n;
    glm::vec2 uv;
};

struct GpuMesh {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    UINT index_count{};
};

struct TexEntry {
    ComPtr<ID3D11ShaderResourceView> srv;
    bool clamp_u{};
    bool clamp_v{};
    bool has_alpha{};
};

struct Dist {
    enum class Kind { none, constant, range, curve } kind{Kind::none};
    std::array<float, 3> c{};
    std::array<float, 3> hi{};
    int dims{};
    std::vector<std::array<float, 3>> k;
    std::vector<std::array<float, 3>> kHi;

    static Dist parse(const json& obj, const char* key)
    {
        Dist d;
        if (!obj.is_object() || !obj.contains(key) || obj[key].is_null()) return d;
        const auto& v = obj[key];
        if (!v.is_object()) return d;
        if (v.contains("c") && v["c"].is_array()) {
            d.kind = Kind::constant;
            d.dims = static_cast<int>(std::min<std::size_t>(v["c"].size(), 3));
            for (int i = 0; i < d.dims; ++i) d.c[static_cast<std::size_t>(i)] = v["c"][static_cast<std::size_t>(i)].get<float>();
        } else if (v.contains("r") && v["r"].is_array() && v["r"].size() >= 2) {
            d.kind = Kind::range;
            const auto& lo = v["r"][0];
            const auto& hi = v["r"][1];
            d.dims = static_cast<int>(std::min<std::size_t>(lo.size(), 3));
            for (int i = 0; i < d.dims; ++i) {
                d.c[static_cast<std::size_t>(i)] = lo[static_cast<std::size_t>(i)].get<float>();
                d.hi[static_cast<std::size_t>(i)] = hi[static_cast<std::size_t>(i)].get<float>();
            }
        } else if (v.contains("k") && v["k"].is_array() && !v["k"].empty()) {
            d.kind = Kind::curve;
            d.dims = static_cast<int>(std::min<std::size_t>(v["k"][0].size(), 3));
            for (const auto& row : v["k"]) {
                std::array<float, 3> item{};
                for (int i = 0; i < d.dims; ++i) item[static_cast<std::size_t>(i)] = row[static_cast<std::size_t>(i)].get<float>();
                d.k.push_back(item);
            }
            if (v.contains("kHi") && v["kHi"].is_array() && v["kHi"].size() == v["k"].size()) {
                for (const auto& row : v["kHi"]) {
                    std::array<float, 3> item{};
                    for (int i = 0; i < d.dims; ++i) item[static_cast<std::size_t>(i)] = row[static_cast<std::size_t>(i)].get<float>();
                    d.kHi.push_back(item);
                }
            }
        }
        return d;
    }

    std::array<float, 3> eval(float t, const std::array<float, 3>& r, const std::array<float, 3>& def) const
    {
        if (kind == Kind::none) return def;
        if (kind == Kind::constant) {
            return dims == 1 ? std::array<float, 3>{c[0], c[0], c[0]} :
                   dims == 2 ? std::array<float, 3>{c[0], c[1], c[0]} : c;
        }
        std::array<float, 3> out{};
        if (kind == Kind::range) {
            for (int i = 0; i < dims; ++i) {
                const auto idx = static_cast<std::size_t>(i);
                out[idx] = c[idx] + (hi[idx] - c[idx]) * r[idx % 3];
            }
        } else if (kind == Kind::curve) {
            const int n = static_cast<int>(k.size()) - 1;
            if (n <= 0) {
                out = k[0];
            } else {
                const float x = std::clamp(t * static_cast<float>(n), 0.f, static_cast<float>(n));
                const int i = std::min(n - 1, static_cast<int>(std::floor(x)));
                const float f = x - static_cast<float>(i);
                for (int c_i = 0; c_i < dims; ++c_i) {
                    const auto idx = static_cast<std::size_t>(c_i);
                    const float a = k[static_cast<std::size_t>(i)][idx];
                    const float b = k[static_cast<std::size_t>(i + 1)][idx];
                    float val = a + (b - a) * f;
                    if (!kHi.empty()) {
                        const float ha = kHi[static_cast<std::size_t>(i)][idx];
                        const float hb = kHi[static_cast<std::size_t>(i + 1)][idx];
                        val += (ha + (hb - ha) * f - val) * r[idx % 3];
                    }
                    out[idx] = val;
                }
            }
        }
        if (dims == 1) return {out[0], out[0], out[0]};
        if (dims == 2) return {out[0], out[1], out[0]};
        return out;
    }

    float scalar(float t, const std::array<float, 3>& r, float def) const
    {
        if (kind == Kind::none) return def;
        return eval(t, r, {def, def, def})[0];
    }

    glm::vec3 vec3(float t, const std::array<float, 3>& r, glm::vec3 def) const
    {
        if (kind == Kind::none) return def;
        const auto v = eval(t, r, {def.x, def.y, def.z});
        return {v[0], v[1], v[2]};
    }
};

struct Burst {
    int count{};
    int low{-1};
    float at{};
};

struct Particle {
    float age{};
    float life{};
    glm::vec3 x{0};
    glm::vec3 v{0};
    glm::vec3 acc{0};
    glm::vec3 size{1};
    glm::vec3 color{1};
    float alpha{1.f};
    std::array<float, 3> r{};
    std::array<float, 3> r2{};
    glm::vec3 mesh_rot{0};
    glm::vec3 mesh_spin{0};
    float rot{};
    float spin{};
    bool has_orbit{};
    glm::vec3 orbit_off{0};
    glm::vec3 orbit_rot{0};
    glm::vec3 orbit_rate{0};
    bool has_pull{};
    glm::vec3 pull_pos{0};
    float pull_range{};
    float pull_strength{};
    int frame{};
};

struct EmitterMat {
    bool is_add{};
    std::string shape, shape2, mask, noise, distort, lut;
    float lut_row{};
    std::array<int, 4> dyn{-1, -1, -1, -1};
    float soft{0.2f}, edge{1.f}, alpha{1.f}, mask_power{1.f}, grad_power{1.f}, distortion{0.f}, color_power{1.f};
    glm::vec2 offset{0}, offset2{0}, tile{1, 1}, shape2_pan{0}, distort_pan{0}, noise_pan{0};
    glm::vec2 fresnel{0}, ramp{0.45f, 0.98f};
    bool dissolve_inv{}, mask_burn{};
    float tint{1.f};
};

struct Emitter {
    int group_id{};
    int part_index{};
    int render_order{};
    bool hidden{};
    bool character_owner{};
    std::string attach{"Root"};
    glm::mat4 pivot_local{1};
    bool has_shrink{};
    float shrink_k{1.f};
    glm::vec3 shrink_pos{0};
    bool is_sprite{};
    GpuMesh mesh;
    EmitterMat mat;

    // sim params
    float delay{}, dur{1.f};
    int loops{1};
    float rate{};
    bool align_velocity{};
    glm::vec3 origin{0};
    std::vector<Burst> bursts;
    glm::vec3 rpy{0};
    bool has_sub{}, sub_random{};
    glm::vec2 sub{1, 1};
    float camera_offset{};
    float drag{};
    bool has_from{};
    int from_index{-1};
    float from_inherit{};
    bool has_orbit{};
    Dist orbit_off, orbit_rot, orbit_rate;
    bool has_attractor{}, attractor_by_dist{};
    Dist attr_pos, attr_range, attr_strength;
    bool has_variant{};
    glm::vec3 variant{1};
    bool facing{};
    int max_particles{32};
    bool immortal{};

    Dist d_life, d_loc, d_vel, d_accel, d_size, d_size_life, d_size_scale;
    Dist d_color, d_color_over, d_color_life, d_alpha, d_alpha_over, d_alpha_life;
    Dist d_mesh_rot, d_mesh_rot_rate, d_rot, d_rot_rate, d_sub_index;
    std::vector<Dist> dyn_curves;

    // runtime state
    std::uint32_t seed{};
    std::uint32_t rng_state{};
    float acc{};
    std::size_t old_count{};
    std::vector<Particle> particles;

    float rand01()
    {
        rng_state += 0x6D2B79F5u;
        std::uint32_t t = (rng_state ^ (rng_state >> 15)) * (1u | rng_state);
        t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
        return static_cast<float>(t ^ (t >> 14)) / 4294967296.f;
    }

    std::array<float, 3> rand3() { return {rand01(), rand01(), rand01()}; }

    void reset(bool keep)
    {
        if (keep) {
            old_count = particles.size();
        } else {
            particles.clear();
            old_count = 0;
        }
        acc = 0.f;
        rng_state = seed;
    }
};

struct SimGroup {
    float sim_time{};
    float last_at{-1.f};
    std::vector<Emitter> emitters;
};

struct SetRuntime {
    std::vector<SimGroup> groups;
    std::unordered_map<int, std::size_t> group_map;
};

glm::quat rotator_quat(float roll, float pitch, float yaw)
{
    const float r = glm::radians(roll), p = glm::radians(pitch), y = glm::radians(yaw);
    const float sr = std::sin(r), cr = std::cos(r);
    const float sp = std::sin(p), cp = std::cos(p);
    const float sy = std::sin(y), cy = std::cos(y);
    const float m11 = cp * cy, m21 = cp * sy, m31 = sp;
    const float m12 = sr * sp * cy - cr * sy, m22 = sr * sp * sy + cr * cy, m32 = -sr * cp;
    const float m13 = -(cr * sp * cy + sr * sy), m23 = cy * sr - cr * sp * sy, m33 = cr * cp;
    const float tr = m11 + m22 + m33;
    float x, yq, z, w;
    if (tr > 0.f) {
        const float s = 0.5f / std::sqrt(tr + 1.f);
        x = (m32 - m23) * s; yq = (m13 - m31) * s; z = (m21 - m12) * s; w = 0.25f / s;
    } else if (m11 > m22 && m11 > m33) {
        const float s = 2.f * std::sqrt(1.f + m11 - m22 - m33);
        x = 0.25f * s; yq = (m12 + m21) / s; z = (m13 + m31) / s; w = (m32 - m23) / s;
    } else if (m22 > m33) {
        const float s = 2.f * std::sqrt(1.f + m22 - m11 - m33);
        x = (m12 + m21) / s; yq = 0.25f * s; z = (m23 + m32) / s; w = (m13 - m31) / s;
    } else {
        const float s = 2.f * std::sqrt(1.f + m33 - m11 - m22);
        x = (m13 + m31) / s; yq = (m23 + m32) / s; z = 0.25f * s; w = (m21 - m12) / s;
    }
    return glm::quat{w, -x, yq, -z};
}

glm::vec3 turn_xyz(glm::vec3 v, glm::vec3 a)
{
    constexpr float two_pi = 2.f * std::numbers::pi_v<float>;
    float x = v.x, y = v.y, z = v.z;
    float c = std::cos(a.x * two_pi), s = std::sin(a.x * two_pi);
    { const float ny = y * c - z * s, nz = y * s + z * c; y = ny; z = nz; }
    c = std::cos(a.y * two_pi); s = std::sin(a.y * two_pi);
    { const float nx = x * c + z * s, nz = -x * s + z * c; x = nx; z = nz; }
    c = std::cos(a.z * two_pi); s = std::sin(a.z * two_pi);
    { const float nx = x * c - y * s, ny = x * s + y * c; x = nx; y = ny; }
    return {x, y, z};
}

void spawn_particle(Emitter& e, SimGroup& grp, float tau, bool loop)
{
    if (static_cast<int>(e.particles.size()) >= e.max_particles) {
        if (e.old_count == 0) return;
        e.particles.erase(e.particles.begin());
        --e.old_count;
    }
    const auto r = e.rand3();
    const float et = std::clamp(tau / std::max(e.dur, 1e-6f), 0.f, 1.f);
    Particle p;
    p.age = 0.f;
    if (e.immortal) {
        p.life = loop ? std::numeric_limits<float>::infinity()
                      : std::max(kDt, static_cast<float>(std::max(e.loops, 1)) * e.dur - tau);
    } else {
        const float lv = e.d_life.scalar(et, r, 0.f);
        p.life = lv != 0.f ? lv : e.dur;
    }
    p.x = e.d_loc.vec3(et, r, glm::vec3{0}) + e.origin;
    p.v = e.d_vel.vec3(et, r, glm::vec3{0});
    if (e.has_from) {
        const Emitter* src = nullptr;
        for (const auto& candidate : grp.emitters) {
            if (candidate.part_index == e.from_index) {
                src = &candidate;
                break;
            }
        }
        if (!src || src->particles.empty()) return;
        const std::size_t pick = static_cast<std::size_t>(
            std::min<std::size_t>(src->particles.size() - 1,
                static_cast<std::size_t>(std::floor(e.rand01() * static_cast<float>(src->particles.size())))));
        const auto& q = src->particles[pick];
        p.x += q.x;
        p.v += q.v * e.from_inherit;
    }
    p.acc = e.d_accel.vec3(et, r, glm::vec3{0});
    p.size = e.d_size.vec3(et, r, glm::vec3{1});
    p.color = e.d_color.vec3(et, r, glm::vec3{1});
    p.alpha = e.d_alpha.scalar(et, r, 1.f);
    p.r = e.rand3();
    p.r2 = e.rand3();
    p.mesh_rot = e.d_mesh_rot.vec3(et, r, glm::vec3{0});
    p.mesh_spin = e.d_mesh_rot_rate.vec3(et, r, glm::vec3{0});
    p.rot = e.d_rot.scalar(et, r, 0.f);
    p.spin = e.d_rot_rate.scalar(et, r, 0.f);
    if (e.has_orbit) {
        p.has_orbit = true;
        p.orbit_off = e.orbit_off.vec3(et, r, glm::vec3{0});
        p.orbit_rot = e.orbit_rot.vec3(et, r, glm::vec3{0});
        p.orbit_rate = e.orbit_rate.vec3(et, r, glm::vec3{0});
    }
    if (e.has_attractor) {
        p.has_pull = true;
        const auto ar = e.rand3();
        p.pull_pos = e.attr_pos.vec3(et, ar, glm::vec3{0});
        p.pull_range = e.attr_range.scalar(et, ar, 0.f);
        p.pull_strength = e.attr_strength.scalar(et, ar, 0.f);
    }
    p.frame = e.has_sub
        ? (e.sub_random ? static_cast<int>(std::floor(e.rand01() * e.sub.x * e.sub.y)) : -1)
        : 0;
    e.particles.push_back(p);
}

void step_emitter(Emitter& e, SimGroup& grp, float time, float dt, bool loop)
{
    const float t0 = time - e.delay;
    const float t1 = t0 + dt;
    if (e.immortal && loop) {
        if (e.particles.empty()) {
            for (const auto& b : e.bursts) {
                for (int i = 0; i < b.count; ++i) spawn_particle(e, grp, 0.f, loop);
            }
        }
    } else if (t1 >= 0.f) {
        const bool forever = (e.loops == 0) || (loop && !e.immortal);
        const float end = forever ? std::numeric_limits<float>::infinity()
                                  : static_cast<float>(e.loops) * e.dur;
        const float lo = t0 <= 0.f ? -1e-9f : t0;
        const int c_lo = std::max(0, static_cast<int>(std::floor(lo / e.dur)));
        const int c_hi = static_cast<int>(std::floor(t1 / e.dur));
        for (int c = c_lo; c <= c_hi; ++c) {
            for (const auto& b : e.bursts) {
                const float T = static_cast<float>(c) * e.dur + b.at * e.dur;
                if (T > lo && T <= t1 && T < end) {
                    const int n = b.low >= 0
                        ? b.low + static_cast<int>(std::floor(e.rand01() * static_cast<float>(b.count - b.low + 1)))
                        : b.count;
                    for (int i = 0; i < n; ++i) {
                        spawn_particle(e, grp, T - static_cast<float>(c) * e.dur, loop);
                    }
                }
            }
        }
        if (e.rate > 0.f) {
            e.acc += e.rate * std::max(0.f, std::min(t1, end) - std::max(t0, 0.f));
            for (; e.acc >= 1.f; e.acc -= 1.f) {
                spawn_particle(e, grp, std::fmod(t1, e.dur), loop);
            }
        }
    }
    for (int i = static_cast<int>(e.particles.size()) - 1; i >= 0; --i) {
        auto& p = e.particles[static_cast<std::size_t>(i)];
        p.age += dt;
        if (p.age >= p.life) {
            e.particles.erase(e.particles.begin() + i);
            if (static_cast<std::size_t>(i) < e.old_count) --e.old_count;
            continue;
        }
        if (p.has_pull) {
            const glm::vec3 d = p.pull_pos - p.x;
            const float l = glm::length(d);
            const float safe_l = l > 1e-6f ? l : 1.f;
            const float k = p.pull_range > 0.f
                ? (safe_l > p.pull_range ? 0.f : (e.attractor_by_dist ? p.pull_strength * (1.f - safe_l / p.pull_range) : p.pull_strength))
                : p.pull_strength;
            p.v += (d / safe_l) * (k * dt);
        }
        const float drag = std::max(0.f, 1.f - e.drag * dt);
        p.v = (p.v + p.acc * dt) * drag;
        p.x += p.v * dt;
    }
}

void advance_group(SimGroup& g, float t, bool loop)
{
    if (g.last_at == t) return;
    g.last_at = t;
    if (t < g.sim_time - 1e-6f || (loop && t - g.sim_time > kWarmup * 2.f)) {
        g.sim_time = loop ? std::max(0.f, t - kWarmup) : 0.f;
        for (auto& e : g.emitters) e.reset(!loop);
    }
    for (int n = 0; g.sim_time < t - 1e-9f && n < kMaxSteps; ++n) {
        const float dt = std::min(kDt, t - g.sim_time);
        for (auto& e : g.emitters) step_emitter(e, g, g.sim_time, dt, loop);
        g.sim_time += dt;
    }
}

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
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &out), "Create KogitsuneSim buffer");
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
    require(device->CreateTexture2D(&desc, &init, &tex), "Create KogitsuneSim texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    require(device->CreateShaderResourceView(tex.Get(), nullptr, &srv), "View KogitsuneSim texture");
    return srv;
}

ComPtr<ID3D11ShaderResourceView> make_radial_texture(ID3D11Device* device)
{
    constexpr unsigned size = 64;
    std::array<std::uint8_t, size * size * 4> pixels{};
    for (unsigned y = 0; y < size; ++y) {
        for (unsigned x = 0; x < size; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - 32.f;
            const float dy = (static_cast<float>(y) + 0.5f) - 32.f;
            const float r = std::clamp(std::hypot(dx, dy) / 32.f, 0.f, 1.f);
            const float a = r <= 0.35f
                ? 1.f - 0.55f * (r / 0.35f)
                : 0.45f * (1.f - (r - 0.35f) / 0.65f);
            const std::size_t idx = (std::size_t{y} * size + x) * 4;
            pixels[idx + 0] = pixels[idx + 1] = pixels[idx + 2] = 255;
            pixels[idx + 3] = static_cast<std::uint8_t>(std::lround(std::clamp(a, 0.f, 1.f) * 255.f));
        }
    }
    return upload_rgba8(device, size, size, pixels.data(), false);
}

GpuMesh load_bin_mesh(ID3D11Device* device, std::span<const std::byte> bin,
                      std::size_t offset, std::size_t vert_count, std::size_t index_count)
{
    const std::size_t required = offset + vert_count * 20 + index_count * 2;
    if (vert_count == 0 || index_count == 0 || required > bin.size()) {
        throw std::runtime_error("Invalid kogitsune-sim mesh range");
    }
    const auto* base = bin.data() + offset;
    std::vector<Vertex> verts(vert_count);
    for (std::size_t i = 0; i < vert_count; ++i) {
        std::memcpy(&verts[i].p, base + i * 12, sizeof(glm::vec3));
        std::memcpy(&verts[i].uv, base + vert_count * 12 + i * 8, sizeof(glm::vec2));
        verts[i].n = {0.f, 0.f, 0.f};
    }
    std::vector<std::uint16_t> idx(index_count);
    std::memcpy(idx.data(), base + vert_count * 20, index_count * sizeof(std::uint16_t));
    for (std::size_t t = 0; t + 2 < index_count; t += 3) {
        const auto i0 = idx[t], i1 = idx[t + 1], i2 = idx[t + 2];
        if (i0 < vert_count && i1 < vert_count && i2 < vert_count) {
            const glm::vec3 n = glm::cross(verts[i1].p - verts[i0].p, verts[i2].p - verts[i0].p);
            verts[i0].n += n;
            verts[i1].n += n;
            verts[i2].n += n;
        }
    }
    for (auto& v : verts) {
        const float l = glm::length(v.n);
        v.n = l > 1e-6f ? v.n / l : glm::vec3{0.f, 1.f, 0.f};
    }
    GpuMesh m;
    m.vb = make_buffer(device, static_cast<UINT>(verts.size() * sizeof(Vertex)),
                       D3D11_BIND_VERTEX_BUFFER, verts.data());
    m.ib = make_buffer(device, static_cast<UINT>(idx.size() * sizeof(std::uint16_t)),
                       D3D11_BIND_INDEX_BUFFER, idx.data());
    m.index_count = static_cast<UINT>(idx.size());
    return m;
}

const assets::PackedBlob* find_blob(const assets::Pack& pack, std::string_view name)
{
    const auto it = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
    return it == pack.blobs.end() ? nullptr : &*it;
}

int find_bone_idx(std::span<const std::string> names, std::string_view target)
{
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (names[i] == target) return static_cast<int>(i);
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

glm::vec3 vec3_from(const json& arr, glm::vec3 def = {0, 0, 0})
{
    if (!arr.is_array() || arr.size() < 3) return def;
    return {arr[0].get<float>(), arr[1].get<float>(), arr[2].get<float>()};
}

glm::vec2 vec2_from(const json& arr, glm::vec2 def = {0, 0})
{
    if (!arr.is_array() || arr.size() < 2) return def;
    return {arr[0].get<float>(), arr[1].get<float>()};
}

} // namespace

struct KogitsuneSim::Impl {
    std::unordered_map<std::string, SetRuntime> sets;
    std::unordered_map<std::string, TexEntry> textures;
    TexEntry white_tex;
    TexEntry radial_tex;
    GpuMesh quad;
    ComPtr<ID3D11Buffer> constants;
    std::array<ComPtr<ID3D11SamplerState>, 4> samplers; // [clampU][clampV]
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11BlendState> premul_blend;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;

    std::string active_set;
    float active_at{-1e9f};
    float last_equip{-1.f}, last_reload{-1.f}, last_inspect{-1.f}, last_fire{-1.f};
    int last_combo{-1};

    const TexEntry& tex_for(const std::string& name, bool is_sprite_shape = false) const
    {
        if (name.empty()) return is_sprite_shape ? radial_tex : white_tex;
        const auto it = textures.find(name);
        return it != textures.end() ? it->second : (is_sprite_shape ? radial_tex : white_tex);
    }

    ID3D11SamplerState* sampler_for(const TexEntry& t) const
    {
        return samplers[(t.clamp_u ? 2u : 0u) | (t.clamp_v ? 1u : 0u)].Get();
    }
};

KogitsuneSim::KogitsuneSim(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
KogitsuneSim::~KogitsuneSim() = default;

std::unique_ptr<KogitsuneSim> KogitsuneSim::create(ID3D11Device* device, const assets::Pack& pack,
                                                   const json& manifest)
{
    if (!device || !manifest.contains("primeKunai") || !manifest["primeKunai"].is_object()) {
        return nullptr;
    }
    const auto fx_stem = manifest["primeKunai"].value("fx", std::string{});
    if (fx_stem.empty()) return nullptr;
    const auto* jblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".json");
    const auto* bblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".bin");
    if (!jblob || !bblob) return nullptr;

    const auto doc = json::parse(jblob->bytes.begin(), jblob->bytes.end());
    if (!doc.contains("sets") || !doc["sets"].is_object()) return nullptr;

    bool has_sim = false;
    for (const auto& [sname, parts] : doc["sets"].items()) {
        for (const auto& p : parts) {
            if (p.contains("sim")) { has_sim = true; break; }
        }
        if (has_sim) break;
    }
    if (!has_sim) return nullptr;

    auto impl = std::make_unique<Impl>();
    const auto& tex_info = doc.value("textures", json::object());

    for (const auto& img : pack.images) {
        if (!img.name.starts_with("aim-viewmodel/") || img.texture.mips.empty()) continue;
        const auto rel = img.name.substr(std::string_view("aim-viewmodel/").size());
        bool clamp_u = false, clamp_v = false, srgb = true;
        if (tex_info.contains(rel) && tex_info[rel].is_array() && tex_info[rel].size() >= 3) {
            clamp_u = tex_info[rel][0].get<bool>();
            clamp_v = tex_info[rel][1].get<bool>();
            srgb = tex_info[rel][2].get<bool>();
        }
        // Preserve the original alpha-range heuristic, not compressed block bytes.
        const auto& mip = av::render::legacy_rgba_material_base(pack, img, srgb);
        std::uint8_t lo = 255, hi = 0;
        for (std::size_t i = 3; i < mip.bytes.size(); i += 4) {
            lo = std::min(lo, mip.bytes[i]);
            hi = std::max(hi, mip.bytes[i]);
        }
        TexEntry te;
        te.srv = av::render::create_fx_material_base_view(device, pack, img, srgb);
        te.clamp_u = clamp_u;
        te.clamp_v = clamp_v;
        te.has_alpha = (hi - lo) > 64;
        impl->textures.emplace(rel, std::move(te));
    }

    const std::array<std::uint8_t, 4> white{255, 255, 255, 255};
    impl->white_tex = {upload_rgba8(device, 1, 1, white.data(), true), false, false, false};
    impl->radial_tex = {make_radial_texture(device), false, false, true};

    for (const auto& [sname, parts_json] : doc["sets"].items()) {
        SetRuntime sr;
        for (std::size_t pi = 0; pi < parts_json.size(); ++pi) {
            const auto& part = parts_json[pi];
            if (!part.contains("sim") || !part["sim"].is_object()) continue;
            const auto& sim = part["sim"];
            const int gid = part.value("group", 0);
            if (!sr.group_map.contains(gid)) {
                sr.group_map[gid] = sr.groups.size();
                sr.groups.emplace_back();
            }
            auto& grp = sr.groups[sr.group_map[gid]];

            Emitter e;
            e.group_id = gid;
            e.part_index = static_cast<int>(pi);
            e.render_order = static_cast<int>(pi);
            e.hidden = part.value("hidden", false);
            e.character_owner = part.value("owner", std::string{"weapon"}) == "character";
            e.attach = part.value("attach", std::string{"Root"});
            const auto soff = vec3_from(part.value("spawnOffset", json::array()));
            const auto sq = part.value("spawnRotation", std::array<float, 4>{0, 0, 0, 1});
            e.pivot_local = glm::translate(glm::mat4{1}, soff) *
                            glm::mat4_cast(glm::quat{sq[3], sq[0], sq[1], sq[2]});
            if (part.contains("shrink") && part["shrink"].is_array() && part["shrink"].size() >= 4) {
                e.has_shrink = true;
                e.shrink_k = part["shrink"][0].get<float>();
                e.shrink_pos = {part["shrink"][1].get<float>(),
                                part["shrink"][2].get<float>(),
                                part["shrink"][3].get<float>()};
            }
            e.is_sprite = part.value("kind", std::string{"mesh"}) != "mesh";
            if (!e.is_sprite && !e.hidden && part.contains("offset")) {
                e.mesh = load_bin_mesh(device, bblob->bytes,
                    part.at("offset").get<std::size_t>(),
                    part.at("verts").get<std::size_t>(),
                    part.at("indices").get<std::size_t>());
            }

            if (part.contains("mat") && part["mat"].is_object()) {
                const auto& m = part["mat"];
                e.mat.is_add = m.value("mode", std::string{}) == "add";
                auto str_or = [&](const char* k) {
                    return m.contains(k) && m[k].is_string() ? m[k].get<std::string>() : std::string{};
                };
                e.mat.shape = str_or("shape");
                e.mat.shape2 = str_or("shape2");
                e.mat.mask = str_or("mask");
                e.mat.noise = str_or("noise");
                e.mat.distort = str_or("distort");
                e.mat.lut = str_or("lut");
                e.mat.lut_row = m.value("lutRow", 0.f);
                if (m.contains("dyn") && m["dyn"].is_array() && m["dyn"].size() >= 4) {
                    for (std::size_t k = 0; k < 4; ++k) e.mat.dyn[k] = m["dyn"][k].get<int>();
                }
                e.mat.soft = m.value("soft", 0.2f);
                e.mat.edge = m.value("edge", 1.f);
                e.mat.alpha = m.value("alpha", 1.f);
                e.mat.mask_power = m.value("maskPower", 1.f);
                e.mat.grad_power = m.value("gradPower", 1.f);
                e.mat.distortion = m.value("distortion", 0.f);
                e.mat.color_power = m.value("colorPower", 1.f);
                e.mat.offset = vec2_from(m.value("offset", json::array()));
                e.mat.offset2 = vec2_from(m.value("offset2", json::array()));
                e.mat.tile = vec2_from(m.value("tile", json::array()), {1.f, 1.f});
                e.mat.shape2_pan = vec2_from(m.value("shape2Pan", json::array()));
                e.mat.distort_pan = vec2_from(m.value("distortPan", json::array()));
                e.mat.noise_pan = vec2_from(m.value("noisePan", json::array()));
                if (m.contains("fresnel") && m["fresnel"].is_array()) {
                    e.mat.fresnel = vec2_from(m["fresnel"]);
                }
                if (m.contains("ramp") && m["ramp"].is_array()) {
                    e.mat.ramp = vec2_from(m["ramp"], {0.45f, 0.98f});
                }
                e.mat.dissolve_inv = m.value("dissolveInv", false);
                e.mat.mask_burn = m.value("maskBurn", false);
                e.mat.tint = m.value("tint", 1.f);
            }

            e.delay = sim.value("delay", 0.f);
            e.dur = sim.value("dur", 1.f);
            e.loops = sim.value("loops", 1);
            e.rate = sim.value("rate", 0.f);
            e.align_velocity = sim.value("align", std::string{}) == "PSA_Velocity";
            e.origin = vec3_from(sim.value("origin", json::array()));
            if (sim.contains("bursts") && sim["bursts"].is_array()) {
                for (const auto& b : sim["bursts"]) {
                    if (b.is_array() && b.size() >= 3) {
                        e.bursts.push_back({b[0].get<int>(), b[1].get<int>(), b[2].get<float>()});
                    }
                }
            }
            e.rpy = vec3_from(sim.value("rpy", json::array()));
            if (sim.contains("sub") && sim["sub"].is_array() && sim["sub"].size() >= 2) {
                e.has_sub = true;
                e.sub = vec2_from(sim["sub"], {1.f, 1.f});
                e.sub_random = sim.value("subRandom", false);
                e.d_sub_index = Dist::parse(sim, "subIndex");
            }
            e.camera_offset = sim.value("cameraOffset", 0.f);
            e.drag = sim.value("drag", 0.f);
            if (sim.contains("from") && sim["from"].is_object()) {
                e.has_from = true;
                e.from_index = sim["from"].value("index", -1);
                e.from_inherit = sim["from"].value("inherit", 0.f);
            }
            if (sim.contains("orbit") && sim["orbit"].is_object()) {
                e.has_orbit = true;
                e.orbit_off = Dist::parse(sim["orbit"], "offset");
                e.orbit_rot = Dist::parse(sim["orbit"], "rot");
                e.orbit_rate = Dist::parse(sim["orbit"], "rate");
            }
            if (sim.contains("attractor") && sim["attractor"].is_object()) {
                e.has_attractor = true;
                e.attractor_by_dist = sim["attractor"].value("byDistance", false);
                e.attr_pos = Dist::parse(sim["attractor"], "pos");
                e.attr_range = Dist::parse(sim["attractor"], "range");
                e.attr_strength = Dist::parse(sim["attractor"], "strength");
            }
            if (sim.contains("variant") && sim["variant"].is_array()) {
                e.has_variant = true;
                e.variant = vec3_from(sim["variant"], {1, 1, 1});
            }
            e.facing = sim.value("facing", false);
            e.max_particles = sim.value("max", 32);

            e.d_life = Dist::parse(sim, "life");
            e.immortal = (e.d_life.kind == Dist::Kind::constant && e.d_life.c[0] == 0.f);
            e.d_loc = Dist::parse(sim, "loc");
            e.d_vel = Dist::parse(sim, "vel");
            e.d_accel = Dist::parse(sim, "accel");
            e.d_size = Dist::parse(sim, "size");
            e.d_size_life = Dist::parse(sim, "sizeLife");
            e.d_size_scale = Dist::parse(sim, "sizeScale");
            e.d_color = Dist::parse(sim, "color");
            e.d_color_over = Dist::parse(sim, "colorOver");
            e.d_color_life = Dist::parse(sim, "colorLife");
            e.d_alpha = Dist::parse(sim, "alpha");
            e.d_alpha_over = Dist::parse(sim, "alphaOver");
            e.d_alpha_life = Dist::parse(sim, "alphaLife");
            e.d_mesh_rot = Dist::parse(sim, "meshRot");
            e.d_mesh_rot_rate = Dist::parse(sim, "meshRotRate");
            e.d_rot = Dist::parse(sim, "rot");
            e.d_rot_rate = Dist::parse(sim, "rotRate");
            if (sim.contains("dyn") && sim["dyn"].is_array()) {
                for (const auto& dc : sim["dyn"]) {
                    json wrap = json::object({{"v", dc}});
                    e.dyn_curves.push_back(Dist::parse(wrap, "v"));
                }
            }
            e.seed = static_cast<std::uint32_t>(pi * 7919 + 17);
            e.rng_state = e.seed;
            grp.emitters.push_back(std::move(e));
        }
        impl->sets.emplace(sname, std::move(sr));
    }

    const std::array<Vertex, 4> qv{{
        {{-0.5f, -0.5f, 0.f}, {0, 0, 1}, {0, 1}},
        {{ 0.5f, -0.5f, 0.f}, {0, 0, 1}, {1, 1}},
        {{ 0.5f,  0.5f, 0.f}, {0, 0, 1}, {1, 0}},
        {{-0.5f,  0.5f, 0.f}, {0, 0, 1}, {0, 0}},
    }};
    const std::array<std::uint16_t, 6> qi{0, 1, 2, 0, 2, 3};
    impl->quad.vb = make_buffer(device, sizeof(qv), D3D11_BIND_VERTEX_BUFFER, qv.data());
    impl->quad.ib = make_buffer(device, sizeof(qi), D3D11_BIND_INDEX_BUFFER, qi.data());
    impl->quad.index_count = 6;
    impl->constants = make_buffer(device, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, nullptr);

    for (unsigned cu = 0; cu < 2; ++cu) {
        for (unsigned cv = 0; cv < 2; ++cv) {
            D3D11_SAMPLER_DESC sd{};
            sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sd.AddressU = cu ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
            sd.AddressV = cv ? D3D11_TEXTURE_ADDRESS_CLAMP : D3D11_TEXTURE_ADDRESS_WRAP;
            sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
            sd.MaxLOD = D3D11_FLOAT32_MAX;
            require(device->CreateSamplerState(&sd, &impl->samplers[(cu << 1) | cv]),
                    "Create KogitsuneSim sampler");
        }
    }

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&rd, &impl->raster), "Create KogitsuneSim rasterizer");

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&ds, &impl->depth_state), "Create KogitsuneSim depth");

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&bd, &impl->premul_blend), "Create KogitsuneSim blend");

    ComPtr<ID3DBlob> vs_code, ps_code, err;
    if (FAILED(D3DCompile(kKogitsuneShader, sizeof(kKogitsuneShader) - 1, "kogitsune_sim",
                          nullptr, nullptr, "vs_main", "vs_5_0", D3DCOMPILE_ENABLE_STRICTNESS,
                          0, &vs_code, &err))) {
        throw std::runtime_error(err ? static_cast<const char*>(err->GetBufferPointer())
                                     : "KogitsuneSim VS failed");
    }
    if (FAILED(D3DCompile(kKogitsuneShader, sizeof(kKogitsuneShader) - 1, "kogitsune_sim",
                          nullptr, nullptr, "ps_main", "ps_5_0", D3DCOMPILE_ENABLE_STRICTNESS,
                          0, &ps_code, &err))) {
        throw std::runtime_error(err ? static_cast<const char*>(err->GetBufferPointer())
                                     : "KogitsuneSim PS failed");
    }
    require(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(),
                                       nullptr, &impl->vs), "Create KogitsuneSim VS");
    require(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(),
                                      nullptr, &impl->ps), "Create KogitsuneSim PS");

    constexpr D3D11_INPUT_ELEMENT_DESC elems[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, p)},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, n)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv)},
    };
    require(device->CreateInputLayout(elems, 3, vs_code->GetBufferPointer(),
                                      vs_code->GetBufferSize(), &impl->layout),
            "Create KogitsuneSim layout");

    return std::unique_ptr<KogitsuneSim>(new KogitsuneSim(std::move(impl)));
}

void KogitsuneSim::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                        ID3D11DepthStencilView* /*depth*/, const KogitsuneFrame& frame)
{
    if (!frame.visible || !context || !target) return;
    auto& s = *impl_;
    const float out_srgb = is_srgb_target(target) ? 1.f : 0.f;

    context->RSSetState(s.raster.Get());
    context->OMSetDepthStencilState(s.depth_state.Get(), 0);
    context->OMSetBlendState(s.premul_blend.Get(), nullptr, UINT_MAX);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetInputLayout(s.layout.Get());
    context->VSSetShader(s.vs.Get(), nullptr, 0);
    context->PSSetShader(s.ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());

    const auto draw_set = [&](const std::string& set_name, float t, bool loop) {
        const auto sit = s.sets.find(set_name);
        if (sit == s.sets.end()) return;
        for (auto& grp : sit->second.groups) {
            advance_group(grp, t, loop);
            for (const auto& e : grp.emitters) {
                if (e.hidden || e.particles.empty()) continue;

                glm::mat4 base_world{1};
                if (e.character_owner) {
                    int bi = find_bone_idx(frame.arms_names, e.attach);
                    if (bi < 0) bi = find_bone_idx(frame.arms_names, "Root");
                    if (bi < 0 || static_cast<std::size_t>(bi) >= frame.arms_world.size()) continue;
                    base_world = frame.mount * frame.arms_world[static_cast<std::size_t>(bi)];
                } else {
                    int bi = find_bone_idx(frame.gun_names, e.attach);
                    if (bi < 0) bi = find_bone_idx(frame.gun_names, "Root");
                    if (bi < 0 || static_cast<std::size_t>(bi) >= frame.gun_world.size()) continue;
                    base_world = frame.gun_mount * frame.gun_world[static_cast<std::size_t>(bi)];
                }
                base_world = base_world * e.pivot_local;
                if (e.has_shrink) {
                    base_world = glm::translate(base_world, e.shrink_pos * (1.f - e.shrink_k)) *
                                 glm::scale(glm::mat4{1}, glm::vec3{e.shrink_k});
                }

                const auto& t_shape = s.tex_for(e.mat.shape, e.is_sprite);
                const auto& t_shape2 = s.tex_for(e.mat.shape2);
                const auto& t_mask = s.tex_for(e.mat.mask);
                const auto& t_noise = s.tex_for(e.mat.noise);
                const auto& t_dist = s.tex_for(e.mat.distort);
                const auto& t_lut = s.tex_for(e.mat.lut);

                const std::array<ID3D11ShaderResourceView*, 6> srvs{
                    t_shape.srv.Get(), t_shape2.srv.Get(), t_mask.srv.Get(),
                    t_noise.srv.Get(), t_dist.srv.Get(), t_lut.srv.Get()
                };
                const std::array<ID3D11SamplerState*, 6> smps{
                    s.sampler_for(t_shape), s.sampler_for(t_shape2), s.sampler_for(t_mask),
                    s.sampler_for(t_noise), s.sampler_for(t_dist), s.sampler_for(t_lut)
                };
                context->PSSetShaderResources(0, 6, srvs.data());
                context->PSSetSamplers(0, 6, smps.data());

                const auto& gm = e.is_sprite ? s.quad : e.mesh;
                if (!gm.vb || !gm.ib || gm.index_count == 0) continue;
                const UINT stride = sizeof(Vertex);
                const UINT offset = 0;
                context->IASetVertexBuffers(0, 1, gm.vb.GetAddressOf(), &stride, &offset);
                context->IASetIndexBuffer(gm.ib.Get(), DXGI_FORMAT_R16_UINT, 0);

                for (const auto& p : e.particles) {
                    const float lt = std::min(1.f, p.age / std::max(p.life, 1e-6f));
                    glm::vec3 sz = p.size;
                    if (e.d_size_life.kind != Dist::Kind::none) sz *= e.d_size_life.vec3(lt, p.r, glm::vec3{1});
                    if (e.d_size_scale.kind != Dist::Kind::none) sz *= e.d_size_scale.vec3(lt, p.r, glm::vec3{1});
                    glm::vec3 col = e.d_color_over.kind != Dist::Kind::none
                        ? e.d_color_over.vec3(lt, p.r, glm::vec3{1}) : p.color;
                    float alpha = e.d_alpha_over.kind != Dist::Kind::none
                        ? e.d_alpha_over.scalar(lt, p.r, 1.f) : p.alpha;
                    if (e.d_color_life.kind != Dist::Kind::none) col *= e.d_color_life.vec3(lt, p.r, glm::vec3{1});
                    if (e.has_variant) col *= e.variant;
                    if (e.d_alpha_life.kind != Dist::Kind::none) alpha *= e.d_alpha_life.scalar(lt, p.r, 1.f);
                    alpha *= std::min(1.f, (1.f - lt) / 0.15f);

                    glm::vec3 pos = p.x;
                    if (p.has_orbit) {
                        pos += turn_xyz(p.orbit_off, p.orbit_rot + p.orbit_rate * p.age);
                    }
                    glm::mat4 p_world = glm::translate(base_world, {pos.x, -pos.y, pos.z});
                    if (!e.is_sprite) {
                        const glm::quat q = rotator_quat(
                            e.rpy.x + 360.f * (p.mesh_rot.x + p.mesh_spin.x * p.age),
                            e.rpy.y + 360.f * (p.mesh_rot.y + p.mesh_spin.y * p.age),
                            e.rpy.z + 360.f * (p.mesh_rot.z + p.mesh_spin.z * p.age));
                        p_world = p_world * glm::mat4_cast(q) *
                                  glm::scale(glm::mat4{1}, {sz.x != 0.f ? sz.x : 1e-4f,
                                                            sz.y != 0.f ? sz.y : 1e-4f,
                                                            sz.z != 0.f ? sz.z : 1e-4f});
                    }

                    const auto ch = [&](std::size_t idx, float def) -> float {
                        const int di = e.mat.dyn[idx];
                        if (di >= 0 && static_cast<std::size_t>(di) < e.dyn_curves.size()) {
                            return e.dyn_curves[static_cast<std::size_t>(di)].scalar(lt, p.r2, def);
                        }
                        return def;
                    };

                    Constants cb{};
                    cb.world = p_world;
                    cb.projection = frame.projection;
                    cb.uHas = {(!e.mat.shape.empty() || e.is_sprite) ? 1.f : 0.f,
                               !e.mat.shape2.empty() ? 1.f : 0.f,
                               !e.mat.mask.empty() ? 1.f : 0.f,
                               !e.mat.noise.empty() ? 1.f : 0.f};
                    cb.uHas2 = {!e.mat.distort.empty() ? 1.f : 0.f,
                                !e.mat.lut.empty() ? 1.f : 0.f,
                                t_shape.has_alpha ? 1.f : 0.f,
                                e.mat.is_add ? 1.f : 0.f};
                    cb.uParams0 = {e.mat.lut_row, e.mat.soft, e.mat.edge, e.mat.alpha};
                    cb.uParams1 = {e.mat.mask_power, e.mat.grad_power, e.mat.distortion, e.mat.color_power};
                    cb.uParams2 = {p.age, e.mat.dissolve_inv ? 1.f : 0.f,
                                   e.mat.mask_burn ? 1.f : 0.f, e.mat.tint};
                    cb.uOffsets = {e.mat.offset, e.mat.offset2};
                    cb.uTilePan = {e.mat.tile, e.mat.shape2_pan};
                    cb.uDistNoise = {e.mat.distort_pan, e.mat.noise_pan};
                    cb.uColor = {col, alpha};
                    cb.uDyn = {ch(0, 1.f), ch(1, 0.f), ch(2, 0.f), ch(3, 1.f)};
                    const float sub_frame = !e.has_sub ? 0.f
                        : (p.frame >= 0 ? static_cast<float>(p.frame)
                                        : std::floor(e.d_sub_index.scalar(lt, p.r, lt * e.sub.x * e.sub.y)));
                    cb.uSub = {e.sub, sub_frame, e.has_sub ? 1.f : 0.f};
                    cb.uFresRamp = {e.mat.fresnel, e.mat.ramp};
                    const float rot_rad = (p.rot + p.spin * p.age) * 2.f * std::numbers::pi_v<float>;
                    cb.uSprite = {sz.x, sz.y != 0.f ? sz.y : sz.x, rot_rad, e.align_velocity ? 1.f : 0.f};
                    cb.uSprite2 = {p.v.x, -p.v.y, p.v.z, e.camera_offset};
                    const float side = (e.is_sprite && e.facing)
                        ? (p.x.x > 0.f ? 1.f : (p.x.x < 0.f ? -1.f : 0.f)) : 0.f;
                    cb.uExtra = {side, e.is_sprite ? 1.f : 0.f, out_srgb, 0.f};

                    context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);
                    context->DrawIndexed(gm.index_count, 0, 0);
                }
            }
        }
    };

    draw_set("idle", frame.seconds, true);

    // Pick newest active one-shot set.
    struct Candidate { std::string name; float age; };
    std::optional<Candidate> best;
    const auto consider = [&](const std::string& name, float age) {
        if (age >= 0.f && s.sets.contains(name)) {
            if (!best || age < best->age) best = Candidate{name, age};
        }
    };
    consider("equip", frame.equip_seconds);
    consider("reload", frame.reload_seconds);
    consider("inspect", frame.inspect_seconds);
    if (frame.is_melee) {
        if (frame.melee_heavy) {
            consider("heavy", frame.fire_seconds);
        } else if (frame.fire_seconds >= 0.f) {
            const int idx = ((frame.melee_combo % 3) + 3) % 3 + 1;
            consider("attack" + std::to_string(idx), frame.fire_seconds);
        }
    }

    if (best) {
        draw_set(best->name, best->age, false);
    }

    std::array<ID3D11ShaderResourceView*, 6> none{};
    context->PSSetShaderResources(0, 6, none.data());
}

} // namespace av
