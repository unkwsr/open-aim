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

// Carries the visible local pose across a repeated inspect; a first press uses the clip as authored.
class InspectRestart {
public:
    bool begin(std::int64_t tick, bool reset);
    void finish(Pose& arms, Pose& prop, float elapsed, float blend_in);

private:
    std::int64_t previous_tick_{-1};
    bool restarting_{};
    Pose shown_arms_, shown_prop_, from_arms_, from_prop_;
};

struct FpGraphState {
    float crouch_blend{};
    float move_blend{};
    float run_blend{};
    float jump_blend{};
    float jump_time{};
    float land_blend{};
    float land_time{};
    bool was_grounded{true};

    [[nodiscard]] float begin_frame(float seconds, float previous, float equip_age);
    void update(float dt, float speed_mps, float run_speed_mps, bool grounded, float crouch_alpha);
};

// For clips without a full movement graph. One phase across gaits, even when
// the walk and run animations have different lengths.
struct StrideCycle {
    float phase{}, weight{};
    void advance(float dt, float movement, float run, float crouch, float walk_seconds,
                 float run_seconds, bool ground_locomotion);
};

// Stock imports carry absolute local walk/run tracks when no graph is available.
// The clip objects live in the owning viewmodel's clip map.
class StockStride {
public:
    StockStride(const Clip& walk, const Clip& run, const Pose& rest);
    float seconds(bool run) const { return (run ? run_ : walk_).clip.duration; }
    void apply(Pose& pose, const StrideCycle& cycle, float run);
private:
    struct Track {
        const Clip& clip;
        Pose first, now;
    };
    Track walk_, run_;
};

class MeleeStride {
public:
    MeleeStride(const nlohmann::json& manifest, std::span<const std::byte> bytes, const Rig& rig);
    [[nodiscard]] float seconds(bool run) const noexcept;
    void apply(Pose& pose, const Rig& rig, const StrideCycle& cycle, float run);
private:
    struct Track {
        PackedClip clip;
        std::vector<std::uint8_t> tracked;
    };
    Track walk_, run_;
    Pose delta_, other_;
    std::vector<glm::quat> base_world_, result_world_;
    void sample(Pose& pose, const Rig& rig, const Track& track, float phase, float weight);
};

class AirCurve {
public:
    explicit AirCurve(const nlohmann::json& curve);
    // Rigid anchor motion in skeleton cm applied to BOTH hands and the complete held model.
    [[nodiscard]] glm::mat4 sample(float seconds, float weight, glm::vec3 pivot) const noexcept;
private:
    struct Key { glm::vec3 offset; glm::quat rotation; };
    std::vector<Key> keys_;
    float hz_{};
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
