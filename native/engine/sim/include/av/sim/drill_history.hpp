#pragma once

#include "av/sim/drill_round.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

struct sqlite3;

namespace av::sim {

enum class DuelOutcome : std::uint8_t { timeout, elimination, skipped, abandoned, trade };

[[nodiscard]] std::string_view duel_outcome_name(DuelOutcome outcome);

struct DuelStats {
    std::int64_t scenes{}, won{};
    std::optional<double> reactionMs, timeToKillMs;
    std::optional<double> firstShotAccuracy, counterStrafeRate; // Fractions from 0 to 1.
};

struct DuelSceneInput {
    std::string session, map, opponent, sceneId;
    std::uint32_t mapGeneration{}, scene{};
    bool bot{}, won{}, skipped{};
    DuelOutcome outcome = DuelOutcome::timeout;
    std::int64_t damageDealt{}, damageTaken{}; // Hundredths of a health point.
    std::array<std::int64_t, 3> hits{}; // Head, body and legs.
    std::optional<double> reactionMs, timeToKillMs;
    std::optional<bool> firstShotHit, counterStrafe;
};

struct DuelSceneRecord : DuelSceneInput {
    std::string playedAt;
};

struct DuelSessionSummary {
    std::string session, map, opponent;
    std::int64_t scenes{}, wins{}, losses{}, draws{}, skipped{}, abandoned{};
    std::int64_t damageDealt{}, damageTaken{};
    std::array<std::int64_t, 3> hits{};
    std::optional<double> reactionMs, timeToKillMs, firstShotAccuracy, counterStrafeRate;
    std::vector<DuelSceneRecord> rounds;
};

[[nodiscard]] DuelSessionSummary summarize_duel_session(std::string_view session,
                                                       std::vector<DuelSceneRecord> rows);

class DrillHistory {
public:
    // An empty directory uses %APPDATA%/AimVal on Windows.
    explicit DrillHistory(std::filesystem::path directory = {});
    ~DrillHistory();
    DrillHistory(const DrillHistory&) = delete;
    DrillHistory& operator=(const DrillHistory&) = delete;

    void append(std::string_view drillId, const DrillResult& result);
    [[nodiscard]] std::optional<DrillResult> record(std::string_view drillId,
                                                    std::string_view rank) const;
    struct RunSummary {
        std::int64_t id{};
        std::string drill;
        std::string rank;
        double score{};
        double time{};
        std::string playedAt;
        std::string endReason;
    };
    [[nodiscard]] std::vector<RunSummary> drill_runs(std::string_view drillId,
                                                     std::size_t limit = 20) const;
    [[nodiscard]] std::optional<RunSummary> best_run(std::string_view drillId) const;
    [[nodiscard]] std::vector<RunSummary> all_runs() const;
    void append_duel(const DuelSceneInput& round);
    [[nodiscard]] std::array<DuelStats, 2> duel_stats() const;
    // Most recent scenes across every session and map generation.
    [[nodiscard]] std::vector<DuelSceneRecord> duel_history(std::size_t limit = 8) const;
    // One row per scene already recorded for the session, newest generation included.
    [[nodiscard]] std::optional<DuelSessionSummary> duel_session(std::string_view session) const;

private:
    sqlite3* db_ = nullptr;
};

} // namespace av::sim
