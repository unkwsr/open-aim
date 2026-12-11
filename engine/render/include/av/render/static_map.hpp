#pragma once

#include "av/render/d3d11_renderer.hpp"
#include "av/render/map_profiler.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace av {

namespace agents { class GroundShadows; }

enum class AgentShadowMode { off, blob };

struct MapCamera {
    std::array<float, 3> eye{};
    float yaw{};
    float pitch{};
    float fov_16_9{103};
    float roll{};
};

[[nodiscard]] std::array<float, 3> map_forward(float yaw, float pitch);

struct MapEnvironment {
    std::array<float, 3> sky{0.067f, 0.094f, 0.125f};
    float ambient{1};
    float key{1};
    float fog_near{14};
    float fog_far{33};
    bool fog{};
};

struct MapVideo {
    unsigned samples{1};
    float scale{1};
    bool shadows{true};
    unsigned anisotropy{1};
    bool valorant_lighting{false};
    bool skybox{true};
    bool shadow_cascades{true};
    bool ssao{true};
    bool map_vfx{true};
    float map_vfx_density{1};
    bool cache_far_shadow{true};
    // openVaim 1.5.0 potato split: map lamps (all or 2 nearest, no spots),
    // flat map textures (1x1 mip) and map culling (baked PVS).
    unsigned point_lamps{10};
    unsigned spot_lamps{4};
    bool flat_textures{false};
    bool map_culling{true};
    // Capture override for the effect clock. A negative value uses real time.
    float vfx_seconds{-1};
};

enum class SkyProjection {
    equirectangular,
    hemisphere,
};

struct MapSky {
    std::filesystem::path path;
    SkyProjection projection{SkyProjection::equirectangular};
    float yaw_degrees{};
    float v_horizon{1.0f};
    std::array<float, 3> tint{1.0f, 1.0f, 1.0f};
};

struct MapDrawStats {
    unsigned drawn{};
    unsigned pvs_hidden{};
    unsigned frustum_hidden{};
    unsigned tiny_hidden{};
    unsigned triangles{};
    unsigned shadow_passes{};
};

struct ViewmodelLocalLight {
    std::array<float, 3> position{};
    float inv_radius2{};
    std::array<float, 3> color{};
    float outer_cos{-1.0f};
    std::array<float, 3> direction{};
    float inner_cos{1.0f};
};

struct ViewmodelLighting {
    bool valid{};
    std::array<float, 3> sun_direction{0.514496f, 0.857493f, 0.0f};
    std::array<float, 3> sun_color{1.6f, 1.42f, 1.19f};
    std::array<float, 3> sky_color{0.55f, 0.62f, 0.72f};
    std::array<float, 3> sky_up{0.0f, 1.0f, 0.0f};
    std::array<float, 16> view_to_world{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    std::array<float, 16> shadow_matrix{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    std::array<float, 3> shadow_params{};
    ID3D11ShaderResourceView* shadow_view{};
    ID3D11SamplerState* shadow_sampler{};
    std::array<ViewmodelLocalLight, 4> locals{};
    unsigned local_count{};
};

// StaticMap leaves map sun shadow constants (PS b3), textures (t10/t11) and sampler (s7)
// bound for this callback. Agents use these bindings to receive the same sun shadows.
using MapOpaquePass = std::function<void(ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                                         unsigned, unsigned)>;

// Deterministic standing eye positions (floor plus 1.6 m, clear of ceilings) inside interior
// baked PVS cells. Loads the pack on its own, so callers use it for tests and validation tools.
[[nodiscard]] std::vector<std::array<float, 3>> sample_pvs_eyes(
    const std::filesystem::path& pack, unsigned count);

class StaticMap {
public:
    StaticMap(ID3D11Device* device, const std::filesystem::path& pack,
              const MapSky& sky = {});
    StaticMap(ID3D11Device* device, const std::filesystem::path& pack,
              const std::filesystem::path& sky);
    ~StaticMap();

    // Distinct baked PVS batch names, and how many of them found no draw group.
    [[nodiscard]] unsigned pvs_batch_names() const;
    [[nodiscard]] unsigned pvs_unmatched_names() const;

    // Batch diagnostics for validation tools. A hidden batch is one that PVS removes at the eye.
    [[nodiscard]] std::vector<unsigned> pvs_hidden_batches(const std::array<float, 3>& eye) const;
    [[nodiscard]] std::string batch_label(unsigned batch) const;

    [[nodiscard]] MapDrawStats draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                    unsigned width, unsigned height, const MapCamera& camera,
                                    const MapEnvironment& environment, const MapVideo& video,
                                    bool use_pvs = true, int extra_batch = -1,
                                    const MapOpaquePass& opaque = {},
                                    const agents::GroundShadows* agent_shadows = nullptr,
                                    MapGpuProfiler* profiler = nullptr);
    [[nodiscard]] ViewmodelLighting viewmodel_lighting(const MapCamera& camera,
                                                       const MapEnvironment& environment,
                                                       const MapVideo& video) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
