#pragma once

#include "ingame_hud.hpp"
#include "av/input/raw_input.hpp"

#include <atomic>
#include <span>

namespace aimval {

// A fresh instance per load keeps held keys, drag state and queued seeks local to one run.
struct WatchControls {
    // replay-controls-v1 (16 Dec 2026): Watch controls. Space pause, Left/Right 5 s, Up/Down speed,
    // 0-9 jump to 0-90 %, the restart key back to the start.
    double speed = 1.0;
    bool paused = false;
    std::vector<std::size_t> kills; // kill ticks seen so far (kept over seek rebuilds)
    std::string name;
    std::optional<double> pending_seek; // a host "watch-control" seek, applied at the next input step
    // Cursor control: the mouse is not captured while watching, so keys come from GetAsyncKeyState
    // (window focused only) and the bar takes clicks and drags.
    std::array<bool, 256> keys_held{};
    bool click_held = false, dragging = false;
    int hover = -1;
    std::optional<float> scrub;

    // replay-controls-v1: the page's Watch controls (same as the keys): {seek: seconds, speed, paused}.
    void apply(const nlohmann::json& m) {
        if (m.contains("seek") && m["seek"].is_number()) pending_seek = m["seek"].get<double>();
        if (m.contains("speed") && m["speed"].is_number()) {
            const double v = m["speed"].get<double>();
            for (const double s : {.25, .5, 1., 2., 4.}) if (std::abs(v - s) < 1e-6) speed = s;
        }
        if (m.contains("paused") && m["paused"].is_boolean()) paused = m["paused"].get<bool>();
    }

    struct Action {
        std::optional<double> seek;
        bool pause_menu = false;
    };

    Action poll(const av::Window& window, const nlohmann::json& binds,
                unsigned width, unsigned height, const std::array<std::atomic<float>, 4>& shown_frame,
                std::size_t pos, std::size_t size)
    {
        auto replay_seek = pending_seek;
        pending_seek.reset();
        bool replay_to_pause = false;
        const double duration = static_cast<double>(size) * av::sim::tick_seconds;
        double at = static_cast<double>(pos) * av::sim::tick_seconds;
        static constexpr std::array<double, 5> speeds{.25, .5, 1., 2., 4.};
        const auto bound = [&](const char* bind, unsigned vk) {
            if (!binds.contains(bind)) return false;
            for (const auto& key : binds.at(bind))
                if (key.is_number_integer() && key.get<long long>() == static_cast<long long>(vk)) return true;
            return false;
        };
        // Pressed this frame (the window must be focused: GetAsyncKeyState sees every window).
        std::vector<unsigned> pressed;
        const bool focused = window.focused();
        const auto poll_key = [&](unsigned vk) {
            const bool now = focused && av::physical_key_down(vk);
            if (now && !keys_held[vk]) pressed.push_back(vk);
            keys_held[vk] = now;
        };
        for (const unsigned vk : {unsigned(VK_SPACE), unsigned(VK_LEFT), unsigned(VK_RIGHT), unsigned(VK_UP),
                                  unsigned(VK_DOWN), unsigned(VK_ESCAPE)}) poll_key(vk);
        for (unsigned vk = '0'; vk <= '9'; ++vk) poll_key(vk);
        for (unsigned vk = VK_NUMPAD0; vk <= VK_NUMPAD9; ++vk) poll_key(vk);
        if (binds.contains("restart"))
            for (const auto& key : binds.at("restart"))
                if (key.is_number_integer() && key.get<long long>() > 0 && key.get<long long>() < 256 &&
                    key.get<long long>() != VK_LBUTTON) poll_key(static_cast<unsigned>(key.get<long long>()));
        // The bar under the cursor (same pixels the HUD draws in; see the buy menu for the mapping).
        hover = -1;
        POINT cursor{};
        RECT client{};
        if (focused && GetCursorPos(&cursor) && ScreenToClient(window.handle(), &cursor) &&
            GetClientRect(window.handle(), &client) && client.right > 0 && client.bottom > 0) {
            float x = float(cursor.x) * float(width) / float(client.right);
            float y = float(cursor.y) * float(height) / float(client.bottom);
            float hud_w = float(width), hud_h = float(height);
            if (shown_frame[2] > 0 && shown_frame[3] > 0) {
                x -= shown_frame[0];
                y -= shown_frame[1];
                hud_w = shown_frame[2];
                hud_h = shown_frame[3];
            }
            const auto lay = ReplayBarLayout::at(hud_w, hud_h);
            hover = lay.hit(x, y);
            const bool click = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            const bool click_edge = click && !click_held;
            click_held = click;
            if (click_edge) {
                if (hover == ReplayBarLayout::play) paused = !paused;
                else if (hover >= ReplayBarLayout::speed0 && hover < ReplayBarLayout::speed0 + 5)
                    speed = ReplayBarLayout::speeds[static_cast<std::size_t>(hover - ReplayBarLayout::speed0)];
                else if (hover == ReplayBarLayout::timeline) dragging = true;
            }
            if (dragging) {
                scrub = lay.time_at(x, static_cast<float>(duration));
                if (!click) { // let go: jump there
                    dragging = false;
                    replay_seek = at = *scrub;
                    scrub.reset();
                }
            }
        } else {
            click_held = false;
            if (dragging && scrub) replay_seek = at = *scrub;
            dragging = false;
            scrub.reset();
        }
        for (const unsigned k : pressed) {
            if (k == VK_ESCAPE) { replay_to_pause = true; continue; }
            if (bound("restart", k)) { replay_seek = 0.; at = 0.; paused = false; }
            else if (k == VK_SPACE) paused = !paused;
            else if (k == VK_LEFT) { at = std::max(0., replay_seek.value_or(at) - 5.); replay_seek = at; }
            else if (k == VK_RIGHT) { at = std::min(duration, replay_seek.value_or(at) + 5.); replay_seek = at; }
            else if (k == VK_UP || k == VK_DOWN) {
                auto it = std::ranges::find(speeds, speed);
                std::size_t i = it == speeds.end() ? 2 : static_cast<std::size_t>(it - speeds.begin());
                if (k == VK_UP && i + 1 < speeds.size()) ++i;
                if (k == VK_DOWN && i > 0) --i;
                speed = speeds[i];
            } else if ((k >= '0' && k <= '9') || (k >= VK_NUMPAD0 && k <= VK_NUMPAD9)) {
                const unsigned digit = k >= VK_NUMPAD0 ? k - VK_NUMPAD0 : k - '0';
                at = duration * digit / 10.;
                replay_seek = at;
            }
        }
        return {replay_seek, replay_to_pause};
    }

    ReplayHud hud(std::size_t pos, std::size_t size, std::span<const std::size_t> current_kills) const
    {
        ReplayHud rp;
        rp.name = name;
        rp.seconds = static_cast<float>(static_cast<double>(pos) * av::sim::tick_seconds);
        rp.duration = static_cast<float>(static_cast<double>(size) * av::sim::tick_seconds);
        rp.speed = static_cast<float>(speed);
        rp.paused = paused;
        rp.hover = hover;
        rp.scrub = scrub;
        for (const auto t : kills) rp.kills.push_back(static_cast<float>(static_cast<double>(t) * av::sim::tick_seconds));
        for (const auto t : current_kills)
            if (std::ranges::find(kills, t) == kills.end())
                rp.kills.push_back(static_cast<float>(static_cast<double>(t) * av::sim::tick_seconds));
        return rp;
    }
};

} // namespace aimval
