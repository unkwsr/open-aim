#include "av/core/log.hpp"

#include "av/core/path_text.hpp"
#include "reflex_sight.hpp"
#include "av/core/custom_skins.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

using Microsoft::WRL::ComPtr;
using nlohmann::json;

namespace av {
namespace {

constexpr int kMaxBones = 16;
// Open/close times can be negative early in a session; only this marks "not set".
constexpr float kReflexUnset = -1e8f;

struct DeviceVertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    std::uint32_t bone;
};

struct FxVertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec4 color;
};

struct Bone {
    std::string name;
    int parent{-1};
    glm::vec3 bind_pos{0};
    glm::quat bind_rot{1, 0, 0, 0};
    glm::vec3 pos{0};
    glm::quat rot{1, 0, 0, 0};
    glm::mat4 world{1};
    glm::mat4 inverse_bind{1};
};

struct TrackSample {
    glm::vec3 pos{0};
    glm::quat rot{1, 0, 0, 0};
};

struct AnimClip {
    float duration{};
    int frames{};
    // [frame][bone]
    std::vector<std::vector<TrackSample>> tracks;
    std::vector<bool> has_track;
};

struct DeviceGroup {
    std::uint32_t start{};
    std::uint32_t count{};
    enum class Role { body, tritium, glass, emissive, lens, scope, overlay } role{Role::body};
    int material_index{};
};

struct MaterialParams {
    glm::vec4 base_color{1, 1, 1, 1};
    glm::vec4 emissive{0, 0, 0, 0};
    glm::vec4 pbr{0.52f, 0.15f, 1.f, 0.f}; // roughness, metalness, env_intensity, has_orm
    glm::vec4 tritium_a{1.f, 0.133707f, 0.f, 3.f};
    glm::vec4 tritium_b{1.5f, 1.450194f, 0.151805f, 0.04f};
    glm::vec4 flags{0.f, 0.f, 0.f, 0.f}; // role, has_normal, has_emissive, albedo_lift
    ComPtr<ID3D11ShaderResourceView> color;
    ComPtr<ID3D11ShaderResourceView> normal;
    ComPtr<ID3D11ShaderResourceView> orm;
    ComPtr<ID3D11ShaderResourceView> emissive_map;
    bool two_sided{false};
    bool transparent{false};
};

struct DeviceConstants {
    glm::mat4 projection;
    glm::mat4 palette[kMaxBones];
    glm::vec4 light_dir_and_ambient;
    glm::vec4 base_color;
    glm::vec4 emissive;
    glm::vec4 pbr;
    glm::vec4 tritium_a;
    glm::vec4 tritium_b;
    glm::vec4 flags;
};

struct FxConstants {
    glm::mat4 mvp;
    glm::vec4 color;
    glm::vec4 params; // x=time, y=fade, z=kind, w=extra
    glm::vec4 extra;  // xy=scroll/size, z=delay, w=0
};

struct FxMeshGpu {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    UINT index_count{};
};

struct FxAttach {
    glm::vec2 projection_size{};
    float projection_delay{}, projection_rate{};
    int bone{-1};
    glm::mat4 local{1};
    enum class Kind {
        pannel,
        rays,
        rays_center,
        kuronami_reticle,
        mystbloom_ring,
        gaia_sight,
        gaia_projector,
        primordium_sight,
        projected_reticle
    } kind{Kind::pannel};
    float delay{0.f};
    float life{0.f}; // 0 = infinite while open
    glm::vec4 color{1.f};
    glm::vec2 scroll{0.f};
    std::string mesh_key;
    bool two_sided{true};
    bool additive{false};
};

std::vector<std::byte> read_bytes(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        throw std::runtime_error("Cannot open " + av::path_text(path));
    }
    const auto size = static_cast<std::size_t>(in.tellg());
    std::vector<std::byte> out(size);
    in.seekg(0);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size));
    return out;
}

ComPtr<ID3D11ShaderResourceView> upload_texture(ID3D11Device* device,
                                                std::span<const std::byte> bytes,
                                                const std::string& name,
                                                assets::ImageUsage usage,
                                                std::span<const std::byte> ao_mask = {})
{
    auto decoded = assets::decode_image(bytes, name, usage);
    if (decoded.mips.empty()) {
        return nullptr;
    }
    auto& mip = decoded.mips.front();
    if (!ao_mask.empty()) {
        const auto mask = assets::decode_image(ao_mask, "ao.png", assets::ImageUsage::linear);
        const auto& ao = mask.mips.at(0);
        for (unsigned y=0; y<mip.height; ++y) for (unsigned x=0; x<mip.width; ++x) {
            const auto i = 4ull * (y * mip.width + x);
            const auto j = 4ull * ((y * ao.height / mip.height) * ao.width + x * ao.width / mip.width);
            mip.bytes.at(i+2) = mip.bytes.at(i);
            mip.bytes.at(i) = ao.bytes.at(j);
        }
    }
    D3D11_TEXTURE2D_DESC td{};
    td.Width = mip.width;
    td.Height = mip.height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = usage == assets::ImageUsage::color
        ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB
        : DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{mip.bytes.data(), mip.width * 4u, 0};
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(device->CreateTexture2D(&td, &init, &tex))) {
        return nullptr;
    }
    ComPtr<ID3D11ShaderResourceView> srv;
    device->CreateShaderResourceView(tex.Get(), nullptr, &srv);
    return srv;
}

