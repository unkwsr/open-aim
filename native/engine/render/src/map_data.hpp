#pragma once

#include "av/render/static_map.hpp"
#include "av/assets/pack.hpp"

#include <DirectXCollision.h>
#include <nlohmann/json.hpp>

namespace av::map_detail {

using nlohmann::json;
using namespace DirectX;

// Set by the importer AO bake. Upstream (b2edd4b3) also swaps duplicate surfaces onto finer
// charts when it is set; this engine does not, in the bake or the renderer, so both agree.
inline constexpr auto duplicate_lightmap_charts = "duplicateLightmapCharts";

struct Atlas {
    const assets::Texture* irradiance{};
    const assets::Texture* sh{};
    // baked-map-ao-v1 (xBambooz/aimval 7f6bb0de..b8ffa8e4): offline atlas with ambient
    // occlusion in red and sun visibility in alpha, baked by aimval_import.
    const assets::Texture* ao{};
    float k{};
    float range{};
    float l0{};
    bool packed{};
};

struct Batch {
    BoundingBox box;
    unsigned material{};
    int atlas{-1};
    unsigned start{};
    unsigned count{};
    std::vector<unsigned> pvs_bits;
    std::string label;
    // object-pvs-native-v1: each merged map object's index range in this batch and its bit in
    // node in Geometry::object_sets (-1 = not in the bake, always drawn). Empty without data.
    struct ObjectRange {
        unsigned start{};
        unsigned count{};
        int object{-1};
    };
    std::vector<ObjectRange> objects;
};

struct Geometry {
    struct Vertex {
        assets::Vertex surface;
        std::array<float, 2> light_uv;
    };
    std::vector<Vertex> vertices;
    std::vector<unsigned> indices;
    std::vector<Batch> batches;
    // Baked PVS batch names that match no merged draw group. Upstream turns PVS off when any
    // name is missing, so a non-zero count here means culling is not trustworthy.
    unsigned pvs_unmatched{};
    unsigned pvs_total{};
    // object-pvs-native-v1: merged objects, and how many found their baked object.
    unsigned objects_total{};
    unsigned objects_matched{};
    // Baked object bits of each map node (all its "~n" parts).
    std::vector<std::vector<int>> object_sets;
};

struct Light {
    std::array<float, 3> position{};
    float radius{};
    std::array<float, 3> color{};
    float intensity{};
    std::array<float, 3> direction{};
    float outer{-1};
    float inner{};
    bool spot{};
};

struct Lighting {
    Light sun;
    // baked-sun-v1 (xBambooz/aimval 640854ca): a Static sun is already in the lightmap
    // irradiance with its shadows, so the shader must not add it again. Missing mobility = Static.
    bool sun_static{};
    bool bake_sun_shadows{};
    Light sky;
    std::vector<Light> locals;
    std::array<float, 3> fog_color{};
    float fog_density{};
    float fog_start{};
    float fog_opacity{};
};

[[nodiscard]] json map_json(const assets::Pack& pack, const std::string& name);
[[nodiscard]] const assets::Texture* find_image(const assets::Pack& pack, const std::string& name);
[[nodiscard]] std::vector<Atlas> read_atlases(const assets::Pack& pack, const json& metadata);
// sunset-blotch-v1 (xBambooz/aimval e5948cfd): the packed lightmap previews keep each chart at one eighth of
// the authored resolution with single texel shadow detail; filtering inside each chart's own rectangle removes
// that aliasing (Sunset B black blotches) before upload without bleeding between packed charts.
[[nodiscard]] assets::Texture prefilter_lightmap_charts(const assets::Texture& source,
                                                        const json& metadata, int atlas,
                                                        bool srgb, int max_radius = 3);
[[nodiscard]] Geometry build_geometry(const assets::Scene& scene, const json& metadata,
                                      const json& pvs, bool remove_details = true,
                                      const json* object_pvs = nullptr);
[[nodiscard]] Lighting read_lighting(const json& metadata);
[[nodiscard]] float srgb_to_linear(float value);

}
