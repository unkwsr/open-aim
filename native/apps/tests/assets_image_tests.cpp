#include "av/assets/image.hpp"

#include <basisu/encoder/basisu_gpu_texture.h>
#include <doctest/doctest.h>
#include <zstd.h>

#include <cstdlib>
#include <cstring>

namespace {

namespace assets = av::assets;

// Generated from two RGBA pixels with differing alpha values.
constexpr std::uint8_t packed_png[]{
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d,
    0x49, 0x48, 0x44, 0x52, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01,
    0x08, 0x06, 0x00, 0x00, 0x00, 0xf4, 0x22, 0x7f, 0x8a, 0x00, 0x00, 0x00,
    0x11, 0x49, 0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x10, 0x76, 0x7e, 0xcf,
    0xf0, 0x5b, 0x7e, 0x4d, 0x2c, 0x00, 0x0e, 0x0e, 0x03, 0x69, 0xc7, 0x03,
    0xb4, 0x0d, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42,
    0x60, 0x82
};

// Basis Universal 1.60, UASTC KTX2, mipmapped 4x4 image filled with (64, 128, 200).
constexpr std::uint8_t constant_ktx2[]{
    0xab, 0x4b, 0x54, 0x58, 0x20, 0x32, 0x30, 0xbb, 0x0d, 0x0a, 0x1a, 0x0a,
    0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00,
    0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00,
    0x98, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00, 0xc4, 0x00, 0x00, 0x00,
    0x24, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1a, 0x01, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x19, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x19, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xe8, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x19, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x10, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x02, 0x00, 0x28, 0x00, 0xa6, 0x01, 0x02, 0x00,
    0x03, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x7f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0xff, 0x1f, 0x00, 0x00, 0x00, 0x4b, 0x54, 0x58, 0x77,
    0x72, 0x69, 0x74, 0x65, 0x72, 0x00, 0x42, 0x61, 0x73, 0x69, 0x73, 0x20,
    0x55, 0x6e, 0x69, 0x76, 0x65, 0x72, 0x73, 0x61, 0x6c, 0x20, 0x31, 0x2e,
    0x36, 0x30, 0x00, 0x00, 0x28, 0xb5, 0x2f, 0xfd, 0x20, 0x10, 0x81, 0x00,
    0x00, 0x17, 0x08, 0x10, 0xf9, 0xbf, 0x26, 0xac, 0x02, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0xb5, 0x2f, 0xfd, 0x20, 0x10, 0x81,
    0x00, 0x00, 0x17, 0x08, 0x10, 0xf9, 0xbf, 0x26, 0xac, 0x02, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x28, 0xb5, 0x2f, 0xfd, 0x20, 0x10,
    0x81, 0x00, 0x00, 0x17, 0x08, 0x10, 0xf9, 0xbf, 0x26, 0xac, 0x02, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};

int bc4_first(const std::uint8_t* block)
{
    const int a = block[0];
    const int b = block[1];
    const int selector = block[2] & 7;
    if (selector == 0) {
        return a;
    }
    if (selector == 1) {
        return b;
    }
    if (a > b) {
        return ((8 - selector) * a + (selector - 1) * b) / 7;
    }
    if (selector == 6 || selector == 7) {
        return selector == 6 ? 0 : 255;
    }
    return ((6 - selector) * a + (selector - 1) * b) / 5;
}

}

TEST_CASE("packed PNG preserves all RGBA bytes including RGB at alpha zero")
{
    const auto bytes = std::as_bytes(std::span(packed_png));
    const auto texture = assets::decode_image(bytes, "packed.png",
                                              assets::ImageUsage::packed_lightmap);
    REQUIRE(texture.mips.size() == 1);
    CHECK(texture.format == assets::TextureFormat::rgba8);
    CHECK_FALSE(texture.srgb);
    CHECK(texture.mips[0].width == 2);
    CHECK(texture.mips[0].height == 1);
    CHECK(texture.mips[0].bytes ==
          std::vector<std::uint8_t>{19, 67, 239, 0, 251, 31, 172, 93});
}

