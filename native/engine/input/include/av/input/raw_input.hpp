#pragma once

#include "av/input/mouse_retimer.hpp"
#include "av/platform/window.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace av {

struct KeyEdge {
    unsigned key;
    bool down;
    std::int64_t qpc;
};

struct InputSample {
    std::int64_t dx{};
    std::int64_t dy{};
    std::vector<KeyEdge> edges;
    // Mouse wheel notches this sample, positive for wheel up. Last, so {dx, dy, edges}
    // initializers stay valid.
    int wheel{};
    // Keep both directions even when opposite notches cancel in one frame.
    bool wheel_up{}, wheel_down{};
};

namespace detail {
class MouseClip {
public:
    void on_window_message(UINT message, WPARAM state,
                           decltype(&ClipCursor) apply = ClipCursor) noexcept;
    void update(const RECT* bounds,
                decltype(&ClipCursor) apply = ClipCursor,
                decltype(&GetClipCursor) query = GetClipCursor) noexcept;

private:
    RECT bounds_{};
    // The clip Windows reported right after ours was applied. Another program that lifts or
    // changes the clip makes the current one differ, and the next update puts ours back.
    RECT held_{};
    bool clipped_{};
};
}

// physical-keys-v1 (19 Dec 2026, user: AZERTY keybinds did nothing): binds name a key by its position, as the web
// does (KeyW -> 'W'), so typing keys are read by scan code. The key right of Tab is 'Q' on every layout, also where
// Windows calls it 'A'. Everything in the client uses these position codes; only labels and key polling ask the layout.
[[nodiscard]] unsigned physical_key(unsigned scan, bool extended, unsigned layout_key) noexcept;
// Position code -> the Windows key code it has in the layout of the window in front (or the given one).
[[nodiscard]] unsigned layout_key(unsigned physical, HKL layout = nullptr) noexcept;
[[nodiscard]] bool physical_key_down(unsigned physical) noexcept; // GetAsyncKeyState by position
// What is printed on the key (ASCII), or 0 when it is not a typing key or prints something else.
[[nodiscard]] char key_print(unsigned physical) noexcept;

class RawInput {
public:
    explicit RawInput(const Window* window);
    ~RawInput();
    RawInput(const RawInput&) = delete;
    RawInput& operator=(const RawInput&) = delete;

    const InputSample& drain(bool capture);
    // Hand the cursor to an overlay without clearing releases already read in this frame.
    void release_capture() { set_capture(false); }

    // VALORANT's Raw Input Buffer setting (patch 3.07). On reads every pending report with
    // GetRawInputBuffer, off reads one WM_INPUT message at a time with GetRawInputData. Both
    // empty the whole queue once per drain, so the counts and when they are read are the same.
    void set_buffered(bool buffered) noexcept { buffered_ = buffered; }
    [[nodiscard]] bool buffered() const noexcept { return buffered_; }

    void begin_sample();
    // Complete a captured batch after all calls to consume() for this frame.
    void finish_sample(double now_ms);
    void consume(std::span<const std::byte> bytes, unsigned count, std::int64_t qpc);

    [[nodiscard]] const InputSample& sample() const noexcept { return sample_; }

    // openVaim 1.5.0 Smooth aim (mouse-retime-v1). Off by default; when on, the
    // drained mouse counts are spread over the frame span with a short delay.
    void set_smooth_aim(bool enabled) noexcept { retimer_.set_enabled(enabled); }
    [[nodiscard]] bool smooth_aim() const noexcept { return retimer_.enabled(); }
    void flush_on_fire(unsigned key);

private:
    static LRESULT CALLBACK window_message(HWND window, UINT message, WPARAM state,
                                           LPARAM data, UINT_PTR id, DWORD_PTR self);
    void set_capture(bool capture);
    void drain_buffered();
    void drain_messages();
    void edge(unsigned key, bool down, std::int64_t qpc);

    const Window* window_;
    std::bitset<256> held_;
    InputSample sample_;
    int wheel_rest_{};
    alignas(RAWINPUT) std::array<std::byte, 64 * 1024> buffer_{};
    detail::MouseClip clip_;
    MouseRetimer retimer_;
    std::vector<MouseRetimer::Delta> mouse_reports_;
    unsigned hidden_{};
    bool captured_{};
    bool buffered_{false};
};

class ViewAngles {
public:
    void apply_look(const InputSample& sample, double degrees_per_count, double pitch_limit,
                    double zoom = 1, bool invert = false);
    double yaw{};
    double pitch{};

private:
    double yaw_error_{};
    double pitch_error_{};
};

}
