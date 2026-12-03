#pragma once

#include "rig.hpp"

#include <optional>
#include <unordered_map>

namespace av::vm {

struct PackedClip {
    Clip tracks;
    std::vector<int> held_bones;
    std::vector<float> held;
    std::vector<int> scale_bones;
    std::vector<glm::vec3> scales;
    float rate{1};
    float blend_out{};
    bool loop{};
    bool local{};

    void sample(float seconds, Pose& pose) const;
};

[[nodiscard]] PackedClip read_packed_clip(const nlohmann::json& manifest,
    std::span<const std::byte> bytes, const std::string& key, const nlohmann::json& spec,
    const Rig& rig, bool default_loop);
void blend_pose(Pose& pose, const Pose& target, float weight);
void apply_delta(Pose& pose, const Pose& delta, const Rig& rig, float weight, bool local = false);
void apply_equip(Pose& pose, const PackedClip& clip, float seconds);

struct FpGraphState {
    float crouch_blend{};
    float move_blend{};
    float run_blend{};
    float jump_blend{};
    float jump_time{};
    float land_blend{};
    float land_time{};
    bool was_grounded{true};

    void update(float dt, float speed_mps, float run_speed_mps, bool grounded, float crouch_alpha);
};

class FpGraph {
public:
    FpGraph(const nlohmann::json& manifest, std::span<const std::byte> bytes, const Rig& rig,
            bool locomotion_only);
    [[nodiscard]] Pose clip(std::string_view name, float seconds) const;
    [[nodiscard]] Pose aim(std::string_view space, glm::vec2 input) const;
    // Locomotion additives, then the primary and secondary aim spaces. `secondary_input` defaults
    // to `aim_input` when absent; `secondary_alpha` weights the secondary space.
    void apply(Pose& pose, const Rig& rig, float seconds, float moving, float ads,
               glm::vec2 aim_input, const FpGraphState* state = nullptr,
               float loco_scale = 1.0f, std::optional<glm::vec2> secondary_input = {},
               float secondary_alpha = 1.0f) const;
    [[nodiscard]] bool has_fire() const { return clips_.contains(fire_); }
    // The graph's additive arms fire montage, weighted by its blend in and blend out.
    void apply_fire(Pose& pose, const Rig& rig, float seconds, float blend_in,
                    float blend_out) const;

private:
    nlohmann::json spaces_;
    nlohmann::json slots_;
    std::string fire_;
    std::unordered_map<std::string, PackedClip> clips_;
    std::size_t bones_{};
};

}
