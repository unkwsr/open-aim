#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>

namespace av::assets {

inline constexpr auto no_index = std::numeric_limits<std::uint32_t>::max();

struct Vertex {
    std::array<float, 3> position{};
    std::array<float, 3> normal{};
    std::array<float, 4> tangent{};
    std::array<float, 2> uv0{};
    std::array<float, 2> uv1{};
    std::array<float, 4> color{1, 1, 1, 1};
};

struct Primitive {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::uint32_t material = no_index;
    // glTF primitive mode. Upstream map primitives use mode 4 (triangles).
    std::uint32_t mode = 4;
};

struct Mesh {
    std::string name;
    std::vector<Primitive> primitives;
};

struct Node {
    std::string name;
    std::uint32_t mesh = no_index;
    std::uint32_t parent = no_index;
    // Column-major glTF matrices. Positions stay in source space.
    std::array<float, 16> local{};
    std::array<float, 16> world{};
    std::string extras;
};

enum class AlphaMode : std::uint8_t { opaque, mask, blend };
enum class TextureFormat : std::uint8_t { rgba8, bc7, bc5, bc4, bc1, bc3 };

struct TextureMip {
    std::uint32_t width{};
    std::uint32_t height{};
    std::vector<std::uint8_t> bytes;
};

struct Texture {
    TextureFormat format = TextureFormat::rgba8;
    bool srgb = false;
    std::vector<TextureMip> mips;
};

struct TextureSlot {
    std::uint32_t texture = no_index;
    std::uint32_t uv_set{};
    std::array<float, 2> offset{};
    std::array<float, 2> scale{1, 1};
    float rotation{};
    // glTF sampler constants.
    std::uint32_t wrap_s = 10497;
    std::uint32_t wrap_t = 10497;
    std::uint32_t min_filter{};
    std::uint32_t mag_filter{};
};

struct Material {
    std::string name;
    std::array<float, 4> base_color{1, 1, 1, 1};
    std::array<float, 3> emissive{};
    float metallic = 1;
    float roughness = 1;
    float normal_scale = 1;
    float occlusion_strength = 1;
    float alpha_cutoff = 0.5f;
    AlphaMode alpha_mode = AlphaMode::opaque;
    bool double_sided = false;
    TextureSlot base_color_texture;
    TextureSlot normal_texture;
    TextureSlot metallic_roughness_texture;
    TextureSlot occlusion_texture;
    TextureSlot emissive_texture;
    std::string extras;
};

struct SceneCounts {
    std::uint64_t meshes{};
    std::uint64_t nodes{};
    std::uint64_t primitives{};
    std::uint64_t materials{};
    bool operator==(const SceneCounts&) const = default;
};

struct Scene {
    // Mesh, node and material vector offsets are their original glTF indices.
    std::vector<Mesh> meshes;
    std::vector<Node> nodes;
    std::vector<Material> materials;
    std::vector<Texture> textures;
    std::vector<std::uint32_t> roots;
    [[nodiscard]] SceneCounts counts() const;
};

// Throws std::runtime_error with the source path on decode errors.
[[nodiscard]] Scene load_glb(const std::filesystem::path& path);
[[nodiscard]] SceneCounts read_glb_counts(const std::filesystem::path& path);

}
