#include "av/render/static_map.hpp"
#include "av/render/scene_target.hpp"

#include "av/assets/image.hpp"
#include "av/assets/map_visual.hpp"
#include "av/core/log.hpp"
#include "agents/ground_shadows.hpp"
#include "map_data.hpp"
#include "map_depth_layer.hpp"
#include "map_pvs.hpp"
#include "map_vfx.hpp"
#include "shadow_cascades.hpp"
#include "ssao_targets.hpp"

#include <d3dcompiler.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <utility>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;
using namespace map_detail;
using Float3 = std::array<float, 3>;
using Float4 = std::array<float, 4>;

#include "arena_occlusion.inc"

constexpr const char* shader =
#include "agents/ground_shadow_shader.inc"
#include "ssao_shader.inc"
#include "sun_shadow_shader.inc"
#include "map_shader.inc"
    ;
constexpr DXGI_FORMAT color_format = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr DXGI_FORMAT depth_format = DXGI_FORMAT_D32_FLOAT;
// Batches smaller than this half diagonal in metres are always drawn, see the PVS note below.
constexpr float pvs_min_radius = 3;

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) {
        throw std::runtime_error(std::string(operation) + " failed (" +
                                 std::to_string(result) + ")");
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* model)
{
    ComPtr<ID3DBlob> bytecode;
    ComPtr<ID3DBlob> errors;
    if (FAILED(D3DCompile(shader, std::char_traits<char>::length(shader), "map_shader.inc",
                          nullptr, nullptr, entry, model, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                          &bytecode, &errors))) {
        throw std::runtime_error(std::string(entry) + ": " +
            (errors ? static_cast<const char*>(errors->GetBufferPointer()) : "compile failed"));
    }
    return bytecode;
}

ComPtr<ID3D11Buffer> make_buffer(ID3D11Device* device, UINT kind, std::size_t size,
                                  const void* data = nullptr)
{
    if (size > UINT_MAX) {
        throw std::runtime_error("Map buffer exceeds the D3D11 limit");
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(size);
    desc.BindFlags = kind;
    desc.Usage = data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA initial{data};
    ComPtr<ID3D11Buffer> result;
    require(device->CreateBuffer(&desc, data ? &initial : nullptr, &result), "CreateBuffer");
    return result;
}

// D3D11 only creates a block compressed texture when its top mip is a multiple of 4. The pack
// keeps 1x1 and 2x2 images compressed, so those are padded to one block and decoded to RGBA8
// by the GPU, mip by mip.
class SmallDecoder {
public:
    SmallDecoder(ID3D11Device* device, ID3D11VertexShader* vertex, ID3D11PixelShader* pixel)
        : device_(device), vertex_(vertex), pixel_(pixel)
    {
        device->GetImmediateContext(&context_);
    }

    ComPtr<ID3D11ShaderResourceView> decode(const assets::Texture& texture, bool srgb) const
    {
        using F = assets::TextureFormat;
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = texture.mips.front().width;
        desc.Height = texture.mips.front().height;
        desc.MipLevels = static_cast<UINT>(texture.mips.size());
        desc.ArraySize = 1;
        desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> decoded;
        require(device_->CreateTexture2D(&desc, nullptr, &decoded), "Create decoded small texture");
        DXGI_FORMAT source = DXGI_FORMAT_UNKNOWN;
        switch (texture.format) {
        case F::bc1: source = DXGI_FORMAT_BC1_UNORM; break;
        case F::bc3: source = DXGI_FORMAT_BC3_UNORM; break;
        case F::bc4: source = DXGI_FORMAT_BC4_UNORM; break;
        case F::bc5: source = DXGI_FORMAT_BC5_UNORM; break;
        case F::bc7: source = DXGI_FORMAT_BC7_UNORM; break;
        case F::rgba8:
            throw std::runtime_error("SmallDecoder expects a block-compressed texture format");
        }
        const UINT block = (texture.format == F::bc1 || texture.format == F::bc4) ? 8 : 16;
        context_->IASetInputLayout(nullptr);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(vertex_, nullptr, 0);
        context_->PSSetShader(pixel_, nullptr, 0);
        context_->OMSetDepthStencilState(nullptr, 0);
        context_->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context_->RSSetState(nullptr);
        for (UINT level = 0; level < desc.MipLevels; ++level) {
            const auto& mip = texture.mips[level];
            D3D11_TEXTURE2D_DESC padded{};
            padded.Width = (mip.width + 3) / 4 * 4;
            padded.Height = (mip.height + 3) / 4 * 4;
            padded.MipLevels = padded.ArraySize = padded.SampleDesc.Count = 1;
            padded.Format = source;
            padded.Usage = D3D11_USAGE_IMMUTABLE;
            padded.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), (padded.Width / 4) * block, 0};
            ComPtr<ID3D11Texture2D> blocks;
            require(device_->CreateTexture2D(&padded, &data, &blocks), "Create padded block texture");
            ComPtr<ID3D11ShaderResourceView> input;
            require(device_->CreateShaderResourceView(blocks.Get(), nullptr, &input),
                    "Create padded block view");
            D3D11_RENDER_TARGET_VIEW_DESC target_desc{};
            target_desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            target_desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            target_desc.Texture2D.MipSlice = level;
            ComPtr<ID3D11RenderTargetView> target;
            require(device_->CreateRenderTargetView(decoded.Get(), &target_desc, &target),
                    "Create decoded mip target");
            context_->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
            const D3D11_VIEWPORT view{0, 0, static_cast<float>(mip.width),
                                      static_cast<float>(mip.height), 0, 1};
            context_->RSSetViewports(1, &view);
            context_->PSSetShaderResources(9, 1, input.GetAddressOf());
            context_->Draw(3, 0);
        }
        ID3D11ShaderResourceView* none = nullptr;
        context_->PSSetShaderResources(9, 1, &none);
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        D3D11_SHADER_RESOURCE_VIEW_DESC view_desc{};
        view_desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
        view_desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        view_desc.Texture2D.MipLevels = desc.MipLevels;
        ComPtr<ID3D11ShaderResourceView> view;
        require(device_->CreateShaderResourceView(decoded.Get(), &view_desc, &view),
                "Create decoded small texture view");
        return view;
    }

private:
    ID3D11Device* device_;
    ComPtr<ID3D11DeviceContext> context_;
    ID3D11VertexShader* vertex_;
    ID3D11PixelShader* pixel_;
};

ComPtr<ID3D11ShaderResourceView> upload(ID3D11Device* device, const assets::Texture& texture,
                                      bool srgb, const SmallDecoder* decoder = nullptr)
{
    using F = assets::TextureFormat;
    if (texture.mips.empty()) {
        throw std::runtime_error("Map texture has no mip levels");
    }
    if (decoder && texture.format != F::rgba8 &&
        (texture.mips.front().width % 4 || texture.mips.front().height % 4)) {
        return decoder->decode(texture, srgb);
    }
    D3D11_TEXTURE2D_DESC desc{};
    const auto& first = texture.mips.front();
    desc.Width = first.width;
    desc.Height = first.height;
    desc.MipLevels = static_cast<UINT>(texture.mips.size());
    desc.ArraySize = 1;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    switch (texture.format) {
    case F::rgba8: desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : color_format; break;
    case F::bc1: desc.Format = srgb ? DXGI_FORMAT_BC1_UNORM_SRGB : DXGI_FORMAT_BC1_UNORM; break;
    case F::bc3: desc.Format = srgb ? DXGI_FORMAT_BC3_UNORM_SRGB : DXGI_FORMAT_BC3_UNORM; break;
    case F::bc7: desc.Format = srgb ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM; break;
    case F::bc5: desc.Format = DXGI_FORMAT_BC5_UNORM; break;
    case F::bc4: desc.Format = DXGI_FORMAT_BC4_UNORM; break;
    }
    std::vector<D3D11_SUBRESOURCE_DATA> data;
    for (const auto& mip : texture.mips) {
        const UINT pitch = texture.format == F::rgba8 ? mip.width * 4 :
            ((mip.width + 3) / 4) *
                ((texture.format == F::bc1 || texture.format == F::bc4) ? 8 : 16);
        data.push_back({mip.bytes.data(), pitch, 0});
    }
    ComPtr<ID3D11Texture2D> resource;
    const auto status = device->CreateTexture2D(&desc, data.data(), &resource);
    if (FAILED(status)) {
        throw std::runtime_error("Upload map texture " + std::to_string(desc.Width) + "x" +
            std::to_string(desc.Height) + ", " + std::to_string(desc.MipLevels) +
            " mips, DXGI format " + std::to_string(desc.Format) +
            " failed (" + std::to_string(status) + ")");
    }
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateShaderResourceView(resource.Get(), nullptr, &view),
            "Create map texture view");
    return view;
}

struct MaterialTexture {
    ComPtr<ID3D11ShaderResourceView> legacy;
    ComPtr<ID3D11ShaderResourceView> mipped;

    ID3D11ShaderResourceView* enhanced() const
    {
        return mipped ? mipped.Get() : legacy.Get();
    }
};

MaterialTexture upload_material(ID3D11Device* device, const assets::Texture& texture,
                                bool srgb, const SmallDecoder* decoder = nullptr)
{
    if (texture.format != assets::TextureFormat::rgba8 || texture.mips.size() != 1 ||
        texture.mips.front().width <= 1 || texture.mips.front().height <= 1) {
        return {upload(device, texture, srgb, decoder), {}};
    }

    static const auto linear = [] {
        std::array<float, 256> values{};
        for (unsigned i = 0; i < values.size(); ++i) {
            values[i] = srgb_to_linear(i / 255.0f);
        }
        return values;
    }();

    assets::Texture chain = texture;
    while (chain.mips.back().width > 1 || chain.mips.back().height > 1) {
        const auto& src = chain.mips.back();
        assets::TextureMip dst{std::max(1u, src.width / 2), std::max(1u, src.height / 2), {}};
        dst.bytes.resize(std::size_t{dst.width} * dst.height * 4);
        for (unsigned y = 0; y < dst.height; ++y) {
            const unsigned y0 = y * src.height / dst.height;
            const unsigned y1 = (y + 1) * src.height / dst.height;
            for (unsigned x = 0; x < dst.width; ++x) {
                const unsigned x0 = x * src.width / dst.width;
                const unsigned x1 = (x + 1) * src.width / dst.width;
                const float count = static_cast<float>((x1 - x0) * (y1 - y0));
                Float4 sum{};
                for (unsigned sy = y0; sy < y1; ++sy) {
                    for (unsigned sx = x0; sx < x1; ++sx) {
                        const auto offset = (std::size_t{sy} * src.width + sx) * 4;
                        for (unsigned c = 0; c < 4; ++c) {
                            const auto sample = src.bytes[offset + c];
                            sum[c] += srgb && c < 3 ? linear[sample] : sample / 255.0f;
                        }
                    }
                }
                const auto offset = (std::size_t{y} * dst.width + x) * 4;
                for (unsigned c = 0; c < 4; ++c) {
                    float value = sum[c] / count;
                    if (srgb && c < 3) {
                        value = value <= .0031308f ? value * 12.92f :
                            1.055f * std::pow(value, 1.0f / 2.4f) - .055f;
                    }
                    dst.bytes[offset + c] = static_cast<std::uint8_t>(std::lround(value * 255));
                }
            }
        }
        chain.mips.push_back(std::move(dst));
    }

    // Both views share the same immutable resource. Legacy sampling sees only mip zero.
    MaterialTexture result;
    result.mipped = upload(device, chain, srgb);
    ComPtr<ID3D11Resource> resource;
    result.mipped->GetResource(&resource);
    D3D11_SHADER_RESOURCE_VIEW_DESC desc{};
    result.mipped->GetDesc(&desc);
    desc.Texture2D.MipLevels = 1;
    require(device->CreateShaderResourceView(resource.Get(), &desc, &result.legacy),
            "Create legacy map texture view");
    return result;
}

