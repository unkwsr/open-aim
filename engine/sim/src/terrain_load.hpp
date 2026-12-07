#pragma once

#include "av/sim/collision.hpp"

#include <cstdint>
#include <memory>
#include <nlohmann/json_fwd.hpp>

namespace av::sim {

struct TerrainArt {
    std::vector<Triangle> triangles;
    std::vector<std::uint8_t> surfaces;
};

TerrainArt load_terrain_art(const std::filesystem::path& file, const nlohmann::json& doc);
std::shared_ptr<const TerrainArt> load_terrain_art_cached(
    const std::filesystem::path& file, const nlohmann::json& doc);
std::vector<Triangle> filter_terrain_art(std::span<const Triangle> pawn,
                                         std::vector<Triangle> art,
                                         std::span<const std::uint8_t> surfaces,
                                         double clearance, double margin);
std::vector<Triangle> filter_terrain_art_cached(
    const std::filesystem::path& file, const nlohmann::json& doc,
    std::span<const Triangle> pawn, double clearance, double margin);

}
