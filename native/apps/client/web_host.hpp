#pragma once

// web-host-v1 (22 Dec 2026, webview2-engine-plan.md step 2): the menus inside this program. A second thread owns the
// menu window with a WebView2 view and runs the game's background program (node aim-core.js, original/app). Rounds use
// host mode exactly as with Electron: this thread's window is the owner, aim-core is the pipe server.
// Own thread, because engine setup and map loads keep the main thread busy for seconds.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace aimval {

struct WebHostOptions {
    std::filesystem::path app;  // folder with aim-core.js
    std::filesystem::path node; // node.exe
    std::filesystem::path log;  // aim-core's own log lines
    std::wstring core_args;     // extra aim-core arguments (tests: --port=N)
    bool offscreen{};           // tests: the window stays outside every screen and never takes the foreground
};

struct WebEngineStart {
    std::wstring pipe;
    std::vector<std::pair<std::wstring, std::wstring>> env;
};

class WebHost {
public:
    explicit WebHost(WebHostOptions options);
    ~WebHost();
    WebHost(const WebHost&) = delete;
    WebHost& operator=(const WebHost&) = delete;

    // Blocks until aim-core wants the engine. Empty: the game was closed before that.
    [[nodiscard]] std::optional<WebEngineStart> wait_engine();
    [[nodiscard]] HWND window() const noexcept;
    // The round window covers the menu (true) or is about to give way to it (false). Any thread.
    void round_visible(bool visible) noexcept;
    // The engine failed; the menus stay open and say so. Returns once the player closes the game.
    void engine_failed(const std::string& why);
    // The engine is done: close everything (and start again when the page asked for a restart).
    void finish();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
