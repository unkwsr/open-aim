#include "av/sim/drill_history.hpp"

#include <algorithm>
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

void exec(sqlite3* db, const char* sql)
{
    check(db, sqlite3_exec(db, sql, nullptr, nullptr, nullptr));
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

    void optional_bool(int index, std::optional<bool> value)
    {
        if (value) integer(index, *value ? 1 : 0);
        else check(db, sqlite3_bind_null(statement, index));
    }
};

std::string column_text(sqlite3_stmt* row, int column)
{
    const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(row, column));
    return text ? std::string(text) : std::string();
}

std::optional<double> column_optional_real(sqlite3_stmt* row, int column)
{
    if (sqlite3_column_type(row, column) == SQLITE_NULL) return {};
    return sqlite3_column_double(row, column);
}

std::optional<bool> column_optional_bool(sqlite3_stmt* row, int column)
{
    if (sqlite3_column_type(row, column) == SQLITE_NULL) return {};
    return sqlite3_column_int(row, column) != 0;
}

int user_version(sqlite3* db)
{
    Query query(db, "PRAGMA user_version");
    if (sqlite3_step(query.statement) != SQLITE_ROW) return 0;
    return sqlite3_column_int(query.statement, 0);
}

bool table_exists(sqlite3* db, std::string_view table)
{
    Query query(db, "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?1");
    query.text(1, table);
    return sqlite3_step(query.statement) == SQLITE_ROW;
}

bool column_exists(sqlite3* db, std::string_view table, std::string_view column)
{
    if (!table_exists(db, table)) return false;
    const auto sql = "PRAGMA table_info(" + std::string(table) + ")";
    Query query(db, sql.c_str());
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(query.statement, 1));
        if (name && std::string_view(name) == column) return true;
    }
    if (code != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db));
    return false;
}

constexpr auto duelRoundsSql =
    " session TEXT NOT NULL, map_generation INTEGER NOT NULL,"
    " scene INTEGER NOT NULL, scene_id TEXT NOT NULL DEFAULT '', bot INTEGER NOT NULL,"
    " won INTEGER NOT NULL, skipped INTEGER NOT NULL,"
    " outcome TEXT NOT NULL DEFAULT 'timeout',"
    " map TEXT NOT NULL DEFAULT '', opponent TEXT NOT NULL DEFAULT '',"
    " damage_dealt INTEGER NOT NULL DEFAULT 0, damage_taken INTEGER NOT NULL DEFAULT 0,"
    " hits_head INTEGER NOT NULL DEFAULT 0, hits_body INTEGER NOT NULL DEFAULT 0,"
    " hits_legs INTEGER NOT NULL DEFAULT 0, reaction_ms REAL, ttk_ms REAL,"
    " first_shot INTEGER, counter_strafe INTEGER, played_at TEXT,"
    " PRIMARY KEY(session, map_generation, scene)";

void migrate_duel_rounds(sqlite3* db)
{
    if (!table_exists(db, "duel_rounds")) {
        const auto sql = std::string("CREATE TABLE duel_rounds (") + duelRoundsSql + ")";
        exec(db, sql.c_str());
        return;
    }
    // The first Duels build keyed scenes by session and scene only. Rebuild those rows
    // under map generation 1 and normalize skipped rows to a loss.
    if (!column_exists(db, "duel_rounds", "map_generation")) {
        exec(db, "ALTER TABLE duel_rounds RENAME TO duel_rounds_legacy");
        const auto create = std::string("CREATE TABLE duel_rounds (") + duelRoundsSql + ")";
        exec(db, create.c_str());
        exec(db,
            "INSERT INTO duel_rounds(session, map_generation, scene, scene_id, bot,"
            " won, skipped, outcome, map, opponent, damage_dealt, damage_taken,"
            " hits_head, hits_body, hits_legs, reaction_ms, ttk_ms, first_shot,"
            " counter_strafe, played_at)"
            " SELECT session, 1, scene, '', bot,"
            " CASE WHEN skipped != 0 THEN 0 ELSE won END, skipped,"
            " CASE WHEN skipped != 0 THEN 'skipped'"
            " WHEN won != 0 THEN 'elimination' ELSE 'timeout' END,"
            " '', '', 0, 0, 0, 0, 0, reaction_ms, ttk_ms, NULL, NULL, CURRENT_TIMESTAMP"
            " FROM duel_rounds_legacy");
        exec(db, "DROP TABLE duel_rounds_legacy");
    }
    // Add the D13 columns one at a time. ALTER TABLE ADD COLUMN accepts constant defaults
    // only, so played_at stays nullable and every insert writes the timestamp.
    constexpr std::array columns{
        std::pair{"scene_id", "TEXT NOT NULL DEFAULT ''"},
        std::pair{"outcome", "TEXT NOT NULL DEFAULT 'timeout'"},
        std::pair{"map", "TEXT NOT NULL DEFAULT ''"},
        std::pair{"opponent", "TEXT NOT NULL DEFAULT ''"},
        std::pair{"damage_dealt", "INTEGER NOT NULL DEFAULT 0"},
        std::pair{"damage_taken", "INTEGER NOT NULL DEFAULT 0"},
        std::pair{"hits_head", "INTEGER NOT NULL DEFAULT 0"},
        std::pair{"hits_body", "INTEGER NOT NULL DEFAULT 0"},
        std::pair{"hits_legs", "INTEGER NOT NULL DEFAULT 0"},
        std::pair{"first_shot", "INTEGER"},
        std::pair{"counter_strafe", "INTEGER"},
        std::pair{"played_at", "TEXT"},
    };
    for (const auto& [name, declaration] : columns) {
        if (column_exists(db, "duel_rounds", name)) continue;
        const auto sql = std::string("ALTER TABLE duel_rounds ADD COLUMN ") + name + " " +
                         declaration;
        exec(db, sql.c_str());
    }
}

