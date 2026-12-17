#include "iso_arena_vfx.hpp"

// iso-arena-native-v1: Kill Contract arena (ISO ULT duel).
// port: openVaim app/site/local/iso-arena.mjs. Meshes (meshes.json) and textures come from the
// web's local/iso-arena folder. Textures are NoColorSpace there, so they load as UNORM and the
// unlit shader colours are written as-is (toneMapped false).

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <nlohmann/json.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;

constexpr double deg = std::numbers::pi / 180.0;
constexpr int shard_count = 240; // SHARDS

// UE -> here: (X, Y, Z) cm -> (X, Z, -Y) m; yaw -> rotation.y; scale (X, Y, Z) -> (X, Z, Y)
struct Rock {
    const char* mesh;
    double x, y, z, yaw;
    std::array<double, 3> scale;
};
constexpr std::array<Rock, 11> rocks{{
    {"rock1", 3691.3142, -549.59924, -22.39547, 99.52428, {.726238, .726238, .726238}},
    {"rock1", -3225.1824, 2092.9783, -163.48897, -175.4258, {-.6488454, .8295664, .72330415}},
    {"rock1", -2590.0627, -2812.8237, 12.99527, -90.42552, {-.6488454, .85492635, .58317775}},
    {"rock2", 3604.1958, 860.1117, -224.30139, 99.972244, {-.31478676, .587668, .32619345}},
    {"rock2", -2336.8975, 2650.2527, -168.17009, 220.6759, {.59450895, 1.2090694, .77539885}},
    {"rock2", -3343.363, 1330.3468, -86.334816, 47.547325, {.8066426, -.91685605, .6904463}},
    {"rock2", 3647.5715, 290.9701, -59.290573, 75.67588, {.59450895, 1.2090694, .77539885}},
    {"rock3", -3689.0947, -566.2112, -11.459404, -82.09242, {-1.0456562, 2.1871185, .8533542}},
    {"rock3", 547.82935, 3421.0317, -22.390594, 157.8587, {1, 1, 1}},
    {"rock3", 917.2771, -3666.9265, -11.231323, 9.253135, {-1.2783934, 2.1067045, 1.0751622}},
    {"rock4", 2689.7651, -2754.4775, 3.7296753, 45.44481, {-.8308915, .8368899, .65311235}},
}};

constexpr std::array<const char*, 16> texture_names{
    "oil", "oil-noise", "flow1", "flow2", "mountains", "floor", "floor-noise", "water-nm",
    "thread1", "thread2", "wave-tile", "wave-blur", "exaflower", "wall-packed", "glow-triangle",
    "wall-noise"};
enum Tex { oil, oil_noise, flow1, flow2, mountains, floor_map, floor_noise, water_nm, thread1,
           thread2, wave_tile, wave_blur, exaflower, wall_packed, glow_triangle, wall_noise };

// The web shaders, line for line. tex() flips v: the web uploads the images flipped (flipY), so
// its uv (0, 0) is the image's bottom-left corner.
constexpr char shader[] = R"(
cbuffer Frame : register(b0) {
    row_major float4x4 view;
    row_major float4x4 projection;
    float4 camera;   // xyz = cameraPosition
    float4 timing;   // x = time, yz = viewport size
};
cbuffer Object : register(b1) {
    row_major float4x4 model;
    float4 p0;       // covers: k, warn, form, hgt; waves: alpha
    float4 p1;       // covers: len
};
Texture2D t0 : register(t0);
Texture2D t1 : register(t1);
Texture2D t2 : register(t2);
SamplerState wrap : register(s0);
float4 tex(Texture2D t, float2 uv) { return t.Sample(wrap, float2(uv.x, 1.0 - uv.y)); }
#define time timing.x
#define cameraPosition camera.xyz

struct In {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
};
struct V {
    float4 position : SV_Position;
    float2 vUv : TEXCOORD0;
    float3 vW : TEXCOORD1;
    float3 vN : TEXCOORD2;
    float3 vL : TEXCOORD3;
    float3 vLN : TEXCOORD4;
    float3 vNv : TEXCOORD5;
};
V vs(In i) {
    V o;
    float4 w = mul(float4(i.position, 1.0), model);
    o.vUv = i.uv;
    o.vW = w.xyz;
    o.vN = normalize(mul(i.normal, (float3x3)model));
    o.vL = i.position;
    o.vLN = i.normal;
    o.vNv = mul(mul(i.normal, (float3x3)model), (float3x3)view); // normalMatrix * normal
    o.position = mul(mul(w, view), projection);
    return o;
}