D3D11_TEXTURE_ADDRESS_MODE wrap(unsigned mode)
{
    if (mode == 33071) {
        return D3D11_TEXTURE_ADDRESS_CLAMP;
    }
    return mode == 33648 ? D3D11_TEXTURE_ADDRESS_MIRROR : D3D11_TEXTURE_ADDRESS_WRAP;
}

using FilterKey = std::tuple<unsigned, unsigned, unsigned, unsigned>;
using Samplers = std::map<FilterKey, ComPtr<ID3D11SamplerState>>;

ID3D11SamplerState* sampler(ID3D11Device* device, Samplers& cache,
                            const assets::TextureSlot& slot)
{
    const FilterKey key{slot.wrap_s, slot.wrap_t, slot.min_filter, slot.mag_filter};
    auto& state = cache[key];
    if (!state) {
        D3D11_SAMPLER_DESC desc{};
        const bool min = slot.min_filter != 9728 && slot.min_filter != 9984 &&
                         slot.min_filter != 9986;
        const bool mag = slot.mag_filter != 9728;
        const bool mip = slot.min_filter == 0 || slot.min_filter >= 9986;
        desc.Filter = D3D11_ENCODE_BASIC_FILTER(static_cast<unsigned>(min),
            static_cast<unsigned>(mag), static_cast<unsigned>(mip),
            D3D11_FILTER_REDUCTION_TYPE_STANDARD);
        desc.AddressU = wrap(slot.wrap_s);
        desc.AddressV = wrap(slot.wrap_t);
        desc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        desc.MaxLOD = slot.min_filter == 9728 || slot.min_filter == 9729 ? 0 : D3D11_FLOAT32_MAX;
        require(device->CreateSamplerState(&desc, &state), "CreateSamplerState");
    }
    return state.Get();
}

struct Slot {
    Float4 scale_offset{};
    Float4 rotation_uv{};
};

struct MaterialConstants {
    Float4 base_color{};
    Float4 emissive{};
    Float4 surface{};
    Float4 lightmap{};
    std::array<unsigned, 4> flags{};
    std::array<Slot, 5> slots{};
    std::array<Float4, 4> scroll{};
    Float4 emission_params{1};
};

struct MaterialDraw {
    ComPtr<ID3D11Buffer> constants;
    std::array<ID3D11ShaderResourceView*, 9> views{};
    std::array<ID3D11ShaderResourceView*, 9> valorant_views{};
    std::array<ID3D11SamplerState*, 5> samplers{};
    std::array<ID3D11SamplerState*, 5> valorant_samplers{};
    unsigned blend{};
    unsigned bias{};
    bool overlay{};
    bool two_sided{};
    bool mask{};
    bool no_shadow{};
};

struct LocalConstants {
    Float4 position_radius;
    Float4 color;
    Float4 direction_outer;
    Float4 inner;
};

struct ShadowConstants {
    XMFLOAT4X4 shadow_matrix;
    Float4 shadow_params;
    Float4 sun_direction;
    std::array<XMFLOAT4X4, 3> cascade_matrices{};
    Float4 cascade_splits{};
    Float4 cascade_blends{};
};

struct FrameConstants {
    XMFLOAT4X4 view_projection;
    Float4 eye;
    Float4 sun_direction;
    Float4 sun_color;
    Float4 sky_light;
    Float4 fog;
    Float4 fog_params;
    Float4 camera_right;
    Float4 camera_up;
    Float4 camera_forward;
    std::array<LocalConstants, 14> locals{};
    Float4 lighting_params{};
    Float4 sky_params{};
    Float4 sky_tint{1, 1, 1, 0};
    SsaoParams ssao{};
    agents::GroundShadowParams ground_shadows{};
    // Hemisphere ground color (rgb) and tone mapping exposure (w).
    Float4 sky_ground{0, 0, 0, 1};
    // Irradiance SH9 of the approved arena sky environment map (zero on other maps).
    std::array<Float4, 9> sky_sh{};
    // Approved arena contact occlusion: footprints (cx, cz, halfX, halfZ), their axes (ux, uz),
    // arena bounds (x0, x1, z0, z1) and info (footprint count, enabled).
    std::array<Float4, 24> arena_boxes{};
    std::array<Float4, 24> arena_axes{};
    Float4 arena_bounds{};
    Float4 arena_info{};
};

Float4 extend(const Float3& rgb, float w = 0)
{
    return {rgb[0], rgb[1], rgb[2], w};
}

Float4 scaled(const Float3& rgb, float factor)
{
    return {rgb[0] * factor, rgb[1] * factor, rgb[2] * factor, 0};
}

Float3 scaled3(const Float3& rgb, float factor)
{
    return {rgb[0] * factor, rgb[1] * factor, rgb[2] * factor};
}

// The approved arena style keeps scene.environment, a PMREM of a 128x64 sky built from the
// map's own sky and sun (BiMsX6Xn.js sL/aL): sky tinted 55% to white at the horizon, black
// below, a sun glow. Standard materials get albedo * (blurred env) from it. Project that sky
// on SH9 and convolve with the cosine lobe, so the shader returns irradiance E(n).
std::array<Float4, 9> arena_environment_sh(const Float3& sky, const Float3& sun,
                                           const Float3& sun_dir)
{
    constexpr int width = 128;
    constexpr int height = 64;
    constexpr float pi = std::numbers::pi_v<float>;
    Float3 horizon{};
    for (int i = 0; i < 3; ++i) horizon[i] = sky[i] + (1 - sky[i]) * .55f;
    std::array<Float3, 9> sum{};
    for (int row = 0; row < height; ++row) {
        const float theta = (row + .5f) / height * pi;
        const float u = std::cos(theta);
        Float3 base{};
        for (int i = 0; i < 3; ++i) {
            base[i] = u >= 0 ? horizon[i] + (sky[i] - horizon[i]) * std::pow(u, .45f)
                             : horizon[i] * (1 - std::min(1.0f, -u * 1.6f));
        }
        const float solid = (pi / height) * (2 * pi / width) * std::sin(theta);
        for (int col = 0; col < width; ++col) {
            const float phi = (col + .5f) / width * pi * 2 - pi;
            const float x = std::sin(theta) * std::sin(phi);
            const float y = u;
            const float z = std::sin(theta) * std::cos(phi);
            const float g = x * sun_dir[0] + y * sun_dir[1] + z * sun_dir[2];
            const float angle = std::acos(std::clamp(g, -1.0f, 1.0f));
            float glow = 0;
            if (angle < .55f) {
                const float a = 1 - angle / .55f;
                glow = 1.4f * a * a;
                if (angle < .12f) {
                    const float b = 1 - angle / .12f;
                    glow += 8 * b * b;
                }
            }
            const std::array<float, 9> basis{
                .282095f, .488603f * y, .488603f * z, .488603f * x, 1.092548f * x * y,
                1.092548f * y * z, .315392f * (3 * z * z - 1), 1.092548f * x * z,
                .546274f * (x * x - y * y)};
            for (int k = 0; k < 9; ++k) {
                for (int i = 0; i < 3; ++i) {
                    sum[k][i] += (base[i] + sun[i] * glow) * basis[k] * solid;
                }
            }
        }
    }
    constexpr std::array<float, 9> band{pi, 2 * pi / 3, 2 * pi / 3, 2 * pi / 3, pi / 4,
                                        pi / 4, pi / 4, pi / 4, pi / 4};
    std::array<Float4, 9> result{};
    // Tuned by eye against the web (played 9 Dec): full strength read too bright.
    constexpr float strength = .6f;
    for (int k = 0; k < 9; ++k) result[k] = extend(scaled3(sum[k], band[k] * strength));
    return result;
}

XMMATRIX camera_view_matrix(const MapCamera& camera)
{
    const auto direction = map_forward(camera.yaw, camera.pitch);
    const auto forward = XMVectorSet(direction[0], direction[1], direction[2], 0);
    const auto eye = XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1);
    const auto up = XMVectorSet(0, 1, 0, 0);
    auto view = XMMatrixLookToRH(eye, forward, up);
    if (camera.roll != 0) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    return view;
}

template<std::size_t N>
unsigned collect_local_lights(const Lighting& lights, const Float3& eye,
                              std::array<const Light*, N>& out,
                              unsigned limit = N, bool spots = true)
{
    using Scored = std::pair<float, const Light*>;
    std::array<Scored, N> ranked{};
    const auto end = ranked.begin() + static_cast<std::ptrdiff_t>(
        std::min<std::size_t>(limit, N));
    for (const auto& light : lights.locals) {
        if (light.spot && !spots) {
            continue;
        }
        const float x = light.position[0] - eye[0];
        const float y = light.position[1] - eye[1];
        const float z = light.position[2] - eye[2];
        const float d2 = x * x + y * y + z * z;
        if (d2 <= light.radius * light.radius) {
            const float score = light.intensity / std::max(1.0f, d2);
            const auto pos = std::ranges::find_if(ranked.begin(), end,
                [&](const auto& c) { return score > c.first; });
            if (pos != end) {
                std::move_backward(pos, end - 1, end);
                *pos = {score, &light};
            }
        }
    }
    unsigned count = 0;
    for (const auto& [score, light] : ranked) {
        if (light) {
            out[count++] = light;
        }
    }
    return count;
}

// openVaim app/site/next/js/BiMsX6Xn.js:4164 (f74986c), dL local light slots.
// 1.5.0 aim-map-lamps-v1 "2 nearest" keeps 2 point lights and no spots
// (app/site/local/potato.mjs:8,12).
void select_local_lights(FrameConstants& frame, const Lighting& lights, const Float3& eye,
                         unsigned point_limit = 10, unsigned spot_limit = 4)
{
    using Scored = std::pair<float, const Light*>;
    std::array<Scored, 10> points{};
    std::array<Scored, 4> spots{};
    const auto insert = [](auto& slots, unsigned limit, float score, const Light& light) {
        const auto end = slots.begin() + static_cast<std::ptrdiff_t>(
            std::min<std::size_t>(limit, slots.size()));
        const auto position = std::ranges::find_if(slots.begin(), end, [&](const auto& current) {
            return score > current.first;
        });
        if (position != end) {
            std::move_backward(position, end - 1, end);
            *position = {score, &light};
        }
    };
    for (const auto& light : lights.locals) {
        const float x = light.position[0] - eye[0];
        const float y = light.position[1] - eye[1];
        const float z = light.position[2] - eye[2];
        const float d2 = x * x + y * y + z * z;
        if (d2 <= light.radius * light.radius) {
            const float score = light.intensity / std::max(1.0f, d2);
            if (light.spot) {
                insert(spots, spot_limit, score, light);
            } else {
                insert(points, point_limit, score, light);
            }
        }
    }
    unsigned count = 0;
    const auto append = [&](const auto& slots) {
        for (const auto& [score, light] : slots) {
            if (light) {
                frame.locals[count++] = {
                    extend(light->position, 1 / (light->radius * light->radius)),
                    scaled(light->color, std::min(12.0f, light->intensity * .03f)),
                    extend(light->direction, light->outer), {light->inner, 0, 0, 0},
                };
            }
        }
    };
    append(points);
    append(spots);
    frame.eye[3] = static_cast<float>(count);
}

struct MapTarget {
    unsigned width{};
    unsigned height{};
    unsigned samples{};
    ComPtr<ID3D11Texture2D> depth;
    ComPtr<ID3D11DepthStencilView> dsv;
    ComPtr<ID3D11DepthStencilView> read_only_dsv;
    ComPtr<ID3D11ShaderResourceView> depth_view;
    ComPtr<ID3D11Texture2D> color;
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11Texture2D> resolved;
    ComPtr<ID3D11ShaderResourceView> color_view;

