#pragma once

namespace aimval {

// Escape overlay for a running online session. The session keeps stepping while
// the overlay or its Settings screen is open, so only an explicit Leave exits.
struct MatchOverlayState {
    bool open{};
    bool settings{};

    [[nodiscard]] bool visible() const { return open && !settings; }
    // Gameplay input is suppressed for the whole overlay, Settings included.
    [[nodiscard]] bool blocks_gameplay() const { return open; }

    // Escape closes Settings first, then the overlay. It never leaves the match.
    void toggle()
    {
        if (settings) {
            settings = false;
        } else {
            open = !open;
        }
    }

    [[nodiscard]] bool enter_settings()
    {
        if (!open) return false;
        settings = true;
        return true;
    }

    void leave_settings() { settings = false; }

    void close()
    {
        open = false;
        settings = false;
    }
};

} // namespace aimval
