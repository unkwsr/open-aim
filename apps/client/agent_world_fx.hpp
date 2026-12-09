#pragma once

// agent-world-fx-v1: Reyna, Iso and Raze ability effects drawn in the 3D world of a drill round.
// Spec: team/freebuff-vfx-spec.md 2.1, 2.2, 2.3, 3.1, 3.2, 3.4, 4.1, 4.2, 4.3.
// port: original/app/site/local/reyna-display.mjs (soul orb, devour beam, screen tint)
// port: original/app/site/local/iso-display.mjs (shield orb, pop, timeout, timer bar)
// port: original/app/site/local/iso-bot-shield.mjs (shield on a bot)
// port: original/app/site/local/raze-vfx.mjs (satchel, blast, rocket trail, blast, cast ring)

#include "av/render/static_map.hpp"
#include "av/sim/abilities.hpp"
#include "av/sim/drill_round.hpp"
#include "raze_vfx.hpp"

#include <d3d11.h>
#include <DirectXMath.h>
#include <wrl/client.h>

#include <array>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace aimval {

class AgentWorldFx {
public:
    AgentWorldFx(ID3D11Device*, const std::filesystem::path& root);
    // Call right after ability_world_fx->draw (world pass, before the gun).
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&, double seconds,
              std::int64_t tick, const av::sim::AbilityState&,
              std::span<const av::sim::DrillBot> bots);
    void reset();

