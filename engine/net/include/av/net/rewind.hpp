#pragma once

#include "av/net/moves.hpp"
#include "av/net/snapshots.hpp"

#include <string>

namespace av::net {

inline constexpr Tick rewindTicks = 32; // 250 ms at 128 Hz, covers max buffer (4 ticks) + RTT.

struct Bounds {
    std::array<double, 3> min{};
    std::array<double, 3> max{};
};

struct PlayerHitboxes {
    std::uint64_t id = 0;
    std::array<Bounds, 16> bounds{};
    std::size_t count = 0;
    std::optional<sim::PlayerState> pose;
};

using Hitboxes = std::array<PlayerHitboxes, roomCapacity>;

struct ViewSpan {
    Tick first;
    Tick last;
};

class HitboxHistory {
public:
    void save(Tick tick, const Hitboxes& hitboxes);
    [[nodiscard]] Hitboxes sample(Tick now, ShotView view, ViewSpan span,
                                  const Hitboxes& current,
                                  std::string* reason = nullptr) const;

private:
    [[nodiscard]] const Hitboxes* find(Tick tick) const;

    struct Frame {
        Tick tick;
        Hitboxes hitboxes;
    };
    std::array<std::optional<Frame>, rewindTicks> frames_;
};

} // namespace av::net