// sky dome (seen from inside): t0 oil, t1 flow1, t2 mountains
float4 ps_sky(V i) : SV_Target {
    float3 d = normalize(i.vW); float h = max(d.y, 0.0); float a = atan2(d.z, d.x) / 6.2831853 + 0.5;
    float3 c1 = float3(.046, .024, .4), c2 = float3(.059, 0.0, .404);
    float3 col = lerp(c1 * .55, c2 * .12, smoothstep(0.0, .9, h)) + float3(.05, .03, .2) * exp(-h * 9.0);
    float2 fl = (tex(t1, float2(a * 2.0, h) + float2(time * .004, 0.0)).rg - .5) * .08;
    float l = tex(t0, float2(a * 2.0, h * 1.0) + fl + float2(time * .006, -time * .003)).r;
    col += float3(.55, .45, 1.0) * l * .18 * smoothstep(.04, .25, h) * (1.0 - smoothstep(.6, .95, h));
    float mv = saturate(h / .16); float4 m = tex(t2, float2(a * 3.0, mv));
    float body = 1.0 - m.r;
    col = lerp(col, float3(.008, .005, .02) + float3(.14, .08, .6) * m.b * .35, body * (1.0 - mv * .15) * step(h, .16));
    return float4(col, 1.0);
}
// dark goo ground: t0 oil, t1 flow2
float4 ps_ground(V i) : SV_Target {
    float r = length(i.vW.xz); float2 p = i.vW.xz / 42.0;
    float2 fl = (tex(t1, p * 4.0 + float2(time * .005, time * .002)).rg - .5) * .12;
    float l = tex(t0, p * float2(8.0, 8.0) + fl + float2(time * .01, time * .06 * .1)).r;
    float3 col = float3(.006, .003, .02) + float3(1.271, .4, 8.0) * .03 * l * .6;
    col += float3(.155, .211, .825) * .25 * exp(-pow(r / 16.0, 2.0));
    return float4(col, 1.0);
}
// hexagon flower floor: t0 floor, t1 floor-noise
float4 ps_flower(V i) : SV_Target {
    float2 n = (tex(t1, i.vUv * float2(7.0, 10.0) + float2(time * .05, -time * .05)).rg - .5) * .008;
    float4 m = tex(t0, i.vUv + n); float inside = saturate(m.b * 1.3) * (1.0 - m.g * .85);
    float3 dark = float3(.152, .102, .6), bright = float3(.3, .421, 1.0);
    float3 col = lerp(dark, bright, m.r) * (.8 + .7 * m.r) + float3(.35, .33, .75) * .55;
    float edge = m.r * m.g; col += float3(.9, .6, .2) * edge * .4;
    return float4(col, inside * .96);
}
// shallow water: t0 water-nm
float4 ps_water(V i) : SV_Target {
    float2 p = i.vW.xz / 7.5;
    float3 a = tex(t0, p + float2(time * .02, time * .013)).rgb * 2.0 - 1.0, b = tex(t0, p * 1.7 - float2(time * .017, time * .025)).rgb * 2.0 - 1.0;
    float3 n = normalize(float3((a.xy + b.xy) * .15, 1.0)); float3 v = normalize(cameraPosition - i.vW);
    float fr = pow(1.0 - saturate(v.y), 3.0); float sp = pow(max(0.0, dot(reflect(-v, n.xzy), normalize(float3(.2, 1.0, .3)))), 40.0);
    float r = length(i.vW.xz) / 14.5; float op = lerp(.5, .72, smoothstep(.2, 1.0, r));
    float3 col = float3(.25, .27, .75) * .7 + float3(.232, .198, .45) * .6 * (fr + .25) + float3(.85, .8, 1.0) * sp * .5;
    return float4(col, op * .55 * (1.0 - smoothstep(.97, 1.0, r)));
}
// rocks: near ring + far formations
float4 ps_rock(V i) : SV_Target {
    float d = length(i.vW - cameraPosition); float f = smoothstep(20.0, 50.0, d); float hgt = saturate(i.vW.y / 3.0);
    float3 col = float3(.006, .005, .01) + float3(.04, .03, .12) * max(0.0, i.vN.y) * .4; col += float3(.22, .171, 1.0) * .06 * (1.0 - hgt) * (1.0 - f);
    col = lerp(col, float3(.22, .171, 1.0) * .32, f * .85);
    return float4(col, 1.0);
}
// glow band at the dome's foot (additive)
float4 ps_band(V i) : SV_Target {
    float h = saturate((i.vW.y + .67) / 5.0); float g = pow(1.0 - h, 3.0);
    return float4(float3(.129, .096, .547) * g * 1.4, 1.0);
}
// yellow threads (additive): t0 thread1, t1 thread2
float4 ps_wire(V i) : SV_Target {
    float a = tex(t0, float2(i.vUv.x * 3.0 - time * .08, i.vUv.y)).r, b = tex(t1, float2(i.vUv.x * 1.5 + time * .05, i.vUv.y)).r;
    float k = a * .6 + b * .5;
    return float4(float3(1.0, .78, .32) * k * .55, 1.0);
}
// wave arcs (additive): t0 wave-tile, t1 wave-blur; p0.x = alpha
float4 ps_wave(V i) : SV_Target {
    float a = tex(t1, i.vUv * float2(2.0, 1.0) + float2(time * .05, 0.0)).r, b = tex(t0, i.vUv * float2(4.0, 1.0) - float2(time * .03, 0.0)).r;
    float k = a * .7 + b * .4;
    return float4(float3(.5, .55, 1.0) * k * p0.x * 1.6, 1.0);
}
// crystal covers: t0 exaflower, t1 wall-packed, t2 wall-noise; p0 = k, warn, form, hgt; p1.x = len
float4 ps_cover(V i) : SV_Target {
    float k = p0.x, warn = p0.y, form = p0.z, hgt = p0.w, len = p1.x;
    float y = i.vL.y / hgt + .5; float2 uv = float2(abs(i.vLN.x) > .5 ? i.vL.z : i.vL.x, i.vL.y) / 1.15; float2 uv2 = float2(abs(i.vLN.x) > .5 ? i.vL.z : i.vL.x, i.vL.y) / 1.5;
    float n = tex(t2, uv * .35 + float2(0.0, time * .02)).r;
    float top = 1.0 - smoothstep(.0, .05, y - (.93 - n * .09));
    float dis = tex(t1, uv * .6).b * .6 + n * .4;
    float cut = y + dis * .35; float thr = 1.35 - k * 1.6;
    if (top < .5 || cut > thr || y > form * 1.15) discard;
    float4 e = tex(t0, uv2);
    float band = smoothstep(.25, .75, e.g - min(e.r, e.b) * .6);
    float inner = saturate(min(e.r, e.b) - e.g * .35);
    float fringe = saturate((e.r + e.b) * .5 - e.g) * (1.0 - inner);
    float line_ = smoothstep(.12, .28, e.g) * (1.0 - smoothstep(.42, .6, e.g));
    float3 deep = float3(.34, .27, .88), mid = float3(.55, .49, 1.0), lav = float3(.70, .66, 1.0), white = float3(1.0, .98, 1.0);
    float3 col = lerp(deep, mid, saturate(fringe * 1.6 + (1.0 - inner) * .5));
    col = lerp(col, lav, band);
    col = lerp(col, white, line_ * .95);
    col *= .9 + .15 * y;
    col += float3(.3, .28, .4) * (1.0 - smoothstep(0.0, .1, y));
    float edge = smoothstep(.07, 0.0, len * .5 - abs(i.vL.x));
    if (abs(i.vLN.x) > .5) edge = 1.0;
    col = lerp(col, white, edge * .85);
    float flow = tex(t1, uv * .5 + float2(time * .03, time * .05)).g; col += float3(.12, .1, .2) * flow;
    col += float3(1.0, .95, 1.0) * smoothstep(.12, 0.0, thr - cut) * 1.4;
    col += float3(.6, .5, 1.0) * smoothstep(.06, 0.0, form * 1.15 - y) * 1.2;
    col *= 1.0 + warn * (.35 + .35 * sin(time * 38.0));
    float fres = pow(1.0 - abs(dot(normalize(i.vNv), normalize(cameraPosition - i.vW))), 2.0); col += float3(.5, .45, 1.0) * fres * .35;
    return float4(col, 1.0);
}

