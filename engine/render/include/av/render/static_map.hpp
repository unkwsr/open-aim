#pragma once

#include "av/render/d3d11_renderer.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace av {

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
    unsigned triangles{};
};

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
                                    const MapOpaquePass& opaque = {});

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
