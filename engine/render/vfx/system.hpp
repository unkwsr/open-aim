#pragma once

#include "descriptor.hpp"

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11DepthStencilView;
struct ID3D11RenderTargetView;
struct ID3D11ShaderResourceView;

namespace av::vfx {

// Returns a texture view by pack name. `color` selects sRGB sampling. The view stays owned by the
// caller (the viewmodel keeps its texture cache).
using TextureLookup = std::function<ID3D11ShaderResourceView*(const std::string& name, bool color)>;

struct Frame {
    glm::mat4 projection;
    glm::mat4 mount;                       // gun attachment, centimeters to view meters
    std::span<const std::string> bones;    // gun skeleton names
    std::span<const glm::mat4> bone_world; // gun skeleton world matrices (no inverse bind)
    float seconds{};
    float fire_seconds{-1};
    float ads{};
};

class System {
public:
    // `meshes` is the skin's vfx.json (mesh table and offsets), `mesh_bytes` its binary.
    System(ID3D11Device* device, Descriptor descriptor, const nlohmann::json& meshes,
           std::span<const std::byte> mesh_bytes, TextureLookup textures);
    ~System();
    System(const System&) = delete;
    System& operator=(const System&) = delete;

    // Prepares the HDR effect layer and copies `target` as the linear composite background so
    // the caller can draw gun emissives into the HDR target before `draw` adds VFX and blooms.
    ID3D11RenderTargetView* begin_hdr(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                      ID3D11DepthStencilView* depth);

    // Draws every active effect with translucent blending against the current target and depth. The
    // caller has bound the render target, depth view and viewport (or called `begin_hdr` first).
    void draw(ID3D11DeviceContext* context, const Frame& frame);

    // Effects drawn by the last call, for tests and the dev overlay.
    [[nodiscard]] const std::vector<std::string>& drawn() const noexcept { return drawn_; }

    // Bones whose idle motion must survive other clips (Descriptor::idle_bones).
    [[nodiscard]] const std::vector<std::string>& idle_bones() const noexcept { return idle_bones_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::vector<std::string> drawn_;
    std::vector<std::string> idle_bones_;
};

}
