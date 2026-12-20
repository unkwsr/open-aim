#pragma once

// tourdeforce-vfx-v1: Chamber Tour de Force bullet tracer beam.
// port: original/app/site/aim-tracers/tour-de-force.mjs (createTourTracer)
// port: original/app/site/aim-tracers/tour-de-force-data.mjs

#include "av/render/static_map.hpp"
#include "av/sim/movement.hpp"

#include <d3d11.h>

#include <memory>
#include <span>

namespace aimval {

struct TourDeForceTrail {
    av::sim::Vec3 start{};
    av::sim::Vec3 end{};
    double at{0.0};
};

class TourDeForceVfx {
public:
    explicit TourDeForceVfx(ID3D11Device* device);
    ~TourDeForceVfx();
    [[nodiscard]] bool ready() const;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const av::MapCamera& camera, std::span<const TourDeForceTrail> trails,
              double now);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace aimval
