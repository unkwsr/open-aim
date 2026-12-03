#pragma once

#include "av/net/rooms.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>

namespace av::server {

struct RoomTickSample {
    std::chrono::steady_clock::time_point wall;
    std::uint64_t cpu;
};

class RoomProfile {
public:
    [[nodiscard]] static RoomTickSample sample();
    void record(RoomTickSample start, std::size_t rooms);
    void record_storage(net::DuelStorage storage);
    void report() const;

private:
    std::size_t roomTicks_ = 0;
    std::uint64_t cpu_ = 0;
    std::chrono::nanoseconds wall_{};
    net::DuelStorage duelStorage_;
};

} // namespace av::server
