#pragma once

#include "av/sim/drill_round.hpp"

struct sqlite3;

namespace av::sim {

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

private:
    sqlite3* db_ = nullptr;
};

}