void require_schema(sqlite3* db)
{
    exec(db, "BEGIN IMMEDIATE");
    try {
        exec(db,
            "CREATE TABLE IF NOT EXISTS runs ("
            " id INTEGER PRIMARY KEY, played_at TEXT DEFAULT CURRENT_TIMESTAMP,"
            " drill TEXT NOT NULL, rank TEXT NOT NULL, score REAL NOT NULL,"
            " time REAL NOT NULL, kills INTEGER NOT NULL, shots INTEGER NOT NULL,"
            " hits INTEGER NOT NULL, died INTEGER NOT NULL, errors TEXT NOT NULL);"
            "CREATE INDEX IF NOT EXISTS drill_records"
            " ON runs(drill, rank, score DESC, time ASC, id ASC);");
        if (!column_exists(db, "runs", "end_reason")) {
            exec(db, "ALTER TABLE runs ADD COLUMN end_reason TEXT NOT NULL DEFAULT ''");
        }
        migrate_duel_rounds(db);
        if (user_version(db) < 2) exec(db, "PRAGMA user_version = 2");
        exec(db, "COMMIT");
    } catch (...) {
        try {
            exec(db, "ROLLBACK");
        } catch (...) {
        }
        throw;
    }
}

DuelSceneRecord read_scene(sqlite3_stmt* row)
{
    DuelSceneRecord record;
    record.session = column_text(row, 0);
    record.mapGeneration = static_cast<std::uint32_t>(sqlite3_column_int64(row, 1));
    record.scene = static_cast<std::uint32_t>(sqlite3_column_int64(row, 2));
    record.sceneId = column_text(row, 3);
    record.bot = sqlite3_column_int(row, 4) != 0;
    record.won = sqlite3_column_int(row, 5) != 0;
    record.skipped = sqlite3_column_int(row, 6) != 0;
    const auto outcome = column_text(row, 7);
    record.outcome = outcome == "elimination" ? DuelOutcome::elimination
        : outcome == "skipped" ? DuelOutcome::skipped
        : outcome == "abandoned" ? DuelOutcome::abandoned
        : outcome == "trade" ? DuelOutcome::trade
        : DuelOutcome::timeout;
    record.map = column_text(row, 8);
    record.opponent = column_text(row, 9);
    record.damageDealt = sqlite3_column_int64(row, 10);
    record.damageTaken = sqlite3_column_int64(row, 11);
    for (int i = 0; i < 3; ++i) record.hits[i] = sqlite3_column_int64(row, 12 + i);
    record.reactionMs = column_optional_real(row, 15);
    record.timeToKillMs = column_optional_real(row, 16);
    record.firstShotHit = column_optional_bool(row, 17);
    record.counterStrafe = column_optional_bool(row, 18);
    record.playedAt = column_text(row, 19);
    return record;
}

constexpr auto sceneColumns =
    "session, map_generation, scene, scene_id, bot, won, skipped, outcome, map, opponent,"
    " damage_dealt, damage_taken, hits_head, hits_body, hits_legs,"
    " reaction_ms, ttk_ms, first_shot, counter_strafe, played_at";

} // namespace

std::string_view duel_outcome_name(DuelOutcome outcome)
{
    switch (outcome) {
    case DuelOutcome::timeout: return "timeout";
    case DuelOutcome::elimination: return "elimination";
    case DuelOutcome::skipped: return "skipped";
    case DuelOutcome::abandoned: return "abandoned";
    case DuelOutcome::trade: return "trade";
    }
    return "timeout";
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
        require_schema(db_);
    } catch (...) {
        sqlite3_close(db_);
        throw;
    }
}

