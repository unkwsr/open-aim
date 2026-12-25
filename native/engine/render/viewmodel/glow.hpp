#pragma once

// Weapon glow: a small HDR bloom for the viewmodel (docs/SKINS_VFX.md "Weapon glow").
//
// Two sources feed it: the gun's emissive parts, drawn unclamped into an HDR layer with the
// viewmodel depth, and the light that effects (sprites, beams, muzzle flashes, folder meshes) add
// to the frame, measured as the difference between a copy of the target taken before they draw
// and the target after. The sum is thresholded at half size, blurred down and up a short mip
// chain (dual filter) and added on top of the target. Non-emissive pixels keep their look.

#include "glow_math.hpp"

#include <memory>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace av {

class ViewmodelGlow {
public:
    // Throws if the shaders or states cannot be made; the caller then runs without glow.
    explicit ViewmodelGlow(ID3D11Device* device);
    ~ViewmodelGlow();
    ViewmodelGlow(const ViewmodelGlow&) = delete;
    ViewmodelGlow& operator=(const ViewmodelGlow&) = delete;

    // Copies `target` as it is before effects draw. Without a snapshot no effect light blooms.
    void snapshot(ID3D11DeviceContext* context, ID3D11RenderTargetView* target);

    // Clears and returns the HDR emissive layer: same size and sample count as `target`, so the
    // viewmodel depth view can be bound with it. Without this call only effect light blooms.
    ID3D11RenderTargetView* emissive_layer(ID3D11DeviceContext* context,
                                           ID3D11RenderTargetView* target);

    // Blooms the sources and adds the result to `target`. Restores the bound render targets and
    // viewport. `strength` is glow::level_strength of the player's setting.
    void finish(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                const glow::Look& look, float strength);

    // Drops the snapshot and emissive layer of an unfinished frame.
    void cancel() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