    void reset(ID3D11Device* device, UINT w, UINT h, unsigned aa, bool intermediate,
               bool sampled_depth)
    {
        if (w == width && h == height && aa == samples && intermediate == bool(rtv) &&
            sampled_depth == bool(depth_view)) {
            return;
        }
        *this = {};
        width = w;
        height = h;
        samples = aa;
        UINT quality{};
        require(device->CheckMultisampleQualityLevels(depth_format, aa, &quality),
                "Check MSAA support");
        if (!quality) {
            throw std::runtime_error("Unsupported map MSAA sample count");
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = w;
        desc.Height = h;
        desc.MipLevels = desc.ArraySize = 1;
        desc.SampleDesc.Count = aa;
        desc.Format = sampled_depth ? DXGI_FORMAT_R32_TYPELESS : depth_format;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | (sampled_depth ? D3D11_BIND_SHADER_RESOURCE : 0);
        require(device->CreateTexture2D(&desc, nullptr, &depth), "Create map depth texture");
        D3D11_DEPTH_STENCIL_VIEW_DESC depth_desc{};
        depth_desc.Format = depth_format;
        depth_desc.ViewDimension = aa > 1 ? D3D11_DSV_DIMENSION_TEXTURE2DMS :
                                          D3D11_DSV_DIMENSION_TEXTURE2D;
        require(device->CreateDepthStencilView(depth.Get(), &depth_desc, &dsv), "Create map DSV");
        if (sampled_depth) {
            depth_desc.Flags = D3D11_DSV_READ_ONLY_DEPTH;
            require(device->CreateDepthStencilView(depth.Get(), &depth_desc, &read_only_dsv),
                    "Create read-only map DSV");
            D3D11_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = DXGI_FORMAT_R32_FLOAT;
            view.ViewDimension = aa > 1 ? D3D11_SRV_DIMENSION_TEXTURE2DMS :
                                          D3D11_SRV_DIMENSION_TEXTURE2D;
            if (aa == 1) {
                view.Texture2D.MipLevels = 1;
            }
            require(device->CreateShaderResourceView(depth.Get(), &view, &depth_view),
                    "Create map depth SRV");
        }
        if (intermediate) {
            desc.Format = color_format;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            if (aa == 1) {
                desc.BindFlags |= D3D11_BIND_SHADER_RESOURCE;
            }
            require(device->CreateTexture2D(&desc, nullptr, &color), "Create map color texture");
            require(device->CreateRenderTargetView(color.Get(), nullptr, &rtv), "Create map RTV");
            if (aa > 1) {
                desc.SampleDesc.Count = 1;
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
                require(device->CreateTexture2D(&desc, nullptr, &resolved), "Create MSAA resolve");
            }
            require(device->CreateShaderResourceView(resolved ? resolved.Get() : color.Get(),
                                                    nullptr, &color_view), "Create map SRV");
        }
    }
};

struct VfxConstants {
    Float4 position_age;
    Float4 size_card;
    Float4 tint;
    Float4 motion;
    std::array<Float4, 2> layers;
    Float4 projection;
};

void viewport(ID3D11DeviceContext* context, UINT w, UINT h)
{
    const D3D11_VIEWPORT view{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
    context->RSSetViewports(1, &view);
}

}

struct StaticMap::Impl {
    Impl(ID3D11Device* dev, const std::filesystem::path& path, const MapSky& sky);
    MaterialDraw material(const assets::Material& source, const Atlas* atlas,
                          const std::array<ID3D11ShaderResourceView*, 2>& baked, bool terrain,
                          bool authored_visual = false);
    void create_pipeline();
    void create_shadow();
    void create_cascades();
    void create_vfx(const assets::Pack&);
    void draw_vfx(ID3D11DeviceContext*, ID3D11RenderTargetView*, const Float4& projection,
                  float density);
    void render_shadow(ID3D11DeviceContext* context, const XMFLOAT4X4& matrix,
                       ID3D11DepthStencilView* target, unsigned size, float seconds,
                       const BoundingBox* casters = nullptr);
    void fullscreen(ID3D11DeviceContext* context, ID3D11PixelShader* ps,
                    ID3D11ShaderResourceView* image) const;

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11VertexShader> screen_vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11PixelShader> cutout_ps;
    ComPtr<ID3D11PixelShader> copy_ps;
    ComPtr<ID3D11PixelShader> sky_ps;
    ComPtr<ID3D11PixelShader> decode_ps;
    ComPtr<ID3D11PixelShader> shadow_ps;
    ComPtr<ID3D11Texture2D> shadow_depth;
    ComPtr<ID3D11DepthStencilView> shadow_dsv;
    ComPtr<ID3D11ShaderResourceView> shadow_view;
    ComPtr<ID3D11SamplerState> shadow_sampler;
    ComPtr<ID3D11RasterizerState> shadow_cull;
    ComPtr<ID3D11Buffer> shadow_frame;
    ComPtr<ID3D11Buffer> shadow_constants;
    XMFLOAT4X4 shadow_matrix{};
    bool shadow_ready{};
    bool animated_cutouts{};
    bool visual_enabled{true};
    const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    BoundingBox map_bounds;
    std::array<ComPtr<ID3D11DepthStencilView>, 3> cascade_dsv;
    ComPtr<ID3D11ShaderResourceView> cascade_view;
    std::optional<ShadowCascade> far_cascade;
    // The near cascades as last drawn. A frame with the same fit reuses the depth as is.
    std::array<std::optional<ShadowCascade>, 3> drawn_cascades;
    void reset_cascades()
    {
        far_cascade.reset();
        drawn_cascades.fill(std::nullopt);
    }
    Float3 far_eye{};
    std::optional<Float3> cascade_sun;
    std::vector<BoundingBox> cascade_batch_bounds;
    ComPtr<ID3D11PixelShader> ao_ps;
    SsaoTargets ao;
    std::vector<unsigned> visible_opaque;
    // Per batch hysteresis for tiny-object culling (web tiny-cull-v1).
    std::vector<uint8_t> tiny_hidden;
    unsigned pvs_names{};
    unsigned pvs_missing{};
    ComPtr<ID3D11InputLayout> layout;
    std::array<std::array<ComPtr<ID3D11RasterizerState>, 2>, depth_state_count> raster;
    std::array<ComPtr<ID3D11BlendState>, 3> blend;
    std::array<ComPtr<ID3D11DepthStencilState>, 3> depth;
    ComPtr<ID3D11Buffer> vb;
    ComPtr<ID3D11Buffer> ib;
    ComPtr<ID3D11Buffer> frame;
    std::vector<MaterialTexture> textures;
    std::vector<assets::TextureFormat> texture_formats;
    std::vector<std::array<ComPtr<ID3D11ShaderResourceView>, 2>> baked_textures;
    std::array<MaterialTexture, 2> layers;
    ComPtr<ID3D11ShaderResourceView> sky_texture;
    MapSky sky;
    Samplers samplers;
    // Approved arena AG_* textures: mipmapped with anisotropy 16, whatever the video setting.
    std::map<std::pair<UINT, UINT>, ComPtr<ID3D11SamplerState>> arena_samplers;
    unsigned anisotropy{};
    bool valorant_lighting{};
    ID3D11SamplerState* linear_clamp{};
    ID3D11SamplerState* linear_wrap{};
    ComPtr<ID3D11SamplerState> lightmap_sampler;
    ID3D11SamplerState* valorant_wrap{};
    std::map<std::pair<D3D11_TEXTURE_ADDRESS_MODE, D3D11_TEXTURE_ADDRESS_MODE>,
             ComPtr<ID3D11SamplerState>> valorant_samplers;
    std::vector<Batch> batches;
    std::vector<unsigned> draw_materials;
    std::vector<unsigned> visual_materials;
    std::vector<MaterialDraw> materials;
    [[nodiscard]] unsigned material_index(unsigned batch) const
    {
        return visual_enabled ? visual_materials[batch] : draw_materials[batch];
    }
    std::vector<std::pair<float, unsigned>> transparent;
    std::unique_ptr<Pvs> pvs;
    Lighting lighting;
    // Approved arena look (training-arena-style.mjs) for the two Aim Rush maps and Fast Reflex.
    bool arena{};
    Float3 arena_ground{};
    std::array<Float4, 9> arena_sh{};
    const ArenaOcclusion* arena_occlusion{};
    MapTarget target;
    std::unique_ptr<MapVfxSystem> vfx;
    ComPtr<ID3D11VertexShader> vfx_vs;
    ComPtr<ID3D11PixelShader> vfx_ps;
    ComPtr<ID3D11InputLayout> vfx_layout;
    ComPtr<ID3D11Buffer> vfx_vb;
    ComPtr<ID3D11Buffer> vfx_ib;
    ComPtr<ID3D11Buffer> vfx_constants;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>> vfx_textures;
    std::vector<std::array<ID3D11ShaderResourceView*, 2>> vfx_views;
};

StaticMap::Impl::Impl(ID3D11Device* dev, const std::filesystem::path& path,
                      const MapSky& map_sky) : device(dev), sky(map_sky)
{
    const auto id = path.stem().string();
    const auto pack = assets::read_pack(path);
    const auto lightmap = map_json(pack, id + ".lightmaps.json");
    const auto pvs_data = map_json(pack, id + ".pvs.json");
    const auto geometry = build_geometry(pack.scene, lightmap, pvs_data);
    if (geometry.indices.empty()) {
        throw std::runtime_error("Map has no triangle geometry");
    }
    pvs = std::make_unique<Pvs>(pvs_data);
    lighting = read_lighting(map_json(pack, id + ".lights.json"));
    arena = id == "aimrush1" || id == "aimrush2" || id == "fastreflex";
    for (const auto& entry : arena_occlusions()) {
        if (id == entry.id) arena_occlusion = &entry;
    }
    if (arena) {
        arena_sh = arena_environment_sh(lighting.sky.color, lighting.sun.color,
                                        lighting.sun.direction);
        // The web hides the map lights and adds one rig: HemisphereLight #e6edf2 / #777568
        // at 1.8 and four #fff0cf .55 suns around (-16, 26, -10) (one 2.2 sun here).
        const auto linear = [](unsigned r, unsigned g, unsigned b) {
            return Float3{srgb_to_linear(r / 255.0f), srgb_to_linear(g / 255.0f),
                          srgb_to_linear(b / 255.0f)};
        };
        const float length = std::sqrt(16.0f * 16 + 26 * 26 + 10 * 10);
        lighting.sun.direction = {-16 / length, 26 / length, -10 / length};
        lighting.sun.color = linear(255, 240, 207);
        lighting.sun.intensity = 2.2f;
        lighting.sky.color = linear(230, 237, 242);
        lighting.sky.intensity = 1.8f;
        lighting.locals.clear();
        arena_ground = scaled3(linear(119, 117, 104), 1.8f);
    }
    create_pipeline();
    vfx = std::make_unique<MapVfxSystem>(pack, id);
    if (!vfx->emitters.empty()) {
        create_vfx(pack);
    }
    frame = make_buffer(dev, D3D11_BIND_CONSTANT_BUFFER, sizeof(FrameConstants));
    vb = make_buffer(dev, D3D11_BIND_VERTEX_BUFFER,
                     geometry.vertices.size() * sizeof(Geometry::Vertex), geometry.vertices.data());
    ib = make_buffer(dev, D3D11_BIND_INDEX_BUFFER, geometry.indices.size() * sizeof(unsigned),
                     geometry.indices.data());
    batches = geometry.batches;
    pvs_names = geometry.pvs_total;
    pvs_missing = geometry.pvs_unmatched;
    transparent.reserve(batches.size());
    create_shadow();
    const SmallDecoder decoder(dev, screen_vs.Get(), decode_ps.Get());
    for (const auto& texture : pack.scene.textures) {
        textures.push_back(upload_material(dev, texture, texture.srgb, &decoder));
        texture_formats.push_back(texture.format);
    }
    const auto atlases = read_atlases(pack, lightmap);
    for (const auto& atlas : atlases) {
        baked_textures.push_back({upload(dev, *atlas.irradiance, true),
                                  upload(dev, *atlas.sh, false)});
    }
    const auto grass = find_image(pack, id + ".layer-grass.png");
    const auto grass_normal = find_image(pack, id + ".layer-cnormal.png");
    if (grass && grass_normal) {
        layers = {upload_material(dev, *grass, true), upload_material(dev, *grass_normal, false)};
    }
    if (!sky.path.empty()) {
        std::optional<assets::Texture> texture;
        try {
            texture = assets::decode_image(assets::read_asset_bytes(sky.path),
                sky.path.filename().string(), assets::ImageUsage::color);
        } catch (const std::exception&) {
            // port: app/site/local/sky-background.mjs:30-34 @91eb5be.
            log(LogLevel::warning, "Sky image could not load; using the original sky.");
        }
        if (texture) sky_texture = upload(dev, *texture, true);
    }
    std::map<std::pair<unsigned, int>, unsigned> lookup;
    std::map<std::pair<unsigned, int>, unsigned> visual_lookup;
    for (const auto& batch : batches) {
        const std::pair key{batch.material, batch.atlas};
        const auto [entry, is_new] = lookup.try_emplace(key,
                                                       static_cast<unsigned>(materials.size()));
        if (is_new) {
            const auto source = batch.material < pack.scene.materials.size() ?
                pack.scene.materials[batch.material] : assets::Material{};
            const Atlas* atlas = batch.atlas < 0 ? nullptr : &atlases.at(batch.atlas);
            std::array<ID3D11ShaderResourceView*, 2> baked{};
            if (atlas) {
                const auto& views = baked_textures.at(batch.atlas);
                baked = {views[0].Get(), views[1].Get()};
            }
            const auto salt = static_cast<unsigned>(batch.atlas + 1);
            auto variant = material(source, atlas, baked, bool(layers[0].legacy));
            variant.bias = depth_state(source.name, source.alpha_mode, salt);
            if (id != "rook") {
                variant.two_sided = true;
            }
            materials.push_back(std::move(variant));
            const auto extras = json::parse(source.extras, nullptr, false);
            if (extras.contains("aimvalVisual")) {
                auto visual = material(assets::visual_material(source, extras.at("aimvalVisual")),
                                       atlas, baked, bool(layers[0].legacy), true);
                visual.two_sided = materials[entry->second].two_sided;
                visual.bias = variant.bias;
                visual_lookup.emplace(key, static_cast<unsigned>(materials.size()));
                materials.push_back(std::move(visual));
            }
        }
        draw_materials.push_back(entry->second);
        const auto visual = visual_lookup.find(key);
        visual_materials.push_back(visual != visual_lookup.end() ? visual->second : entry->second);
    }
    // The baked PVS comes from 384 px ID renders where only opaque batches occlude. It misses
    // coplanar overlays and cutouts, non-opaque surfaces and small props that never fill a
    // pixel from the sample points (checked with --verify-pvs). These batches are always drawn.
    for (unsigned i = 0; i < batches.size(); ++i) {
        const auto& state = materials[draw_materials[i]];
        const auto& box = batches[i].box;
        const float radius = XMVectorGetX(XMVector3Length(XMLoadFloat3(&box.Extents)));
        if (state.blend || state.mask || state.overlay || radius < pvs_min_radius) {
            batches[i].pvs_bits.clear();
        }
    }
}

MaterialDraw StaticMap::Impl::material(const assets::Material& src, const Atlas* atlas,
                                       const std::array<ID3D11ShaderResourceView*, 2>& baked,
                                       bool terrain, bool authored_visual)
{
    MaterialDraw draw;
    MaterialConstants data;
    data.base_color = src.base_color;
    data.emissive = extend(src.emissive, src.alpha_cutoff);
    data.surface = {src.roughness, src.metallic, src.normal_scale, src.occlusion_strength};
    // Approved arena materials (training-arena-style.mjs): the crate color is set to
    // (1.35, 1.15, 1) and the training floor casts no shadow.
    if (arena && src.name.starts_with("AG_OrangeCrate")) {
        data.base_color = {1.35f, 1.15f, 1.0f, src.base_color[3]};
    }
    draw.no_shadow = arena && src.name.starts_with("AG_TrainingFloor");
    if (atlas) {
        data.lightmap = {atlas->k, atlas->range, atlas->l0, atlas->packed ? 1.0f : 0.0f};
        draw.views[5] = baked[0];
        draw.views[6] = baked[1];
        draw.valorant_views[5] = baked[0];
        draw.valorant_views[6] = baked[1];
    }
    const std::array slots{&src.base_color_texture, &src.normal_texture,
        &src.metallic_roughness_texture, &src.occlusion_texture, &src.emissive_texture};
    for (unsigned i = 0; i < slots.size(); ++i) {
        const auto& slot = *slots[i];
        if (slot.texture != assets::no_index) {
            const auto& texture = textures.at(slot.texture);
            draw.views[i] = texture.legacy.Get();
            draw.valorant_views[i] = texture.enhanced();
            data.flags[0] |= 1u << i;
        }
        data.slots[i] = {{slot.scale[0], slot.scale[1], slot.offset[0], slot.offset[1]},
                         {std::cos(slot.rotation), std::sin(slot.rotation),
                          static_cast<float>(slot.uv_set), 0}};
        draw.samplers[i] = sampler(device.Get(), samplers, slot);
        // training-arena-style.mjs sets map.anisotropy = 16 on AG_* materials; without it
        // the crate and wall lines shimmer when the view moves.
        if (arena && src.name.starts_with("AG_") && draw.views[i]) {
            draw.views[i] = draw.valorant_views[i];
            D3D11_SAMPLER_DESC desc{};
            draw.samplers[i]->GetDesc(&desc);
            auto& state = arena_samplers[{desc.AddressU, desc.AddressV}];
            if (!state) {
                desc.Filter = D3D11_FILTER_ANISOTROPIC;
                desc.MaxAnisotropy = 16;
                desc.MaxLOD = D3D11_FLOAT32_MAX;
                require(device->CreateSamplerState(&desc, &state), "Create arena sampler");
            }
            draw.samplers[i] = state.Get();
            draw.valorant_samplers[i] = state.Get();
        }
    }
    if (draw.views[1] && texture_formats.at(src.normal_texture.texture) ==
                             assets::TextureFormat::bc5) {
        data.flags[0] |= 32;
    }
    const auto extras = nlohmann::json::parse(src.extras, nullptr, false);
    if ((authored_visual && (draw.views[1] || draw.views[2])) ||
        (extras.is_object() && extras.value("aimvalPbr", false))) {
        data.flags[2] = 1;
    }
    data.emission_params[1] = authored_visual ? 1.f : 0.f;
    if (authored_visual && extras.is_object()) {
        data.emission_params[0] = extras.value("emissiveGain", 1.0f);
        constexpr auto& channels = assets::visual_channels;
        if (const auto panner = extras.find("panner"); panner != extras.end() && panner->is_array()) {
            for (const auto& pan : *panner) {
                if (!pan.is_object()) {
                    continue;
                }
                const auto channel = std::ranges::find(channels, pan.value("map", std::string{}));
                if (channel != channels.end()) {
                    data.scroll[channel - channels.begin()] =
                        {pan.value("u", 0.0f), pan.value("v", 0.0f), 0, 0};
                }
            }
        }
    }
    if (terrain && (src.name.find("GrassBlend") != std::string::npos ||
                    src.name.find("DirtGrass") != std::string::npos)) {
        data.flags[0] |= 64;
        draw.views[7] = layers[0].legacy.Get();
        draw.views[8] = layers[1].legacy.Get();
        draw.valorant_views[7] = layers[0].enhanced();
        draw.valorant_views[8] = layers[1].enhanced();
    }

    // openVaim app/site/next/js/BiMsX6Xn.js:4213,4221 (f74986c), aimTransmit, eU, nU.
    draw.mask = src.alpha_mode == assets::AlphaMode::mask;
    animated_cutouts |= draw.mask && (data.scroll[0][0] != 0 || data.scroll[0][1] != 0);
    draw.blend = src.name.ends_with("__aimT") ? 2 :
                 src.alpha_mode == assets::AlphaMode::blend ? 1 : 0;
    data.flags[1] = draw.blend;
    std::string name = src.name;
    std::ranges::transform(name, name.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    draw.bias = depth_state(src.name, src.alpha_mode);
    draw.overlay = draw.bias >= 2 * depth_sub_count;
    draw.two_sided = src.double_sided || draw.mask || draw.blend != 0;
    for (const auto part : {"plant", "tree", "leaf", "leav", "folia", "cloth", "palette"}) {
        draw.two_sided |= name.find(part) != std::string::npos;
    }
    draw.constants = make_buffer(device.Get(), D3D11_BIND_CONSTANT_BUFFER, sizeof(data), &data);
    return draw;
}

void StaticMap::Impl::create_pipeline()
{
    const auto create_vs = [&](const char* entry, auto& out) {
        auto bytecode = compile(entry, "vs_5_0");
        require(device->CreateVertexShader(bytecode->GetBufferPointer(), bytecode->GetBufferSize(),
                                          nullptr, &out), "CreateVertexShader");
        return bytecode;
    };
    const auto create_ps = [&](const char* entry, auto& out) {
        auto bytecode = compile(entry, "ps_5_0");
        require(device->CreatePixelShader(bytecode->GetBufferPointer(), bytecode->GetBufferSize(),
                                         nullptr, &out), "CreatePixelShader");
    };
    const auto code = create_vs("map_vs", vs);
    create_vs("screen_vs", screen_vs);
    create_ps("map_ps", ps);
    create_ps("cutout_ps", cutout_ps);
    create_ps("copy_ps", copy_ps);
    create_ps("sky_ps", sky_ps);
    create_ps("decode_ps", decode_ps);
    create_ps("shadow_ps", shadow_ps);
    create_ps("ssao_ps", ao_ps);
    using V = assets::Vertex;
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(V, position)},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(V, normal)},
        {"TANGENT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(V, tangent)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(V, uv0)},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(V, uv1)},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(V, color)},
        {"TEXCOORD", 2, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Geometry::Vertex, light_uv)},
    };
    require(device->CreateInputLayout(elements, ARRAYSIZE(elements), code->GetBufferPointer(),
                                      code->GetBufferSize(), &layout), "CreateInputLayout");
    for (unsigned i = 0; i < raster.size(); ++i) {
        for (unsigned side = 0; side < 2; ++side) {
            D3D11_RASTERIZER_DESC desc{};
            desc.FillMode = D3D11_FILL_SOLID;
            desc.CullMode = side ? D3D11_CULL_NONE : D3D11_CULL_BACK;
            desc.FrontCounterClockwise = true;
            desc.DepthClipEnable = true;
            desc.MultisampleEnable = true;
            // See map_depth_layer.hpp: the state index is layer * depth_sub_count + sub step.
            const int layer = static_cast<int>(i / depth_sub_count);
            const int step = static_cast<int>(i % depth_sub_count);
            desc.DepthBias = -(layer * depth_bias_per_layer + step * depth_bias_per_sub);
            desc.SlopeScaledDepthBias = -depth_slope_per_layer * static_cast<float>(layer);
            require(device->CreateRasterizerState(&desc, &raster[i][side]),
                    "CreateRasterizerState");
        }
    }
    for (unsigned i = 0; i < blend.size(); ++i) {
        D3D11_BLEND_DESC desc{};
        auto& rt = desc.RenderTarget[0];
        rt.BlendEnable = i != 0;
        rt.SrcBlend = i == 2 ? D3D11_BLEND_DEST_COLOR : D3D11_BLEND_SRC_ALPHA;
        rt.DestBlend = i == 2 ? D3D11_BLEND_ZERO : D3D11_BLEND_INV_SRC_ALPHA;
        rt.BlendOp = rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        rt.SrcBlendAlpha = D3D11_BLEND_ONE;
        rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
        rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        require(device->CreateBlendState(&desc, &blend[i]), "CreateBlendState");

        D3D11_DEPTH_STENCIL_DESC ds{};
        ds.DepthEnable = i != 2;
        ds.DepthWriteMask = i == 0 ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
        ds.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
        require(device->CreateDepthStencilState(&ds, &depth[i]), "CreateDepthStencilState");
    }
    assets::TextureSlot slot;
    slot.wrap_s = slot.wrap_t = 33071;
    linear_clamp = sampler(device.Get(), samplers, slot);
    lightmap_sampler = linear_clamp;
    slot.wrap_s = 10497;
    linear_wrap = sampler(device.Get(), samplers, slot);
}

