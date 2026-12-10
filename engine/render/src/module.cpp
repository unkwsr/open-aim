#include "av/render/d3d11_renderer.hpp"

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

}

D3D11Renderer::D3D11Renderer(HWND window, bool stretched, SIZE fixed_size)
    : window_(window), stretched_(stretched), fixed_size_(fixed_size)
{
    ComPtr<ID3D11DeviceContext> context;
    require(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                              D3D11_SDK_VERSION, &device_, nullptr, &context),
            "D3D11CreateDevice");
    require(context.As(&context_), "Query ID3D11DeviceContext1");

    ComPtr<IDXGIDevice> dxgi_device;
    require(device_.As(&dxgi_device), "Query IDXGIDevice");
    ComPtr<IDXGIAdapter> adapter;
    require(dxgi_device->GetAdapter(&adapter), "GetAdapter");
    ComPtr<IDXGIFactory2> factory;
    require(adapter->GetParent(IID_PPV_ARGS(&factory)), "GetFactory");

    flags_ = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    ComPtr<IDXGIFactory5> factory5;
    BOOL allow_tearing = FALSE;
    if (SUCCEEDED(factory.As(&factory5)) &&
        SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,
                                                &allow_tearing, sizeof(allow_tearing))) &&
        allow_tearing) {
        flags_ |= DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
    }

    const auto size = fixed_size_.cx ? fixed_size_ : render_size(window_, stretched_);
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

D3D11Renderer::~D3D11Renderer()
{
    CloseHandle(frame_ready_);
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
