#pragma once

#include "head_capsule.hpp"

#include "av/assets/pack.hpp"

#include <glm/gtc/quaternion.hpp>

#include <map>
#include <nlohmann/json.hpp>

namespace av::agents {

[[nodiscard]] std::filesystem::path find_packs(const std::filesystem::path& root);

constexpr unsigned max_bones = 128;

struct Vertex {
    glm::vec3 position, normal;
    glm::vec2 uv;
    std::array<std::uint8_t, 4> joints;
    glm::vec4 weights;
};

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;
    std::vector<glm::mat4> inverse_bind;
    assets::Texture albedo, orm;
};

struct Joint {
    glm::vec3 translation{};
    glm::quat rotation{1, 0, 0, 0};
};

struct Pose {
    std::array<Joint, max_bones> joints{};
    float ground{};
};

class Rig {
public:
    explicit Rig(const std::filesystem::path& file);
    [[nodiscard]] Mesh mesh(const std::filesystem::path& file) const;
    [[nodiscard]] std::vector<Mesh> weapon(const std::filesystem::path& file) const;
    [[nodiscard]] std::string clip(std::string_view motion, bool armed, bool ads) const;
    [[nodiscard]] Pose pose(std::string_view clip, double seconds, float crouch) const;
    [[nodiscard]] Pose blend(const Pose& from, Pose to, float amount) const;
    void matrices(const Pose& pose, std::span<glm::mat4> out) const;
    void align_head(const glm::mat4& model, std::span<glm::mat4> joints,
                    std::span<const HeadCapsule> volumes) const;
    [[nodiscard]] unsigned head() const { return head_; }

private:
    struct Track {
        std::vector<unsigned> moving;
        std::vector<Joint> frames;
    };
    struct Clip {
        unsigned frames;
        double duration;
        float ground;
        const std::vector<Joint>* base;
        const Track* track;
    };

    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;
    [[nodiscard]] Pose sample(const Clip&, double seconds) const;

    std::vector<int> parents_;
    std::vector<unsigned> animated_;
    Pose bind_;
    std::vector<glm::mat4> inverse_bind_;
    std::map<std::string, std::vector<Joint>, std::less<>> bases_;
    std::map<std::string, Track, std::less<>> tracks_;
    std::map<std::string, Clip, std::less<>> clips_;
    nlohmann::json fallback_;
    std::vector<std::byte> model_bytes_;
    unsigned head_{};
    unsigned weapon_bone_{};
    std::array<float, max_bones> head_correction_{};
};

// In actor space, +Z is forward and -X is right.
[[nodiscard]] glm::mat4 stage(glm::vec3 position, float yaw, float scale, float ground);
[[nodiscard]] std::string_view motion(std::string_view base, bool moving, bool running,
                                      std::string_view direction);
[[nodiscard]] std::string_view direction(glm::vec2 velocity, float yaw, std::string_view prior);

}
