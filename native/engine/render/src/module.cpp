#include "av/render/d3d11_renderer.hpp"

#include <dxgi1_6.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>
#include <string>

namespace av {
namespace {

using Microsoft::WRL::ComPtr;

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) {
        throw std::runtime_error(std::string(operation) + " failed (" +
                                 std::to_string(result) + ")");
    }
}

SIZE render_size(HWND window, bool stretched, double width_scale = 1)
{
    RECT client{};
    GetClientRect(window, &client);
    const LONG height = client.bottom - client.top;
    const LONG width = stretched ? height * 4 / 3
        : static_cast<LONG>(std::lround((client.right - client.left) / width_scale));
    return {width, height};
}

// dgpu-pick-v1 (18 Dec 2026): laptops with Intel + NVIDIA/AMD graphics give the Intel chip as the
// default adapter, so the engine ran there (165 -> 30-90 FPS on an RTX 5050 laptop). Ask Windows for
// the high-performance adapter first; any failure keeps the old default-adapter path.
ComPtr<IDXGIAdapter> fast_adapter()
{
    ComPtr<IDXGIFactory6> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return nullptr;
    }
    ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                   IID_PPV_ARGS(&adapter)))) {
        return nullptr;
    }
    DXGI_ADAPTER_DESC1 desc{};
    if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
        return nullptr;
    }
    return adapter;
}

}

D3D11Renderer::D3D11Renderer(HWND window, bool stretched, SIZE fixed_size)
    : window_(window), stretched_(stretched), fixed_size_(fixed_size)
{
    ComPtr<ID3D11DeviceContext> context;
    // Dev aid: AIMVAL_WARP=1 draws on the CPU, so test pictures do not take the GPU from a game.
    const bool software = GetEnvironmentVariableW(L"AIMVAL_WARP", nullptr, 0) != 0;
    if (software) {
        require(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                  D3D11_SDK_VERSION, &device_, nullptr, &context),
                "D3D11CreateDevice (WARP)");
    }
    const auto fast = software ? nullptr : fast_adapter();
    if (!software && (!fast || FAILED(D3D11CreateDevice(fast.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr,
                                          0, D3D11_SDK_VERSION, &device_, nullptr, &context)))) {
        device_.Reset();
        context.Reset();
        require(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                  D3D11_SDK_VERSION, &device_, nullptr, &context),
                "D3D11CreateDevice");
    }
    require(context.As(&context_), "Query ID3D11DeviceContext1");

    ComPtr<IDXGIDevice> dxgi_device;
    require(device_.As(&dxgi_device), "Query IDXGIDevice");
    ComPtr<IDXGIAdapter> adapter;
    require(dxgi_device->GetAdapter(&adapter), "GetAdapter");
    ComPtr<IDXGIFactory2> factory;
    require(adapter->GetParent(IID_PPV_ARGS(&factory)), "GetFactory");

    ComPtr<IDXGIFactory5> factory5;
    BOOL allow_tearing = FALSE;
    tearing_supported_ = SUCCEEDED(factory.As(&factory5)) &&
        SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                                                &allow_tearing, sizeof(allow_tearing))) &&
        allow_tearing;
    create_swapchain(tearing_supported_);
}

void D3D11Renderer::create_swapchain(bool allow_tearing)
{
    ComPtr<IDXGIDevice> dxgi_device;
    require(device_.As(&dxgi_device), "Query IDXGIDevice");
    ComPtr<IDXGIAdapter> adapter;
    require(dxgi_device->GetAdapter(&adapter), "GetAdapter");
    ComPtr<IDXGIFactory2> factory;
    require(adapter->GetParent(IID_PPV_ARGS(&factory)), "GetFactory");
    flags_ = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    if (allow_tearing) flags_ |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

    const auto size = fixed_size_.cx ? fixed_size_ : render_size(window_, stretched_, width_scale_);
    width_ = static_cast<UINT>(std::max(size.cx, 1L));
    height_ = static_cast<UINT>(std::max(size.cy, 1L));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.Flags = flags_;

    ComPtr<IDXGISwapChain1> basic;
    require(factory->CreateSwapChainForHwnd(device_.Get(), window_, &desc,
                                            nullptr, nullptr, &basic), "CreateSwapChainForHwnd");
    require(factory->MakeWindowAssociation(window_, DXGI_MWA_NO_ALT_ENTER),
            "MakeWindowAssociation");
    require(basic.As(&swapchain_), "Query IDXGISwapChain2");
    require(swapchain_->SetMaximumFrameLatency(1), "SetMaximumFrameLatency");
    create_target();
    frame_ready_ = swapchain_->GetFrameLatencyWaitableObject();
    if (!frame_ready_) {
        throw std::runtime_error("DXGI frame latency event is unavailable");
    }
}