ComPtr<ID3D11ShaderResourceView> solid_texture(ID3D11Device* device,
                                               std::array<std::uint8_t, 4> rgba,
                                               bool srgb)
{
    D3D11_TEXTURE2D_DESC td{};
    td.Width = 1;
    td.Height = 1;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{rgba.data(), 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    device->CreateTexture2D(&td, &init, &tex);
    ComPtr<ID3D11ShaderResourceView> srv;
    if (tex) {
        device->CreateShaderResourceView(tex.Get(), nullptr, &srv);
    }
    return srv;
}

ComPtr<ID3DBlob> compile_hlsl(const char* src, const char* entry, const char* target)
{
    ComPtr<ID3DBlob> blob;
    ComPtr<ID3DBlob> err;
    const HRESULT hr = av::render::cached_compile(src, std::strlen(src), nullptr, nullptr, nullptr,
                                  entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err);
    if (FAILED(hr)) {
        const char* msg = err ? static_cast<const char*>(err->GetBufferPointer()) : "HLSL error";
        throw std::runtime_error(std::string("ReflexSight shader compile failed: ") + msg);
    }
    return blob;
}

glm::quat unreal_rotator(float roll, float pitch, float yaw)
{
    const auto half = [](float deg) { return glm::radians(deg) * 0.5f; };
    const float sr = std::sin(half(roll)), cr = std::cos(half(roll));
    const float sp = std::sin(half(pitch)), cp = std::cos(half(pitch));
    const float sy = std::sin(half(yaw)), cy = std::cos(half(yaw));
    return {cr * cp * cy + sr * sp * sy,
            cr * sp * sy - sr * cp * cy,
            -cr * sp * cy - sr * cp * sy,
            cr * cp * sy - sr * sp * cy};
}

glm::mat4 ue_attach_matrix(const glm::vec3& loc, const glm::vec3& rot_deg,
                           const glm::vec3& scale = {1.f, 1.f, 1.f})
{
    const glm::mat3 mirror{1, 0, 0, 0, -1, 0, 0, 0, 1};
    const glm::mat3 r = glm::mat3_cast(unreal_rotator(rot_deg.x, rot_deg.y, rot_deg.z));
    glm::mat4 m{mirror * r * mirror};
    m = m * glm::scale(glm::mat4{1}, scale);
    m[3] = glm::vec4{loc.x, -loc.y, loc.z, 1.f};
    return m;
}

// reddot-glow-v2: glow-runtime.mjs _m: rot = [pitch, yaw, roll] through CnrSARj_.js aimFxRotation
// (UE FRotationMatrix, transposed for column vectors), loc unmirrored. The caller applies the
// single Y mirror (Em) between the bone and this matrix.
glm::mat4 reflex_attach_matrix(const glm::vec3& loc, const glm::vec3& rot_deg)
{
    const float p = glm::radians(rot_deg.x), y = glm::radians(rot_deg.y), r = glm::radians(rot_deg.z);
    const float sp = std::sin(p), cp = std::cos(p), sy = std::sin(y), cy = std::cos(y);
    const float sr = std::sin(r), cr = std::cos(r);
    const glm::vec3 f0{cp * cy, cp * sy, sp};
    const glm::vec3 f1{sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp};
    const glm::vec3 f2{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
    glm::mat4 m{1};
    m[0] = {f0, 0.f};
    m[1] = {f1, 0.f};
    m[2] = {f2, 0.f};
    m[3] = {loc, 1.f};
    return m;
}

bool is_reflex_weapon(std::string_view stem)
{
    return stem == "viewmodel" || stem == "phantom" || stem == "guardian" ||
           stem == "odin" || stem == "ares" || stem == "spectre" ||
           stem == "stinger" || stem == "bulldog";
}

bool is_default_weapon_id(std::string_view id)
{
    return id == "default-vandal" || id == "phantom" || id == "guardian" ||
           id == "odin" || id == "ares" || id == "spectre" ||
           id == "stinger" || id == "bulldog";
}

std::string prime_variant(std::string_view id)
{
    if (id == "prime-vandal") return "standard";
    if (id == "prime-vandal-orange") return "orange";
    if (id == "prime-vandal-blue") return "blue";
    if (id == "prime-vandal-yellow") return "yellow";
    return {};
}

std::string rogue_variant(std::string_view id)
{
    if (id == "rogue-vandal") return "standard";
    if (id == "rogue-vandal-white") return "white";
    return {};
}

std::string gaia_variant(std::string_view id)
{
    if (id == "gaia-vandal-orange") return "orange";
    if (id == "gaia-vandal-white") return "white";
    if (id == "gaia-vandal-blue") return "blue";
    return {};
}

std::string kuronami_variant(std::string_view id)
{
    if (id == "kuronami-vandal-standard") return "standard";
    if (id == "kuronami-vandal-black-red") return "black-red";
    return {};
}

std::string mystbloom_suffix(std::string_view id)
{
    if (id == "mystbloom-phantom") return "";
    if (id == "mystbloom-phantom-blue") return "-blue";
    if (id == "mystbloom-phantom-orange") return "-orange";
    if (id == "mystbloom-phantom-purple") return "-purple";
    return "NONE";
}

constexpr const char* kDeviceShader = R"HLSL(
cbuffer DeviceCB : register(b0) {
    row_major float4x4 projection;
    row_major float4x4 palette[16];
    float4 lightDirAndAmbient;
    float4 baseColor;
    float4 emissive;
    float4 pbr;       // roughness, metalness, envIntensity, hasOrm
    float4 tritiumA;  // rgb, exp
    float4 tritiumB;  // rgb, base
    float4 flags;     // role (0=body,1=tritium,2=glass,3=emissive,4=lens), hasNormal, hasEmissive, albedoLift
};

Texture2D colorMap : register(t0);
Texture2D normalMap : register(t1);
Texture2D ormMap : register(t2);
Texture2D emissiveMap : register(t3);
SamplerState wrapSampler : register(s0);

struct VSIn {
    float3 pos : POSITION;
    float3 nrm : NORMAL;
    float2 uv  : TEXCOORD0;
    uint bone  : BLENDINDICES0;
};

struct PSIn {
    float4 clip : SV_POSITION;
    float3 viewPos : TEXCOORD0;
    float3 viewNrm : TEXCOORD1;
    float2 uv : TEXCOORD2;
    float3 localPos : TEXCOORD3;
};

PSIn vs_main(VSIn v) {
    PSIn o;
    float4x4 m = palette[min(v.bone, 15u)];
    float4 vp = mul(float4(v.pos, 1.0), m);
    float3 vn = mul(float4(v.nrm, 0.0), m).xyz;
    o.viewPos = vp.xyz;
    o.viewNrm = normalize(vn);
    o.localPos = v.pos;
    o.uv = v.uv;
    o.clip = mul(vp, projection);
    return o;
}

float4 ps_main(PSIn i) : SV_TARGET {
    float3 N = normalize(i.viewNrm);
    float3 V = normalize(-i.viewPos);
    int role = int(flags.x + 0.5);

    if (role == 6) {
        return colorMap.Sample(wrapSampler, i.uv) * baseColor;
    }
    if (role == 5) {
        // Non-emissive ink on a clear lens. Ignore the baked halo in the source mask.
        float ink = smoothstep(0.57, 0.86, colorMap.Sample(wrapSampler, i.uv).r);
        return float4(baseColor.rgb, ink * baseColor.a);
    }
    if (role == 1) {
        if (flags.w > 1.5) {
            // The projected sight has an amber chevron on smoked glass.
            float3 p = i.localPos;
            float across = abs(p.y);
            float along = p.x < 0 ? (p.z-1.19) : (p.x-2.08)*.46;
            float d = abs(along - .66*across);
            float cover = (1.-smoothstep(.067,.163,d))*(1.-smoothstep(.55,.82,across));
            float halo = exp2(-d*d*14.)*(1.-smoothstep(.63,.99,across));
            return float4(float3(.087,.044,.083) + float3(1.,.79,.115)*cover +
                          float3(.31,.124,.018)*halo,1.);
        }
        // Tritium Fresnel glow (device-runtime.mjs Pn)
        float ndotv = max(dot(N, V), 0.0);
        float x = 1.0 - ndotv;
        float f = x <= 0.0 ? tritiumB.w : tritiumB.w + (1.0 - tritiumB.w) * pow(x, tritiumA.w);
        float3 col = saturate(lerp(tritiumA.rgb, tritiumB.rgb, f));
        return float4(col, 1.0);
    }

    if (role == 2) {
        // Tinted reflex glass (prime/rogue)
        return float4(baseColor.rgb, baseColor.a);
    }

    if (role == 3) {
        // Emissive triangle (prime)
        return float4(saturate(emissive.rgb), 1.0);
    }

    float4 tex = colorMap.Sample(wrapSampler, i.uv);
    float3 albedo = tex.rgb * baseColor.rgb;
    if (flags.w > 0.5) {
        albedo = pow(max(albedo, 0.0), 0.45);
    }

    float roughness = pbr.x;
    float metalness = pbr.y;
    float ao = 1.0;
    if (pbr.w > 0.5) {
        float3 orm = ormMap.Sample(wrapSampler, i.uv).rgb;
        ao = orm.r;
        roughness = saturate(orm.g * pbr.x);
        metalness = saturate(orm.b * pbr.y);
    }

    float3 L = normalize(lightDirAndAmbient.xyz);
    float3 H = normalize(L + V);
    float ndotl = max(dot(N, L), 0.0);
    float ndoth = max(dot(N, H), 0.0);
    float specPow = lerp(64.0, 4.0, roughness);
    float spec = pow(ndoth, specPow) * (0.04 + 0.35 * metalness) * (1.0 - 0.5 * roughness);
    float3 diffuse = albedo * (1.0 - metalness * 0.75);
    float ambient = lightDirAndAmbient.w * ao;
    float3 lit = diffuse * (ambient + 0.85 * ndotl) + spec * float3(1.0, 0.96, 0.90) * pbr.z;

    if (flags.z > 0.5) {
        float3 emTex = emissiveMap.Sample(wrapSampler, i.uv).rgb;
        lit += emTex * emissive.rgb;
    }
    return float4(lit, 1.0);
}
)HLSL";

constexpr const char* kFxShader = R"HLSL(
cbuffer FxCB : register(b0) {
    row_major float4x4 mvp;
    float4 color;
    float4 params; // x=time, y=fade, z=kind, w=extra
    float4 extra;  // xy=scroll/size, z=delay, w=variant
};

Texture2D tex0 : register(t0);
Texture2D tex1 : register(t1);
Texture2D tex2 : register(t2);
Texture2D tex3 : register(t3);
SamplerState clampSampler : register(s0);
SamplerState wrapSampler : register(s1);

struct VSIn {
    float3 pos : POSITION;
    float3 nrm : NORMAL;
    float2 uv  : TEXCOORD0;
    float4 col : COLOR0;
};

struct PSIn {
    float4 clip : SV_POSITION;
    float2 uv   : TEXCOORD0;
    float4 col  : COLOR0;
};

PSIn vs_main(VSIn v) {
    PSIn o;
    o.clip = mul(float4(v.pos, 1.0), mvp);
    o.uv = v.uv;
    o.col = v.col;
    return o;
}

float3 ueFilmic(float3 lin) {
    // 1:1 port of glow-runtime.mjs ueFilmic -> linear output (target is SRGB RTV)
    float3 x = max(lin, 0.0);
    float3 a = x * (2.51 * x + 0.03);
    float3 b = x * (2.43 * x + 0.59) + 0.14;
    return saturate(a / b);
}

// The viewmodel target is UNORM; three.js materials end in <colorspace_fragment> (sRGB encode).
float3 enc_srgb(float3 c) {
    c = saturate(c);
    return lerp(c * 12.92, 1.055 * pow(c, 1.0 / 2.4) - 0.055, step(0.0031308, c));
}

float2 rot_uv(float2 uv, float ang) {
    float2 d = uv - 0.5;
    float sn = sin(ang), cs = cos(ang);
    return float2(cs * d.x - sn * d.y, sn * d.x + cs * d.y) + 0.5;
}

float pow_z(float x, float e) { return x <= 0.0 ? 0.0 : exp2(log2(x) * e); }
float2 pow_z2(float2 x, float e) { return float2(pow_z(x.x, e), pow_z(x.y, e)); }

float4 cubicWeights(float t) {
    float t2 = t * t, t3 = t2 * t;
    return float4(-0.5*t + t2 - 0.5*t3, 1.0 - 2.5*t2 + 1.5*t3, 0.5*t + 2.0*t2 - 1.5*t3, -0.5*t2 + 0.5*t3);
}

float maskBicubic(float2 uv, float2 maskSize) {
    float2 p = uv * maskSize - 0.5;
    float2 cell = floor(p);
    float2 f = frac(p);
    float4 wx = cubicWeights(f.x);
    float4 wy = cubicWeights(f.y);
    float result = 0.0;
    [unroll]
    for (int y = 0; y < 4; y++) {
        [unroll]
        for (int x = 0; x < 4; x++) {
            float2 suv = (cell + float2(float(x - 1), float(y - 1)) + 0.5) / maskSize;
            result += tex0.Sample(clampSampler, suv).r * wx[x] * wy[y];
        }
    }
    return saturate(result);
}

float4 ps_main(PSIn i) : SV_TARGET {
    int kind = int(params.z + 0.5);
    float fade = params.y;
    float clock = params.x;

    if (kind == 8) {
        float2 p = float2(i.uv.x-.5,.5-i.uv.y)*2.;
        float2 uv = float2(1.-abs(p.x),i.uv.y);
        float2 dx=float2(.019,0),dy=float2(0,.014);
        float stroke=smoothstep(.32,.83,tex0.Sample(clampSampler,uv).r);
        float spill=tex0.Sample(clampSampler,uv+dx).r+tex0.Sample(clampSampler,uv-dx).r+
                    tex0.Sample(clampSampler,uv+dy).r+tex0.Sample(clampSampler,uv-dy).r;
        float wing=abs(abs(p.x)-.49+.24*p.y);
        float projector=exp(-wing*32.)*smoothstep(.32,1.,-p.y);
        float rays=pow(saturate(.5+.5*cos((abs(p.x)+.19*p.y)*74.)),4.)*
                   smoothstep(.52,.95,-p.y)*(1.-smoothstep(.26,.56,abs(p.x)));
        float3 glow=float3(1.,.77,.32)*stroke*(.77+.08*cos(p.y*4.))+float3(.038,.023,.008)*spill;
        return float4((glow+float3(.54,.31,.08)*(projector+.46*rays))*smoothstep(.72,.98,fade),0.);
    }
    if (kind == 0 || kind == 1 || kind == 2) {
        // reddot-glow-v2: ADS_Base_Lines_MI / ZoomRays3_MI1 / ZoomRays3_MI pixel shaders from
        // reddot.json (captured DXBC), Material rows folded in. Output is linear HDR with straight
        // alpha into the glow layer (glow-runtime.mjs), tone mapped by the composite pass.
        // T = View game time mod 60 (params.w); i.col = mesh vertex colour; color = particle colour.
        float T = frac(abs(params.w / 60.0)) * 60.0;
        if (kind == 0) {
            // tex0 = ADS_Base_Gradient, tex1 = Gradient5_VFX, tex2 = 00_Grad2x2_Grayscale (clamp).
            // extra.y = DynamicParameter.y (ScrollUV), 1 when the emitter has no dyn module.
            float2 uv2 = rot_uv(i.uv, 0.5 * 6.28);
            uv2.y = clamp(uv2.y + extra.y, 0.01, 0.99);
            float m1 = pow_z(tex1.Sample(wrapSampler, i.uv).r, 1.5);
            float m2 = tex2.Sample(clampSampler, uv2).r;
            float alpha = saturate(min(m1 * m2, 1.0) * color.a * i.col.a) * fade;
            float3 grad = tex0.Sample(wrapSampler, rot_uv(i.uv, 0.25 * 6.28)).rgb;
            return float4(max(grad, 0.0) * color.rgb * i.col.rgb, alpha);
        }
        if (kind == 1) {
            // Projectors: tex0 = NoiseDistortion (wrap), tex1 = Gradient4px (clamp).
            float2 a = rot_uv(i.uv, 0.5 * 6.28) * float2(1.0, 0.01);
            float n = tex0.Sample(wrapSampler, float2(a.x, a.y - 0.1 * T)).r;
            float2 b = rot_uv(i.uv, 0.75 * 6.28) * float2(4.0, 1.0) + float2(-3.0, 0.0);
            float g = pow_z(tex1.Sample(clampSampler, b).r, 4.0) * color.a;
            float alpha = saturate(g * n) * fade;
            return float4(max(color.rgb, 0.0), alpha);
        }
        // Centre rays: tex0 = 00_White_DIFF, tex1 = Gradient4px (clamp), tex2 = NoiseDistortion.
        float2 a = i.uv * float2(1.0, 0.1);
        float2 off = (pow_z2(tex2.Sample(wrapSampler, float2(a.x, 0.1 * T + a.y)).rg, 1.0) - 0.5) * 0.2;
        float2 b = rot_uv(i.uv, 0.5 * 6.28) * float2(1.5, 0.01);
        float m3 = pow_z(tex2.Sample(wrapSampler, off * 2.0 + float2(0.05 * T + b.x, -0.1 * T + b.y)).r, 1.0);
        float2 c = rot_uv(i.uv, 0.75 * 6.28) * float2(0.5, 1.0) + float2(0.066667, 0.0);
        float g = pow_z(tex1.Sample(clampSampler, c).r, 4.0);
        float alpha = saturate(m3 * g * color.a * i.col.a) * fade;
        float2 d = clamp(rot_uv(i.uv, 0.5 * 6.28), 0.01, 0.99);
        float3 white = max(tex0.Sample(wrapSampler, d).rgb, 0.0);
        return float4(white * color.rgb * i.col.rgb, alpha);
    }

    if (kind == 3) {
        // Kuronami reticle quad. Web: flipY=false + repeat.y=-1/offset.y=1, so the PNG's top
        // row sits at the quad's top; our quad already has uv.y=0 at the top.
        float m = tex0.Sample(clampSampler, i.uv).r;
        float alpha = saturate(m * fade);
        return float4(enc_srgb(color.rgb) * alpha, alpha);
    }

    if (kind == 4) {
        // Mystbloom ring quad (oni-runtime.mjs addRing)
        float m = tex0.Sample(clampSampler, float2(i.uv.x, 1.0 - i.uv.y)).r;
        float core = smoothstep(0.55, 0.95, m);
        float lum = dot(color.rgb, float3(0.3, 0.59, 0.11));
        float lo = lerp(0.04, 0.34, smoothstep(0.25, 0.7, lum));
        float3 c = lerp(color.rgb * 1.25, float3(1.0, 1.0, 1.0), core * 0.85);
        float alpha = clamp(smoothstep(lo, 0.62, m) * fade, 0.0, 0.97);
        return float4(enc_srgb(c) * alpha, alpha);
    }

    if (kind == 5 || kind == 6) {
        // Gaia sight / projector (gaia-runtime.mjs)
        float field = maskBicubic(i.uv, extra.xy);
        float edge = max(fwidth(field) * 0.6, 0.003);
        float core = smoothstep(0.03 - edge, 0.75 + edge, field);
        float feather = field * field;
        bool isProj = (kind == 6);
        float alpha = fade * (isProj ? feather * 0.22 : clamp(core * 0.8 + field * 0.12, 0.0, 0.94));
        float3 rad = isProj ? color.rgb * 0.65 : lerp(color.rgb * 1.35, float3(1.0, 1.0, 1.0), core * 0.16);
        return float4(enc_srgb(rad * alpha), alpha);
    }

    if (kind == 7) {
        // Primordium sight (primordium-runtime.mjs)
        // tex0 = reticle, tex1 = fire, tex2 = smoke, tex3 = flow
        float2 drift = tex3.Sample(wrapSampler, i.uv * 0.5 + float2(0.0, clock * 0.045)).rg * 2.0 - 1.0;
        float noise = tex2.Sample(wrapSampler, i.uv * float2(0.7, 2.0) + float2(0.0, -clock * 0.4)).r;
        float field = tex0.Sample(clampSampler, i.uv + drift * 0.004).r * (0.78 + 0.22 * noise);
        float alpha = clamp(smoothstep(0.015, 0.34, field) * i.col.a * fade, 0.0, 0.98);
        float peak = max(max(color.r, color.g), color.b);
        float3 hue = color.rgb / max(peak, 0.001);
        float3 hot = color.r > color.b ? float3(1.0, 0.48, 0.018) : float3(0.08, 0.65, 1.0);
        float3 rad = lerp(hue * 1.7, hot * 2.0, smoothstep(0.16, 0.7, field) * 0.72);
        return float4(enc_srgb(rad) * alpha, alpha);
    }

    return float4(0.0, 0.0, 0.0, 0.0);
}
)HLSL";


