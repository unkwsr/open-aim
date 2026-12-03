#pragma once

#include "av/net/transport.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>

namespace av::server {

inline constexpr int tickRate = net::tickRate;

struct TickHealth {
    std::uint64_t ticks = 0;
    std::uint64_t late = 0;
    std::chrono::nanoseconds total{};
    std::chrono::nanoseconds maximum{};
};

template <class Clock>
class TickScheduler {
public:
    using TimePoint = typename Clock::time_point;
    static constexpr auto period = std::chrono::nanoseconds(1'000'000'000 / tickRate);

    explicit TickScheduler(TimePoint epoch) : epoch_(epoch) {}

    [[nodiscard]] TimePoint deadline() const
    {
        return epoch_ + std::chrono::duration_cast<typename Clock::duration>(
            period * static_cast<std::int64_t>(ticks_));
    }

    [[nodiscard]] std::uint64_t tick() const { return ticks_; }

    void finish(TimePoint started, TimePoint finished)
    {
        ++ticks_;
        ++health_.ticks;
        if (finished > deadline()) {
            ++health_.late;
        }
        const auto work = std::chrono::duration_cast<std::chrono::nanoseconds>(
            finished - started);
        health_.total += work;
        health_.maximum = std::max(health_.maximum, work);
    }

    TickHealth take_health()
    {
        const auto result = health_;
        health_ = {};
        return result;
    }

private:
    TimePoint epoch_;
    std::uint64_t ticks_ = 0;
    TickHealth health_;
};

} // namespace av::server
