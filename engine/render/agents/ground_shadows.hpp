#pragma once

#include "agent_renderer.hpp"

#include <optional>
#include <vector>

namespace av::agents {

struct ShadowCapsule {
    float center_height;
    float lateral_offset;
    float radius;
    float half_height;
};

struct GroundShadowConfig {
    std::array<ShadowCapsule, 4> capsules;
    float source_angle_degrees;
    std::array<float, 4> capsule_tuning;
    float contact_strength;
    float blob_diameter;
    float blob_opacity;
    float blob_soft_edge;
};

[[nodiscard]] GroundShadowConfig load_ground_shadows(const std::filesystem::path& path);

// Matches AgentShadowParams and AgentShadow in ground_shadow_shader.inc.
struct GroundShadowParams {
    std::array<ShadowCapsule, 4> capsules{};
    std::array<float, 4> blob{};
    std::array<float, 4> light{};
    std::array<float, 4> capsule_tuning{};
    unsigned count{};
    unsigned mode{};
    float source_angle_tan{};
    float contact_strength{};
};

class GroundShadows {
public:
    explicit GroundShadows(const std::filesystem::path& root);
    void prepare(ID3D11DeviceContext*, AgentShadowMode, std::span<const Instance>,
                 const std::array<float, 3>& eye);
    [[nodiscard]] GroundShadowParams parameters(float x, float y, float z) const;
    [[nodiscard]] ID3D11ShaderResourceView* view() const { return srv_.Get(); }

private:
    struct Caster {
        std::array<float, 4> feet_scale;
        std::array<float, 4> right_height;
    };
    std::optional<GroundShadowConfig> config_;
    GroundShadowParams parameters_{};
    std::vector<Caster> casters_;
    unsigned capacity_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
};

}
