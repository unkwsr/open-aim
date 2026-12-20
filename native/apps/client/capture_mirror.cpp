#include "capture_mirror.hpp"

#include <av/core/log.hpp>

#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace aimval {

namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t mirror_class[] = L"openVaimCaptureMirror";
constexpr UINT msg_hide = WM_APP + 1;
constexpr ULONGLONG frame_us = 1'000'000 / 60;

LRESULT CALLBACK mirror_procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    switch (message) {
    case WM_NCHITTEST: return HTTRANSPARENT;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_ERASEBKGND: return 1;
    case msg_hide: ShowWindow(window, SW_HIDE); return 0;
    default: return DefWindowProcW(window, message, wp, lp);
    }
}

std::uint64_t now_us()
{
    static const LONGLONG frequency = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return static_cast<std::uint64_t>(t.QuadPart / frequency * 1'000'000 + t.QuadPart % frequency * 1'000'000 / frequency);
}
}

struct CaptureMirror::State {
    HWND host{};
    ComPtr<ID3D11Device> game;
    std::atomic<HWND> window{};
    std::atomic_bool active{false}, failed{false}, stop{false};
    HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    std::thread thread;

    // Drawing thread only.
    ComPtr<ID3D11Texture2D> shared;
    ComPtr<IDXGIKeyedMutex> shared_lock;
    D3D11_TEXTURE2D_DESC shared_desc{};
    std::uint64_t next_us = 0;

    // Handed from the drawing thread to the mirror thread.
    std::mutex handle_mutex;
    HANDLE handle{};
    bool handle_new = false;

    void fail(const char* what, HRESULT result)
    {
        if (failed.exchange(true)) return;
        char text[160];
        std::snprintf(text, sizeof text, "capture mirror off: %s (0x%08lX)", what, static_cast<unsigned long>(result));
        av::log(av::LogLevel::warning, text);
    }

    bool make_shared(const D3D11_TEXTURE2D_DESC& frame)
    {
        shared.Reset();
        shared_lock.Reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = frame.Width;
        desc.Height = frame.Height;
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = frame.Format;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
        desc.MiscFlags = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX;
        HRESULT result = game->CreateTexture2D(&desc, nullptr, &shared);
        ComPtr<IDXGIResource> resource;
        HANDLE created{};
        if (SUCCEEDED(result)) result = shared.As(&shared_lock);
        if (SUCCEEDED(result)) result = shared.As(&resource);
        if (SUCCEEDED(result)) result = resource->GetSharedHandle(&created);
        if (FAILED(result)) { fail("shared texture", result); return false; }
        shared_desc = desc;
        const std::scoped_lock lock(handle_mutex);
        handle = created;
        handle_new = true;
        return true;
    }

    void run()
    {
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        ComPtr<IDXGIDevice> game_dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        HRESULT result = game.As(&game_dxgi);
        if (SUCCEEDED(result)) result = game_dxgi->GetAdapter(&adapter);
        if (SUCCEEDED(result)) result = adapter->GetParent(IID_PPV_ARGS(&factory));
        if (SUCCEEDED(result)) {
            result = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0,
                                       D3D11_SDK_VERSION, &device, nullptr, &context);
        }
        if (FAILED(result)) return fail("device", result);

