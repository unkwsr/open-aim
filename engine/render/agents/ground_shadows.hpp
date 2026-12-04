#pragma once

#include "agent_renderer.hpp"

#include <optional>
#include <vector>

namespace av::agents {

struct GroundShadowConfig {
    float contact_strength;
    float blob_diameter;
    float blob_opacity;
    float blob_soft_edge;
};

[[nodiscard]] GroundShadowConfig load_ground_shadows(const std::filesystem::path& path);

// Matches AgentShadowParams and AgentShadow in ground_shadow_shader.inc.
struct GroundShadowParams {
    std::array<float, 4> blob{};
    unsigned count{};
    unsigned mode{};
    float contact_strength{};
    float padding{};
};
static_assert(sizeof(GroundShadowParams) % 16 == 0);

class GroundShadows {
public:
    explicit GroundShadows(const std::filesystem::path& root);
    void prepare(ID3D11DeviceContext*, AgentShadowMode, std::span<const Instance>,
                 const std::array<float, 3>& eye);
    [[nodiscard]] GroundShadowParams parameters() const;
    [[nodiscard]] ID3D11ShaderResourceView* view() const { return srv_.Get(); }

private:
    struct Caster {
        std::array<float, 4> feet_scale;
    };
    std::optional<GroundShadowConfig> config_;
    GroundShadowParams parameters_{};
    std::vector<Caster> casters_;
    unsigned capacity_{};
    Microsoft::WRL::ComPtr<ID3D11Buffer> buffer_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
};

}
