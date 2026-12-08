#pragma once

#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/sim/studio.hpp"

#include <filesystem>
#include <array>
#include <string>
#include <string_view>

namespace aimval {

// The Creator's 2D map backdrop. For the eleven game maps this is the packed
// minimap picture, composited over the editor paper and written as a PNG that
// RmlUi loads through /ui/creator/. For the empty range there is no picture and
// the editor draws the arena rectangle instead.
struct CreatorMap {
    bool image = false;
    std::string source; // /ui/creator/<map>.png for RmlUi
    // World (x, z) to picture (u, v) in 0..1, from <map>.minimap.json.
    double scale_u = 1.0;
    double offset_u = 0.0;
    double scale_v = 1.0;
    double offset_v = 0.0;
    double x0 = -20.0;
    double x1 = 20.0;
    double z0 = -20.0;
    double z1 = 20.0;
    std::uint32_t image_width = 0;
    std::uint32_t image_height = 0;
    std::string note;
};

[[nodiscard]] std::filesystem::path creator_folder();
[[nodiscard]] CreatorMap load_creator_map(const std::filesystem::path& data, std::string_view map_id);
[[nodiscard]] std::filesystem::path creator_map_pack(const std::filesystem::path& data,
    std::string_view map_id);
[[nodiscard]] std::string creator_map_image(const std::filesystem::path& data, std::string_view map_id);
[[nodiscard]] std::array<double, 4> creator_map_fit(double stage_width, double stage_height,
    double world_width, double world_depth);
[[nodiscard]] nlohmann::json export_creator_scenario(const av::FileLayers& layers,
    const av::sim::StudioDrill& drill);

// The backdrop encoder and its staleness check, exposed for the Creator tests:
// a real PNG that is rewritten when the map pack is newer or the file is not a
// PNG (older builds wrote BMP bytes under the .png name).
bool write_creator_map_png(const std::filesystem::path& path, const av::assets::Texture& texture);
[[nodiscard]] bool creator_map_png_current(const std::filesystem::path& png,
    const std::filesystem::path& pack);

} // namespace aimval
