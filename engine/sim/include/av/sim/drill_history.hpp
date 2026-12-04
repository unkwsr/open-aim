#pragma once

#include "av/sim/drill_round.hpp"

struct sqlite3;

namespace av::sim {

struct DuelStats {
    std::int64_t scenes{}, won{};
    std::optional<double> reactionMs, timeToKillMs;
};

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
    void append_duel(std::string_view session, std::uint32_t mapGeneration, std::uint32_t scene,
                     bool bot, bool won, bool skipped, std::optional<double> reactionMs,
                     std::optional<double> timeToKillMs);
    [[nodiscard]] std::array<DuelStats, 2> duel_stats() const;

private:
    sqlite3* db_ = nullptr;
};

}
