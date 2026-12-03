#pragma once

#include "av/net/simulation.hpp"

namespace av::net {

struct AssetDigest {
    std::uintmax_t size;
    std::string sha256;
};

struct MapAsset {
    std::filesystem::path path;
    AssetDigest blob;
    std::optional<AssetDigest> windowsCheckout;
};

struct MapAssets {
    std::vector<MapAsset> terrain;
    std::array<MapAsset, roomCapacity> spawns;
};

[[nodiscard]] std::string_view map_asset_commit();
[[nodiscard]] std::optional<MapAssets> map_assets(std::string_view map);
[[nodiscard]] bool verified_asset(const std::filesystem::path& path, const AssetDigest& digest);
[[nodiscard]] MovementMap load_movement_map(const std::filesystem::path& root,
                                           const MapAssets& assets, bool duel = false);
[[nodiscard]] sim::MovementRules network_movement_rules();

} // namespace av::net
