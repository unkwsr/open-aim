#pragma once

#include "flash_fx.hpp"

#include "av/render/static_map.hpp"
#include "av/sim/hitscan.hpp"
#include "agents/agent_renderer.hpp"
#include "src/ssao_targets.hpp"
#include "drill_session.hpp"
#include "impact_emitters.hpp"

#include <array>
#include <map>
#include <optional>
#include <unordered_map>

namespace aimval {

struct CloudburstVisual {
    av::sim::Vec3 position{};
    double radius = 0, age = 0, telegraph = 0;
    bool ball = false;
};

[[nodiscard]] av::sim::Vec3 tracer_world_start(
    const av::MapCamera& camera, float viewmodel_fov_degrees,
    const std::array<float, 3>& muzzle_view, const av::sim::Vec3& end);

class DrillDraw {
public:
    DrillDraw(ID3D11Device*, const std::filesystem::path& root);
    [[nodiscard]] bool has_agents() const { return agents_.available(); }
    [[nodiscard]] av::agents::Renderer& agents() { return agents_; }
    // iso-arena-native-v1: the depth buffer draw_opaque() used when it was given none (Studio drills).
    [[nodiscard]] ID3D11DepthStencilView* depth_view() const { return arena_depth_.Get(); }
    void reset(std::string_view map)
    {
        agents_.reset();
        agents_.set_map(map);
        resolved_tracers_.clear();
        cloud_trail_.clear();
        clear_blood_emitters();
    }
    // Tracers with a shooter agent start at that agent's third-person muzzle.
    void resolve_tracers(std::span<DrillTracer> tracers, const av::MapCamera& camera,
                         float viewmodel_fov_degrees,
                         const std::optional<std::array<float, 3>>& muzzle_view,
                         std::span<const std::optional<std::array<float, 3>>> knife_views = {});
    // Poses of the actors that can be hit this frame, so their blood follows them.
    void set_blood_anchors(std::span<const BloodAnchorPose> poses)
    {
        blood_anchors_.assign(poses.begin(), poses.end());
    }
    void draw_opaque(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&,
              const av::MapEnvironment&, std::span<const av::sim::Triangle>,
              std::span<const av::sim::HitShape>, double seconds,
              std::span<const av::agents::Instance>, unsigned anisotropy = 1, bool ssao = true,
              bool target_pulse = true, std::optional<av::sim::Vec3> ball_color = std::nullopt,
              std::span<const std::optional<BlockSurface>> block_colors = {},
              // bot-render-pose-v1: clock for agent animation (render time). Negative = `seconds`.
              double agent_seconds = -1,
              std::span<const CrateOccluder> crate_occluders = {},
              const StudioLight* studio_light = nullptr,
              std::span<const std::optional<av::sim::Vec3>> shape_colors = {},
              av::MapGpuProfiler* profiler = nullptr);
    // Run after map transparency, using the same depth as draw_opaque.
    void draw_effects(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const av::MapCamera&, double seconds,
              std::span<const DrillTracer>, std::span<const DrillDecal>,
              std::span<const av::sim::DrillFlashThrow>,
              const av::sim::FlashRules&, std::span<const DrillHitBurst>,
              std::span<const DrillBloodImpact> blood_impacts = {},
              std::uint64_t effects_epoch = 0,
              std::span<const HeadWallLine> head_wall_lines = {}, double player_floor = 0,
              std::span<const CloudburstVisual> clouds = {}, double flash_seconds = -1,
              av::MapGpuProfiler* profiler = nullptr);
    // Blind whiteout. Drawn after the gun and crosshair so the flash covers them.
    // `now` is the round clock, `age` the time since the pop, `seconds` the blind length.
    // port: app/site/next/js/Bhns2eNL.js
    void draw_blind(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width,
                    unsigned height, const av::MapCamera&, av::sim::Vec3 source,
                    double now, double age, double seconds,
                    std::string_view flash_look = "full", float flash_soft_luma = 0.4f,
                    std::string_view flash_agent = "");
    // flash-fx-v1: phoenix flash particles (web Em.render), after the world and the gun.
    void draw_flash_particles(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                              unsigned width, unsigned height, const av::MapCamera& camera,
                              double now, std::span<const av::sim::DrillFlashThrow> throws,
                              const av::sim::FlashRules& rules, bool nearsight,
                              const FlashFx::Blocked& blocked)
    {
        if (flash_fx_) {
            flash_fx_->draw_particles(context, target, width, height, camera, now, throws, rules,
                                      nearsight, blocked);
        }
    }
    [[nodiscard]] std::size_t blood_live_count() const;

private:
    void vertex(const av::sim::Vec3& p, const av::sim::Vec3& color, float alpha = 1.f);
    void draw_geometry(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                       unsigned width, unsigned height, const av::MapCamera&, bool effects,
                       bool ssao = false);
    void draw_impact_sprites(ID3D11DeviceContext*, ID3D11RenderTargetView*,
                             ID3D11DepthStencilView*, unsigned width, unsigned height,
                             const av::MapCamera&, double seconds, std::span<const DrillDecal>,
                             std::span<const DrillHitBurst>);
    void clear_blood_emitters();
    void update_blood_emitters(double seconds, const av::MapCamera&,
                               std::span<const DrillBloodImpact>, std::uint64_t effects_epoch);
    void draw_blood_emitters(ID3D11DeviceContext*, ID3D11RenderTargetView*,
                             ID3D11DepthStencilView*, unsigned width, unsigned height,
                             const av::MapCamera&);
    void draw_clouds(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                     unsigned, unsigned, const av::MapCamera&, std::span<const CloudburstVisual>);
    struct Vertex {
        std::array<float, 3> position;
        std::array<float, 4> color;
        // studio-surface-native-v1: rgb seam color, w tile size in m (0 flat, < 0 squares).
        std::array<float, 4> surface{};
        // studio-industrial-native-v1: xyz position in the block (m), w style; xyz half size,
        // w 1 = Studio-lit block (studio-light-native-v1).
        std::array<float, 4> local{};
        std::array<float, 4> half{};
    };
    struct SpriteVertex {
        std::array<float, 3> position;
        std::array<float, 2> uv;
        float opacity{1.f};
    };
    struct SpriteConstants {
        std::array<std::array<float, 4>, 4> camera;
        std::array<float, 4> uv;
        std::array<float, 4> tint{1, 1, 1, 0};
        std::array<float, 4> hs{};
    };
    struct EmitterBatchVertex {
        float corner[2];
        float c[3];
        float ax[3];
        float ay[3];
        float p[4];
        float g[4];
        float k[4];
        float t[4];
        float x[2];
    };
    struct EmitterConstants {
        std::array<std::array<float, 4>, 4> view_projection;
    };
    struct EmitterBatchSet {
        std::optional<ImpactEmitters> sim;
        std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, ImpactEmitters::NT> textures;
        Microsoft::WRL::ComPtr<ID3D11Buffer> vertex_buffer;
        std::vector<EmitterBatchVertex> cpu_vertices;
    };
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    av::agents::Renderer agents_;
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
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> flash_glow_;
    std::unique_ptr<FlashFx> flash_fx_;
    double blind_key_{-1};
    float blind_src_x_{.5f}, blind_src_y_{.5f}, blind_in_front_{};
    Microsoft::WRL::ComPtr<ID3D11SamplerState> flash_sampler_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> decal_raster_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> decal_texture_;
    // melee-hits-v1: aim-impact/knife/slash-a, slash-b, stab.
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 3> knife_textures_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> effect_blend_;
    // tracer1p-v1: Original tracer beams, tone mapped on the CPU and blended premultiplied
    // (the web's tone pass: One, OneMinusSrcAlpha), drawn after the other effects.
    Microsoft::WRL::ComPtr<ID3D11BlendState> beam_blend_;
    std::vector<Vertex> beam_mesh_;
    std::size_t beam_begin_ = static_cast<std::size_t>(-1);
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> effect_depth_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices_, transform_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> cloud_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> cloud_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> cloud_layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> cloud_vertices_, cloud_constants_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> cloud_sampler_;
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 2> cloud_textures_;
    unsigned cloud_vertex_count_{};
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> arena_depth_;
    std::vector<Vertex> mesh_;
    // studio-crates-native-v1: CRATE and WALL label textures, label sampler, contact boxes.
    std::array<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>, 2> crate_labels_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> crate_sampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> crate_constants_, crate_boxes_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> crate_box_view_;
    std::vector<CrateOccluder> crate_uploaded_;
    // studio-light-native-v1: Studio sun light constants and the block shadow map.
    Microsoft::WRL::ComPtr<ID3D11Buffer> light_constants_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> shadow_vs_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> shadow_dsv_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shadow_srv_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> shadow_sampler_;
    const StudioLight* studio_light_ = nullptr;
    std::size_t shadow_vertices_ = 0;
    std::vector<std::array<float, 3>> shadow_key_;
    bool shadow_ready_ = false;
    unsigned crate_count_ = 0;
    std::unordered_map<std::uint64_t, av::sim::Vec3> resolved_tracers_;
    std::vector<av::sim::Vec3> cloud_trail_;
    unsigned vertex_capacity_{}, arena_width_{}, arena_height_{};
    // Headshot impact atlas: upstream app/site/next/js/OkAdunfX.js:412-425 @ f74986c.
    Microsoft::WRL::ComPtr<ID3D11VertexShader> burst_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> burst_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> burst_layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> burst_vertices_, burst_constants_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> burst_sampler_;
    std::vector<Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>> burst_atlases_;
    std::vector<bool> burst_warm_;
    std::vector<SpriteVertex> burst_mesh_;
    unsigned burst_capacity_{};
    unsigned burst_frames_{18}, burst_columns_{6}, burst_rows_{3};
    float burst_life_{.18f}, burst_size_{1.656f}, burst_contact_{.84375f}, burst_lift_{.025f};
    // Batched VALORANT blood impact emitters (openVaim 1.5.0 valHeadshotRenderer).
    Microsoft::WRL::ComPtr<ID3D11VertexShader> emitter_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> emitter_ps_;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> emitter_layout_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> emitter_indices_, emitter_constants_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> emitter_blend_;
    EmitterBatchSet blood_headshot_, blood_body_, blood_leg_;
    bool fx_logged_{};
    EmitterBatchSet blood_fx_; // headshot-fx-v1: VALORANT HeadShot (non-blood sparks) ('flash' setting)
    struct BloodAnchorLast {
        av::sim::Vec3 origin;
        double yaw;
    };
    std::vector<BloodAnchorPose> blood_anchors_;
    std::map<std::uint64_t, BloodAnchorLast> blood_anchor_last_;
    std::vector<DrillHitBurst> fallback_bursts_, merged_bursts_;
    std::mt19937 fallback_random_{1};
    int fallback_previous_burst_{-1};
    std::uint64_t last_blood_impact_id_{};
    std::uint64_t last_effects_epoch_{};
};

}
