#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

// Escape overlay for a running session. Gameplay input and local drill
// simulation pause while the overlay or its Settings screen is open.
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

// Map-specific drills with authored spots only run on their own map, so
// switching maps is disabled there instead of inventing spawns.
[[nodiscard]] inline std::vector<std::string> local_available_maps(
    bool map_specific, std::string_view current_map,
    std::span<const std::string_view> all_maps)
{
    if (map_specific) {
        return {};
    }
    std::vector<std::string> out;
    for (const auto id : all_maps) {
        if (id != current_map) {
            out.emplace_back(id);
        }
    }
    return out;
}

} // namespace aimval
