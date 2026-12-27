#pragma once

#include "av/assets/pack.hpp"
#include <optional>
#include <string_view>

namespace av::assets::material_cache {

enum class Usage { viewmodel, equipment };
struct Identity {
    std::string id;
    std::uint64_t checksum{}, size{}, source_key{};
};

// Header identity matches the source checksum used by the existing agent cache.
// This is an identity check, not an authenticity certificate or a full source read.
[[nodiscard]] std::optional<Identity> source_identity(const std::filesystem::path&, Usage);
[[nodiscard]] std::string sha256_file(const std::filesystem::path&);
[[nodiscard]] std::string sha256_text(std::string_view);

// Opt-in via AIMVAL_TEXTURE_CACHE_ROOT. Every derived block is validated before publication.
// If the cache is absent/stale/corrupt, the original pack reader is used without changing files.
[[nodiscard]] Pack read(const std::filesystem::path& source, Usage);

// A mip chain may have been filtered in a different color space or not physically flipped.
// Prefer the original image instead of reinterpreting a lossy block in either case.
[[nodiscard]] const Texture& for_use(const Pack&, const PackedImage&, bool color, bool flip,bool supported=true);

}