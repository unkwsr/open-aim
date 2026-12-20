#include "contrail_vfx.hpp"
#include "contrail_data.hpp"

// contrail-v1: VALORANT bullet contrails for the Operator, Marshal and Outlaw (Original tracers).
// port: openVaim app/site/next/js/OkAdunfX.js B1 (trails), U1/D1/O1 (material), Ql/Oa
// (over-life tables), Qc (camera facing quad), x1 (textures in app/site/aim-viewmodel/).

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <glm/geometric.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;

constexpr int capacity = 16;          // es
constexpr double tile_distance = 5;   // textureTileDistanceM
constexpr double half_width_m = .15;  // halfWidthM
constexpr double miss_depth = 1e8;    // N1

struct System {
    const contrail::Table* size;
    const contrail::Table* color;
    const contrail::Table* alpha;
    double lifetime;
};

constexpr System bolt{&contrail::bolt_size, &contrail::bolt_color, &contrail::bolt_alpha, 1.5};
constexpr System lever{&contrail::lever_size, &contrail::lever_color, &contrail::lever_alpha, 1.0};

const System* system_for(ContrailKind kind)
{
    switch (kind) {
    case ContrailKind::bolt: return &bolt;
    case ContrailKind::lever:
    case ContrailKind::ds: return &lever;
    default: return nullptr;
    }
}

// Oa: piecewise linear over-life table.
std::array<float, 3> sample(const contrail::Table& table, double t)
{
    const double s = std::max(0.0, (t - table.time_bias) * table.time_scale);
    const int a = static_cast<int>(std::trunc(s));
    const double f = s - a;
    const int r = std::min(a, table.count - 1) * table.stride;
    const int u = std::min(a + 1, table.count - 1) * table.stride;
    std::array<float, 3> out{};
    for (int c = 0; c < table.stride; ++c) {
        out[c] = static_cast<float>(table.values[r + c] +
                                    (table.values[u + c] - table.values[r + c]) * f);
    }
    return out;
}

// x1: DistortUV, Emissive, Alpha, Alpha layer 1 (mipmapped), Alpha layer 2 (no mips). All sRGB.
constexpr std::array<const char*, 5> texture_files{
    "tracer-HardEdges_TEX.a474992265.png",
    "tracer-Wraith_4_falloff.eea45dd2d1.png",
    "tracer-wraith_tendril.cd59a9bcec.png",
    "tracer-Wraith_Dissolve_Strip.c7b321f071.png",
    "tracer-T_Mask_SoftSquare_A_Warp.12a821d6c4.png",
};

constexpr char shader[] = R"(
cbuffer Frame : register(b0) {
    row_major float4x4 view;
    row_major float4x4 projection;
    float4 time; // x = game time (s, 0..60)
    float4 cb1[27];
};
Texture2D t1 : register(t0);
Texture2D t2 : register(t1);
Texture2D t3 : register(t2);
Texture2D t4 : register(t3);
Texture2D t5 : register(t4);
SamplerState wrap : register(s0);

struct In {
    float3 position : POSITION;
    float4 uvs : TEXCOORD0;
    float4 color : COLOR0;
    float endDepth : TEXCOORD1;
};
struct Out {
    float4 position : SV_Position;
    float4 uv : TEXCOORD0;
    float4 color : COLOR0;
    float viewZ : TEXCOORD1;
    float endDepth : TEXCOORD2;
};
Out vs(In input) {
    Out o;
    float4 mv = mul(float4(input.position, 1.0), view);
    o.viewZ = -mv.z * 100.0;
    o.position = mul(mv, projection);
    o.uv = input.uvs;
    o.color = input.color;
    o.endDepth = input.endDepth;
    return o;
}

