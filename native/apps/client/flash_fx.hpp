#pragma once

// flash-fx-v1: Phoenix flash projectile, trail and pop from VALORANT's own particle systems,
// a line-for-line port of the web player (app/site/next/js/OkAdunfX.js):
//   Em (particle engine: pack, offscreen HDR target, bloom, composite), Am / xm / bm / km / Mm
//   (particle list), the shader set (cm, um, dm, fm, pm.tex / phxrim / phxring, vm, ym, gm, wm),
//   Zh "phoenix" items, Lm.apply sight test and ih Ct (trail-only ribbon).
// Reads aim-viewmodel/flashfx.phx.json and flashfx.tex.<name>.png like the web.

#include "av/render/static_map.hpp"
#include "av/sim/drill_round.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <span>

namespace aimval {

class FlashFx {
public:
    FlashFx(ID3D11Device*, const std::filesystem::path& root);
    ~FlashFx();
    [[nodiscard]] bool ready() const;

    // Blocked(camera, point): true when the sight line is blocked (web Lm.apply h(p, q)).
    using Blocked = std::function<bool(av::sim::Vec3, av::sim::Vec3)>;

    // ih Ct: the trail ribbon, drawn in the world pass with the scene depth.
    void draw_trail(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
                    unsigned width, unsigned height, const av::MapCamera&, double now,
                    std::span<const av::sim::DrillFlashThrow>, const av::sim::FlashRules&);
    // Em.render: particles into an own HDR target, bloom, then composite onto `target`.
    void draw_particles(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width,
                        unsigned height, const av::MapCamera&, double now,
                        std::span<const av::sim::DrillFlashThrow>, const av::sim::FlashRules&,
                        bool nearsight, const Blocked& blocked);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace aimval
