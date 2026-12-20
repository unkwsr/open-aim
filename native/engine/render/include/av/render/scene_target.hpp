#pragma once

#include "av/render/d3d11_renderer.hpp"

namespace av
{

// The scene is resolved after weapons and effects, before HUD and menus.
class SceneTarget
{
  public:
    void reset(ID3D11Device *, unsigned width, unsigned height, unsigned samples, bool fxaa);
    ID3D11RenderTargetView *target() const
    {
        return target_.Get();
    }
    unsigned samples() const
    {
        return samples_;
    }
    // frame: where the scene goes in the output; the rest is cleared black (web black bars).
    void finish(ID3D11DeviceContext *, ID3D11RenderTargetView *output, float fade = 0,
                const D3D11_VIEWPORT *frame = nullptr);

  private:
    unsigned width_{}, height_{}, samples_{};
    bool fxaa_{};
    Microsoft::WRL::ComPtr<ID3D11Texture2D> color_, resolved_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> post_constants_;
};

inline unsigned aa_samples(int mode)
{
    return mode == 2 ? 2u : mode == 3 ? 4u : 1u;
}
inline bool valid_anisotropy(int value)
{
    return value == 1 || value == 2 || value == 4 || value == 8 || value == 16;
}
void set_texture_filter(ID3D11Device *, Microsoft::WRL::ComPtr<ID3D11SamplerState> &, unsigned);
unsigned target_samples(ID3D11RenderTargetView *);
void target_extent(ID3D11RenderTargetView *, unsigned &width, unsigned &height);

} // namespace av
