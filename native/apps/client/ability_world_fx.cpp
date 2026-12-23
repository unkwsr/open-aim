#include "ability_world_fx.hpp"

// ability-world-fx-v1: Jett Cloudburst world effects.
// port: original/app/site/local/jett-smoke.mjs (smoke surface shader, puff/wind maps)
// port: original/app/site/next/js/CnrSARj_.js:288 (ball sphere + gradient sprite + trail),
//       CnrSARj_.js:260 nF (ball curl), spec team/freebuff-vfx-spec.md 1.1.

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/log.hpp"

#include <DirectXMath.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;
using namespace DirectX;

constexpr char smoke_shader[] = R"(
cbuffer Smoke : register(b0) {
    row_major float4x4 view_projection;
    float4 center_scale;
    float4 eye_time;
    float4 tele;
};
Texture2D puff_map : register(t0);
Texture2D wind_map : register(t1);
SamplerState wrap : register(s0);
// three.js samples with flipY; D3D row 0 is the top.
float2 d3d(float2 uv) { return float2(uv.x, 1.0 - uv.y); }
struct In { float3 position : POSITION; float2 uv : TEXCOORD0; };
struct Out { float4 position : SV_Position; float3 local : TEXCOORD0; float3 world : TEXCOORD1; };
Out vs(In input) {
    Out o;
    float t = eye_time.w;
    float puff = puff_map.SampleLevel(wrap, d3d(input.uv * float2(3, 2) + float2(t * .025, 0)), 0).r;
    float3 cloud = input.position * (tele.y > .5 ? 1.0 : (.985 + .03 * puff));
    float3 world = center_scale.xyz + cloud * center_scale.w;
    o.position = mul(float4(world, 1), view_projection);
    o.local = input.position;
    o.world = world;
    return o;
}
float4 ps(Out input) : SV_Target {
    if (tele.y > .5) return float4(1, 1, 1, 1); // flying ball: MeshBasicMaterial 0xffffff
    float t = eye_time.w;
    float3 p = normalize(input.local);
    float3 n = p;
    float3 v = normalize(eye_time.xyz - input.world);
    float2 uv = float2(atan2(p.z, p.x) / 6.2831853 + .5, asin(clamp(p.y, -1., 1.)) / 3.1415927 + .5);
    float2 flow = float2(t * .075, t * -.018);
    float puff = puff_map.Sample(wrap, d3d(uv * float2(3, 2) + flow * .4)).r;
    float clouds = puff_map.Sample(wrap, d3d(uv * float2(5, 3) - flow * .3 + float2(.37, .21))).r;
    float wind = wind_map.Sample(wrap, d3d(uv * float2(2, 1.4) + flow + float2(puff * .09, clouds * .04))).r;
    float curl = wind_map.Sample(wrap, d3d(uv * float2(3, 2) - flow * .65 + float2(.2, .6))).r;
    float nv = dot(n, v);
    float fresnel = pow(1. - abs(nv), 2.);
    float density = saturate(.35 + puff * .5 + clouds * .3);
    float3 color = lerp(float3(.51, .68, .75), float3(.77, .87, .89), density);
    float wisps = smoothstep(.28, .72, wind) * .19 + smoothstep(.42, .8, curl) * .07;
    color = lerp(color, float3(.91, .97, .98), wisps + fresnel * .24);
    color *= .91 + .09 * max(p.y, 0.);
    // gl_FrontFacing on a convex sphere = outward normal faces the eye.
    if (nv < 0) color = lerp(float3(.45, .60, .65), color, .35);
    color += tele.x * fresnel * .035;
    return float4(color, 1);
}
)";

