#pragma once

#include "av/render/static_map.hpp"
#include "av/sim/hitscan.hpp"
#include "agents/agent_renderer.hpp"
#include "agents/ground_shadows.hpp"
#include "src/ssao_targets.hpp"
#include "drill_session.hpp"

#include <unordered_map>

namespace aimval {

[[nodiscard]] av::sim::Vec3 tracer_world_start(
    const av::MapCamera& camera, float viewmodel_fov_degrees,
    const std::array<float, 3>& muzzle_view, const av::sim::Vec3& end);

class DrillDraw {
public:
    DrillDraw(ID3D11Device*, const std::filesystem::path& root);
    [[nodiscard]] bool has_agents() const { return agents_.available(); }
    void reset(std::string_view map)
    {
        agents_.reset();
        agents_.set_map(map);
        resolved_tracers_.clear();
    }
    void resolve_tracers(std::span<DrillTracer> tracers, const av::MapCamera& camera,
                         float viewmodel_fov_degrees,
                         const std::optional<std::array<float, 3>>& muzzle_view);
    const av::agents::GroundShadows& prepare_agent_shadows(
        ID3D11DeviceContext*, av::AgentShadowMode, std::span<const av::agents::Instance>,
        const av::MapCamera&);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&,
              const av::MapEnvironment&, std::span<const av::sim::Triangle>,
              std::span<const av::sim::HitShape>, double seconds,
              std::span<const av::agents::Instance>,
              std::span<const DrillTracer>, std::span<const DrillDecal>,
              std::span<const av::sim::DrillFlashThrow>,
              const av::sim::FlashRules&, const av::sim::DrillBlind&,
              std::span<const DrillHitBurst>, unsigned anisotropy = 1, bool ssao = true,
              bool map_shadows_bound = false);
    // Blind whiteout. Drawn after the gun and crosshair so the flash covers them.
    void draw_blind(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width,
                    unsigned height, const av::MapCamera&, av::sim::Vec3 source,
                    double amount);

private:
    void draw_geometry(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                       unsigned width, unsigned height, const av::MapCamera&, bool effects,
                       bool ssao = false);
    void draw_bursts(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                     unsigned width, unsigned height, const av::MapCamera&, double seconds,
                     std::span<const DrillHitBurst>);
    struct Vertex {
        std::array<float, 3> position;
        std::array<float, 4> color;
    };
    struct SpriteVertex {
        std::array<float, 3> position;
        std::array<float, 2> uv;
    };
    struct SpriteConstants {
        std::array<std::array<float, 4>, 4> camera;
        std::array<float, 4> uv;
    };
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    av::agents::Renderer agents_;
    av::agents::GroundShadows ground_shadows_;
    av::map_detail::SsaoTargets arena_ao_;
    unsigned arena_samples_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> ao_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ao_ps_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> flash_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> flash_ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> flash_constants_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> flash_blend_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> flash_depth_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> effect_blend_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> effect_depth_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices_, transform_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> arena_depth_;
    std::vector<Vertex> mesh_;
    std::unordered_map<std::uint64_t, av::sim::Vec3> resolved_tracers_;
    unsigned vertex_capacity_{}, arena_width_{}, arena_height_{};
    // Headshot impact atlas: upstream app/site/next/js/OkAdunfX.js:412-425 @ f74986c.
    Microsoft::WRL::ComPtr<ID3D11VertexShader> burst_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> burst_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> burst_layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> burst_vertices_, burst_constants_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> burst_sampler_;
    std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> burst_atlases_;
    std::vector<SpriteVertex> burst_mesh_;
    unsigned burst_capacity_{};
    unsigned burst_frames_{18}, burst_columns_{6}, burst_rows_{3};
    float burst_life_{.18f}, burst_size_{1.656f}, burst_contact_{.84375f}, burst_lift_{.025f};
};

}
