#include "bladestorm_vfx.hpp"
#include "bladestorm_swirl_data.hpp"

// jett-ult-v1: Jett Blade Storm world knife trails and wind swirl.
// port: original/app/site/aim-tracers/bladestorm.mjs (createBladeStormTracer)

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/log.hpp"
#include "av/core/file_layers.hpp"
#include <map>
#include <nlohmann/json.hpp>

#include <DirectXMath.h>
#include <d3dcompiler.h>
#include <glm/gtc/quaternion.hpp>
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

constexpr int kCapacity = 24;
constexpr double kLifetime = 0.4;

constexpr char beam_shader[] = R"(
cbuffer Frame : register(b0) {
    row_major float4x4 view_projection;
};
Texture2D wind : register(t0);
SamplerState smp : register(s0);
struct In {
    float3 position : POSITION;
    float3 beam : TEXCOORD0;
    float2 uv : TEXCOORD1;
};
struct Out {
    float4 position : SV_Position;
    float3 beam : TEXCOORD0;
    float2 uv : TEXCOORD1;
};
Out vs(In input) {
    Out o;
    o.position = mul(float4(input.position, 1.0), view_projection);
    o.beam = input.beam;
    o.uv = input.uv;
    return o;
}
float4 ps(Out input) : SV_Target {
    float edge = abs(input.uv.y - 0.5);
    float taper = smoothstep(0.0, 0.06, input.uv.x) * (1.0 - smoothstep(0.75, 1.0, input.uv.x));
    float pattern = wind.Sample(smp, float2(frac(input.uv.x * input.beam.z - input.beam.x * 4.0), 1.0 - input.uv.y)).r;
    float core = 1.0 - smoothstep(0.015, 0.09, edge);
    float ribbon = pattern * (1.0 - smoothstep(0.08, 0.5, edge));
    float alpha = (core * 0.85 + ribbon * 0.65) * input.beam.y * taper;
    return float4(lerp(float3(0.30, 0.63, 1.0), float3(0.88, 0.97, 1.0), core), alpha);
}
)";

constexpr char swirl_shader[] = R"(
cbuffer Swirl : register(b0) {
    row_major float4x4 view_projection;
    row_major float4x4 model;
    float4 params; // x fade
};
Texture2D wind : register(t0);
SamplerState smp : register(s0);
struct In {
    float3 position : POSITION;
    float2 uv : TEXCOORD0;
};
struct Out {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float fade : TEXCOORD1;
};
Out vs(In input) {
    Out o;
    float4 world = mul(float4(input.position, 1.0), model);
    o.position = mul(world, view_projection);
    o.uv = input.uv;
    o.fade = params.x;
    return o;
}
float4 ps(Out input) : SV_Target {
    if (params.y > 0) {
        float4 tex = wind.Sample(smp, input.uv + float2(0, params.z));
        if (params.y == 2) return float4(tex.rgb, 1);
        return float4(.42, .84, 1, saturate(tex.r * tex.a * input.fade));
    }
    float mask = wind.Sample(smp, float2(input.uv.x, 1.0 - input.uv.y)).r;
    return float4(0.38, 0.73, 1.0, mask * input.fade * 0.42);
}
)";

struct BeamVertex {
    float x, y, z;
    float age, alpha, repeats;
    float u, v;
};

struct SwirlVertex {
    float x, y, z;
    float u, v;
};

struct alignas(16) BeamConstants {
    float view_projection[16];
};

struct alignas(16) SwirlConstants {
    float view_projection[16];
    float model[16];
    float params[4];
};
static_assert(sizeof(SwirlConstants) == 144 && sizeof(SwirlVertex) == 20);

ComPtr<ID3DBlob> compile_shader(const char* source, const char* entry, const char* target)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = D3DCompile(source, std::strlen(source), nullptr, nullptr, nullptr,
                                  entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  &code, &errors);
    if (FAILED(hr)) {
        std::string msg = "BladeStormVfx shader compile failed";
        if (errors) {
            msg.append(": ").append(static_cast<const char*>(errors->GetBufferPointer()),
                                    errors->GetBufferSize());
        }
        throw std::runtime_error(msg);
    }
    return code;
}

