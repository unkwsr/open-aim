#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <span>
#include <vector>

namespace av {

[[nodiscard]] std::vector<std::byte> read_bytes(const std::filesystem::path& path);

// Some openVaim 1.5.0 maps (aimrush1, aimrush2, fastreflex) write accessor bounds as
// [null, null, ...], which fastgltf rejects. Bounds are optional in glTF, so this drops only
// the min or max arrays that contain null and rebuilds the GLB. Returns nothing when the
// file is not a GLB or has no null bounds. Call it only after a normal parse fails.
[[nodiscard]] std::optional<std::vector<std::byte>> glb_without_null_bounds(
    std::span<const std::byte> glb);

}
