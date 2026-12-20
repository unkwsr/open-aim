#include "av/assets/image.hpp"

#include <basisu/transcoder/basisu_transcoder.h>
#include <basisu/transcoder/basisu_transcoder_uastc.h>
#include <zstd.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <mutex>
#include <stdexcept>

namespace av::assets {
namespace {

using Format = basist::transcoder_texture_format;
using Bytes = std::span<const std::byte>;

template <typename T>
T ktx_read(Bytes bytes, std::size_t offset)
{
    if (offset > bytes.size() || sizeof(T) > bytes.size() - offset) {
        throw std::runtime_error("truncated KTX2 header or mip index");
    }
    T result;
    std::memcpy(&result, bytes.data() + offset, sizeof(T));
    return result;
}

Texture unpack_native(Bytes bytes, const basist::ktx2_header& header, ImageUsage usage,
                      TextureFormat format, std::size_t block_bytes, const char* label)
{
    const std::uint32_t width = header.m_pixel_width;
    const std::uint32_t height = header.m_pixel_height;
    const std::uint32_t levels = header.m_level_count;
    const std::uint32_t compression = header.m_supercompression_scheme;
    if (!width || !height || width > 16384 || height > 16384 ||
        !levels || levels > std::bit_width(std::max(width, height)) ||
        header.m_type_size != 1 || header.m_face_count != 1 ||
        header.m_pixel_depth != 0 || header.m_layer_count != 0 ||
        (compression != basist::KTX2_SS_NONE && compression != basist::KTX2_SS_ZSTANDARD)) {
        throw std::runtime_error(std::string("unsupported native ") + label + " KTX2 layout");
    }

    Texture texture{format, usage == ImageUsage::color, {}};
    const auto index_end = sizeof(header) + sizeof(basist::ktx2_level_index) * levels;
    for (std::uint32_t level = 0; level < levels; ++level) {
        const auto index = ktx_read<basist::ktx2_level_index>(
            bytes, sizeof(header) + level * sizeof(basist::ktx2_level_index));
        const std::uint64_t offset = index.m_byte_offset;
        const std::uint64_t length = index.m_byte_length;
        TextureMip mip{std::max(1u, width >> level), std::max(1u, height >> level), {}};
        const auto size = std::size_t{(mip.width + 3) / 4} * ((mip.height + 3) / 4) * block_bytes;
        if (offset < index_end || offset > bytes.size() || length > bytes.size() - offset ||
            index.m_uncompressed_byte_length != size) {
            throw std::runtime_error(
                std::string("invalid native ") + label + " KTX2 mip range or size");
        }
        mip.bytes.resize(size);
        if (compression == basist::KTX2_SS_ZSTANDARD) {
            if (ZSTD_decompress(mip.bytes.data(), size, bytes.data() + offset, length) != size) {
                throw std::runtime_error(
                    std::string("native ") + label + " KTX2 mip Zstandard decode failed");
            }
        } else {
            if (length != size) {
                throw std::runtime_error(
                    std::string("invalid native ") + label + " KTX2 mip length");
            }
            std::memcpy(mip.bytes.data(), bytes.data() + offset, size);
        }
        texture.mips.push_back(std::move(mip));
    }
    return texture;
}

void encode_rgb_normal(basist::ktx2_transcoder& basis, TextureMip& mip, std::uint32_t level)
{
    const auto pixels = mip.width * mip.height;
    std::vector<std::uint8_t> rgba(std::size_t{pixels} * 4);
    if (!basis.transcode_image_level(level, 0, 0, rgba.data(), pixels, Format::cTFRGBA32)) {
        throw std::runtime_error("cannot decode KTX2 normal channels");
    }
    auto* output = mip.bytes.data();
    for (std::uint32_t y = 0; y < mip.height; y += 4) {
        for (std::uint32_t x = 0; x < mip.width; x += 4) {
            std::uint8_t block[32];
            for (std::uint32_t i = 0; i < 16; ++i) {
                const auto sy = std::min(y + i / 4, mip.height - 1);
                const auto sx = std::min(x + i % 4, mip.width - 1);
                const auto offset = (std::size_t{sy} * mip.width + sx) * 4;
                block[i * 2] = rgba[offset];
                block[i * 2 + 1] = rgba[offset + 1];
            }
            basist::encode_bc4(output, block, 2);
            basist::encode_bc4(output + 8, block + 1, 2);
            output += 16;
        }
    }
}

}

Texture decode_ktx2(Bytes bytes, ImageUsage usage)
{
    if (usage == ImageUsage::packed_lightmap || bytes.size() > UINT32_MAX) {
        throw std::runtime_error("invalid KTX2 usage or size");
    }
    const auto header = ktx_read<basist::ktx2_header>(bytes, 0);
    if (std::memcmp(header.m_identifier, basist::g_ktx2_file_identifier, 12) != 0) {
        throw std::runtime_error("invalid KTX2 signature");
    }
    // Upstream carries native BC1/BC3/BC7 alongside Basis data in its GLBs.
    constexpr std::uint32_t vk_bc1_rgba_unorm = 133;
    constexpr std::uint32_t vk_bc1_rgba_srgb = 134;
    constexpr std::uint32_t vk_bc3_unorm = 137;
    constexpr std::uint32_t vk_bc3_srgb = 138;
    constexpr std::uint32_t vk_bc7_unorm = 145;
    constexpr std::uint32_t vk_bc7_srgb = 146;
    // map-hd-textures-v1: game normal maps (tools/map/hd-map-textures.mjs) are BC5.
    constexpr std::uint32_t vk_bc5_unorm = 141;
    if (header.m_vk_format == vk_bc1_rgba_unorm || header.m_vk_format == vk_bc1_rgba_srgb) {
        return unpack_native(bytes, header, usage, TextureFormat::bc1, 8, "BC1");
    }
    if (header.m_vk_format == vk_bc3_unorm || header.m_vk_format == vk_bc3_srgb) {
        return unpack_native(bytes, header, usage, TextureFormat::bc3, 16, "BC3");
    }
    if (header.m_vk_format == vk_bc7_unorm || header.m_vk_format == vk_bc7_srgb) {
        return unpack_native(bytes, header, usage, TextureFormat::bc7, 16, "BC7");
    }
    if (header.m_vk_format == vk_bc5_unorm && usage == ImageUsage::normal) {
        return unpack_native(bytes, header, usage, TextureFormat::bc5, 16, "BC5");
    }

    static std::once_flag initialized;
    std::call_once(initialized, basist::basisu_transcoder_init);

    basist::ktx2_transcoder basis;
    if (!basis.init(bytes.data(), static_cast<std::uint32_t>(bytes.size())) ||
        basis.get_faces() != 1 || basis.get_layers() > 1 || !basis.is_ldr() ||
        basis.get_width() > 16384 || basis.get_height() > 16384 ||
        !basis.start_transcoding()) {
        throw std::runtime_error("invalid or unsupported 2D Basis KTX2");
    }

    Texture texture;
    texture.srgb = usage == ImageUsage::color;
    auto format = Format::cTFBC7_RGBA;
    texture.format = TextureFormat::bc7;
    if (usage == ImageUsage::normal) {
        format = Format::cTFBC5_RG;
        texture.format = TextureFormat::bc5;
    } else if (usage == ImageUsage::red) {
        format = Format::cTFBC4_R;
        texture.format = TextureFormat::bc4;
    }

    // Basis 1.60 BC5 always reads R and the alpha plane. For RGB/RG input,
    // decode the channels explicitly before compressing them into BC5.
    const bool green_in_alpha = basis.is_etc1s()
        ? basis.get_dfd_channel_id1() == basist::KTX2_DF_CHANNEL_ETC1S_GGG
        : basis.get_dfd_channel_id0() == basist::KTX2_DF_CHANNEL_UASTC_RRRG;
    const bool rgb_normal = usage == ImageUsage::normal && !green_in_alpha;
    for (std::uint32_t level = 0; level < basis.get_levels(); ++level) {
        basist::ktx2_image_level_info info{};
        if (!basis.get_image_level_info(info, level, 0, 0)) {
            throw std::runtime_error("invalid KTX2 mip");
        }
        TextureMip mip{info.m_orig_width, info.m_orig_height, {}};
        mip.bytes.resize(std::size_t{info.m_total_blocks} *
                         basist::basis_get_bytes_per_block_or_pixel(format));
        if (rgb_normal) {
            encode_rgb_normal(basis, mip, level);
        } else if (!basis.transcode_image_level(level, 0, 0, mip.bytes.data(),
                                                info.m_total_blocks, format)) {
            throw std::runtime_error("KTX2 mip transcode failed");
        }
        texture.mips.push_back(std::move(mip));
    }
    return texture;
}

}
