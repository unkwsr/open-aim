#include "av/platform/window.hpp"
#include "av/core/log.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <string>
#include <system_error>

namespace av {
namespace {

constexpr auto window_class = L"AimVal.Main";

struct Monitors {
    std::array<MONITORINFO, 64> entries{};
    unsigned size{};
};

BOOL CALLBACK collect_monitor(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    auto& monitors = *reinterpret_cast<Monitors*>(data);
    if (monitors.size == monitors.entries.size()) {
        return FALSE;
    }
    auto& entry = monitors.entries[monitors.size];
    entry.cbSize = sizeof(entry);
    if (GetMonitorInfoW(monitor, &entry)) {
        ++monitors.size;
    }
    return TRUE;
}

MONITORINFO get_monitor(std::optional<unsigned> index)
{
    Monitors monitors;
    EnumDisplayMonitors(nullptr, nullptr, collect_monitor, reinterpret_cast<LPARAM>(&monitors));
    const auto end = monitors.entries.begin() + monitors.size;
    std::stable_partition(monitors.entries.begin(), end, [](const MONITORINFO& info) {
        return (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    });
    const unsigned selected = index.value_or(2);
    if (selected == 0 || selected > monitors.size) {
        throw std::runtime_error("Requested monitor is unavailable");
    }
    return monitors.entries[selected - 1];
}

[[noreturn]] void window_error(const char* operation)
{
    throw std::system_error(GetLastError(), std::system_category(), operation);
}

}

Window::Window(const WindowOptions& options) : no_activate_(options.no_activate)
{
    // dpi-locked-v1 (18 Dec 2026): a player's engine quit at start with "SetProcessDpiAwarenessContext: Access is
    // denied": Windows had already fixed the process DPI mode (exe Compatibility > high DPI override, or a shim).
    // Not fatal: try the per-thread mode for our window, else keep the mode Windows chose and log it.
    if (!SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) &&
        !AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),
                                      DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)) {
        const auto error = GetLastError();
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        log(LogLevel::warning, "DPI mode locked by Windows (error " + std::to_string(error) +
            "); per-thread per-monitor v2 " +
            (AreDpiAwarenessContextsEqual(GetThreadDpiAwarenessContext(),
                                          DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) ? "on" : "refused"));
    }
    const auto monitor = get_monitor(options.monitor);
    const DWORD style = options.borderless ? WS_POPUP : WS_OVERLAPPEDWINDOW;
    const DWORD ex_style = WS_EX_APPWINDOW | (no_activate_ ? WS_EX_NOACTIVATE : 0);
    RECT rect = options.borderless ? monitor.rcMonitor : monitor.rcWork;
    if (!options.borderless) {
        const auto dx = (rect.right - rect.left) / 8;
        const auto dy = (rect.bottom - rect.top) / 8;
        InflateRect(&rect, -dx, -dy);
    }

    const auto instance = GetModuleHandleW(nullptr);
    WNDCLASSW cls{};
    cls.lpfnWndProc = procedure;
    cls.hInstance = instance;
    cls.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    // stream-window-v1 (18 Dec 2026, user): the round window had no icon and was titled "AimVal", so players
    // streaming on Discord or recording could not tell it apart from the menu window. Same name and icon now.
    cls.hIcon = LoadIconW(instance, L"IDI_AIMVAL");
    cls.lpszClassName = window_class;
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        window_error("RegisterClassW");
    }
    handle_ = CreateWindowExW(ex_style, window_class, L"openVaim", style, rect.left, rect.top,
                              rect.right - rect.left, rect.bottom - rect.top, nullptr,
                              nullptr, instance, this);
    if (!handle_) {
        window_error("CreateWindowExW");
    }
    if (options.hidden) {
        return;
    }
    if (no_activate_) {
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        GetStartupInfoW(&startup);
        // A launcher's startup show command can override the first ShowWindow call.
        if (startup.dwFlags & STARTF_USESHOWWINDOW) {
            SetWindowPos(handle_, nullptr, 0, 0, 0, 0,
                         SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
        } else {
            ShowWindow(handle_, SW_SHOWNOACTIVATE);
        }
    } else {
        ShowWindow(handle_, SW_SHOW);
    }
}

Window::~Window()
{
    DestroyWindow(handle_);
}

bool Window::pump_messages(WindowKeyPresses* presses)
{
    MSG message{};
    // Leave WM_INPUT in the queue for the buffered read.
    while (PeekMessageW(&message, nullptr, 0, WM_INPUT - 1, PM_REMOVE) ||
           PeekMessageW(&message, nullptr, WM_INPUT + 1, 0xffff, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            return false;
        }
        if (presses && message.hwnd == handle_)
            presses->observe(message.message, message.wParam, message.lParam);
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return !closed_;
}

bool Window::focused() const noexcept
{
    return !no_activate_ && GetForegroundWindow() == handle_ && !IsIconic(handle_);
}

LRESULT CALLBACK Window::procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_NCCREATE) {
        const auto create = reinterpret_cast<const CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    const auto self = reinterpret_cast<Window*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (self) {
        switch (message) {
        case WM_CLOSE:
            self->closed_ = true;
            return 0;
        case WM_MOUSEACTIVATE:
            if (self->no_activate_) {
                return MA_NOACTIVATE;
            }
            break;
        case WM_DPICHANGED: {
            const auto& rect = *reinterpret_cast<const RECT*>(lp);
            SetWindowPos(window, nullptr, rect.left, rect.top, rect.right - rect.left,
                         rect.bottom - rect.top, SWP_NOACTIVATE | SWP_NOZORDER);
            return 0;
        }
        default:
            break;
        }
    }
    return DefWindowProcW(window, message, wp, lp);
}

RoundPriority::RoundPriority() noexcept : previous_(GetThreadPriority(GetCurrentThread()))
{
}

void RoundPriority::update(bool active) noexcept
{
    if (previous_ == THREAD_PRIORITY_ERROR_RETURN) return;
    const int desired = active ? std::max(previous_, THREAD_PRIORITY_ABOVE_NORMAL)
                               : THREAD_PRIORITY_NORMAL;
    if (SetThreadPriority(GetCurrentThread(), desired)) changed_ = desired != previous_;
}

RoundPriority::~RoundPriority()
{
    if (changed_) SetThreadPriority(GetCurrentThread(), previous_);
}

std::filesystem::path executable_folder()
{
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const auto length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) {
            window_error("GetModuleFileNameW");
        }
        if (length < path.size()) {
            path.resize(length);
            return std::filesystem::path(path).parent_path();
        }
        path.resize(path.size() * 2);
    }
}

}
