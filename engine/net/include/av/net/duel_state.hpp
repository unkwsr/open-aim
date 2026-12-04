#pragma once

#include "av/net/transport.hpp"

namespace av::net {

enum class DuelPhase : std::uint8_t { waiting, loading, freeze, fight, death, result, paused, complete };
enum class DuelEnd : std::uint8_t { timeout, elimination, skipped };
enum class DuelControl : std::uint8_t { none, mapReady, pause, resume, skip, flag, mapFailed };
inline constexpr std::size_t maxDuelSceneId = 64;
inline constexpr std::size_t maxDuelMapId = 32;
inline constexpr std::size_t maxDuelWeaponId = 24;

struct DuelResult {
    std::uint32_t round = 0;
    std::uint16_t setup = 0;
    std::uint8_t winner = 0; // 0 is a draw, 1 and 2 are room slots.
    std::array<std::uint16_t, 2> damage{}; // Hundredths of a health point.
    std::array<std::uint16_t, 2> reaction{}; // Ticks from sight to first shot.
    std::uint16_t duration = 0; // Fight ticks, including time to kill on a win.
    DuelEnd reason = DuelEnd::timeout;
    std::string scene;
    bool operator==(const DuelResult&) const = default;
};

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
    bool operator==(const DuelState&) const = default;
};

} // namespace av::net
