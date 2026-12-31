#pragma once

#include "av/sim/scene_doc.hpp"

#include <cstddef>
#include <cstdint>

namespace av::sim::drill_detail {

// port: app/site/next/js/BiMsX6Xn.js (beautified 46813-46835) @f74986c
struct Random {
    std::uint32_t seed = 0;
    std::uint32_t state = seed;

    double next()
    {
        state += 1831565813u;
        auto value = (state ^ (state >> 15)) * (state | 1u);
        value ^= value + (value ^ (value >> 7)) * (value | 61u);
        return static_cast<double>(value ^ (value >> 14)) / 4294967296.0;
    }

    [[nodiscard]] Random fork(std::uint32_t salt) const
    {
        return {(seed ^ salt) * 2654435761u ^ (salt << 16)};
    }

    double range(SceneRange range) { return range.min + next() * (range.max - range.min); }
    std::size_t index(std::size_t count) { return static_cast<std::size_t>(next() * count); }
};

} // namespace av::sim::drill_detail
