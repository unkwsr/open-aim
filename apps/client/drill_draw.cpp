#include "drill_draw.hpp"
#include "tracer1p.hpp"
#include "../installer_common/theme.hpp"

#include <charconv>
#include "av/render/scene_target.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <stdexcept>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;
using namespace av::sim;

constexpr char shader[] =
#include "agents/ground_shadow_shader.inc"
#include "src/ssao_shader.inc"
#include "drill_geometry_shader.inc"
;

// studio-light-native-v1
constexpr UINT shadow_size = 4096;

struct LightConstants {
    XMFLOAT4X4 shadow_view_projection;
    std::array<float, 4> sun_direction; // w 1 = Studio lighting on
    std::array<float, 4> sun;
    std::array<float, 4> sky;
    std::array<float, 4> fill_back_direction;
    std::array<float, 4> fill_back;
    std::array<float, 4> fill_side_direction;
    std::array<float, 4> fill_side;
    std::array<float, 4> bounce;
    std::array<float, 4> lit_floor; // light on an unshadowed floor, the brightness anchor
    std::array<float, 4> shadow; // texel size, depth bias, normal bias, shadows on
};

struct CrateConstants {
    std::array<float, 4> eye;
    std::array<std::uint32_t, 4> count;
};

struct GeometryConstants {
    XMFLOAT4X4 view_projection;
    av::agents::GroundShadowParams shadows;
    av::map_detail::SsaoParams ssao;
};

// port: app/site/next/js/Bhns2eNL.js (the web whiteout shader X, uniforms from Y/c)
// plus the per-frame uniform update in the same file. A full-screen triangle; the color
// comes from the radial rays, the glow texture halo and the hot core, the alpha is uWash.
constexpr char flash_shader[] = R"(
    cbuffer Flash : register(b0) {
        float4 flashSrc;   // xy uSrc, z uAspect, w uTime
        float4 flashWash;  // x uWash, y uGain, z uSize, w uInFront
        float4 flashMisc;  // x uLuma, y uSource, z uWashSize
        float4 flashBg;    // uBg
        float4 flashColorB;
        float4 flashColorC;
        float4 flashA;
        float4 flashA2;
        float4 flashE;
    };
    Texture2D uGlow : register(t0);
    SamplerState uGlowSampler : register(s0);
    struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
    Vertex vs(uint id : SV_VERTEXID) {
        const float2 corner[3] = {float2(-1, -1), float2(-1, 3), float2(3, -1)};
        Vertex output;
        output.position = float4(corner[id], 0, 1);
        output.uv = corner[id] * 0.5 + 0.5;
        return output;
    }
    float angHash(float i, float seed) {
        return frac(sin((i + seed) * 12.9898) * 43758.5453);
    }
    float angNoise(float a01, float freq, float seed) {
        const float x = a01 * freq;
        const float i = floor(x), f0 = frac(x);
        const float f = f0 * f0 * (3.0 - 2.0 * f0);
        return lerp(angHash(fmod(i, freq), seed), angHash(fmod(i + 1.0, freq), seed), f);
    }
    float beam(float a01, float freq, float seed, float corePow, float skirtPow, float w) {
        const float n = clamp(1.0 - abs(angNoise(a01, freq, seed) * 2.0 - 1.0), 0.0, 1.0);
        return (pow(n, corePow) * 0.72 + pow(n, skirtPow) * 0.30) * w;
    }
    float4 ps(Vertex vertex) : SV_TARGET {
        const float2 src = flashSrc.xy;
        const float aspect = flashSrc.z, time = flashSrc.w;
        const float uWash = flashWash.x, uGain = flashWash.y;
        const float uSize = flashWash.z, uInFront = flashWash.w;
        const float uLuma = flashMisc.x, uSource = flashMisc.y, uWashSize = flashMisc.z;
        float2 d = vertex.uv - src;
        d.x *= aspect;
        const float r = length(d);
        const float a01 = atan2(d.y, d.x) * 0.15915494 + 0.5;
        const float flow = r * flashA.y * 50.0 + time * flashA.z;
        float rays = beam(a01 + flow * 0.004, 29.0, 0.0, flashA2.x * 3.6, flashA2.x * 1.0, 0.85)
                   + beam(a01 + flow * 0.007, 61.0, 7.3, flashA2.x * 4.8, flashA2.x * 1.4, 0.65)
                   + beam(a01 + flow * 0.011, 127.0, 19.1, flashA2.x * 6.4, flashA2.x * 2.0, 0.45);
        rays *= 0.88 + 0.12 * sin(flow * 3.0);
        rays *= flashA.w;
        const float lobes = pow(clamp(angNoise(a01 + time * 0.02, max(flashE.x, 1.0) * 6.0, 3.1), 0.0, 1.0),
                                max(flashE.w, 0.001)) * (flashE.z * 0.25);
        const float radial = clamp(r / 0.05, 0.0, 1.0) * (0.35 + 0.65 * exp(-r * 0.9));
        const float2 gu = d / max(flashA2.y * uSize * 0.9, 1e-4) * 0.5 + 0.5;
        float halo = 0.0;
        if (gu.x > 0.0 && gu.x < 1.0 && gu.y > 0.0 && gu.y < 1.0) halo = uGlow.Sample(uGlowSampler, gu).r;
        halo *= 1.0 - smoothstep(0.34, 0.50, length(gu - 0.5));
        const float core = 1.0 / (1.0 + r * r * 900.0);
        const float bg = pow(clamp(1.0 - r / max(flashBg.y * uWashSize, 1e-3), 0.0, 1.0), flashBg.x);
        const float e = (rays * radial * (0.75 + lobes) * 1.35 * uSource
                       + halo * 1.3 + core * 11.0) * uInFront;
        float3 col = 0.55 + lerp(flashColorB.rgb * 0.60, flashColorC.rgb * 1.00, bg);
        const float3 hot = lerp(flashColorB.rgb, flashColorC.rgb, smoothstep(0.0, 2.0, e));
        col += hot * (3.0 * e / (3.0 + e));
        col *= uGain;
        col = col / (1.0 + col) * 1.6;
        col = lerp(float3(0.34, 0.34, 0.34), col, clamp(uLuma, 0.0, 1.0));
        return float4(col, clamp(uWash, 0.0, 1.0));
    }
)";

// The web uniform block (Bhns2eNL.js Y); 144 bytes, 16 byte aligned.
struct FlashConstants {
    std::array<float, 4> src{};   // xy uSrc, z uAspect, w uTime
    std::array<float, 4> wash{};  // x uWash, y uGain, z uSize, w uInFront
    std::array<float, 4> misc{};  // x uLuma, y uSource, z uWashSize
    std::array<float, 4> bg{};
    std::array<float, 4> colorB{};
    std::array<float, 4> colorC{};
    std::array<float, 4> a{};
    std::array<float, 4> a2{};
    std::array<float, 4> e{};
};

// port: app/site/next/js/Bhns2eNL.js H and q (the wash fade and wash size curves), sampled
// like the upstream curve sampler wa(n, e).
struct FlashWashKey {
    double t, v, arrive, leave;
    bool cubic;
};

constexpr std::array<FlashWashKey, 2> flash_wash_fade{{
    {0, 0.3, 0, 10.532038, true}, {0.2, 1, 0, 0, false},
}};
constexpr std::array<FlashWashKey, 4> flash_wash_size{{
    {-0.2, 3.0756077e-8, 0, 0, true}, {0, 0, 0, 0, false},
    {0.05, 0.5, 0, 1.6229777, true}, {1, 1, 0, 0, false},
}};

double flash_wash_sample(std::span<const FlashWashKey> keys, double t)
{
    if (t <= keys.front().t) {
        return keys.front().v;
    }
    if (t >= keys.back().t) {
        return keys.back().v;
    }
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        const auto& a = keys[i];
        const auto& b = keys[i + 1];
        if (t < a.t || t > b.t) {
            continue;
        }
        const double span = b.t - a.t;
        const double u = (t - a.t) / span;
        if (!a.cubic) {
            return a.v + (b.v - a.v) * u;
        }
        const double leave = a.leave * span;
        const double arrive = b.arrive * span;
        const double u2 = u * u;
        const double u3 = u2 * u;
        return (2 * u3 - 3 * u2 + 1) * a.v + (u3 - 2 * u2 + u) * leave
            + (-2 * u3 + 3 * u2) * b.v + (u3 - u2) * arrive;
    }
    return keys.back().v;
}

// port: app/site/next/js/Bhns2eNL.js s and P (the per-agent flash looks).
struct FlashAgentLook {
    std::array<float, 4> colorB, colorC, a, a2, e;
};

FlashAgentLook flash_agent_look(std::string_view agent)
{
    if (agent == "kayo") {
        return {{0.1936f, 1.f, 0.9203f, 0.f}, {2.f, 1.8896f, 0.6534f, 0.f},
                {4.f, 0.02f, -0.35f, 1.5f}, {2.5f, 0.35f, 1.f, 1.24f}, {8.f, 4.f, 4.f, 1.5f}};
    }
    if (agent == "breach") {
        return {{1.f, 0.2453f, 0.f, 0.f}, {3.f, 1.5f, 0.5f, 0.f},
                {4.f, 0.02f, -0.35f, 1.5f}, {2.5f, 0.35f, 0.915184f, 1.f}, {2.f, 0.1f, 2.f, 1.f}};
    }
    if (agent == "skye") {
        return {{0.3f, 1.5f, 0.5f, 0.f}, {2.9119f, 3.f, 1.5938f, 0.f},
                {4.f, 0.02f, -0.35f, 1.5f}, {2.5f, 0.35f, 0.915184f, 0.8f}, {8.f, 4.f, 2.f, 1.f}};
    }
    if (agent == "yoru") {
        return {{0.f, 0.2f, 1.5f, 0.f}, {0.92f, 1.7425f, 4.f, 0.f},
                {4.f, 0.02f, -0.35f, 1.5f}, {2.5f, 0.35f, 1.f, 1.24f}, {8.f, 4.f, 4.f, 1.5f}};
    }
    if (agent == "vyse") {
        return {{0.9502f, 0.1302f, 1.f, 0.f}, {3.f, 1.5763f, 0.3014f, 0.f},
                {4.f, 0.02f, -0.35f, 1.5f}, {2.5f, 0.35f, 0.915184f, 1.f}, {2.f, 0.1f, 4.f, 1.5f}};
    }
    return {{2.f, 0.2857f, 0.1f, 0.f}, {4.f, 1.1429f, 0.5f, 0.f},
            {4.f, 0.02f, -0.35f, 1.5f}, {2.5f, 0.35f, 0.915f, 1.3f}, {8.f, 4.f, 4.f, 1.f}};
}

// flash-glow.png from the web pack. It is a Riot asset, so it is not committed.
std::filesystem::path find_flash_glow(const std::filesystem::path& root)
{
    std::vector<std::filesystem::path> candidates;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        candidates.push_back(std::filesystem::path(upstream) / "app" / "site" / "aim-impact"
                             / "flash-glow.png");
    }
    candidates.push_back(root / "assets-local" / "aim-impact" / "flash-glow.png");
    candidates.push_back(root / ".." / "original" / "base" / "aim-impact" / "flash-glow.png");
    for (const auto& p : candidates) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(p, ec)) {
            return p;
        }
    }
    return {};
}

// Upstream app/site/next/js/OkAdunfX.js:412-425 @ f74986c (textured, camera facing).
constexpr char burst_shader[] = R"(
    cbuffer Camera : register(b0) { row_major float4x4 camera; float4 uv; float4 tint; };
    Texture2D atlas : register(t0);
    SamplerState spriteSampler : register(s0);
    struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; float alpha : COLOR0; };
    Vertex vs(float3 position : POSITION, float2 texcoord : TEXCOORD0, float alpha : COLOR0) {
        Vertex output;
        output.position = mul(float4(position, 1), camera);
        output.uv = texcoord * uv.xy + uv.zw;
        output.alpha = alpha;
        return output;
    }
    float4 ps(Vertex vertex) : SV_TARGET {
        float4 sampleColor = atlas.Sample(spriteSampler, vertex.uv);
        if (tint.w > 0) {
            float radius = length(vertex.uv - 0.5) * (128.0 / 62.0);
            float opacity = radius <= .45 ? lerp(1, .85, radius / .45)
                                          : .85 * saturate((1 - radius) / .55);
            sampleColor = float4(1, 1, 1, opacity);
        }
        return sampleColor * float4(tint.xyz, vertex.alpha);
    }
)";