// openVaim app/site/next/js/BiMsX6Xn.js:4164,4221 (f74986c), o0, is, rs and UL: one 4096
// orthographic shadow map fitted to the map bounds, drawn once, bias -5e-4, normal bias .05.
constexpr unsigned shadow_size = 4096;
constexpr float shadow_margin = 8;
constexpr float shadow_bias = -5e-4f;
constexpr float shadow_normal_bias = .05f;

void StaticMap::Impl::create_shadow()
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = shadow_size;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R32_TYPELESS;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    require(device->CreateTexture2D(&desc, nullptr, &shadow_depth), "Create shadow map");
    D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
    dsv.Format = DXGI_FORMAT_D32_FLOAT;
    dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    require(device->CreateDepthStencilView(shadow_depth.Get(), &dsv, &shadow_dsv),
            "Create shadow map DSV");
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srv.Texture2D.MipLevels = 1;
    require(device->CreateShaderResourceView(shadow_depth.Get(), &srv, &shadow_view),
            "Create shadow map SRV");
    D3D11_SAMPLER_DESC sampler_desc{};
    sampler_desc.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler_desc.AddressU = sampler_desc.AddressV = sampler_desc.AddressW =
        D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler_desc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateSamplerState(&sampler_desc, &shadow_sampler), "Create shadow sampler");
    D3D11_RASTERIZER_DESC raster_desc{};
    raster_desc.FillMode = D3D11_FILL_SOLID;
    raster_desc.CullMode = D3D11_CULL_FRONT;
    raster_desc.FrontCounterClockwise = true;
    raster_desc.DepthClipEnable = true;
    require(device->CreateRasterizerState(&raster_desc, &shadow_cull), "Create shadow raster");
    shadow_frame = make_buffer(device.Get(), D3D11_BIND_CONSTANT_BUFFER, sizeof(FrameConstants));
    shadow_constants = make_buffer(device.Get(), D3D11_BIND_CONSTANT_BUFFER, sizeof(ShadowConstants));

    BoundingBox bounds = batches.front().box;
    for (const auto& batch : batches) {
        BoundingBox::CreateMerged(bounds, bounds, batch.box);
    }
    map_bounds = bounds;
    std::array<XMFLOAT3, 8> corners;
    bounds.GetCorners(corners.data());
    const auto e = XMVector3Normalize(XMVectorSet(lighting.sun.direction[0],
        lighting.sun.direction[1], lighting.sun.direction[2], 0));
    const auto up = std::abs(XMVectorGetY(e)) > .95f ? XMVectorSet(0, 0, 1, 0)
                                                     : XMVectorSet(0, 1, 0, 0);
    const auto x_axis = XMVector3Normalize(XMVector3Cross(up, e));
    const auto y_axis = XMVector3Normalize(XMVector3Cross(e, x_axis));
    std::array low{1e30f, 1e30f, 1e30f};
    std::array high{-1e30f, -1e30f, -1e30f};
    for (const auto& corner : corners) {
        const auto point = XMLoadFloat3(&corner);
        const std::array values{XMVectorGetX(XMVector3Dot(point, x_axis)),
                                XMVectorGetX(XMVector3Dot(point, y_axis)),
                                XMVectorGetX(XMVector3Dot(point, e))};
        for (unsigned axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], values[axis]);
            high[axis] = std::max(high[axis], values[axis]);
        }
    }
    const float half_x = (high[0] - low[0]) / 2 + shadow_margin;
    const float half_y = (high[1] - low[1]) / 2 + shadow_margin;
    const float half_z = (high[2] - low[2]) / 2 + shadow_margin;
    const auto center = x_axis * ((low[0] + high[0]) / 2) + y_axis * ((low[1] + high[1]) / 2) +
                        e * ((low[2] + high[2]) / 2);
    const auto position = center + e * (half_z + shadow_margin);
    const auto view = XMMatrixLookAtRH(position, center, up);
    const auto projection = XMMatrixOrthographicOffCenterRH(-half_x, half_x, -half_y, half_y,
                                                            shadow_margin,
                                                            2 * half_z + shadow_margin);
    XMStoreFloat4x4(&shadow_matrix, view * projection);
}

