#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>
#include <optional>

namespace av {

struct WindowOptions {
    // Monitor numbers are one-based, with the primary screen first.
    std::optional<unsigned> monitor{1};
    bool borderless{true};
    bool no_activate{};
    bool hidden{};
};

class Window {
public:
    explicit Window(const WindowOptions& options);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] HWND handle() const noexcept { return handle_; }
    [[nodiscard]] bool pump_messages();
    [[nodiscard]] bool focused() const noexcept;

private:
    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp);
    HWND handle_{};
    bool no_activate_{};
    bool closed_{};
};

class RoundPriority {
public:
    RoundPriority() noexcept;
    void update(bool active) noexcept;
    ~RoundPriority();
    RoundPriority(const RoundPriority&) = delete;
    RoundPriority& operator=(const RoundPriority&) = delete;

private:
    int previous_;
    bool changed_{};
};

[[nodiscard]] std::filesystem::path executable_folder();

}
