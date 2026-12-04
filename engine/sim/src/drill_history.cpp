#include "av/sim/drill_history.hpp"

#include <cstdlib>
#include <sqlite3.h>

namespace av::sim {
namespace {

using nlohmann::json;

void check(sqlite3* db, int code)
{
    if (code != SQLITE_OK) {
        throw std::runtime_error(db ? sqlite3_errmsg(db) : sqlite3_errstr(code));
    }
}

struct Query {
    sqlite3* db;
    sqlite3_stmt* statement = nullptr;

    Query(sqlite3* database, const char* sql) : db(database)
    {
        check(db, sqlite3_prepare_v2(db, sql, -1, &statement, nullptr));
    }

    ~Query() { sqlite3_finalize(statement); }

    void text(int index, std::string_view value)
    {
        check(db, sqlite3_bind_text64(statement, index, value.empty() ? "" : value.data(),
                                      value.size(), SQLITE_TRANSIENT, SQLITE_UTF8));
    }

    void real(int index, double value)
    {
        check(db, sqlite3_bind_double(statement, index, value));
    }

    void integer(int index, std::int64_t value)
    {
        check(db, sqlite3_bind_int64(statement, index, value));
    }

    void optional_real(int index, std::optional<double> value)
    {
        if (value) real(index, *value);
        else check(db, sqlite3_bind_null(statement, index));
    }
};

}

DrillHistory::DrillHistory(std::filesystem::path directory)
{
    if (directory.empty()) {
#ifdef _WIN32
        const auto* base = _wgetenv(L"APPDATA");
#else
        const auto* base = std::getenv("XDG_DATA_HOME");
#endif
        if (!base || !*base) {
            throw std::runtime_error("No application data directory for drill history");
        }
        directory = std::filesystem::path(base) / "AimVal";
    }
    std::filesystem::create_directories(directory);
    const auto file = (directory / "drills.sqlite3").u8string();
    try {
        check(db_, sqlite3_open_v2(reinterpret_cast<const char*>(file.c_str()), &db_,
                                   SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr));
        check(db_, sqlite3_busy_timeout(db_, 5000));
        check(db_, sqlite3_exec(db_,
            "CREATE TABLE IF NOT EXISTS runs ("
            " id INTEGER PRIMARY KEY, played_at TEXT DEFAULT CURRENT_TIMESTAMP,"
            " drill TEXT NOT NULL, rank TEXT NOT NULL, score REAL NOT NULL,"
            " time REAL NOT NULL, kills INTEGER NOT NULL, shots INTEGER NOT NULL,"
            " hits INTEGER NOT NULL, died INTEGER NOT NULL, errors TEXT NOT NULL);"
            "CREATE INDEX IF NOT EXISTS drill_records"
            " ON runs(drill, rank, score DESC, time ASC, id ASC);"
            "CREATE TABLE IF NOT EXISTS duel_rounds ("
            " session TEXT NOT NULL, map_generation INTEGER NOT NULL,"
            " scene INTEGER NOT NULL, bot INTEGER NOT NULL,"
            " won INTEGER NOT NULL, skipped INTEGER NOT NULL, reaction_ms REAL, ttk_ms REAL,"
            " PRIMARY KEY(session, map_generation, scene));",
            nullptr, nullptr, nullptr));
        bool hasMapGeneration = false;
        {
            Query columns(db_, "PRAGMA table_info(duel_rounds)");
            int code;
            while ((code = sqlite3_step(columns.statement)) == SQLITE_ROW) {
                const auto* name = reinterpret_cast<const char*>(
                    sqlite3_column_text(columns.statement, 1));
                if (name && std::string_view(name) == "map_generation") {
                    hasMapGeneration = true;
                }
            }
            if (code != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
        }
        if (!hasMapGeneration) {
            // Legacy skipped rows are normalized to won = 0 so skipped scenes never count as wins.
            check(db_, sqlite3_exec(db_,
                "BEGIN IMMEDIATE;"
                "ALTER TABLE duel_rounds RENAME TO duel_rounds_legacy;"
                "CREATE TABLE duel_rounds ("
                " session TEXT NOT NULL, map_generation INTEGER NOT NULL,"
                " scene INTEGER NOT NULL, bot INTEGER NOT NULL,"
                " won INTEGER NOT NULL, skipped INTEGER NOT NULL, reaction_ms REAL, ttk_ms REAL,"
                " PRIMARY KEY(session, map_generation, scene));"
                "INSERT INTO duel_rounds(session, map_generation, scene, bot, won, skipped,"
                " reaction_ms, ttk_ms)"
                " SELECT session, 1, scene, bot, CASE WHEN skipped != 0 THEN 0 ELSE won END,"
                " skipped, reaction_ms, ttk_ms FROM duel_rounds_legacy;"
                "DROP TABLE duel_rounds_legacy;"
                "COMMIT;",
                nullptr, nullptr, nullptr));
        }
    } catch (...) {
        sqlite3_close(db_);
        throw;
    }
}

DrillHistory::~DrillHistory() { sqlite3_close(db_); }

void DrillHistory::append_duel(std::string_view session, std::uint32_t mapGeneration,
                               std::uint32_t scene, bool bot, bool won, bool skipped,
                               std::optional<double> reactionMs,
                               std::optional<double> timeToKillMs)
{
    Query query(db_, "INSERT INTO duel_rounds(session, map_generation, scene, bot, won, skipped,"
                     " reaction_ms, ttk_ms) VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)"
                     " ON CONFLICT(session, map_generation, scene) DO NOTHING");
    query.text(1, session);
    query.integer(2, mapGeneration);
    query.integer(3, scene);
    query.integer(4, bot);
    query.integer(5, won && !skipped);
    query.integer(6, skipped);
    query.optional_real(7, reactionMs);
    query.optional_real(8, timeToKillMs);
    if (sqlite3_step(query.statement) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
}

std::array<DuelStats, 2> DrillHistory::duel_stats() const
{
    // Win rate uses all played scenes, including skips. Timing averages exclude skips.
    Query query(db_, "SELECT bot,COUNT(*),SUM(won),"
                     " AVG(CASE WHEN skipped=0 THEN reaction_ms END),"
                     " AVG(CASE WHEN skipped=0 THEN ttk_ms END)"
                     " FROM duel_rounds GROUP BY bot");
    std::array<DuelStats, 2> stats{};
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        const auto number = [&](int col) -> std::optional<double> {
            if (sqlite3_column_type(query.statement, col) == SQLITE_NULL) return {};
            return sqlite3_column_double(query.statement, col);
        };
        stats[sqlite3_column_int(query.statement, 0) != 0] = {
            sqlite3_column_int64(query.statement, 1), sqlite3_column_int64(query.statement, 2),
            number(3), number(4)};
    }
    if (code != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
    return stats;
}

void DrillHistory::append(std::string_view drillId, const DrillResult& result)
{
    if (!result.complete || drillId.empty() || result.rank.empty()) {
        throw std::invalid_argument("Drill history requires a completed round, drill ID and rank");
    }
    auto errors = json::array();
    for (const auto& sample : result.shootingErrors) {
        errors.push_back({sample.tick, sample.movement, sample.firing});
    }
    Query query(db_, "INSERT INTO runs(drill, rank, score, time, kills, shots, hits, died, errors)"
                     " VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9)");
    query.text(1, drillId);
    query.text(2, result.rank);
    query.real(3, result.score);
    query.real(4, result.time);
    query.integer(5, result.kills);
    query.integer(6, result.shots);
    query.integer(7, result.hits);
    query.integer(8, result.playerDied);
    query.text(9, errors.dump());
    if (sqlite3_step(query.statement) != SQLITE_DONE) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
}

std::optional<DrillResult> DrillHistory::record(std::string_view drillId, std::string_view rank) const
{
    Query query(db_, "SELECT score,time,kills,shots,hits,died,errors FROM runs"
                     " WHERE drill=?1 AND rank=?2 ORDER BY score DESC, time ASC, id ASC LIMIT 1");
    query.text(1, drillId);
    query.text(2, rank);
    const int code = sqlite3_step(query.statement);
    if (code == SQLITE_DONE) {
        return {};
    }
    if (code != SQLITE_ROW) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
    auto* row = query.statement;
    DrillResult result;
    result.rank = rank;
    result.score = sqlite3_column_double(row, 0);
    result.time = sqlite3_column_double(row, 1);
    result.kills = sqlite3_column_int64(row, 2);
    result.shots = sqlite3_column_int64(row, 3);
    result.hits = sqlite3_column_int64(row, 4);
    result.playerDied = sqlite3_column_int(row, 5) != 0;
    result.complete = true;
    const auto data = json::parse(reinterpret_cast<const char*>(sqlite3_column_text(row, 6)));
    for (const auto& sample : data) {
        result.shootingErrors.push_back({sample.at(0), sample.at(1), sample.at(2)});
    }
    return result;
}

}
