#pragma once

#include "av/net/transport.hpp"
#include "av/net/duel_state.hpp"
#include "av/sim/movement.hpp"

namespace av::net {

inline constexpr std::size_t roomCapacity = 2;
inline constexpr std::size_t snapshotHistory = 128;

struct PlayerState {
    std::uint64_t id = 0;
    sim::PlayerState movement;

    PlayerState() = default;
    PlayerState(std::uint64_t id, sim::PlayerState movement) : id(id), movement(movement) {}
    PlayerState(std::uint64_t id, double x, double y) : id(id), movement{{x, y, 0}} {}
    bool operator==(const PlayerState&) const;
};

using PlayerStates = std::array<PlayerState, roomCapacity>;

struct Snapshot {
    Tick tick = 0;
    PlayerStates players{};
    std::optional<DuelState> duel;
    bool operator==(const Snapshot&) const = default;
};

class SnapshotHistory {
public:
    void save(std::uint64_t sequence, const Snapshot& snapshot);
    [[nodiscard]] const Snapshot* find(std::uint64_t sequence) const;

private:
    struct Entry {
        std::uint64_t sequence = 0;
        Snapshot snapshot;
    };
    std::array<Entry, snapshotHistory> entries_{};
};

[[nodiscard]] std::string encode_snapshot(const Snapshot& snapshot, std::uint64_t baseline,
                                          const SnapshotHistory& history);
[[nodiscard]] std::optional<Snapshot> decode_snapshot(Reader& body,
                                                     const SnapshotHistory& history);

} // namespace av::net