// port: app/site/local/jett-smoke.mjs:2-39 @91eb5be
constexpr char cloud_shader[] = R"(
    cbuffer Cloud : register(b0) {
        row_major float4x4 camera;
        float4 center_radius;
        float4 eye_time;
        float4 params;
    };
    Texture2D puff : register(t0);
    Texture2D wind : register(t1);
    SamplerState wrapSampler : register(s0);
    struct Vertex { float3 p : POSITION; float2 uv : TEXCOORD0; };
    struct Pixel { float4 position : SV_POSITION; float3 local : TEXCOORD0; float3 world : TEXCOORD1; };
    Pixel vs(Vertex v) {
        Pixel o;
        float samplePuff = puff.SampleLevel(wrapSampler, v.uv * float2(3, 2) + float2(eye_time.w * .025, 0), 0).r;
        float deformation = params.y > .5 ? 1 : .985 + .03 * samplePuff;
        o.local = v.p;
        o.world = center_radius.xyz + v.p * center_radius.w * deformation;
        o.position = mul(float4(o.world, 1), camera);
        return o;
    }
    float4 ps(Pixel i, bool front : SV_IsFrontFace) : SV_TARGET {
        if (params.y > .5) return float4(1, 1, 1, 1);
        float3 p = normalize(i.local);
        float2 uv = float2(atan2(p.z, p.x) / 6.2831853 + .5, asin(clamp(p.y, -1, 1)) / 3.1415927 + .5);
        float2 flow = float2(eye_time.w * .075, eye_time.w * -.018);
        float a = puff.Sample(wrapSampler, uv * float2(3, 2) + flow * .4).r;
        float b = puff.Sample(wrapSampler, uv * float2(5, 3) - flow * .3 + float2(.37, .21)).r;
        float c = wind.Sample(wrapSampler, uv * float2(2, 1.4) + flow + float2(a * .09, b * .04)).r;
        float d = wind.Sample(wrapSampler, uv * float2(3, 2) - flow * .65 + float2(.2, .6)).r;
        float fresnel = pow(1 - abs(dot(p, normalize(eye_time.xyz - i.world))), 2);
        float density = saturate(.35 + a * .5 + b * .3);
        float3 color = lerp(float3(.51, .68, .75), float3(.77, .87, .89), density);
        float wisps = smoothstep(.28, .72, c) * .19 + smoothstep(.42, .8, d) * .07;
        color = lerp(color, float3(.91, .97, .98), wisps + fresnel * .24);
        color *= .91 + .09 * max(p.y, 0);
        if (!front) color = lerp(float3(.45, .60, .65), color, .35);
        color += params.x * fresnel * .035;
        return float4(color, 1);
    }
)";

// Upstream app/site/next/js/OkAdunfX.js:4162-4165 (valHeadshotRenderer batched VS/FS).
constexpr char emitter_shader[] = R"(
    cbuffer EmitterCamera : register(b0) { row_major float4x4 view_projection; };
    Texture2D t0 : register(t0);
    Texture2D t1 : register(t1);
    Texture2D t2 : register(t2);
    Texture2D t3 : register(t3);
    Texture2D t4 : register(t4);
    Texture2D t5 : register(t5);
    Texture2D t6 : register(t6);
    Texture2D t7 : register(t7);
    SamplerState emitterSampler : register(s0);

    struct VSIn {
        float2 corner : POSITION;
        float3 aC : TEXCOORD0;
        float3 aAx : TEXCOORD1;
        float3 aAy : TEXCOORD2;
        float4 aP : TEXCOORD3;
        float4 aG : TEXCOORD4;
        float4 aK : TEXCOORD5;
        float4 aT : TEXCOORD6;
        float2 aX : TEXCOORD7;
    };

    struct PSIn {
        float4 pos : SV_POSITION;
        float2 vA : TEXCOORD0;
        float2 vB : TEXCOORD1;
        float4 vK : TEXCOORD2;
        float4 vT : TEXCOORD3;
        float2 vX : TEXCOORD4;
    };

    float2 cell_uv(float f, float2 uv, float2 grid) {
        float c = f - grid.x * floor(f / grid.x);
        float r = floor(f / grid.x);
        return float2((c + uv.x) / grid.x, (r + 1.0 - uv.y) / grid.y);
    }

    PSIn vs(VSIn input) {
        float2 uv = input.corner + 0.5;
        uv = float2(input.aP.z < 0.0 ? 1.0 - uv.x : uv.x,
                    input.aP.w < 0.0 ? 1.0 - uv.y : uv.y);
        PSIn output;
        output.vA = cell_uv(input.aG.z, uv, input.aG.xy);
        output.vB = cell_uv(input.aG.w, uv, input.aG.xy);
        output.vK = input.aK;
        output.vT = input.aT;
        output.vX = input.aX;
        float3 w = input.aC + input.aAx * (input.corner.x - input.aP.x)
                            + input.aAy * (input.corner.y - input.aP.y);
        output.pos = mul(float4(w, 1.0), view_projection);
        return output;
    }

    float4 sample_tex(float idx, float2 uv, float2 dx, float2 dy) {
        if (idx < 0.5) return t0.SampleGrad(emitterSampler, uv, dx, dy);
        if (idx < 1.5) return t1.SampleGrad(emitterSampler, uv, dx, dy);
        if (idx < 2.5) return t2.SampleGrad(emitterSampler, uv, dx, dy);
        if (idx < 3.5) return t3.SampleGrad(emitterSampler, uv, dx, dy);
        if (idx < 4.5) return t4.SampleGrad(emitterSampler, uv, dx, dy);
        if (idx < 5.5) return t5.SampleGrad(emitterSampler, uv, dx, dy);
        if (idx < 6.5) return t6.SampleGrad(emitterSampler, uv, dx, dy);
        return t7.SampleGrad(emitterSampler, uv, dx, dy);
    }

    float4 ps(PSIn input) : SV_TARGET {
        float2 dA_dx = ddx(input.vA);
        float2 dA_dy = ddy(input.vA);
        float2 dB_dx = ddx(input.vB);
        float2 dB_dy = ddy(input.vB);
        float4 t = sample_tex(input.vX.y, input.vA, dA_dx, dA_dy);
        if (input.vX.x > 0.0) {
            t = lerp(t, sample_tex(input.vX.y, input.vB, dB_dx, dB_dy), input.vX.x);
        }
        float3 col = input.vK.rgb;
        float A = input.vK.a;
        float mode = input.vT.a;
        if (mode > 2.5) {
            float a = clamp(t.a * A, 0.0, 1.0);
            return float4(clamp(t.rgb * col * input.vT.rgb, 0.0, 1.0) * a, a);
        }
        float m = t.r * t.a;
        float a = clamp(m * A, 0.0, 1.0);
        if (mode > 1.5) {
            return float4(0.0, 0.0, 0.0, a);
        }
        float mx = max(max(col.r, col.g), max(col.b, 1e-4));
        float3 hue = col / mx;
        float I = 1.0 - exp(-mx * m);
        float3 c = lerp(hue * I, float3(I, I, I), clamp((mx * m - 10.0) / 40.0, 0.0, 0.5));
        if (mode > 0.5) {
            return float4(c * clamp(A, 0.0, 1.0), 0.0);
        }
        return float4(c * a, a);
    }
)";

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) {
        throw std::runtime_error(operation);
    }
}

// studio-crates-native-v1: the web draws the crate labels on a 512 canvas (studio-crate-surface.mjs
// labelTexture): white bold Arial on black, "CRATE" / "WALL" at (12, 436), a 1 px rule, then the
// size. GDI draws the same text here; R8 with mips, repeated per tile.
ComPtr<ID3D11ShaderResourceView> crate_label_texture(ID3D11Device* device, bool wall)
{
    constexpr int size = 512;
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(BITMAPINFOHEADER), size, -size, 1, 32, BI_RGB};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    std::vector<std::uint8_t> red(size * size);
    if (dc && bitmap && bits) {
        auto* old = SelectObject(dc, bitmap);
        std::memset(bits, 0, size * size * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        SetTextAlign(dc, TA_TOP | TA_LEFT);
        const auto text = [&](int px, int y, const wchar_t* s) {
            HFONT font = CreateFontW(-px, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                     ANTIALIASED_QUALITY, 0, L"Arial");
            auto* previous = SelectObject(dc, font);
            TextOutW(dc, 12, y, s, static_cast<int>(wcslen(s)));
            SelectObject(dc, previous);
            DeleteObject(font);
        };
        text(18, 436, wall ? L"WALL" : L"CRATE");
        const RECT rule{12, 457, 12 + (wall ? 70 : 58), 458};
        FillRect(dc, &rule, static_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
        text(26, 462, wall ? L"128\u00D7128" : L"64\u00D764");
        GdiFlush();
        const auto* pixels = static_cast<const std::uint8_t*>(bits);
        for (int i = 0; i < size * size; ++i) red[i] = pixels[i * 4 + 2];
        SelectObject(dc, old);
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    const D3D11_TEXTURE2D_DESC desc{size, size, 0, 1, DXGI_FORMAT_R8_UNORM, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0,
        D3D11_RESOURCE_MISC_GENERATE_MIPS};
    ComPtr<ID3D11Texture2D> texture;
    require(device->CreateTexture2D(&desc, nullptr, &texture), "Create crate label");
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateShaderResourceView(texture.Get(), nullptr, &view), "Create crate label view");
    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(&context);
    context->UpdateSubresource(texture.Get(), 0, nullptr, red.data(), size, 0);
    context->GenerateMips(view.Get());
    return view;
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile, const char* source = shader,
                         std::size_t size = sizeof(shader) - 1, const char* label = "drill geometry")
{
    ComPtr<ID3DBlob> code;
    require(D3DCompile(source, size, label, nullptr, nullptr,
                       entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, nullptr),
            "Cannot compile drill geometry shader");
    return code;
}

ComPtr<ID3D11ShaderResourceView> load_sprite(ID3D11Device* device, const std::filesystem::path& file)
{
    const auto bytes = av::assets::read_asset_bytes(file);
    const auto decoded = av::assets::decode_image(bytes, file.filename().string(),
                                                  av::assets::ImageUsage::color);
    const auto& mip = decoded.mips.front();
    D3D11_TEXTURE2D_DESC texture{};
    texture.Width = mip.width;
    texture.Height = mip.height;
    texture.ArraySize = texture.MipLevels = texture.SampleDesc.Count = 1;
    texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    texture.Usage = D3D11_USAGE_IMMUTABLE;
    const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
    ComPtr<ID3D11Texture2D> image;
    require(device->CreateTexture2D(&texture, &data, &image), "Upload drill sprite");
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateShaderResourceView(image.Get(), nullptr, &view),
            "Create drill sprite view");
    return view;
}

ComPtr<ID3D11ShaderResourceView> load_emitter_texture(ID3D11Device* device,
                                                      const std::filesystem::path& file)
{
    try {
        const auto bytes = av::assets::read_asset_bytes(file);
        auto chain = av::assets::decode_image(bytes, file.filename().string(),
                                              av::assets::ImageUsage::linear);
        if (chain.mips.empty()) {
            return nullptr;
        }
        while (chain.mips.back().width > 1 || chain.mips.back().height > 1) {
            const auto& src = chain.mips.back();
            av::assets::TextureMip dst{std::max(1u, src.width / 2),
                                       std::max(1u, src.height / 2), {}};
            dst.bytes.resize(std::size_t{dst.width} * dst.height * 4);
            for (unsigned y = 0; y < dst.height; ++y) {
                const unsigned y0 = y * src.height / dst.height;
                const unsigned y1 = (y + 1) * src.height / dst.height;
                for (unsigned x = 0; x < dst.width; ++x) {
                    const unsigned x0 = x * src.width / dst.width;
                    const unsigned x1 = (x + 1) * src.width / dst.width;
                    const float count = static_cast<float>((x1 - x0) * (y1 - y0));
                    std::array<float, 4> sum{};
                    for (unsigned sy = y0; sy < y1; ++sy) {
                        for (unsigned sx = x0; sx < x1; ++sx) {
                            const auto offset = (std::size_t{sy} * src.width + sx) * 4;
                            for (unsigned c = 0; c < 4; ++c) {
                                sum[c] += src.bytes[offset + c] / 255.0f;
                            }
                        }
                    }
                    const auto offset = (std::size_t{y} * dst.width + x) * 4;
                    for (unsigned c = 0; c < 4; ++c) {
                        const float value = std::clamp(sum[c] / count, 0.0f, 1.0f);
                        dst.bytes[offset + c] = static_cast<std::uint8_t>(std::lround(value * 255.0f));
                    }
                }
            }
            chain.mips.push_back(std::move(dst));
        }
        D3D11_TEXTURE2D_DESC texture{};
        texture.Width = chain.mips.front().width;
        texture.Height = chain.mips.front().height;
        texture.MipLevels = static_cast<UINT>(chain.mips.size());
        texture.ArraySize = texture.SampleDesc.Count = 1;
        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        texture.Usage = D3D11_USAGE_IMMUTABLE;
        std::vector<D3D11_SUBRESOURCE_DATA> subresources;
        subresources.reserve(chain.mips.size());
        for (const auto& mip : chain.mips) {
            subresources.push_back({mip.bytes.data(), mip.width * 4, 0});
        }
        ComPtr<ID3D11Texture2D> image;
        if (FAILED(device->CreateTexture2D(&texture, subresources.data(), &image))) {
            return nullptr;
        }
        ComPtr<ID3D11ShaderResourceView> view;
        if (FAILED(device->CreateShaderResourceView(image.Get(), nullptr, &view))) {
            return nullptr;
        }
        return view;
    } catch (const std::exception&) {
        return nullptr;
    }
}

XMFLOAT4X4 camera_view_projection(const av::MapCamera& camera, unsigned width, unsigned height)
{
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(
        XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
        XMVectorSet(direction[0], direction[1], direction[2], 0.f),
        XMVectorSet(0.f, 1.f, 0.f, 0.f));
    if (camera.roll != 0.f) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
    const auto projection = XMMatrixPerspectiveFovRH(
        std::atan(tan_y) * 2.f, float(width) / float(height), .1f, 200.f);
    XMFLOAT4X4 matrix{};
    XMStoreFloat4x4(&matrix, view * projection);
    return matrix;
}

}

