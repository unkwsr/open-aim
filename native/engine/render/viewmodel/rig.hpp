#pragma once

#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace av::vm {

struct Bone {
    glm::vec3 position{0};
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 scale{1};
};

using Pose = std::vector<Bone>;

struct Rig {
    std::vector<std::string> names;
    std::vector<int> parents;
    Pose bind;
    std::vector<glm::mat4> inverse;

    [[nodiscard]] int index(std::string_view name) const;
    [[nodiscard]] std::vector<glm::mat4> world(const Pose& pose) const;
};

struct Frames {
    std::size_t a{};
    std::size_t b{};
    float alpha{};
};

[[nodiscard]] Frames frames(float seconds, float duration, std::size_t count, bool loop);
[[nodiscard]] glm::quat quaternion(const glm::vec4& xyzw);
[[nodiscard]] std::span<const std::byte> section(const nlohmann::json& manifest,
    std::span<const std::byte> bytes, const std::string& key);

template <typename T>
std::vector<T> take(std::span<const std::byte>& bytes, std::size_t count)
{
    if (count > bytes.size() / sizeof(T)) {
        throw std::runtime_error("Truncated viewmodel data");
    }
    std::vector<T> values(count);
    if (count) {
        std::memcpy(values.data(), bytes.data(), count * sizeof(T));
        bytes = bytes.subspan(count * sizeof(T));
    }
    return values;
}

struct Clip {
    std::vector<int> bones;
    std::vector<float> values;
    // Montage clips exported by the knife pipeline store 16 bit samples and a separate
    // constant pose for bones that never move.
    std::vector<std::int16_t> shorts;
    std::vector<int> hold_bones;
    std::vector<float> hold_values;
    float t_scale{1};
    float q_scale{1};
    float duration{};
    float loop_start{-1};
    std::vector<std::array<float, 2>> time_map;
    std::size_t count{};
    std::size_t stride{7};
    bool int16{};

    void sample(float time, bool loop, Pose& pose) const;
};

[[nodiscard]] Rig read_rig(const nlohmann::json& spec);
[[nodiscard]] Clip read_clip(const nlohmann::json& spec, std::span<const std::byte> data,
                             const Rig& rig);
// port: app/site/next/js/DXHU7cEs.js:5 (tn) @91eb5be
[[nodiscard]] Clip read_montage_clip(const nlohmann::json& manifest,
    std::span<const std::byte> bytes, const std::string& key, const nlohmann::json& spec,
    const Rig& rig);
// Maps each bone in `target` by name onto `source` (-1 for extra hardware bones).
[[nodiscard]] std::vector<int> map_arm_bones(const Rig& target, const Rig& source);
// Transfers rotations and preserves translation tracks for matching bind offsets.
[[nodiscard]] Pose remap_arm_pose(const Rig& target, const Rig& source, const Pose& source_pose,
                                  std::span<const int> bone_map);

}
