#include "av/assets/image.hpp"

#include <avif/avif.h>
#include <webp/decode.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include <stb_image.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <stdexcept>

namespace av::assets {
namespace {

using Bytes = std::span<const std::byte>;

TextureMip rgba8(std::uint32_t width, std::uint32_t height)
{
    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        throw std::runtime_error("invalid texture dimensions");
    }
    return {width, height, std::vector<std::uint8_t>(std::size_t{width} * height * 4)};
}

TextureMip decode_avif(Bytes bytes, bool packed)
{
    const std::unique_ptr<avifDecoder, decltype(&avifDecoderDestroy)> decoder(
        avifDecoderCreate(), avifDecoderDestroy);
    const std::unique_ptr<avifImage, decltype(&avifImageDestroy)> image(
        avifImageCreateEmpty(), avifImageDestroy);
    if (!decoder || !image) {
        throw std::runtime_error("cannot allocate AVIF decoder");
    }
    decoder->ignoreExif = AVIF_TRUE;
    decoder->ignoreXMP = AVIF_TRUE;
    const auto status = avifDecoderReadMemory(
        decoder.get(), image.get(), reinterpret_cast<const std::uint8_t*>(bytes.data()),
        bytes.size());
    if (status != AVIF_RESULT_OK) {
        throw std::runtime_error(avifResultToString(status));
    }

    auto mip = rgba8(image->width, image->height);
    if (packed) {
        if (image->depth != 8 || image->yuvFormat != AVIF_PIXEL_FORMAT_YUV444 ||
            image->yuvRange != AVIF_RANGE_FULL || image->alphaPremultiplied ||
            image->matrixCoefficients != AVIF_MATRIX_COEFFICIENTS_IDENTITY) {
            throw std::runtime_error("packed lightmap AVIF needs straight full-range RGB8");
        }
        for (std::size_t y = 0; y < mip.height; ++y) {
            for (std::size_t x = 0; x < mip.width; ++x) {
                auto* pixel = &mip.bytes[(y * mip.width + x) * 4];
                pixel[0] = image->yuvPlanes[2][y * image->yuvRowBytes[2] + x];
                pixel[1] = image->yuvPlanes[0][y * image->yuvRowBytes[0] + x];
                pixel[2] = image->yuvPlanes[1][y * image->yuvRowBytes[1] + x];
                pixel[3] = image->alphaPlane ? image->alphaPlane[y * image->alphaRowBytes + x]
                                            : 255;
            }
        }
    } else {
        // Legacy AVIFs require the codec's YUV-to-RGB matrix. No ICC or transfer
        // function is applied, and the output alpha is straight.
        avifRGBImage rgb;
        avifRGBImageSetDefaults(&rgb, image.get());
        rgb.depth = 8;
        rgb.format = AVIF_RGB_FORMAT_RGBA;
        rgb.alphaPremultiplied = AVIF_FALSE;
        rgb.pixels = mip.bytes.data();
        rgb.rowBytes = mip.width * 4;
        const auto converted = avifImageYUVToRGB(image.get(), &rgb);
        if (converted != AVIF_RESULT_OK) {
            throw std::runtime_error(avifResultToString(converted));
        }
    }
    return mip;
}

TextureMip decode_webp(Bytes bytes, bool packed)
{
    const auto* source = reinterpret_cast<const std::uint8_t*>(bytes.data());
    WebPBitstreamFeatures features{};
    if (WebPGetFeatures(source, bytes.size(), &features) != VP8_STATUS_OK ||
        (packed && features.format != 2)) {
        throw std::runtime_error("invalid WebP or lossy packed lightmap");
    }
    auto mip = rgba8(features.width, features.height);
    if (!WebPDecodeRGBAInto(source, bytes.size(), mip.bytes.data(), mip.bytes.size(),
                           static_cast<int>(mip.width * 4))) {
        throw std::runtime_error("WebP decode failed");
    }
    return mip;
}

TextureMip decode_stb(Bytes bytes, bool packed, bool png)
{
    if (bytes.size() > std::numeric_limits<int>::max() || (packed && !png)) {
        throw std::runtime_error("expected an 8-bit lossless lightmap image");
    }
    const auto* source = reinterpret_cast<const stbi_uc*>(bytes.data());
    const auto length = static_cast<int>(bytes.size());
    if (packed && stbi_is_16_bit_from_memory(source, length)) {
        throw std::runtime_error("expected an 8-bit packed PNG");
    }
    int width{}, height{}, channels{};
    if (!stbi_info_from_memory(source, length, &width, &height, &channels)) {
        throw std::runtime_error("invalid PNG or JPEG header");
    }
    auto mip = rgba8(width, height);
    const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(source, length, &width, &height, &channels, 4),
        stbi_image_free);
    if (!pixels || width != mip.width || height != mip.height) {
        throw std::runtime_error("PNG or JPEG decode failed");
    }
    std::copy_n(pixels.get(), mip.bytes.size(), mip.bytes.data());
    return mip;
}

}

Texture decode_image(Bytes bytes, std::string_view name, ImageUsage usage)
{
    const auto packed = usage == ImageUsage::packed_lightmap;
    Texture texture;
    texture.srgb = usage == ImageUsage::color;
    try {
        const std::string_view magic(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (name.ends_with(".avif") || name == "image/avif" ||
            (magic.size() >= 12 && magic.substr(4, 8) == "ftypavif")) {
            texture.mips.push_back(decode_avif(bytes, packed));
        } else if (name.ends_with(".webp") || name == "image/webp") {
            texture.mips.push_back(decode_webp(bytes, packed));
        } else {
            const bool png = name.ends_with(".png") || name == "image/png";
            texture.mips.push_back(decode_stb(bytes, packed, png));
        }
    } catch (const std::exception& error) {
        throw std::runtime_error(std::string(name) + ": " + error.what());
    }
    return texture;
}

}