// glowing triangle shards: points of (90 / -mv.z) * (.6 + .4 a) pixels; t0 glow-triangle
struct ShardIn {
    float3 position : POSITION;
    float a : TEXCOORD0;
    float2 corner : TEXCOORD1;
};
struct ShardV {
    float4 position : SV_Position;
    float a : TEXCOORD0;
    float2 coord : TEXCOORD1;
};
ShardV vs_shard(ShardIn i) {
    ShardV o;
    float4 mv = mul(float4(i.position, 1.0), view);
    float size = i.a > 0.0 ? (90.0 / -mv.z) * (.6 + .4 * i.a) : 0.0;
    float4 clip = mul(mv, projection);
    clip.xy += i.corner * size / timing.yz * clip.w;
    o.position = clip;
    o.a = i.a;
    o.coord = float2(i.corner.x * .5 + .5, .5 - i.corner.y * .5); // gl_PointCoord: top-left origin
    return o;
}
float4 ps_shard(ShardV i) : SV_Target {
    float m = tex(t0, i.coord).r;
    return float4(float3(.75, .65, 1.0) * m * i.a * 1.5, 1.0);
}
)";

struct Vertex {
    float position[3];
    float normal[3];
    float uv[2];
};
struct ShardVertex {
    float position[3];
    float a;
    float corner[2];
};

struct alignas(16) FrameConstants {
    XMFLOAT4X4 view;
    XMFLOAT4X4 projection;
    float camera[4];
    float timing[4];
};
struct alignas(16) ObjectConstants {
    XMFLOAT4X4 model;
    float p0[4];
    float p1[4];
};

struct Mesh {
    ComPtr<ID3D11Buffer> vb, ib;
    UINT count{};
};

struct Wave {
    bool big{};
    double born{-1};
    double life{};
    double s0{1};
    double turn{};
};

struct CoverMesh {
    IsoArenaCover cover;
    Mesh mesh;
    XMFLOAT4X4 model{};
};

ComPtr<ID3DBlob> compile(const char* entry, const char* target)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    if (FAILED(D3DCompile(shader, std::strlen(shader), "iso_arena", nullptr, nullptr, entry, target,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        std::string message = "Iso arena shader compile failed";
        if (errors) {
            message.append(": ").append(static_cast<const char*>(errors->GetBufferPointer()),
                                        errors->GetBufferSize());
        }
        throw std::runtime_error(message);
    }
    return code;
}

std::vector<std::byte> decode_base64(const std::string& base64)
{
    std::vector<std::byte> out;
    out.reserve(base64.size() * 3 / 4);
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    int acc = 0, bits = 0;
    for (const char c : base64) {
        const int digit = value(c);
        if (digit < 0) {
            if (c == '=') break;
            continue;
        }
        acc = ((acc << 6) | digit) & 0xFFFFFF;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(std::byte((acc >> bits) & 0xFF));
        }
    }
    return out;
}

