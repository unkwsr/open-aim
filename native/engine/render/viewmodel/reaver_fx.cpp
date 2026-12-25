#include "reaver_fx.hpp"

#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace av {
namespace {

constexpr const char* kShaderSource = R"HLSL(
cbuffer ReaverConstants : register(b0) {
    float4x4 world;
    float4x4 projection;
    float4 base_and_gain;     // rgb = uBase, w = uGain
    float4 bright_and_darken; // rgb = uBright, w = uDarken
    float4 add_and_alpha;     // rgb = uAdd, w = uAlpha
    float4 tint_and_time;     // rgb = uTint, w = uTime
    float4 tiles;             // xy = uNoiseTile, zw = uNoisePan
    float4 mask_and_scroll;   // xy = uMaskTile, z = uScroll, w = uScroll2
    float4 edge;              // xyzw = uEdge
    float4 flags;             // x = uHasMask2, y = uHasNoise, z = uNoisePower, w = uRotate
    float4 dissolve_flags;    // x = uDissolve, y = uHasMask, z = uFade, w = srgb_target
    float4 sprite_color;      // rgb = color, a = opacity (used when is_sprite > 0.5)
    float4 mode_flags;        // x = is_sprite, y = is_trail, z = is_dark, w = 0
};

Texture2D uMask : register(t0);
Texture2D uMask2 : register(t1);
Texture2D uNoise : register(t2);
SamplerState wrap_sampler : register(s0);

struct VsIn {
    float3 pos : POSITION;
    float2 uv  : TEXCOORD0;
};

struct PsIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

PsIn vs_main(VsIn v) {
    PsIn o;
    float4 w = mul(world, float4(v.pos, 1.0));
    o.pos = mul(projection, w);
    o.uv = v.uv;
    return o;
}

float3 srgb_from_linear(float3 c) {
    c = max(c, 0.0);
    float3 lo = c * 12.92;
    float3 hi = 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    return lerp(lo, hi, step(0.0031308, c));
}

float shape_sample(Texture2D t, float2 p) {
    if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0) return 0.0;
    float4 c = t.Sample(wrap_sampler, p);
    return c.r * c.a;
}

float edge_fade(float w, float x) {
    return w > 0.0 ? smoothstep(0.0, w, x) : 1.0;
}

float4 ps_main(PsIn i) : SV_TARGET {
    if (mode_flags.x > 0.5) {
        // Non-fx fallback sprite/mesh part
        float2 uv = i.uv;
        if (mode_flags.y > 0.5) {
            uv.y -= mask_and_scroll.z;
        }
        float4 tex = uMask.Sample(wrap_sampler, uv);
        float a = tex.g * tex.a * sprite_color.a;
        float3 col = sprite_color.rgb * tex.rgb * a;
        if (dissolve_flags.w < 0.5) {
            col = srgb_from_linear(col);
        }
        return float4(col, saturate(a));
    }

    float ef = edge_fade(edge.x, i.uv.x)
             * edge_fade(edge.y, 1.0 - i.uv.x)
             * edge_fade(edge.z, i.uv.y)
             * edge_fade(edge.w, 1.0 - i.uv.y);

    float n = 1.0;
    if (flags.y > 0.5) {
        float c = cos(flags.w);
        float s = sin(flags.w);
        float2 d = i.uv - 0.5;
        // Matches GLSL mat2(c, -s, s, c) * d
        float2 r = float2(c * d.x + s * d.y, -s * d.x + c * d.y) + 0.5;
        float nr = uNoise.Sample(wrap_sampler, r * tiles.xy + tiles.zw * tint_and_time.w).r;
        n = nr > 0.0 ? pow(nr, max(flags.z, 0.35)) : 0.0;
    }

    float m = shape_sample(uMask, i.uv * mask_and_scroll.xy + float2(mask_and_scroll.z, 0.0));

    float3 col;
    float out_a;
    if (dissolve_flags.x > 0.5) {
        float g = dissolve_flags.y > 0.5
            ? m
            : smoothstep(0.0, 0.2, i.uv.x) * smoothstep(0.0, 0.2, 1.0 - i.uv.x)
            * smoothstep(0.0, 0.3, i.uv.y) * smoothstep(0.0, 0.3, 1.0 - i.uv.y);
        float v = g * ef * lerp(1.0, n, 0.3);
        float th = 1.0 - 0.8 * dissolve_flags.z;
        float body = smoothstep(th, th + 0.35, v);
        float hot = smoothstep(th + 0.25, th + 0.75, v);
        col = (base_and_gain.rgb * 0.6 + bright_and_darken.rgb * hot * 0.8)
            * tint_and_time.rgb * body;
        out_a = body * bright_and_darken.w;
    } else {
        float a = 0.8 * (1.0 - exp(-1.4 * m * ef * n * add_and_alpha.w));
        col = lerp(base_and_gain.rgb, bright_and_darken.rgb, m)
            * base_and_gain.w * tint_and_time.rgb * a;
        if (flags.x > 0.5) {
            float m2 = shape_sample(uMask2, i.uv + float2(mask_and_scroll.w, 0.0));
            col += add_and_alpha.rgb * tint_and_time.rgb * 0.8
                 * (1.0 - exp(-1.4 * m2 * ef * n * add_and_alpha.w));
        }
        out_a = a * bright_and_darken.w;
    }

    if (dissolve_flags.w < 0.5) {
        col = srgb_from_linear(col);
    }
    return float4(col, saturate(out_a));
}
)HLSL";