DrillHistory::~DrillHistory() { sqlite3_close(db_); }

void DrillHistory::append_duel(const DuelSceneInput& round)
{
    Query query(db_, "INSERT INTO duel_rounds("
                     " session, map_generation, scene, scene_id, bot, won, skipped,"
                     " outcome, map, opponent, damage_dealt, damage_taken,"
                     " hits_head, hits_body, hits_legs, reaction_ms, ttk_ms,"
                     " first_shot, counter_strafe, played_at)"
                     " VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13,"
                     " ?14, ?15, ?16, ?17, ?18, ?19, CURRENT_TIMESTAMP)"
                     " ON CONFLICT(session, map_generation, scene) DO NOTHING");
    query.text(1, round.session);
    query.integer(2, round.mapGeneration);
    query.integer(3, round.scene);
    query.text(4, round.sceneId);
    query.integer(5, round.bot);
    query.integer(6, round.won && !round.skipped);
    query.integer(7, round.skipped);
    query.text(8, duel_outcome_name(round.outcome));
    query.text(9, round.map);
    query.text(10, round.opponent);
    query.integer(11, round.damageDealt);
    query.integer(12, round.damageTaken);
    for (int i = 0; i < 3; ++i) query.integer(13 + i, round.hits[i]);
    query.optional_real(16, round.reactionMs);
    query.optional_real(17, round.timeToKillMs);
    query.optional_bool(18, round.firstShotHit);
    query.optional_bool(19, round.counterStrafe);
    if (sqlite3_step(query.statement) != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
}

std::array<DuelStats, 2> DrillHistory::duel_stats() const
{
    // Win rate uses all played scenes, including skips. Timing averages exclude skips.
    Query query(db_, "SELECT bot,COUNT(*),SUM(won),"
                     " AVG(CASE WHEN skipped=0 THEN reaction_ms END),"
                     " AVG(CASE WHEN skipped=0 THEN ttk_ms END),"
                     " AVG(CASE WHEN first_shot IS NOT NULL THEN first_shot END),"
                     " AVG(CASE WHEN counter_strafe IS NOT NULL THEN counter_strafe END)"
                     " FROM duel_rounds GROUP BY bot");
    std::array<DuelStats, 2> stats{};
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        stats[sqlite3_column_int(query.statement, 0) != 0] = {
            sqlite3_column_int64(query.statement, 1), sqlite3_column_int64(query.statement, 2),
            column_optional_real(query.statement, 3), column_optional_real(query.statement, 4),
            column_optional_real(query.statement, 5), column_optional_real(query.statement, 6)};
    }
    if (code != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
    return stats;
}

std::vector<DuelSceneRecord> DrillHistory::duel_history(std::size_t limit) const
{
    const auto sql = std::string("SELECT ") + sceneColumns +
        " FROM duel_rounds ORDER BY played_at DESC, rowid DESC LIMIT ?1";
    Query query(db_, sql.c_str());
    query.integer(1, static_cast<std::int64_t>(limit));
    std::vector<DuelSceneRecord> rows;
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        rows.push_back(read_scene(query.statement));
    }
    if (code != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
    return rows;
}

std::optional<DuelSessionSummary> DrillHistory::duel_session(std::string_view session) const
{
    const auto sql = std::string("SELECT ") + sceneColumns +
        " FROM duel_rounds WHERE session=?1 ORDER BY map_generation, scene, rowid";
    Query query(db_, sql.c_str());
    query.text(1, session);
    std::vector<DuelSceneRecord> rows;
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        rows.push_back(read_scene(query.statement));
    }
    if (code != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db_));
    if (rows.empty()) return {};
    return summarize_duel_session(session, std::move(rows));
}

