#pragma once

#include <cstdint>

namespace av {

class Rng {
public:
    explicit Rng(std::uint64_t seed, std::uint64_t stream = 0) noexcept;

    std::uint32_t next_u32() noexcept;
    // Advances the parent to seed the child and select its stream.
    Rng split() noexcept;

    // Both endpoints are inclusive.
    std::int32_t uniform_int(std::int32_t min, std::int32_t max);
    // For distinct endpoints, the upper bound is exclusive.
    float uniform_float(float min = 0.0f, float max = 1.0f);

private:
    std::uint64_t next_u64() noexcept;
    std::uint64_t state_ = 0;
    std::uint64_t increment_;
};

}
