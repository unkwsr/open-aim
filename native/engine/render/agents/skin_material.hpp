#pragma once

#include "av/assets/pack.hpp"

#include <d3d11.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace av::agents {

struct SkinMaterialSpec {
    std::string albedo, normal, orm;
    std::array<float, 4> color{1, 1, 1, 1};
    float normal_y = 1.f;
};

struct SkinMaterial {
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> albedo, normal, orm;
    std::size_t bytes{};
};

namespace skin_material_detail {

enum class Role { albedo, normal, orm };
constexpr unsigned max_size = 1024;
constexpr std::array<float, 4> white{1, 1, 1, 1};

inline float to_linear(float v)
{
    return v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f);
}

inline std::uint8_t channel(float v)
{
    return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.f, 1.f) * 255.f));
}

inline std::uint8_t to_srgb(float v)
{
    v = std::clamp(v, 0.f, 1.f);
    return channel(v <= .0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.f / 2.4f) - .055f);
}

inline const std::array<float, 256>& linear_table()
{
    static const auto values = [] {
        std::array<float, 256> out{};
        for (unsigned i = 0; i < out.size(); ++i) out[i] = to_linear(i / 255.f);
        return out;
    }();
    return values;
}

inline std::size_t block_size(assets::TextureFormat fmt)
{
    using F = assets::TextureFormat;
    switch (fmt) {
    case F::bc1: return 8;
    case F::bc3: case F::bc7: return 16;
    default: throw std::runtime_error("Unsupported cosmetic texture format");
    }
}

inline void validate(const assets::Texture& src)
{
    using F = assets::TextureFormat;
    if (src.mips.empty() || src.mips.size() > 15) throw std::runtime_error("Missing cosmetic mip chain");
    for (std::size_t i = 0; i < src.mips.size(); ++i) {
        const auto& m = src.mips[i];
        if (!m.width || !m.height || m.width > 16384 || m.height > 16384)
            throw std::runtime_error("Invalid cosmetic texture dimensions");
        if (i) {
            const auto& prev = src.mips[i - 1];
            if ((prev.width == 1 && prev.height == 1) || m.width != std::max(1u, prev.width / 2) ||
                m.height != std::max(1u, prev.height / 2)) throw std::runtime_error("Invalid cosmetic mip chain");
        }
        const auto expected = src.format == F::rgba8 ? std::size_t(m.width) * m.height * 4 :
            std::size_t((m.width + 3) / 4) * ((m.height + 3) / 4) * block_size(src.format);
        if (m.bytes.size() != expected) throw std::runtime_error("Invalid cosmetic mip bytes");
    }
}

// Area average, including the final odd row/column. Albedo is straight sRGB;
// filter RGB in linear light and weight by alpha to avoid transparent fringes.
// Normal and ORM data never cross the sRGB transfer function.
inline assets::TextureMip downsample(const assets::TextureMip& src, unsigned width, unsigned height, Role role)
{
    assets::TextureMip dst{width, height, std::vector<std::uint8_t>(std::size_t(width) * height * 4)};
    const auto& linear = linear_table();
    for (unsigned y = 0; y < height; ++y) for (unsigned x = 0; x < width; ++x) {
        const auto x0 = x * src.width / width, x1 = (x + 1) * src.width / width;
        const auto y0 = y * src.height / height, y1 = (y + 1) * src.height / height;
        const float samples = float((x1 - x0) * (y1 - y0));
        std::array<float, 4> sum{};
        const bool color = role == Role::albedo;
        for (unsigned sy = y0; sy < y1; ++sy) for (unsigned sx = x0; sx < x1; ++sx) {
            const auto* p = src.bytes.data() + (std::size_t(sy) * src.width + sx) * 4;
            const float alpha = p[3] / 255.f;
            for (unsigned c = 0; c < 3; ++c) sum[c] += color ? linear[p[c]] * alpha : p[c] / 255.f;
            sum[3] += alpha;
        }
        auto* p = dst.bytes.data() + (std::size_t(y) * width + x) * 4;
        for (unsigned c = 0; c < 3; ++c)
            p[c] = color ? to_srgb(sum[3] > 0.f ? sum[c] / sum[3] : 0.f) : channel(sum[c] / samples);
        p[3] = channel(sum[3] / samples);
    }
    return dst;
}

inline void transform(assets::TextureMip& mip, Role role, const SkinMaterialSpec& spec, bool flip)
{
    if (flip) {
        const std::size_t row = std::size_t(mip.width) * 4;
        for (unsigned y = 0; y < mip.height / 2; ++y) {
            auto a = mip.bytes.begin() + y * row;
            auto b = mip.bytes.begin() + (mip.height - 1 - y) * row;
            std::swap_ranges(a, a + row, b);
        }
    }
    if (role == Role::albedo && spec.color != white) {
        const auto& linear = linear_table();
        // The glTF/viewmodel tint is linear; bake into the authored sRGB map once.
        for (std::size_t i = 0; i < mip.bytes.size(); i += 4) {
            for (unsigned c = 0; c < 3; ++c) mip.bytes[i+c] = to_srgb(linear[mip.bytes[i+c]] * spec.color[c]);
            mip.bytes[i+3] = channel(mip.bytes[i+3] / 255.f * spec.color[3]);
        }
    } else if (role == Role::normal && spec.normal_y != 1.f) {
        for (std::size_t i = 1; i < mip.bytes.size(); i += 4)
            mip.bytes[i] = channel((mip.bytes[i] / 255.f - .5f) * spec.normal_y + .5f);
    }
}

