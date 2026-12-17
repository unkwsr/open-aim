#include "av/core/clock.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <chrono>
#endif

namespace av {

std::uint64_t monotonic_ns() noexcept
{
#ifdef _WIN32
    static const auto frequency = [] {
        LARGE_INTEGER value{};
        QueryPerformanceFrequency(&value);
        return static_cast<std::uint64_t>(value.QuadPart);
    }();
    static const auto origin = [] {
        LARGE_INTEGER value{};
        QueryPerformanceCounter(&value);
        return value.QuadPart;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    const auto ticks = static_cast<std::uint64_t>(now.QuadPart - origin);
    constexpr std::uint64_t ns_per_second = 1'000'000'000;
    return (ticks / frequency) * ns_per_second +
           ((ticks % frequency) * ns_per_second) / frequency;
#else
    using Clock = std::chrono::steady_clock;
    static const auto origin = Clock::now();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - origin).count());
#endif
}

}
