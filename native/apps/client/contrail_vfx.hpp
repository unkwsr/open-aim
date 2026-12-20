#pragma once

// contrail-v1: VALORANT bullet contrails for the Operator, Marshal and Outlaw (Original tracers).
// port: openVaim app/site/next/js/OkAdunfX.js B1/U1/O1/D1 (Zc, w1, Po, x1).

#include "av/render/static_map.hpp"
#include "av/sim/movement.hpp"

#include <d3d11.h>

#include <filesystem>
#include <memory>
#include <span>

namespace aimval {

enum class ContrailKind { none, bolt, lever, ds };

struct ContrailTrail {
    av::sim::Vec3 start{};
    av::sim::Vec3 end{};
    double at{0.0};
    bool hit{false};
    ContrailKind kind{ContrailKind::none};
};

// Contrail life in seconds (w1 lifetimeS), 0 for none.
[[nodiscard]] double contrail_lifetime(ContrailKind kind);

class ContrailVfx {
public:
    ContrailVfx(ID3D11Device* device, const std::filesystem::path& root);
    ~ContrailVfx();
    [[nodiscard]] bool ready() const;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const av::MapCamera& camera, std::span<const ContrailTrail> trails, double now);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace aimval