struct Constants {
    glm::mat4 world{1};
    glm::mat4 projection{1};
    glm::vec4 base_and_gain{0};
    glm::vec4 bright_and_darken{0};
    glm::vec4 add_and_alpha{0};
    glm::vec4 tint_and_time{1};
    glm::vec4 tiles{1, 1, 0, 0};
    glm::vec4 mask_and_scroll{1, 1, 0, 0};
    glm::vec4 edge{0};
    glm::vec4 flags{0, 0, 1, 0};
    glm::vec4 dissolve_flags{0, 0, 0, 1};
    glm::vec4 sprite_color{1};
    glm::vec4 mode_flags{0};
};

struct Vertex {
    glm::vec3 p;
    glm::vec2 uv;
};

struct GpuMesh {
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    UINT index_count{};
};

struct FxParams {
    glm::vec3 base{1};
    glm::vec3 bright{1};
    glm::vec3 add{0};
    glm::vec3 tint{1};
    float gain{1.f};
    float darken{1.f};
    float alpha_scale{1.f};
    float strength{1.f};
    float rotate_rad{0.f};
    float noise_power{1.f};
    glm::vec2 noise_tile{1};
    glm::vec2 noise_pan{0};
    glm::vec2 mask_tile{1};
    glm::vec4 edge{0};
    float offset{0.f};
    float offset2{0.f};
    float pan_rest{0.f};
    bool dissolve{false};
    bool has_mask{false};
    bool has_mask2{false};
    bool has_noise{false};
    std::string mask;
    std::string mask2;
    std::string noise;
    std::vector<float> alpha_curve;
    std::vector<float> color_curve;
    std::vector<float> pan_curve;
};

struct Part {
    std::string owner{"weapon"};
    std::string attach{"Root"};
    glm::mat4 local{1};
    float delay{0.f};
    float life{1.f};
    bool loop{false};
    bool is_sprite{false};
    bool is_trail{false};
    bool is_soft{false};
    float opacity{1.f};
    glm::vec3 color{1};
    glm::vec2 sprite_size{0};
    std::string texture;
    GpuMesh mesh;
    bool has_fx{false};
    FxParams fx;
};

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

const assets::PackedBlob* find_blob(const assets::Pack& pack, std::string_view name)
{
    for (const auto& b : pack.blobs) {
        if (b.name == name) return &b;
    }
    return nullptr;
}

