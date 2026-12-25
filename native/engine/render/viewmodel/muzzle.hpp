// muzzle-port-v1: copied from xBambooz/aimval 58e0800 (openVaim muzzle particles port).
#pragma once

#include "vfx/system.hpp"

#include <filesystem>
#include <memory>
#include <string_view>

namespace av {

struct ViewmodelInput;

class MuzzleFlash {
public:
    static std::unique_ptr<MuzzleFlash> load(ID3D11Device*, const std::filesystem::path& root,
                                             std::string_view weapon, const vfx::TextureLookup&);
    ~MuzzleFlash();
    // False when draw() has no flash on screen and none to start this frame.
    [[nodiscard]] bool live(const ViewmodelInput&) const;
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const ViewmodelInput&, const glm::mat4& mount,
              glm::vec3 silencer_offset);

private:
    struct Impl;
    explicit MuzzleFlash(std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl_;
};

}
