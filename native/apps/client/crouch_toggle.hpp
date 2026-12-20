#pragma once

namespace aimval {

// Edge-toggle rule for the "Crouch mode" setting (openVaim 1.5.0).
// When on, each rising edge of the crouch key flips the toggled state; when off,
// the raw held key is returned and the toggle state resets.
inline bool crouch_toggle_step(bool on, bool pressed, bool& last, bool& toggled)
{
    if (!on) {
        last = pressed;
        toggled = false;
        return pressed;
    }
    const bool edge = pressed && !last;
    last = pressed;
    if (edge) {
        toggled = !toggled;
    }
    return toggled;
}

} // namespace aimval