glm::vec3 vec3_from(const nlohmann::json& j, glm::vec3 fallback = glm::vec3{0})
{
    if (!j.is_array() || j.size() < 3) return fallback;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()};
}

glm::vec2 vec2_from(const nlohmann::json& j, glm::vec2 fallback = glm::vec2{0})
{
    if (!j.is_array() || j.size() < 2) return fallback;
    return {j[0].get<float>(), j[1].get<float>()};
}

glm::vec4 vec4_from(const nlohmann::json& j, glm::vec4 fallback = glm::vec4{0})
{
    if (!j.is_array() || j.size() < 4) return fallback;
    return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>()};
}

std::vector<float> curve_from(const nlohmann::json& j, const char* key)
{
    if (!j.contains(key) || !j.at(key).is_array()) return {};
    std::vector<float> out;
    out.reserve(j.at(key).size());
    for (const auto& v : j.at(key)) {
        out.push_back(v.is_number() ? v.get<float>() : 0.f);
    }
    return out;
}

template <std::size_t Width>
std::optional<std::array<float, Width>> sample_curve(const std::vector<float>& curve, float u)
{
    if (curve.empty() || curve.size() < Width) return std::nullopt;
    const std::size_t steps = curve.size() / Width;
    if (steps <= 1) {
        std::array<float, Width> out{};
        for (std::size_t k = 0; k < Width; ++k) out[k] = curve[k];
        return out;
    }
    const float clamped = std::clamp(u, 0.f, 1.f);
    const float x = clamped * static_cast<float>(steps - 1);
    const std::size_t i = std::min(steps - 2, static_cast<std::size_t>(std::floor(x)));
    const float w = x - static_cast<float>(i);
    std::array<float, Width> out{};
    for (std::size_t k = 0; k < Width; ++k) {
        const float a = curve[i * Width + k];
        const float b = curve[(i + 1) * Width + k];
        out[k] = a + (b - a) * w;
    }
    return out;
}

ComPtr<ID3D11Buffer> make_buffer(ID3D11Device* device, UINT bytes, UINT bind, const void* data)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = bind;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA init{data, 0, 0};
    ComPtr<ID3D11Buffer> out;
    require(device->CreateBuffer(&desc, data ? &init : nullptr, &out), "Create ReaverFx buffer");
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

GpuMesh load_bin_mesh(ID3D11Device* device, std::span<const std::byte> bin,
                      std::size_t offset, std::size_t verts, std::size_t indices)
{
    const std::size_t pos_bytes = verts * 12;
    const std::size_t uv_bytes = verts * 8;
    const std::size_t idx_bytes = indices * 2;
    if (offset + pos_bytes + uv_bytes + idx_bytes > bin.size()) {
        throw std::runtime_error("ReaverFx mesh out of bounds");
    }
    std::vector<Vertex> v(verts);
    for (std::size_t i = 0; i < verts; ++i) {
        std::memcpy(&v[i].p, bin.data() + offset + i * 12, 12);
        std::memcpy(&v[i].uv, bin.data() + offset + pos_bytes + i * 8, 8);
    }
    std::vector<std::uint16_t> idx(indices);
    std::memcpy(idx.data(), bin.data() + offset + pos_bytes + uv_bytes, idx_bytes);
    return upload_mesh(device, v, idx);
}

ComPtr<ID3D11ShaderResourceView> upload_rgba8(ID3D11Device* device, int w, int h,
                                              const std::uint8_t* pixels)
{
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(w);
    td.Height = static_cast<UINT>(h);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{pixels, static_cast<UINT>(w * 4), 0};
    ComPtr<ID3D11Texture2D> tex;
    require(device->CreateTexture2D(&td, &init, &tex), "Create ReaverFx texture");
    ComPtr<ID3D11ShaderResourceView> srv;
    require(device->CreateShaderResourceView(tex.Get(), nullptr, &srv), "Create ReaverFx SRV");
    return srv;
}