        WNDCLASSW cls{};
        cls.lpfnWndProc = mirror_procedure;
        cls.hInstance = GetModuleHandleW(nullptr);
        cls.lpszClassName = mirror_class;
        RegisterClassW(&cls);
        // Disabled and never activated: the menu keeps all mouse and keyboard input.
        const HWND self = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_NOPARENTNOTIFY, mirror_class, L"",
                                          WS_CHILD | WS_DISABLED | WS_CLIPSIBLINGS, 0, 0, 16, 16, host,
                                          nullptr, cls.hInstance, nullptr);
        if (!self) return fail("window", HRESULT_FROM_WIN32(GetLastError()));
        window.store(self);

        ComPtr<IDXGISwapChain1> chain;
        ComPtr<ID3D11Texture2D> source;
        ComPtr<IDXGIKeyedMutex> source_lock;
        D3D11_TEXTURE2D_DESC chain_desc{};
        while (!stop && !failed) {
            MsgWaitForMultipleObjects(1, &wake, FALSE, INFINITE, QS_ALLINPUT);
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
            if (stop || !active || !IsWindow(self)) continue;
            {
                const std::scoped_lock lock(handle_mutex);
                if (std::exchange(handle_new, false)) {
                    source.Reset();
                    source_lock.Reset();
                    result = device->OpenSharedResource(handle, IID_PPV_ARGS(&source));
                    if (SUCCEEDED(result)) result = source.As(&source_lock);
                    if (FAILED(result)) { fail("open texture", result); break; }
                }
            }
            if (!source) continue;
            D3D11_TEXTURE2D_DESC desc{};
            source->GetDesc(&desc);
            if (!chain) {
                DXGI_SWAP_CHAIN_DESC1 d{};
                d.Width = desc.Width;
                d.Height = desc.Height;
                d.Format = desc.Format;
                d.SampleDesc.Count = 1;
                d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
                d.BufferCount = 2;
                d.Scaling = DXGI_SCALING_STRETCH;
                d.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
                result = factory->CreateSwapChainForHwnd(device.Get(), self, &d, nullptr, nullptr, &chain);
                if (FAILED(result)) { fail("swap chain", result); break; }
                factory->MakeWindowAssociation(self, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
                chain_desc = desc;
            } else if (chain_desc.Width != desc.Width || chain_desc.Height != desc.Height) {
                context->ClearState();
                context->Flush();
                result = chain->ResizeBuffers(0, desc.Width, desc.Height, DXGI_FORMAT_UNKNOWN, 0);
                if (FAILED(result)) { fail("resize", result); break; }
                chain_desc = desc;
            }
            ComPtr<ID3D11Texture2D> back;
            if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(&back)))) continue;
            if (source_lock->AcquireSync(0, 8) != S_OK) continue;
            context->CopyResource(back.Get(), source.Get());
            source_lock->ReleaseSync(0);
            result = chain->Present(0, 0);
            if (FAILED(result)) { fail("present", result); break; }
            RECT want{}, have{};
            if (active && GetClientRect(host, &want) && GetClientRect(self, &have) &&
                (!IsWindowVisible(self) || !EqualRect(&want, &have))) {
                SetWindowPos(self, HWND_TOP, 0, 0, want.right, want.bottom,
                             SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_NOCOPYBITS);
                if (!active) ShowWindow(self, SW_HIDE); // the round ended while this was being shown
            }
        }
        window.store(nullptr);
        chain.Reset();
        if (IsWindow(self)) DestroyWindow(self);
    }
};

CaptureMirror::CaptureMirror(ID3D11Device* game_device, HWND host_window) : state_(std::make_unique<State>())
{
    state_->host = host_window;
    state_->game = game_device;
    state_->thread = std::thread([state = state_.get()] { state->run(); });
}

CaptureMirror::~CaptureMirror()
{
    state_->stop = true;
    SetEvent(state_->wake);
    state_->thread.join();
    CloseHandle(state_->wake);
}

void CaptureMirror::set_active(bool active)
{
    state_->active = active;
    if (active) return;
    // Gone before the round window hides, so the player never sees the copy. Bounded: never hold up the hand-back.
    if (const HWND window = state_->window.load()) {
        DWORD_PTR ignored{};
        SendMessageTimeoutW(window, msg_hide, 0, 0, SMTO_ABORTIFHUNG, 100, &ignored);
    }
}

void CaptureMirror::submit(ID3D11DeviceContext* context, ID3D11Texture2D* frame)
{
    auto& s = *state_;
    if (!s.active || s.failed || !s.window.load()) return;
    const auto now = now_us();
    if (now < s.next_us) return;
    s.next_us = now - s.next_us > frame_us ? now + frame_us : s.next_us + frame_us;
    D3D11_TEXTURE2D_DESC desc{};
    frame->GetDesc(&desc);
    if (!s.shared || s.shared_desc.Width != desc.Width || s.shared_desc.Height != desc.Height ||
        s.shared_desc.Format != desc.Format) {
        if (!s.make_shared(desc)) return;
    }
    if (s.shared_lock->AcquireSync(0, 0) != S_OK) return; // mirror still reading: skip this one
    context->CopyResource(s.shared.Get(), frame);
    s.shared_lock->ReleaseSync(0);
    SetEvent(s.wake);
}

}
