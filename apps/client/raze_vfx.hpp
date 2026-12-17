#pragma once

// raze-vfx-v1: Raze's explosions, rocket trail and pack LED from VALORANT's own particle systems,
// a direct port of the web player original/app/site/local/raze-vfx.mjs (createRazeVfx) reading the
// same raze-vfx/systems.json, meshes.json and textures. Same simulation, families and shaders.

#include "av/render/static_map.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace aimval {

class RazeVfx {
public:
    // copycat = true reads original/app/site/local/copycat-vfx (copycat-vfx.mjs createCopycatVfx: the
    // same player with each emitter's material family stored in systems.json, textures listed there).
    RazeVfx(ID3D11Device*, const std::filesystem::path& dir, bool copycat = false);
    ~RazeVfx();
    [[nodiscard]] bool ready() const;

    using Vec = std::array<float, 3>;
    // Events (raze-kit-display.mjs). t0 in seconds on the same clock as draw(now).
    void satchel_boom(Vec pos, double t0, bool enemy, bool armed);
    void rocket_boom(Vec pos, double t0, bool enemy);
    void rocket(std::uint64_t id, double t0, bool enemy); // follows set_follow(id)
    void led(std::uint64_t id, double t0, bool enemy);    // follows set_follow(id)
    // raze-bot-anim-v2 (raze-vfx.mjs cast / boost): the rocket's muzzle ring along dir at scale .4, and
    // the satchel launch puff at her body.
    void cast(Vec pos, Vec dir, double t0, bool enemy);
    void boost(Vec pos, double t0, bool enemy);
    // Follow targets for this frame: call before draw; ids not set this frame are gone.
    void set_follow(std::uint64_t id, Vec pos);
    // copycat-vfx-native-v1 (copycat-vfx.mjs play): a named system at pos; with follow, it and its
    // ribbons follow set_follow(follow) and stop once that id is not set.
    void play(const std::string& name, Vec pos, double t0, bool enemy, std::optional<std::uint64_t> follow);
    void clear();
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*, unsigned width,
              unsigned height, const av::MapCamera&, double now);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace aimval