void D3D11Renderer::drop_swapchain()
{
    if (swapchain_) {
        BOOL full = FALSE;
        if (SUCCEEDED(swapchain_->GetFullscreenState(&full, nullptr)) && full) {
            (void)swapchain_->SetFullscreenState(FALSE, nullptr);
        }
    }
    context_->ClearState();
    target_.Reset();
    context_->Flush();
    if (frame_ready_) {
        CloseHandle(frame_ready_);
        frame_ready_ = nullptr;
    }
    swapchain_.Reset();
}

bool D3D11Renderer::exclusive() const noexcept
{
    return is_exclusive_;
}

void D3D11Renderer::apply_exclusive()
{
    const int want = want_exclusive_.load();
    if (want < 0) return;
    // DXGI leaves exclusive mode by itself on Alt+Tab; notice it.
    if (is_exclusive_) {
        BOOL full = FALSE;
        if (SUCCEEDED(swapchain_->GetFullscreenState(&full, nullptr)) && !full) {
            drop_swapchain();
            create_swapchain(tearing_supported_);
            is_exclusive_ = false;
            if (want == 1) want_exclusive_.store(-1); // the player left it; next show asks again
            return;
        }
    }
    if ((want == 1) == is_exclusive_) { want_exclusive_.store(-1); return; }
    if (want == 1) {
        if (exclusive_wait_ && --exclusive_wait_) return;
        if (set_exclusive(true)) { want_exclusive_.store(-1); return; }
        // Refused (window not in front yet): try again a few frames later, five times at most.
        if (exclusive_tries_.fetch_add(1) >= 5) { want_exclusive_.store(-1); return; }
        exclusive_wait_ = 20;
        return;
    }
    (void)set_exclusive(false);
    want_exclusive_.store(-1);
}

// display-mode-v1: exclusive fullscreen needs a swap chain made without ALLOW_TEARING (DXGI refuses tearing
// there), so the chain is rebuilt on every switch. Off goes back to the tearing chain.
bool D3D11Renderer::set_exclusive(bool on)
{
    if (on == is_exclusive_) return true;
    switch_tick_.store(GetTickCount64()); // display-mode-v2
    if (!on) {
        drop_swapchain();
        create_swapchain(tearing_supported_);
        is_exclusive_ = false;
        return true;
    }
    drop_swapchain();
    create_swapchain(false);
    if (FAILED(swapchain_->SetFullscreenState(TRUE, nullptr))) {
        drop_swapchain();
        create_swapchain(tearing_supported_);
        return false;
    }
    context_->ClearState();
    target_.Reset();
    const auto size = fixed_size_.cx ? fixed_size_ : render_size(window_, stretched_, width_scale_);
    width_ = UINT(std::max(size.cx, 1L));
    height_ = UINT(std::max(size.cy, 1L));
    require(swapchain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, flags_), "ResizeBuffers");
    create_target();
    is_exclusive_ = true;
    switch_tick_.store(GetTickCount64()); // display-mode-v2: count the settle time from the end
    return true;
}

D3D11Renderer::~D3D11Renderer()
{
    if (swapchain_) {
        BOOL full = FALSE;
        if (SUCCEEDED(swapchain_->GetFullscreenState(&full, nullptr)) && full) {
            (void)swapchain_->SetFullscreenState(FALSE, nullptr);
        }
    }
    if (frame_ready_) CloseHandle(frame_ready_);
}

