#pragma once

#include <functional>

namespace aimval {

struct ScrollAction {
    bool jump{};
    // +1 cycles to the next slot (wheel down), -1 to the previous one, 0 none.
    int cycle{};
};

// mode follows PlayerSettings::scroll_jump: 0 off, 1 wheel up, 2 wheel down, 3 both.
// A direction used for jumping never also cycles weapons.
inline ScrollAction scroll_action(int wheel, int mode, bool cycle)
{
    if (wheel == 0) return {};
    const bool up = wheel > 0;
    const bool jump = mode == 3 || (up ? mode == 1 : mode == 2);
    if (jump) return {true, 0};
    return {false, cycle ? (up ? -1 : 1) : 0};
}

// The next held slot from current in the direction step, skipping empty slots.
inline int cycle_slot(int current, int step, int slots, const std::function<bool(int)>& held)
{
    for (int i = 1; i < slots; ++i) {
        const int slot = ((current + step * i) % slots + slots) % slots;
        if (held(slot)) return slot;
    }
    return current;
}

}