constexpr char sprite_shader[] = R"(
cbuffer Sprite : register(b0) {
    row_major float4x4 view_projection;
    float4 right;
    float4 up;
    float4 center_size;
    float4 opacity;
};
struct Out { float4 position : SV_Position; float2 uv : TEXCOORD0; };
Out vs(uint id : SV_VertexID) {
    const float2 corners[6] = { float2(-1,-1), float2(1,-1), float2(1,1), float2(-1,-1), float2(1,1), float2(-1,1) };
    float2 c = corners[id];
    float3 world = center_size.xyz + (right.xyz * c.x + up.xyz * c.y) * (center_size.w * .5);
    Out o;
    o.position = mul(float4(world, 1), view_projection);
    o.uv = c;
    return o;
}
// CnrSARj_.js:288 64x64 canvas radial gradient: white -> (214,236,255,.9) @.3 -> (142,188,222,.35) @.65 -> clear @1.
float4 ps(Out input) : SV_Target {
    float r = length(input.uv);
    if (r >= 1) discard;
    float4 a = float4(1, 1, 1, 1);
    float4 b = float4(214. / 255, 236. / 255, 1, .9);
    float4 c = float4(142. / 255, 188. / 255, 222. / 255, .35);
    float4 d = float4(142. / 255, 188. / 255, 222. / 255, 0);
    float4 g = r < .3 ? lerp(a, b, r / .3) : r < .65 ? lerp(b, c, (r - .3) / .35) : lerp(c, d, (r - .65) / .35);
    float alpha = g.a * opacity.x;
    return float4(g.rgb * alpha, 1); // additive: src * alpha + dst
}
)";

void require(HRESULT result, const char* what)
{
    if (FAILED(result)) throw std::runtime_error(what);
}

ComPtr<ID3DBlob> compile(const char* source, std::size_t size, const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, errors;
    if (FAILED(D3DCompile(source, size, "ability world fx", nullptr, nullptr, entry, profile,
                          D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
        std::string message = "Cannot compile ability world fx shader";
        if (errors) message += std::string(": ") + static_cast<const char*>(errors->GetBufferPointer());
        throw std::runtime_error(message);
    }
    return code;
}

ComPtr<ID3D11ShaderResourceView> upload_map(ID3D11Device* device, const av::assets::Texture& decoded)
{
    if (decoded.mips.empty()) throw std::runtime_error("Missing smoke mip");
    const auto& mip = decoded.mips.front();
    if (!mip.width || !mip.height || mip.width > 16384 || mip.height > 16384 ||
        mip.bytes.size() != std::size_t(mip.width)*mip.height*4) throw std::runtime_error("Invalid smoke image");
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = mip.width;
    desc.Height = mip.height;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
    ComPtr<ID3D11Texture2D> image;
    require(device->CreateTexture2D(&desc, &data, &image), "Upload jett smoke map");
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateShaderResourceView(image.Get(), nullptr, &view), "Jett smoke map view");
    return view;
}

std::filesystem::path find_smoke_dir(const std::filesystem::path& root)
{
    std::vector<std::filesystem::path> dirs;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        dirs.push_back(std::filesystem::path(upstream) / "app" / "site" / "local" / "jett-smoke");
        dirs.push_back(std::filesystem::path(upstream) / "site" / "local" / "jett-smoke");
    }
    dirs.push_back(root.parent_path() / "original" / "app" / "site" / "local" / "jett-smoke");
    dirs.push_back(root / "assets-local" / "jett-smoke");
    std::error_code ec;
    for (const auto& dir : dirs) {
        if (std::filesystem::is_regular_file(dir / "puff.png", ec)
            && std::filesystem::is_regular_file(dir / "wind.png", ec)) {
            return dir;
        }
    }
    return {};
}

XMFLOAT4X4 view_projection(const av::MapCamera& camera, unsigned width, unsigned height)
{
    // Same camera as DrillDraw (drill_draw.cpp camera_view_projection).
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

} // namespace

