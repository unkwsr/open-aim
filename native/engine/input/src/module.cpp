#include "av/input/raw_input.hpp"

#include "av/core/clock.hpp"

#include <commctrl.h>
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <system_error>

namespace av {
namespace {

bool register_devices(HWND window)
{
    const DWORD flags = window ? 0 : RIDEV_REMOVE;
    const RAWINPUTDEVICE devices[] = {
        {0x01, 0x02, window ? RIDEV_NOLEGACY : flags, window},
        {0x01, 0x06, flags, window},
    };
    return RegisterRawInputDevices(devices, ARRAYSIZE(devices), sizeof(RAWINPUTDEVICE)) != FALSE;
}

[[noreturn]] void input_error(const char* action)
{
    throw std::system_error(GetLastError(), std::system_category(), action);
}

void add_angle(double& angle, double& error, double delta)
{
    const double corrected = delta - error;
    const double next = angle + corrected;
    error = (next - angle) - corrected;
    angle = next;
}

}

void detail::MouseClip::on_window_message(UINT message, WPARAM state,
                                          decltype(&ClipCursor) apply) noexcept
{
    if ((message == WM_ACTIVATE && LOWORD(state) == WA_INACTIVE) ||
        (message == WM_SIZE && state == SIZE_MINIMIZED)) {
        update(nullptr, apply);
    }
}

void detail::MouseClip::update(const RECT* bounds, decltype(&ClipCursor) apply,
                               decltype(&GetClipCursor) query) noexcept
{
    if (!bounds) {
        if (clipped_ && apply(nullptr)) clipped_ = false;
        return;
    }
    bool stale = !clipped_ || !EqualRect(&bounds_, bounds);
    if (!stale) {
        RECT current{};
        stale = !query(&current) || !EqualRect(&current, &held_);
    }
    if (stale && apply(bounds)) {
        bounds_ = *bounds;
        held_ = *bounds;
        RECT now{};
        if (query(&now)) held_ = now;
        clipped_ = true;
    }
}

RawInput::RawInput(const Window* window) : window_(window)
{
    if (window_ && !SetWindowSubclass(window_->handle(), window_message, 0,
                                      reinterpret_cast<DWORD_PTR>(this))) {
        throw std::runtime_error("Could not register raw input window notifications");
    }
}

LRESULT CALLBACK RawInput::window_message(HWND window, UINT message, WPARAM state,
                                          LPARAM data, UINT_PTR, DWORD_PTR self)
{
    reinterpret_cast<RawInput*>(self)->clip_.on_window_message(message, state);
    return DefSubclassProc(window, message, state, data);
}

RawInput::~RawInput()
{
    if (window_) RemoveWindowSubclass(window_->handle(), window_message, 0);
    clip_.update(nullptr);
    if (captured_) {
        register_devices(nullptr);
        while (hidden_ != 0) {
            ShowCursor(TRUE);
            --hidden_;
        }
    }
}

void RawInput::set_capture(bool capture)
{
    if (!capture) clip_.update(nullptr);
    if (capture != captured_) {
        if (!register_devices(capture ? window_->handle() : nullptr)) {
            input_error("RegisterRawInputDevices");
        }
        captured_ = capture;
        if (capture) {
            do {
                ++hidden_;
            } while (ShowCursor(FALSE) >= 0);
        } else {
            while (hidden_ != 0) {
                ShowCursor(TRUE);
                --hidden_;
            }
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            for (unsigned key = 0; key < held_.size(); ++key) {
                if (held_[key]) {
                    edge(key, false, now.QuadPart);
                }
            }
        }
    }
    if (capture) {
        RECT rect{};
        POINT origin{};
        if (GetClientRect(window_->handle(), &rect) &&
            ClientToScreen(window_->handle(), &origin)) {
            OffsetRect(&rect, origin.x, origin.y);
            clip_.update(&rect);
        }
    }
}

void RawInput::drain_buffered()
{
    for (;;) {
        UINT size = static_cast<UINT>(buffer_.size());
        const UINT count = GetRawInputBuffer(reinterpret_cast<PRAWINPUT>(buffer_.data()),
                                             &size, sizeof(RAWINPUTHEADER));
        if (count == UINT(-1)) {
            input_error("GetRawInputBuffer");
        }
        if (count == 0) {
            break;
        }
        if (captured_) {
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            consume(buffer_, count, now.QuadPart);
        }
    }
}

void RawInput::drain_messages()
{
    // The window pump leaves WM_INPUT in the queue, so this is the only place it is read.
    MSG message{};
    while (PeekMessageW(&message, nullptr, WM_INPUT, WM_INPUT, PM_REMOVE)) {
        UINT size = static_cast<UINT>(buffer_.size());
        const UINT bytes = GetRawInputData(reinterpret_cast<HRAWINPUT>(message.lParam), RID_INPUT,
                                           buffer_.data(), &size, sizeof(RAWINPUTHEADER));
        // A report whose data is already gone (device removed) is skipped, not an error.
        if (bytes == UINT(-1) || bytes == 0 || !captured_) {
            continue;
        }
        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        consume(std::span<const std::byte>(buffer_.data(), bytes), 1, now.QuadPart);
    }
}

const InputSample& RawInput::drain(bool capture)
{
    begin_sample();
    set_capture(capture && window_ && window_->focused());
    if (buffered_) {
        drain_buffered();
    } else {
        drain_messages();
    }
    if (retimer_.enabled()) {
        if (!captured_) {
            // Menus use the cursor; pending smooth-aim movement is dropped.
            retimer_.clear();
        } else {
            // A mouse press flushes pending movement so a shot uses the latest
            // aim (upstream drains with 'flush' on mousedown).
            bool mouse_press = false;
            for (const auto& edge : sample_.edges) {
                if (edge.down && edge.key >= VK_LBUTTON && edge.key <= VK_XBUTTON2) {
                    mouse_press = true;
                    break;
                }
            }
            const double now_ms = static_cast<double>(monotonic_ns()) / 1'000'000.0;
            retimer_.feed(sample_.dx, sample_.dy, now_ms);
            const MouseRetimer::Delta delta =
                retimer_.take(now_ms - MouseRetimer::delay_ms, mouse_press);
            sample_.dx = delta.dx;
            sample_.dy = delta.dy;
        }
    }
    return sample_;
}

void RawInput::begin_sample()
{
    sample_.dx = 0;
    sample_.dy = 0;
    sample_.wheel = 0;
    sample_.edges.clear();
}

void RawInput::edge(unsigned key, bool down, std::int64_t qpc)
{
    if (key >= 255 || held_[key] == down) {
        return;
    }
    held_[key] = down;
    sample_.edges.push_back({key, down, qpc});
}

void RawInput::consume(std::span<const std::byte> bytes, unsigned count, std::int64_t qpc)
{
    constexpr auto payload_offset = offsetof(RAWINPUT, data);
    for (unsigned i = 0; i < count; ++i) {
        RAWINPUTHEADER header{};
        if (bytes.size() < sizeof(header)) {
            throw std::runtime_error("Truncated raw input header");
        }
        std::memcpy(&header, bytes.data(), sizeof(header));
        if (header.dwSize < payload_offset || header.dwSize > bytes.size()) {
            throw std::runtime_error("Invalid raw input record size");
        }
        const auto* data = bytes.data() + payload_offset;
        const auto payload_size = header.dwSize - payload_offset;

        if (header.dwType == RIM_TYPEKEYBOARD && payload_size >= sizeof(RAWKEYBOARD)) {
            RAWKEYBOARD key{};
            std::memcpy(&key, data, sizeof(key));
            unsigned code = key.VKey;
            const bool extended = (key.Flags & RI_KEY_E0) != 0;
            if (code == VK_SHIFT) {
                code = MapVirtualKeyW(key.MakeCode, MAPVK_VSC_TO_VK_EX);
            } else if (code == VK_CONTROL) {
                code = extended ? VK_RCONTROL : VK_LCONTROL;
            } else if (code == VK_MENU) {
                code = extended ? VK_RMENU : VK_LMENU;
            }
            if (code != 0) {
                edge(code, (key.Flags & RI_KEY_BREAK) == 0, qpc);
            }
        } else if (header.dwType == RIM_TYPEMOUSE && payload_size >= sizeof(RAWMOUSE)) {
            RAWMOUSE mouse{};
            std::memcpy(&mouse, data, sizeof(mouse));
            if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) == 0) {
                sample_.dx += mouse.lLastX;
                sample_.dy += mouse.lLastY;
            }
            constexpr unsigned buttons[] = {
                VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2
            };
            for (unsigned index = 0; index < std::size(buttons); ++index) {
                const unsigned down = RI_MOUSE_LEFT_BUTTON_DOWN << (2 * index);
                if (mouse.usButtonFlags & down) {
                    edge(buttons[index], true, qpc);
                }
                if (mouse.usButtonFlags & (down << 1)) {
                    edge(buttons[index], false, qpc);
                }
            }
            if (mouse.usButtonFlags & RI_MOUSE_WHEEL) {
                // High resolution wheels report partial notches, so they add up to whole
                // notches and a turn the other way drops the partial remainder.
                const int delta = static_cast<short>(mouse.usButtonData);
                if ((delta > 0) != (wheel_rest_ > 0)) wheel_rest_ = 0;
                wheel_rest_ += delta;
                sample_.wheel += wheel_rest_ / WHEEL_DELTA;
                wheel_rest_ %= WHEEL_DELTA;
            }
        }
        if (i + 1 < count) {
            const auto alignment = alignof(RAWINPUT);
            const auto stride = (std::size_t{header.dwSize} + alignment - 1) & ~(alignment - 1);
            if (stride > bytes.size()) {
                throw std::runtime_error("Truncated raw input padding");
            }
            bytes = bytes.subspan(stride);
        }
    }
}

void ViewAngles::apply_look(const InputSample& sample, double degrees_per_count,
                            double pitch_limit, double zoom, bool invert)
{
    const double scale = degrees_per_count * zoom;
    add_angle(yaw, yaw_error_, -static_cast<double>(sample.dx) * scale);
    add_angle(pitch, pitch_error_, -static_cast<double>(sample.dy) * scale * (invert ? -1 : 1));
    if (pitch < -pitch_limit || pitch > pitch_limit) {
        pitch = std::clamp(pitch, -pitch_limit, pitch_limit);
        pitch_error_ = 0;
    }
}

}