float3 ueM(float3 r0, float3 r1, float3 r2, float3 v) { return float3(dot(r0, v), dot(r1, v), dot(r2, v)); }
// OkAdunfX.js Fr ueFilmic.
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
    toe = lerp(st, toe, (float3)(L < TM));
    sh = lerp(st, sh, (float3)(L > HM));
    float3 tm = 1.0 - saturate((L - TM) / (HM - TM));
    tm = (3.0 - 2.0 * tm) * tm * tm;
    float3 tone = lerp(toe, sh, tm);
    tone = max(lerp(dot(tone, Y).xxx, tone, 0.93), 0.0);
    ap1 = lerp(tone, ueM(float3(1.0653749, 0.0000014, -0.0653710), float3(-0.0000003, 1.2036635, -0.2036677), float3(0.0, 0.0, 0.9999996), tone), 0.6);
    return max(ueM(float3(1.7050515, -0.6217907, -0.0832584), float3(-0.1302571, 1.1408029, -0.0105485), float3(-0.0240033, -0.1289688, 1.1529717), ap1), 0.0);
}
float3 toSRGB(float3 c) {
    return lerp(c * 12.92, 1.055 * pow(max(c, 0.0), 1.0 / 2.4) - 0.055, step(0.0031308, c));
}
float2 turn(float2 uv, float turns) {
    float a = turns * 6.28;
    float s = sin(a);
    float c = cos(a);
    float2 d = uv - 0.5;
    return float2(c * d.x - s * d.y, s * d.x + c * d.y) + 0.5;
}
float powz(float x, float p) { return x <= 0.0 ? 0.0 : exp2(log2(x) * p); }

// OkAdunfX.js O1.
float4 ps(Out input) : SV_Target {
    float pixelDepth = input.viewZ;
    float nearFade = 1.0 - saturate((1.0 - abs(pixelDepth) * cb1[14].y) * cb1[15].y);
    float depthFade = min(abs((input.endDepth - pixelDepth) * cb1[16].x), 1.0) * nearFade;
    float t = frac(time.x / 60.0) * 60.0;
    float2 uvD = cb1[3].xy * turn(input.uv.xy, cb1[2].y * t + cb1[2].z) + cb1[3].zw;
    uvD = float2(cb1[1].x * t + uvD.x, t * cb1[4].x + uvD.y);
    float2 rg = t1.Sample(wrap, uvD).rg;
    float2 dist = (float2(powz(rg.x, cb1[4].y), powz(rg.y, cb1[4].y)) - 0.5) * cb1[4].z * cb1[4].w;
    float2 gx = ddx(input.uv.xy);
    float2 gy = ddy(input.uv.xy);
    float2 uvA = cb1[18].xy * turn(input.uv.xy, cb1[17].z * t + cb1[17].w) + cb1[18].zw;
    uvA = float2(cb1[16].y * t + uvA.x, t * cb1[19].x + uvA.y) + dist * 2.0;
    float a0 = powz(t3.SampleGrad(wrap, uvA, gx, gy).r, cb1[19].y);
    float2 uv1 = cb1[21].yz * turn(input.uv.xy, cb1[20].w * t + cb1[21].x) + cb1[22].xy;
    uv1 = float2(t * cb1[19].z + uv1.x, t * cb1[22].z + uv1.y) + dist * 2.0;
    float a1 = powz(t4.SampleGrad(wrap, uv1, gx, gy).r, cb1[22].w);
    float2 uv2 = cb1[25].xy * turn(input.uv.zw, cb1[24].y * t + cb1[24].z) + cb1[25].zw;
    uv2 = float2(cb1[23].x * t + uv2.x, t * cb1[26].x + uv2.y);
    float a2 = powz(t5.SampleGrad(wrap, uv2, gx, gy).r, cb1[26].y);
    float alpha = saturate((a0 + a1) * a2) * cb1[26].z * input.color.a;
    alpha = saturate(depthFade * alpha);
    float2 uvE = cb1[7].xy * turn(input.uv.xy, cb1[6].y * t + cb1[6].z) + cb1[7].zw;
    uvE = float2(cb1[5].x * t + uvE.x, t * cb1[8].x + uvE.y) + dist * 2.0;
    float3 e = t2.SampleGrad(wrap, uvE, gx, gy).rgb;
    e = float3(powz(e.r, cb1[8].y), powz(e.g, cb1[8].y), powz(e.b, cb1[8].y)) * cb1[10].xyz * input.color.rgb;
    e = max(lerp(e * cb1[12].xyz, cb1[13].xyz, cb1[12].w), 0.0);
    return float4(toSRGB(ueFilmic(e)), alpha);
}
)";

