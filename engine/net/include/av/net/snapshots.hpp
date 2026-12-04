#pragma once

#include "av/net/events.hpp"
#include "av/sim/movement.hpp"

namespace av::net {

inline constexpr std::size_t roomCapacity = 2;
inline constexpr std::size_t snapshotHistory = 128;

struct WeaponSnapshot {
    std::uint8_t stance = 0, slot = 0, zoom = 0, burst = 0;
    std::uint16_t magazine = 0, ads = 0, reload = 0, equip = 0, zoomLock = 0;
    std::uint16_t health = 0, armor = 0; // Hundredths of one point.
    std::uint32_t magazines = 0; // One byte per slot, including the active slot.
    std::uint16_t fireAge = 0; // Tick distance from last shot, biased by 128.
};

struct PlayerState {
    std::uint64_t id = 0;
    sim::PlayerState movement;
    WeaponSnapshot weapon;

    PlayerState() = default;
    PlayerState(std::uint64_t id, sim::PlayerState movement) : id(id), movement(movement) {}
    PlayerState(std::uint64_t id, double x, double y) : id(id), movement{{x, y, 0}} {}
    bool operator==(const PlayerState&) const;
    [[nodiscard]] bool same_movement(const PlayerState& other) const;
};

using PlayerStates = std::array<PlayerState, roomCapacity>;

struct Snapshot {
    Tick tick = 0;
    PlayerStates players{};
    std::optional<DuelState> duel;
    std::uint32_t generation = 0;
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
                                          const SnapshotHistory& history,
                                          std::uint64_t eventThrough = 0,
                                          std::span<const RoomEvent> events = {},
                                          std::size_t* eventsWritten = nullptr);
[[nodiscard]] std::optional<Snapshot> decode_snapshot(Reader& body,
                                                     const SnapshotHistory& history,
                                                     EventBatch* events = nullptr);

} // namespace av::net
