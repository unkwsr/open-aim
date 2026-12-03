#include "av/input/raw_input.hpp"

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

RawInput::~RawInput()
{
    if (captured_) {
        register_devices(nullptr);
        ClipCursor(nullptr);
        while (hidden_ != 0) {
            ShowCursor(TRUE);
            --hidden_;
        }
    }
}

void RawInput::set_capture(bool capture)
{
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
            ClipCursor(nullptr);
            clip_ = {};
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
    if (captured_) {
        RECT rect{};
        POINT origin{};
        if (GetClientRect(window_->handle(), &rect) &&
            ClientToScreen(window_->handle(), &origin)) {
            OffsetRect(&rect, origin.x, origin.y);
            if (!EqualRect(&clip_, &rect) && ClipCursor(&rect)) {
                clip_ = rect;
            }
        }
    }
}

const InputSample& RawInput::drain(bool capture)
{
    begin_sample();
    set_capture(capture && window_ && window_->focused());
    for (;;) {
        UINT size = static_cast<UINT>(buffer_.size());
        const UINT count = GetRawInputBuffer(reinterpret_cast<PRAWINPUT>(buffer_.data()),
                                             &size, sizeof(RAWINPUTHEADER));
        if (count == UINT(-1)) {
            input_error("GetRawInputBuffer");
        }
        if (count == 0) {
            return sample_;
        }
        if (captured_) {
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            consume(buffer_, count, now.QuadPart);
        }
    }
}

void RawInput::begin_sample()
{
    sample_.dx = 0;
    sample_.dy = 0;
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
