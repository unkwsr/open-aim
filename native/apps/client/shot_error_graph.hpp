#pragma once

#include "av/sim/drill_round.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace aimval {

// app/shooting-error.js:15-38,80-112 at 91eb5be.
// Degrees, movement and spray together.
[[nodiscard]] inline double shot_error_total(const av::sim::DrillResult::ErrorSample& shot)
{
    return shot.movement + shot.firing;
}

struct ShotErrorGraph {
    static constexpr std::size_t capacity = 42; // 3 px a shot in VALORANT's 126.5 px frame
    using Sample = av::sim::DrillResult::ErrorSample;
    std::array<Sample, capacity> samples{};
    std::size_t count{}, next{};

    void push(Sample sample)
    {
        samples[next] = sample;
        next = (next + 1) % capacity;
        count = std::min(count + 1, capacity);
    }

    [[nodiscard]] const Sample& at(std::size_t index) const
    {
        return samples[(next + capacity - count + index) % capacity];
    }
};

}
