#pragma once

#include "av/net/events.hpp"
#include "av/sim/player_input.hpp"

namespace av::net {

inline constexpr std::size_t moveRedundancy = 4;
inline constexpr Tick maxMoveLead = tickRate;
inline constexpr std::uint32_t reloadButton = 1u << 3; // One-tick request.
inline constexpr std::uint32_t aimButton = 1u << 4;
inline constexpr std::uint32_t alternateButton = 1u << 5;
inline constexpr std::uint32_t slotButtons = 3u << 6;
inline constexpr std::uint32_t secondZoomButton = 1u << 8;
inline constexpr std::uint32_t burstViewButton = 1u << 9; // Shot view for a continuing burst.
inline constexpr int fireAgeBias = 128;

inline constexpr std::uint32_t combat_shot_id(Tick tick)
{
    return static_cast<std::uint32_t>(tick % UINT32_MAX) + 1;
}

inline constexpr int requested_slot(std::uint32_t buttons)
{
    return static_cast<int>((buttons & slotButtons) >> 6) - 1;
}

inline constexpr int requested_zoom(std::uint32_t buttons)
{
    return !(buttons & aimButton) ? 0 : (buttons & secondZoomButton) ? 2 : 1;
}

struct ShotView {
    Tick tick = 0;
    std::uint16_t fraction = 0;
    std::uint64_t snapshotSequence = 0;
    std::uint64_t previousSequence = 0;
    bool operator==(const ShotView&) const = default;
};

using ShotViews = std::array<std::optional<ShotView>, sim::PlayerInput{}.shots.size()>;

struct MoveBatch {
    std::array<sim::PlayerInput, moveRedundancy> moves{};
    std::uint8_t count = 0;
    std::array<ShotViews, moveRedundancy> views{};
    std::uint64_t eventAck = 0;
    DuelControl control = DuelControl::none;
    std::optional<SlotSkins> skins;
    // Only sent with changeMap. The id is one label byte plus up to maxDuelMapId bytes.
    std::string map;
    // Only sent with buyWeapon. The id is one label byte plus up to maxDuelWeaponId bytes.
    std::string weapon;
};

[[nodiscard]] std::string encode_moves(const MoveBatch& batch);
[[nodiscard]] std::optional<MoveBatch> decode_moves(Reader& body);

class MoveQueue {
public:
    void reset(std::uint16_t yaw)
    {
        *this = {};
        held_.yaw = yaw;
    }
    void insert(Tick now, const MoveBatch& batch);
    [[nodiscard]] sim::PlayerInput take(Tick now, ShotViews* views = nullptr);

private:
    struct QueuedMove {
        sim::PlayerInput input;
        ShotViews views;
    };
    std::array<std::optional<QueuedMove>, maxMoveLead> future_{};
    sim::PlayerInput held_;
};

} // namespace av::net