struct Vertex {
    float x, y, z;
    float uvs[4];
    float color[4];
    float end_depth;
};

struct alignas(16) Constants {
    XMFLOAT4X4 view;
    XMFLOAT4X4 projection;
    float time[4];
    std::array<float, 108> cb1;
};

ComPtr<ID3DBlob> compile(const char* entry, const char* target)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    if (FAILED(D3DCompile(shader, std::strlen(shader), "contrail", nullptr, nullptr, entry, target,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        std::string message = "Contrail shader compile failed";
        if (errors) {
            message.append(": ").append(static_cast<const char*>(errors->GetBufferPointer()),
                                        errors->GetBufferSize());
        }
        throw std::runtime_error(message);
    }
    return code;
}

std::filesystem::path find_texture_dir(const std::filesystem::path& root)
{
    std::vector<std::filesystem::path> candidates;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        candidates.push_back(std::filesystem::path(upstream) / "app" / "site" / "aim-viewmodel");
        candidates.push_back(std::filesystem::path(upstream) / "site" / "aim-viewmodel");
    }
    candidates.push_back(root / "assets-local" / "aim-viewmodel");
    candidates.push_back(root / ".." / "original" / "app" / "site" / "aim-viewmodel");
    for (const auto& dir : candidates) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(dir / texture_files[0], ec)) return dir;
    }
    return {};
}

} // namespace

double contrail_lifetime(ContrailKind kind)
{
    const auto* system = system_for(kind);
    return system ? system->lifetime : 0.0;
}

struct ContrailVfx::Impl {
    bool ready{false};
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> vb, ib, cb;
    std::array<ComPtr<ID3D11ShaderResourceView>, 5> textures;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11RasterizerState> raster;
};