AbilityWorldFx::AbilityWorldFx(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device)
{
    const auto svs = compile(smoke_shader, sizeof(smoke_shader) - 1, "vs", "vs_5_0");
    const auto sps = compile(smoke_shader, sizeof(smoke_shader) - 1, "ps", "ps_5_0");
    const auto pvs = compile(sprite_shader, sizeof(sprite_shader) - 1, "vs", "vs_5_0");
    const auto pps = compile(sprite_shader, sizeof(sprite_shader) - 1, "ps", "ps_5_0");
    require(device->CreateVertexShader(svs->GetBufferPointer(), svs->GetBufferSize(), nullptr, &smoke_vs_), "smoke vs");
    require(device->CreatePixelShader(sps->GetBufferPointer(), sps->GetBufferSize(), nullptr, &smoke_ps_), "smoke ps");
    require(device->CreateVertexShader(pvs->GetBufferPointer(), pvs->GetBufferSize(), nullptr, &sprite_vs_), "sprite vs");
    require(device->CreatePixelShader(pps->GetBufferPointer(), pps->GetBufferSize(), nullptr, &sprite_ps_), "sprite ps");
    const D3D11_INPUT_ELEMENT_DESC layout[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
    };
    require(device->CreateInputLayout(layout, 2, svs->GetBufferPointer(), svs->GetBufferSize(), &smoke_layout_),
            "smoke layout");

    // three.js SphereGeometry(1, 48, 32): same vertex order and uv.
    constexpr int ws = 48, hs = 32;
    std::vector<float> verts;
    for (int iy = 0; iy <= hs; ++iy) {
        const float v = float(iy) / hs;
        for (int ix = 0; ix <= ws; ++ix) {
            const float u = float(ix) / ws;
            const float phi = u * 2 * std::numbers::pi_v<float>, theta = v * std::numbers::pi_v<float>;
            verts.insert(verts.end(), {-std::cos(phi) * std::sin(theta), std::cos(theta),
                                       std::sin(phi) * std::sin(theta), u, 1 - v});
        }
    }
    std::vector<std::uint16_t> indices;
    for (int iy = 0; iy < hs; ++iy) {
        for (int ix = 0; ix < ws; ++ix) {
            const auto a = std::uint16_t(iy * (ws + 1) + ix + 1), b = std::uint16_t(iy * (ws + 1) + ix);
            const auto c = std::uint16_t((iy + 1) * (ws + 1) + ix), d = std::uint16_t((iy + 1) * (ws + 1) + ix + 1);
            if (iy != 0) indices.insert(indices.end(), {a, b, d});
            if (iy != hs - 1) indices.insert(indices.end(), {b, c, d});
        }
    }
    sphere_index_count_ = unsigned(indices.size());
    D3D11_BUFFER_DESC vb{UINT(verts.size() * sizeof(float)), D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA vdata{verts.data()};
    require(device->CreateBuffer(&vb, &vdata, &sphere_vertices_), "smoke sphere vb");
    D3D11_BUFFER_DESC ib{UINT(indices.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
    const D3D11_SUBRESOURCE_DATA idata{indices.data()};
    require(device->CreateBuffer(&ib, &idata, &sphere_indices_), "smoke sphere ib");

    D3D11_BUFFER_DESC cb{sizeof(SmokeConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&cb, nullptr, &smoke_constants_), "smoke constants");
    cb.ByteWidth = sizeof(SpriteConstants);
    require(device->CreateBuffer(&cb, nullptr, &sprite_constants_), "sprite constants");

    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &wrap_), "smoke sampler");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE; // side: DoubleSide
    raster.DepthClipEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &no_cull_), "smoke raster");
    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_ONE, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD,
                             D3D11_BLEND_ZERO, D3D11_BLEND_ONE, D3D11_BLEND_OP_ADD,
                             D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &additive_), "sprite blend");
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&depth, &depth_write_), "smoke depth");
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; // sprites: depthWrite false
    require(device->CreateDepthStencilState(&depth, &depth_read_), "sprite depth");

    if (const auto local = av::FileLayers::upward(root).resolve("content/agents/jett-effects.pack")) {
        try {
            const auto pack = av::assets::read_pack(*local);
            for (const auto& image : pack.images) {
                if (image.name == "Wushu_4_PuffSmoke_TFX_Grayscale") puff_ = upload_map(device, image.texture);
                if (image.name == "Wushu_4_WindShape_TFX") wind_ = upload_map(device, image.texture);
            }
            if (puff_ && wind_) { smoke_ready_ = true; return; }
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Local Cloudburst: ") + e.what());
        }
    }
    if (const auto dir = find_smoke_dir(root); !dir.empty()) {
        try {
            const auto load = [&](const char* name) {
                const auto bytes = av::assets::read_asset_bytes(dir / name);
                return upload_map(device, av::assets::decode_image(bytes, name, av::assets::ImageUsage::linear));
            };
            puff_ = load("puff.png");
            wind_ = load("wind.png");
            smoke_ready_ = true;
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Jett smoke maps unavailable: ") + e.what());
        }
    } else {
        av::log(av::LogLevel::warning, "Jett smoke maps (local/jett-smoke) not found");
    }
}

