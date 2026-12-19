#pragma once

// capture-mirror-v1 (19 Dec 2026): rounds draw in this process's own window, which covers the host's menu
// window. Discord and recorders that were given the menu window ("openVaim") therefore showed the menu during
// rounds. While a round is up, a copy of the picture (at most 60 a second) is shown in a child window of the
// menu window, under the round window: the player never sees it, a capture of the menu window does.
// The copy has its own thread and device. The game only pays for one texture copy per mirrored frame, and it
// skips the frame when the mirror is busy. Any failure turns the mirror off; it never stops a round.

#include <windows.h>

#include <memory>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;

namespace aimval {

class CaptureMirror {
public:
    CaptureMirror(ID3D11Device* game_device, HWND host_window);
    ~CaptureMirror();
    CaptureMirror(const CaptureMirror&) = delete;
    CaptureMirror& operator=(const CaptureMirror&) = delete;

    // Round window shown / about to hide. Any thread.
    void set_active(bool active);
    // The finished frame, before present. Drawing thread only.
    void submit(ID3D11DeviceContext* context, ID3D11Texture2D* frame);

private:
    struct State;
    std::unique_ptr<State> state_;
};

}