std::filesystem::path find_wind_texture(const std::filesystem::path& root)
{
    std::vector<std::filesystem::path> candidates;
    if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
        candidates.push_back(std::filesystem::path(upstream) / "app" / "site" / "aim-tracers" / "bladestorm-wind.png");
        candidates.push_back(std::filesystem::path(upstream) / "site" / "aim-tracers" / "bladestorm-wind.png");
    }
    candidates.push_back(root / "assets-local" / "aim-tracers" / "bladestorm-wind.png");
    candidates.push_back(root / ".." / "original" / "app" / "site" / "aim-tracers" / "bladestorm-wind.png");
    for (const auto& p : candidates) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(p, ec)) {
            return p;
        }
    }
    return {};
}

XMFLOAT4X4 view_projection(const av::MapCamera& camera, unsigned width, unsigned height)
{
    const auto direction = av::map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1.f),
                                 XMVectorSet(direction[0], direction[1], direction[2], 0.f),
                                 XMVectorSet(0.f, 1.f, 0.f, 0.f));
    if (camera.roll != 0.f) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360.f)) * 9.f / 16.f;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2.f,
                                                     float(width) / float(height), .1f, 200.f);
    XMFLOAT4X4 matrix{};
    XMStoreFloat4x4(&matrix, view * projection);
    return matrix;
}

glm::quat quat_from_unit_vectors(const glm::vec3& from, const glm::vec3& to)
{
    float r = glm::dot(from, to) + 1.f;
    if (r < 1e-6f) {
        r = 0.f;
        if (std::abs(from.x) > std::abs(from.z)) {
            return glm::normalize(glm::quat{r, -from.y, from.x, 0.f});
        }
        return glm::normalize(glm::quat{r, 0.f, -from.z, from.y});
    }
    const glm::vec3 c = glm::cross(from, to);
    return glm::normalize(glm::quat{r, c.x, c.y, c.z});
}

} // namespace

struct BladeStormVfx::Impl {
    struct Mesh {
        ComPtr<ID3D11Buffer> vertices, indices;
        UINT count{};
    };
    std::map<std::string, Mesh, std::less<>> meshes;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>, std::less<>> images;
    bool ready{false};
    ComPtr<ID3D11VertexShader> beam_vs, swirl_vs;
    ComPtr<ID3D11PixelShader> beam_ps, swirl_ps;
    ComPtr<ID3D11InputLayout> beam_layout, swirl_layout;
    ComPtr<ID3D11Buffer> beam_vb, beam_ib, beam_cb;
    ComPtr<ID3D11Buffer> swirl_vb, swirl_ib, swirl_cb;
    ComPtr<ID3D11ShaderResourceView> wind_srv;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11BlendState> additive;
    ComPtr<ID3D11DepthStencilState> depth_state;
    ComPtr<ID3D11RasterizerState> raster;
    UINT swirl_index_count{};
};