ComPtr<ID3D11ShaderResourceView> make_soft_texture(ID3D11Device* device)
{
    constexpr int N = 64;
    std::vector<std::uint8_t> px(N * N * 4);
    for (int y = 0; y < N; ++y) {
        for (int x = 0; x < N; ++x) {
            const float sy = std::sin(std::numbers::pi_v<float> * (y + 0.5f) / N);
            const float sx = std::sin(std::numbers::pi_v<float> * (x + 0.5f) / N);
            const auto v = static_cast<std::uint8_t>(std::round(255.f * sy * sy * sx * sx));
            const std::size_t idx = static_cast<std::size_t>((y * N + x) * 4);
            px[idx] = px[idx + 1] = px[idx + 2] = v;
            px[idx + 3] = 255;
        }
    }
    return upload_rgba8(device, N, N, px.data());
}

int find_bone(std::span<const std::string> bones, std::string_view name)
{
    for (std::size_t i = 0; i < bones.size(); ++i) {
        if (bones[i] == name) return static_cast<int>(i);
    }
    return -1;
}

} // namespace

struct ReaverFx::Impl {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> wrap_sampler;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11BlendState> premul_blend;
    ComPtr<ID3D11ShaderResourceView> soft_tex;
    std::unordered_map<std::string, ComPtr<ID3D11ShaderResourceView>> textures;
    std::unordered_map<std::string, std::vector<Part>> sets;
    int combo_count{3};
    std::string active_set;
    float active_at{-1e9f};
};

ReaverFx::~ReaverFx() = default;

