#pragma once

#include "av/sim/drill_round.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace aimval {

// app/shooting-error.js:15-38,80-112 at 91eb5be.
struct ShotErrorGraph {
    static constexpr std::size_t capacity = 30;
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

    [[nodiscard]] double scale() const
    {
        double largest = 0;
        for (std::size_t i = 0; i < count; ++i)
            largest = std::max(largest, at(i).movement + at(i).firing);
        constexpr std::array steps{.25, .5, 1., 2., 3., 5., 8., 12., 20., 30., 45.};
        const auto step = std::ranges::lower_bound(steps, largest);
        return step != steps.end() ? *step : std::ceil(largest / 15) * 15;
    }
};

}
