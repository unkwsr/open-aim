#pragma once

// iso-arena-native-v1: Kill Contract arena look for the ISO ULT duel.
// port: openVaim app/site/local/iso-arena.mjs (iso-arena-v1/v2/v3, iso-duel-v3c), hooked like
// iso-display.mjs isoArenaSync: drawn while the drill runs an isoDuel. Unlit, no shadows.

#include "av/render/static_map.hpp"
#include "av/sim/drill_round.hpp"
#include "av/sim/movement.hpp"

#include <d3d11.h>

#include <filesystem>
#include <memory>
#include <span>

namespace aimval {

// One Kill Contract cover (a drill block with dropAt): centre, size and yaw (radians).
struct IsoArenaCover {
    av::sim::Vec3 position{};
    av::sim::Vec3 size{};
    double yaw{0.0};
};

class IsoArenaVfx {
public:
    IsoArenaVfx(ID3D11Device* device, const std::filesystem::path& root);
    ~IsoArenaVfx();
    [[nodiscard]] bool ready() const;

    // The sky dome, drawn first in place of the background (renderOrder -10, no depth).
    void draw_sky(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, unsigned width,
                  unsigned height, const av::MapCamera& camera, double now);
    // Ground, rocks, glow band, threads, waves, flower floor, water, covers and shards, after the
    // drill scene (depth is the drill's depth buffer).
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* depth, unsigned width, unsigned height,
              const av::MapCamera& camera, double now, const av::sim::DrillIsoDuel& duel,
              std::span<const IsoArenaCover> covers);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace aimval