void StaticMap::Impl::create_cascades()
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = cascade_size;
    desc.ArraySize = static_cast<UINT>(cascade_dsv.size());
    desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R32_TYPELESS;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> texture;
    require(device->CreateTexture2D(&desc, nullptr, &texture), "Create shadow cascades");
    for (UINT i = 0; i < desc.ArraySize; ++i) {
        D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
        dsv.Format = DXGI_FORMAT_D32_FLOAT;
        dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
        dsv.Texture2DArray.FirstArraySlice = i;
        dsv.Texture2DArray.ArraySize = 1;
        require(device->CreateDepthStencilView(texture.Get(), &dsv, &cascade_dsv[i]),
                "Create shadow cascade DSV");
    }
    D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
    srv.Format = DXGI_FORMAT_R32_FLOAT;
    srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
    srv.Texture2DArray.MipLevels = 1;
    srv.Texture2DArray.ArraySize = desc.ArraySize;
    require(device->CreateShaderResourceView(texture.Get(), &srv, &cascade_view),
            "Create shadow cascade SRV");
}


void StaticMap::Impl::render_shadow(ID3D11DeviceContext* context, const XMFLOAT4X4& matrix,
                                    ID3D11DepthStencilView* target, unsigned size, float seconds,
                                    const BoundingBox* casters)
{
    FrameConstants constants{};
    constants.view_projection = matrix;
    constants.lighting_params[1] = seconds;
    context->UpdateSubresource(shadow_frame.Get(), 0, nullptr, &constants, 0, 0);
    ID3D11Buffer* frame_buffer = shadow_frame.Get();
    context->VSSetConstantBuffers(0, 1, &frame_buffer);
    context->PSSetConstantBuffers(0, 1, &frame_buffer);
    context->OMSetRenderTargets(0, nullptr, target);
    context->ClearDepthStencilView(target, D3D11_CLEAR_DEPTH, 1, 0);
    viewport(context, size, size);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetInputLayout(layout.Get());
    ID3D11Buffer* vertices = vb.Get();
    constexpr UINT stride = sizeof(Geometry::Vertex);
    constexpr UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
    context->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->VSSetShader(vs.Get(), nullptr, 0);
    context->OMSetBlendState(blend[0].Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(depth[0].Get(), 0);
    unsigned previous_mask = UINT_MAX;
    ID3D11PixelShader* active_shader = nullptr;
    ID3D11RasterizerState* active_raster = nullptr;
    context->PSSetShader(nullptr, nullptr, 0);
    for (unsigned i = 0; i < batches.size(); ++i) {
        if (casters && !casters->Intersects(cascade_batch_bounds[i])) {
            continue;
        }
        const auto material = material_index(i);
        const auto& state = materials[material];
        if (state.no_shadow) {
            continue;
        }
        if (state.mask && material != previous_mask) {
            previous_mask = material;
            ID3D11Buffer* value = state.constants.Get();
            context->PSSetConstantBuffers(1, 1, &value);
            context->PSSetShaderResources(0, 1, state.views.data());
            context->PSSetSamplers(0, 1, state.samplers.data());
        }
        // Three.js renders the opposite face of single sided materials into shadow maps.
        auto* rasterizer = state.two_sided ? raster[0][1].Get() : shadow_cull.Get();
        if (active_raster != rasterizer) {
            context->RSSetState(rasterizer);
            active_raster = rasterizer;
        }
        auto* shader = state.mask ? shadow_ps.Get() : nullptr;
        if (active_shader != shader) {
            context->PSSetShader(shader, nullptr, 0);
            active_shader = shader;
        }
        context->DrawIndexed(batches[i].count, batches[i].start, 0);
    }
    context->OMSetRenderTargets(0, nullptr, nullptr);
}

void StaticMap::Impl::create_vfx(const assets::Pack& pack)
{
    const auto vs_code = compile("map_vfx_vs", "vs_5_0");
    const auto ps_code = compile("map_vfx_ps", "ps_5_0");
    require(device->CreateVertexShader(vs_code->GetBufferPointer(), vs_code->GetBufferSize(),
                                      nullptr, &vfx_vs), "Create map VFX vertex shader");
    require(device->CreatePixelShader(ps_code->GetBufferPointer(), ps_code->GetBufferSize(),
                                     nullptr, &vfx_ps), "Create map VFX pixel shader");
    using V = MapVfxSystem::Vertex;
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(V, position)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(V, uv)},
    };
    require(device->CreateInputLayout(elements, ARRAYSIZE(elements), vs_code->GetBufferPointer(),
                                      vs_code->GetBufferSize(), &vfx_layout), "Create map VFX layout");
    vfx_vb = make_buffer(device.Get(), D3D11_BIND_VERTEX_BUFFER,
                         vfx->vertices.size() * sizeof(V), vfx->vertices.data());
    vfx_ib = make_buffer(device.Get(), D3D11_BIND_INDEX_BUFFER,
                         vfx->indices.size() * sizeof(unsigned), vfx->indices.data());
    vfx_constants = make_buffer(device.Get(), D3D11_BIND_CONSTANT_BUFFER, sizeof(VfxConstants));
    for (const auto& emitter : vfx->emitters) {
        std::array<ID3D11ShaderResourceView*, 2> views{};
        for (std::size_t i = 0; i < emitter.data.layers.size(); ++i) {
            const auto& name = emitter.data.layers[i].texture;
            if (name.empty()) {
                continue;
            }
            auto& view = vfx_textures[name];
            if (!view) {
                const auto* texture = find_image(pack, name);
                if (!texture) {
                    throw std::runtime_error("Missing packed map VFX image " + name);
                }
                view = upload(device.Get(), *texture, false);
            }
            views[i] = view.Get();
        }
        vfx_views.push_back(views);
    }
}