TEST_CASE("Basis preserves mips and transcodes color, normal and red channels")
{
    const auto bytes = std::as_bytes(std::span(constant_ktx2));
    const auto color = assets::decode_ktx2(bytes, assets::ImageUsage::color);
    const auto normal = assets::decode_ktx2(bytes, assets::ImageUsage::normal);
    const auto red = assets::decode_ktx2(bytes, assets::ImageUsage::red);
    CHECK(color.format == assets::TextureFormat::bc7);
    CHECK(normal.format == assets::TextureFormat::bc5);
    CHECK(red.format == assets::TextureFormat::bc4);
    CHECK(color.srgb);
    CHECK_FALSE(normal.srgb);
    CHECK_FALSE(red.srgb);
    REQUIRE(color.mips.size() == 3);
    REQUIRE(normal.mips.size() == 3);
    REQUIRE(red.mips.size() == 3);
    for (std::uint32_t l = 0; l < 3; ++l) {
        CHECK(color.mips[l].width == (4u >> l));
        CHECK(color.mips[l].height == (4u >> l));
        CHECK(color.mips[l].bytes.size() == 16);
        REQUIRE(normal.mips[l].bytes.size() == 16);
        REQUIRE(red.mips[l].bytes.size() == 8);
        CHECK(bc4_first(normal.mips[l].bytes.data()) == doctest::Approx(64).epsilon(0.08));
        CHECK(bc4_first(normal.mips[l].bytes.data() + 8) == doctest::Approx(128).epsilon(0.08));
        CHECK(bc4_first(red.mips[l].bytes.data()) == doctest::Approx(64).epsilon(0.08));
    }
}

TEST_CASE("native BC7 KTX2 preserves Zstandard-wrapped GPU blocks")
{
    // Reuse the generated UASTC fixture's BC7 output as synthetic native texture data.
    const auto encoded = assets::decode_ktx2(std::as_bytes(std::span(constant_ktx2)),
                                              assets::ImageUsage::color);
    const auto& block = encoded.mips.front().bytes;
    std::vector<std::byte> compressed(ZSTD_compressBound(block.size()));
    const auto size = ZSTD_compress(compressed.data(), compressed.size(),
                                    block.data(), block.size(), 1);
    REQUIRE_FALSE(ZSTD_isError(size));

    constexpr std::size_t header_size = 80, index_size = 24, dfd_size = 44;
    constexpr std::size_t dfd_offset = header_size + index_size;
    constexpr std::size_t data_offset = dfd_offset + dfd_size;
    std::vector<std::byte> native(data_offset + size);
    // BC7 sRGB DFD, 4x4 block, 16 bytes per block, plus one 128-bit sample.
    const std::uint32_t dfd[]{44, 0, 0x00280002, 0x00020186, 0x00000303, 16, 0,
                              0x007f0000, 0, 0, UINT32_MAX};
    const std::uint32_t header[]{146, 1, 4, 4, 0, 0, 1, 1, 2,
                                 dfd_offset, dfd_size, 0, 0, 0, 0, 0, 0};
    const std::uint64_t index[]{data_offset, size, block.size()};
    std::memcpy(native.data(), constant_ktx2, 12);
    std::memcpy(native.data() + 12, header, sizeof(header));
    std::memcpy(native.data() + header_size, index, sizeof(index));
    std::memcpy(native.data() + dfd_offset, dfd, sizeof(dfd));
    std::memcpy(native.data() + data_offset, compressed.data(), size);

    const auto decoded = assets::decode_ktx2(native, assets::ImageUsage::color);
    CHECK(decoded.format == assets::TextureFormat::bc7);
    CHECK(decoded.srgb);
    REQUIRE(decoded.mips.size() == 1);
    CHECK(decoded.mips[0].bytes == block);
    native.pop_back();
    CHECK_THROWS_WITH((void)assets::decode_ktx2(native, assets::ImageUsage::color),
                      doctest::Contains("native BC7 KTX2 mip range"));
}

namespace {

std::vector<std::byte> build_native_ktx2(std::uint32_t vk_format, std::uint32_t width,
                                         std::uint32_t height,
                                         const std::vector<std::vector<std::uint8_t>>& mips)
{
    constexpr std::size_t header_size = 80;
    const std::size_t index_size = 24 * mips.size();
    const std::size_t data_offset = header_size + index_size;
    std::vector<std::vector<std::byte>> compressed(mips.size());
    std::vector<std::uint64_t> offsets(mips.size());
    std::size_t cursor = data_offset;
    for (std::size_t i = 0; i < mips.size(); ++i) {
        compressed[i].resize(ZSTD_compressBound(mips[i].size()));
        const auto size = ZSTD_compress(compressed[i].data(), compressed[i].size(),
                                        mips[i].data(), mips[i].size(), 1);
        REQUIRE_FALSE(ZSTD_isError(size));
        compressed[i].resize(size);
        offsets[i] = cursor;
        cursor += size;
    }

    std::vector<std::byte> out(cursor);
    const std::uint32_t header[]{
        vk_format, 1, width, height, 0, 0, 1,
        static_cast<std::uint32_t>(mips.size()), 2,
        0, 0, 0, 0, 0, 0, 0, 0};
    std::memcpy(out.data(), constant_ktx2, 12);
    std::memcpy(out.data() + 12, header, sizeof(header));
    for (std::size_t i = 0; i < mips.size(); ++i) {
        const std::uint64_t index[]{offsets[i], compressed[i].size(), mips[i].size()};
        std::memcpy(out.data() + header_size + i * 24, index, sizeof(index));
        std::memcpy(out.data() + offsets[i], compressed[i].data(), compressed[i].size());
    }
    return out;
}

std::vector<std::uint8_t> pattern_bytes(std::size_t count, std::uint8_t seed)
{
    std::vector<std::uint8_t> bytes(count);
    for (std::size_t i = 0; i < count; ++i) {
        bytes[i] = static_cast<std::uint8_t>(seed + i * 7);
    }
    return bytes;
}

}

