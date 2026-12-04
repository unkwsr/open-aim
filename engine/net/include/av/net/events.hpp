#pragma once

#include "av/net/duel_state.hpp"

#include <span>
#include <variant>
#include <vector>

namespace av::net {

inline constexpr std::size_t maxEventsPerSnapshot = 6;
inline constexpr std::size_t eventHistory = 64;
inline constexpr Tick eventRetention = 5 * tickRate;
inline constexpr Tick effectLifetime = tickRate / 4;

using EventPoint = std::array<float, 3>;
inline constexpr std::size_t maxEventIdentity = 32;
inline constexpr std::size_t maxSkinIdentity = 48;
using SlotSkins = std::array<std::string, 3>;

void write_slot_skins(Writer& writer, const SlotSkins& skins);
[[nodiscard]] bool read_slot_skins(Reader& reader, SlotSkins& skins);

struct ShotEvent {
    std::uint32_t shot = 0;
    std::uint8_t shooter = 0, slot = 0;
    EventPoint origin{}, direction{}, impact{}, normal{};
    std::uint8_t surface = 0;
    bool contact = false;
    bool contactOnly = false;
    bool operator==(const ShotEvent&) const = default;
};

struct HitEvent {
    std::uint32_t shot = 0;
    std::uint8_t shooter = 0, victim = 0, zone = 0;
    std::uint16_t damage = 0, absorbed = 0;
    EventPoint point{}, origin{};
    bool operator==(const HitEvent&) const = default;
};

struct KillEvent {
    std::uint8_t killer = 0, victim = 0;
    std::uint16_t health = 0, armor = 0;
    bool headshot = false;
    std::string weapon, skin;
    bool operator==(const KillEvent&) const = default;
};

struct PhaseEvent {
    DuelPhase phase = DuelPhase::waiting;
    bool operator==(const PhaseEvent&) const = default;
};

struct PauseEvent {
    bool paused = false;
    bool operator==(const PauseEvent&) const = default;
};

struct VoteEvent {
    std::uint8_t seats = 0;
    bool operator==(const VoteEvent&) const = default;
};

struct FlagEvent {
    std::uint8_t seats = 0;
    std::string scene;
    bool operator==(const FlagEvent&) const = default;
};

enum class FoleyCue : std::uint8_t { jump, land, reload, equip, footstep };

struct FoleyEvent {
    std::uint8_t seat = 0;
    FoleyCue cue = FoleyCue::jump;
    EventPoint position{};
    bool operator==(const FoleyEvent&) const = default;
};

struct SkinsEvent {
    std::uint8_t seat = 0;
    SlotSkins skins{};
    bool operator==(const SkinsEvent&) const = default;
};

using EventPayload = std::variant<ShotEvent, HitEvent, KillEvent, PhaseEvent, PauseEvent,
                                  VoteEvent, FlagEvent, FoleyEvent, SkinsEvent>;

struct RoomEvent {
    std::uint64_t id = 0;
    Tick tick = 0, expiry = 0; // Zero expiry is for outcome and control events.
    std::uint32_t generation = 0;
    EventPayload payload;
    bool operator==(const RoomEvent&) const = default;
};

struct EventBatch {
    std::uint64_t through = 0;
    std::vector<RoomEvent> events;
};

std::size_t write_events(Writer& writer, std::uint64_t through, std::span<const RoomEvent> events,
                         std::size_t eventBytes);
[[nodiscard]] bool read_events(Reader& reader, Tick tick, std::uint32_t generation,
                               EventBatch& batch);

} // namespace av::net