template <class T>
std::vector<T> decode_array(const std::string& base64)
{
    const auto bytes = decode_base64(base64);
    std::vector<T> values(bytes.size() / sizeof(T));
    if (!values.empty()) std::memcpy(values.data(), bytes.data(), values.size() * sizeof(T));
    return values;
}

std::filesystem::path find_arena_dir(const std::filesystem::path& root)
{
    std::vector<std::filesystem::path> dirs;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.push_back(std::filesystem::path(upstream) / "app" / "site" / "local" / "iso-arena");
        dirs.push_back(std::filesystem::path(upstream) / "site" / "local" / "iso-arena");
    }
    dirs.push_back(root.parent_path() / "original" / "app" / "site" / "local" / "iso-arena");
    dirs.push_back(root / "assets-local" / "iso-arena");
    std::error_code ec;
    for (const auto& dir : dirs) {
        if (std::filesystem::is_regular_file(dir / "meshes.json", ec)) return dir;
    }
    return {};
}

Mesh make_mesh(ID3D11Device* device, const std::vector<Vertex>& vertices,
               const std::vector<std::uint16_t>& indices)
{
    Mesh mesh;
    D3D11_BUFFER_DESC vb{UINT(vertices.size() * sizeof(Vertex)), D3D11_USAGE_IMMUTABLE,
                         D3D11_BIND_VERTEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA vdata{vertices.data(), 0, 0};
    D3D11_BUFFER_DESC ib{UINT(indices.size() * sizeof(std::uint16_t)), D3D11_USAGE_IMMUTABLE,
                         D3D11_BIND_INDEX_BUFFER, 0, 0, 0};
    D3D11_SUBRESOURCE_DATA idata{indices.data(), 0, 0};
    if (FAILED(device->CreateBuffer(&vb, &vdata, &mesh.vb)) ||
        FAILED(device->CreateBuffer(&ib, &idata, &mesh.ib))) {
        throw std::runtime_error("Create iso arena mesh failed");
    }
    mesh.count = UINT(indices.size());
    return mesh;
}

// three.js BoxGeometry(w, h, d): faces +x, -x, +y, -y, +z, -z (the cover shader needs only
// positions and normals).
void box_geometry(const av::sim::Vec3& size, std::vector<Vertex>& vertices,
                  std::vector<std::uint16_t>& indices)
{
    const float hx = float(size.x) * .5f, hy = float(size.y) * .5f, hz = float(size.z) * .5f;
    // Corners spelled out: for each face the centre is n * half and the two in-plane axes span
    // the face; order (-u,+v), (+u,+v), (-u,-v), (+u,-v) like three.js buildPlane.
    struct Face { XMFLOAT3 n, u, v; };
    const std::array<Face, 6> faces{{
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},
        {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
        {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
    }};
    vertices.clear();
    indices.clear();
    const float half[3]{hx, hy, hz};
    const auto scaled = [&](const XMFLOAT3& d, float s) {
        return XMFLOAT3{d.x * half[0] * s, d.y * half[1] * s, d.z * half[2] * s};
    };
    for (const auto& f : faces) {
        const auto base = std::uint16_t(vertices.size());
        const auto c = scaled(f.n, 1);
        for (int j = 0; j < 4; ++j) {
            const float su = (j & 1) ? 1.f : -1.f, sv = (j & 2) ? -1.f : 1.f;
            const auto du = scaled(f.u, su), dv = scaled(f.v, sv);
            vertices.push_back({{c.x + du.x + dv.x, c.y + du.y + dv.y, c.z + du.z + dv.z},
                                {f.n.x, f.n.y, f.n.z},
                                {(j & 1) ? 1.f : 0.f, (j & 2) ? 0.f : 1.f}});
        }
        for (const int k : {0, 2, 1, 2, 3, 1}) indices.push_back(std::uint16_t(base + k));
    }
}

XMFLOAT4X4 store(const XMMATRIX& m)
{
    XMFLOAT4X4 out{};
    XMStoreFloat4x4(&out, m);
    return out;
}

} // namespace

struct IsoArenaVfx::Impl {
    bool ready{false};
    ComPtr<ID3D11VertexShader> vs, vs_shard;
    std::map<std::string, ComPtr<ID3D11PixelShader>> ps;
    ComPtr<ID3D11InputLayout> layout, shard_layout;
    std::map<std::string, Mesh> meshes;
    std::array<ComPtr<ID3D11ShaderResourceView>, texture_names.size()> textures;
    ComPtr<ID3D11Buffer> frame_cb, object_cb, shard_vb;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> additive, alpha_blend, opaque;
    ComPtr<ID3D11DepthStencilState> depth_write, depth_read, no_depth;
    ComPtr<ID3D11RasterizerState> raster;
    ID3D11Device* device{};

    // Animation state (createIsoArena closure).
    std::vector<Wave> waves;
    double last_now{0}, spawn_a{0}, spawn_b{0};
    std::uint32_t rng_state{12345};
    double rnd() { rng_state = rng_state * 1664525u + 1013904223u; return rng_state / 4294967296.0; }
    std::vector<CoverMesh> covers;
    std::array<float, shard_count * 3> shard_pos{}, shard_vel{};
    std::array<float, shard_count> shard_born{}, shard_a{};
    double last_t{0}, shard_last_now{-1};
    unsigned shard_next{0};

    void frame(ID3D11DeviceContext* context, unsigned width, unsigned height,
               const av::MapCamera& camera, double now)
    {
        // Same camera as DrillDraw.
        const auto direction = av::map_forward(camera.yaw, camera.pitch);
        auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
                                     XMVectorSet(direction[0], direction[1], direction[2], 0.f),
                                     XMVectorSet(0.f, 1.f, 0.f, 0.f));
        if (camera.roll != 0.f) view = view * XMMatrixRotationZ(camera.roll);
        const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
        const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2.f,
                                                         float(width) / float(height), .1f, 200.f);
        FrameConstants constants{};
        constants.view = store(view);
        constants.projection = store(projection);
        constants.camera[0] = camera.eye[0];
        constants.camera[1] = camera.eye[1];
        constants.camera[2] = camera.eye[2];
        constants.timing[0] = float(now);
        constants.timing[1] = float(width);
        constants.timing[2] = float(height);
        context->UpdateSubresource(frame_cb.Get(), 0, nullptr, &constants, 0, 0);
        const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
        context->RSSetViewports(1, &viewport);
        context->RSSetState(raster.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetInputLayout(layout.Get());
        context->VSSetShader(vs.Get(), nullptr, 0);
        ID3D11Buffer* buffers[]{frame_cb.Get(), object_cb.Get()};
        context->VSSetConstantBuffers(0, 2, buffers);
        context->PSSetConstantBuffers(0, 2, buffers);
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
    }

    void mesh(ID3D11DeviceContext* context, const Mesh& m, const char* pixel,
              const XMFLOAT4X4& model, std::initializer_list<Tex> tex,
              std::array<float, 4> p0 = {}, std::array<float, 4> p1 = {})
    {
        if (!m.vb) return;
        ObjectConstants object{};
        object.model = model;
        std::copy(p0.begin(), p0.end(), object.p0);
        std::copy(p1.begin(), p1.end(), object.p1);
        context->UpdateSubresource(object_cb.Get(), 0, nullptr, &object, 0, 0);
        std::array<ID3D11ShaderResourceView*, 3> views{};
        std::size_t n = 0;
        for (const auto t : tex) views[n++] = textures[t].Get();
        context->PSSetShaderResources(0, 3, views.data());
        context->PSSetShader(ps[pixel].Get(), nullptr, 0);
        const UINT stride = sizeof(Vertex), offset = 0;
        context->IASetVertexBuffers(0, 1, m.vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(m.ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->DrawIndexed(m.count, 0, 0);
    }
};

IsoArenaVfx::IsoArenaVfx(ID3D11Device* device, const std::filesystem::path& root)
    : impl_(std::make_unique<Impl>())
{
    impl_->device = device;
    const auto dir = find_arena_dir(root);
    if (dir.empty()) {
        av::log(av::LogLevel::warning, "iso arena files not found; Kill Contract arena off");
        return;
    }
    // Built on the map-loading thread: every resource gets its data at creation (no
    // immediate-context uploads from this thread), textures with CPU-built mips (three.js
    // generateMipmaps, LinearMipmapLinear, repeat wrap; raw values, no colour space).
    for (std::size_t i = 0; i < texture_names.size(); ++i) {
        const auto path = dir / (std::string(texture_names[i]) + ".png");
        const auto bytes = av::assets::read_asset_bytes(path);
        const auto decoded = av::assets::decode_image(bytes, path.filename().string(),
                                                      av::assets::ImageUsage::linear);
        const auto& mip = decoded.mips.front();
        std::vector<std::vector<std::uint8_t>> levels;
        std::vector<std::pair<unsigned, unsigned>> sizes;
        levels.emplace_back(reinterpret_cast<const std::uint8_t*>(mip.bytes.data()),
                            reinterpret_cast<const std::uint8_t*>(mip.bytes.data()) + mip.bytes.size());
        sizes.emplace_back(mip.width, mip.height);
        while (sizes.back().first > 1 || sizes.back().second > 1) {
            const auto [pw, ph] = sizes.back();
            const unsigned w = std::max(1u, pw / 2), h = std::max(1u, ph / 2);
            const auto& src = levels.back();
            std::vector<std::uint8_t> dst(std::size_t(w) * h * 4);
            for (unsigned y = 0; y < h; ++y) {
                for (unsigned x = 0; x < w; ++x) {
                    for (unsigned c = 0; c < 4; ++c) {
                        unsigned sum = 0;
                        for (unsigned dy = 0; dy < 2; ++dy) {
                            for (unsigned dx = 0; dx < 2; ++dx) {
                                const unsigned sx = std::min(pw - 1, x * 2 + dx);
                                const unsigned sy = std::min(ph - 1, y * 2 + dy);
                                sum += src[(std::size_t(sy) * pw + sx) * 4 + c];
                            }
                        }
                        dst[(std::size_t(y) * w + x) * 4 + c] = std::uint8_t((sum + 2) / 4);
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
        td.MipLevels = UINT(levels.size());
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(device->CreateTexture2D(&td, init.data(), &texture)) ||
            FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, &impl_->textures[i]))) {
            throw std::runtime_error("Create iso arena texture failed");
        }
    }

    {
        const auto bytes = av::assets::read_asset_bytes(dir / "meshes.json");
        const auto json = nlohmann::json::parse(reinterpret_cast<const char*>(bytes.data()),
                                                reinterpret_cast<const char*>(bytes.data()) + bytes.size());
        for (const auto& [name, entry] : json.items()) {
            const auto position = decode_array<float>(entry.at("position").get<std::string>());
            const auto normal = decode_array<float>(entry.at("normal").get<std::string>());
            const auto uv = decode_array<float>(entry.at("uv").get<std::string>());
            const auto index = decode_array<std::uint16_t>(entry.at("index").get<std::string>());
            const std::size_t count = position.size() / 3;
            if (normal.size() < count * 3 || uv.size() < count * 2 || index.empty()) {
                throw std::runtime_error("iso arena mesh " + name + " is incomplete");
            }
            std::vector<Vertex> vertices(count);
            for (std::size_t v = 0; v < count; ++v) {
                vertices[v] = {{position[v * 3], position[v * 3 + 1], position[v * 3 + 2]},
                               {normal[v * 3], normal[v * 3 + 1], normal[v * 3 + 2]},
                               {uv[v * 2], uv[v * 2 + 1]}};
            }
            impl_->meshes[name] = make_mesh(device, vertices, index);
        }
    }

    const auto vs = compile("vs", "vs_5_0");
    const auto vs_shard = compile("vs_shard", "vs_5_0");
    if (FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &impl_->vs)) ||
        FAILED(device->CreateVertexShader(vs_shard->GetBufferPointer(), vs_shard->GetBufferSize(), nullptr,
                                          &impl_->vs_shard))) {
        throw std::runtime_error("Create iso arena vertex shader failed");
    }
    for (const char* name : {"ps_sky", "ps_ground", "ps_flower", "ps_water", "ps_rock", "ps_band",
                             "ps_wire", "ps_wave", "ps_cover", "ps_shard"}) {
        const auto code = compile(name, "ps_5_0");
        if (FAILED(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                             &impl_->ps[name]))) {
            throw std::runtime_error("Create iso arena pixel shader failed");
        }
    }
    const D3D11_INPUT_ELEMENT_DESC desc[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    const D3D11_INPUT_ELEMENT_DESC shard_desc[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(ShardVertex, position), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32_FLOAT, 0, offsetof(ShardVertex, a), D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(ShardVertex, corner), D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    if (FAILED(device->CreateInputLayout(desc, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &impl_->layout)) ||
        FAILED(device->CreateInputLayout(shard_desc, 3, vs_shard->GetBufferPointer(), vs_shard->GetBufferSize(),
                                         &impl_->shard_layout))) {
        throw std::runtime_error("Create iso arena input layout failed");
    }

    D3D11_BUFFER_DESC cb{sizeof(FrameConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
    device->CreateBuffer(&cb, nullptr, &impl_->frame_cb);
    cb.ByteWidth = sizeof(ObjectConstants);
    device->CreateBuffer(&cb, nullptr, &impl_->object_cb);
    D3D11_BUFFER_DESC svb{UINT(sizeof(ShardVertex) * shard_count * 6), D3D11_USAGE_DYNAMIC,
                          D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0};
    device->CreateBuffer(&svb, nullptr, &impl_->shard_vb);

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &impl_->sampler);

    D3D11_BLEND_DESC bd{};
    // three.js AdditiveBlending (SRC_ALPHA, ONE); every additive shader writes alpha 1.
    bd.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD,
                          D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD,
                          D3D11_COLOR_WRITE_ENABLE_ALL};
    device->CreateBlendState(&bd, &impl_->additive);
    // three.js NormalBlending.
    bd.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                          D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA, D3D11_BLEND_OP_ADD,
                          D3D11_COLOR_WRITE_ENABLE_ALL};
    device->CreateBlendState(&bd, &impl_->alpha_blend);
    bd.RenderTarget[0] = {};
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bd, &impl_->opaque);
    D3D11_DEPTH_STENCIL_DESC dd{};
    dd.DepthEnable = TRUE;
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    dd.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    device->CreateDepthStencilState(&dd, &impl_->depth_write);
    dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    device->CreateDepthStencilState(&dd, &impl_->depth_read);
    dd.DepthEnable = FALSE;
    device->CreateDepthStencilState(&dd, &impl_->no_depth);
    // Every arena mesh draws both sides here (the dome, ground, rocks and covers are seen from one
    // side only, and the threads, band and waves are DoubleSide in the web).
    D3D11_RASTERIZER_DESC rd{};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.FrontCounterClockwise = TRUE;
    rd.DepthClipEnable = TRUE;
    rd.MultisampleEnable = TRUE;
    device->CreateRasterizerState(&rd, &impl_->raster);

    // Wave pool: 22 Wave_2 (big, 10 s) and 18 Wave_3 (6 s).
    for (int k = 0; k < 40; ++k) {
        const bool big = k < 22;
        impl_->waves.push_back({big, -1, big ? 10.0 : 6.0, 1, 0});
    }
    impl_->shard_born.fill(-1);
    impl_->ready = true;
}

