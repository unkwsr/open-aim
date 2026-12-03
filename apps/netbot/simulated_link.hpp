#pragma once

#include "av/core/rng.hpp"
#include "av/net/client.hpp"

#include <deque>

namespace av::netbot {

struct Delivery {
    net::Tick due;
    std::size_t player;
    bool toServer;
    std::string packet;
};

class SimulatedLink {
public:
    explicit SimulatedLink(int oneWayMicros)
        : delay_(static_cast<net::Tick>(
              (oneWayMicros * net::tickRate + 999'999) / 1'000'000)) {}

    void send(net::Tick now, std::size_t player, bool toServer, std::string_view packet)
    {
        ++sent;
        if (random_.uniform_int(1, 100) <= lossPercent) {
            ++dropped;
            return;
        }
        deliveries_.push_back({now + delay_, player, toServer, std::string(packet)});
    }

    template <class Receive>
    void deliver(net::Tick now, Receive receive)
    {
        while (!deliveries_.empty() && deliveries_.front().due <= now) {
            auto delivery = std::move(deliveries_.front());
            deliveries_.pop_front();
            receive(delivery);
        }
    }

    static constexpr int lossPercent = 2;
    [[nodiscard]] net::Tick delay() const { return delay_; }
    int sent = 0;
    int dropped = 0;

private:
    net::Tick delay_;
    Rng random_{587217};
    std::deque<Delivery> deliveries_;
};

} // namespace av::netbot