DrillDraw::DrillDraw(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), agents_(device, root), ground_shadows_(root)
{
    const auto vs = compile("vs", "vs_5_0");
    const auto ps = compile("ps", "ps_5_0");
    const auto ao_vs = compile("screen_vs", "vs_5_0");
    const auto ao_ps = compile("ssao_ps", "ps_5_0");
    require(device->CreateVertexShader(ao_vs->GetBufferPointer(), ao_vs->GetBufferSize(),
                                       nullptr, &ao_vs_), "Create arena SSAO vertex shader");
    require(device->CreatePixelShader(ao_ps->GetBufferPointer(), ao_ps->GetBufferSize(),
                                      nullptr, &ao_ps_), "Create arena SSAO pixel shader");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(),
                                       nullptr, &vs_), "Create drill vertex shader");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(),
                                      nullptr, &ps_), "Create drill pixel shader");
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"SURFACE", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 28, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"SURFACE", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 44, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"SURFACE", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 60, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(layout, static_cast<UINT>(std::size(layout)),
        vs->GetBufferPointer(), vs->GetBufferSize(), &layout_), "Create drill input layout");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &raster_), "Create drill rasterizer");
    const auto cloud_vs = compile("vs", "vs_5_0", cloud_shader, sizeof(cloud_shader) - 1, "Cloudburst");
    const auto cloud_ps = compile("ps", "ps_5_0", cloud_shader, sizeof(cloud_shader) - 1, "Cloudburst");
    require(device->CreateVertexShader(cloud_vs->GetBufferPointer(), cloud_vs->GetBufferSize(),
                                       nullptr, &cloud_vs_), "Create Cloudburst vertex shader");
    require(device->CreatePixelShader(cloud_ps->GetBufferPointer(), cloud_ps->GetBufferSize(),
                                      nullptr, &cloud_ps_), "Create Cloudburst pixel shader");
    const D3D11_INPUT_ELEMENT_DESC cloud_layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(cloud_layout, static_cast<UINT>(std::size(cloud_layout)),
        cloud_vs->GetBufferPointer(), cloud_vs->GetBufferSize(), &cloud_layout_), "Create Cloudburst layout");
    std::vector<SpriteVertex> sphere;
    const auto point = [](int x, int y) {
        const double u = double(x) / 48, v = double(y) / 32;
        const double phi = u * 2 * std::numbers::pi, theta = v * std::numbers::pi;
        return SpriteVertex{{float(-std::cos(phi) * std::sin(theta)), float(std::cos(theta)),
                             float(std::sin(phi) * std::sin(theta))}, {float(u), float(v)}};
    };
    for (int y = 0; y < 32; ++y) for (int x = 0; x < 48; ++x) {
        sphere.insert(sphere.end(), {point(x, y), point(x + 1, y), point(x + 1, y + 1),
                                     point(x, y), point(x + 1, y + 1), point(x, y + 1)});
    }
    cloud_vertex_count_ = static_cast<unsigned>(sphere.size());
    const D3D11_BUFFER_DESC cloud_buffer{static_cast<UINT>(sphere.size() * sizeof(SpriteVertex)),
                                        D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA cloud_data{sphere.data(), 0, 0};
    require(device->CreateBuffer(&cloud_buffer, &cloud_data, &cloud_vertices_), "Create Cloudburst sphere");
    const D3D11_BUFFER_DESC cloud_constant_desc{112, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&cloud_constant_desc, nullptr, &cloud_constants_), "Create Cloudburst constants");
    D3D11_SAMPLER_DESC cloud_sampler{};
    cloud_sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    cloud_sampler.AddressU = cloud_sampler.AddressV = cloud_sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    cloud_sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&cloud_sampler, &cloud_sampler_), "Create Cloudburst sampler");
    const auto cloud_root = av::pack_root(root) / "effects/local/jett-smoke";
    cloud_textures_[0] = load_emitter_texture(device, cloud_root / "puff.png");
    cloud_textures_[1] = load_emitter_texture(device, cloud_root / "wind.png");
    raster.DepthBias = -20;
    raster.SlopeScaledDepthBias = -5.f;
    require(device->CreateRasterizerState(&raster, &decal_raster_), "Create impact rasterizer");
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &effect_blend_), "Create drill effects blend");
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    require(device->CreateBlendState(&blend, &beam_blend_), "Create tracer beam blend");
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&depth, &effect_depth_), "Create drill effects depth");
    const D3D11_BUFFER_DESC constants{sizeof(GeometryConstants), D3D11_USAGE_DEFAULT,
                                      D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&constants, nullptr, &transform_), "Create drill transform");
    {
        crate_labels_ = {crate_label_texture(device, false), crate_label_texture(device, true)};
        D3D11_SAMPLER_DESC label{};
        label.Filter = D3D11_FILTER_ANISOTROPIC;
        label.MaxAnisotropy = 16;
        label.AddressU = label.AddressV = label.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        label.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&label, &crate_sampler_), "Create crate sampler");
        const D3D11_BUFFER_DESC cdesc{sizeof(CrateConstants), D3D11_USAGE_DEFAULT,
                                      D3D11_BIND_CONSTANT_BUFFER};
        require(device->CreateBuffer(&cdesc, nullptr, &crate_constants_), "Create crate constants");
        const D3D11_BUFFER_DESC bdesc{128 * sizeof(CrateOccluder), D3D11_USAGE_DEFAULT,
            D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED,
            sizeof(CrateOccluder)};
        require(device->CreateBuffer(&bdesc, nullptr, &crate_boxes_), "Create crate boxes");
        require(device->CreateShaderResourceView(crate_boxes_.Get(), nullptr, &crate_box_view_),
                "Create crate box view");
    }
    {
        const D3D11_BUFFER_DESC ldesc{sizeof(LightConstants), D3D11_USAGE_DEFAULT,
                                      D3D11_BIND_CONSTANT_BUFFER};
        require(device->CreateBuffer(&ldesc, nullptr, &light_constants_), "Create light constants");
        const auto svs = compile("shadow_vs", "vs_5_0");
        require(device->CreateVertexShader(svs->GetBufferPointer(), svs->GetBufferSize(), nullptr,
                                           &shadow_vs_), "Create block shadow vertex shader");
        const D3D11_TEXTURE2D_DESC sdesc{shadow_size, shadow_size, 1, 1, DXGI_FORMAT_R32_TYPELESS,
            {1, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE};
        ComPtr<ID3D11Texture2D> shadow;
        require(device->CreateTexture2D(&sdesc, nullptr, &shadow), "Create block shadow map");
        D3D11_DEPTH_STENCIL_VIEW_DESC dsv{DXGI_FORMAT_D32_FLOAT, D3D11_DSV_DIMENSION_TEXTURE2D};
        require(device->CreateDepthStencilView(shadow.Get(), &dsv, &shadow_dsv_), "Create block shadow dsv");
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{DXGI_FORMAT_R32_FLOAT, D3D11_SRV_DIMENSION_TEXTURE2D};
        srv.Texture2D.MipLevels = 1;
        require(device->CreateShaderResourceView(shadow.Get(), &srv, &shadow_srv_), "Create block shadow srv");
        D3D11_SAMPLER_DESC cmp{};
        cmp.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        cmp.AddressU = cmp.AddressV = cmp.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
        cmp.BorderColor[0] = cmp.BorderColor[1] = cmp.BorderColor[2] = cmp.BorderColor[3] = 1;
        cmp.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        cmp.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&cmp, &shadow_sampler_), "Create block shadow sampler");
    }

    const auto flash_vs = compile("vs", "vs_5_0", flash_shader, sizeof(flash_shader) - 1,
                                  "Drill flash");
    const auto flash_ps = compile("ps", "ps_5_0", flash_shader, sizeof(flash_shader) - 1,
                                  "Drill flash");
    require(device->CreateVertexShader(flash_vs->GetBufferPointer(), flash_vs->GetBufferSize(),
                                       nullptr, &flash_vs_), "Create flash vertex shader");
    require(device->CreatePixelShader(flash_ps->GetBufferPointer(), flash_ps->GetBufferSize(),
                                      nullptr, &flash_ps_), "Create flash pixel shader");
    const D3D11_BUFFER_DESC flash_buffer_desc{sizeof(FlashConstants), D3D11_USAGE_DEFAULT,
                                              D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&flash_buffer_desc, nullptr, &flash_constants_),
            "Create flash constants");
    D3D11_BLEND_DESC flash_blend{};
    flash_blend.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&flash_blend, &flash_blend_), "Create flash blend");
    D3D11_DEPTH_STENCIL_DESC flash_depth{};
    flash_depth.DepthEnable = FALSE;
    require(device->CreateDepthStencilState(&flash_depth, &flash_depth_), "Create flash depth");
    {
        D3D11_SAMPLER_DESC glow{};
        glow.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        glow.AddressU = glow.AddressV = glow.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        glow.MaxLOD = D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&glow, &flash_sampler_), "Create flash sampler");
        if (const auto file = find_flash_glow(root); !file.empty()) {
            flash_glow_ = load_emitter_texture(device, file);
        }
    }

    const auto burst_vs = compile("vs", "vs_5_0", burst_shader, sizeof(burst_shader) - 1,
                                  "Drill impact sprite");
    const auto burst_ps = compile("ps", "ps_5_0", burst_shader, sizeof(burst_shader) - 1,
                                  "Drill impact sprite");
    require(device->CreateVertexShader(burst_vs->GetBufferPointer(), burst_vs->GetBufferSize(),
                                       nullptr, &burst_vs_), "Create sprite vertex shader");
    require(device->CreatePixelShader(burst_ps->GetBufferPointer(), burst_ps->GetBufferSize(),
                                      nullptr, &burst_ps_), "Create sprite pixel shader");
    const D3D11_INPUT_ELEMENT_DESC sprite_layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32_FLOAT, 0, 20, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(sprite_layout, static_cast<UINT>(std::size(sprite_layout)),
        burst_vs->GetBufferPointer(), burst_vs->GetBufferSize(), &burst_layout_),
        "Create sprite input layout");
    const D3D11_BUFFER_DESC sprite_constants{sizeof(SpriteConstants), D3D11_USAGE_DEFAULT,
                                             D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&sprite_constants, nullptr, &burst_constants_),
            "Create sprite constants");
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &burst_sampler_), "Create sprite sampler");

    const auto emitter_vs = compile("vs", "vs_5_0", emitter_shader, sizeof(emitter_shader) - 1,
                                    "Drill blood emitters");
    const auto emitter_ps = compile("ps", "ps_5_0", emitter_shader, sizeof(emitter_shader) - 1,
                                    "Drill blood emitters");
    require(device->CreateVertexShader(emitter_vs->GetBufferPointer(), emitter_vs->GetBufferSize(),
                                       nullptr, &emitter_vs_), "Create emitter vertex shader");
    require(device->CreatePixelShader(emitter_ps->GetBufferPointer(), emitter_ps->GetBufferSize(),
                                      nullptr, &emitter_ps_), "Create emitter pixel shader");
    const D3D11_INPUT_ELEMENT_DESC emitter_layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(EmitterBatchVertex, corner),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EmitterBatchVertex, c),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EmitterBatchVertex, ax),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 2, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(EmitterBatchVertex, ay),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EmitterBatchVertex, p),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EmitterBatchVertex, g),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 5, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EmitterBatchVertex, k),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 6, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(EmitterBatchVertex, t),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 7, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(EmitterBatchVertex, x),
         D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(emitter_layout, static_cast<UINT>(std::size(emitter_layout)),
        emitter_vs->GetBufferPointer(), emitter_vs->GetBufferSize(), &emitter_layout_),
        "Create emitter input layout");
    const D3D11_BUFFER_DESC emitter_const_desc{sizeof(EmitterConstants), D3D11_USAGE_DEFAULT,
                                               D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&emitter_const_desc, nullptr, &emitter_constants_),
            "Create emitter constants");
    D3D11_BLEND_DESC emitter_blend{};
    emitter_blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&emitter_blend, &emitter_blend_), "Create emitter blend");

    std::vector<std::uint16_t> quad_indices;
    quad_indices.reserve(ImpactEmitters::MAXP * 6);
    for (std::size_t q = 0; q < ImpactEmitters::MAXP; ++q) {
        const auto base = static_cast<std::uint16_t>(q * 4);
        quad_indices.push_back(base);
        quad_indices.push_back(static_cast<std::uint16_t>(base + 1));
        quad_indices.push_back(static_cast<std::uint16_t>(base + 2));
        quad_indices.push_back(static_cast<std::uint16_t>(base + 2));
        quad_indices.push_back(static_cast<std::uint16_t>(base + 1));
        quad_indices.push_back(static_cast<std::uint16_t>(base + 3));
    }
    const D3D11_BUFFER_DESC index_desc{static_cast<UINT>(quad_indices.size() * sizeof(std::uint16_t)),
        D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA index_data{quad_indices.data(), 0, 0};
    require(device->CreateBuffer(&index_desc, &index_data, &emitter_indices_),
            "Create emitter index buffer");

    const auto layers = av::FileLayers::upward(root);
    if (const auto file = layers.resolve("aim-impact/bullet-hole.png")) {
        decal_texture_ = load_sprite(device, *file);
    }
    std::random_device rd;
    for (const auto& [set, dir] : {
             std::pair{&blood_headshot_, "aim-impact/val-headshot-blood"},
             std::pair{&blood_body_, "aim-impact/val-bodyshot-blood"},
             std::pair{&blood_leg_, "aim-impact/val-legshot-blood"}}) {
        const auto json_file = layers.resolve(std::string(dir) + "/emitters.json");
        if (!json_file) {
            continue;
        }
        try {
            const auto doc = av::read_json(*json_file);
            set->sim.emplace(doc, rd());
            const auto& names = set->sim->textures();
            for (std::size_t i = 0; i < names.size() && i < ImpactEmitters::NT; ++i) {
                if (names[i].empty()) {
                    continue;
                }
                if (const auto tex_file = layers.resolve(std::string(dir) + "/" + names[i])) {
                    set->textures[i] = load_emitter_texture(device, *tex_file);
                }
            }
            const D3D11_BUFFER_DESC vb_desc{
                static_cast<UINT>(ImpactEmitters::MAXP * 4 * sizeof(EmitterBatchVertex)),
                D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE};
            require(device->CreateBuffer(&vb_desc, nullptr, &set->vertex_buffer),
                    "Create emitter vertex buffer");
        } catch (const std::exception&) {
            set->sim.reset();
        }
    }

    const auto fx_path = root / "data/render/hit-fx.json";
    std::error_code error;
    if (!std::filesystem::is_regular_file(fx_path, error)) {
        return;
    }
    const auto fx = av::read_json(fx_path);
    const auto it = fx.find("headshot");
    if (it == fx.end()) {
        return;
    }
    const auto& headshot = *it;
    burst_frames_ = std::max(1u, headshot.value("frames", 18u));
    burst_columns_ = std::max(1u, headshot.value("columns", 6u));
    burst_rows_ = std::max(1u, headshot.value("rows", 3u));
    burst_life_ = std::clamp(headshot.value("lifeSeconds", .18), .01, 2.);
    burst_size_ = std::max(.01f, headshot.value("sizeMeters", 1.656f));
    burst_contact_ = std::clamp(headshot.value("contactY", .84375f), 0.f, 1.f);
    burst_lift_ = headshot.value("liftMeters", .025f);
    const auto directory = headshot.value("directory", std::string("aim-impact/headshots"));
    for (const auto& variant : headshot.value("variants", nlohmann::json::array())) {
        if (!variant.is_string()) {
            continue;
        }
        const auto file = layers.resolve(directory + "/" + variant.get<std::string>() + ".png");
        if (!file) {
            continue;
        }
        burst_atlases_.push_back(load_sprite(device, *file));
    }
}