IsoArenaVfx::~IsoArenaVfx() = default;

bool IsoArenaVfx::ready() const { return impl_->ready; }

void IsoArenaVfx::draw_sky(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                           unsigned width, unsigned height, const av::MapCamera& camera, double now)
{
    auto& m = *impl_;
    if (!m.ready || !target || width == 0 || height == 0) return;
    m.frame(context, width, height, camera, now);
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(m.opaque.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(m.no_depth.Get(), 0);
    m.mesh(context, m.meshes["sky"], "ps_sky", store(XMMatrixScaling(28, 28, 28)),
           {Tex::oil, Tex::flow1, Tex::mountains});
    std::array<ID3D11ShaderResourceView*, 3> unbind{};
    context->PSSetShaderResources(0, 3, unbind.data());
}

void IsoArenaVfx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                       ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                       const av::MapCamera& camera, double now, const av::sim::DrillIsoDuel& duel,
                       std::span<const IsoArenaCover> covers)
{
    auto& m = *impl_;
    if (!m.ready || !target || width == 0 || height == 0) return;

    // ---- update (createIsoArena update) ----
    const double dt = std::min(.25, std::max(0.0, now - m.last_now));
    m.last_now = now;
    m.spawn_a += dt * 2;
    m.spawn_b += dt * 2.5;
    const auto spawn = [&](bool big) {
        for (auto& w : m.waves) {
            if (w.big != big || w.born >= 0) continue;
            w.born = now;
            w.turn = m.rnd() * std::numbers::pi * 2;
            w.s0 = big ? .7 + m.rnd() * .2 : 1.2;
            return;
        }
    };
    while (m.spawn_a >= 1) { m.spawn_a -= 1; spawn(true); }
    while (m.spawn_b >= 1) { m.spawn_b -= 1; spawn(false); }

    // Covers: rebuilt when the duel's cover list changes (cov.key).
    const bool same = m.covers.size() == covers.size() &&
        std::equal(covers.begin(), covers.end(), m.covers.begin(), [](const auto& a, const auto& b) {
            return a.position == b.cover.position && a.size == b.cover.size && a.yaw == b.cover.yaw;
        });
    if (!same && !covers.empty()) {
        m.covers.clear();
        for (const auto& c : covers) {
            std::vector<Vertex> vertices;
            std::vector<std::uint16_t> indices;
            box_geometry(c.size, vertices, indices);
            CoverMesh cm{c, make_mesh(m.device, vertices, indices), {}};
            cm.model = store(XMMatrixRotationY(float(c.yaw)) *
                             XMMatrixTranslation(float(c.position.x), float(c.position.y),
                                                 float(c.position.z)));
            m.covers.push_back(std::move(cm));
        }
    }
    const double t = duel.t, drop = duel.dropAt;
    if (!m.covers.empty()) {
        if (t < m.last_t - .5) m.shard_born.fill(-1); // a new duel
        // emit shards while the covers dissolve
        if (t >= drop - .2 && t <= drop + .2 && m.last_t < drop + .2) {
            const int n = std::max(0, int(std::lround((std::min(t, drop + .2) - std::max(m.last_t, drop - .2)) /
                                                      .4 * shard_count * .9)));
            for (int k = 0; k < n; ++k) {
                const auto& c = m.covers[(m.shard_next + k) % m.covers.size()];
                const unsigned i = m.shard_next % shard_count;
                ++m.shard_next;
                const double lx = (m.rnd() - .5) * c.cover.size.x, ly = (m.rnd() * .9 - .45) * c.cover.size.y,
                             lz = (m.rnd() - .5) * c.cover.size.z;
                const double s = std::sin(c.cover.yaw), co = std::cos(c.cover.yaw);
                m.shard_pos[i * 3] = float(c.cover.position.x + lx * co + lz * s);
                m.shard_pos[i * 3 + 1] = float(c.cover.position.y + ly);
                m.shard_pos[i * 3 + 2] = float(c.cover.position.z - lx * s + lz * co);
                m.shard_vel[i * 3] = float((m.rnd() - .5) * 2.2);
                m.shard_vel[i * 3 + 1] = float(1.2 + m.rnd() * 2.2);
                m.shard_vel[i * 3 + 2] = float((m.rnd() - .5) * 2.2);
                m.shard_born[i] = float(now);
            }
        }
    }
    m.last_t = t;
    // The web steps shards by 1/60 per frame; here by the frame time, so they move the same at
    // any frame rate.
    const float sdt = m.shard_last_now < 0 ? 0.f : float(std::clamp(now - m.shard_last_now, 0.0, .25));
    m.shard_last_now = now;
    bool any_shard = false;
    for (int i = 0; i < shard_count; ++i) {
        if (m.shard_born[i] < 0) { m.shard_a[i] = 0; continue; }
        const float age = float(now) - m.shard_born[i];
        if (age > 1.3f) { m.shard_born[i] = -1; m.shard_a[i] = 0; continue; }
        for (int c = 0; c < 3; ++c) m.shard_pos[i * 3 + c] += m.shard_vel[i * 3 + c] * sdt;
        m.shard_vel[i * 3 + 1] -= .6f * sdt;
        m.shard_a[i] = (1 - age / 1.3f) * std::min(1.f, age * 8);
        any_shard = true;
    }
    // iso-duel-v3c: covers fully up when the duel starts; warning flicker the last second.
    const float form = 1;
    const float warn = t >= drop - 1 && t < drop - .2 ? float(std::min(1.0, (t - drop + 1) / .3)) : 0.f;
    const float k = float(std::clamp((t - (drop - .2)) / .35, 0.0, 1.0));

    // ---- draw: opaque, then transparent by renderOrder (0: band, threads, waves, shards;
    // 1: flower floor; 2: water) ----
    m.frame(context, width, height, camera, now);
    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(m.opaque.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(depth ? m.depth_write.Get() : m.no_depth.Get(), 0);
    m.mesh(context, m.meshes["sky"], "ps_ground",
           store(XMMatrixScaling(28.1f, .0001f, 28.1f) * XMMatrixTranslation(0, .05f, 0)),
           {Tex::oil, Tex::flow2});
    m.mesh(context, m.meshes["rockRing"], "ps_rock", store(XMMatrixTranslation(0, -.13f, 0)), {});
    for (const auto& r : rocks) {
        const auto model = XMMatrixScaling(float(r.scale[0]), float(r.scale[2]), float(r.scale[1])) *
                           XMMatrixRotationY(float(r.yaw * deg)) *
                           XMMatrixTranslation(float(r.x / 100), float(r.z / 100), float(-r.y / 100));
        m.mesh(context, m.meshes[r.mesh], "ps_rock", store(model), {});
    }
    if (k < 1) {
        for (const auto& c : m.covers) {
            m.mesh(context, c.mesh, "ps_cover", c.model, {Tex::exaflower, Tex::wall_packed, Tex::wall_noise},
                   {k, warn, form, float(c.cover.size.y)}, {float(c.cover.size.x), 0, 0, 0});
        }
    }

    context->OMSetDepthStencilState(depth ? m.depth_read.Get() : m.no_depth.Get(), 0);
    context->OMSetBlendState(m.additive.Get(), nullptr, UINT_MAX);
    m.mesh(context, m.meshes["ring"], "ps_band",
           store(XMMatrixScaling(77.1f, 166.97f, 77.1f) * XMMatrixTranslation(0, -.667f, 0)), {});
    m.mesh(context, m.meshes["wire"], "ps_wire", store(XMMatrixScaling(1.45f, 1.45f, 1.45f)),
           {Tex::thread1, Tex::thread2});
    for (auto& w : m.waves) {
        if (w.born < 0) continue;
        const double wt = (now - w.born) / w.life;
        if (wt >= 1 || wt < 0) { w.born = -1; continue; }
        const double grow = w.big ? .5 + 1.5 * wt : .7 + .3 * wt, s = w.s0 * grow;
        const auto model = XMMatrixScaling(float(s), float(std::max(.001, wt)), float(s)) *
                           XMMatrixRotationY(float(w.turn)) * XMMatrixTranslation(0, .22f, 0);
        const float alpha = float(std::min(1.0, wt * 6) * (1 - wt) * (1 - wt));
        m.mesh(context, m.meshes[w.big ? "wave2" : "wave3"], "ps_wave", store(model),
               {Tex::wave_tile, Tex::wave_blur}, {alpha, 0, 0, 0});
    }
    if (any_shard) {
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (SUCCEEDED(context->Map(m.shard_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
            auto* out = static_cast<ShardVertex*>(mapped.pData);
            constexpr std::array<std::array<float, 2>, 6> corners{{{-1, 1}, {1, 1}, {-1, -1},
                                                                   {-1, -1}, {1, 1}, {1, -1}}};
            UINT count = 0;
            for (int i = 0; i < shard_count; ++i) {
                if (m.shard_a[i] <= 0) continue;
                for (const auto& c : corners) {
                    out[count++] = {{m.shard_pos[i * 3], m.shard_pos[i * 3 + 1], m.shard_pos[i * 3 + 2]},
                                    m.shard_a[i], {c[0], c[1]}};
                }
            }
            context->Unmap(m.shard_vb.Get(), 0);
            if (count) {
                ID3D11ShaderResourceView* view = m.textures[Tex::glow_triangle].Get();
                context->PSSetShaderResources(0, 1, &view);
                context->IASetInputLayout(m.shard_layout.Get());
                context->VSSetShader(m.vs_shard.Get(), nullptr, 0);
                context->PSSetShader(m.ps["ps_shard"].Get(), nullptr, 0);
                const UINT stride = sizeof(ShardVertex), offset = 0;
                context->IASetVertexBuffers(0, 1, m.shard_vb.GetAddressOf(), &stride, &offset);
                context->Draw(count, 0);
                context->IASetInputLayout(m.layout.Get());
                context->VSSetShader(m.vs.Get(), nullptr, 0);
            }
        }
    }
    context->OMSetBlendState(m.alpha_blend.Get(), nullptr, UINT_MAX);
    m.mesh(context, m.meshes["flower"], "ps_flower",
           store(XMMatrixScaling(26.9f, 26.9f, 26.9f) * XMMatrixTranslation(0, .07f, 0)),
           {Tex::floor_map, Tex::floor_noise});
    m.mesh(context, m.meshes["floor"], "ps_water",
           store(XMMatrixScaling(26.8f, 26.8f, 26.8f) * XMMatrixTranslation(0, .2f, 0)),
           {Tex::water_nm});
    std::array<ID3D11ShaderResourceView*, 3> unbind{};
    context->PSSetShaderResources(0, 3, unbind.data());
}

} // namespace aimval
