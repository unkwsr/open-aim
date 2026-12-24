#pragma once

#include "av/core/reload_timing.hpp"
#include <algorithm>

namespace av::vm {
// Source phase for the stock 153-frame Compact FP/GN pair. Only retime the
// viewmodel: the animation markers and the simulation's reload clock are separate.
[[nodiscard]] inline float bandit_reload_phase(float phase)
{
    constexpr auto marker = av::reload::timing("bandit");
    constexpr float last = marker.last, end = marker.active_end;
    if (phase <= 0.f || phase >= end / last) return phase;

    // Frames 0..106 contain the hand action. Play them at an even pace instead
    // of squeezing magazine removal and insertion into the first half-second.
    constexpr float quiet = 102.f, hand_end = 106.f;
    float hand = phase * last * hand_end / end;

    // The exported left hand crosses nearly 38 cm between frames 27 and 28.
    // Give that transfer more display time without moving any keys or changing
    // the neighboring release and contact cues. Both joins keep their velocity.
    constexpr float center = 27.5f, radius = 7.5f;
    const float d = (hand - center) / radius;
    if (d > -1.f && d < 1.f) {
        const float window = 1.f - d * d;
        hand -= .6f * (hand - center) * window * window;
    }

    // Only the thumb pads still have appreciable scale keys in the quiet tail.
    const float u = std::clamp((hand - quiet) / (hand_end - quiet), 0.f, 1.f);
    return (hand + (end - hand_end) * u * u * (3.f - 2.f * u)) / last;
}
}
