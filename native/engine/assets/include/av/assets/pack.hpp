#pragma once

#include "av/assets/scene.hpp"

#include <cstddef>
#include <span>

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
};

[[nodiscard]] std::vector<std::byte> read_asset_bytes(const std::filesystem::path& path);
[[nodiscard]] std::uint64_t hash_sources(std::span<const SourceFile> files);

// Existing packs are replaced only after the full new pack has been written.
void write_pack(const std::filesystem::path& path, const Pack& pack);
[[nodiscard]] Pack read_skin_pack(const std::filesystem::path& path);
[[nodiscard]] Pack read_pack(const std::filesystem::path& path);
// What several calls of shrink_pack share: the squeezed pictures and the unpacked base. Colors and levels of one skin have
// most of their pictures in common; keep one for all of them, a new one for the next skin.
class ShrinkCache {
public:
    ShrinkCache();
    ~ShrinkCache();
    struct Data;
    std::unique_ptr<Data> data;
};
// Writes any pack again as small as it gets, and only if it unpacks to exactly the same bytes. base: another color or
// level of the same skin, already shrunk without a base, in the same folder. Returns the new file size.
std::uint64_t shrink_pack(const std::filesystem::path& from, const std::filesystem::path& to,
                          const std::filesystem::path& base = {}, int level = 19, ShrinkCache* cache = nullptr);
[[nodiscard]] bool pack_is_current(const std::filesystem::path& path, std::uint64_t source_key);

}