std::unique_ptr<ReaverFx> ReaverFx::create(
    ID3D11Device* device, const assets::Pack& pack, const nlohmann::json& manifest)
{
    if (!device || !manifest.contains("primeKunai") || !manifest["primeKunai"].is_object()) {
        return nullptr;
    }
    const auto& spec = manifest["primeKunai"];
    const auto fx_stem = spec.value("fx", std::string{});
    if (fx_stem.empty()) return nullptr;

    const auto* jblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".json");
    const auto* bblob = find_blob(pack, "aim-viewmodel/" + fx_stem + ".bin");
    if (!jblob || !bblob) return nullptr;

    const auto fx_doc = nlohmann::json::parse(jblob->bytes.begin(), jblob->bytes.end());
    if (!fx_doc.contains("sets") || !fx_doc["sets"].is_object()) return nullptr;

    bool has_reaver_fx = false;
    for (const auto& [set_name, parts_json] : fx_doc["sets"].items()) {
        if (!parts_json.is_array()) continue;
        for (const auto& p : parts_json) {
            if (p.contains("fx") && p["fx"].is_object()) {
                has_reaver_fx = true;
                break;
            }
        }
        if (has_reaver_fx) break;
    }
    if (!has_reaver_fx) return nullptr;

    auto impl = std::make_unique<Impl>();
    impl->combo_count = std::max(1, spec.value("combo", 3));
    const auto chroma = spec.value("chroma", std::string{"standard"});

    ComPtr<ID3DBlob> vs_blob, ps_blob, err;
    if (FAILED(av::render::cached_compile(kShaderSource, std::strlen(kShaderSource), "reaver_fx", nullptr, nullptr,
                          "vs_main", "vs_5_0", 0, 0, &vs_blob, &err))) {
        throw std::runtime_error(err ? std::string(static_cast<const char*>(err->GetBufferPointer()),
                                                   err->GetBufferSize()) : "ReaverFx VS compile failed");
    }
    if (FAILED(av::render::cached_compile(kShaderSource, std::strlen(kShaderSource), "reaver_fx", nullptr, nullptr,
                          "ps_main", "ps_5_0", 0, 0, &ps_blob, &err))) {
        throw std::runtime_error(err ? std::string(static_cast<const char*>(err->GetBufferPointer()),
                                                   err->GetBufferSize()) : "ReaverFx PS compile failed");
    }
    require(device->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
                                       nullptr, &impl->vs), "Create ReaverFx VS");
    require(device->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(),
                                      nullptr, &impl->ps), "Create ReaverFx PS");
    const std::array<D3D11_INPUT_ELEMENT_DESC, 2> ied{{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    }};
    require(device->CreateInputLayout(ied.data(), static_cast<UINT>(ied.size()),
                                      vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(),
                                      &impl->layout), "Create ReaverFx layout");

    impl->soft_tex = make_soft_texture(device);
    for (const auto& img : pack.images) {
        if (!img.name.starts_with("aim-viewmodel/") || img.texture.mips.empty()) continue;
        const auto rel = img.name.substr(std::string_view("aim-viewmodel/").size());
        const auto& mip = img.texture.mips.front();
        impl->textures.emplace(rel, upload_rgba8(device, mip.width, mip.height, mip.bytes.data()));
    }

    const std::array<Vertex, 4> quad_verts{{
        {{-0.5f, -0.5f, 0.f}, {0.f, 1.f}},
        {{ 0.5f, -0.5f, 0.f}, {1.f, 1.f}},
        {{ 0.5f,  0.5f, 0.f}, {1.f, 0.f}},
        {{-0.5f,  0.5f, 0.f}, {0.f, 0.f}},
    }};
    const std::array<std::uint16_t, 6> quad_idx{0, 1, 2, 0, 2, 3};

    for (const auto& [set_name, parts_json] : fx_doc["sets"].items()) {
        if (!parts_json.is_array()) continue;
        std::vector<Part> built;
        for (const auto& pj : parts_json) {
            if (pj.value("sim", false)) continue;
            Part p;
            p.owner = pj.value("owner", std::string{"weapon"});
            p.attach = pj.value("attach", std::string{"Root"});
            p.delay = pj.value("delay", 0.f);
            p.life = std::max(0.001f, pj.value("life", 1.f));
            p.loop = pj.value("loop", false);
            p.is_sprite = pj.value("kind", std::string{"mesh"}) != "mesh";
            p.is_trail = pj.value("trail", false);
            p.is_soft = pj.value("soft", false);
            p.opacity = pj.value("opacity", 1.f);
            if (pj.contains("texture") && pj["texture"].is_string()) {
                p.texture = pj["texture"].get<std::string>();
            }
            if (pj.contains("color") && pj["color"].is_object()) {
                const auto& cols = pj["color"];
                const auto& col_arr = cols.contains(chroma) ? cols.at(chroma) : cols.at("standard");
                p.color = vec3_from(col_arr, glm::vec3{1});
            }

            const glm::vec3 soff = pj.contains("spawnOffset")
                ? vec3_from(pj["spawnOffset"]) : glm::vec3{0};
            glm::quat srot{1, 0, 0, 0};
            if (pj.contains("spawnRotation") && pj["spawnRotation"].is_array() &&
                pj["spawnRotation"].size() == 4) {
                const auto sq = pj["spawnRotation"].get<std::array<float, 4>>();
                srot = glm::quat{sq[3], sq[0], sq[1], sq[2]};
            }
            const glm::vec3 pos = pj.contains("position")
                ? vec3_from(pj["position"]) : glm::vec3{0};
            glm::quat q{1, 0, 0, 0};
            if (pj.contains("quat") && pj["quat"].is_array() && pj["quat"].size() == 4) {
                const auto pq = pj["quat"].get<std::array<float, 4>>();
                q = glm::quat{pq[3], pq[0], pq[1], pq[2]};
            }
            glm::vec3 sc{1};
            if (p.is_sprite) {
                p.sprite_size = pj.contains("size") ? vec2_from(pj["size"]) : glm::vec2{0};
                if (p.sprite_size.x <= 0.f || p.sprite_size.y <= 0.f) {
                    continue;
                }
                sc = {p.sprite_size.x, p.sprite_size.y, 1.f};
            } else if (pj.contains("scale")) {
                sc = vec3_from(pj["scale"], glm::vec3{1});
            }
            p.local = glm::translate(glm::mat4{1}, soff) * glm::mat4_cast(srot)
                    * glm::translate(glm::mat4{1}, pos) * glm::mat4_cast(q)
                    * glm::scale(glm::mat4{1}, sc);

            if (p.is_sprite) {
                p.mesh = upload_mesh(device, quad_verts, quad_idx);
            } else {
                p.mesh = load_bin_mesh(device, bblob->bytes,
                    pj.at("offset").get<std::size_t>(),
                    pj.at("verts").get<std::size_t>(),
                    pj.at("indices").get<std::size_t>());
            }

            if (!p.is_sprite && pj.contains("fx") && pj["fx"].is_object()) {
                p.has_fx = true;
                const auto& fj = pj["fx"];
                auto& f = p.fx;
                f.base = vec3_from(fj.value("base", nlohmann::json::array({1, 1, 1})), glm::vec3{1});
                f.bright = vec3_from(fj.value("bright", nlohmann::json::array({1, 1, 1})), glm::vec3{1});
                f.add = vec3_from(fj.value("add", nlohmann::json::array({0, 0, 0})), glm::vec3{0});
                f.tint = vec3_from(fj.value("tint", nlohmann::json::array({1, 1, 1})), glm::vec3{1});
                f.gain = fj.value("gain", 1.f);
                f.darken = fj.value("darken", 1.f);
                f.alpha_scale = fj.value("alphaScale", 1.f);
                f.strength = fj.value("strength", 1.f);
                f.rotate_rad = fj.value("rotate", 0.f) * std::numbers::pi_v<float> / 180.f;
                f.noise_power = fj.value("noisePower", 1.f);
                if (f.noise_power == 0.f) f.noise_power = 1.f;
                f.noise_tile = vec2_from(fj.value("noiseTile", nlohmann::json::array({1, 1})), glm::vec2{1});
                f.noise_pan = vec2_from(fj.value("noisePan", nlohmann::json::array({0, 0})), glm::vec2{0});
                f.mask_tile = vec2_from(fj.value("maskTile", nlohmann::json::array({1, 1})), glm::vec2{1});
                f.edge = vec4_from(fj.value("edge", nlohmann::json::array({0, 0, 0, 0})), glm::vec4{0});
                f.offset = fj.value("offset", 0.f);
                f.offset2 = fj.value("offset2", 0.f);
                f.pan_rest = fj.value("panRest", 0.f);
                f.dissolve = fj.value("dissolve", false);
                if (fj.contains("mask") && fj["mask"].is_string()) {
                    f.mask = fj["mask"].get<std::string>();
                } else if (!p.texture.empty()) {
                    f.mask = p.texture;
                }
                f.has_mask = !f.mask.empty() && impl->textures.contains(f.mask);
                if (fj.contains("mask2") && fj["mask2"].is_string()) {
                    f.mask2 = fj["mask2"].get<std::string>();
                    f.has_mask2 = impl->textures.contains(f.mask2);
                }
                if (fj.contains("noise") && fj["noise"].is_string()) {
                    f.noise = fj["noise"].get<std::string>();
                    f.has_noise = impl->textures.contains(f.noise);
                }
                f.alpha_curve = curve_from(fj, "alpha");
                f.color_curve = curve_from(fj, "color");
                f.pan_curve = curve_from(fj, "pan");
            }
            built.push_back(std::move(p));
        }
        impl->sets.emplace(set_name, std::move(built));
    }

    impl->constants = make_buffer(device, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, nullptr);

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&samp, &impl->wrap_sampler), "Create ReaverFx sampler");

    D3D11_RASTERIZER_DESC rast{};
    rast.FillMode = D3D11_FILL_SOLID;
    rast.CullMode = D3D11_CULL_NONE;
    rast.DepthClipEnable = TRUE;
    rast.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&rast, &impl->raster), "Create ReaverFx rasterizer");

    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable = TRUE;
    ds.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&ds, &impl->depth_state), "Create ReaverFx depth state");

    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0].BlendEnable = TRUE;
    blend.RenderTarget[0].SrcBlend = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blend, &impl->premul_blend), "Create ReaverFx blend");

    auto out = std::unique_ptr<ReaverFx>(new ReaverFx());
    out->impl_ = std::move(impl);
    return out;
}