void StaticMap::Impl::draw_vfx(ID3D11DeviceContext* context, ID3D11RenderTargetView* output,
                               const Float4& projection, float density)
{
    if (vfx->draws.empty()) {
        return;
    }
    context->OMSetRenderTargets(1, &output, target.read_only_dsv.Get());
    viewport(context, target.width, target.height);
    context->OMSetBlendState(blend[1].Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(depth[1].Get(), 0);
    context->RSSetState(raster[0][1].Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->IASetInputLayout(vfx_layout.Get());
    ID3D11Buffer* vertices = vfx_vb.Get();
    constexpr UINT stride = sizeof(MapVfxSystem::Vertex);
    constexpr UINT offset = 0;
    context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
    context->IASetIndexBuffer(vfx_ib.Get(), DXGI_FORMAT_R32_UINT, 0);
    context->VSSetShader(vfx_vs.Get(), nullptr, 0);
    context->PSSetShader(vfx_ps.Get(), nullptr, 0);
    ID3D11Buffer* frame_buffer = frame.Get();
    ID3D11Buffer* effect_buffer = vfx_constants.Get();
    context->VSSetConstantBuffers(0, 1, &frame_buffer);
    context->PSSetConstantBuffers(0, 1, &frame_buffer);
    context->VSSetConstantBuffers(2, 1, &effect_buffer);
    context->PSSetConstantBuffers(2, 1, &effect_buffer);
    context->PSSetSamplers(6, 1, &linear_wrap);
    ID3D11ShaderResourceView* depth_srv = target.depth_view.Get();
    const unsigned depth_slot = target.samples > 1 ? 16 : 15;
    context->PSSetShaderResources(depth_slot, 1, &depth_srv);
    unsigned previous = UINT_MAX;
    for (const auto& draw : vfx->draws) {
        const auto& emitter = vfx->emitters[draw.emitter];
        const auto& data = emitter.data;
        const bool card = data.mesh.empty();
        VfxConstants constants{extend(draw.position, card ? 0.0f : draw.age / data.lifetime),
                               extend(data.size, card ? 1.0f : 0.0f), data.color,
                               {data.displacement, data.frequency, data.depth_fade,
                                vfx_views[draw.emitter][1] ? 1.0f : 0.0f},
                               {}, projection};
        if (card) {
            constants.tint[3] *= std::min(1.0f, density);
        }
        for (std::size_t i = 0; i < data.layers.size(); ++i) {
            const auto& layer = data.layers[i];
            constants.layers[i] = {layer.scale[0], layer.scale[1], layer.speed[0], layer.speed[1]};
        }
        if (previous != draw.emitter) {
            previous = draw.emitter;
            context->PSSetShaderResources(0, 2, vfx_views[draw.emitter].data());
        }
        context->UpdateSubresource(vfx_constants.Get(), 0, nullptr, &constants, 0, 0);
        context->DrawIndexed(emitter.count, emitter.start, 0);
    }
    depth_srv = nullptr;
    context->PSSetShaderResources(depth_slot, 1, &depth_srv);
}

void StaticMap::Impl::fullscreen(ID3D11DeviceContext* context, ID3D11PixelShader* pixel_shader,
                                 ID3D11ShaderResourceView* image) const
{
    context->IASetInputLayout(nullptr);
    context->VSSetShader(screen_vs.Get(), nullptr, 0);
    context->PSSetShader(pixel_shader, nullptr, 0);
    context->OMSetDepthStencilState(depth[2].Get(), 0);
    context->OMSetBlendState(blend[0].Get(), nullptr, UINT_MAX);
    context->RSSetState(raster[0][1].Get());
    context->PSSetShaderResources(9, 1, &image);
    context->Draw(3, 0);
    image = nullptr;
    context->PSSetShaderResources(9, 1, &image);
}

StaticMap::StaticMap(ID3D11Device* device, const std::filesystem::path& pack,
                     const MapSky& sky)
    : impl_(std::make_unique<Impl>(device, pack, sky))
{
}

StaticMap::StaticMap(ID3D11Device* device, const std::filesystem::path& pack,
                     const std::filesystem::path& sky)
    : StaticMap(device, pack, MapSky{sky})
{
}

StaticMap::~StaticMap() = default;

unsigned StaticMap::pvs_batch_names() const { return impl_->pvs_names; }

unsigned StaticMap::pvs_unmatched_names() const { return impl_->pvs_missing; }

std::vector<unsigned> StaticMap::pvs_hidden_batches(const std::array<float, 3>& eye) const
{
    std::vector<unsigned> result;
    const auto mask = impl_->pvs->mask(eye);
    for (unsigned i = 0; i < impl_->batches.size(); ++i) {
        if (!Pvs::visible(mask, impl_->batches[i].pvs_bits)) {
            result.push_back(i);
        }
    }
    return result;
}

std::string StaticMap::batch_label(unsigned batch) const { return impl_->batches.at(batch).label; }

MapDrawStats StaticMap::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* output,
                            unsigned width, unsigned height, const MapCamera& camera,
                            const MapEnvironment& environment, const MapVideo& video, bool use_pvs,
                            int extra_batch, const MapOpaquePass& opaque,
                            const agents::GroundShadows* agent_shadows,
                            MapGpuProfiler* profiler)
{
    auto& m = *impl_;
    MapDrawStats stats;
    const bool owns_profile = profiler && profiler->begin_frame(context);
    if (m.visual_enabled != video.map_vfx) {
        m.visual_enabled = video.map_vfx;
        m.shadow_ready = false;
        m.reset_cascades();
    }
    if (m.anisotropy != video.anisotropy) {
        m.reset_cascades();
        for (auto& [key, state] : m.samplers) {
            auto* previous = state.Get();
            set_texture_filter(m.device.Get(), state, video.anisotropy);
            for (auto& material : m.materials) {
                for (auto& entry : material.samplers) if (entry == previous) entry = state.Get();
            }
            if (m.linear_clamp == previous) m.linear_clamp = state.Get();
            if (m.linear_wrap == previous) m.linear_wrap = state.Get();
        }
        m.anisotropy = video.anisotropy;
    }
    if (video.valorant_lighting && !m.valorant_wrap) {
        const auto enhanced = [&](ID3D11SamplerState* legacy) {
            D3D11_SAMPLER_DESC desc{};
            legacy->GetDesc(&desc);
            auto& state = m.valorant_samplers[{desc.AddressU, desc.AddressV}];
            if (!state) {
                desc.Filter = D3D11_FILTER_ANISOTROPIC;
                desc.MaxAnisotropy = D3D11_REQ_MAXANISOTROPY;
                desc.MipLODBias = -.5f;
                desc.MaxLOD = D3D11_FLOAT32_MAX;
                require(m.device->CreateSamplerState(&desc, &state), "Create map detail sampler");
            }
            return state.Get();
        };
        for (auto& material : m.materials) {
            std::ranges::transform(material.samplers, material.valorant_samplers.begin(), enhanced);
        }
        m.valorant_wrap = enhanced(m.linear_wrap);
    }
    m.valorant_lighting = video.valorant_lighting;
    const auto w = std::max(1u, static_cast<unsigned>(std::lround(width * video.scale)));
    const auto h = std::max(1u, static_cast<unsigned>(std::lround(height * video.scale)));
    const unsigned output_samples = target_samples(output);
    const bool intermediate = w != width || h != height || (video.samples > 1 && output_samples == 1);
    const bool draw_effects = video.map_vfx && video.map_vfx_density > 0 && !m.vfx->emitters.empty();
    m.target.reset(m.device.Get(), w, h, intermediate ? video.samples : output_samples,
                   intermediate, draw_effects);
    ID3D11RenderTargetView* render_target = m.target.rtv ? m.target.rtv.Get() : output;
    const Float4 clear = extend(environment.sky, 1);

    const auto direction = map_forward(camera.yaw, camera.pitch);
    const auto forward = XMVectorSet(direction[0], direction[1], direction[2], 0);
    const auto eye = XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1);
    const auto up = XMVectorSet(0, 1, 0, 0);
    const auto view = camera_view_matrix(camera);
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const float aspect = static_cast<float>(w) / static_cast<float>(h);
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2, aspect, camera_near, 200);
    BoundingFrustum local_frustum;
    BoundingFrustum frustum;
    BoundingFrustum::CreateFromMatrix(local_frustum, projection, true);
    local_frustum.Transform(frustum, XMMatrixInverse(nullptr, view));

    FrameConstants constants{};
    XMStoreFloat4x4(&constants.view_projection, view * projection);
    constants.eye = extend(camera.eye);
    constants.sun_direction = extend(m.lighting.sun.direction);
    const float key = m.arena ? 1.0f : environment.key;
    const float ambient = m.arena ? 1.0f : environment.ambient;
    constants.sun_color = scaled(m.lighting.sun.color, m.lighting.sun.intensity * key);
    constants.sky_light = scaled(m.lighting.sky.color, m.lighting.sky.intensity * ambient);
    // Approved arenas render with ACES at exposure .82; other maps keep 1.
    constants.sky_ground = extend(m.arena_ground, m.arena ? .82f : 1.0f);
    constants.sky_sh = m.arena_sh;
    if (const auto* occlusion = m.arena_occlusion) {
        const auto count = std::min(occlusion->footprints.size(), constants.arena_boxes.size());
        for (size_t i = 0; i < count; ++i) {
            const auto& footprint = occlusion->footprints[i];
            constants.arena_boxes[i] = footprint.shape;
            constants.arena_axes[i] = {footprint.axis[0], footprint.axis[1], 0, 0};
        }
        constants.arena_bounds = occlusion->bounds;
        constants.arena_info = {static_cast<float>(count), 1, 0, 0};
    }
    constants.fog = clear;
    constants.fog[3] = environment.fog ? 1.0f : 0.0f;
    constants.fog_params = {environment.fog_near, environment.fog_far, 0, 0};
    if (m.lighting.fog_density > 0) {
        const auto& c = m.lighting.fog_color;
        constants.fog = extend(c, constants.fog[3]);
        constants.fog_params = {m.lighting.fog_start, environment.fog_far,
                                 m.lighting.fog_density, m.lighting.fog_opacity};
    }
    const auto right = XMVector3Normalize(XMVector3Cross(forward, up));
    const auto camera_up = XMVector3Cross(right, forward);
    XMFLOAT4 v;
    XMStoreFloat4(&v, right * (tan_y * aspect));
    constants.camera_right = {v.x, v.y, v.z, v.w};
    XMStoreFloat4(&v, camera_up * tan_y);
    constants.camera_up = {v.x, v.y, v.z, v.w};
    constants.camera_forward = extend(direction);
    select_local_lights(constants, m.lighting, camera.eye, video.point_lamps,
                        video.spot_lamps);
    ShadowConstants shadow{};
    shadow.shadow_matrix = m.shadow_matrix;
    shadow.sun_direction = constants.sun_direction;
    shadow.shadow_params = {shadow_bias, shadow_normal_bias, 1.0f / shadow_size,
                               video.shadows ? 1.0f : 0.0f};
    ID3D11ShaderResourceView* shadow_views[2]{};
    context->PSSetShaderResources(10, 2, shadow_views);
    const float seconds = video.map_vfx
        ? (video.vfx_seconds >= 0 ? video.vfx_seconds : std::chrono::duration<float>(
            std::chrono::steady_clock::now() - m.start).count())
        : 0.0f;
    constants.lighting_params[1] = seconds;
    if (video.shadows && (!m.shadow_ready || (m.visual_enabled && m.animated_cutouts))) {
        if (profiler) profiler->begin_pass(context, MapPass::full_shadow);
        m.render_shadow(context, m.shadow_matrix, m.shadow_dsv.Get(), shadow_size, seconds);
        if (profiler) profiler->end_pass(context);
        m.shadow_ready = true;
        ++stats.shadow_passes;
    }
    if (video.shadows && video.shadow_cascades) {
        if (!m.cascade_view) {
            m.create_cascades();
        }
        const auto& dir = constants.sun_direction;
        const auto sun = XMVector3Normalize(XMVectorSet(dir[0], dir[1], dir[2], 0));
        const auto light = shadow_light_view(sun);
        if (m.cascade_sun != m.lighting.sun.direction) {
            m.cascade_sun = m.lighting.sun.direction;
            m.reset_cascades();
            m.cascade_batch_bounds.resize(m.batches.size());
            for (std::size_t i = 0; i < m.batches.size(); ++i) {
                m.batches[i].box.Transform(m.cascade_batch_bounds[i], light);
            }
        }
        for (unsigned i = 0; i < cascade_splits.size(); ++i) {
            auto cascade = fit_shadow_cascade(i, view, projection, light, m.map_bounds);
            const bool cache = i + 1 == cascade_splits.size() && video.cache_far_shadow &&
                               !(m.visual_enabled && m.animated_cutouts);
            if (i + 1 == cascade_splits.size() && !cache) {
                m.far_cascade.reset();
            }
            constexpr float max_eye_shift = 1;
            const auto cached_eye = XMVectorSet(m.far_eye[0], m.far_eye[1], m.far_eye[2], 1);
            const bool reuse = cache && m.far_cascade &&
                XMVectorGetX(XMVector3LengthSq(eye - cached_eye)) <= max_eye_shift * max_eye_shift &&
                m.far_cascade->casters.Contains(cascade.casters) == CONTAINS;
            // Static casters and an identical fit give identical depth, so skip the redraw.
            // The fit snaps to texels and changes whenever the camera moves or turns.
            const auto& drawn = m.drawn_cascades[i];
            const bool unchanged = !cache && !(m.visual_enabled && m.animated_cutouts) &&
                drawn && std::memcmp(&drawn->matrix, &cascade.matrix, sizeof cascade.matrix) == 0;
            if (reuse) {
                cascade = *m.far_cascade;
            } else if (!unchanged) {
                if (cache) {
                    // Extra coverage keeps the cached depth and its matrix valid after small turns.
                    cascade = fit_shadow_cascade(i, view, projection, light, m.map_bounds, 4);
                    m.far_cascade = cascade;
                    m.far_eye = camera.eye;
                }
                if (profiler) {
                    static_assert(static_cast<unsigned>(MapPass::cascade0) + 3 ==
                                  static_cast<unsigned>(MapPass::ssao_depth),
                        "Profiler cascade passes assume three cascades");
                    profiler->begin_pass(context, static_cast<MapPass>(
                        static_cast<unsigned>(MapPass::cascade0) + i));
                }
                m.drawn_cascades[i] = cascade;
                m.render_shadow(context, cascade.matrix, m.cascade_dsv[i].Get(), cascade_size,
                                seconds, &cascade.casters);
                if (profiler) profiler->end_pass(context);
                ++stats.shadow_passes;
            }
            shadow.cascade_matrices[i] = cascade.matrix;
            shadow.cascade_splits[i] = cascade_splits[i];
            shadow.cascade_blends[i] = cascade_blend_start(i);
        }
        shadow.cascade_splits[3] = 1.0f / cascade_size;
        shadow_views[1] = m.cascade_view.Get();
    }
    shadow_views[0] = m.shadow_view.Get();
    context->UpdateSubresource(m.shadow_constants.Get(), 0, nullptr, &shadow, 0, 0);
    constants.lighting_params[0] = m.valorant_lighting ? 1.0f : 0.0f;
    // openVaim 1.5.0 map-style-v1 (app/site/local/map-style.mjs:11): flat
    // samples only the 1x1 mip; alpha-tested and blended surfaces keep detail.
    constants.lighting_params[2] = video.flat_textures ? 1.0f : 0.0f;
    const float peak_tint = std::max({m.sky.tint[0], m.sky.tint[1], m.sky.tint[2]});
    constants.sky_params = {
        m.sky.projection == SkyProjection::hemisphere ? 1.0f : 0.0f,
        m.sky.yaw_degrees * (std::numbers::pi_v<float> / 180.0f),
        m.sky.v_horizon,
        peak_tint > 1.0f ? 1.0f : 0.0f,
    };
    constants.sky_tint = extend(m.sky.tint, 0.0f);
    ID3D11ShaderResourceView* agent_view = nullptr;
    if (agent_shadows) {
        constants.ground_shadows = agent_shadows->parameters();
        if (constants.ground_shadows.count) {
            agent_view = agent_shadows->view();
        }
    }
    context->PSSetShaderResources(14, 1, &agent_view);
    ID3D11ShaderResourceView* ao_views[2]{};
    context->PSSetShaderResources(12, 2, ao_views);
    if (video.ssao) {
        m.ao.reset(m.device.Get(), (w + 1) / 2, (h + 1) / 2);
        XMFLOAT4X4 proj;
        XMStoreFloat4x4(&proj, projection);
        constants.ssao = m.ao.parameters(proj, w, h);
    }
    context->UpdateSubresource(m.frame.Get(), 0, nullptr, &constants, 0, 0);

    ID3D11Buffer* frame = m.frame.Get();
    context->VSSetConstantBuffers(0, 1, &frame);
    context->PSSetConstantBuffers(0, 1, &frame);
    ID3D11Buffer* sun_shadow = m.shadow_constants.Get();
    context->PSSetConstantBuffers(3, 1, &sun_shadow);
    ID3D11SamplerState* samplers[]{m.linear_clamp, m.linear_wrap, m.shadow_sampler.Get()};
    context->PSSetSamplers(5, 3, samplers);
    context->PSSetShaderResources(10, 2, shadow_views);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (m.valorant_lighting) {
        ID3D11SamplerState* detail_samplers[]{m.lightmap_sampler.Get(), m.valorant_wrap};
        context->PSSetSamplers(5, 2, detail_samplers);
    }
    const auto bind_geometry = [&] {
        context->IASetInputLayout(m.layout.Get());
        ID3D11Buffer* vertices = m.vb.Get();
        constexpr UINT stride = sizeof(Geometry::Vertex);
        constexpr UINT offset = 0;
        context->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
        context->IASetIndexBuffer(m.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        context->VSSetShader(m.vs.Get(), nullptr, 0);
    };

    m.transparent.clear();
    m.visible_opaque.clear();
    const auto mask = use_pvs ? m.pvs->mask(camera.eye) : std::span<const unsigned char>{};
    // openVaim tiny-cull-v1 (app/site/local/map-instance-visibility.mjs): skip batches under
    // 5 px on screen; show again at 6.5 px. Main camera only, so shadow casters are untouched.
    const bool tiny_cull = use_pvs && video.map_culling;
    m.tiny_hidden.resize(m.batches.size());
    const float tiny_scale = static_cast<float>(h) * XMVectorGetY(projection.r[1]);
    const auto is_tiny = [&](unsigned i) {
        const auto& box = m.batches[i].box;
        const float radius = XMVectorGetX(XMVector3Length(XMLoadFloat3(&box.Extents)));
        const float distance = XMVectorGetX(XMVector3Length(XMLoadFloat3(&box.Center) - eye));
        const float px = radius * tiny_scale / std::max(0.1f, distance - radius);
        auto& hidden = m.tiny_hidden[i];
        hidden = hidden ? (px < 6.5f) : (px < 5.0f);
        return hidden != 0;
    };
    unsigned previous = UINT_MAX;
    const auto draw_batch = [&](unsigned i, bool depth_only) {
        const auto material = m.material_index(i);
        const auto& state = m.materials[material];
        if (material != previous) {
            previous = material;
            ID3D11Buffer* value = state.constants.Get();
            context->PSSetConstantBuffers(1, 1, &value);
            const auto& views = m.valorant_lighting ? state.valorant_views : state.views;
            const auto& filters = m.valorant_lighting ? state.valorant_samplers : state.samplers;
            context->PSSetShaderResources(0, static_cast<UINT>(views.size()), views.data());
            context->PSSetSamplers(0, static_cast<UINT>(filters.size()), filters.data());
            context->RSSetState(m.raster[state.bias][state.two_sided].Get());
            auto* shader = depth_only ? (state.mask ? m.shadow_ps.Get() : nullptr)
                                      : (state.mask ? m.cutout_ps.Get() : m.ps.Get());
            context->PSSetShader(shader, nullptr, 0);
            context->OMSetBlendState(m.blend[state.blend].Get(), nullptr, UINT_MAX);
            context->OMSetDepthStencilState(m.depth[state.blend != 0].Get(), 0);
        }
        const auto& batch = m.batches[i];
        context->DrawIndexed(batch.count, batch.start, 0);
        if (!depth_only) {
            ++stats.drawn;
            stats.triangles += batch.count / 3;
        }
    };
    for (unsigned i = 0; i < m.batches.size(); ++i) {
        const auto& batch = m.batches[i];
        if (!Pvs::visible(mask, batch.pvs_bits) && static_cast<int>(i) != extra_batch) {
            ++stats.pvs_hidden;
        } else if (!frustum.Intersects(batch.box)) {
            ++stats.frustum_hidden;
        } else if (tiny_cull && static_cast<int>(i) != extra_batch && is_tiny(i)) {
            ++stats.tiny_hidden;
        } else if (m.materials[m.material_index(i)].blend) {
            const auto distance = XMVector3Dot(XMLoadFloat3(&batch.box.Center) - eye, forward);
            m.transparent.emplace_back(XMVectorGetX(distance), i);
        } else {
            m.visible_opaque.push_back(i);
        }
    }
    if (video.ssao) {
        if (profiler) profiler->begin_pass(context, MapPass::ssao_depth);
        context->OMSetRenderTargets(0, nullptr, m.ao.depth.Get());
        context->ClearDepthStencilView(m.ao.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
        viewport(context, m.ao.width, m.ao.height);
        bind_geometry();
        for (const auto index : m.visible_opaque) {
            draw_batch(index, true);
        }
        if (profiler) profiler->end_pass(context);
        if (profiler) profiler->begin_pass(context, MapPass::ssao_ao);
        ID3D11RenderTargetView* ao_target = m.ao.target.Get();
        context->OMSetRenderTargets(1, &ao_target, nullptr);
        ao_views[0] = m.ao.depth_view.Get();
        context->PSSetShaderResources(12, 1, ao_views);
        m.fullscreen(context, m.ao_ps.Get(), nullptr);
        if (profiler) profiler->end_pass(context);
        ao_views[1] = m.ao.view.Get();
        previous = UINT_MAX;
    }
    if (profiler) profiler->begin_pass(context, MapPass::map_draw);
    context->OMSetRenderTargets(1, &render_target, m.target.dsv.Get());
    context->PSSetShaderResources(12, 2, ao_views);
    viewport(context, w, h);
    context->ClearRenderTargetView(render_target, clear.data());
    context->ClearDepthStencilView(m.target.dsv.Get(), D3D11_CLEAR_DEPTH, 1, 0);
    if (video.skybox && m.sky_texture) {
        if (m.valorant_lighting) {
            context->PSSetSamplers(5, 2, samplers);
        }
        m.fullscreen(context, m.sky_ps.Get(), m.sky_texture.Get());
        if (m.valorant_lighting) {
            ID3D11SamplerState* detail_samplers[]{m.lightmap_sampler.Get(), m.valorant_wrap};
            context->PSSetSamplers(5, 2, detail_samplers);
        }
    }
    bind_geometry();
    // Depth prepass for solid batches, so the lit shader runs about once per pixel. It uses the
    // same vertex shader and raster states, so depth matches the lit pass, and LESS_EQUAL still
    // lets the last coplanar draw win. Cutouts stay out because only the lit pass alpha tests.
    context->OMSetRenderTargets(0, nullptr, m.target.dsv.Get());
    for (const auto index : m.visible_opaque) {
        if (!m.materials[m.material_index(index)].mask) {
            draw_batch(index, true);
        }
    }
    previous = UINT_MAX;
    context->OMSetRenderTargets(1, &render_target, m.target.dsv.Get());
    for (const auto index : m.visible_opaque) {
        draw_batch(index, false);
    }
    std::ranges::sort(m.transparent, std::greater{});
    for (const auto& [distance, index] : m.transparent) {
        draw_batch(index, false);
    }
    if (profiler) profiler->end_pass(context);
    if (opaque) {
        opaque(render_target, m.target.dsv.Get(), w, h);
    }
    if (draw_effects) {
        XMFLOAT4X4 depth_projection;
        XMStoreFloat4x4(&depth_projection, projection);
        m.vfx->update(seconds, video.map_vfx_density, camera.eye, direction);
        m.draw_vfx(context, render_target, {depth_projection._33, depth_projection._43,
                                           static_cast<float>(m.target.samples), 0},
                   video.map_vfx_density);
    }
    ID3D11ShaderResourceView* unbind[5]{};
    context->PSSetShaderResources(10, 5, unbind);
    sun_shadow = nullptr;
    context->PSSetConstantBuffers(3, 1, &sun_shadow);

    if (m.target.rtv) {
        context->OMSetRenderTargets(1, &output, nullptr);
        if (m.target.resolved) {
            context->ResolveSubresource(m.target.resolved.Get(), 0, m.target.color.Get(), 0,
                                        color_format);
        }
        viewport(context, width, height);
        if (m.valorant_lighting) {
            context->PSSetSamplers(5, 1, samplers);
        }
        m.fullscreen(context, m.copy_ps.Get(), m.target.color_view.Get());
    } else {
        context->OMSetRenderTargets(1, &output, nullptr);
    }
    if (owns_profile) {
        profiler->end_frame(context);
    }
    return stats;
}

ViewmodelLighting StaticMap::viewmodel_lighting(const MapCamera& camera,
                                                const MapEnvironment& environment,
                                                const MapVideo& video) const
{
    const auto& m = *impl_;
    ViewmodelLighting result;
    result.valid = true;
    const auto view = camera_view_matrix(camera);
    const auto to_view_vec = [&](const Float3& v, bool point) {
        const auto vec = XMVectorSet(v[0], v[1], v[2], point ? 1.0f : 0.0f);
        const auto out = point ? XMVector3TransformCoord(vec, view)
                               : XMVector3Normalize(XMVector3TransformNormal(vec, view));
        XMFLOAT3 stored;
        XMStoreFloat3(&stored, out);
        return Float3{stored.x, stored.y, stored.z};
    };
    result.sun_direction = to_view_vec(m.lighting.sun.direction, false);
    const float key = m.arena ? 1.0f : environment.key;
    const float ambient = m.arena ? 1.0f : environment.ambient;
    result.sun_color = scaled3(m.lighting.sun.color, m.lighting.sun.intensity * key);
    result.sky_color = scaled3(m.lighting.sky.color, m.lighting.sky.intensity * ambient);
    result.sky_up = to_view_vec({0.0f, 1.0f, 0.0f}, false);
    XMFLOAT4X4 inv_view{};
    XMStoreFloat4x4(&inv_view, XMMatrixInverse(nullptr, view));
    std::copy_n(&inv_view.m[0][0], 16, result.view_to_world.begin());
    std::copy_n(&m.shadow_matrix.m[0][0], 16, result.shadow_matrix.begin());
    result.shadow_params = {shadow_bias, shadow_normal_bias, 1.0f / shadow_size};
    if (video.shadows && m.shadow_ready) {
        result.shadow_view = m.shadow_view.Get();
        result.shadow_sampler = m.shadow_sampler.Get();
    }
    std::array<const Light*, 4> nearby{};
    result.local_count = collect_local_lights(m.lighting, camera.eye, nearby,
        std::min(video.point_lamps, 4u), video.spot_lamps > 0);
    for (unsigned i = 0; i < result.local_count; ++i) {
        const auto* light = nearby[i];
        auto& dst = result.locals[i];
        dst.position = to_view_vec(light->position, true);
        dst.inv_radius2 = 1.0f / (light->radius * light->radius);
        dst.color = scaled3(light->color, std::min(12.0f, light->intensity * .03f));
        dst.outer_cos = light->outer;
        dst.direction = to_view_vec(light->direction, false);
        dst.inner_cos = light->inner;
    }
    return result;
}

const char* map_pass_name(MapPass pass)
{
    switch (pass) {
    case MapPass::full_shadow: return "full_shadow";
    case MapPass::cascade0: return "cascade0";
    case MapPass::cascade1: return "cascade1";
    case MapPass::cascade2: return "cascade2";
    case MapPass::ssao_depth: return "ssao_depth";
    case MapPass::ssao_ao: return "ssao_ao";
    case MapPass::map_draw: return "map_draw";
    case MapPass::viewmodel: return "viewmodel";
    case MapPass::finish: return "finish";
    case MapPass::ui: return "ui";
    }
    return "unknown";
}

struct MapGpuProfiler::Impl {
    explicit Impl(ID3D11Device* device, unsigned history) : slots(std::max(1u, history))
    {
        for (auto& slot : slots) {
            slot.disjoint = make_query(device, D3D11_QUERY_TIMESTAMP_DISJOINT);
            for (auto& stamp : slot.stamps) {
                stamp = make_query(device, D3D11_QUERY_TIMESTAMP);
            }
        }
    }

    static ComPtr<ID3D11Query> make_query(ID3D11Device* device, D3D11_QUERY kind)
    {
        const D3D11_QUERY_DESC desc{kind, 0};
        ComPtr<ID3D11Query> result;
        require(device->CreateQuery(&desc, &result), "Create map GPU query");
        return result;
    }

    struct Slot {
        ComPtr<ID3D11Query> disjoint;
        // Slot 0 and 1 bracket the whole draw, then one timestamp pair per pass.
        std::array<ComPtr<ID3D11Query>, 2 + 2 * map_pass_count> stamps;
        std::array<unsigned char, map_pass_count> marks{};
        unsigned frame{};
        bool pending{};
    };

    [[nodiscard]] bool collect_slot(ID3D11DeviceContext* context, Slot& slot, bool wait)
    {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT clock{};
        const auto flags = static_cast<unsigned>(D3D11_ASYNC_GETDATA_DONOTFLUSH);
        HRESULT status;
        // The run flushes before a waiting collect, so spinning on the submitted work cannot
        // deadlock. Never block while a frame is being recorded.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        for (;;) {
            status = context->GetData(slot.disjoint.Get(), &clock, sizeof(clock), flags);
            if (status != S_FALSE || !wait) {
                break;
            }
            if (std::chrono::steady_clock::now() >= deadline) {
                ++wait_failures;
                return false;
            }
            std::this_thread::yield();
        }
        if (status == S_FALSE) {
            return false;
        }
        require(status, "Read map GPU disjoint query");
        slot.pending = false;
        const auto stamp = [&](unsigned index, UINT64& value) {
            for (;;) {
                const auto read = context->GetData(slot.stamps[index].Get(), &value,
                                                   sizeof(value), flags);
                if (read != S_FALSE) {
                    require(read, "Read map GPU timestamp");
                    return true;
                }
                if (!wait) {
                    return false;
                }
                if (std::chrono::steady_clock::now() >= deadline) {
                    ++wait_failures;
                    return false;
                }
                std::this_thread::yield();
            }
        };
        UINT64 first{}, last{};
        if (clock.Disjoint || clock.Frequency == 0 || !stamp(0, first) || !stamp(1, last) ||
            last <= first) {
            ++disjoint_frames;
            return true;
        }
        const auto scale = 1000.0 / static_cast<double>(clock.Frequency);
        MapPassSample sample;
        sample.frame = slot.frame;
        sample.pass_ms.fill(-1);
        for (unsigned pass = 0; pass < map_pass_count; ++pass) {
            if (slot.marks[pass] != 2) {
                continue;
            }
            UINT64 begin{}, end{};
            if (!stamp(2 + 2 * pass, begin) || !stamp(3 + 2 * pass, end) || end < begin) {
                ++disjoint_frames;
                continue;
            }
            sample.pass_ms[pass] = static_cast<float>((end - begin) * scale);
        }
        sample.span_ms = static_cast<float>((last - first) * scale);
        samples.push_back(sample);
        return true;
    }

    std::vector<Slot> slots;
    std::vector<MapPassSample> samples;
    unsigned next_slot{};
    unsigned frame{};
    int recording{-1};
    int active_pass{-1};
    unsigned skipped_frames{};
    unsigned disjoint_frames{};
    unsigned begun_frames{};
    unsigned recorded_frames{};
    unsigned wait_failures{};
};