// reddot-glow-v2: glow-runtime.mjs composite (Pa): the glow layer (linear HDR, premultiplied by
// its translucent blend) is tone mapped with ueFilmic, sRGB encoded and blended One/1-a.
constexpr const char* kGlowComposite = R"HLSL(
cbuffer FxCB : register(b0) {
    row_major float4x4 mvp;
    float4 color;
    float4 params; // x = 1 when the target encodes sRGB itself
    float4 extra;
};
Texture2D layer : register(t0);

float4 vs_main(uint id : SV_VertexID) : SV_POSITION {
    float2 p = float2((id << 1) & 2, id & 2);
    return float4(p * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
}

float3 ueM(float3 r0, float3 r1, float3 r2, float3 v) { return float3(dot(r0, v), dot(r1, v), dot(r2, v)); }

float3 ueFilmic(float3 lin) {
    const float3 Y = float3(0.2722287, 0.6740818, 0.0536895);
    float3 ap1 = ueM(float3(0.6131915, 0.3395121, 0.0473663), float3(0.0702069, 0.9163358, 0.0134500), float3(0.0206189, 0.1095673, 0.8696067), max(lin, 0.0));
    float luma = dot(ap1, Y);
    float3 chroma = ap1 / max(luma, 1e-6);
    float cd = dot(chroma - 1.0, chroma - 1.0);
    float amt = (1.0 - exp2(-4.0 * cd)) * (1.0 - exp2(-4.0 * luma * luma));
    ap1 = lerp(ap1, ueM(float3(1.3704127, -0.3292913, -0.0636828), float3(-0.0834342, 1.0970910, -0.0108616), float3(-0.0257933, -0.0986256, 1.2036943), ap1), amt);
    ap1 = lerp(ap1, ueM(float3(0.9386394, 0.0, 0.0613606), float3(0.0, 0.8307941, 0.1692059), float3(0.0, 0.0, 1.0), ap1), 0.6);
    float3 ap0 = ueM(float3(0.6954522, 0.1406787, 0.1638691), float3(0.0447946, 0.8596711, 0.0955343), float3(-0.0055259, 0.0040252, 1.0015007), ap1);
    float mn = min(min(ap0.r, ap0.g), ap0.b), mx = max(max(ap0.r, ap0.g), ap0.b);
    float sat = (max(mx, 1e-10) - max(mn, 1e-10)) / max(mx, 1e-2);
    float chr = sqrt(max(ap0.b * (ap0.b - ap0.g) + ap0.g * (ap0.g - ap0.r) + ap0.r * (ap0.r - ap0.b), 0.0));
    float yc = (ap0.r + ap0.g + ap0.b + 1.75 * chr) / 3.0;
    float sx = (sat - 0.4) / 0.2, tt = max(1.0 - abs(0.5 * sx), 0.0);
    float s = 0.5 * (1.0 + sign(sx) * (1.0 - tt * tt));
    float gain = 0.05 * s;
    float glow = yc <= 0.0533333 ? gain : (yc >= 0.16 ? 0.0 : gain * (0.08 / yc - 0.5));
    ap0 *= 1.0 + glow;
    float hue = (ap0.r == ap0.g && ap0.g == ap0.b) ? 0.0 : degrees(atan2(1.7320508 * (ap0.g - ap0.b), 2.0 * ap0.r - ap0.g - ap0.b));
    if (hue < 0.0) hue += 360.0;
    float ch = hue > 180.0 ? hue - 360.0 : hue;
    float hw = smoothstep(0.0, 1.0, 1.0 - abs(2.0 * ch / 135.0)); hw *= hw;
    ap0.r += hw * s * (0.03 - ap0.r) * (1.0 - 0.82);
    float3 w = max(ueM(float3(1.4514393, -0.2365107, -0.2149286), float3(-0.0765538, 1.1762297, -0.0996759), float3(0.0083161, -0.0060324, 0.9977163), ap0), 0.0);
    w = lerp(dot(w, Y).xxx, w, 0.96);
    const float FS = 0.88, TS = 0.45, SS = 0.78, TM = -0.3902772, SM = 0.9016409, HM = -0.6061863, WC = 0.04;
    float3 L = log2(max(w, 1e-10)) * 0.30103;
    float3 st = FS * (L + SM);
    float3 toe = 2.0 * TS / (1.0 + exp((-2.0 * FS / TS) * (L - TM)));
    float3 sh = (1.0 + WC) - 2.0 * SS / (1.0 + exp((2.0 * FS / SS) * (L - HM)));
    toe = lerp(st, toe, float3(L < TM));
    sh = lerp(st, sh, float3(L > HM));
    float3 t = 1.0 - saturate((L - TM) / (HM - TM));
    t = (3.0 - 2.0 * t) * t * t;
    float3 tone = lerp(toe, sh, t);
    tone = max(lerp(dot(tone, Y).xxx, tone, 0.93), 0.0);
    ap1 = lerp(tone, ueM(float3(1.0653749, 0.0000014, -0.0653710), float3(-0.0000003, 1.2036635, -0.2036677), float3(0.0, 0.0, 0.9999996), tone), 0.6);
    return max(ueM(float3(1.7050515, -0.6217907, -0.0832584), float3(-0.1302571, 1.1408029, -0.0105485), float3(-0.0240033, -0.1289688, 1.1529717), ap1), 0.0);
}

float3 toSRGB(float3 c) {
    return lerp(c * 12.92, 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055, step(0.0031308, c));
}

float4 ps_main(float4 pos : SV_POSITION) : SV_TARGET {
    float4 c = layer.Load(int3(pos.xy, 0));
    float3 rgb = ueFilmic(c.rgb);
    // An sRGB target encodes on write; the web writes toSRGB(...) into an 8-bit buffer.
    return float4(params.x > 0.5 ? rgb : toSRGB(rgb), saturate(c.a));
}
)HLSL";

} // namespace

struct ReflexSight::Impl {
    bool ready{false};
    bool housing_visible{true};
    bool housing_only{};
    bool scope_print{};
    int overlay_bone{-1};
    glm::mat4 overlay_plane{1.f};
    float overlay_depth{};
    bool is_kuronami{false};
    std::vector<ReflexSight::HousingVertex> cpu_vertices;
    std::vector<ReflexSight::HousingGroup> body_groups;
    float mount_z_cm{0.f};
    std::string socket{"Reflex"};

    std::vector<Bone> bones;
    std::unordered_map<std::string, int> bone_index;
    std::unordered_map<std::string, AnimClip> clips;
    std::vector<TrackSample> kuronami_open_pose;

    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    std::vector<DeviceGroup> groups;
    std::vector<MaterialParams> materials;

    ComPtr<ID3D11VertexShader> dev_vs;
    ComPtr<ID3D11PixelShader> dev_ps;
    ComPtr<ID3D11InputLayout> dev_layout;
    ComPtr<ID3D11Buffer> dev_cb;

    ComPtr<ID3D11VertexShader> fx_vs;
    ComPtr<ID3D11PixelShader> fx_ps;
    ComPtr<ID3D11InputLayout> fx_layout;
    ComPtr<ID3D11Buffer> fx_cb;

    ComPtr<ID3D11SamplerState> wrap_sampler;
    ComPtr<ID3D11SamplerState> clamp_sampler;
    ComPtr<ID3D11BlendState> alpha_blend;
    ComPtr<ID3D11BlendState> premul_blend;
    ComPtr<ID3D11BlendState> additive_blend;
    // reddot-glow-v2: HDR glow layer (glow-runtime.mjs render target) and its composite.
    ComPtr<ID3D11VertexShader> comp_vs;
    ComPtr<ID3D11PixelShader> comp_ps;
    ComPtr<ID3D11Texture2D> glow_tex;
    ComPtr<ID3D11Texture2D> glow_resolved;
    ComPtr<ID3D11RenderTargetView> glow_rtv;
    ComPtr<ID3D11ShaderResourceView> glow_srv;
    UINT glow_w{}, glow_h{}, glow_samples{}, glow_quality{};
    ComPtr<ID3D11DepthStencilState> opaque_depth;
    ComPtr<ID3D11DepthStencilState> trans_depth;
    ComPtr<ID3D11RasterizerState> cull_none;
    ComPtr<ID3D11RasterizerState> cull_back;
    ComPtr<ID3D11RasterizerState> cull_front;

    std::unordered_map<std::string, FxMeshGpu> fx_meshes;
    std::vector<FxAttach> fx_attaches;
    std::array<ComPtr<ID3D11ShaderResourceView>, 6> reddot_tex;
    ComPtr<ID3D11ShaderResourceView> fx_tex0;
    ComPtr<ID3D11ShaderResourceView> fx_tex1;
    ComPtr<ID3D11ShaderResourceView> fx_tex2;
    ComPtr<ID3D11ShaderResourceView> fx_tex3;
    glm::vec2 gaia_mask_size{128.f, 512.f};
    float open_duration{0.25f};
    float close_duration{0.25f};
    float mystbloom_delay{0.15f};

    bool current_open{false};
    bool current_enabled{true};
    float current_open_at{-1.f};
    float current_time{0.f};

    void reset_bones()
    {
        for (auto& b : bones) {
            b.pos = b.bind_pos;
            b.rot = b.bind_rot;
        }
    }

    void sample_clip(const AnimClip& clip, float seconds)
    {
        if (clip.frames <= 0 || clip.tracks.empty()) return;
        const int last = clip.frames - 1;
        const float u_total = (last > 0 && clip.duration > 0.f)
            ? std::clamp(seconds, 0.f, clip.duration) / clip.duration * static_cast<float>(last)
            : 0.f;
        const int a = std::min(static_cast<int>(std::floor(u_total)), last);
        const int b = std::min(a + 1, last);
        const float t = u_total - static_cast<float>(a);
        for (std::size_t i = 0; i < bones.size(); ++i) {
            if (!clip.has_track[i]) continue;
            const auto& sa = clip.tracks[a][i];
            const auto& sb = clip.tracks[b][i];
            bones[i].pos = glm::mix(sa.pos, sb.pos, t);
            bones[i].rot = glm::normalize(glm::slerp(sa.rot, sb.rot, t));
        }
    }

    void update_world()
    {
        for (std::size_t i = 0; i < bones.size(); ++i) {
            const glm::mat4 local = glm::translate(glm::mat4{1}, bones[i].pos) *
                                    glm::mat4_cast(bones[i].rot);
            if (bones[i].parent < 0) {
                bones[i].world = local;
            } else {
                bones[i].world = bones[static_cast<std::size_t>(bones[i].parent)].world * local;
            }
        }
    }

    int find_bone(std::string_view name) const
    {
        const auto it = bone_index.find(std::string(name));
        return it == bone_index.end() ? -1 : it->second;
    }
};