DuelSessionSummary summarize_duel_session(std::string_view session, std::vector<DuelSceneRecord> rows)
{
    DuelSessionSummary summary;
    summary.session = session;
    std::int64_t reactionCount = 0, ttkCount = 0, firstShotCount = 0, firstShotHits = 0;
    std::int64_t counterStrafeCount = 0, counterStrafeHits = 0;
    double reactionTotal = 0, ttkTotal = 0;
    for (const auto& row : rows) {
        if (!row.map.empty()) summary.map = row.map;
        if (!row.opponent.empty()) summary.opponent = row.opponent;
        ++summary.scenes;
        if (row.won && !row.skipped) ++summary.wins;
        if (row.skipped) ++summary.skipped;
        else if (row.outcome == DuelOutcome::abandoned) ++summary.abandoned;
        else if (!row.won && (row.outcome == DuelOutcome::timeout ||
                             row.outcome == DuelOutcome::trade)) ++summary.draws;
        else if (!row.won) ++summary.losses;
        if (!row.skipped) {
            summary.damageDealt += row.damageDealt;
            summary.damageTaken += row.damageTaken;
            for (int i = 0; i < 3; ++i) summary.hits[i] += row.hits[i];
            if (row.reactionMs) {
                reactionTotal += *row.reactionMs;
                ++reactionCount;
            }
            if (row.timeToKillMs) {
                ttkTotal += *row.timeToKillMs;
                ++ttkCount;
            }
            if (row.firstShotHit) {
                ++firstShotCount;
                if (*row.firstShotHit) ++firstShotHits;
            }
            if (row.counterStrafe) {
                ++counterStrafeCount;
                if (*row.counterStrafe) ++counterStrafeHits;
            }
        }
    }
    if (reactionCount) summary.reactionMs = reactionTotal / reactionCount;
    if (ttkCount) summary.timeToKillMs = ttkTotal / ttkCount;
    if (firstShotCount) summary.firstShotAccuracy =
        static_cast<double>(firstShotHits) / firstShotCount;
    if (counterStrafeCount) summary.counterStrafeRate =
        static_cast<double>(counterStrafeHits) / counterStrafeCount;
    summary.rounds = std::move(rows);
    return summary;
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
    Query query(db_, "INSERT INTO runs(drill, rank, score, time, kills, shots, hits, died, errors, end_reason)"
                     " VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10)");
    query.text(1, drillId);
    query.text(2, result.rank);
    query.real(3, result.score);
    query.real(4, result.time);
    query.integer(5, result.kills);
    query.integer(6, result.shots);
    query.integer(7, result.hits);
    query.integer(8, result.playerDied);
    query.text(9, errors.dump());
    query.text(10, result.endReason);
    if (sqlite3_step(query.statement) != SQLITE_DONE) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
}

std::optional<DrillResult> DrillHistory::record(std::string_view drillId,
                                                std::string_view rank) const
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

std::vector<DrillHistory::RunSummary> DrillHistory::drill_runs(std::string_view drillId,
                                                               std::size_t limit) const
{
    Query query(db_, "SELECT id, drill, rank, score, time, COALESCE(played_at, ''), end_reason"
                     " FROM runs WHERE drill=?1 ORDER BY id DESC LIMIT ?2");
    query.text(1, drillId);
    query.integer(2, static_cast<std::int64_t>(limit));
    std::vector<RunSummary> rows;
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        rows.push_back({sqlite3_column_int64(query.statement, 0),
                        column_text(query.statement, 1),
                        column_text(query.statement, 2),
                        sqlite3_column_double(query.statement, 3),
                        sqlite3_column_double(query.statement, 4),
                        column_text(query.statement, 5), column_text(query.statement, 6)});
    }
    if (code != SQLITE_DONE) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
    std::ranges::reverse(rows);
    return rows;
}

std::optional<DrillHistory::RunSummary> DrillHistory::best_run(std::string_view drillId) const
{
    Query query(db_, "SELECT id, drill, rank, score, time, COALESCE(played_at, ''), end_reason"
                     " FROM runs WHERE drill=?1 ORDER BY score DESC, time ASC, id ASC LIMIT 1");
    query.text(1, drillId);
    const int code = sqlite3_step(query.statement);
    if (code == SQLITE_DONE) {
        return std::nullopt;
    }
    if (code != SQLITE_ROW) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
    return RunSummary{sqlite3_column_int64(query.statement, 0),
                      column_text(query.statement, 1),
                      column_text(query.statement, 2),
                      sqlite3_column_double(query.statement, 3),
                      sqlite3_column_double(query.statement, 4),
                      column_text(query.statement, 5), column_text(query.statement, 6)};
}

std::vector<DrillHistory::RunSummary> DrillHistory::all_runs() const
{
    Query query(db_, "SELECT id, drill, rank, score, time, COALESCE(played_at, ''), end_reason"
                     " FROM runs ORDER BY id ASC");
    std::vector<RunSummary> rows;
    int code;
    while ((code = sqlite3_step(query.statement)) == SQLITE_ROW) {
        rows.push_back({sqlite3_column_int64(query.statement, 0),
                        column_text(query.statement, 1),
                        column_text(query.statement, 2),
                        sqlite3_column_double(query.statement, 3),
                        sqlite3_column_double(query.statement, 4),
                        column_text(query.statement, 5), column_text(query.statement, 6)});
    }
    if (code != SQLITE_DONE) {
        throw std::runtime_error(sqlite3_errmsg(db_));
    }
    return rows;
}

} // namespace av::sim
