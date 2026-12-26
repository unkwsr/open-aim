#pragma once

#include "av/assets/scene.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace av::assets {

enum class ImageUsage { color, linear, normal, red, packed_lightmap };

// PNG, JPEG, WebP and AVIF return straight RGBA8. Packed lightmaps preserve
// sample bytes and reject AVIF encodings that cannot represent exact RGBA8.
[[nodiscard]] Texture decode_image(std::span<const std::byte> bytes, std::string_view name,
                                   ImageUsage usage);

// Keeps the authored mip chain for native BC1/BC3/BC7 and transcodes each Basis mip.
[[nodiscard]] Texture decode_ktx2(std::span<const std::byte> bytes, ImageUsage usage);

// Fills in the smaller mips of an RGBA8 picture with one level. Color pictures are averaged as light.
void build_mips(Texture& texture, bool color);
// The same without a copy of the picture: only the smaller levels.
[[nodiscard]] std::vector<TextureMip> smaller_mips(const TextureMip& picture, bool color);

}
