#pragma once

// studio-sky-native-v1: the Autumn Field panorama behind Studio arenas (drills without a map).
// port: original/app/site/local/sky-background.mjs (scene.background, equirectangular, display
// only: fog and lighting keep their own settings). Off when Settings > Sky background is Original.

#include "av/render/static_map.hpp"

#include <d3d11.h>
#include <wrl/client.h>

#include <filesystem>

namespace aimval {

class StudioSky {
public:
    StudioSky(ID3D11Device*, const std::filesystem::path& root);
    [[nodiscard]] bool ready() const { return texture_ != nullptr; }
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
              const av::MapCamera&);

private:
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> texture_;
};

} // namespace aimval
