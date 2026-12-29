#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace av::assets {

// RGBA8 pixels in a form that Zstandard packs much better (see squeeze.cpp), or nothing where that doesn't help.
std::vector<std::uint8_t> squeeze(std::span<const std::uint8_t> pixels, unsigned width, unsigned height);
// Gives back exactly the pixels that went in, or throws.
void unsqueeze(std::span<const std::uint8_t> squeezed, unsigned width, unsigned height, std::span<std::uint8_t> pixels);

} // namespace av::assets