BladeStormVfx::BladeStormVfx(ID3D11Device* device, const std::filesystem::path& root)
    : impl_(std::make_unique<Impl>())
{
    const auto upload = [&](const av::assets::Texture& decoded) {
        if (decoded.mips.empty()) throw std::runtime_error("Missing effect texture");
        const auto& mip = decoded.mips.front();
        if (!mip.width || !mip.height || mip.width > 16384 || mip.height > 16384 ||
            mip.bytes.size() != std::size_t(mip.width)*mip.height*4) throw std::runtime_error("Invalid effect texture");
        D3D11_TEXTURE2D_DESC td{};
        td.Width = mip.width;
        td.Height = mip.height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_IMMUTABLE;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{};
        init.pSysMem = mip.bytes.data();
        init.SysMemPitch = mip.width * 4;
        ComPtr<ID3D11Texture2D> tex;
        ComPtr<ID3D11ShaderResourceView> view;
        if (FAILED(device->CreateTexture2D(&td, &init, &tex)) ||
            FAILED(device->CreateShaderResourceView(tex.Get(), nullptr, &view))) {
            throw std::runtime_error("Create bladestorm wind texture failed");
        }
        return view;
    };
    if (const auto local = av::FileLayers::upward(root).resolve("content/agents/jett-effects.pack")) {
        try {
            const auto pack = av::assets::read_pack(*local);
            const auto blob = [&](const char* name) -> const std::vector<std::byte>& {
                for (const auto& b : pack.blobs) if (b.name == name) return b.bytes;
                throw std::runtime_error("Missing Jett effect data");
            };
            const auto& bytes = blob("effects.json");
            const auto* start = reinterpret_cast<const char*>(bytes.data());
            const auto doc = nlohmann::json::parse(start, start + bytes.size());
            const auto& data = blob("effects.bin");
            for (const auto& [key, spec] : doc.at("meshes").items()) {
                const auto vb = spec.at("vertices").get<std::array<UINT, 2>>();
                const auto ib = spec.at("indices").get<std::array<UINT, 2>>();
                if (!vb[1] || !ib[1] || vb[1] % sizeof(SwirlVertex) || ib[1] % 6 ||
                    std::size_t(vb[0])+vb[1] > data.size() || std::size_t(ib[0])+ib[1] > data.size())
                    throw std::runtime_error("Invalid Jett effect mesh range");
                for (std::size_t k = 0; k < ib[1]; k+=2) {
                    std::uint16_t index;
                    std::memcpy(&index, data.data()+ib[0]+k, 2);
                    if (index >= vb[1]/sizeof(SwirlVertex)) throw std::runtime_error("Invalid effect index");
                }
                auto& mesh = impl_->meshes[key];
                const D3D11_BUFFER_DESC v{vb[1], D3D11_USAGE_IMMUTABLE, D3D11_BIND_VERTEX_BUFFER};
                const D3D11_BUFFER_DESC i{ib[1], D3D11_USAGE_IMMUTABLE, D3D11_BIND_INDEX_BUFFER};
                const D3D11_SUBRESOURCE_DATA vertices{data.data()+vb[0]}, indices{data.data()+ib[0]};
                if (FAILED(device->CreateBuffer(&v, &vertices, &mesh.vertices)) ||
                    FAILED(device->CreateBuffer(&i, &indices, &mesh.indices)))
                    throw std::runtime_error("Jett effect buffer allocation failed");
                mesh.count = ib[1]/2;
            }
            for (const auto& image : pack.images) impl_->images.emplace(image.name, upload(image.texture));
            impl_->wind_srv = impl_->images.at("Wushu_X_BladeTwirl_TFX");
        } catch (const std::exception& e) {
            impl_->meshes.clear();
            impl_->images.clear();
            av::log(av::LogLevel::warning, std::string("Local Jett effects: ") + e.what());
        }
    }
    if (!impl_->wind_srv) {
        const auto tex_path = find_wind_texture(root);
        if (tex_path.empty()) return;
        const auto bytes = av::assets::read_asset_bytes(tex_path);
        impl_->wind_srv = upload(av::assets::decode_image(bytes, tex_path.filename().string(),
                                                        av::assets::ImageUsage::linear));
    }

    {
        const auto vs = compile_shader(beam_shader, "vs", "vs_5_0");
        const auto ps = compile_shader(beam_shader, "ps", "ps_5_0");
        device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &impl_->beam_vs);
        device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &impl_->beam_ps);
        const D3D11_INPUT_ELEMENT_DESC desc[]{
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(BeamVertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(BeamVertex, age), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(BeamVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        device->CreateInputLayout(desc, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &impl_->beam_layout);
    }
    {
        const auto vs = compile_shader(swirl_shader, "vs", "vs_5_0");
        const auto ps = compile_shader(swirl_shader, "ps", "ps_5_0");
        device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &impl_->swirl_vs);
        device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &impl_->swirl_ps);
        const D3D11_INPUT_ELEMENT_DESC desc[]{
            {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(SwirlVertex, x), D3D11_INPUT_PER_VERTEX_DATA, 0},
            {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(SwirlVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0},
        };
        device->CreateInputLayout(desc, 2, vs->GetBufferPointer(), vs->GetBufferSize(), &impl_->swirl_layout);
    }

    {
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth = sizeof(BeamVertex) * kCapacity * 4;
        vb.Usage = D3D11_USAGE_DYNAMIC;
        vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        device->CreateBuffer(&vb, nullptr, &impl_->beam_vb);

        std::array<std::uint16_t, kCapacity * 6> indices{};
        for (int i = 0; i < kCapacity; ++i) {
            const auto v = static_cast<std::uint16_t>(i * 4);
            indices[i * 6 + 0] = v;
            indices[i * 6 + 1] = v + 1;
            indices[i * 6 + 2] = v + 2;
            indices[i * 6 + 3] = v + 2;
            indices[i * 6 + 4] = v + 1;
            indices[i * 6 + 5] = v + 3;
        }
        D3D11_BUFFER_DESC ib{};
        ib.ByteWidth = sizeof(indices);
        ib.Usage = D3D11_USAGE_IMMUTABLE;
        ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA ib_data{indices.data(), 0, 0};
        device->CreateBuffer(&ib, &ib_data, &impl_->beam_ib);

        D3D11_BUFFER_DESC cb{sizeof(BeamConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
        device->CreateBuffer(&cb, nullptr, &impl_->beam_cb);
    }
    {
        const std::size_t vcount = bladestorm_swirl::kPositions.size() / 3;
        std::vector<SwirlVertex> verts(vcount);
        for (std::size_t i = 0; i < vcount; ++i) {
            verts[i] = {
                bladestorm_swirl::kPositions[i * 3 + 0],
                bladestorm_swirl::kPositions[i * 3 + 1],
                bladestorm_swirl::kPositions[i * 3 + 2],
                bladestorm_swirl::kUvs[i * 2 + 0],
                bladestorm_swirl::kUvs[i * 2 + 1],
            };
        }
        D3D11_BUFFER_DESC vb{};
        vb.ByteWidth = static_cast<UINT>(verts.size() * sizeof(SwirlVertex));
        vb.Usage = D3D11_USAGE_IMMUTABLE;
        vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA vb_data{verts.data(), 0, 0};
        device->CreateBuffer(&vb, &vb_data, &impl_->swirl_vb);

        impl_->swirl_index_count = static_cast<UINT>(bladestorm_swirl::kIndices.size());
        D3D11_BUFFER_DESC ib{};
        ib.ByteWidth = static_cast<UINT>(bladestorm_swirl::kIndices.size() * sizeof(std::uint16_t));
        ib.Usage = D3D11_USAGE_IMMUTABLE;
        ib.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA ib_data{bladestorm_swirl::kIndices.data(), 0, 0};
        device->CreateBuffer(&ib, &ib_data, &impl_->swirl_ib);

        D3D11_BUFFER_DESC cb{sizeof(SwirlConstants), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
        device->CreateBuffer(&cb, nullptr, &impl_->swirl_cb);
    }

    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    device->CreateSamplerState(&sd, &impl_->sampler);

    D3D11_BLEND_DESC bd{};
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_ONE;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    device->CreateBlendState(&bd, &impl_->additive);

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

BladeStormVfx::~BladeStormVfx() = default;

bool BladeStormVfx::ready() const
{
    return impl_->ready;
}

void BladeStormVfx::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                         ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                         const av::MapCamera& camera, std::span<const BladeStormTrail> trails,
                         double now, std::span<const JettEffect> effects)
{
    if (!impl_->ready || (trails.empty() && effects.empty()) || width == 0 || height == 0) {
        return;
    }

    const glm::vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    const auto dir = av::map_forward(camera.yaw, camera.pitch);
    const glm::vec3 fwd{dir[0], dir[1], dir[2]};
    const glm::vec3 cam_right = glm::normalize(glm::cross(fwd, glm::vec3{0.f, 1.f, 0.f}));
    const glm::vec3 cam_up = glm::cross(cam_right, fwd);

    std::array<BeamVertex, kCapacity * 4> beam_verts{};
    struct SwirlItem {
        XMFLOAT4X4 model;
        float fade;
    };
    std::array<SwirlItem, kCapacity> swirls{};
    int count = 0;

    for (const auto& trail : trails) {
        if (count >= kCapacity) {
            break;
        }
        const double age_d = now - trail.at;
        if (age_d < 0.0 || age_d >= kLifetime) {
            continue;
        }
        const glm::vec3 start{float(trail.start.x), float(trail.start.y), float(trail.start.z)};
        const glm::vec3 end{float(trail.end.x), float(trail.end.y), float(trail.end.z)};
        const glm::vec3 delta = end - start;
        const float dist = glm::length(delta);
        if (dist * dist < 0.001f) {
            continue;
        }
        const glm::vec3 axis = delta / dist;
        const float age = static_cast<float>(age_d);
        const float fade = static_cast<float>((1.0 - age_d / kLifetime) * (1.0 - age_d / kLifetime));

        glm::vec3 side = glm::cross(axis, eye - start);
        if (glm::dot(side, side) < 1e-9f) {
            side = cam_up;
        }
        side = glm::normalize(side) * (trail.burst ? 0.04f : 0.075f);

        const float alpha = fade * (trail.burst ? 0.72f : 1.0f);
        const float repeats = std::max(1.0f, dist / 4.0f);
        const int base = count * 4;
        beam_verts[base + 0] = {start.x + side.x, start.y + side.y, start.z + side.z, age, alpha, repeats, 0.f, 0.f};
        beam_verts[base + 1] = {start.x - side.x, start.y - side.y, start.z - side.z, age, alpha, repeats, 0.f, 1.f};
        beam_verts[base + 2] = {end.x + side.x, end.y + side.y, end.z + side.z, age, alpha, repeats, 1.f, 0.f};
        beam_verts[base + 3] = {end.x - side.x, end.y - side.y, end.z - side.z, age, alpha, repeats, 1.f, 1.f};

        const glm::vec3 pos = start + axis * (0.34f + age * 2.0f);
        const glm::quat q = quat_from_unit_vectors(glm::vec3{0.f, 0.f, 1.f}, axis) *
            glm::angleAxis(age * 12.0f, glm::vec3{0.f, 0.f, 1.f});
        const float xy = 0.22f + age * 0.4f;
        const XMVECTOR xq = XMVectorSet(q.x, q.y, q.z, q.w);
        const XMMATRIX m = XMMatrixScaling(xy, xy, 0.85f) *
            XMMatrixRotationQuaternion(xq) *
            XMMatrixTranslation(pos.x, pos.y, pos.z);
        XMStoreFloat4x4(&swirls[count].model, m);
        swirls[count].fade = fade;
        ++count;
    }

    if (count == 0 && (effects.empty() || impl_->meshes.empty())) {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(impl_->beam_vb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        std::memcpy(mapped.pData, beam_verts.data(), static_cast<std::size_t>(count * 4) * sizeof(BeamVertex));
        context->Unmap(impl_->beam_vb.Get(), 0);
    }

    const XMFLOAT4X4 vp = view_projection(camera, width, height);
    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetBlendState(impl_->additive.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(impl_->depth_state.Get(), 0);
    context->RSSetState(impl_->raster.Get());
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11ShaderResourceView* srv = impl_->wind_srv.Get();
    ID3D11SamplerState* smp = impl_->sampler.Get();
    context->PSSetShaderResources(0, 1, &srv);
    context->PSSetSamplers(0, 1, &smp);

    // Beam pass.
    {
        BeamConstants bc{};
        std::memcpy(bc.view_projection, &vp, sizeof(bc.view_projection));
        context->UpdateSubresource(impl_->beam_cb.Get(), 0, nullptr, &bc, 0, 0);
        const UINT stride = sizeof(BeamVertex);
        const UINT offset = 0;
        context->IASetInputLayout(impl_->beam_layout.Get());
        context->IASetVertexBuffers(0, 1, impl_->beam_vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(impl_->beam_ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->VSSetShader(impl_->beam_vs.Get(), nullptr, 0);
        context->PSSetShader(impl_->beam_ps.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, impl_->beam_cb.GetAddressOf());
        context->DrawIndexed(static_cast<UINT>(count * 6), 0, 0);
    }

    // Swirl pass.
    {
        const UINT stride = sizeof(SwirlVertex);
        const UINT offset = 0;
        context->IASetInputLayout(impl_->swirl_layout.Get());
        context->IASetVertexBuffers(0, 1, impl_->swirl_vb.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(impl_->swirl_ib.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->VSSetShader(impl_->swirl_vs.Get(), nullptr, 0);
        context->PSSetShader(impl_->swirl_ps.Get(), nullptr, 0);
        context->VSSetConstantBuffers(0, 1, impl_->swirl_cb.GetAddressOf());
        context->PSSetConstantBuffers(0, 1, impl_->swirl_cb.GetAddressOf());
        for (int i = 0; i < count; ++i) {
            SwirlConstants sc{};
            std::memcpy(sc.view_projection, &vp, sizeof(sc.view_projection));
            std::memcpy(sc.model, &swirls[i].model, sizeof(sc.model));
            sc.params[0] = swirls[i].fade;
            context->UpdateSubresource(impl_->swirl_cb.Get(), 0, nullptr, &sc, 0, 0);
            context->DrawIndexed(impl_->swirl_index_count, 0, 0);
        }
        const auto draw_local = [&](std::string_view name, std::string_view texture, const XMMATRIX& transform,
                                    float opacity, float scroll, bool solid) {
            const auto m = impl_->meshes.find(name);
            const auto image = impl_->images.find(texture);
            if (m == impl_->meshes.end() || image == impl_->images.end()) return;
            SwirlConstants sc{};
            std::memcpy(sc.view_projection, &vp, sizeof(vp));
            XMFLOAT4X4 matrix;
            XMStoreFloat4x4(&matrix, transform);
            std::memcpy(sc.model, &matrix, sizeof(matrix));
            sc.params[0] = opacity;
            sc.params[1] = solid ? 2.f : 1.f;
            sc.params[2] = scroll;
            context->UpdateSubresource(impl_->swirl_cb.Get(), 0, nullptr, &sc, 0, 0);
            context->IASetVertexBuffers(0, 1, m->second.vertices.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(m->second.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->PSSetShaderResources(0, 1, image->second.GetAddressOf());
            context->OMSetBlendState(solid ? nullptr : impl_->additive.Get(), nullptr, UINT_MAX);
            context->DrawIndexed(m->second.count, 0, 0);
        };
        for (const auto& fx : effects) {
            const glm::vec3 origin = fx.world ? glm::vec3(fx.origin) :
                eye + .65f*fwd + fx.side*cam_right - .14f*cam_up;
            const auto q = quat_from_unit_vectors({0,1,0}, fwd);
            const auto m = XMMatrixScaling(fx.scale, fx.scale, fx.scale) *
                XMMatrixRotationQuaternion(XMVectorSet(q.x,q.y,q.z,q.w)) *
                XMMatrixTranslation(origin.x,origin.y,origin.z);
            draw_local(fx.mesh, fx.texture, m, fx.opacity, fx.time, false);
        }
        // Visual travel only. Sim pellets determine the exact ray and impact point.
        for (const auto& trail : trails) {
            const glm::vec3 start(trail.start), delta = glm::vec3(trail.end) - start;
            const float length = glm::length(delta);
            const float t = static_cast<float>(now - trail.at);
            const float life = std::clamp(length / 100.f, .035f, .18f);
            if (length < .01f || t < 0.f || t >= life) continue;
            const auto pos = start + delta * (t/life);
            const auto q = quat_from_unit_vectors({1,0,0}, delta / length);
            const auto m = XMMatrixScaling(.01f,.01f,.01f) *
                XMMatrixRotationQuaternion(XMVectorSet(q.x,q.y,q.z,q.w)) *
                XMMatrixTranslation(pos.x,pos.y,pos.z);
            draw_local("blade", "blade", m, 1, 0, true);
        }
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(nullptr, 0);
    }
}

} // namespace aimval