av::sim::Vec3 tracer_world_start(const av::MapCamera& camera, float viewmodel_fov_degrees,
                                 const std::array<float, 3>& muzzle_view, const av::sim::Vec3& end)
{
    const float world_fov = std::clamp(camera.fov_16_9, 10.f, 170.f);
    const float vm_fov = std::clamp(viewmodel_fov_degrees, 10.f, 170.f);
    const double scale = std::tan(world_fov * (std::numbers::pi / 360.0)) /
                         std::tan(vm_fov * (std::numbers::pi / 360.0));
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(
        XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
        XMVectorSet(direction[0], direction[1], direction[2], 0.f),
        XMVectorSet(0.f, 1.f, 0.f, 0.f));
    if (camera.roll != 0) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const auto inv_view = XMMatrixInverse(nullptr, view);
    const auto cam_pt = XMVectorSet(
        static_cast<float>(muzzle_view[0] * scale),
        static_cast<float>(muzzle_view[1] * scale),
        muzzle_view[2], 1.f);
    XMFLOAT3 world_pt{};
    XMStoreFloat3(&world_pt, XMVector3TransformCoord(cam_pt, inv_view));
    const Vec3 muzzle{world_pt.x, world_pt.y, world_pt.z};
    const Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const double hit_dist = glm::length(end - eye);
    const double muzzle_dist = glm::length(muzzle - eye);
    if (muzzle_dist > 1e-4 && hit_dist < muzzle_dist * 1.05) {
        const double t = std::clamp(hit_dist / (muzzle_dist * 1.15), 0.0, 1.0);
        return glm::mix(eye, muzzle, t);
    }
    return muzzle;
}

void DrillDraw::resolve_tracers(std::span<DrillTracer> tracers, const av::MapCamera& camera,
                                float viewmodel_fov_degrees,
                                const std::optional<std::array<float, 3>>& muzzle_view,
                                std::span<const std::optional<std::array<float, 3>>> knife_views)
{
    for (auto& tracer : tracers) {
        if (tracer.id == 0) {
            continue;
        }
        if (const auto it = resolved_tracers_.find(tracer.id); it != resolved_tracers_.end()) {
            tracer.start = it->second;
        } else if (tracer.shooter) {
            // The muzzle is the one from the last draw. A target closer than the muzzle keeps the
            // shot origin so the tracer never points backwards.
            auto start = tracer.start;
            if (const auto muzzle = agents_.muzzle(tracer.shooter)) {
                const av::sim::Vec3 point{muzzle->x, muzzle->y, muzzle->z};
                if (glm::dot(tracer.end - point, tracer.end - tracer.start) > 0) {
                    start = point;
                }
            }
            resolved_tracers_.emplace(tracer.id, start);
            tracer.start = start;
        } else if (tracer.bladestorm &&
                   static_cast<std::size_t>(tracer.knife_index) < knife_views.size() &&
                   knife_views[static_cast<std::size_t>(tracer.knife_index)]) {
            const auto start = tracer_world_start(
                camera, viewmodel_fov_degrees,
                *knife_views[static_cast<std::size_t>(tracer.knife_index)], tracer.end);
            resolved_tracers_.emplace(tracer.id, start);
            tracer.start = start;
        } else if (muzzle_view) {
            const auto start = tracer_world_start(
                camera, viewmodel_fov_degrees, *muzzle_view, tracer.end);
            resolved_tracers_.emplace(tracer.id, start);
            tracer.start = start;
        }
    }
    std::erase_if(resolved_tracers_, [&](const auto& entry) {
        return std::ranges::none_of(tracers, [&](const DrillTracer& tracer) {
            return tracer.id == entry.first;
        });
    });
}

const av::agents::GroundShadows& DrillDraw::prepare_agent_shadows(
    ID3D11DeviceContext* context, av::AgentShadowMode mode, std::span<const av::agents::Instance> instances,
    const av::MapCamera& camera)
{
    ground_shadows_.prepare(context, mode, instances, camera.eye);
    return ground_shadows_;
}