MapGpuProfiler::MapGpuProfiler(ID3D11Device* device, unsigned history)
    : impl_(std::make_unique<Impl>(device, history))
{
}

MapGpuProfiler::~MapGpuProfiler() = default;

bool MapGpuProfiler::begin_frame(ID3D11DeviceContext* context)
{
    auto& m = *impl_;
    if (m.recording >= 0) {
        return false;
    }
    auto& slot = m.slots[m.next_slot];
    if (slot.pending && !m.collect_slot(context, slot, false)) {
        ++m.skipped_frames;
        return false;
    }
    m.recording = static_cast<int>(m.next_slot);
    slot.marks.fill(0);
    slot.frame = m.frame++;
    slot.pending = true;
    ++m.begun_frames;
    context->Begin(slot.disjoint.Get());
    context->End(slot.stamps[0].Get());
    m.next_slot = (m.next_slot + 1) % m.slots.size();
    return true;
}

void MapGpuProfiler::end_frame(ID3D11DeviceContext* context)
{
    auto& m = *impl_;
    if (m.recording < 0) {
        return;
    }
    auto& slot = m.slots[m.recording];
    context->End(slot.stamps[1].Get());
    context->End(slot.disjoint.Get());
    m.recording = -1;
    m.active_pass = -1;
    ++m.recorded_frames;
}

