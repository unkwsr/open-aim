#include "av/sim/drill_history.hpp"
#include "sim_drill_player.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <mutex>
#include <syncstream>
#include <thread>

using namespace av::sim;
using namespace av::sim::test;
using nlohmann::json;

int aimval_scene_doc_main(int argc, char** argv);

namespace {

using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point start)
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct WorldCache {
    std::optional<std::string> map;
    std::vector<Triangle> pawn, bullets;
    std::optional<DrillWorld> world;

    const DrillWorld& load(const SceneDoc& doc, double walkable)
    {
        auto pawnBlocks = drill_blocks(doc, false);
        auto bulletBlocks = drill_blocks(doc, true);
        if (!world || map != doc.environment.map || pawn != pawnBlocks || bullets != bulletBlocks) {
            world.reset();
            world.emplace(drill_world(doc.environment.map, pawnBlocks, bulletBlocks, walkable));
            map = doc.environment.map;
            pawn = std::move(pawnBlocks);
            bullets = std::move(bulletBlocks);
        }
        return *world;
    }
};

struct Stats {
    std::size_t clearTicks = 0;
    std::optional<double> firstClear;
    std::size_t maxAlive = 0;
    std::size_t spawns = 0;
    std::size_t enemyShots = 0, enemyHits = 0;
    double damageTaken = 0;
    double travel = 0;
    double closest = std::numeric_limits<double>::infinity();
};

std::string seconds_text(double value)
{
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", value);
    return text;
}

// Plain words for each zero-hit round and early death, kept next to the numbers they cite.
json explain(const json& row, const Stats& stats, bool movable)
{
    auto reasons = json::array();
    const auto shots = row.at("shots").get<std::uint64_t>();
    const auto hits = row.at("hits").get<std::uint64_t>();
    const auto time = row.at("timeSeconds").get<double>();
    if (hits == 0 && shots == 0 && stats.clearTicks == 0) {
        reasons.push_back("zero hits: no live bot ever had a clear line to the eye in "
            + seconds_text(time) + " s (" + std::to_string(stats.spawns) + " spawns, player "
            + (movable ? "walked " + seconds_text(stats.travel) + " m toward the nearest bot and"
                         " got no closer than " + seconds_text(stats.closest) + " m"
                       : "is not movable") + ")");
    } else if (hits == 0 && shots == 0) {
        reasons.push_back("zero hits: a bot had a clear line for "
            + std::to_string(stats.clearTicks)
            + " ticks but the player never settled to fire");
    } else if (hits == 0) {
        reasons.push_back("zero hits: " + std::to_string(shots) + " shots fired with a clear line"
            " in " + std::to_string(stats.clearTicks) + " ticks, all missed (spread, recoil or bot"
            " motion)");
    }
    if (row.at("playerDied").get<bool>()) {
        const auto when = "early death at " + seconds_text(time) + " s of "
            + seconds_text(row.at("configuredSeconds").get<double>()) + ": ";
        if (row.at("fell").get<bool>()) {
            reasons.push_back(when + "the scripted player walked into a kill volume ("
                + std::to_string(stats.enemyHits) + " of " + std::to_string(stats.enemyShots)
                + " enemy shots had landed)");
        } else {
            reasons.push_back(when + std::to_string(stats.enemyHits) + " of "
                + std::to_string(stats.enemyShots) + " enemy shots hit for "
                + seconds_text(stats.damageTaken)
                + " damage; the scripted player never takes cover");
        }
    }
    return reasons;
}

struct History {
    DrillHistory store;
    std::mutex lock;
};

