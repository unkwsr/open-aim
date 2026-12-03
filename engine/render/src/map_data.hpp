#pragma once

#include "av/render/static_map.hpp"
#include "av/assets/pack.hpp"

#include <DirectXCollision.h>
#include <nlohmann/json.hpp>

namespace av::map_detail {

using nlohmann::json;
using namespace DirectX;

struct Atlas {
    const assets::Texture* irradiance{};
    const assets::Texture* sh{};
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
[[nodiscard]] Geometry build_geometry(const assets::Scene& scene, const json& metadata,
                                      const json& pvs, bool remove_details = true);
[[nodiscard]] Lighting read_lighting(const json& metadata);
[[nodiscard]] float srgb_to_linear(float value);

}
