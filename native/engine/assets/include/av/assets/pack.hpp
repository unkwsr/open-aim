#pragma once

#include "av/assets/scene.hpp"

#include <cstddef>
#include <span>
#include <memory>

namespace av::assets {

inline constexpr std::uint32_t pack_version = 1;

struct SourceFile {
    std::string name;
    std::filesystem::path path;
};

struct PackedBlob {
    // Layer-relative path, with forward slashes.
    std::string name;
    std::vector<std::byte> bytes;
};

struct PackedImage {
    std::string name;
    Texture texture;
};

struct Pack {
    std::uint64_t source_key{};
    Scene scene;
    std::vector<PackedBlob> blobs;
    std::vector<PackedImage> images;
    // Runtime-only provenance for derived material overlays; never serialized.
    std::filesystem::path cached_source;
    std::uint64_t cached_checksum{};
    mutable std::shared_ptr<const Pack> cached_fallback;
};

[[nodiscard]] std::vector<std::byte> read_asset_bytes(const std::filesystem::path& path);
[[nodiscard]] std::uint64_t hash_sources(std::span<const SourceFile> files);

// Existing packs are replaced only after the full new pack has been written.
void write_pack(const std::filesystem::path& path, const Pack& pack);
[[nodiscard]] Pack read_skin_pack(const std::filesystem::path& path);
[[nodiscard]] Pack read_pack(const std::filesystem::path& path);
// Match the exact checksummed archive opened for this read, not an earlier path lookup.
[[nodiscard]] Pack read_pack_checked(const std::filesystem::path& path, std::uint64_t source_key,
                                    std::uint64_t checksum);
[[nodiscard]] bool pack_is_current(const std::filesystem::path& path, std::uint64_t source_key);

}
