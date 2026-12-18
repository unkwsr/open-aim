#pragma once

#include "av/assets/pack.hpp"

namespace av::import {

// Version salt mixed into the map source key so changing the bake settings rebuilds packs.
inline constexpr std::uint32_t map_ao_version = 5;

// Bakes a low-frequency ambient occlusion atlas per lightmap atlas from short hemisphere rays
// against the map render geometry, for maps that ship a lightmap atlas. Adds one linear RGBA8
// image per atlas named after the irradiance atlas with an .ao.png suffix.
void bake_map_ao(assets::Pack& pack);

} // namespace av::import