json run_drill(const fs::path& path, const DrillResources& resources, WorldCache& cache,
               History& history)
{
    const auto started = Clock::now();
    auto drill = load_drill(path);
    const double duration = drill.doc.rules.duration;
    const bool movable = drill.doc.rules.playerMovable;
    const bool holdFire = drill.doc.rules.fireMode == "hold";
    const auto type = std::string(to_string(drill.item.type));
    const auto name = drill.item.name;
    const auto map = drill.doc.environment.map.value_or("");
    const auto& weapon = resources.weapons.weapon(drill.doc.rules.weapon);
    const bool scope = !weapon.levels.empty() && weapon.levels.front().scoped;
    const auto& world = cache.load(drill.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(std::move(drill), rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.botGround = &world.ground});
    const ViewAngles opening{round.player().view.yaw, 0};
    ScriptedPlayer player(resources.bodies, world.projectiles, opening, movable, holdFire, scope);
    const double loadTime = milliseconds(started);
    const auto simulationStarted = Clock::now();
    Stats stats;
    Vec3 last = round.player().position;
    while (!round.result().complete) {
        round.step(player.next(round));
        stats.spawns += round.spawns().size();
        stats.maxAlive = std::max(stats.maxAlive, player.observation().alive);
        stats.closest = std::min(stats.closest, player.observation().closest);
        if (player.observation().clear) {
            ++stats.clearTicks;
            if (!stats.firstClear) {
                stats.firstClear = round.tick() * tick_seconds;
            }
        }
        for (const auto& shot : round.enemy_shots()) {
            ++stats.enemyShots;
            stats.enemyHits += shot.hit && shot.damage > 0;
            stats.damageTaken += shot.damage;
        }
        const auto position = round.player().position;
        stats.travel += std::hypot(position.x - last.x, position.z - last.z);
        last = position;
    }
    const auto& result = round.result();
    auto errors = json::array();
    for (const auto& sample : result.shootingErrors) {
        errors.push_back({{"tick", sample.tick}, {"movementDegrees", sample.movement},
                          {"firingDegrees", sample.firing}});
    }
    std::osyncstream(std::cout) << path.filename().string() << " " << round.tick() << " ticks, "
        << stats.spawns << " spawns, " << result.hits << " hits" << std::endl;
    json row{{"file", path.filename().string()}, {"name", name}, {"map", map}, {"type", type},
        {"configuredSeconds", duration}, {"timeSeconds", result.time}, {"ticks", round.tick()},
        {"score", result.score}, {"rank", result.rank}, {"kills", result.kills},
        {"shots", result.shots}, {"hits", result.hits}, {"hitRate", result.hit_rate()},
        {"shootingErrors", std::move(errors)}, {"spawns", stats.spawns},
        {"maxAlive", stats.maxAlive}, {"clearLineTicks", stats.clearTicks},
        {"closestBotMeters", std::isfinite(stats.closest) ? json(stats.closest) : json(nullptr)},
        {"firstClearLineSeconds", stats.firstClear ? json(*stats.firstClear) : json(nullptr)},
        {"enemyShots", stats.enemyShots}, {"enemyHits", stats.enemyHits},
        {"damageTaken", stats.damageTaken}, {"travelMeters", stats.travel},
        {"playerMovable", movable}, {"endReason", result.endReason},
        {"healthLeft", result.healthLeft},
        {"targetsTotal", result.targetsTotal ? json(*result.targetsTotal) : json(nullptr)},
        {"stars", result.stars ? json(*result.stars) : json(nullptr)},
        {"humanoidHits", result.humanoidHits}, {"headshots", result.headshots},
        {"expired", result.expired}, {"enemyShotsFaced", result.enemyShotsFaced},
        {"enemyShotsHit", result.enemyShotsHit}, {"damageTaken", result.damageTaken},
        {"flashesFaced", result.flashesFaced}, {"flashesBlinded", result.flashesBlinded},
        {"flashBlindSeconds", result.flashBlindSeconds},
        {"playerDied", result.playerDied}, {"fell", result.fell},
        {"complete", result.complete},
        {"loadMilliseconds", loadTime},
        {"simulationMilliseconds", milliseconds(simulationStarted)}};
    row["notes"] = explain(row, stats, movable);
    if (result.complete) {
        const std::scoped_lock guard(history.lock);
        const auto id = path.stem().string();
        history.store.append(id, result);
        row["recordScore"] = history.store.record(id, result.rank)->score;
    }
    return row;
}

