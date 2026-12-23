#pragma once

#include "av/core/reload_timing.hpp"
#include <algorithm>

namespace av::vm {
// Source phase in the stock, 153-frame Compact FP/GN reload pair. Keep the original
// timeline through the magazine seat and finish on exactly the original final pose.
[[nodiscard]] inline float bandit_reload_phase(float phase)
{
    constexpr auto marker = av::reload::timing("bandit");
    constexpr float last = marker.last, seat = marker.seat, end = marker.active_end;
    const float frame = phase * last;
    if (frame <= seat || frame >= end) return phase;

    // At 102 the wrists are within 0.1 cm of their final pose; after 105 only the scale
    // tracks on the thumb pads still exceed the pack's settling tolerance.
    constexpr float quiet = 102.f, hand_end = 106.f;
    const float u = (frame - seat) / (end - seat);
    const float remaining = 1.f - u;
    // Preserve speed at the seat, then let the authored return fill the recovery.
    const float hand = seat + u * (hand_end - seat) + (end - hand_end) * u * remaining * remaining;
    const float t = std::clamp((hand - quiet) / (hand_end - quiet), 0.f, 1.f);
    return (hand + (end - hand_end) * t * t * (3.f - 2.f * t)) / last;
}
}
