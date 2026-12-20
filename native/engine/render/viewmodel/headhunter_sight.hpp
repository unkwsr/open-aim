#pragma once

// headhunter-ads-v1: Chamber Headhunter ADS reflex sight.
// port: original/app/site/aim-ads/reflex/headhunter-sight.mjs (createHeadhunterSight)

#include <d3d11.h>
#include <glm/mat4x4.hpp>

#include <filesystem>
#include <memory>

namespace av {

class HeadhunterSight {
public:
    HeadhunterSight(ID3D11Device* device, const std::filesystem::path& root);
    ~HeadhunterSight();
    [[nodiscard]] bool ready() const;

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              unsigned width, unsigned height, const glm::mat4& projection, float fade);

    struct Impl;

private:
    std::unique_ptr<Impl> impl_;
};

} // namespace av