void ReaverFx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                    ID3D11DepthStencilView* depth, const Frame& frame)
{
    if (!impl_ || !context || !target) return;

    auto resolve_world = [&](const Part& part) -> glm::mat4 {
        if (part.owner == "arms") {
            const int b = find_bone(frame.arms_bones, part.attach);
            const glm::mat4 m = b >= 0 && static_cast<std::size_t>(b) < frame.arms_world.size()
                ? frame.arms_world[static_cast<std::size_t>(b)] : glm::mat4{1};
            return frame.arms_mount * m * part.local;
        }
        int b = find_bone(frame.gun_bones, part.attach);
        if (b < 0 && part.attach == "MasterWeapon") {
            b = find_bone(frame.gun_bones, "Root");
        }
        if (b < 0) b = find_bone(frame.gun_bones, "Root");
        const glm::mat4 m = b >= 0 && static_cast<std::size_t>(b) < frame.gun_world.size()
            ? frame.gun_world[static_cast<std::size_t>(b)] : glm::mat4{1};
        return frame.gun_mount * m * part.local;
    };

    context->OMSetRenderTargets(1, &target, depth);
    context->IASetInputLayout(impl_->layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(impl_->vs.Get(), nullptr, 0);
    context->PSSetShader(impl_->ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, impl_->constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, impl_->constants.GetAddressOf());
    context->PSSetSamplers(0, 1, impl_->wrap_sampler.GetAddressOf());
    context->RSSetState(impl_->raster.Get());
    context->OMSetDepthStencilState(impl_->depth_state.Get(), 0);
    const std::array<float, 4> bf{0, 0, 0, 0};
    context->OMSetBlendState(impl_->premul_blend.Get(), bf.data(), 0xffffffffu);

    auto draw_set = [&](const std::string& name, float t, bool loop_set) {
        const auto it = impl_->sets.find(name);
        if (it == impl_->sets.end()) return;
        for (const auto& part : it->second) {
            float local = t - part.delay;
            if ((loop_set || part.loop) && local > part.life) {
                local = std::fmod(local, part.life);
            }
            if (local < 0.f || local > part.life) continue;
            const float u = local / part.life;

            Constants c{};
            c.world = resolve_world(part);
            c.projection = frame.projection;
            c.dissolve_flags.w = frame.srgb_target ? 1.f : 0.f;

            ID3D11ShaderResourceView* srv0 = impl_->soft_tex.Get();
            ID3D11ShaderResourceView* srv1 = impl_->soft_tex.Get();
            ID3D11ShaderResourceView* srv2 = impl_->soft_tex.Get();

            if (part.has_fx) {
                const auto& f = part.fx;
                if (f.has_mask) {
                    if (auto ti = impl_->textures.find(f.mask); ti != impl_->textures.end()) {
                        srv0 = ti->second.Get();
                    }
                }
                if (f.has_mask2) {
                    if (auto ti = impl_->textures.find(f.mask2); ti != impl_->textures.end()) {
                        srv1 = ti->second.Get();
                    }
                }
                if (f.has_noise) {
                    if (auto ti = impl_->textures.find(f.noise); ti != impl_->textures.end()) {
                        srv2 = ti->second.Get();
                    }
                }
                const float alpha_c = sample_curve<1>(f.alpha_curve, u).value_or(std::array<float, 1>{1.f})[0];
                const auto color_c = sample_curve<3>(f.color_curve, u).value_or(std::array<float, 3>{1.f, 1.f, 1.f});
                const float u_alpha = std::max(0.f, alpha_c) * std::min(f.strength, 2.f) * f.alpha_scale;
                const float u_fade = std::min(1.f, std::max(0.f, alpha_c) * std::min(f.strength, 1.5f));
                const glm::vec3 u_tint{
                    std::min(color_c[0] * f.tint.r, 3.f),
                    std::min(color_c[1] * f.tint.g, 3.f),
                    std::min(color_c[2] * f.tint.b, 3.f),
                };
                const auto pan_opt = sample_curve<1>(f.pan_curve, u);
                const float pan_val = pan_opt ? (*pan_opt)[0] : 0.f;
                const float scroll = (pan_opt ? (pan_val - f.pan_rest) : 0.f) + f.offset;
                const float scroll2 = (pan_opt ? (pan_val - f.pan_rest) : 0.f) + f.offset2;

                c.base_and_gain = {f.base, f.gain};
                c.bright_and_darken = {f.bright, f.darken};
                c.add_and_alpha = {f.add, u_alpha};
                c.tint_and_time = {u_tint, local};
                c.tiles = {f.noise_tile, f.noise_pan};
                c.mask_and_scroll = {f.mask_tile, scroll, scroll2};
                c.edge = f.edge;
                c.flags = {f.has_mask2 ? 1.f : 0.f, f.has_noise ? 1.f : 0.f, f.noise_power, f.rotate_rad};
                c.dissolve_flags.x = f.dissolve ? 1.f : 0.f;
                c.dissolve_flags.y = f.has_mask ? 1.f : 0.f;
                c.dissolve_flags.z = u_fade;
                c.mode_flags = {0.f, 0.f, 0.f, 0.f};
            } else {
                if (!part.texture.empty()) {
                    if (auto ti = impl_->textures.find(part.texture); ti != impl_->textures.end()) {
                        srv0 = ti->second.Get();
                    }
                }
                float op = (loop_set || part.loop)
                    ? 0.55f
                    : std::min(1.f, u / 0.12f) * std::min(1.f, (1.f - u) / 0.35f);
                if (part.is_soft) op *= 0.5f;
                op *= part.opacity;
                c.sprite_color = {part.color, op};
                c.mask_and_scroll = {1.f, 1.f, u, 0.f};
                c.mode_flags = {1.f, part.is_trail ? 1.f : 0.f, 0.f, 0.f};
            }

            const std::array<ID3D11ShaderResourceView*, 3> srvs{srv0, srv1, srv2};
            context->PSSetShaderResources(0, 3, srvs.data());
            context->UpdateSubresource(impl_->constants.Get(), 0, nullptr, &c, 0, 0);

            const UINT stride = sizeof(Vertex);
            const UINT offset = 0;
            context->IASetVertexBuffers(0, 1, part.mesh.vb.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(part.mesh.ib.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexed(part.mesh.index_count, 0, 0);
        }
    };

    // Always draw idle set while visible
    draw_set("idle", frame.seconds, true);

    // Select newest active set from (equip, fire, inspect)
    std::string best_set;
    float best_at = -1e9f;
    if (frame.equip_seconds >= 0.f) {
        const float at = frame.seconds - frame.equip_seconds;
        if (at >= best_at) {
            best_at = at;
            best_set = "equip";
        }
    }
    if (frame.fire_seconds >= 0.f) {
        const float at = frame.seconds - frame.fire_seconds;
        if (at >= best_at) {
            best_at = at;
            if (frame.melee_heavy) {
                best_set = "heavy";
            } else {
                const int n = impl_->combo_count;
                const int idx = ((frame.melee_combo % n) + n) % n + 1;
                best_set = "attack" + std::to_string(idx);
            }
        }
    }
    if (frame.inspect_seconds >= 0.f) {
        const float at = frame.seconds - frame.inspect_seconds;
        if (at >= best_at) {
            best_at = at;
            best_set = "inspect";
        }
    }

    if (!best_set.empty()) {
        draw_set(best_set, std::max(0.f, frame.seconds - best_at), false);
    }

    const std::array<ID3D11ShaderResourceView*, 3> clear{nullptr, nullptr, nullptr};
    context->PSSetShaderResources(0, 3, clear.data());
}

} // namespace av