TEST_CASE("native BC1 and BC3 KTX2 preserve mips, block bytes and sRGB usage")
{
    // BC1: 8 bytes per 4x4 block (8x8 -> 32 bytes, 4x4 -> 8 bytes).
    const std::vector<std::vector<std::uint8_t>> bc1_mips{
        pattern_bytes(32, 11),
        pattern_bytes(8, 53),
    };
    const auto bc1_srgb = build_native_ktx2(134, 8, 8, bc1_mips);
    const auto decoded_bc1 = assets::decode_ktx2(bc1_srgb, assets::ImageUsage::color);
    CHECK(decoded_bc1.format == assets::TextureFormat::bc1);
    CHECK(decoded_bc1.srgb);
    REQUIRE(decoded_bc1.mips.size() == 2);
    CHECK(decoded_bc1.mips[0].width == 8);
    CHECK(decoded_bc1.mips[0].height == 8);
    CHECK(decoded_bc1.mips[0].bytes == bc1_mips[0]);
    CHECK(decoded_bc1.mips[1].width == 4);
    CHECK(decoded_bc1.mips[1].height == 4);
    CHECK(decoded_bc1.mips[1].bytes == bc1_mips[1]);

    const auto bc1_unorm = build_native_ktx2(133, 8, 8, bc1_mips);
    CHECK_FALSE(assets::decode_ktx2(bc1_unorm, assets::ImageUsage::linear).srgb);

    auto bad_bc1 = build_native_ktx2(134, 8, 8, {pattern_bytes(32, 11), pattern_bytes(16, 53)});
    CHECK_THROWS_WITH((void)assets::decode_ktx2(bad_bc1, assets::ImageUsage::color),
                      doctest::Contains("native BC1 KTX2 mip range"));

    // BC3: 16 bytes per 4x4 block (8x8 -> 64 bytes, 4x4 -> 16 bytes).
    const std::vector<std::vector<std::uint8_t>> bc3_mips{
        pattern_bytes(64, 29),
        pattern_bytes(16, 97),
    };
    const auto bc3_srgb = build_native_ktx2(138, 8, 8, bc3_mips);
    const auto decoded_bc3 = assets::decode_ktx2(bc3_srgb, assets::ImageUsage::color);
    CHECK(decoded_bc3.format == assets::TextureFormat::bc3);
    CHECK(decoded_bc3.srgb);
    REQUIRE(decoded_bc3.mips.size() == 2);
    CHECK(decoded_bc3.mips[0].width == 8);
    CHECK(decoded_bc3.mips[0].height == 8);
    CHECK(decoded_bc3.mips[0].bytes == bc3_mips[0]);
    CHECK(decoded_bc3.mips[1].width == 4);
    CHECK(decoded_bc3.mips[1].height == 4);
    CHECK(decoded_bc3.mips[1].bytes == bc3_mips[1]);

    const auto bc3_unorm = build_native_ktx2(137, 8, 8, bc3_mips);
    CHECK_FALSE(assets::decode_ktx2(bc3_unorm, assets::ImageUsage::linear).srgb);

    auto bad_bc3 = build_native_ktx2(138, 8, 8, {pattern_bytes(64, 29), pattern_bytes(8, 97)});
    CHECK_THROWS_WITH((void)assets::decode_ktx2(bad_bc3, assets::ImageUsage::color),
                      doctest::Contains("native BC3 KTX2 mip range"));
}

TEST_CASE("smaller mips are the average of the pixels above, colors as light")
{
    namespace assets = av::assets;
    const auto make = [] { return assets::Texture{assets::TextureFormat::rgba8, true, {{4, 2, {
        0, 0, 0, 0, 255, 255, 255, 255, 10, 20, 30, 40, 10, 20, 30, 40,
        0, 0, 0, 0, 255, 255, 255, 255, 10, 20, 30, 40, 10, 20, 30, 41}}}}; };
    auto color = make(), plain = make();
    assets::build_mips(color, true);
    assets::build_mips(plain, false);
    REQUIRE(color.mips.size() == 3);
    CHECK(color.mips[1].bytes == std::vector<std::uint8_t>{188, 188, 188, 128, 10, 20, 30, 40});
    CHECK(plain.mips[1].bytes == std::vector<std::uint8_t>{128, 128, 128, 128, 10, 20, 30, 40});
    CHECK(color.mips[2].width == 1);
    CHECK_THROWS(assets::build_mips(color, true)); // has its mips already
}
