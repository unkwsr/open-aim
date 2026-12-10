#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11_1.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

namespace av {

class D3D11Renderer {
public:
    explicit D3D11Renderer(HWND window, bool stretched, SIZE fixed_size = {});
    ~D3D11Renderer();
    D3D11Renderer(const D3D11Renderer&) = delete;
    D3D11Renderer& operator=(const D3D11Renderer&) = delete;

    [[nodiscard]] ID3D11Device* device() const noexcept { return device_.Get(); }
    [[nodiscard]] ID3D11DeviceContext* context() const noexcept { return context_.Get(); }
    [[nodiscard]] ID3D11RenderTargetView* target() const noexcept { return target_.Get(); }
    [[nodiscard]] UINT width() const noexcept { return width_; }
    [[nodiscard]] UINT height() const noexcept { return height_; }
    [[nodiscard]] bool tearing() const noexcept;
    [[nodiscard]] bool resize();
    // The back buffer is this many times narrower than the window and the swap chain
    // stretches it across (web VALORANT stretch: the stage column scaled by --game-hud-stretch).
    void set_width_scale(double scale) noexcept { width_scale_ = scale >= 1 ? scale : 1; }
    // The window's client size, before any stretch.
    [[nodiscard]] SIZE client_size() const;
    [[nodiscard]] bool present(bool vsync);
    void wait_for_frame() const;
    void clear(const float (&color)[4]);
    void draw_reference(double yaw, double pitch, double fov_16_9,
                        ID3D11RenderTargetView* target = nullptr,
                        unsigned width = 0, unsigned height = 0);

private:
    void create_target();

    HWND window_;
    bool stretched_;
    double width_scale_{1};
    SIZE fixed_size_;
    UINT width_{};
    UINT height_{};
    UINT flags_{};
    HANDLE frame_ready_{};
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext1> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain2> swapchain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target_;
};

}