inline assets::Texture prepare(const assets::Texture& src, Role role, const SkinMaterialSpec& spec, bool flip = false)
{
    using F = assets::TextureFormat;
    validate(src);
    if (!std::ranges::all_of(spec.color, [](float v) { return std::isfinite(v) && v >= 0.f; }) ||
        !std::isfinite(spec.normal_y) || std::abs(spec.normal_y) > 1.f)
        throw std::runtime_error("Unsupported cosmetic material factors");
    assets::Texture result{src.format, role == Role::albedo, {}};
    std::size_t first = 0;
    while (first < src.mips.size() && (src.mips[first].width > max_size || src.mips[first].height > max_size)) ++first;
    if (src.format != F::rgba8) {
        // BC4/BC5 were rejected during validation: the shader samples full RGB.
        // Do not decode a compressed map just to tint, flip, or invent missing mips.
        if (flip || (role == Role::albedo && spec.color != white) ||
            (role == Role::normal && spec.normal_y != 1.f) || first == src.mips.size() ||
            src.mips.back().width != 1 || src.mips.back().height != 1 ||
            src.mips[first].width % 4 || src.mips[first].height % 4)
            throw std::runtime_error("Unsupported compressed cosmetic transform or mip chain");
        result.mips.assign(src.mips.begin() + first, src.mips.end());
        return result;
    }
    if (first == src.mips.size()) {
        const auto& large = src.mips.back();
        auto w = large.width, h = large.height;
        while (w > max_size || h > max_size) { w = std::max(1u, w / 2); h = std::max(1u, h / 2); }
        // No oversized copy or intermediate mip allocation.
        result.mips.push_back(downsample(large, w, h, role));
    } else {
        result.mips.assign(src.mips.begin() + first, src.mips.end());
    }
    while (result.mips.back().width > 1 || result.mips.back().height > 1) {
        const auto& m = result.mips.back();
        result.mips.push_back(downsample(m, std::max(1u, m.width / 2), std::max(1u, m.height / 2), role));
    }
    for (auto& m : result.mips) transform(m, role, spec, flip);
    return result;
}

inline assets::Texture prepare_map(const assets::Pack& pack, const std::string& name, Role role,
                                   const SkinMaterialSpec& spec)
{
    if (name.empty()) {
        const auto pixel = role == Role::normal ? std::array<std::uint8_t, 4>{128, 128, 255, 255} :
                           role == Role::orm ? std::array<std::uint8_t, 4>{255, 133, 38, 0} :
                           std::array<std::uint8_t, 4>{255, 255, 255, 255};
        return prepare({assets::TextureFormat::rgba8, role == Role::albedo, {{1, 1, {pixel.begin(), pixel.end()}}}}, role, spec);
    }
    auto found = std::ranges::find(pack.images, name, &assets::PackedImage::name);
    if (found == pack.images.end()) {
        const auto relative = name.starts_with('/') ? name.substr(1) : "aim-viewmodel/" + name;
        const auto canonical = std::filesystem::path(relative).lexically_normal().generic_string();
        found = std::ranges::find(pack.images, canonical, &assets::PackedImage::name);
    }
    if (found == pack.images.end()) throw std::runtime_error("Missing cosmetic texture: " + name);
    // Same exceptions as the 1P importer. Geometry consumes the same packed UVs.
    const bool flip = found->name.starts_with("aim-viewmodel/gaia-vandal-white-") ||
                      found->name.starts_with("aim-viewmodel/damascus-karambit-");
    return prepare(found->texture, role, spec, flip);
}

inline DXGI_FORMAT format(const assets::Texture& tex)
{
    using F = assets::TextureFormat;
    switch (tex.format) {
    case F::rgba8: return tex.srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    case F::bc1: return tex.srgb ? DXGI_FORMAT_BC1_UNORM_SRGB : DXGI_FORMAT_BC1_UNORM;
    case F::bc3: return tex.srgb ? DXGI_FORMAT_BC3_UNORM_SRGB : DXGI_FORMAT_BC3_UNORM;
    case F::bc7: return tex.srgb ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM;
    default: throw std::runtime_error("Unsupported cosmetic GPU format");
    }
}

inline Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> upload(ID3D11Device* device, const assets::Texture& tex,
                                                              std::size_t& bytes)
{
    std::vector<D3D11_SUBRESOURCE_DATA> source;
    source.reserve(tex.mips.size());
    for (const auto& m : tex.mips) {
        const auto pitch = tex.format == assets::TextureFormat::rgba8 ? std::size_t(m.width) * 4 :
            ((m.width + 3) / 4) * block_size(tex.format);
        source.push_back({m.bytes.data(), static_cast<UINT>(pitch), 0});
        bytes += m.bytes.size();
    }
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = tex.mips.front().width;
    desc.Height = tex.mips.front().height;
    desc.MipLevels = static_cast<UINT>(tex.mips.size());
    desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = format(tex);
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(device->CreateTexture2D(&desc, source.data(), texture.GetAddressOf())) ||
        FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, srv.GetAddressOf())))
        throw std::runtime_error("Could not create cosmetic texture");
    return srv;
}

} // namespace skin_material_detail

// Device-only immutable creation is safe on the asset worker. No context or
// GenerateMips, and all resources are released if any referenced map fails.
inline SkinMaterial make_skin_material(ID3D11Device* device, const assets::Pack& pack, const SkinMaterialSpec& spec)
{
    using namespace skin_material_detail;
    if (!device || (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED))
        throw std::runtime_error("Cosmetic material requires a multithreaded D3D11 device");
    SkinMaterial result;
    result.albedo = upload(device, prepare_map(pack, spec.albedo, Role::albedo, spec), result.bytes);
    result.normal = upload(device, prepare_map(pack, spec.normal, Role::normal, spec), result.bytes);
    result.orm = upload(device, prepare_map(pack, spec.orm, Role::orm, spec), result.bytes);
    return result;
}

} // namespace av::agents