void DrillDraw::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                     ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                     const av::MapCamera& camera, const av::MapEnvironment& environment,
                     std::span<const Triangle> blocks, std::span<const HitShape> shapes,
                     double seconds, std::span<const av::agents::Instance> agents,
                     std::span<const DrillTracer> tracers, std::span<const DrillDecal> decals,
                     std::span<const DrillFlashThrow> flash_throws, const FlashRules& flashRules,
                     const DrillBlind& blind, std::span<const DrillHitBurst> bursts, unsigned anisotropy,
                     bool ssao, bool map_shadows_bound,
                     std::span<const DrillBloodImpact> blood_impacts,
                     std::uint64_t effects_epoch, std::span<const HeadWallLine> head_wall_lines,
                     double player_floor, std::span<const CloudburstVisual> clouds,
                     bool target_pulse, std::optional<av::sim::Vec3> ball_color,
                     std::span<const std::optional<BlockSurface>> block_colors,
                     double agent_seconds, std::span<const CrateOccluder> crate_occluders,
                     const StudioLight* studio_light)
{
    studio_light_ = depth == nullptr ? studio_light : nullptr;
    if (!std::ranges::equal(crate_occluders, crate_uploaded_, [](const auto& a, const auto& b) {
            return a.box == b.box && a.axis == b.axis;
        })) {
        crate_uploaded_.assign(crate_occluders.begin(), crate_occluders.end());
        crate_count_ = static_cast<unsigned>(std::min<std::size_t>(crate_uploaded_.size(), 128));
        if (crate_count_) {
            ComPtr<ID3D11DeviceContext> immediate;
            device_->GetImmediateContext(&immediate);
            const D3D11_BOX range{0, 0, 0, crate_count_ * UINT(sizeof(CrateOccluder)), 1, 1};
            immediate->UpdateSubresource(crate_boxes_.Get(), 0, &range, crate_uploaded_.data(), 0, 0);
        }
    }
    update_blood_emitters(seconds, camera, blood_impacts, effects_epoch);
    std::span<const DrillHitBurst> active_bursts = bursts;
    if (!fallback_bursts_.empty()) {
        merged_bursts_.assign(bursts.begin(), bursts.end());
        merged_bursts_.insert(merged_bursts_.end(), fallback_bursts_.begin(), fallback_bursts_.end());
        active_bursts = merged_bursts_;
    }
    const bool mapped = depth != nullptr;
    if (!depth) {
        const auto samples = av::target_samples(target);
        if (!arena_depth_ || width != arena_width_ || height != arena_height_ || samples != arena_samples_) {
            arena_samples_ = samples;
            const D3D11_TEXTURE2D_DESC desc{width, height, 1, 1, DXGI_FORMAT_D32_FLOAT,
                {samples, 0}, D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL};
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
    for (std::size_t i = 0; i < blocks.size(); ++i) {
        const auto& block = blocks[i];
        const auto normal = glm::normalize(glm::cross(block[1] - block[0], block[2] - block[0]));
        const auto look = (i < block_colors.size() && block_colors[i]) ? *block_colors[i]
                                                                        : BlockSurface{};
        // studio-light-native-v1: Studio arenas light the block in the shader instead.
        const auto shade = studio_light_ ? 1.0 : .6 + .4 * std::abs(normal.y);
        const auto color = look.color * shade;
        const auto seam = look.seam * shade;
        const float size = look.simple ? -look.scale : look.scale;
        const double sine = std::sin(look.yaw), cosine = std::cos(look.yaw);
        for (const auto& p : block) {
            vertex(p, color);
            auto& v = mesh_.back();
            v.surface = {float(seam.x), float(seam.y), float(seam.z), size};
            if (look.style && look.half != Vec3{}) {
                const auto d = Vec3(p) - look.center;
                v.local = {float(d.x * cosine - d.z * sine), float(d.y),
                           float(d.x * sine + d.z * cosine), float(look.style)};
                v.half = {float(look.half.x), float(look.half.y), float(look.half.z), 0};
            }
            v.half[3] = studio_light_ ? 1.f : 0.f; // studio-light-native-v1: lit block
        }
    }
    shadow_vertices_ = mesh_.size();
    for (std::size_t shape_index = 0; shape_index < shapes.size(); ++shape_index) {
        const auto& shape = shapes[shape_index];
        const Vec3 default_color = shape.zone == HitZone::head ? Vec3{1, .57, .24}
                                                               : Vec3{.87, .24, .17};
        const Vec3 color = (ball_color && shape.kind == HitShapeKind::sphere) ? *ball_color
                                                                               : default_color;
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
        const double pulse = (target_pulse && shape.kind == HitShapeKind::sphere)
            ? 1.0 + std::sin((seconds / 3.0 + static_cast<double>(shape_index) * 0.618034) *
                             2.0 * std::numbers::pi) * 0.03
            : 1.0;
        const double radius = shape.radius * pulse;
        const auto ring = [&](int r, int i) {
            const double latitude = (r <= hemi ? r - hemi : r - hemi - 1) *
                                    (std::numbers::pi / 2 / hemi);
            const double longitude = i * (2 * std::numbers::pi / slices);
            const double rim = std::cos(latitude);
            const Vec3 normal{rim * std::cos(longitude), std::sin(latitude),
                             rim * std::sin(longitude)};
            const Vec3 p = normal * radius + Vec3{0, r <= hemi ? -half : half, 0};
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
        draw_geometry(context, target, depth, width, height, camera, false, ssao && !mapped);
    }
    agents_.draw(context, target, depth, width, height, camera, environment, mapped,
                 agent_seconds >= 0 ? agent_seconds : seconds, agents, anisotropy, &ground_shadows_, map_shadows_bound);
    draw_clouds(context, target, depth, width, height, camera, clouds);

    mesh_.clear();
    const Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    if (!head_wall_lines.empty()) {
        namespace theme = av::installer::theme;
        constexpr auto rgb = theme::platinum;
        const Vec3 cyan = Vec3{GetRValue(rgb), GetGValue(rgb), GetBValue(rgb)} / 255.0;
        const auto raw = av::map_forward(camera.yaw, camera.pitch);
        const Vec3 forward{raw[0], raw[1], raw[2]};
        const double tan_y = std::tan(camera.fov_16_9 * std::numbers::pi / 360) * 9 / 16;
        const auto ribbon = [&](const HeadWallLine& line, Vec3 color_start, Vec3 color_end,
                                float opacity, const Vec3& side, double pixels) {
            const auto half = [&](const Vec3& point) {
                return side * (std::max(.1, glm::dot(point - eye, forward)) * tan_y * pixels / 1080);
            };
            const auto u = half(line.start), v = half(line.end);
            const auto a = line.start - u, b = line.start + u, c = line.end - v, d = line.end + v;
            vertex(a, color_start, opacity);
            vertex(b, color_start, opacity);
            vertex(c, color_end, opacity);
            vertex(c, color_end, opacity);
            vertex(b, color_start, opacity);
            vertex(d, color_end, opacity);
        };
        // app/site/next/js/OkAdunfX.js:540 at 91eb5be.
        constexpr double cell = 32;
        constexpr double reach = 48 + cell * .71;
        for (const auto& line : head_wall_lines) {
            const double mx = (line.start.x + line.end.x) * .5;
            const double mz = (line.start.z + line.end.z) * .5;
            const double cx = (std::floor(mx / cell) + .5) * cell;
            const double cz = (std::floor(mz / cell) + .5) * cell;
            if (std::hypot(cx - eye.x, cz - eye.z) > reach) continue;
            const auto delta = glm::cross(line.end - line.start, eye - line.start);
            if (glm::dot(delta, delta) < 1e-10) continue;
            const auto side = glm::normalize(delta);
            const double b_start = std::abs(line.floorStart - player_floor) <= 1.2 ? 1 : .4;
            const double b_end = std::abs(line.floorEnd - player_floor) <= 1.2 ? 1 : .4;
            ribbon(line, {}, {}, .45f, side, 5);
            ribbon(line, cyan * b_start, cyan * b_end, .95f, side, 2.5);
        }
    }
    beam_mesh_.clear();
    for (const auto& tracer : tracers) {
        if (tracer.bladestorm || tracer.tourdeforce || tracer.contrail) {
            continue;
        }
        if (tracer.beam_alpha >= 0 && !tracer.look) {
            // tracer1p-v1: OkAdunfX.js R1/Qc/_1/L1 and the jc tone pass.
            const double age = seconds - tracer.seconds;
            auto delta = tracer.end - tracer.start;
            const double full = glm::length(delta);
            if (age < 0 || full < 1e-6) continue;
            const auto dir = delta / full;
            const auto start = tracer.start + dir * double(tracer.beam_forward);
            const double span = glm::dot(tracer.end - start, dir);
            const double life = std::min(tracer1p::post_impact_life, tracer1p::lifetime);
            if (span <= 0 || age >= life) continue;
            const double tail = std::max(tracer1p::speed, span / std::min(life, .025)) * age;
            if (tail >= span) continue;
            const double life_t = age / tracer1p::lifetime;
            const Vec3 hdr = Vec3{15, 3, .3} + (Vec3{1, 1, 1} - Vec3{15, 3, .3}) * life_t;
            const auto from = start + dir * tail;
            auto side = glm::cross(dir, from - eye);
            if (glm::dot(side, side) < 1e-16) continue;
            side = glm::normalize(side) * tracer1p::half_width;
            constexpr std::array along{0., .01, .025, .05, .1, 1.};
            constexpr int across = 12;
            const auto sample = [&](double u, double v) {
                const double t = tracer1p::cross_profile(v);
                const double k = u <= 0 ? 0 : std::pow(10 * u, .8);
                const double a = std::clamp(k * t * tracer.beam_alpha, 0., 1.);
                const auto mapped = tracer1p::ue_filmic(hdr * (t * a));
                const Vec3 color{tracer1p::to_srgb(mapped.x), tracer1p::to_srgb(mapped.y),
                                 tracer1p::to_srgb(mapped.z)};
                const auto p = from + (tracer.end - from) * u + side * (1 - 2 * v);
                beam_mesh_.push_back({{float(p.x), float(p.y), float(p.z)},
                                      {float(color.x), float(color.y), float(color.z), float(a)}});
            };
            for (std::size_t i = 1; i < along.size(); ++i) {
                for (int j = 1; j <= across; ++j) {
                    const double v0 = double(j - 1) / across, v1 = double(j) / across;
                    sample(along[i - 1], v0);
                    sample(along[i - 1], v1);
                    sample(along[i], v1);
                    sample(along[i - 1], v0);
                    sample(along[i], v1);
                    sample(along[i], v0);
                }
            }
            continue;
        }
        if (tracer.bot_alpha >= 0 && !tracer.look) {
            // bot-tracer-3p-v1: app/site/aim-tracers/bot-3p.mjs render() and its fragment shader,
            // sampled on a grid (u = 0 head .. 1 tail, e = distance from the centre line).
            constexpr double speed = 300, streak = 5, post_impact = .1, start_ahead = .05;
            constexpr double min_px = 5, max_px = 10, half_w = .1;
            static constexpr std::array<std::array<double, 3>, 16> ramp{{
                {255, 200, 110}, {255, 170, 70}, {255, 146, 46}, {255, 126, 34},
                {254, 118, 30}, {252, 108, 26}, {246, 94, 22}, {238, 76, 18},
                {228, 60, 14}, {216, 46, 12}, {202, 36, 10}, {188, 28, 9},
                {172, 22, 8}, {156, 18, 7}, {140, 15, 6}, {124, 12, 5}}};
            const Vec3 core_color{1, .72, .3};
            auto delta = tracer.end - tracer.start;
            const double dist = glm::length(delta);
            if (dist < start_ahead + .5) continue;
            const auto dir = delta / dist;
            const auto start = tracer.start + dir * start_ahead;
            const double len = dist - start_ahead;
            const double age = seconds - tracer.seconds;
            const double flight = len / speed;
            if (age < 0 || age >= flight + post_impact) continue;
            const double travelled = std::min(len, age * speed);
            const double tail_at = age <= flight ? std::max(0., travelled - streak)
                : std::min(len, std::max(0., len - streak) + (age - flight) / post_impact * streak);
            if (travelled - tail_at < .05) continue;
            const double fade = age <= flight ? 1 : 1 - (age - flight) / post_impact;
            const double alpha = tracer.bot_alpha * fade;
            if (alpha < .002) continue;
            const auto head = start + dir * travelled;
            const auto tail = start + dir * tail_at;
            auto side = glm::cross(dir, eye - head);
            if (glm::dot(side, side) < 1e-9) continue;
            side = glm::normalize(side);
            const double px_per_m = std::max(1.0, double(height))
                / (2 * std::tan(double(camera.fov_16_9) * std::numbers::pi / 360) * 9 / 16);
            const double min_k = min_px * .5 / px_per_m, max_k = max_px * .5 / px_per_m;
            const double dh = std::max(.05, glm::length(eye - head));
            const double dt = std::max(.05, glm::length(eye - tail));
            const double hh = std::max(min_k * dh, std::min(half_w, max_k * dh));
            const double ht = std::max(min_k * dt, std::min(half_w, max_k * dt));
            // fwidth(vUv.y): one pixel across the quad's full width.
            const double aa_h = std::max(1.2 / std::max(1.0, 2 * hh * px_per_m / dh), .015);
            const double aa_t = std::max(1.2 / std::max(1.0, 2 * ht * px_per_m / dt), .015);
            constexpr int along = 15, across = 8;
            const auto offsets = [&](double u) {
                const double taper = 1 - .3 * u, aa = aa_h + (aa_t - aa_h) * u;
                const double c = .06 * taper, h = .2 * taper;
                std::array<double, across> e{0, c - aa, c, c + aa, h - aa, h, h + aa, .5};
                for (auto& x : e) x = std::clamp(x, 0., .5);
                std::ranges::sort(e);
                return std::pair{e, aa};
            };
            const auto shade = [&](double u, double e, double aa, double width, double sign) {
                const double taper = 1 - .3 * u;
                const double hw = .2 * taper, c = .06 * taper;
                const double x = u * 15;
                const auto i = std::min<std::size_t>(std::size_t(x), 15);
                const auto j = std::min<std::size_t>(i + 1, 15);
                const double f = x - double(i);
                Vec3 color{(ramp[i][0] + (ramp[j][0] - ramp[i][0]) * f) / 255,
                           (ramp[i][1] + (ramp[j][1] - ramp[i][1]) * f) / 255,
                           (ramp[i][2] + (ramp[j][2] - ramp[i][2]) * f) / 255};
                const double prof = std::max(1 - glm::smoothstep(hw - aa, hw + aa, e),
                                             .25 * std::exp(-e * e / (2 * .16 * .16)));
                const double core = (1 - glm::smoothstep(c - aa, c + aa, e)) * (1 - .5 * u);
                color += (core_color - color) * (core * .55);
                const double a = std::clamp(prof * alpha * 1.35 * (1 - .12 * u), 0., 1.);
                const Vec3 display{tracer1p::to_srgb(color.x), tracer1p::to_srgb(color.y),
                                   tracer1p::to_srgb(color.z)};
                vertex(head + (tail - head) * u + side * (width * 2 * e * sign), display, float(a));
            };
            for (int k = 0; k < along; ++k) {
                const double u0 = double(k) / along, u1 = double(k + 1) / along;
                const auto [e0, aa0] = offsets(u0);
                const auto [e1, aa1] = offsets(u1);
                const double w0 = hh + (ht - hh) * u0, w1 = hh + (ht - hh) * u1;
                for (const double sign : {1.0, -1.0}) {
                    for (int m = 1; m < across; ++m) {
                        shade(u0, e0[m - 1], aa0, w0, sign);
                        shade(u0, e0[m], aa0, w0, sign);
                        shade(u1, e1[m], aa1, w1, sign);
                        shade(u0, e0[m - 1], aa0, w0, sign);
                        shade(u1, e1[m], aa1, w1, sign);
                        shade(u1, e1[m - 1], aa1, w1, sign);
                    }
                }
            }
            continue;
        }
        auto start = tracer.start;
        auto end = tracer.end;
        Vec3 color{1, .72, .35};
        double half_width = .009;
        const double age = seconds - tracer.seconds;
        float opacity = float(std::clamp(1 - age / DrillShotEffects::tracer_lifetime, 0., 1.));
        if (tracer.look) {
            const auto& look = *tracer.look;
            const auto delta = end - start;
            const auto span = glm::length(delta);
            if (span < .001 || age < 0) continue;
            const auto direction = delta / span;
            // app/site/aim-tracers/renderer.mjs:16,18-19 at 91eb5be.
            const double muzzle_gap = tracer.id ? .1 : 0;
            if (span <= muzzle_gap) continue;
            const auto segment = tracer_segment(look, span - muzzle_gap, age);
            end = start + direction * (muzzle_gap + segment.head);
            start += direction * (muzzle_gap + segment.tail);
            const auto& hex = look.color;
            unsigned rgb{};
            std::from_chars(hex.data() + 1, hex.data() + hex.size(), rgb, 16);
            color = Vec3((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255) * (look.brightness / 255);
            half_width = look.width * .5;
            opacity = float(segment.opacity);
        }
        const auto side = glm::cross(end - start, eye - start);
        if (glm::dot(side, side) < 1e-10) {
            continue;
        }
        const auto width = glm::normalize(side) * half_width;
        if (tracer.look) {
            // app/site/aim-tracers/renderer.mjs:10 at 91eb5be. Sample the soft
            // edge and tip in the existing colored geometry batch.
            constexpr std::array along{0., .06, .12, .88, .94, 1.};
            constexpr std::array across{0., .19, .38, .62, .81, 1.};
            const auto sample = [&](double u, double v) {
                const auto tip = glm::smoothstep(0., .12, u) * (1 - glm::smoothstep(.88, 1., u));
                const auto edge = 1 - glm::smoothstep(.12, .5, std::abs(v - .5));
                vertex(start + (end - start) * u + width * (2 * v - 1), color,
                       opacity * float(tip * edge));
            };
            for (std::size_t u = 1; u < along.size(); ++u) {
                for (std::size_t v = 1; v < across.size(); ++v) {
                    sample(along[u - 1], across[v - 1]);
                    sample(along[u - 1], across[v]);
                    sample(along[u], across[v]);
                    sample(along[u - 1], across[v - 1]);
                    sample(along[u], across[v]);
                    sample(along[u], across[v - 1]);
                }
            }
            continue;
        }
        vertex(start - width, color, .35f * opacity);
        vertex(start + width, color, .35f * opacity);
        vertex(end + width, color, opacity);
        vertex(start - width, color, .35f * opacity);
        vertex(end + width, color, opacity);
        vertex(end - width, color, opacity);
    }
    // Anti-flash drills (M5.6): the thrown curveball and its white burst.
    // port: app/site/next/js/BiMsX6Xn.js (beautified 245773-245800, 1066400) @f74986c
    const auto billboard = [&](Vec3 center, double size, Vec3 core, float coreAlpha,
                               Vec3 rim, float rimAlpha) {
        const auto toEye = eye - center;
        const double length = glm::length(toEye);
        if (length < .05) {
            return;
        }
        const auto forward = toEye / length;
        const auto right = glm::normalize(glm::cross(Vec3{0, 1, 0}, forward));
        const auto up = glm::normalize(glm::cross(forward, right));
        const auto corner = [&](int index, double scale) {
            const double x = index == 0 || index == 3 ? scale : -scale;
            const double y = index < 2 ? scale : -scale;
            return center + right * x + up * y;
        };
        // Inner quad: the hot core. Outer quad: a soft rim that fades to nothing.
        for (int i = 0; i < 4; ++i) {
            vertex(corner(i, size * .35), core, coreAlpha);
            vertex(corner((i + 1) % 4, size * .35), core, coreAlpha);
            vertex(center, core, coreAlpha);
        }
        for (int i = 0; i < 4; ++i) {
            vertex(corner(i, size), rim, 0.f);
            vertex(corner((i + 1) % 4, size), rim, 0.f);
            vertex(center, rim, rimAlpha);
        }
    };
    // port: app/site/next/js/CnrSARj_.js:26 (iF, hf flight trail) @91eb5be
    const auto ball = std::ranges::find_if(clouds, &CloudburstVisual::ball);
    if (ball == clouds.end()) {
        cloud_trail_.clear();
    } else {
        if (cloud_trail_.empty() || glm::length(cloud_trail_.front() - ball->position) >= .12) {
            if (!cloud_trail_.empty() && glm::length(cloud_trail_.front() - ball->position) > 3)
                cloud_trail_.clear();
            cloud_trail_.insert(cloud_trail_.begin(), ball->position);
            if (cloud_trail_.size() > 16) cloud_trail_.pop_back();
        }
        billboard(ball->position, .45, Vec3{1, 1, 1}, .9f, Vec3{.56, .74, .87}, .35f);
        for (std::size_t i = 1; i < cloud_trail_.size(); ++i) {
            const float opacity = .5f * (1.f - float(i - 1) / 16.f);
            const double size = .275 * (1.0 - double(i - 1) / 20.0);
            billboard(cloud_trail_[i], size, Vec3{1, 1, 1}, opacity,
                      Vec3{.56, .74, .87}, opacity * .35f);
        }
    }
    for (const auto& burst : active_bursts) {
        if (burst.kind == DrillHitBurst::Kind::reyna_orb) {
            const float bob = static_cast<float>(std::sin(seconds * 1.7 + burst.variant * 1.3) * 0.02);
            const Vec3 p{burst.point.x, burst.point.y + bob, burst.point.z};
            billboard(p, 0.52, Vec3{0.16, 0.0, 0.26}, 0.90f, Vec3{1.0, 0.22, 0.78}, 0.55f);
            billboard(p, 0.34, Vec3{1.0, 0.42, 0.88}, 0.95f, Vec3{0.55, 0.04, 0.45}, 0.70f);
            continue;
        }
        if (burst.kind == DrillHitBurst::Kind::reyna_beam) {
            // reyna-display.mjs: left hand in camera space (-0.14, -0.12, -0.34).
            const auto fwdArr = av::map_forward(camera.yaw, camera.pitch);
            const Vec3 camFwd{fwdArr[0], fwdArr[1], fwdArr[2]};
            const Vec3 camRight{std::cos(camera.yaw), 0.0, -std::sin(camera.yaw)};
            const Vec3 camUp{
                camRight.y * camFwd.z - camRight.z * camFwd.y,
                camRight.z * camFwd.x - camRight.x * camFwd.z,
                camRight.x * camFwd.y - camRight.y * camFwd.x,
            };
            const Vec3 hand{
                camera.eye[0] - camRight.x * 0.14 - camUp.x * 0.12 + camFwd.x * 0.34,
                camera.eye[1] - camRight.y * 0.14 - camUp.y * 0.12 + camFwd.y * 0.34,
                camera.eye[2] - camRight.z * 0.14 - camUp.z * 0.12 + camFwd.z * 0.34,
            };
            for (int k = 1; k <= 12; ++k) {
                const double u = static_cast<double>(k) / 13.0;
                const double wave = std::sin(u * 6.2831853 - seconds * 8.0) * 0.03;
                const Vec3 pt{
                    std::lerp(burst.point.x, hand.x, u) + camRight.x * wave,
                    std::lerp(burst.point.y, hand.y, u) + camUp.y * wave,
                    std::lerp(burst.point.z, hand.z, u) + camRight.z * wave,
                };
                billboard(pt, 0.08 + (1.0 - u) * 0.05,
                          Vec3{1.0, 0.45, 0.90}, 0.90f, Vec3{0.55, 0.05, 0.45}, 0.50f);
            }
            continue;
        }
        // agent-world-fx-v1: Iso orbs/shield and Raze satchel/rocket/blast are drawn by AgentWorldFx.
        if (burst.kind == DrillHitBurst::Kind::iso_orb || burst.kind == DrillHitBurst::Kind::iso_shield ||
            burst.kind == DrillHitBurst::Kind::raze_satchel || burst.kind == DrillHitBurst::Kind::raze_rocket ||
            burst.kind == DrillHitBurst::Kind::raze_boom) {
            continue;
        }
        if (burst.kind == DrillHitBurst::Kind::cloud_ball) {
            billboard(burst.point, burst.scale, Vec3{0.92, 0.96, 1.0}, 0.95f,
                      Vec3{0.55, 0.74, 0.87}, 0.7f);
            continue;
        }
        if (burst.kind == DrillHitBurst::Kind::cloud_zone) {
            billboard(burst.point, burst.scale * 2.0, Vec3{0.78, 0.85, 0.92}, 0.92f,
                      Vec3{0.55, 0.74, 0.87}, 0.45f);
            continue;
        }
        if (burst.kind == DrillHitBurst::Kind::hold_dot) {
            continue;
        }
        if (burst.headshot) continue;
        const auto age = seconds - burst.seconds;
        const auto opacity = static_cast<float>(std::clamp(1 - age / .12, 0., 1.));
        billboard(burst.point, .09 + age * .3, Vec3{1, .88, .66}, opacity,
                  Vec3{1, .3, .12}, opacity * .5f);
    }
    // port: app/site/next/js/OkAdunfX.js (the phoenix projectile, Rt and the apply loop):
    // an orange ball with a wide glow, a cream shine, a warm ribbon trail and a hot pop.
    struct FlashQuad {
        Vec3 center;
        double size;
        Vec3 color;
        float alpha;
    };
    std::vector<FlashQuad> flash_quads;
    {
        const Vec3 ball_color{.867, .416, .251};   // #dd6a40
        const Vec3 rim_edge{.753, .188, .165};     // #c0302a
        const Vec3 rim_hot{.855, .322, .184};      // #da522f
        const Vec3 trail_warm{.694, .149, .122};   // #b1261f
        const Vec3 shine{.945, .863, .682};        // #f1dcae
        constexpr double ball_radius = .14, glow_scale = 6, trail_seconds = .5;
        constexpr int trail_samples = 20;
        constexpr double trail_half_width = .26, pop_seconds = .18, pop_size = 3;
        const auto arc = [&](const DrillFlashThrow& flash, double t) {
            return flash_arc_point(flashRules, flash.origin, flash.yaw, flash.right, flash.scale,
                                   std::clamp(t, 0.0, flashRules.pop));
        };
        for (const auto& flash : flash_throws) {
            const double age = seconds - flash.thrownAt;
            if (age < 0) {
                continue;
            }
            if (age < flashRules.pop) {
                const auto ball = arc(flash, age);
                const double glow = std::min(1.0, age / flashRules.pop) * .6;
                flash_quads.push_back({ball, ball_radius * 2, ball_color, 1.f});
                flash_quads.push_back({ball, ball_radius * 2 * glow_scale,
                                       rim_edge + (rim_hot - rim_edge) * glow, 1.f});
                flash_quads.push_back({ball, .5, shine, 1.f});
                const double window = std::min(trail_seconds, age);
                for (int i = 0; i <= trail_samples; ++i) {
                    const double k = double(i) / trail_samples;
                    const auto point = arc(flash, age - window * k);
                    flash_quads.push_back({point, trail_half_width * 2 * (1 - k), trail_warm,
                                           float(1 - k)});
                }
            } else {
                const double burst = age - flashRules.pop;
                if (burst <= pop_seconds) {
                    const double k = burst / pop_seconds;
                    flash_quads.push_back({flash.target, pop_size * (.35 + .65 * k), rim_hot,
                                           float((1 - k) * (1 - k))});
                }
            }
        }
    }
    (void)blind;
    if (!beam_mesh_.empty()) {
        beam_begin_ = mesh_.size();
        mesh_.insert(mesh_.end(), beam_mesh_.begin(), beam_mesh_.end());
    }
    if (!mesh_.empty()) {
        draw_geometry(context, target, depth, width, height, camera, true);
    }
    beam_begin_ = static_cast<std::size_t>(-1);
    if (!flash_quads.empty() && flash_glow_ && depth) {
        const auto fwd = av::map_forward(camera.yaw, camera.pitch);
        const Vec3 forward{fwd[0], fwd[1], fwd[2]};
        auto side = glm::cross(forward, Vec3{0, 1, 0});
        if (glm::length(side) < 1e-6) {
            side = glm::cross(forward, Vec3{0, 0, 1});
        }
        const auto right = glm::normalize(side);
        const auto up = glm::cross(right, forward);
        const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
        const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
                                                         float(width) / height, .1f, 200);
        auto view = XMMatrixLookToRH(
            XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1),
            XMVectorSet(forward.x, forward.y, forward.z, 0), XMVectorSet(0, 1, 0, 0));
        if (camera.roll != 0) {
            view = view * XMMatrixRotationZ(camera.roll);
        }
        XMFLOAT4X4 matrix;
        XMStoreFloat4x4(&matrix, view * projection);
        context->OMSetRenderTargets(1, &target, depth);
        context->OMSetBlendState(effect_blend_.Get(), nullptr, UINT_MAX);
        context->OMSetDepthStencilState(effect_depth_.Get(), 0);
        const D3D11_VIEWPORT flash_viewport{0, 0, float(width), float(height), 0, 1};
        context->RSSetViewports(1, &flash_viewport);
        context->RSSetState(raster_.Get());
        context->IASetInputLayout(burst_layout_.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(burst_vs_.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, burst_constants_.GetAddressOf());
        context->PSSetShader(burst_ps_.Get(), nullptr, 0);
        context->PSSetConstantBuffers(0, 1, burst_constants_.GetAddressOf());
        context->PSSetSamplers(0, 1, burst_sampler_.GetAddressOf());
        context->PSSetShaderResources(0, 1, flash_glow_.GetAddressOf());
        SpriteConstants constants{};
        std::memcpy(&constants.camera, &matrix, sizeof(matrix));
        constants.uv = {1, 1, 0, 0};
        for (const auto& quad : flash_quads) {
            const auto x = right * (quad.size * .5), y = up * (quad.size * .5);
            const auto push = [&](const Vec3& p, float u, float v) {
                burst_mesh_.push_back({{float(p.x), float(p.y), float(p.z)}, {u, v}, quad.alpha});
            };
            const auto a = quad.center - x - y, b = quad.center + x - y;
            const auto c = quad.center + x + y, d = quad.center - x + y;
            push(a, 0, 1); push(b, 1, 1); push(c, 1, 0);
            push(a, 0, 1); push(c, 1, 0); push(d, 0, 0);
            if (burst_mesh_.size() > burst_capacity_) {
                burst_capacity_ = static_cast<unsigned>(burst_mesh_.size() * 2);
                const D3D11_BUFFER_DESC desc{burst_capacity_ * static_cast<UINT>(sizeof(SpriteVertex)),
                    D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE};
                require(device_->CreateBuffer(&desc, nullptr, burst_vertices_.ReleaseAndGetAddressOf()),
                        "Create sprite vertex buffer");
            }
            D3D11_MAPPED_SUBRESOURCE mapping{};
            require(context->Map(burst_vertices_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping),
                    "Map sprite vertices");
            std::memcpy(mapping.pData, burst_mesh_.data(), burst_mesh_.size() * sizeof(SpriteVertex));
            context->Unmap(burst_vertices_.Get(), 0);
            constants.tint = {float(quad.color.x), float(quad.color.y), float(quad.color.z), 0.f};
            context->UpdateSubresource(burst_constants_.Get(), 0, nullptr, &constants, 0, 0);
            constexpr UINT stride = sizeof(SpriteVertex), offset = 0;
            context->IASetVertexBuffers(0, 1, burst_vertices_.GetAddressOf(), &stride, &offset);
            context->Draw(static_cast<UINT>(burst_mesh_.size()), 0);
            burst_mesh_.clear();
        }
        ID3D11ShaderResourceView* none = nullptr;
        context->PSSetShaderResources(0, 1, &none);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(nullptr, 0);
    }
    draw_impact_sprites(context, target, depth, width, height, camera, seconds, decals,
                        active_bursts);
    draw_blood_emitters(context, target, depth, width, height, camera);
    for (const auto& burst : active_bursts) {
        if (burst.kind != DrillHitBurst::Kind::hold_dot) {
            continue;
        }
        const auto toEye = eye - burst.point;
        const double length = glm::length(toEye);
        if (length < .05) {
            continue;
        }
        const auto forward = toEye / length;
        Vec3 upRef{0, 1, 0};
        if (std::abs(forward.y) > .99) {
            upRef = {1, 0, 0};
        }
        const auto right = glm::normalize(glm::cross(upRef, forward));
        const auto up = glm::normalize(glm::cross(forward, right));
        const double radius = std::tan(static_cast<double>(burst.scale) * (std::numbers::pi / 180.0)) * length;
        const Vec3 color = burst.headshot
            ? Vec3{0x39 / 255.0, 1.0, 0x88 / 255.0}
            : Vec3{1.0, 0x3b / 255.0, 0x30 / 255.0};
        mesh_.clear();
        constexpr int kSegs = 64;
        for (int i = 0; i < kSegs; ++i) {
            const double a0 = (static_cast<double>(i) / kSegs) * 2.0 * std::numbers::pi;
            const double a1 = (static_cast<double>(i + 1) / kSegs) * 2.0 * std::numbers::pi;
            const Vec3 p0 = burst.point + (right * std::cos(a0) + up * std::sin(a0)) * radius;
            const Vec3 p1 = burst.point + (right * std::cos(a1) + up * std::sin(a1)) * radius;
            vertex(p0, color, 0.85f);
            vertex(p1, color, 0.85f);
            vertex(burst.point, color, 0.85f);
        }
        draw_geometry(context, target, nullptr, width, height, camera, true, false);
    }
}

void DrillDraw::draw_clouds(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                            ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                            const av::MapCamera& camera, std::span<const CloudburstVisual> clouds)
{
    if (clouds.empty() || !cloud_textures_[0] || !cloud_textures_[1]) return;
    struct Constants {
        XMFLOAT4X4 camera;
        std::array<float, 4> center_radius, eye_time, params;
    } constants{};
    constants.camera = camera_view_projection(camera, width, height);
    constexpr UINT stride = sizeof(SpriteVertex), offset = 0;
    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(raster_.Get());
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->IASetVertexBuffers(0, 1, cloud_vertices_.GetAddressOf(), &stride, &offset);
    context->IASetInputLayout(cloud_layout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(cloud_vs_.Get(), nullptr, 0);
    context->PSSetShader(cloud_ps_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, cloud_constants_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, cloud_constants_.GetAddressOf());
    ID3D11ShaderResourceView* textures[]{cloud_textures_[0].Get(), cloud_textures_[1].Get()};
    context->VSSetShaderResources(0, 2, textures);
    context->PSSetShaderResources(0, 2, textures);
    context->VSSetSamplers(0, 1, cloud_sampler_.GetAddressOf());
    context->PSSetSamplers(0, 1, cloud_sampler_.GetAddressOf());
    for (const auto& cloud : clouds) {
        constants.center_radius = {float(cloud.position.x), float(cloud.position.y),
                                   float(cloud.position.z), float(cloud.radius)};
        constants.eye_time = {camera.eye[0], camera.eye[1], camera.eye[2], float(cloud.age)};
        constants.params = {float(cloud.telegraph), cloud.ball ? 1.f : 0.f, 0, 0};
        context->UpdateSubresource(cloud_constants_.Get(), 0, nullptr, &constants, 0, 0);
        context->Draw(cloud_vertex_count_, 0);
    }
    ID3D11ShaderResourceView* none[2]{};
    context->VSSetShaderResources(0, 2, none);
    context->PSSetShaderResources(0, 2, none);
}

std::size_t DrillDraw::blood_live_count() const
{
    std::size_t total = 0;
    for (const auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
        if (set->sim) {
            total += set->sim->live();
        }
    }
    return total;
}

void DrillDraw::clear_blood_emitters()
{
    for (auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
        if (set->sim) {
            set->sim->clear();
        }
        set->cpu_vertices.clear();
    }
    fallback_bursts_.clear();
    merged_bursts_.clear();
    fallback_previous_burst_ = -1;
    last_blood_impact_id_ = 0;
    last_effects_epoch_ = 0;
    blood_anchor_last_.clear();
}

void DrillDraw::update_blood_emitters(double seconds, const av::MapCamera& camera,
                                      std::span<const DrillBloodImpact> blood_impacts,
                                      std::uint64_t effects_epoch)
{
    if (effects_epoch != 0 && effects_epoch != last_effects_epoch_) {
        if (last_effects_epoch_ != 0) {
            for (auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
                if (set->sim) {
                    set->sim->clear();
                }
                set->cpu_vertices.clear();
            }
            fallback_bursts_.clear();
            fallback_previous_burst_ = -1;
            last_blood_impact_id_ = 0;
            blood_anchor_last_.clear();
        }
        last_effects_epoch_ = effects_epoch;
    }

    const Vec3 camera_eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    for (const auto& impact : blood_impacts) {
        if (impact.id <= last_blood_impact_id_) {
            continue;
        }
        last_blood_impact_id_ = impact.id;
        auto* set = impact.zone == HitZone::head ? &blood_headshot_
                  : impact.zone == HitZone::legs ? &blood_leg_
                                                 : &blood_body_;
        const double spawn_tick = seconds_to_impact_tick(impact.seconds);
        const auto key = blood_anchor_key(impact.actor, impact.zone);
        if (key) {
            const auto pose = std::ranges::find(blood_anchors_, impact.actor, &BloodAnchorPose::actor);
            if (pose != blood_anchors_.end()) {
                blood_anchor_last_.try_emplace(
                    key, BloodAnchorLast{pose->zone[static_cast<std::size_t>(impact.zone)], pose->yaw});
            }
        }
        if (set->sim &&
            set->sim->spawn(impact.point, spawn_tick, impact.direction, camera_eye, key)) {
            continue;
        }
        const bool headshot = impact.zone == HitZone::head && !burst_atlases_.empty();
        unsigned variant = 0;
        if (headshot) {
            const auto variants = static_cast<unsigned>(burst_atlases_.size());
            variant = std::uniform_int_distribution<unsigned>(0, variants - 1)(fallback_random_);
            if (variants > 1 && static_cast<int>(variant) == fallback_previous_burst_) {
                variant = (variant + 1) % variants;
            }
            fallback_previous_burst_ = static_cast<int>(variant);
        }
        if (fallback_bursts_.size() >= 24) {
            fallback_bursts_.erase(fallback_bursts_.begin());
        }
        fallback_bursts_.push_back({impact.point, variant, impact.seconds, headshot});
    }

    // Blood follows the part it hit. An actor that is gone leaves its blood where it was.
    for (auto it = blood_anchor_last_.begin(); it != blood_anchor_last_.end();) {
        const auto key = it->first;
        const bool live = std::ranges::any_of(blood_impacts, [key](const DrillBloodImpact& impact) {
            return blood_anchor_key(impact.actor, impact.zone) == key;
        });
        if (!live) {
            it = blood_anchor_last_.erase(it);
            continue;
        }
        const auto actor = static_cast<std::uint32_t>((key - 1) >> 2);
        const auto zone = static_cast<std::size_t>((key - 1) & 3);
        const auto pose = std::ranges::find(blood_anchors_, actor, &BloodAnchorPose::actor);
        if (pose != blood_anchors_.end() && zone < pose->zone.size()) {
            auto& last = it->second;
            for (auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
                if (set->sim) {
                    set->sim->follow(key, last.origin, pose->zone[zone], pose->yaw - last.yaw);
                }
            }
            last = {pose->zone[zone], pose->yaw};
        }
        ++it;
    }

    std::erase_if(fallback_bursts_, [this, seconds](const DrillHitBurst& burst) {
        const double life = burst.headshot ? double(burst_life_) : 0.12;
        return seconds - burst.seconds >= life;
    });

    const double tick = seconds_to_impact_tick(seconds);
    for (auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
        if (set->sim) {
            set->sim->update(tick, camera);
        }
    }
}

void DrillDraw::draw_blood_emitters(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                    ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                                    const av::MapCamera& camera)
{
    if (!width || !height || !emitter_vs_ || !emitter_ps_) {
        return;
    }

    bool any_draw = false;
    constexpr std::array<std::array<float, 2>, 4> corners{{
        {-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f}
    }};
    for (auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
        set->cpu_vertices.clear();
        if (!set->sim || !set->vertex_buffer) {
            continue;
        }
        for (const auto& v : set->sim->vertices()) {
            const int tex_idx = static_cast<int>(std::lround(v.x[1]));
            if (tex_idx < 0 || tex_idx >= ImpactEmitters::NT || !set->textures[tex_idx]) {
                continue;
            }
            if (set->cpu_vertices.size() >= ImpactEmitters::MAXP * 4) {
                break;
            }
            for (const auto& corner : corners) {
                EmitterBatchVertex bv{};
                bv.corner[0] = corner[0];
                bv.corner[1] = corner[1];
                std::memcpy(bv.c, v.c, sizeof(v.c));
                std::memcpy(bv.ax, v.ax, sizeof(v.ax));
                std::memcpy(bv.ay, v.ay, sizeof(v.ay));
                std::memcpy(bv.p, v.p, sizeof(v.p));
                std::memcpy(bv.g, v.g, sizeof(v.g));
                std::memcpy(bv.k, v.k, sizeof(v.k));
                std::memcpy(bv.t, v.t, sizeof(v.t));
                std::memcpy(bv.x, v.x, sizeof(v.x));
                set->cpu_vertices.push_back(bv);
            }
        }
        if (!set->cpu_vertices.empty()) {
            any_draw = true;
        }
    }
    if (!any_draw) {
        return;
    }

    const auto matrix = camera_view_projection(camera, width, height);
    EmitterConstants constants{};
    std::memcpy(&constants.view_projection, &matrix, sizeof(matrix));
    context->UpdateSubresource(emitter_constants_.Get(), 0, nullptr, &constants, 0, 0);

    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(emitter_blend_.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(effect_depth_.Get(), 0);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(raster_.Get());
    context->IASetInputLayout(emitter_layout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetIndexBuffer(emitter_indices_.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->VSSetShader(emitter_vs_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, emitter_constants_.GetAddressOf());
    context->PSSetShader(emitter_ps_.Get(), nullptr, 0);
    context->PSSetSamplers(0, 1, burst_sampler_.GetAddressOf());

    constexpr UINT stride = sizeof(EmitterBatchVertex);
    constexpr UINT offset = 0;
    for (auto* set : {&blood_headshot_, &blood_body_, &blood_leg_}) {
        if (set->cpu_vertices.empty()) {
            continue;
        }
        D3D11_MAPPED_SUBRESOURCE mapping{};
        require(context->Map(set->vertex_buffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping),
                "Map blood emitter vertices");
        std::memcpy(mapping.pData, set->cpu_vertices.data(),
                    set->cpu_vertices.size() * sizeof(EmitterBatchVertex));
        context->Unmap(set->vertex_buffer.Get(), 0);

        std::array<ID3D11ShaderResourceView*, ImpactEmitters::NT> srvs{};
        for (std::size_t i = 0; i < ImpactEmitters::NT; ++i) {
            srvs[i] = set->textures[i].Get();
        }
        context->PSSetShaderResources(0, ImpactEmitters::NT, srvs.data());
        context->IASetVertexBuffers(0, 1, set->vertex_buffer.GetAddressOf(), &stride, &offset);
        const auto quad_count = static_cast<UINT>(set->cpu_vertices.size() / 4);
        context->DrawIndexed(quad_count * 6, 0, 0);
    }

    std::array<ID3D11ShaderResourceView*, ImpactEmitters::NT> unbind{};
    context->PSSetShaderResources(0, ImpactEmitters::NT, unbind.data());
    context->IASetIndexBuffer(nullptr, DXGI_FORMAT_R16_UINT, 0);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
}

void DrillDraw::draw_impact_sprites(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                    ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                                    const av::MapCamera& camera, double seconds,
                                    std::span<const DrillDecal> decals,
                                    std::span<const DrillHitBurst> bursts)
{
    if ((decals.empty() && (bursts.empty() || burst_atlases_.empty())) || !width || !height) {
        return;
    }
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    const auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1),
        XMVectorSet(direction[0], direction[1], direction[2], 0), XMVectorSet(0, 1, 0, 0));
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
                                                     float(width) / height, .1f, 200);
    XMFLOAT4X4 matrix;
    XMStoreFloat4x4(&matrix, view * projection);

    const Vec3 forward{direction[0], direction[1], direction[2]};
    auto side = glm::cross(forward, Vec3{0, 1, 0});
    if (glm::length(side) < 1e-6) {
        side = glm::cross(forward, Vec3{0, 0, 1});
    }
    const auto right = glm::normalize(side);
    const auto up = glm::cross(right, forward);
    const Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const auto half = double(burst_size_) * .5;
    const auto lift_offset = double(burst_size_) * (double(burst_contact_) - .5);

    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(effect_blend_.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(effect_depth_.Get(), 0);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(raster_.Get());
    context->IASetInputLayout(burst_layout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(burst_vs_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, burst_constants_.GetAddressOf());
    context->PSSetShader(burst_ps_.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, burst_constants_.GetAddressOf());
    context->PSSetSamplers(0, 1, burst_sampler_.GetAddressOf());

    const auto append_quad = [&](const Vec3& center, const Vec3& x, const Vec3& y, float alpha) {
        const auto a = center - x - y, b = center + x - y;
        const auto c = center + x + y, d = center - x + y;
        const auto push = [&](const Vec3& p, float u, float v) {
            burst_mesh_.push_back({{float(p.x), float(p.y), float(p.z)}, {u, v}, alpha});
        };
        push(a, 0, 1);
        push(b, 1, 1);
        push(c, 1, 0);
        push(a, 0, 1);
        push(c, 1, 0);
        push(d, 0, 0);
    };
    const auto draw_sprites = [&](const SpriteConstants& constants, ID3D11ShaderResourceView* atlas) {
        if (burst_mesh_.empty()) return;
        if (burst_mesh_.size() > burst_capacity_) {
            burst_capacity_ = static_cast<unsigned>(burst_mesh_.size() * 2);
            const D3D11_BUFFER_DESC desc{burst_capacity_ * static_cast<UINT>(sizeof(SpriteVertex)),
                D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE};
            require(device_->CreateBuffer(&desc, nullptr, burst_vertices_.ReleaseAndGetAddressOf()),
                    "Create sprite vertex buffer");
        }
        D3D11_MAPPED_SUBRESOURCE mapping{};
        require(context->Map(burst_vertices_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping),
                "Map sprite vertices");
        std::memcpy(mapping.pData, burst_mesh_.data(),
                    burst_mesh_.size() * sizeof(SpriteVertex));
        context->Unmap(burst_vertices_.Get(), 0);
        context->UpdateSubresource(burst_constants_.Get(), 0, nullptr, &constants, 0, 0);
        constexpr UINT stride = sizeof(SpriteVertex), offset = 0;
        context->IASetVertexBuffers(0, 1, burst_vertices_.GetAddressOf(), &stride, &offset);
        context->PSSetShaderResources(0, 1, &atlas);
        context->Draw(static_cast<UINT>(burst_mesh_.size()), 0);
        burst_mesh_.clear();
    };

    SpriteConstants constants{};
    std::memcpy(&constants.camera, &matrix, sizeof(matrix));
    constants.uv = {1, 1, 0, 0};
    const auto decal_tint = !decals.empty() && decals.front().tint
        ? *decals.front().tint : Vec3{23. / 255, 18. / 255, 15. / 255};
    constants.tint = {float(decal_tint.x), float(decal_tint.y), float(decal_tint.z),
                      decal_texture_ ? 0.f : 1.f};
    for (const auto& decal : decals) {
        const auto alpha = decal.opacity(seconds);
        if (alpha <= 0 || seconds < decal.seconds) continue;
        const auto& point = decal.impact.point;
        const auto n = glm::normalize(decal.impact.normal);
        const auto rotation = n.z < -1. + 1e-10 ? glm::dquat{0, 0, -1, 0}
            : glm::normalize(glm::dquat{1 + n.z, -n.y, n.x, 0});
        const double hash = std::sin(glm::dot(point, Vec3{12.9898, 78.233, 37.719})) * 43758.5453;
        const double angle = (hash - std::floor(hash)) * 2 * std::numbers::pi;
        const double extent = decal.size * .5;
        const auto x = rotation * Vec3{std::cos(angle), std::sin(angle), 0} * extent;
        const auto y = rotation * Vec3{-std::sin(angle), std::cos(angle), 0} * extent;
        append_quad(point, x, y, alpha);
    }
    context->RSSetState(decal_raster_.Get());
    draw_sprites(constants, decal_texture_.Get());
    context->RSSetState(raster_.Get());
    constants.tint = {1, 1, 1, 0};

    for (const auto& burst : bursts) {
        const auto age = seconds - burst.seconds;
        if (!burst.headshot || burst_atlases_.empty() || age < 0 || age >= burst_life_) continue;
        const auto frame = std::min(burst_frames_ - 1,
            static_cast<unsigned>(age / burst_life_ * burst_frames_));
        const auto column = frame % burst_columns_, row = frame / burst_columns_;
        constants.uv = {1.f / burst_columns_, 1.f / burst_rows_,
                        float(column) / burst_columns_, float(row) / burst_rows_};
        auto away = eye - burst.point;
        const auto length = glm::length(away);
        const Vec3 toward = length > 1e-9 ? away / length * double(burst_lift_) : Vec3{};
        append_quad(burst.point + toward + up * lift_offset, right * half, up * half, 1.f);
        draw_sprites(constants, burst_atlases_[burst.variant % burst_atlases_.size()].Get());
    }
    ID3D11ShaderResourceView* none = nullptr;
    context->PSSetShaderResources(0, 1, &none);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    context->RSSetState(nullptr);
}

void DrillDraw::draw_geometry(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                              const av::MapCamera& camera, bool effects, bool ssao)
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
    GeometryConstants constants{};
    XMStoreFloat4x4(&constants.view_projection, view * projection);
    if (!effects) {
        constants.shadows = ground_shadows_.parameters();
    }
    if (ssao) {
        arena_ao_.reset(device_.Get(), (width + 1) / 2, (height + 1) / 2);
        XMFLOAT4X4 proj;
        XMStoreFloat4x4(&proj, projection);
        constants.ssao = arena_ao_.parameters(proj, width, height);
    }
    context->UpdateSubresource(transform_.Get(), 0, nullptr, &constants, 0, 0);
    // studio-light-native-v1: light constants, and the block shadow map (BiMsX6Xn.js UL: an
    // orthographic sun camera fitted to the arena bounds plus 8 m, 4096 texels, bias -5e-4,
    // normal bias .05). Redrawn only when the block triangles or the sun change.
    LightConstants light{};
    const bool lit = studio_light_ && !effects;
    if (lit) {
        const auto& l = *studio_light_;
        const auto f4 = [](const Vec3& v, float w = 0) {
            return std::array<float, 4>{float(v.x), float(v.y), float(v.z), w};
        };
        light.sun_direction = f4(l.sun_direction, 1);
        light.sun = f4(l.sun);
        light.sky = f4(l.sky);
        light.fill_back_direction = f4(l.fill_back_direction);
        light.fill_back = f4(l.fill_back);
        light.fill_side_direction = f4(l.fill_side_direction);
        light.fill_side = f4(l.fill_side);
        light.bounce = f4(l.bounce);
        const auto up = l.sky + l.sun * std::max(0.0, l.sun_direction.y) +
                        l.fill_back * std::max(0.0, l.fill_back_direction.y) +
                        l.fill_side * std::max(0.0, l.fill_side_direction.y);
        light.lit_floor = f4(glm::max(up, Vec3{1e-4, 1e-4, 1e-4}));
        Vec3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
        for (std::size_t i = 0; i < shadow_vertices_; ++i) {
            const Vec3 p{mesh_[i].position[0], mesh_[i].position[1], mesh_[i].position[2]};
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        if (shadow_vertices_ == 0) lo = {-22, -22, -22}, hi = {22, 22, 22};
        const Vec3 e = l.sun_direction;
        const Vec3 cam_up = std::abs(e.y) > .95 ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
        const Vec3 x = glm::normalize(glm::cross(cam_up, e));
        const Vec3 y = glm::normalize(glm::cross(e, x));
        Vec3 a{1e9, 1e9, 1e9}, b{-1e9, -1e9, -1e9};
        for (int c = 0; c < 8; ++c) {
            const Vec3 p{c & 1 ? hi.x : lo.x, c & 2 ? hi.y : lo.y, c & 4 ? hi.z : lo.z};
            const Vec3 q{glm::dot(p, x), glm::dot(p, y), glm::dot(p, e)};
            a = glm::min(a, q);
            b = glm::max(b, q);
        }
        constexpr double margin = 8;
        const Vec3 half = (b - a) * .5 + Vec3{margin, margin, margin};
        const Vec3 center = x * ((a.x + b.x) / 2) + y * ((a.y + b.y) / 2) + e * ((a.z + b.z) / 2);
        const Vec3 eye = center + e * (half.z + margin);
        const auto sun_view = XMMatrixLookToRH(
            XMVectorSet(float(eye.x), float(eye.y), float(eye.z), 1),
            XMVectorSet(float(-e.x), float(-e.y), float(-e.z), 0),
            XMVectorSet(float(y.x), float(y.y), float(y.z), 0));
        const auto sun_projection = XMMatrixOrthographicOffCenterRH(
            float(-half.x), float(half.x), float(-half.y), float(half.y), float(margin),
            float(2 * half.z + margin));
        XMStoreFloat4x4(&light.shadow_view_projection, sun_view * sun_projection);
        light.shadow = {1.0f / shadow_size, -5e-4f, .05f, 1};
        std::vector<std::array<float, 3>> key;
        key.reserve(shadow_vertices_ + 1);
        key.push_back({float(e.x), float(e.y), float(e.z)});
        for (std::size_t i = 0; i < shadow_vertices_; ++i) key.push_back(mesh_[i].position);
        if (!shadow_ready_ || key != shadow_key_) {
            shadow_key_ = std::move(key);
            shadow_ready_ = true;
            ID3D11ShaderResourceView* none[1]{};
            context->PSSetShaderResources(18, 1, none);
            context->UpdateSubresource(light_constants_.Get(), 0, nullptr, &light, 0, 0);
            context->ClearDepthStencilView(shadow_dsv_.Get(), D3D11_CLEAR_DEPTH, 1, 0);
            const D3D11_VIEWPORT sv{0, 0, float(shadow_size), float(shadow_size), 0, 1};
            context->RSSetViewports(1, &sv);
            context->OMSetRenderTargets(0, nullptr, shadow_dsv_.Get());
            context->OMSetDepthStencilState(nullptr, 0);
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->RSSetState(raster_.Get());
            constexpr UINT sstride = sizeof(Vertex), soffset = 0;
            context->IASetVertexBuffers(0, 1, vertices_.GetAddressOf(), &sstride, &soffset);
            context->IASetInputLayout(layout_.Get());
            context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->VSSetShader(shadow_vs_.Get(), nullptr, 0);
            context->VSSetConstantBuffers(2, 1, light_constants_.GetAddressOf());
            context->PSSetShader(nullptr, nullptr, 0);
            if (shadow_vertices_) context->Draw(static_cast<UINT>(shadow_vertices_), 0);
        }
    }
    context->UpdateSubresource(light_constants_.Get(), 0, nullptr, &light, 0, 0);
    context->PSSetConstantBuffers(2, 1, light_constants_.GetAddressOf());
    context->OMSetBlendState(effects ? effect_blend_.Get() : nullptr, nullptr, UINT_MAX);
    context->RSSetState(raster_.Get());
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, vertices_.GetAddressOf(), &stride, &offset);
    context->IASetInputLayout(layout_.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, transform_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, transform_.GetAddressOf());
    const auto count = static_cast<UINT>(mesh_.size());
    ID3D11ShaderResourceView* views[3]{};
    if (ssao) {
        const D3D11_VIEWPORT half_viewport{0, 0, float(arena_ao_.width), float(arena_ao_.height), 0, 1};
        context->RSSetViewports(1, &half_viewport);
        context->PSSetShaderResources(12, 3, views);
        context->OMSetRenderTargets(0, nullptr, arena_ao_.depth.Get());
        context->OMSetDepthStencilState(nullptr, 0);
        context->ClearDepthStencilView(arena_ao_.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        context->PSSetShader(nullptr, nullptr, 0);
        context->Draw(count, 0);
        auto* ao_target = arena_ao_.target.Get();
        context->OMSetRenderTargets(1, &ao_target, nullptr);
        context->OMSetDepthStencilState(flash_depth_.Get(), 0);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(ao_vs_.Get(), nullptr, 0);
        context->PSSetShader(ao_ps_.Get(), nullptr, 0);
        views[0] = arena_ao_.depth_view.Get();
        context->PSSetShaderResources(12, 1, views);
        context->Draw(3, 0);
        views[1] = arena_ao_.view.Get();
        context->IASetInputLayout(layout_.Get());
        context->VSSetShader(vs_.Get(), nullptr, 0);
    }
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetDepthStencilState(effects ? effect_depth_.Get() : nullptr, 0);
    context->PSSetShader(ps_.Get(), nullptr, 0);
    views[2] = constants.shadows.count ? ground_shadows_.view() : nullptr;
    context->PSSetShaderResources(12, 3, views);
    {
        const CrateConstants crate{{camera.eye[0], camera.eye[1], camera.eye[2], 1},
                                   {effects ? 0u : crate_count_, 0, 0, 0}};
        context->UpdateSubresource(crate_constants_.Get(), 0, nullptr, &crate, 0, 0);
        context->PSSetConstantBuffers(1, 1, crate_constants_.GetAddressOf());
        ID3D11ShaderResourceView* crate_views[4]{crate_labels_[0].Get(), crate_labels_[1].Get(),
                                                 crate_box_view_.Get(),
                                                 lit ? shadow_srv_.Get() : nullptr};
        context->PSSetShaderResources(15, 4, crate_views);
        context->PSSetSamplers(3, 1, crate_sampler_.GetAddressOf());
        context->PSSetSamplers(4, 1, shadow_sampler_.GetAddressOf());
    }
    if (effects && beam_begin_ < count) {
        const auto first = static_cast<UINT>(beam_begin_);
        if (first) context->Draw(first, 0);
        context->OMSetBlendState(beam_blend_.Get(), nullptr, UINT_MAX);
        context->Draw(count - first, first);
    } else {
        context->Draw(count, 0);
    }
    ID3D11ShaderResourceView* unbind[7]{};
    context->PSSetShaderResources(12, 7, unbind);
}

// port: app/site/next/js/Bhns2eNL.js (the Z effect apply, setLook and render) plus the
// shader above. `age` is the time since the pop, `seconds` the blind length.
void DrillDraw::draw_blind(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                           unsigned width, unsigned height, const av::MapCamera& camera,
                           Vec3 source, double now, double age, double seconds,
                           std::string_view flash_look, float flash_soft_luma,
                           std::string_view flash_agent)
{
    if (!target || width == 0 || height == 0 || age < 0 || seconds <= 0) {
        return;
    }
    // setLook: full keeps the max luma, soft clamps the adjustable one, flat is the gray screen.
    const bool rays = flash_look != "flat";
    const bool animated = flash_look != "flat";
    const float luma = flash_look == "flat" ? .08f
                     : flash_look == "soft" ? std::clamp(flash_soft_luma, .1f, .65f)
                                            : .65f;
    double wash = 1, wash_size = 1, source_amount = 0;
    if (age < seconds) {
        const double ae = age / seconds;
        source_amount = (rays ? 1.0 : 0.0)
            * (1 - std::min(1.0, std::max(0.0, (ae - .75) / .15)));
    } else {
        const double af = std::min(1.0, (age - seconds) / .05);
        wash = std::max(0.0, 1 - (flash_wash_sample(flash_wash_fade, af * .2) - .3) / .7);
        wash_size = std::max(.02, 1 - flash_wash_sample(flash_wash_size, af));
    }
    if (wash <= .001) {
        return;
    }
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(
        XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1),
        XMVectorSet(direction[0], direction[1], direction[2], 0), XMVectorSet(0, 1, 0, 0));
    if (camera.roll != 0.f) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const float tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
                                                     float(width) / float(height), .1f, 1e4f);
    const auto clip = XMVector4Transform(
        XMVectorSet(float(source.x), float(source.y), float(source.z), 1), view * projection);
    const float w = XMVectorGetW(clip);
    float src_x = .5f, src_y = .5f, in_front = 0.f;
    if (std::abs(w) > 1e-6f) {
        const float ndc_x = XMVectorGetX(clip) / w, ndc_y = XMVectorGetY(clip) / w;
        const float ndc_z = XMVectorGetZ(clip) / w;
        src_x = ndc_x * .5f + .5f;
        src_y = ndc_y * .5f + .5f;
        in_front = ndc_z < 1.f ? 1.f : 0.f;
    }
    const auto look = flash_agent_look(flash_agent);
    FlashConstants constants;
    constants.src = {src_x, src_y, float(width) / float(height), float(animated ? now : 0.0)};
    constants.wash = {float(wash), 1.f, 2.f, in_front};
    constants.misc = {luma, float(source_amount), float(wash_size), 0.f};
    constants.bg = {2.125f, 1.125f, 2.5f, 0.f};
    constants.colorB = look.colorB;
    constants.colorC = look.colorC;
    constants.a = look.a;
    constants.a2 = look.a2;
    constants.e = look.e;
    context->UpdateSubresource(flash_constants_.Get(), 0, nullptr, &constants, 0, 0);
    context->PSSetShaderResources(0, 1, flash_glow_.GetAddressOf());
    context->PSSetSamplers(0, 1, flash_sampler_.GetAddressOf());
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(flash_blend_.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(flash_depth_.Get(), 0);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(raster_.Get());
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(flash_vs_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, flash_constants_.GetAddressOf());
    context->PSSetShader(flash_ps_.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, flash_constants_.GetAddressOf());
    context->Draw(3, 0);
}

}