void AbilityWorldFx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                          ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                          const av::MapCamera& camera, double seconds, std::int64_t tick,
                          const av::sim::AbilityState& state, const av::sim::CloudburstRules& rules)
{
    if (state.agent != av::sim::AgentId::jett || !state.enabled || !width || !height) {
        trail_.clear();
        return;
    }
    const auto matrix = view_projection(camera, width, height);
    context->OMSetRenderTargets(1, &target, depth);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(no_cull_.Get());
    draw_cloudburst(context, &matrix.m[0][0], camera, seconds, tick, state, rules);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
}

void AbilityWorldFx::draw_cloudburst(ID3D11DeviceContext* context, const float* vp,
                                     const av::MapCamera& camera, double seconds, std::int64_t tick,
                                     const av::sim::AbilityState& state,
                                     const av::sim::CloudburstRules& rules)
{
    using av::sim::tick_seconds;
    const auto& cb = state.cloudburst;
    const auto forward = av::map_forward(camera.yaw, camera.pitch);
    const XMVECTOR f = XMVectorSet(forward[0], forward[1], forward[2], 0);
    const XMVECTOR r = XMVector3Normalize(XMVector3Cross(f, XMVectorSet(0, 1, 0, 0)));
    const XMVECTOR u = XMVector3Cross(r, f);
    XMFLOAT3 right{}, up{};
    XMStoreFloat3(&right, r);
    XMStoreFloat3(&up, u);

    const UINT stride = sizeof(float) * 5, offset = 0;
    const auto bind_sphere = [&] {
        context->IASetInputLayout(smoke_layout_.Get());
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->IASetVertexBuffers(0, 1, sphere_vertices_.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(sphere_indices_.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->VSSetShader(smoke_vs_.Get(), nullptr, 0);
        context->PSSetShader(smoke_ps_.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, smoke_constants_.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, smoke_constants_.GetAddressOf());
        ID3D11ShaderResourceView* maps[] = {puff_.Get(), wind_.Get()};
        context->VSSetShaderResources(0, 2, maps);
        context->PSSetShaderResources(0, 2, maps);
        context->VSSetSamplers(0, 1, wrap_.GetAddressOf());
        context->PSSetSamplers(0, 1, wrap_.GetAddressOf());
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(depth_write_.Get(), 0);
    };
    const auto sphere = [&](const float center[3], float radius, float tele, bool ball) {
        SmokeConstants c{};
        std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
        c.center_scale[0] = center[0]; c.center_scale[1] = center[1]; c.center_scale[2] = center[2];
        c.center_scale[3] = radius;
        c.eye_time[0] = camera.eye[0]; c.eye_time[1] = camera.eye[1]; c.eye_time[2] = camera.eye[2];
        c.eye_time[3] = float(seconds);
        c.tele[0] = tele;
        c.tele[1] = ball ? 1.f : 0.f;
        context->UpdateSubresource(smoke_constants_.Get(), 0, nullptr, &c, 0, 0);
        context->DrawIndexed(sphere_index_count_, 0, 0);
    };

    // Smoke clouds: SphereGeometry(1,48,32) scaled to radius * cloudburst_scale(age), opaque shell.
    if (smoke_ready_) {
        bool bound = false;
        for (const auto& zone : cb.zones) {
            if (zone.bornTick < 0) continue;
            const auto age = tick - zone.bornTick;
            const double scale = av::sim::cloudburst_scale(rules, age);
            if (scale <= 0) continue;
            if (!bound) { bind_sphere(); bound = true; }
            const double fading = double(age - (rules.lifeTicks - rules.telegraphTicks)) * tick_seconds;
            const float tele = fading >= 0 ? float(.5 + .5 * std::sin(fading * 26)) : 0.f;
            const float center[3] = {float(zone.position.x), float(zone.position.y), float(zone.position.z)};
            sphere(center, float(rules.radius * scale), tele, false);
        }
    }

    // Flying ball (phase 2): white 0.12 m sphere + 0.9 m additive gradient sprite + 16-sprite trail.
    if (cb.phase != 2) {
        trail_.clear();
        flight_since_ = -1;
        return;
    }
    if (flight_since_ != cb.since) {
        flight_since_ = cb.since;
        trail_.clear();
    }
    const double lead = std::clamp(seconds - double(tick) * tick_seconds, 0.0, tick_seconds);
    float ball[3] = {float(cb.position.x + cb.velocity.x * lead), float(cb.position.y + cb.velocity.y * lead),
                     float(cb.position.z + cb.velocity.z * lead)};
    const auto distance = [](const std::array<float, 3>& a, const float b[3]) {
        return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    };
    if (!trail_.empty() && distance(trail_.front(), ball) > 3.f) trail_.clear();
    if (trail_.empty() || distance(trail_.front(), ball) >= .12f) {
        trail_.push_front({ball[0], ball[1], ball[2]});
        if (trail_.size() > 16) trail_.pop_back();
    }
    // nF curl: (-0.28, -0.22, 0) in camera space, fading out over 0.2 s of flight.
    const double flight = std::max(0.0, double(tick - cb.since) * tick_seconds);
    const float k = float(std::max(0.0, 1.0 - flight / .2));
    for (int i = 0; i < 3; ++i) {
        ball[i] += k * (-.28f * (&right.x)[i] - .22f * (&up.x)[i]);
    }
    ball_center_ = av::sim::Vec3{ball[0], ball[1], ball[2]};
    bind_sphere();
    sphere(ball, .12f, 0, true);

    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(sprite_vs_.Get(), nullptr, 0);
    context->PSSetShader(sprite_ps_.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, sprite_constants_.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, sprite_constants_.GetAddressOf());
    context->OMSetBlendState(additive_.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(depth_read_.Get(), 0);
    const auto sprite = [&](const float center[3], float size, float opacity) {
        SpriteConstants c{};
        std::memcpy(c.view_projection, vp, sizeof(c.view_projection));
        c.right[0] = right.x; c.right[1] = right.y; c.right[2] = right.z;
        c.up[0] = up.x; c.up[1] = up.y; c.up[2] = up.z;
        c.center_size[0] = center[0]; c.center_size[1] = center[1]; c.center_size[2] = center[2];
        c.center_size[3] = size;
        c.opacity[0] = opacity;
        context->UpdateSubresource(sprite_constants_.Get(), 0, nullptr, &c, 0, 0);
        context->Draw(6, 0);
    };
    for (std::size_t i = 0; i < trail_.size(); ++i) {
        const float fi = float(i);
        sprite(trail_[i].data(), .55f * (1 - fi / 20), .5f * (1 - fi / 16));
    }
    sprite(ball, .9f, 1.f);
}

} // namespace aimval
