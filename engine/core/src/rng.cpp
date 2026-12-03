#include "av/core/rng.hpp"

#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace av {

// PCG XSH RR 64/32 seeding and output from https://www.pcg-random.org/using-pcg-c-basic.html.
Rng::Rng(std::uint64_t seed, std::uint64_t stream) noexcept
    : increment_((stream << 1) | 1)
{
    next_u32();
    state_ += seed;
    next_u32();
}

std::uint32_t Rng::next_u32() noexcept
{
    const auto old_state = state_;
    state_ = old_state * 6364136223846793005ULL + increment_;
    const auto bits = static_cast<std::uint32_t>(((old_state >> 18) ^ old_state) >> 27);
    return std::rotr(bits, static_cast<int>(old_state >> 59));
}

std::uint64_t Rng::next_u64() noexcept
{
    const auto high = static_cast<std::uint64_t>(next_u32());
    return (high << 32) | next_u32();
}

Rng Rng::split() noexcept
{
    const auto seed = next_u64();
    const auto stream = next_u64();
    return Rng(seed, stream);
}

std::int32_t Rng::uniform_int(std::int32_t min, std::int32_t max)
{
    if (min > max) {
        throw std::invalid_argument("uniform_int requires min <= max");
    }
    const auto width = static_cast<std::int64_t>(max) - min + 1;
    if (width > std::numeric_limits<std::uint32_t>::max()) {
        return static_cast<std::int32_t>(static_cast<std::int64_t>(min) + next_u32());
    }

    const auto bound = static_cast<std::uint32_t>(width);
    const auto threshold = (0u - bound) % bound;
    auto value = next_u32();
    while (value < threshold) {
        value = next_u32();
    }
    return static_cast<std::int32_t>(static_cast<std::int64_t>(min) + value % bound);
}

float Rng::uniform_float(float min, float max)
{
    if (!std::isfinite(min) || !std::isfinite(max) || min > max || !std::isfinite(max - min)) {
        throw std::invalid_argument("uniform_float requires finite bounds with min <= max");
    }
    const float unit = static_cast<float>(next_u32() >> 8) * 0x1p-24f;
    // Not std::lerp: its formula differs between MSVC's STL and libstdc++, which would
    // break replays shared by the Windows client and the Linux server.
    const float value = min + (max - min) * unit;
    return value < max ? value : std::nextafter(max, min);
}

}