void D3D11Renderer::create_target()
{
    ComPtr<ID3D11Texture2D> buffer;
    require(swapchain_->GetBuffer(0, IID_PPV_ARGS(&buffer)), "GetBuffer");
    require(device_->CreateRenderTargetView(buffer.Get(), nullptr, &target_),
            "CreateRenderTargetView");
}

SIZE D3D11Renderer::client_size() const
{
    RECT client{};
    GetClientRect(window_, &client);
    return {client.right - client.left, client.bottom - client.top};
}

bool D3D11Renderer::resize()
{
    apply_exclusive(); // display-mode-v1: on the drawing thread only

    const auto size = render_size(window_, stretched_, width_scale_);
    if (size.cx <= 0 || size.cy <= 0 || IsIconic(window_)) {
        return false;
    }
    const auto width = static_cast<UINT>(fixed_size_.cx ? fixed_size_.cx : size.cx);
    const auto height = static_cast<UINT>(fixed_size_.cy ? fixed_size_.cy : size.cy);
    if (width != width_ || height != height_) {
        context_->ClearState();
        target_.Reset();
        require(swapchain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, flags_),
                "ResizeBuffers");
        width_ = width;
        height_ = height;
        create_target();
    }
    return true;
}

void D3D11Renderer::wait_for_frame() const
{
    if (WaitForSingleObject(frame_ready_, 1000) == WAIT_FAILED) {
        throw std::runtime_error("DXGI frame latency wait failed");
    }
}

void D3D11Renderer::clear(const float (&color)[4])
{
    ID3D11RenderTargetView* target = target_.Get();
    context_->OMSetRenderTargets(1, &target, nullptr);
    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(width_);
    viewport.Height = static_cast<float>(height_);
    viewport.MaxDepth = 1;
    context_->RSSetViewports(1, &viewport);
    context_->ClearRenderTargetView(target, color);
}

bool D3D11Renderer::tearing() const noexcept
{
    return (flags_ & DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING) != 0;
}

void D3D11Renderer::draw_reference(double yaw, double pitch, double fov_16_9,
                                  ID3D11RenderTargetView* target, unsigned width, unsigned height)
{
    // A fixed world point makes mouse look visible before map rendering lands in M2.
    constexpr double radians = std::numbers::pi / 180;
    const double horizontal = yaw * radians;
    const double vertical = pitch * radians;
    const double x = std::sin(horizontal);
    const double y = -std::cos(horizontal) * std::sin(vertical);
    const double depth = std::cos(horizontal) * std::cos(vertical);
    if (depth <= 0) {
        return;
    }
    const unsigned draw_width = width ? width : width_;
    const unsigned draw_height = height ? height : height_;
    // Keep vertical FOV fixed when the aspect ratio changes.
    const double tan_half_y = std::tan(fov_16_9 * radians / 2) * 9 / 16;
    const double tan_half_x = tan_half_y * draw_width / draw_height;
    const double ndc_x = x / (depth * tan_half_x);
    const double ndc_y = y / (depth * tan_half_y);
    if (std::abs(ndc_x) >= 1 || std::abs(ndc_y) >= 1) {
        return;
    }
    const LONG px = static_cast<LONG>((1 + ndc_x) * draw_width / 2);
    const LONG py = static_cast<LONG>((1 - ndc_y) * draw_height / 2);
    const D3D11_RECT lines[] = {
        {px - 8, py - 1, px + 9, py + 2},
        {px - 1, py - 8, px + 2, py + 9},
    };
    const float color[] = {0.58f, 0.74f, 0.78f, 1.0f};
    context_->ClearView(target ? target : target_.Get(), color, lines, ARRAYSIZE(lines));
}

bool D3D11Renderer::present(bool vsync)
{
    const auto result = swapchain_->Present(vsync ? 1 : 0,
        !vsync && tearing() ? DXGI_PRESENT_ALLOW_TEARING : 0);
    require(result, "Present");
    return result == S_OK;
}

}