private:
    struct MeshConstants {
        float view_projection[16];
        float model[16];
        float tint[4];   // rgb, alpha
        float params[4]; // x time, y mode, z reveal, w boost
        float extra[4];  // x enemy tint, yzw camera eye
    };
    struct QuadConstants {
        float view_projection[16];
        float right[4];
        float up[4];
        float center_size[4]; // xyz center, w size (m)
        float tint[4];        // rgb, alpha
        float params[4];      // x spin, y mode, z frac, w sheet column
    };
    struct TrailConstants {
        float view_projection[16];
        float tint[4];
    };
    struct TrailVertex {
        float position[3];
        float uv[2];
        float color[4];
    };
    struct Texture {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        bool ready{};
    };
    struct Particle {
        DirectX::XMFLOAT3 position{}, velocity{};
        float age{}, life{};
        float size0{}, size1{};
        float tint[4]{};
        float spin{}, spin_rate{};
        float gravity{};
        int mode{};
        const Texture* texture{};
        float seed{};
        bool additive{};
    };
    struct LiveOrb {
        std::uint64_t id{};
        DirectX::XMFLOAT3 position{};
        double born{}, expire_at{};
    };
    struct OrbExit {
        LiveOrb orb;
        double at{};
        bool popped{};
        double life{};
    };
    // iso-shield-port-v1: iso-bot-shield.mjs makeShield / tickShield / breakBurst, positions relative to the feet.
    struct ShieldTri {
        float local[3]{}, velocity[3]{};
        double at{};
        float life{}, size{}, rot{}, rot_rate{};
    };
    struct BotShield {
        unsigned id{};
        double born{};
        std::array<float, 3> position{}; // feet (sim position + offset)
        double next_flower{};
        double next_tri{};
        std::vector<double> flowers;     // spawn times
        std::vector<ShieldTri> tris;
    };
    struct ShieldShard {
        float local[3]{}, velocity[3]{};
        float life{}, size{}, rot{};
    };
    struct BotBurst {
        std::array<float, 3> position{}; // feet
        double at{};
        float rise[4]{};                 // frame, rim .2 s, rim .4 s, flash
        std::vector<ShieldShard> shards;
    };
    struct ShieldMesh {
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertices, indices;
        unsigned count{};
    };
    struct TrailPoint {
        float position[3];
        float born{};
        float width{};
    };

    struct ReynaOrb {
        std::uint64_t id{};
        DirectX::XMFLOAT3 position{};
        double born{}, expire_at{};
    };
    struct ReynaOrbExit {
        ReynaOrb orb;
        double at{};
        bool to_hand{};
        double life{};
    };
    void draw_reyna(ID3D11DeviceContext*, const float* view_projection, const av::MapCamera&,
                    unsigned width, unsigned height, double seconds, std::int64_t tick,
                    const av::sim::AbilityState&);
    void draw_bot_shields(ID3D11DeviceContext*, const float* view_projection, const av::MapCamera&, double seconds,
                          std::span<const av::sim::DrillBot> bots);
    void draw_iso(ID3D11DeviceContext*, const float* view_projection, const av::MapCamera&,
                  unsigned width, unsigned height, double seconds, std::int64_t tick,
                  const av::sim::AbilityState&, std::span<const av::sim::DrillBot> bots);
    void draw_raze(ID3D11DeviceContext*, const float* view_projection, const av::MapCamera&,
                   double seconds, std::int64_t tick, const av::sim::AbilityState&);

    void bind_mesh(ID3D11DeviceContext*);
    void bind_quad(ID3D11DeviceContext*);
    void mesh(ID3D11DeviceContext*, const float* view_projection, const float* model,
              ID3D11Buffer* vertices, unsigned stride, ID3D11Buffer* indices,
              unsigned index_count, const float tint[4], int mode, float time, float reveal,
              float boost, const Texture* map, const Texture* map2, bool additive, bool depth,
              float enemy = 0.f);
    void quad(ID3D11DeviceContext*, const float* view_projection, const float center[3],
              const float right[3], const float up[3], float size, const float tint[4], int mode,
              float spin = 0.f, float frac = 1.f, float sheet = 0.f, const Texture* map = nullptr,
              const Texture* map2 = nullptr);
    void draw_particles(ID3D11DeviceContext*, const float* view_projection,
                        const av::MapCamera&, unsigned width, unsigned height);
    void spawn_blast(std::array<float, 3> position, bool armed, bool enemy);
    void spawn_rocket_blast(std::array<float, 3> position);
    float random();

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> mesh_vs_, quad_vs_, trail_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> mesh_ps_, quad_ps_, trail_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> mesh_layout_, trail_layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> sphere_, sphere_index_, capsule_, capsule_index_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> satchel_, satchel_index_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> reyna_orb_, reyna_orb_index_, reyna_disc_, reyna_disc_index_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> mesh_constants_, quad_constants_, trail_constants_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> trail_vertices_, trail_index_, reyna_beam_index_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> wrap_, clamp_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> no_cull_, back_cull_, front_cull_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> additive_, alpha_blend_, premul_blend_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_write_, depth_read_, depth_none_;
    unsigned sphere_count_{}, capsule_count_{}, satchel_count_{};
    unsigned reyna_orb_count_{}, reyna_disc_count_{};
    ShieldMesh shield_capsule_, shield_frame_, shield_bottom_, shield_hexa_, shield_pillar_;
    Texture orb_shapes_, orb_frame_, orb_glow_, frame_thin_, folding_, hexa_, triangle_, clouds_;
    Texture soft_cloud_, sharp_cloud_, core_boom_, flare_, wraith92_, spikes_, satchel_color_;
    Texture wraith90_; // raze-vfx.mjs:65-66 smoke noise (Wraith_4Xtile90_blur_Grayscale)
    Texture reyna_flare_;
    std::vector<ReynaOrb> reyna_orbs_;
    std::vector<ReynaOrbExit> reyna_exits_;
    std::vector<LiveOrb> orbs_;
    std::vector<OrbExit> exits_;
    std::vector<BotShield> shields_;
    std::vector<BotBurst> bot_bursts_;
    std::vector<Particle> particles_;
    std::unique_ptr<RazeVfx> raze_vfx_; // raze-vfx-v1: the web Raze particle player
    bool satchel_armed_{};
    std::deque<TrailPoint> rocket_trail_;
    std::vector<TrailVertex> trail_vertices_data_;
    std::uint64_t rocket_id_{};
    double rocket_born_{};
    std::int64_t satchel_boom_tick_{-1};
    std::int64_t rocket_boom_tick_{-1};
    double last_seconds_{-1};
    int rng_state_{777};
    std::array<float, 3> eye_{};
};

} // namespace aimval
