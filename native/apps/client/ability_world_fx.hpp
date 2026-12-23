#pragma once

// ability-world-fx-v1: agent ability effects drawn in the 3D world of a drill round.
// Spec: team/freebuff-vfx-spec.md. First effect: Jett Cloudburst (ball, trail, smoke cloud).

#include "av/render/static_map.hpp"
#include "av/sim/abilities.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <deque>
#include <filesystem>

namespace aimval {

class AbilityWorldFx {
public:
    AbilityWorldFx(ID3D11Device*, const std::filesystem::path& root);
    // Call after the world (map, bots, blocks) and before the gun.
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&, double seconds,
              std::int64_t tick, const av::sim::AbilityState&, const av::sim::CloudburstRules&);
    void reset() { trail_.clear(); }
    av::sim::Vec3 ball_center() const { return ball_center_; }

private:
    struct SmokeConstants {
        float view_projection[16];
        float center_scale[4];  // xyz center, w radius
        float eye_time[4];      // xyz eye, w seconds
        float tele[4];          // x telegraph glow
    };
    struct SpriteConstants {
        float view_projection[16];
        float right[4];
        float up[4];
        float center_size[4];  // xyz center, w size (m)
        float opacity[4];      // x opacity, y 1 = gradient sprite, 0 = solid ball disc
    };
    void draw_cloudburst(ID3D11DeviceContext*, const float* view_projection,
                         const av::MapCamera&, double seconds, std::int64_t tick,
                         const av::sim::AbilityState&, const av::sim::CloudburstRules&);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> smoke_vs_, sprite_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> smoke_ps_, sprite_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> smoke_layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> sphere_vertices_, sphere_indices_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> smoke_constants_, sprite_constants_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> puff_, wind_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> wrap_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> no_cull_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> additive_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_write_, depth_read_;
    unsigned sphere_index_count_{};
    bool smoke_ready_{};
    // Ball trail (OkAdunfX.js Lw=16 sprites, one every MF=0.12 m).
    std::deque<std::array<float, 3>> trail_;
    std::int64_t flight_since_{-1};
    av::sim::Vec3 ball_center_{};
};

} // namespace aimval
