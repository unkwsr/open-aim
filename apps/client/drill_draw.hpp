#pragma once

#include "av/render/static_map.hpp"
#include "av/sim/hitscan.hpp"
#include "agents/agent_renderer.hpp"
#include "drill_session.hpp"

namespace aimval {

class DrillDraw {
public:
    DrillDraw(ID3D11Device*, const std::filesystem::path& root);
    [[nodiscard]] bool has_agents() const { return agents_.available(); }
    void reset(std::string_view map) { agents_.reset(); agents_.set_map(map); }
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&,
              const av::MapEnvironment&, std::span<const av::sim::Triangle>,
              std::span<const av::sim::HitShape>, double seconds,
              std::span<const av::agents::Instance>,
              std::span<const DrillTracer>, std::span<const DrillDecal>,
              std::span<const av::sim::DrillFlashThrow>,
              const av::sim::FlashRules&, const av::sim::DrillBlind&);
    // Blind whiteout. Drawn after the gun and crosshair so the flash covers them.
    void draw_blind(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width,
                    unsigned height, const av::MapCamera&, av::sim::Vec3 source,
                    double amount);

private:
    void draw_geometry(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                       unsigned width, unsigned height, const av::MapCamera&, bool effects);
    struct Vertex {
        std::array<float, 3> position;
        std::array<float, 4> color;
    };
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    av::agents::Renderer agents_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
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
    unsigned vertex_capacity_{}, arena_width_{}, arena_height_{};
};

}
