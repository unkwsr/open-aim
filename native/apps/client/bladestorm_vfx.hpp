#pragma once

// jett-ult-v1: Jett Blade Storm world knife trails and wind swirl.
// port: original/app/site/aim-tracers/bladestorm.mjs (createBladeStormTracer)

#include "av/render/static_map.hpp"
#include "av/sim/movement.hpp"

#include <d3d11.h>

#include <filesystem>
#include <memory>
#include <span>
#include <string_view>

namespace aimval {

struct JettEffect {
    std::string_view mesh, texture;
    float time{}, side{}, scale{}, opacity{};
    av::sim::Vec3 origin{};
    bool world{};
};

struct BladeStormTrail {
    av::sim::Vec3 start{};
    av::sim::Vec3 end{};
    double at{0.0};
    bool burst{false};
};

class BladeStormVfx {
public:
    BladeStormVfx(ID3D11Device* device, const std::filesystem::path& root);
    ~BladeStormVfx();
    [[nodiscard]] bool ready() const;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const av::MapCamera& camera, std::span<const BladeStormTrail> trails,
              double now, std::span<const JettEffect> effects = {});

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace aimval
