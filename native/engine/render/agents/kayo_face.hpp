#pragma once

#include "agent_data.hpp"

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace av::agents {

enum class FaceState : std::size_t {
    idle = 0,
    fire = 1,
    ads = 2,
    hit_react = 3,
    death = 4,
    ads_fire = 5,
};

struct FaceStateSpec {
    std::string atlas_path;
    unsigned columns{}, rows{};
    glm::vec3 color_a{}, color_b{};
    float pixel_blue{};
    bool visible{true};
    unsigned start_frame{};
    unsigned frame_count{1};
    float fps{12.f};
    bool loop{true};
    float hold_seconds{};
    float glitch_min{};
    float glitch_max{};
};

struct KayoFaceConfig {
    std::string atlas_path;
    std::string mesh_path;
    std::string pixel_mask_path;
    unsigned columns{8};
    unsigned rows{4};
    glm::vec2 visor_uv_seed{0.806f, 0.4165f};
    unsigned visor_triangles{67};
    unsigned visor_vertices{44};
    glm::vec3 sphere_center{0.f, -4.97f, 6.78f};
    float sphere_radius{9.35f};
    glm::vec2 face_arc{13.5f, 10.f};
    glm::vec2 face_center{0.f, 0.f};
    glm::vec3 local_offset{};
    glm::vec3 local_rotation_deg{};
    float emissive_gain{1.6f};
    float glitch_hz{10.f};
    float glitch_uv_scale{0.015f};
    bool has_ads_fire{};
    std::array<FaceStateSpec, 6> states{};

    [[nodiscard]] const FaceStateSpec& state(FaceState s) const noexcept
    {
        return states[static_cast<std::size_t>(s)];
    }
};

struct FaceRuntime {
    std::uint64_t born{};
    bool initialized{false};
    bool was_firing{false};
    bool was_hit{false};
    double fire_until{-1.0};
    double hit_until{-1.0};
    FaceState state{FaceState::idle};
    double state_start{0.0};
};

[[nodiscard]] std::optional<std::filesystem::path> find_kayo_face_file(
    const std::filesystem::path& start);
[[nodiscard]] std::optional<std::filesystem::path> find_kayo_face_atlas(
    const std::filesystem::path& start, const std::string& relative_path);
[[nodiscard]] KayoFaceConfig load_kayo_face_config(const std::filesystem::path& root);
[[nodiscard]] KayoFaceConfig read_kayo_face_config(const std::filesystem::path& file);

[[nodiscard]] FaceState step_face_state(FaceRuntime& runtime, const KayoFaceConfig& config,
                                        double seconds, std::uint64_t born, bool ads,
                                        bool firing, bool hit, bool dead) noexcept;

[[nodiscard]] unsigned face_frame_index(const FaceStateSpec& spec, double state_elapsed) noexcept;
[[nodiscard]] glm::vec2 face_frame_uv(unsigned frame, unsigned columns, unsigned rows) noexcept;
[[nodiscard]] glm::vec2 face_glitch_uv(const FaceStateSpec& spec, float glitch_hz,
                                         float glitch_uv_scale, double seconds,
                                         unsigned actor_id) noexcept;
[[nodiscard]] glm::mat4 face_local_transform(const KayoFaceConfig& config) noexcept;

struct VisorFace {
    std::vector<Vertex> vertices; // copies of the island vertices, uv replaced
    std::vector<std::uint16_t> indices; // remapped into vertices
};

[[nodiscard]] std::optional<VisorFace> build_visor_face(
    const Mesh& mesh, unsigned head_bone, const KayoFaceConfig& config);
[[nodiscard]] bool face_vfx_enabled(bool instance_flag) noexcept;

}