void MapGpuProfiler::begin_pass(ID3D11DeviceContext* context, MapPass pass)
{
    auto& m = *impl_;
    if (m.recording < 0) {
        return;
    }
    const auto index = static_cast<unsigned>(pass);
    auto& slot = m.slots[m.recording];
    if (index >= map_pass_count || slot.marks[index] != 0) {
        return;
    }
    slot.marks[index] = 1;
    m.active_pass = static_cast<int>(index);
    context->End(slot.stamps[2 + 2 * index].Get());
}

void MapGpuProfiler::end_pass(ID3D11DeviceContext* context)
{
    auto& m = *impl_;
    if (m.recording < 0 || m.active_pass < 0) {
        return;
    }
    const auto index = static_cast<unsigned>(m.active_pass);
    auto& slot = m.slots[m.recording];
    if (slot.marks[index] != 1) {
        return;
    }
    slot.marks[index] = 2;
    m.active_pass = -1;
    context->End(slot.stamps[3 + 2 * index].Get());
}

unsigned MapGpuProfiler::collect(ID3D11DeviceContext* context, bool wait)
{
    auto& m = *impl_;
    unsigned added = 0;
    for (auto& slot : m.slots) {
        if (!slot.pending) {
            continue;
        }
        const auto before = m.samples.size();
        if (m.collect_slot(context, slot, wait)) {
            added += static_cast<unsigned>(m.samples.size() - before);
        }
    }
    return added;
}

void MapGpuProfiler::reset(ID3D11DeviceContext* context)
{
    auto& m = *impl_;
    for (;;) {
        bool pending = false;
        for (const auto& slot : m.slots) {
            pending = pending || slot.pending;
        }
        if (!pending) {
            break;
        }
        (void)m.collect_slot(context, *std::ranges::find_if(m.slots,
            [](const Impl::Slot& slot) { return slot.pending; }), true);
    }
    m.samples.clear();
    m.skipped_frames = 0;
    m.disjoint_frames = 0;
    m.begun_frames = 0;
    m.recorded_frames = 0;
    m.wait_failures = 0;
    m.next_slot = 0;
    m.recording = -1;
    m.active_pass = -1;
}

const std::vector<MapPassSample>& MapGpuProfiler::samples() const { return impl_->samples; }
unsigned MapGpuProfiler::skipped_frames() const { return impl_->skipped_frames; }
unsigned MapGpuProfiler::disjoint_frames() const { return impl_->disjoint_frames; }
unsigned MapGpuProfiler::begun_frames() const { return impl_->begun_frames; }
unsigned MapGpuProfiler::recorded_frames() const { return impl_->recorded_frames; }
unsigned MapGpuProfiler::wait_failures() const { return impl_->wait_failures; }

}