ReflexSight::ReflexSight(ID3D11Device* device, const std::filesystem::path& root,
                         std::string_view id, std::string_view weapon_stem,
                         const std::filesystem::path& housing)
    : impl_(std::make_unique<Impl>())
{
    if (!device || !is_reflex_weapon(weapon_stem)) {
        return;
    }

    const auto layers = FileLayers::from_content(root);
    const std::string prime_v = prime_variant(id);
    const std::string rogue_v = rogue_variant(id);
    const std::string gaia_v = gaia_variant(id);
    const std::string kuro_v = kuronami_variant(id);
    const std::string myst_v = mystbloom_suffix(id);
    const auto* package = av::custom_skins::find(id);
    const auto sight_file = [&](const std::filesystem::path& name) {
        return package && !housing.empty() ? package->asset(std::filesystem::path("sight") / name) : housing / name;
    };
    const auto folder_spec = housing.empty() ? json{} : read_json(sight_file("sight.json"));
    const bool projected = !housing.empty() && folder_spec.contains("projection");
    const bool is_champions = (id == "champions-vandal" || id == "champions-vandal-mvp");
    const bool is_oni = (id == "oni-phantom");
    const bool is_evori = (id == "evori-vandal-pink");
    const bool is_primordium = (id == "primordium-vandal" || id == "primordium-vandal-cobalt");
    const bool local_body = !housing.empty() && !projected;
    impl_->housing_only = local_body;
    const bool is_custom_skin = local_body || !prime_v.empty() || !rogue_v.empty() || !gaia_v.empty() ||
                                !kuro_v.empty() || myst_v != "NONE" || is_champions ||
                                is_oni || is_evori || is_primordium || projected;

    if (id == "blastx-phantom") {
        impl_->mount_z_cm = 3.f;
    }

    // Load reddot.json + reddot.bin as baseline (and for its VFX reticle/rays).
    const auto reddot_json_path = layers.resolve("aim-ads/reflex/reddot.json");
    const auto reddot_bin_path = layers.resolve("aim-ads/reflex/reddot.bin");
    if (!local_body && (!reddot_json_path || !reddot_bin_path)) {
        return;
    }
    const json reddot_json = local_body ? json{} : read_json(*reddot_json_path);
    const auto reddot_bin = local_body ? std::vector<std::byte>{} : read_bytes(*reddot_bin_path);

    json device_json = reddot_json;
    std::vector<std::byte> device_bin = reddot_bin;

    auto resolve_vm = [&](const std::string& rel) {
        return layers.resolve("aim-viewmodel/" + rel);
    };

    if (!housing.empty()) {
        device_json = folder_spec;
        if (device_json.at("version") != 1) throw std::runtime_error("Unsupported sight version");
        device_bin = read_bytes(sight_file("sight.bin"));
    } else if (is_champions) {
        if (const auto jp = resolve_vm("champions-2021-reflex.json")) {
            device_json = read_json(*jp);
        }
    } else if (!prime_v.empty()) {
        if (const auto jp = resolve_vm("prime-reflex.json");
            const auto bp = resolve_vm("prime-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    } else if (!rogue_v.empty()) {
        if (const auto jp = resolve_vm("rogue-reflex.json");
            const auto bp = resolve_vm("rogue-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    } else if (is_evori) {
        if (const auto jp = resolve_vm("evori-reflex.json");
            const auto bp = resolve_vm("evori-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    } else if (is_oni) {
        if (const auto jp = resolve_vm("oni-reflex.json");
            const auto bp = resolve_vm("oni-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    } else if (myst_v != "NONE") {
        if (const auto jp = resolve_vm("mystbloom-reflex.json");
            const auto bp = resolve_vm("mystbloom-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    } else if (!gaia_v.empty()) {
        if (const auto jp = resolve_vm("gaia-reflex.json");
            const auto bp = resolve_vm("gaia-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    } else if (!kuro_v.empty()) {
        if (const auto jp = resolve_vm("kuronami-reflex.json");
            const auto bp = resolve_vm("kuronami-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
                impl_->is_kuronami = true;
            }
        }
    } else if (is_primordium) {
        if (const auto jp = resolve_vm("primordium-reflex.json");
            const auto bp = resolve_vm("primordium-reflex.mesh.bin")) {
            if (jp && bp) {
                device_json = read_json(*jp);
                device_bin = read_bytes(*bp);
            }
        }
    }

    // Visibility rule (1:1 with DXHU7cEs.js:32):
    // Custom reflex skins and default unskinned weapons show the reflex housing mesh;
    // other skins keep the housing hidden and render the holographic reticle.
    impl_->housing_visible = (is_custom_skin && !is_champions) || is_default_weapon_id(id);  // Champions gun mesh carries its own sight; the extra housing smeared over it.
    impl_->socket = device_json.value("socket", "Reflex");

    // Parse device skeleton.
    const auto& dev = device_json.at("device");
    const auto& skel = dev.at("bones");
    const auto& names = skel.at("names");
    const auto& parents = skel.at("parents");
    const auto& bt = skel.at("t");
    const auto& bq = skel.at("q");
    if (local_body && (!names.is_array() || names.empty() || names.size() > kMaxBones))
        throw std::runtime_error("Invalid sight bone count");
    impl_->bones.resize(names.size());
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto& b = impl_->bones[i];
        b.name = names.at(i).get<std::string>();
        b.parent = parents.at(i).get<int>();
        if (local_body && (b.parent < -1 || b.parent >= static_cast<int>(i)))
            throw std::runtime_error("Invalid sight parent");
        b.bind_pos = {bt.at(i * 3).get<float>(), bt.at(i * 3 + 1).get<float>(),
                      bt.at(i * 3 + 2).get<float>()};
        // JSON stores [x, y, z, w]; glm::quat is (w, x, y, z).
        b.bind_rot = glm::normalize(glm::quat{
            bq.at(i * 4 + 3).get<float>(), bq.at(i * 4).get<float>(),
            bq.at(i * 4 + 1).get<float>(), bq.at(i * 4 + 2).get<float>()});
        b.pos = b.bind_pos;
        b.rot = b.bind_rot;
        impl_->bone_index.emplace(b.name, static_cast<int>(i));
    }
    impl_->update_world();
    for (auto& b : impl_->bones) {
        b.inverse_bind = glm::inverse(b.world);
    }

    // Parse animations.
    if (device_json.contains("montages") && device_json.at("montages").is_object()) {
        const auto& m = device_json.at("montages");
        if (m.contains("open")) impl_->open_duration = m.at("open").value("duration", 0.25f);
        if (m.contains("close")) impl_->close_duration = m.at("close").value("duration", 0.25f);
    }
    if (device_json.contains("anims") && device_json.at("anims").is_object()) {
        for (const auto& [clip_name, clip_spec] : device_json.at("anims").items()) {
            AnimClip clip;
            clip.frames = clip_spec.value("frames", 0);
            clip.duration = clip_spec.value("duration", 0.25f);
            if (local_body && (clip.frames < 1 || clip.frames > 600 || clip.duration <= 0.f ||
                clip.duration > 20.f || (clip_name != "open" && clip_name != "openIdle" && clip_name != "close")))
                throw std::runtime_error("Invalid sight animation");
            clip.tracks.resize(static_cast<std::size_t>(clip.frames),
                               std::vector<TrackSample>(impl_->bones.size()));
            clip.has_track.assign(impl_->bones.size(), false);
            for (const auto& [bname, arr] : clip_spec.at("tracks").items()) {
                const int bi = impl_->find_bone(bname);
                if (bi < 0) continue;
                clip.has_track[static_cast<std::size_t>(bi)] = true;
                for (int f = 0; f < clip.frames; ++f) {
                    const std::size_t o = static_cast<std::size_t>(f) * 7;
                    clip.tracks[static_cast<std::size_t>(f)][static_cast<std::size_t>(bi)] = {
                        {arr.at(o).get<float>(), arr.at(o + 1).get<float>(), arr.at(o + 2).get<float>()},
                        glm::normalize(glm::quat{arr.at(o + 6).get<float>(), arr.at(o + 3).get<float>(),
                                                 arr.at(o + 4).get<float>(), arr.at(o + 5).get<float>()})};
                }
            }
            impl_->clips.emplace(clip_name, std::move(clip));
        }
    }
    if (local_body) {
        if (impl_->clips.contains("open")) impl_->open_duration = impl_->clips.at("open").duration;
        if (impl_->clips.contains("close")) impl_->close_duration = impl_->clips.at("close").duration;
    }
    if (impl_->is_kuronami && device_json.contains("openPose")) {
        const auto& op = device_json.at("openPose");
        impl_->kuronami_open_pose.resize(impl_->bones.size());
        for (std::size_t i = 0; i < impl_->bones.size() && i < op.size(); ++i) {
            const auto& row = op.at(i);
            impl_->kuronami_open_pose[i] = {
                {row.at(0).get<float>(), row.at(1).get<float>(), row.at(2).get<float>()},
                glm::normalize(glm::quat{row.at(6).get<float>(), row.at(3).get<float>(),
                                         row.at(4).get<float>(), row.at(5).get<float>()})};
        }
    }

    // Parse device mesh.
    const std::size_t vcount = dev.at("vertices").get<std::size_t>();
    const std::size_t icount = dev.at("indices").get<std::size_t>();
    const auto& offs = dev.at("offsets");
    const std::size_t pos_off = offs.at("pos").get<std::size_t>();
    const std::size_t nrm_off = offs.at("nrm").get<std::size_t>();
    const std::size_t uv_off = offs.at("uv").get<std::size_t>();
    const std::size_t bone_off = offs.at("bone").get<std::size_t>();
    const std::size_t idx_off = offs.at("idx").get<std::size_t>();

    if (local_body) {
        const auto fits = [&](std::size_t off, std::size_t bytes) {
            return off <= device_bin.size() && bytes <= device_bin.size() - off;
        };
        if (!vcount || vcount > 65536 || !icount || icount > 3000000 || icount % 3 ||
            !fits(pos_off, vcount * 12) || !fits(nrm_off, vcount * 12) ||
            !fits(uv_off, vcount * 8) || !fits(bone_off, vcount) || !fits(idx_off, icount * 2))
            throw std::runtime_error("Invalid sight mesh ranges");
    }
    std::vector<DeviceVertex> verts(vcount);
    for (std::size_t i = 0; i < vcount; ++i) {
        std::memcpy(&verts[i].position, device_bin.data() + pos_off + i * 12, 12);
        std::memcpy(&verts[i].normal, device_bin.data() + nrm_off + i * 12, 12);
        std::memcpy(&verts[i].uv, device_bin.data() + uv_off + i * 8, 8);
        verts[i].bone = static_cast<std::uint8_t>(device_bin[bone_off + i]);
        if (local_body && verts[i].bone >= names.size()) throw std::runtime_error("Invalid sight joint");
    }
    std::vector<std::uint16_t> indices(icount);
    std::memcpy(indices.data(), device_bin.data() + idx_off, icount * 2);
    if (local_body && *std::max_element(indices.begin(), indices.end()) >= vcount)
        throw std::runtime_error("Invalid sight index");

    // Optional full-color artwork for folder sights. Keep the original mask as fallback.
    MaterialParams overlay;
    if (local_body && vcount <= 65532 && impl_->find_bone("ScopeTarget") >= 0) {
        try {
            const auto art = sight_file("overlay.png");
            if (std::filesystem::is_regular_file(art)) {
                overlay.pbr = {.265f, .265f, 0.f, 0.f};
                const auto config = sight_file("overlay.json");
                if (std::filesystem::is_regular_file(config)) {
                    const auto spec = read_json(config);
                    const auto tint = spec.value("tint", std::vector<float>{1,1,1});
                    if (tint.size() != 3) throw std::runtime_error("Invalid overlay tint");
                    for (int j=0;j<3;++j) {
                        if (!(tint[j]>=0.f && tint[j]<=1.f)) throw std::runtime_error("Invalid overlay channel");
                        overlay.base_color[j]=tint[j];
                    }
                    overlay.pbr.x=spec.value("width", .265f);
                    overlay.pbr.y=spec.value("height", overlay.pbr.x);
                    if (!(overlay.pbr.x>0 && overlay.pbr.x<=2 && overlay.pbr.y>0 && overlay.pbr.y<=2))
                        throw std::runtime_error("Invalid overlay size");
                }
                overlay.color=upload_texture(device,read_bytes(art),"overlay.png",assets::ImageUsage::color);
            }
        } catch (const std::exception& e) {
            av::log(LogLevel::warning, std::string("Ignoring optional sight overlay: ")+e.what());
        }
    }
    impl_->cpu_vertices.reserve(verts.size());
    for (const auto& v : verts) {
        impl_->cpu_vertices.push_back({v.position, v.normal, v.uv, v.bone});
    }
    if (overlay.color) {
        for (glm::vec2 v : {glm::vec2{-1,1}, {1,1}, {1,-1}, {-1,-1}})
            verts.push_back({{v.x,v.y,0}, {0,0,1}, {.5f+.5f*v.x,.5f-.5f*v.y}, 0});
        for (int i : {0,1,2,0,2,3}) indices.push_back(static_cast<std::uint16_t>(vcount+i));
    }
    D3D11_BUFFER_DESC vbd{static_cast<UINT>(verts.size() * sizeof(DeviceVertex)),
                          D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA vsd{verts.data(), 0, 0};
    device->CreateBuffer(&vbd, &vsd, &impl_->vb);

    D3D11_BUFFER_DESC ibd{static_cast<UINT>(indices.size() * sizeof(std::uint16_t)),
                          D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA isd{indices.data(), 0, 0};
    device->CreateBuffer(&ibd, &isd, &impl_->ib);

    // Setup device materials.
    const auto white_srgb = solid_texture(device, {255, 255, 255, 255}, true);
    const auto white_lin = solid_texture(device, {255, 255, 255, 255}, false);
    const auto black_srgb = solid_texture(device, {0, 0, 0, 255}, true);

    auto load_vm_tex = [&](const std::string& file, assets::ImageUsage usage) {
        if (const auto p = resolve_vm(file)) {
            return upload_texture(device, read_bytes(*p), file, usage);
        }
        return ComPtr<ID3D11ShaderResourceView>{};
    };

    ComPtr<ID3D11ShaderResourceView> body_color = white_srgb;
    ComPtr<ID3D11ShaderResourceView> body_normal;
    ComPtr<ID3D11ShaderResourceView> body_orm;
    ComPtr<ID3D11ShaderResourceView> body_emissive = black_srgb;
    bool has_orm = false;
    bool has_emissive = false;
    bool albedo_lift = !is_custom_skin;
    glm::vec4 body_emissive_factor{0, 0, 0, 0};
    float body_rough = 0.52f;
    float body_metal = 0.15f;
    float body_env = 1.f;

    if (local_body) {
        const auto map = [&](const char* name, assets::ImageUsage usage) {
            return upload_texture(device, read_bytes(sight_file(name)), name, usage);
        };
        body_color = map("color.png", assets::ImageUsage::color);
        if (!body_color) throw std::runtime_error("Invalid sight texture");
        if (std::filesystem::exists(sight_file("normal.png")))
            body_normal = map("normal.png", assets::ImageUsage::linear);
        if (std::filesystem::exists(sight_file("orm.png")))
            body_orm = map("orm.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        if (has_orm) body_rough = body_metal = 1.f;
    } else if (!is_custom_skin && dev.contains("texture")) {
        const auto& t = dev.at("texture");
        const std::size_t toff = t.at("offset").get<std::size_t>();
        const std::size_t tlen = t.at("byteLength").get<std::size_t>();
        const std::string mime = t.value("mime", "image/avif");
        if (toff + tlen <= device_bin.size()) {
            if (auto srv = upload_texture(device, std::span(device_bin).subspan(toff, tlen),
                                          mime, assets::ImageUsage::color)) {
                body_color = srv;
            }
        }
    } else if (is_champions) {
        if (auto srv = load_vm_tex("champions-2021-reflex-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex("champions-2021-reflex-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex("champions-2021-reflex-orm.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        body_rough = 1.f;
        body_metal = 1.f;
        body_env = 0.45f;
    } else if (!prime_v.empty()) {
        const std::string stem = "prime-reflex-" + prime_v;
        if (auto srv = load_vm_tex(stem + "-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex(stem + "-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex(stem + "-orm.png", assets::ImageUsage::linear);
        body_emissive = load_vm_tex(stem + "-emissive.png", assets::ImageUsage::color);
        has_orm = static_cast<bool>(body_orm);
        has_emissive = static_cast<bool>(body_emissive);
        body_rough = 1.f;
        body_metal = 1.f;
        const auto& v = device_json.at("variants").at(prime_v).at("bodyEmissive");
        body_emissive_factor = {v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>(), 1.f};
    } else if (!rogue_v.empty()) {
        const std::string stem = "rogue-reflex-" + rogue_v;
        if (auto srv = load_vm_tex(stem + "-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex(stem + "-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex(stem + "-orm.png", assets::ImageUsage::linear);
        body_emissive = load_vm_tex(stem + "-emissive.png", assets::ImageUsage::color);
        has_orm = static_cast<bool>(body_orm);
        has_emissive = static_cast<bool>(body_emissive);
        body_rough = 1.f;
        body_metal = 1.f;
        const auto& v = device_json.at("variants").at(rogue_v).at("bodyEmissive");
        body_emissive_factor = {v.at(0).get<float>(), v.at(1).get<float>(), v.at(2).get<float>(), 1.f};
    } else if (projected) {
        const auto texture = [&](const char* file, assets::ImageUsage usage) {
            return upload_texture(device, read_bytes(sight_file(file)), file, usage);
        };
        body_color = texture("color.png", assets::ImageUsage::color);
        body_normal = texture("normal.png", assets::ImageUsage::linear);
        body_orm = upload_texture(device, read_bytes(sight_file("orm.png")),
            "orm.png", assets::ImageUsage::linear,
            read_bytes(sight_file("ao.png")));
        has_orm = static_cast<bool>(body_orm);
        body_rough = 1.f;
        body_metal = 1.f;
    } else if (is_evori) {
        if (auto srv = load_vm_tex("evori-reflex-pink-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex("evori-reflex-pink-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex("evori-reflex-pink-orm.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        body_emissive = body_color;
        has_emissive = true;
        body_rough = 1.f;
        body_metal = 0.25f;
        body_env = 1.4f;
        body_emissive_factor = {0.28f, 0.24f, 0.22f, 1.f};
    } else if (is_oni || myst_v != "NONE") {
        const std::string tex = is_oni ? "oni-reflex" : ("mystbloom-reflex" + myst_v);
        if (auto srv = load_vm_tex(tex + "-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex(tex + "-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex(tex + "-orm.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        if (myst_v != "NONE") {
            body_emissive = load_vm_tex(tex + "-emissive.png", assets::ImageUsage::color);
            has_emissive = static_cast<bool>(body_emissive);
            body_emissive_factor = {1.2f, 1.2f, 1.2f, 1.f};
        }
        body_rough = 0.8f;
        body_metal = 0.3f;
    } else if (!gaia_v.empty()) {
        const std::string stem = "gaia-reflex-" + gaia_v;
        if (auto srv = load_vm_tex(stem + "-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex(stem + "-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex(stem + "-orm.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        body_emissive = body_color;
        has_emissive = true;
        body_rough = 0.35f;
        body_metal = 0.2f;
        body_emissive_factor = {0.55f, 0.55f, 0.55f, 1.f};
    } else if (!kuro_v.empty()) {
        const std::string stem = "kuronami-reflex-" + kuro_v;
        if (auto srv = load_vm_tex(stem + "-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex(stem + "-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex(stem + "-orm.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        body_rough = 0.52f;
        body_metal = 1.f;
    } else if (is_primordium) {
        const std::string pvar = (id == "primordium-vandal-cobalt") ? "cobalt" : "base";
        const std::string stem = "primordium-reflex-" + pvar;
        if (auto srv = load_vm_tex(stem + "-color.png", assets::ImageUsage::color)) body_color = srv;
        body_normal = load_vm_tex(stem + "-normal.png", assets::ImageUsage::linear);
        body_orm = load_vm_tex(stem + "-orm.png", assets::ImageUsage::linear);
        body_emissive = load_vm_tex(stem + "-emissive.png", assets::ImageUsage::linear);
        has_orm = static_cast<bool>(body_orm);
        has_emissive = static_cast<bool>(body_emissive);
        body_rough = 1.f;
        body_metal = 1.f;
        const auto& em = device_json.at("variants").at(pvar).at("emission");
        body_emissive_factor = {em.at(0).get<float>(), em.at(1).get<float>(), em.at(2).get<float>(), 1.f};
    }

    MaterialParams body_mat;
    body_mat.pbr = {body_rough, body_metal, body_env, has_orm ? 1.f : 0.f};
    body_mat.emissive = body_emissive_factor;
    body_mat.flags = {0.f, body_normal ? 1.f : 0.f, has_emissive ? 1.f : 0.f, albedo_lift ? 1.f : 0.f};
    body_mat.color = body_color;
    body_mat.normal = body_normal ? body_normal : white_lin;
    body_mat.orm = body_orm ? body_orm : white_lin;
    body_mat.emissive_map = body_emissive ? body_emissive : black_srgb;

    MaterialParams tritium_mat = body_mat;
    tritium_mat.flags.x = 1.f;
    if (projected) tritium_mat.flags.w = 2.f;
    if (device_json.contains("tritium") && device_json.at("tritium").is_object()) {
        const auto& tr = device_json.at("tritium");
        const auto& ca = tr.at("colorA");
        const auto& cb = tr.at("colorB");
        tritium_mat.tritium_a = {ca.at(0).get<float>(), ca.at(1).get<float>(), ca.at(2).get<float>(),
                                 tr.value("fresnelExponent", 3.f)};
        tritium_mat.tritium_b = {cb.at(0).get<float>(), cb.at(1).get<float>(), cb.at(2).get<float>(),
                                 tr.value("fresnelBase", 0.04f)};
        tritium_mat.two_sided = tr.value("twoSided", true);
    }

    for (const auto& g : dev.at("groups")) {
        DeviceGroup dg;
        dg.start = g.at("start").get<std::uint32_t>();
        dg.count = g.at("count").get<std::uint32_t>();
        const std::string mat_name = g.value("material", "body");
        const std::string role_name = g.value("role", "");
        if (local_body && (dg.start >= icount || !dg.count || dg.count % 3 ||
            dg.count > icount - dg.start || mat_name != "body" || (!role_name.empty() && role_name != "body" && role_name != "scope")))
            throw std::runtime_error("Invalid sight group");
        MaterialParams mp = body_mat;
        if (local_body && role_name == "scope") {
            if (overlay.color) continue;
            dg.role = DeviceGroup::Role::scope;
            if (impl_->scope_print) throw std::runtime_error("Duplicate scope group");
            mp.color = upload_texture(device, read_bytes(sight_file("scope.png")), "scope.png", assets::ImageUsage::linear);
            if (!mp.color) throw std::runtime_error("Invalid scope mask");
            mp.base_color = {0.67f, 0.87f, 0.68f, 0.94f};
            mp.flags.x = 5.f;
            mp.two_sided = mp.transparent = true;
            impl_->scope_print = true;
        } else if (role_name == "glass") {
            dg.role = DeviceGroup::Role::glass;
            const auto& gt = device_json.at("glassTint");
            mp.base_color = {gt.at(0).get<float>(), gt.at(1).get<float>(), gt.at(2).get<float>(), 0.35f};
            mp.flags.x = 2.f;
            mp.transparent = true;
        } else if (role_name == "emissive") {
            dg.role = DeviceGroup::Role::emissive;
            const auto& inn = device_json.at("variants").at(prime_v).at("inner");
            mp.emissive = {inn.at(0).get<float>() * 3.f, inn.at(1).get<float>() * 3.f,
                           inn.at(2).get<float>() * 3.f, 1.f};
            mp.flags.x = 3.f;
        } else if (mat_name == "tritium") {
            dg.role = DeviceGroup::Role::tritium;
            mp = tritium_mat;
        } else if (mat_name == "lens") {
            dg.role = DeviceGroup::Role::lens;
            const auto& lc = device_json.at("variants").at(kuro_v).at("lensColor");
            mp.base_color = {lc.at(0).get<float>(), lc.at(1).get<float>(), lc.at(2).get<float>(), 1.f};
            mp.pbr = {0.35f, 0.1f, 1.f, 0.f};
            mp.flags.x = 4.f;
        }
        dg.material_index = static_cast<int>(impl_->materials.size());
        if (dg.role == DeviceGroup::Role::body) {
            ReflexSight::HousingGroup hg;
            hg.start = dg.start;
            hg.count = dg.count;
            hg.color = mp.color.Get();
            hg.normal = body_normal ? mp.normal.Get() : nullptr;
            hg.orm = mp.orm.Get();
            hg.emissive = has_emissive ? mp.emissive_map.Get() : nullptr;
            hg.roughness = mp.pbr.x;
            hg.metalness = mp.pbr.y;
            hg.env_intensity = mp.pbr.z;
            hg.emissive_color = glm::vec3(mp.emissive);
            impl_->body_groups.push_back(hg);
        }
        impl_->materials.push_back(std::move(mp));
        impl_->groups.push_back(dg);
    }

    if (overlay.color) {
        overlay.flags.x=6.f;
        overlay.transparent=overlay.two_sided=true;
        impl_->groups.push_back({static_cast<std::uint32_t>(icount),6,DeviceGroup::Role::overlay,
                                 static_cast<int>(impl_->materials.size())});
        impl_->materials.push_back(std::move(overlay));
        impl_->scope_print=true;
    }

    // The main viewmodel pass already draws the lit body. No FX resources are needed.
    if (local_body) {
        if (!impl_->vb || !impl_->ib || impl_->body_groups.empty())
            throw std::runtime_error("Empty sight housing");
        if (!impl_->scope_print) {
            impl_->ready = true;
            return;
        }
    }

    // Compile shaders & pipeline states.
    const auto dvs_blob = compile_hlsl(kDeviceShader, "vs_main", "vs_5_0");
    const auto dps_blob = compile_hlsl(kDeviceShader, "ps_main", "ps_5_0");
    device->CreateVertexShader(dvs_blob->GetBufferPointer(), dvs_blob->GetBufferSize(), nullptr, &impl_->dev_vs);
    device->CreatePixelShader(dps_blob->GetBufferPointer(), dps_blob->GetBufferSize(), nullptr, &impl_->dev_ps);
    const std::array<D3D11_INPUT_ELEMENT_DESC, 4> dev_layout_desc{{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(DeviceVertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(DeviceVertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(DeviceVertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R32_UINT, 0, offsetof(DeviceVertex, bone), D3D11_INPUT_PER_VERTEX_DATA, 0},
    }};
    device->CreateInputLayout(dev_layout_desc.data(), static_cast<UINT>(dev_layout_desc.size()),
                              dvs_blob->GetBufferPointer(), dvs_blob->GetBufferSize(), &impl_->dev_layout);
    D3D11_BUFFER_DESC dcb{sizeof(DeviceConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&dcb, nullptr, &impl_->dev_cb);

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_ANISOTROPIC;
    sd.MaxAnisotropy = 8;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &impl_->wrap_sampler);
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    device->CreateSamplerState(&sd, &impl_->clamp_sampler);

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bd, &impl_->alpha_blend);

    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    device->CreateBlendState(&bd, &impl_->premul_blend);

    bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    device->CreateBlendState(&bd, &impl_->additive_blend);

    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    device->CreateDepthStencilState(&dd, &impl_->opaque_depth);
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    device->CreateDepthStencilState(&dd, &impl_->trans_depth);

    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.MultisampleEnable = TRUE;
    device->CreateRasterizerState(&rd, &impl_->cull_none);
    rd.CullMode = D3D11_CULL_BACK;
    rd.FrontCounterClockwise = TRUE;
    device->CreateRasterizerState(&rd, &impl_->cull_back);
    rd.CullMode = D3D11_CULL_FRONT;
    device->CreateRasterizerState(&rd, &impl_->cull_front);

    if (local_body) {
        impl_->ready = true;
        return;
    }

    const auto fvs_blob = compile_hlsl(kFxShader, "vs_main", "vs_5_0");
    const auto fps_blob = compile_hlsl(kFxShader, "ps_main", "ps_5_0");
    device->CreateVertexShader(fvs_blob->GetBufferPointer(), fvs_blob->GetBufferSize(), nullptr, &impl_->fx_vs);
    device->CreatePixelShader(fps_blob->GetBufferPointer(), fps_blob->GetBufferSize(), nullptr, &impl_->fx_ps);
    const auto cvs_blob = compile_hlsl(kGlowComposite, "vs_main", "vs_5_0");
    const auto cps_blob = compile_hlsl(kGlowComposite, "ps_main", "ps_5_0");
    device->CreateVertexShader(cvs_blob->GetBufferPointer(), cvs_blob->GetBufferSize(), nullptr, &impl_->comp_vs);
    device->CreatePixelShader(cps_blob->GetBufferPointer(), cps_blob->GetBufferSize(), nullptr, &impl_->comp_ps);
    const std::array<D3D11_INPUT_ELEMENT_DESC, 4> fx_layout_desc{{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FxVertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(FxVertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(FxVertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(FxVertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
    }};
    device->CreateInputLayout(fx_layout_desc.data(), static_cast<UINT>(fx_layout_desc.size()),
                              fvs_blob->GetBufferPointer(), fvs_blob->GetBufferSize(), &impl_->fx_layout);
    D3D11_BUFFER_DESC fcb{sizeof(FxConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&fcb, nullptr, &impl_->fx_cb);

    // Helper to build a quad mesh in cm.
    auto make_quad = [&](const std::string& key, float w, float h) {
        const float hw = w * 0.5f, hh = h * 0.5f;
        const std::array<FxVertex, 4> qv{{
            {{-hw, -hh, 0.f}, {0, 0, 1}, {0, 1}, {1, 1, 1, 1}},
            {{ hw, -hh, 0.f}, {0, 0, 1}, {1, 1}, {1, 1, 1, 1}},
            {{ hw,  hh, 0.f}, {0, 0, 1}, {1, 0}, {1, 1, 1, 1}},
            {{-hw,  hh, 0.f}, {0, 0, 1}, {0, 0}, {1, 1, 1, 1}},
        }};
        const std::array<std::uint16_t, 6> qi{{0, 1, 2, 0, 2, 3}};
        FxMeshGpu gpu;
        D3D11_BUFFER_DESC qvb{sizeof(qv), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA qvsd{qv.data(), 0, 0};
        device->CreateBuffer(&qvb, &qvsd, &gpu.vb);
        D3D11_BUFFER_DESC qib{sizeof(qi), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA qisd{qi.data(), 0, 0};
        device->CreateBuffer(&qib, &qisd, &gpu.ib);
        gpu.index_count = 6;
        impl_->fx_meshes.emplace(key, std::move(gpu));
    };

    auto make_json_mesh = [&](const std::string& key, const json& spec) {
        const auto& pos = spec.at("position");
        const auto& uv = spec.at("uv");
        const auto& idx = spec.at("index");
        const bool has_col = spec.contains("color");
        const auto& col = has_col ? spec.at("color") : json::array();
        float peak = 1.f;
        if (has_col) {
            for (const auto& c : col) peak = std::max(peak, c.get<float>());
        }
        const float inv_peak = peak > 1.f ? 1.f / 255.f : 1.f;
        const std::size_t n = pos.size() / 3;
        std::vector<FxVertex> fv(n);
        for (std::size_t i = 0; i < n; ++i) {
            fv[i].position = {pos.at(i * 3).get<float>(), pos.at(i * 3 + 1).get<float>(),
                              pos.at(i * 3 + 2).get<float>()};
            fv[i].normal = {0, 0, 1};
            fv[i].uv = {uv.at(i * 2).get<float>(), uv.at(i * 2 + 1).get<float>()};
            fv[i].color = has_col
                ? glm::vec4{col.at(i * 4).get<float>() * inv_peak, col.at(i * 4 + 1).get<float>() * inv_peak,
                            col.at(i * 4 + 2).get<float>() * inv_peak, col.at(i * 4 + 3).get<float>() * inv_peak}
                : glm::vec4{1, 1, 1, 1};
        }
        std::vector<std::uint16_t> fi(idx.size());
        for (std::size_t i = 0; i < idx.size(); ++i) fi[i] = idx.at(i).get<std::uint16_t>();
        FxMeshGpu gpu;
        D3D11_BUFFER_DESC fvb{static_cast<UINT>(fv.size() * sizeof(FxVertex)),
                              D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA fvsd{fv.data(), 0, 0};
        device->CreateBuffer(&fvb, &fvsd, &gpu.vb);
        D3D11_BUFFER_DESC fib{static_cast<UINT>(fi.size() * sizeof(std::uint16_t)),
                              D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
        D3D11_SUBRESOURCE_DATA fisd{fi.data(), 0, 0};
        device->CreateBuffer(&fib, &fisd, &gpu.ib);
        gpu.index_count = static_cast<UINT>(fi.size());
        impl_->fx_meshes.emplace(key, std::move(gpu));
    };

    // Setup skin-specific or standard reddot reticle/VFX.
    const auto reticle_path = sight_file("reticle.png");
    if (projected && std::filesystem::is_regular_file(reticle_path)) {
        impl_->fx_tex0 = upload_texture(device, read_bytes(reticle_path), "reticle.png", assets::ImageUsage::linear);
        make_quad("projected_reticle",2.f,2.f);
        FxAttach a;
        a.bone = impl_->find_bone("Lens");
        const auto& projection_spec = device_json.at("projection");
        a.projection_size = {projection_spec.at("width").get<float>(), projection_spec.at("height").get<float>()};
        a.projection_delay = projection_spec.at("delay").get<float>();
        a.projection_rate = projection_spec.at("rate").get<float>();
        a.kind = FxAttach::Kind::projected_reticle;
        a.mesh_key = "projected_reticle";
        a.additive = true;
        impl_->fx_attaches.push_back(std::move(a));
    } else if (!kuro_v.empty()) {
        impl_->fx_tex0 = load_vm_tex("kuronami-reflex-reticle.png", assets::ImageUsage::linear);
        const auto& r = device_json.at("reticle");
        const auto& rc = device_json.at("variants").at(kuro_v).at("reticleColor");
        make_quad("kuro", r.at("width").get<float>(), r.at("height").get<float>());
        FxAttach a;
        a.bone = impl_->find_bone("Lens");
        a.local = glm::translate(glm::mat4{1}, {0.f, r.value("offsetY", 0.f), 0.f});
        a.kind = FxAttach::Kind::kuronami_reticle;
        a.color = {rc.at(0).get<float>(), rc.at(1).get<float>(), rc.at(2).get<float>(), 1.f};
        a.mesh_key = "kuro";
        impl_->fx_attaches.push_back(std::move(a));
    } else if (myst_v != "NONE") {
        impl_->fx_tex0 = load_vm_tex("mystbloom-ads-ring.png", assets::ImageUsage::linear);
        make_quad("myst", 4.55f, 4.55f);
        static const std::unordered_map<std::string, glm::vec3> myst_colors{
            {"", {1.f, 0.783f, 0.35f}},
            {"-blue", {0.35f, 1.f, 0.892f}},
            {"-orange", {1.f, 0.3625f, 0.15f}},
            {"-purple", {0.15f, 0.15f, 1.f}},
        };
        const glm::vec3 c = myst_colors.at(myst_v);
        FxAttach a;
        a.bone = impl_->find_bone("Lens");
        a.kind = FxAttach::Kind::mystbloom_ring;
        a.delay = 0.15f;
        a.color = {c, 1.f};
        a.mesh_key = "myst";
        impl_->fx_attaches.push_back(std::move(a));
    } else if (!gaia_v.empty()) {
        impl_->fx_tex0 = load_vm_tex("gaia-reflex-projector.png", assets::ImageUsage::linear);
        const auto& fx = device_json.at("effects");
        make_json_mesh("sight", fx.at("sight"));
        make_json_mesh("projector", fx.at("projector"));
        const auto& var = device_json.at("variants").at(gaia_v);
        const auto& attaches = fx.at("attach");
        for (std::size_t i = 0; i < attaches.size(); ++i) {
            const auto& at = attaches.at(i);
            const auto& r = at.at("rotation");
            const bool is_proj = i > 0;
            const auto& c = var.at(is_proj ? "projectorColor" : "color");
            const float peak = std::max({c.at(0).get<float>(), c.at(1).get<float>(), c.at(2).get<float>(), 1e-4f});
            FxAttach a;
            a.bone = impl_->find_bone(at.at("bone").get<std::string>());
            a.local = ue_attach_matrix({0, 0, 0}, {r.at("Roll").get<float>(), r.at("Pitch").get<float>(), r.at("Yaw").get<float>()});
            a.kind = is_proj ? FxAttach::Kind::gaia_projector : FxAttach::Kind::gaia_sight;
            a.color = {c.at(0).get<float>() / peak, c.at(1).get<float>() / peak, c.at(2).get<float>() / peak, 1.f};
            a.mesh_key = is_proj ? "projector" : "sight";
            a.additive = is_proj;
            impl_->fx_attaches.push_back(std::move(a));
        }
    } else if (is_primordium) {
        const std::string pvar = (id == "primordium-vandal-cobalt") ? "cobalt" : "base";
        impl_->fx_tex0 = load_vm_tex("primordium-reflex-reticle.png", assets::ImageUsage::linear);
        impl_->fx_tex1 = load_vm_tex("primordium-reflex-fire.png", assets::ImageUsage::color);
        impl_->fx_tex2 = load_vm_tex("primordium-reflex-smoke.png", assets::ImageUsage::color);
        impl_->fx_tex3 = load_vm_tex("primordium-reflex-flow.png", assets::ImageUsage::color);
        const auto& fx = device_json.at("effects");
        for (const auto& attach : device_json.at("variants").at(pvar).at("attach")) {
            if (attach.value("bone", "") != "Lens") continue;
            const auto& r = attach.at("rotation");
            const auto& loc = attach.value("location", json::object());
            const glm::mat4 group_m = ue_attach_matrix(
                {loc.value("X", 0.f), loc.value("Y", 0.f), loc.value("Z", 0.f)},
                {r.at("Roll").get<float>(), r.at("Pitch").get<float>(), r.at("Yaw").get<float>()});
            for (const auto& spec : attach.at("emitters")) {
                const std::string mkey = spec.at("mesh").get<std::string>();
                if (!impl_->fx_meshes.contains(mkey) && fx.contains(mkey)) {
                    make_json_mesh(mkey, fx.at(mkey));
                }
                const auto& sloc = spec.at("location");
                const auto& sorig = spec.at("origin");
                const auto& srot = spec.at("meshRotation");
                const auto& ssize = spec.at("size");
                const auto& scol = spec.at("color");
                FxAttach a;
                a.bone = impl_->find_bone("Lens");
                a.local = group_m * ue_attach_matrix(
                    {sloc.at(0).get<float>() + sorig.value("X", 0.f),
                     sloc.at(1).get<float>() + sorig.value("Y", 0.f),
                     sloc.at(2).get<float>() + sorig.value("Z", 0.f)},
                    {srot.at(0).get<float>() * 360.f, srot.at(1).get<float>() * 360.f,
                     srot.at(2).get<float>() * 360.f},
                    {ssize.at(0).get<float>(), ssize.at(1).get<float>(), ssize.at(2).get<float>()});
                a.kind = FxAttach::Kind::primordium_sight;
                a.delay = spec.value("delay", 0.f);
                a.color = {scol.at(0).get<float>(), scol.at(1).get<float>(), scol.at(2).get<float>(), 1.f};
                a.mesh_key = mkey;
                impl_->fx_attaches.push_back(std::move(a));
            }
        }
    } else {
        // Standard reddot.json VFX (default weapons, unskinned/other skins, prime, rogue, evori, oni, champions).
        const auto& vfx = reddot_json.at("vfx");
        const auto& imgs = vfx.at("images");
        for (std::size_t i = 0; i < imgs.size() && i < 6; ++i) {
            const auto& img = imgs.at(i);
            const std::size_t off = img.at("offset").get<std::size_t>();
            const std::size_t len = img.at("byteLength").get<std::size_t>();
            if (off + len <= reddot_bin.size()) {
                impl_->reddot_tex[i] = upload_texture(
                    device, std::span(reddot_bin).subspan(off, len),
                    img.value("mime", "image/webp"),
                    img.value("srgb", true) ? assets::ImageUsage::color : assets::ImageUsage::linear);
            }
        }
        for (const auto& [mkey, mspec] : vfx.at("meshes").items()) {
            const std::size_t vn = mspec.at("vertices").get<std::size_t>();
            const std::size_t in = mspec.at("indices").get<std::size_t>();
            const int uvc = mspec.at("uvChannels").get<int>();
            const bool has_col = mspec.at("hasColors").get<bool>();
            std::size_t cur = mspec.at("offset").get<std::size_t>();
            const auto take_floats = [&](std::size_t count) {
                const float* ptr = reinterpret_cast<const float*>(reddot_bin.data() + cur);
                cur += count * 4;
                return ptr;
            };
            const float* p_pos = take_floats(vn * 3);
            const float* p_tan = take_floats(vn * 4);
            (void)p_tan;
            const float* p_nrm = take_floats(vn * 3);
            const float* p_uv0 = nullptr;
            for (int c = 0; c < uvc; ++c) {
                const float* p_uv = take_floats(vn * 2);
                if (c == 0) p_uv0 = p_uv;
            }
            const float* p_col = has_col ? take_floats(vn * 4) : nullptr;
            const std::uint32_t* p_idx32 = reinterpret_cast<const std::uint32_t*>(reddot_bin.data() + cur);

            std::vector<FxVertex> fv(vn);
            for (std::size_t i = 0; i < vn; ++i) {
                fv[i].position = {p_pos[i * 3], p_pos[i * 3 + 1], p_pos[i * 3 + 2]};
                fv[i].normal = {p_nrm[i * 3], p_nrm[i * 3 + 1], p_nrm[i * 3 + 2]};
                fv[i].uv = p_uv0 ? glm::vec2{p_uv0[i * 2], p_uv0[i * 2 + 1]} : glm::vec2{0.f};
                fv[i].color = p_col
                    ? glm::vec4{p_col[i * 4], p_col[i * 4 + 1], p_col[i * 4 + 2], p_col[i * 4 + 3]}
                    : glm::vec4{1.f};
            }
            std::vector<std::uint16_t> fi(in);
            for (std::size_t i = 0; i < in; ++i) fi[i] = static_cast<std::uint16_t>(p_idx32[i]);

            FxMeshGpu gpu;
            D3D11_BUFFER_DESC fvb{static_cast<UINT>(fv.size() * sizeof(FxVertex)),
                                  D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
            D3D11_SUBRESOURCE_DATA fvsd{fv.data(), 0, 0};
            device->CreateBuffer(&fvb, &fvsd, &gpu.vb);
            D3D11_BUFFER_DESC fib{static_cast<UINT>(fi.size() * sizeof(std::uint16_t)),
                                  D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
            D3D11_SUBRESOURCE_DATA fisd{fi.data(), 0, 0};
            device->CreateBuffer(&fib, &fisd, &gpu.ib);
            gpu.index_count = static_cast<UINT>(fi.size());
            impl_->fx_meshes.emplace(mkey, std::move(gpu));
        }

        // Frameless skins keep the Lens hexagon only: the wing/center gold rays floated without a housing.
        const bool lens_only = !prime_v.empty() || !rogue_v.empty() || is_oni || is_champions ||
                               !impl_->housing_visible;
        // prelude-ads-v1 (18 Dec 2026, user): Prelude to Chaos carries its own runic sight frame on the gun; the
        // standard gold hexagon drew inside it. That frame is the sight now: no standard reflex effects.
        const bool skin_frame_only = id.starts_with("prelude-chaos-vandal");
        for (const auto& at : vfx.at("attach")) {
            if (skin_frame_only) break;
            const std::string bname = at.at("bone").get<std::string>();
            if (lens_only && bname != "Lens") continue;
            const std::string sys_name = at.at("system").get<std::string>();
            const auto& loc = at.at("loc");
            const auto& rot = at.at("rot");
            const glm::mat4 attach_m = ue_attach_matrix(
                {loc.at(0).get<float>(), loc.at(1).get<float>(), loc.at(2).get<float>()},
                {rot.at(0).get<float>(), rot.at(1).get<float>(), rot.at(2).get<float>()});
            const auto& sys = vfx.at("systems").at(sys_name);
            for (const auto& em : sys.at("emitters")) {
                FxAttach a;
                a.bone = impl_->find_bone(bname);
                a.local = attach_m;
                a.mesh_key = em.at("mesh").get<std::string>();
                a.delay = em.value("delay", 0.f);
                if (sys_name == "ADS_Base_ProjectionPannel_VFX") {
                    a.kind = FxAttach::Kind::pannel;
                    a.local = glm::rotate(glm::mat4{1}, glm::half_pi<float>(), {1.f, 0.f, 0.f});
                    a.color = {10.f, 10.f, 10.f, 1.f};
                    a.two_sided = true;
                    a.life = (em.value("i", 0) == 0) ? 0.15f : 0.f;
                } else if (sys_name == "ADS_Base_Projectors_VFX") {
                    a.kind = FxAttach::Kind::rays;
                    a.local = reflex_attach_matrix(
                        {loc.at(0).get<float>(), loc.at(1).get<float>(), loc.at(2).get<float>()},
                        {rot.at(0).get<float>(), rot.at(1).get<float>(), rot.at(2).get<float>()});
                    a.color = {300.f, 100.f, 1.f, 0.5f};
                    a.two_sided = true;
                } else {
                    a.kind = FxAttach::Kind::rays_center;
                    a.color = {100.f, 30.f, 1.f, 0.5f};
                    a.local = reflex_attach_matrix(
                                  {loc.at(0).get<float>(), loc.at(1).get<float>(), loc.at(2).get<float>()},
                                  {rot.at(0).get<float>(), rot.at(1).get<float>(), rot.at(2).get<float>()}) *
                              glm::translate(glm::mat4{1}, {0.f, 0.f, 1.5f});
                    a.two_sided = true;
                }
                impl_->fx_attaches.push_back(std::move(a));
            }
        }
    }

    impl_->ready = true;
}

ReflexSight::~ReflexSight() = default;

bool ReflexSight::ready() const
{
    return impl_->ready;
}

float ReflexSight::open_sample_time() const
{
    return impl_->housing_only ? impl_->open_duration : 0.25f;
}

bool ReflexSight::has_scope_target() const
{
    return impl_->ready && impl_->find_bone("ScopeTarget") >= 0;
}

bool ReflexSight::has_folder_overlay() const
{
    return impl_->housing_only && !impl_->groups.empty() &&
           impl_->groups.back().role == DeviceGroup::Role::overlay;
}

void ReflexSight::calibrate_folder_overlay(const glm::mat4& aligned_target)
{
    // Fit the authored resting size once, on the open lens. In motion the artwork
    // inherits the same perspective, rotation and depth changes as a printed scope.
    int bone = impl_->find_bone("Lens");
    if (bone < 0) bone = impl_->find_bone("ScopeTarget");
    if (bone < 0) return;
    const auto socket = aligned_target * glm::inverse(scope_target_matrix_in_socket());
    const auto lens = socket * glm::translate(glm::mat4{1}, {0.f, 0.f, impl_->mount_z_cm}) *
                      impl_->bones[static_cast<std::size_t>(bone)].world;
    const float depth = -lens[3].z > .01f ? -lens[3].z : -aligned_target[3].z;
    impl_->overlay_bone = bone;
    impl_->overlay_depth = depth;
    impl_->overlay_plane = glm::inverse(lens) *
        glm::translate(glm::mat4{1}, {0.f, 0.f, -depth});
}

std::string_view ReflexSight::socket_bone() const
{
    return impl_->socket;
}

bool ReflexSight::housing_visible() const
{
    return impl_->ready && impl_->housing_visible && impl_->vb && impl_->ib;
}

std::span<const ReflexSight::HousingVertex> ReflexSight::housing_vertices() const
{
    return impl_->cpu_vertices;
}

ID3D11Buffer* ReflexSight::housing_indices() const
{
    return impl_->ib.Get();
}

const std::vector<ReflexSight::HousingGroup>& ReflexSight::housing_body_groups() const
{
    return impl_->body_groups;
}

std::size_t ReflexSight::housing_palette(const glm::mat4& socket_world, std::span<glm::mat4> out) const
{
    const glm::mat4 mount = socket_world * glm::translate(glm::mat4{1}, {0.f, 0.f, impl_->mount_z_cm});
    const std::size_t n = std::min({impl_->bones.size(), std::size_t{kMaxBones}, out.size()});
    for (std::size_t i = 0; i < n; ++i) {
        out[i] = mount * impl_->bones[i].world * impl_->bones[i].inverse_bind;
    }
    return n;
}

void ReflexSight::pose(bool open, float open_at, float close_at, float time, bool enabled)
{
    if (!impl_->ready) return;
    impl_->current_open = open;
    impl_->current_enabled = enabled;
    impl_->current_open_at = open_at;
    impl_->current_time = time;

    if (impl_->is_kuronami) {
        const bool opened = open && enabled;
        if (opened && impl_->kuronami_open_pose.size() == impl_->bones.size()) {
            for (std::size_t i = 0; i < impl_->bones.size(); ++i) {
                impl_->bones[i].pos = impl_->kuronami_open_pose[i].pos;
                impl_->bones[i].rot = impl_->kuronami_open_pose[i].rot;
            }
        } else {
            impl_->reset_bones();
        }
        impl_->update_world();
        return;
    }

    if (open && open_at > kReflexUnset) {
        const float elapsed = std::max(0.f, time - open_at);
        if (elapsed < impl_->open_duration && impl_->clips.contains("open")) {
            impl_->sample_clip(impl_->clips.at("open"), elapsed);
        } else if (impl_->clips.contains("openIdle")) {
            impl_->sample_clip(impl_->clips.at("openIdle"), 0.f);
        } else if (impl_->housing_only && impl_->clips.contains("open")) {
            const auto& clip = impl_->clips.at("open");
            impl_->sample_clip(clip, clip.duration);
        }
    } else if (close_at > kReflexUnset) {
        const float elapsed = time - close_at;
        if (elapsed >= 0.f && elapsed < impl_->close_duration && impl_->clips.contains("close")) {
            impl_->sample_clip(impl_->clips.at("close"), elapsed);
        } else {
            impl_->reset_bones();
        }
    } else {
        impl_->reset_bones();
    }
    impl_->update_world();
}

glm::vec3 ReflexSight::scope_target_in_socket() const
{
    const int bi = impl_->find_bone("ScopeTarget");
    if (bi < 0) return {0.f, 0.f, 0.f};
    const glm::vec4 p = impl_->bones[static_cast<std::size_t>(bi)].world[3];
    return {p.x, p.y, p.z + impl_->mount_z_cm};
}

glm::mat4 ReflexSight::scope_target_matrix_in_socket() const
{
    const int bi = impl_->find_bone("ScopeTarget");
    if (bi < 0) return glm::mat4{1};
    return glm::translate(glm::mat4{1}, {0.f, 0.f, impl_->mount_z_cm}) *
           impl_->bones[static_cast<std::size_t>(bi)].world;
}

bool ReflexSight::draws(bool body_drawn_by_caller) const
{
    const auto& s = *impl_;
    if (!s.ready || (s.housing_only && (!s.scope_print || !s.current_enabled || !s.current_open))) return false;
    if (s.housing_visible && s.vb && s.ib && std::ranges::any_of(s.groups, [&](const DeviceGroup& g) {
            return !(body_drawn_by_caller && g.role == DeviceGroup::Role::body);
        })) return true;
    return !s.housing_only && s.current_open && s.current_enabled && s.current_open_at > kReflexUnset;
}

void ReflexSight::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                       ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                       const glm::mat4& projection, const glm::mat4& socket_world,
                       const ViewmodelLighting& lighting, float time, bool left_handed,
                       bool body_drawn_by_caller, float ads) const
{
    if (impl_->housing_only && (!impl_->scope_print || !impl_->current_enabled || !impl_->current_open)) return;
    if (!impl_->ready || !context || !target || width == 0 || height == 0) {
        return;
    }

    const glm::mat4 mount = socket_world * glm::translate(glm::mat4{1}, {0.f, 0.f, impl_->mount_z_cm});
    const D3D11_VIEWPORT viewport{0.f, 0.f, static_cast<float>(width), static_cast<float>(height), 0.f, 1.f};
    context->OMSetRenderTargets(1, &target, depth);
    context->RSSetViewports(1, &viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    // 1. Draw reflex housing mesh when visible for this weapon/skin.
    if (impl_->housing_visible && impl_->vb && impl_->ib) {
        DeviceConstants cb{};
        cb.projection = projection;
        const std::size_t nb = std::min(impl_->bones.size(), std::size_t{kMaxBones});
        for (std::size_t i = 0; i < nb; ++i) {
            cb.palette[i] = mount * impl_->bones[i].world * impl_->bones[i].inverse_bind;
        }
        const glm::vec3 sun_dir{lighting.sun_direction[0], lighting.sun_direction[1], lighting.sun_direction[2]};
        const glm::vec3 ldir = glm::length(sun_dir) > 1e-4f
            ? glm::normalize(sun_dir)
            : glm::normalize(glm::vec3{0.6f, 1.0f, 0.8f});
        const float sky_luma = 0.2126f * lighting.sky_color[0] +
                               0.7152f * lighting.sky_color[1] +
                               0.0722f * lighting.sky_color[2];
        cb.light_dir_and_ambient = {ldir, std::max(0.45f, sky_luma)};

        context->IASetInputLayout(impl_->dev_layout.Get());
        context->VSSetShader(impl_->dev_vs.Get(), nullptr, 0);
        context->PSSetShader(impl_->dev_ps.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, impl_->dev_cb.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, impl_->dev_cb.GetAddressOf());
        ID3D11SamplerState* smp = impl_->wrap_sampler.Get();
        context->PSSetSamplers(0, 1, &smp);

        const UINT stride = sizeof(DeviceVertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, impl_->vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(impl_->ib.Get(), DXGI_FORMAT_R16_UINT, 0);

        for (const auto& g : impl_->groups) {
            if (body_drawn_by_caller && g.role == DeviceGroup::Role::body) continue;
            const auto& m = impl_->materials[static_cast<std::size_t>(g.material_index)];
            cb.base_color = m.base_color;
            cb.emissive = m.emissive;
            cb.pbr = m.pbr;
            cb.tritium_a = m.tritium_a;
            cb.tritium_b = m.tritium_b;
            cb.flags = m.flags;
            if (g.role == DeviceGroup::Role::overlay) {
                if (impl_->overlay_bone < 0) continue;
                const auto& lens = impl_->bones[static_cast<std::size_t>(impl_->overlay_bone)];
                const float unit = impl_->overlay_depth / projection[1][1];
                // Overlay vertices use bone zero. The overlay is the last device group.
                cb.palette[0] = mount * lens.world * impl_->overlay_plane *
                    glm::scale(glm::mat4{1}, {(left_handed ? -unit : unit) * m.pbr.x,
                                              unit * m.pbr.y, 1.f});
                cb.base_color.a *= glm::smoothstep(.55f,.96f,ads);
            }
            context->UpdateSubresource(impl_->dev_cb.Get(), 0, nullptr, &cb, 0, 0);
            const std::array<ID3D11ShaderResourceView*, 4> srvs{
                m.color.Get(), m.normal.Get(), m.orm.Get(), m.emissive_map.Get()};
            context->PSSetShaderResources(0, 4, srvs.data());
            context->RSSetState(m.two_sided ? impl_->cull_none.Get()
                                            : (left_handed ? impl_->cull_front.Get() : impl_->cull_back.Get()));
            context->OMSetBlendState(m.transparent ? impl_->alpha_blend.Get() : nullptr, nullptr, UINT_MAX);
            context->OMSetDepthStencilState(m.transparent ? impl_->trans_depth.Get() : impl_->opaque_depth.Get(), 0);
            context->DrawIndexed(g.count, g.start, 0);
        }
    }

    if (impl_->housing_only) return;
    // 2. Draw holographic reticle & projector VFX when ADS is open.
    if (!impl_->current_open || !impl_->current_enabled || impl_->current_open_at <= kReflexUnset) {
        return;
    }
    const float elapsed = std::max(0.f, time - impl_->current_open_at);

    context->IASetInputLayout(impl_->fx_layout.Get());
    context->VSSetShader(impl_->fx_vs.Get(), nullptr, 0);
    context->PSSetShader(impl_->fx_ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, impl_->fx_cb.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, impl_->fx_cb.GetAddressOf());
    const std::array<ID3D11SamplerState*, 2> fx_smps{impl_->clamp_sampler.Get(), impl_->wrap_sampler.Get()};
    context->PSSetSamplers(0, 2, fx_smps.data());
    context->OMSetDepthStencilState(impl_->trans_depth.Get(), 0);

    const UINT fx_stride = sizeof(FxVertex);
    const UINT fx_offset = 0;
    const glm::mat4 ue_mirror = glm::scale(glm::mat4{1}, {1.f, -1.f, 1.f});

    const auto is_glow = [](const FxAttach& a) {
        return a.kind == FxAttach::Kind::pannel || a.kind == FxAttach::Kind::rays ||
               a.kind == FxAttach::Kind::rays_center;
    };
    const auto draw_one = [&](const FxAttach& a) {
        if (a.bone < 0 || static_cast<std::size_t>(a.bone) >= impl_->bones.size()) return;
        const float local_t = elapsed - a.delay;
        if (local_t < 0.f) return;
        if (a.life > 0.f && local_t >= a.life) return;

        const auto mit = impl_->fx_meshes.find(a.mesh_key);
        if (mit == impl_->fx_meshes.end()) return;

        float fade = 1.f;
        glm::vec4 extra{0.f};
        if (a.kind == FxAttach::Kind::mystbloom_ring) {
            fade = std::clamp(local_t / 0.12f, 0.f, 1.f);
        } else if (a.kind == FxAttach::Kind::gaia_sight || a.kind == FxAttach::Kind::gaia_projector) {
            fade = std::clamp(elapsed / 0.12f, 0.f, 1.f);
            extra = {impl_->gaia_mask_size, 0.f, 0.f};
        } else if (a.kind == FxAttach::Kind::primordium_sight) {
            fade = std::clamp(local_t / 0.08f, 0.f, 1.f);
        } else if (a.kind == FxAttach::Kind::pannel) {
            // CnrSARj_.js: particles start with dyn = [1,1,1,1]; emitter 0's ScrollUV curve runs
            // -0.6 -> 0.5 over the particle's life.
            const float u = a.life > 0.f ? std::clamp(local_t / a.life, 0.f, 1.f) : 0.f;
            extra = {1.f, a.life > 0.f ? -0.6f + 1.1f * u : 1.f, 0.f, 0.f};
        }
        if (fade <= 1e-4f) return;

        const bool ue_mesh = (a.kind == FxAttach::Kind::rays ||
                              a.kind == FxAttach::Kind::rays_center);
        const glm::mat4 bone_m = mount * impl_->bones[static_cast<std::size_t>(a.bone)].world;
        const glm::mat4 world = ue_mesh ? (bone_m * ue_mirror * a.local) : (bone_m * a.local);

        FxConstants fcb{};
        fcb.mvp = projection * world;
        if (a.kind == FxAttach::Kind::projected_reticle) {
            fade = std::clamp((elapsed-a.projection_delay)*a.projection_rate,0.f,1.f);
            const auto center = fcb.mvp[3];
            fcb.mvp = glm::mat4{0.f};
            fcb.mvp[0][0] = a.projection_size.x * float(height)/float(width) * center.w * fade;
            fcb.mvp[1][1] = a.projection_size.y * center.w * fade;
            fcb.mvp[3] = center;
        }
        fcb.color = a.color;
        fcb.params = {elapsed, fade, static_cast<float>(static_cast<int>(a.kind)), time};
        fcb.extra = extra;
        context->UpdateSubresource(impl_->fx_cb.Get(), 0, nullptr, &fcb, 0, 0);

        std::array<ID3D11ShaderResourceView*, 4> srvs{};
        if (a.kind == FxAttach::Kind::pannel) {
            srvs = {impl_->reddot_tex[0].Get(), impl_->reddot_tex[1].Get(), impl_->reddot_tex[2].Get(), nullptr};
        } else if (a.kind == FxAttach::Kind::rays) {
            srvs = {impl_->reddot_tex[3].Get(), impl_->reddot_tex[4].Get(), nullptr, nullptr};
        } else if (a.kind == FxAttach::Kind::rays_center) {
            srvs = {impl_->reddot_tex[5].Get(), impl_->reddot_tex[4].Get(), impl_->reddot_tex[3].Get(), nullptr};
        } else {
            srvs = {impl_->fx_tex0.Get(), impl_->fx_tex1.Get(), impl_->fx_tex2.Get(), impl_->fx_tex3.Get()};
        }
        context->PSSetShaderResources(0, 4, srvs.data());
        context->RSSetState(a.two_sided ? impl_->cull_none.Get()
                                        : (left_handed ? impl_->cull_front.Get() : impl_->cull_back.Get()));
        // glow-runtime.mjs: Translucent = SrcAlpha / 1-SrcAlpha (alpha One / 1-SrcAlpha).
        context->OMSetBlendState(a.additive ? impl_->additive_blend.Get()
                                          : (is_glow(a) ? impl_->alpha_blend.Get() : impl_->premul_blend.Get()),
                                 nullptr, UINT_MAX);
        context->IASetVertexBuffers(0, 1, mit->second.vb.GetAddressOf(), &fx_stride, &fx_offset);
        context->IASetIndexBuffer(mit->second.ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->DrawIndexed(mit->second.index_count, 0, 0);
    };

    // reddot-glow-v2: the reddot glow draws into its own HDR layer (cleared to 0, scene depth kept)
    // and is tone mapped once by the composite, as glow-runtime.mjs does.
    bool glow_active = false;
    for (const auto& a : impl_->fx_attaches) {
        const float local_t = elapsed - a.delay;
        if (is_glow(a) && local_t >= 0.f && !(a.life > 0.f && local_t >= a.life)) glow_active = true;
    }
    if (glow_active && impl_->comp_ps) {
        ComPtr<ID3D11Resource> target_res;
        target->GetResource(&target_res);
        ComPtr<ID3D11Texture2D> target_tex;
        D3D11_RENDER_TARGET_VIEW_DESC rtv_desc{};
        target->GetDesc(&rtv_desc);
        if (SUCCEEDED(target_res.As(&target_tex))) {
            D3D11_TEXTURE2D_DESC td{};
            target_tex->GetDesc(&td);
            ComPtr<ID3D11Device> dev;
            context->GetDevice(&dev);
            if (!impl_->glow_rtv || impl_->glow_w != td.Width || impl_->glow_h != td.Height ||
                impl_->glow_samples != td.SampleDesc.Count || impl_->glow_quality != td.SampleDesc.Quality) {
                impl_->glow_tex.Reset();
                impl_->glow_resolved.Reset();
                impl_->glow_rtv.Reset();
                impl_->glow_srv.Reset();
                D3D11_TEXTURE2D_DESC gd{};
                gd.Width = td.Width;
                gd.Height = td.Height;
                gd.MipLevels = gd.ArraySize = 1;
                gd.Format = DXGI_FORMAT_R16G16B16A16_FLOAT;
                gd.SampleDesc = td.SampleDesc;
                gd.Usage = D3D11_USAGE_DEFAULT;
                gd.BindFlags = D3D11_BIND_RENDER_TARGET | (td.SampleDesc.Count > 1 ? 0u : D3D11_BIND_SHADER_RESOURCE);
                dev->CreateTexture2D(&gd, nullptr, &impl_->glow_tex);
                if (impl_->glow_tex) dev->CreateRenderTargetView(impl_->glow_tex.Get(), nullptr, &impl_->glow_rtv);
                if (td.SampleDesc.Count > 1) {
                    gd.SampleDesc = {1, 0};
                    gd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                    dev->CreateTexture2D(&gd, nullptr, &impl_->glow_resolved);
                    if (impl_->glow_resolved) dev->CreateShaderResourceView(impl_->glow_resolved.Get(), nullptr, &impl_->glow_srv);
                } else if (impl_->glow_tex) {
                    dev->CreateShaderResourceView(impl_->glow_tex.Get(), nullptr, &impl_->glow_srv);
                }
                impl_->glow_w = td.Width;
                impl_->glow_h = td.Height;
                impl_->glow_samples = td.SampleDesc.Count;
                impl_->glow_quality = td.SampleDesc.Quality;
            }
        }
        if (impl_->glow_rtv && impl_->glow_srv) {
            const float clear[4]{0.f, 0.f, 0.f, 0.f};
            context->ClearRenderTargetView(impl_->glow_rtv.Get(), clear);
            ID3D11RenderTargetView* layer = impl_->glow_rtv.Get();
            context->OMSetRenderTargets(1, &layer, depth);
            for (const auto& a : impl_->fx_attaches) {
                if (is_glow(a)) draw_one(a);
            }
            if (impl_->glow_resolved) {
                context->ResolveSubresource(impl_->glow_resolved.Get(), 0, impl_->glow_tex.Get(), 0,
                                            DXGI_FORMAT_R16G16B16A16_FLOAT);
            }
            context->OMSetRenderTargets(1, &target, nullptr);
            const bool srgb_target = rtv_desc.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                                     rtv_desc.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
            FxConstants ccb{};
            ccb.params = {srgb_target ? 1.f : 0.f, 0.f, 0.f, 0.f};
            context->UpdateSubresource(impl_->fx_cb.Get(), 0, nullptr, &ccb, 0, 0);
            context->IASetInputLayout(nullptr);
            context->VSSetShader(impl_->comp_vs.Get(), nullptr, 0);
            context->PSSetShader(impl_->comp_ps.Get(), nullptr, 0);
            context->PSSetConstantBuffers(0, 1, impl_->fx_cb.GetAddressOf());
            ID3D11ShaderResourceView* layer_srv = impl_->glow_srv.Get();
            context->PSSetShaderResources(0, 1, &layer_srv);
            context->RSSetState(impl_->cull_none.Get());
            context->OMSetBlendState(impl_->premul_blend.Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(nullptr, 0);
            context->Draw(3, 0);
            ID3D11ShaderResourceView* none = nullptr;
            context->PSSetShaderResources(0, 1, &none);
            // Restore the effect pipeline for the other sight effects.
            context->OMSetRenderTargets(1, &target, depth);
            context->IASetInputLayout(impl_->fx_layout.Get());
            context->VSSetShader(impl_->fx_vs.Get(), nullptr, 0);
            context->PSSetShader(impl_->fx_ps.Get(), nullptr, 0);
            context->OMSetDepthStencilState(impl_->trans_depth.Get(), 0);
        }
    }
    for (const auto& a : impl_->fx_attaches) {
        if (!is_glow(a)) draw_one(a);
    }
}

} // namespace av