json names_where(const std::vector<json>& rows, auto&& predicate)
{
    auto names = json::array();
    for (const auto& row : rows) {
        if (predicate(row)) {
            names.push_back(row.at("file"));
        }
    }
    return names;
}

int run_all(std::string_view only)
{
    const auto started = Clock::now();
    const DrillResources resources;
    const auto historyDirectory = root / "build/tmp/m5-history";
    fs::remove(historyDirectory / "drills.sqlite3");
    History history{DrillHistory(historyDirectory), {}};
    std::vector<fs::path> paths;
    for (const auto& entry : fs::directory_iterator(upstream() / "scenarios")) {
        if (entry.is_regular_file() && entry.path().extension() == ".json"
            && entry.path().filename().string().find(only) != std::string::npos) {
            paths.push_back(entry.path());
        }
    }
    std::ranges::sort(paths);
    std::vector<json> rows(paths.size());
    {
        // Adjacent variants tend to share geometry. Each worker reuses its last world.
        constexpr std::size_t workers = 3;
        std::vector<std::jthread> jobs;
        for (std::size_t lane = 0; lane < workers; ++lane) {
            jobs.emplace_back([&, lane] {
                WorldCache cache;
                for (auto i = paths.size() * lane / workers;
                     i < paths.size() * (lane + 1) / workers; ++i) {
                    const auto& path = paths[i];
                    try {
                        rows[i] = run_drill(path, resources, cache, history);
                    } catch (const std::exception& error) {
                        std::osyncstream(std::cerr) << path.filename().string() << " "
                            << error.what() << '\n';
                        rows[i] = {{"file", path.filename().string()}, {"error", error.what()},
                                   {"complete", false}};
                    }
                }
            });
        }
    }
    const auto completed = std::ranges::count_if(rows, [](const json& row) {
        return row.value("complete", false);
    });
    const bool full = only.empty();
    const auto output = full ? root / "build/validation/m5-run-all.json"
                             : root / "build/tmp/m5-run-partial.json";
    fs::create_directories(output.parent_path());
    std::ofstream stream(output, std::ios::binary);
    const auto zeroHit = names_where(rows, [](const json& row) {
        return row.value("complete", false) && row.at("hits").get<int>() == 0;
    });
    const auto died = names_where(rows, [](const json& row) {
        return row.value("playerDied", false);
    });
    const auto silent = names_where(rows, [](const json& row) {
        return row.value("complete", false) && row.at("shots").get<int>() == 0;
    });
    stream << json{{"drills", rows}, {"completed", completed}, {"count", paths.size()},
                  {"zeroHitRounds", zeroHit}, {"earlyPlayerDeaths", died},
                  {"noShotRounds", silent},
                  {"wallMilliseconds", milliseconds(started)}}.dump(2) << '\n';
    stream.close();
    if (!stream) {
        throw std::runtime_error("Could not write " + output.string());
    }
    std::cout << "Completed " << completed << "/" << paths.size() << " drills, "
              << zeroHit.size() << " zero-hit, " << died.size() << " early deaths. "
              << output.string() << '\n';
    return completed == static_cast<std::ptrdiff_t>(paths.size())
        && (!full || paths.size() == 104) ? 0 : 1;
}

}