ContrailVfx::ContrailVfx(ID3D11Device* device, const std::filesystem::path& root)
    : impl_(std::make_unique<Impl>())
{
    const auto dir = find_texture_dir(root);
    if (dir.empty()) {
        av::log(av::LogLevel::warning, "contrail textures not found; Operator/Marshal/Outlaw contrails off");
        return;
    }
    // The effect is built on the map-loading thread, so the textures get all their mips as
    // initial data (no immediate-context uploads from this thread). Mips average in linear
    // space like the GPU does for sRGB textures.
    std::array<float, 256> to_linear{};
    for (int v = 0; v < 256; ++v) {
        const float c = v / 255.f;
        to_linear[v] = c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
    }
    const auto to_srgb8 = [](float c) {
        c = c <= .0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.f / 2.4f) - .055f;
        return static_cast<std::uint8_t>(std::clamp(c * 255.f + .5f, 0.f, 255.f));
    };
    for (std::size_t i = 0; i < texture_files.size(); ++i) {
        const auto path = dir / texture_files[i];
        const auto bytes = av::assets::read_asset_bytes(path);
        const auto decoded = av::assets::decode_image(bytes, path.filename().string(),
                                                      av::assets::ImageUsage::color);
        const auto& mip = decoded.mips.front();
        const bool mipmaps = i < 4;
        std::vector<std::vector<std::uint8_t>> levels;
        std::vector<std::pair<unsigned, unsigned>> sizes;
        levels.emplace_back(reinterpret_cast<const std::uint8_t*>(mip.bytes.data()),
                            reinterpret_cast<const std::uint8_t*>(mip.bytes.data()) + mip.bytes.size());
        sizes.emplace_back(mip.width, mip.height);
        while (mipmaps && (sizes.back().first > 1 || sizes.back().second > 1)) {
            const auto [pw, ph] = sizes.back();
            const unsigned w = std::max(1u, pw / 2), h = std::max(1u, ph / 2);
            const auto& src = levels.back();
            std::vector<std::uint8_t> dst(std::size_t(w) * h * 4);
            for (unsigned y = 0; y < h; ++y) {
                for (unsigned x = 0; x < w; ++x) {
                    for (unsigned c = 0; c < 4; ++c) {
                        float sum = 0;
                        for (unsigned dy = 0; dy < 2; ++dy) {
                            for (unsigned dx = 0; dx < 2; ++dx) {
                                const unsigned sx = std::min(pw - 1, x * 2 + dx);
                                const unsigned sy = std::min(ph - 1, y * 2 + dy);
                                const auto v = src[(std::size_t(sy) * pw + sx) * 4 + c];
                                sum += c == 3 ? v / 255.f : to_linear[v];
                            }
                        }
                        sum *= .25f;
                        dst[(std::size_t(y) * w + x) * 4 + c] = c == 3
                            ? static_cast<std::uint8_t>(std::clamp(sum * 255.f + .5f, 0.f, 255.f))
                            : to_srgb8(sum);
                    }
                }
            }
            levels.push_back(std::move(dst));
            sizes.emplace_back(w, h);
        }
        std::vector<D3D11_SUBRESOURCE_DATA> init(levels.size());
        for (std::size_t l = 0; l < levels.size(); ++l) {
            init[l] = {levels[l].data(), sizes[l].first * 4, 0};
        }
        D3D11_TEXTURE2D_DESC td{};
        td.Width = mip.width;
        td.Height = mip.height;
        td.MipLevels = static_cast<UINT>(levels.size());
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device->CreateTexture2D(&td, init.data(), &texture)) ||
            FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &impl_->textures[i]))) {
            throw std::runtime_error("Create contrail texture failed");
        }
    }

    const auto vs = compile("vs", "vs_5_0");
    const auto ps = compile("ps", "ps_5_0");
    device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &impl_->vs);
    device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &impl_->ps);
    const D3D11_INPUT_ELEMENT_DESC desc[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, uvs), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, color), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32_FLOAT, 0, offsetof(Vertex, end_depth), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    device->CreateInputLayout(desc, 4, vs->GetBufferPointer(), vs->GetBufferSize(), &impl_->layout);

    D3D11_BUFFER_DESC vb{sizeof(Vertex) * capacity * 4, D3D11_USAGE_DYNAMIC,
                         D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    device->CreateBuffer(&vb, nullptr, &impl_->vb);
    std::array<std::uint16_t, capacity * 6> indices{};
    for (int i = 0; i < capacity; ++i) {
        const auto v = static_cast<std::uint16_t>(i * 4);
        const std::array<std::uint16_t, 6> quad{v, std::uint16_t(v + 1), std::uint16_t(v + 2),
                                                std::uint16_t(v + 2), std::uint16_t(v + 1),
                                                std::uint16_t(v + 3)};
        std::copy(quad.begin(), quad.end(), indices.begin() + i * 6);
    }
    D3D11_BUFFER_DESC ib{sizeof(indices), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA ib_data{indices.data(), 0, 0};
    device->CreateBuffer(&ib, &ib_data, &impl_->ib);
    D3D11_BUFFER_DESC cb{sizeof(Constants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&cb, nullptr, &impl_->cb);

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &impl_->sampler);

    // three.js NormalBlending (OkAdunfX.js U1 blending br = 1).
    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                          D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                          D3D11_COLOR_WRITE_ENABLE_ALL};
    device->CreateBlendState(&bd, &impl_->blend);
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

ContrailVfx::~ContrailVfx() = default;

bool ContrailVfx::ready() const { return impl_->ready; }

void ContrailVfx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                       ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                       const av::MapCamera& camera, std::span<const ContrailTrail> trails,
                       double now)
{
    if (!impl_->ready || trails.empty() || width == 0 || height == 0) return;

    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
                                 XMVectorSet(direction[0], direction[1], direction[2], 0.f),
                                 XMVectorSet(0.f, 1.f, 0.f, 0.f));
    if (camera.roll != 0.f) view = view * XMMatrixRotationZ(camera.roll);
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2.f,
                                                     float(width) / float(height), .1f, 200.f);
    XMFLOAT4X4 view_rows{};
    XMStoreFloat4x4(&view_rows, view);
    const auto view_z = [&](const av::sim::Vec3& p) {
        return float(p.x) * view_rows._13 + float(p.y) * view_rows._23 + float(p.z) * view_rows._33 +
               view_rows._43;
    };
    const av::sim::Vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const av::sim::Vec3 up{view_rows._12, view_rows._22, view_rows._32};

    std::array<Vertex, capacity * 4> verts{};
    int count = 0;
    // B1.add keeps the newest 16.
    const std::size_t first = trails.size() > capacity ? trails.size() - capacity : 0;
    for (std::size_t n = first; n < trails.size(); ++n) {
        const auto& trail = trails[n];
        const auto* system = system_for(trail.kind);
        if (!system) continue;
        const double age = now - trail.at;
        if (age < 0 || age >= system->lifetime) continue;
        const double life = age / system->lifetime;
        const double scale = trail.kind == ContrailKind::ds ? .67 : 1.0;
        const auto size = sample(*system->size, life);
        const auto color = sample(*system->color, life);
        const auto alpha = sample(*system->alpha, life);
        const double half_width = half_width_m * size[0] * scale;
        const auto delta = trail.end - trail.start;
        const double length = glm::length(delta);
        // I1: the trail must point away from the muzzle and be at least 2 m long.
        if (length < 2) continue;
        // Qc: quad facing the camera.
        auto side = glm::cross(-delta / length, trail.start - eye);
        if (glm::dot(side, side) < 1e-16) side = up;
        side = glm::normalize(side) * half_width;
        const float tiles = float(length / tile_distance);
        const float end_depth = trail.hit ? -view_z(trail.end) * 100.f : float(miss_depth);
        const std::array<av::sim::Vec3, 4> corners{trail.start + side, trail.start - side,
                                                   trail.end + side, trail.end - side};
        const std::array<std::array<float, 4>, 4> uvs{{{0, 0, 0, 0}, {0, 1, 0, 1},
                                                       {tiles, 0, 1, 0}, {tiles, 1, 1, 1}}};
        for (int c = 0; c < 4; ++c) {
            auto& v = verts[count * 4 + c];
            v = {float(corners[c].x), float(corners[c].y), float(corners[c].z),
                 {uvs[c][0], uvs[c][1], uvs[c][2], uvs[c][3]},
                 {color[0], color[1], color[2], alpha[0]}, end_depth};
        }
        ++count;
    }
    if (count == 0) return;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context->Map(impl_->vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) return;
    std::memcpy(mapped.pData, verts.data(), static_cast<std::size_t>(count * 4) * sizeof(Vertex));
    context->Unmap(impl_->vb.Get(), 0);

    Constants constants{};
    constants.view = view_rows;
    XMStoreFloat4x4(&constants.projection, projection);
    constants.time[0] = float(std::fmod(std::fmod(now, 60.0) + 60.0, 60.0));
    constants.cb1 = contrail::cb1;
    context->UpdateSubresource(impl_->cb.Get(), 0, nullptr, &constants, 0, 0);

    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(impl_->blend.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(impl_->depth_state.Get(), 0);
    context->RSSetState(impl_->raster.Get());
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const UINT stride = sizeof(Vertex), offset = 0;
    context->IASetInputLayout(impl_->layout.Get());
    context->IASetVertexBuffers(0, 1, impl_->vb.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(impl_->ib.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->VSSetShader(impl_->vs.Get(), nullptr, 0);
    context->PSSetShader(impl_->ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, impl_->cb.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, impl_->cb.GetAddressOf());
    std::array<ID3D11ShaderResourceView*, 5> views{};
    for (std::size_t i = 0; i < views.size(); ++i) views[i] = impl_->textures[i].Get();
    context->PSSetShaderResources(0, 5, views.data());
    context->PSSetSamplers(0, 1, impl_->sampler.GetAddressOf());
    context->DrawIndexed(static_cast<UINT>(count * 6), 0, 0);
    std::array<ID3D11ShaderResourceView*, 5> unbind{};
    context->PSSetShaderResources(0, 5, unbind.data());
}

} // namespace aimval
