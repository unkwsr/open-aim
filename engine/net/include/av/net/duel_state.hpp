#pragma once

#include "av/net/transport.hpp"

#include <nlohmann/json_fwd.hpp>

namespace av::net {

enum class DuelPhase : std::uint8_t { waiting, loading, freeze, fight, death, result, paused, complete };
enum class DuelEnd : std::uint8_t { timeout, elimination, skipped, abandoned };
// flagStuck to flagOther are the reason a player marks the current scene.
enum class DuelControl : std::uint8_t {
    none, mapReady, pause, resume, skip, flag, flagStuck, flagSeen, flagAngle, flagOther,
    mapFailed, changeMap, endSession, buyWeapon
};
enum class DuelFlagReason : std::uint8_t { stuckSpawn, seenAtSpawn, unfairAngle, other };
inline bool is_flag_control(DuelControl control)
{
    return control == DuelControl::flag || control == DuelControl::flagStuck
        || control == DuelControl::flagSeen || control == DuelControl::flagAngle
        || control == DuelControl::flagOther;
}
inline DuelFlagReason flag_reason(DuelControl control)
{
    switch (control) {
    case DuelControl::flagStuck: return DuelFlagReason::stuckSpawn;
    case DuelControl::flagSeen: return DuelFlagReason::seenAtSpawn;
    case DuelControl::flagAngle: return DuelFlagReason::unfairAngle;
    default: return DuelFlagReason::other;
    }
}
struct DuelFlag {
    std::uint8_t seat = 0;
    DuelFlagReason reason = DuelFlagReason::other;
    std::uint32_t round = 0, mapGeneration = 0;
    Tick tick = 0;
    std::string scene;
    bool operator==(const DuelFlag&) const = default;
};
inline constexpr std::size_t maxDuelSceneId = 64;
inline constexpr std::size_t maxDuelMapId = 32;
inline constexpr std::size_t maxDuelWeaponId = 24;
inline constexpr std::uint32_t missingReaction = 0xffffffff;

// Authoritative per-seat scene stats, recorded on the same DuelResult that D8 reads.
struct DuelShotStats {
    bool fired = false;
    bool hit = false; // The first shot dealt damage.
    bool counterStrafe = false; // Opposing movement input held on the first shot.
    std::array<std::uint16_t, 3> zoneHits{}; // Head, body and legs, all hits.
    bool operator==(const DuelShotStats&) const = default;
};

struct DuelResult {
    std::uint32_t round = 0;
    std::uint16_t setup = 0;
    std::uint8_t winner = 0; // 0 is a draw, 1 and 2 are room slots.
    std::array<std::uint16_t, 2> damage{}; // Hundredths of a health point.
    std::array<std::uint32_t, 2> reaction{missingReaction, missingReaction};
    std::uint32_t duration = 0; // Active fight ticks.
    DuelEnd reason = DuelEnd::timeout;
    std::string scene;
    std::array<DuelShotStats, 2> shots{};
    std::string map;
    std::uint32_t mapGeneration = 0;
    bool operator==(const DuelResult&) const = default;
};

void to_json(nlohmann::json&, const DuelResult&);
void from_json(const nlohmann::json&, DuelResult&);

struct DuelState {
    DuelPhase phase = DuelPhase::waiting;
    std::uint32_t round = 0;
    Tick deadline = 0;
    std::uint8_t slot = 0;
    bool attacker = false;
    std::array<std::int32_t, 2> peek{}; // Own waypoint x/z in millimeters.
    std::array<std::int32_t, 2> enemyPulse{}; // Rough enemy spawn circle x/z in millimeters.
    std::array<std::uint32_t, 2> score{};
    DuelResult result;
    bool paused = false;
    std::uint8_t votes = 0, flags = 0; // One bit per seat.
    std::uint32_t mapGeneration = 0, loadId = 0;
    std::uint16_t sceneLimit = 0;
    Tick deathTick = 0, nextFreeze = 0;
    std::string map, loadingMap;
    std::string weapon;
    std::uint8_t flagFailures = 0;
    bool anyLoadout = false;
    std::string otherWeapon;
    bool operator==(const DuelState&) const = default;
};

} // namespace av::net