namespace {

// studio-sweep-v1 (17 Dec 2026): --trace <drill.json> <out.jsonl> [--passive]: plays one drill with the
// scripted player (or, with --passive, a player that stands and never fires) and writes every bot's
// state each tick, plus enemy shots, player hits and flashes, for original/tools/studio-sweep checks.
int trace_one(const fs::path& path, const fs::path& out, bool passive, bool strafe)
{
    const DrillResources resources;
    WorldCache cache;
    auto drill = load_drill(path);
    const bool movable = drill.doc.rules.playerMovable && !passive;
    passive = passive || strafe;
    const bool holdFire = drill.doc.rules.fireMode == "hold";
    const bool tracking = drill.doc.rules.scoring == "tracking";
    const auto& weapon = resources.weapons.weapon(drill.doc.rules.weapon);
    const bool scope = !weapon.levels.empty() && weapon.levels.front().scoped;
    const auto& world = cache.load(drill.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(std::move(drill), rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.botGround = &world.ground});
    const ViewAngles opening{round.player().view.yaw, 0};
    ScriptedPlayer player(resources.bodies, world.projectiles, opening, movable, holdFire, scope);
    std::ofstream stream(out, std::ios::binary);
    std::uint64_t lastFire = 0;
    while (!round.result().complete) {
        if (round.tick() > 128 * 90) { std::cout << json{{"error", "round never ended (90 s)"}}.dump() << '\n'; return 3; }
        auto input = player.next(round);
        if (passive) {
            input = {};
            input.movement.view = round.player().view;
            if (strafe) input.movement.strafe = (round.tick() / 96) % 2 ? 1.0 : -1.0; // A-D every 0.75 s, no shooting
        } else if (!tracking && input.fire) {
            // One calm tap every 0.4 s so recoil settles: the sweep checks bots, not spray control.
            if (round.tick() - lastFire < 51) input.fire = false;
            else lastFire = round.tick();
        }
        if (const auto dot = round.hold_dot(); dot && dot->wait) { // look at the hold dot until the bots come
            const auto eye = round.pose().eye;
            const auto d = dot->position - eye;
            input.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
            input.fire = false;
        }
        round.step(input);
        json bots = json::array();
        for (const auto& b : round.bots()) {
            const auto p = b.position + b.offset;
            bots.push_back({b.id, std::string(b.templateId), std::string(b.spawnerId), b.alive, b.visible,
                std::round(p.x * 100) / 100, std::round(p.y * 100) / 100, std::round(p.z * 100) / 100,
                std::round(b.crouch * 100) / 100, b.airborne || b.airPhase != 0, b.health, b.armor, b.bornTick,
                std::round(b.yaw * 100) / 100});
        }
        json shots = json::array();
        for (const auto& s : round.enemy_shots()) shots.push_back({s.id, s.hit, s.damage});
        json hits = json::array();
        for (const auto& h : round.hits()) hits.push_back({h.id, static_cast<int>(h.zone), h.damage});
        const auto& r = round.result();
        const auto& pl = round.player().position;
        stream << json{{"t", round.tick()}, {"b", bots}, {"es", shots}, {"h", hits},
            {"fl", round.flash_throws().size()}, {"hp", round.health()}, {"v", {std::round(round.player().view.yaw * 1000) / 1000, std::round(round.player().view.pitch * 1000) / 1000}},
            {"p", {std::round(pl.x * 100) / 100, std::round(pl.y * 100) / 100, std::round(pl.z * 100) / 100}},
            {"r", {r.score, r.kills, r.shots, r.hits, r.playerDied, r.complete}}}.dump() << '\n';
    }
    const auto& r = round.result();
    std::cout << json{{"ticks", round.tick()}, {"score", r.score}, {"kills", r.kills}, {"shots", r.shots},
        {"hits", r.hits}, {"died", r.playerDied}, {"end", r.endReason},
        {"targetsTotal", r.targetsTotal ? json(*r.targetsTotal) : json(nullptr)}}.dump() << '\n';
    return 0;
}

}

int main(int argc, char** argv)
{
    if (argc >= 4 && std::string_view(argv[1]) == "--trace") {
        try {
            return trace_one(argv[2], argv[3], argc > 4 && std::string_view(argv[4]) == "--passive", argc > 4 && std::string_view(argv[4]) == "--strafe");
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 2;
        }
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--run-all") {
        try {
            return run_all(argc > 3 && std::string_view(argv[2]) == "--only" ? argv[3] : "");
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 2;
        }
    }
    return aimval_scene_doc_main(argc, argv);
}
