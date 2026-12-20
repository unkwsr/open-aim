#include <doctest/doctest.h>

#include "av/core/json.hpp"
#include "av/sim/drill_history.hpp"
#include "av/sim/drill_round.hpp"
#include "av/sim/lobby_data.hpp"

#include <filesystem>
#include <vector>

namespace fs = std::filesystem;

namespace {

fs::path lobby_scratch(const char* name)
{
    const fs::path dir = fs::path(AV_TEST_SCRATCH) / "lobby" / name;
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    return dir;
}

} // namespace

TEST_CASE("Lobby launch picker opens only on the first normal load")
{
    CHECK(av::sim::lobby_launch_picker(true, ""));
    CHECK_FALSE(av::sim::lobby_launch_picker(false, ""));
    for (const auto* view : {"lobby", "lobby-picker", "lobby-stats", "playlists", "playlist-edit"}) {
        CHECK_FALSE(av::sim::lobby_launch_picker(true, view));
    }
}

TEST_CASE("Hours played enforces 1800s cap, excludes incomplete runs, and seeds from DrillHistory")
{
    const fs::path dir = lobby_scratch("hours-played");
    av::sim::DrillHistory history(dir);

    av::sim::DrillResult r1;
    r1.complete = true;
    r1.score = 1200;
    r1.time = 45.0;
    r1.rank = "gold";
    history.append("drill-a", r1);

    av::sim::DrillResult r2;
    r2.complete = true;
    r2.score = 900;
    r2.time = 2400.0; // Exceeds 1800s cap -> should clamp to 1800s
    r2.rank = "gold";
    history.append("drill-b", r2);

    const fs::path hours_file = dir / "hours-played.json";
    auto hours = av::sim::load_or_seed_hours_played(hours_file, &history);
    CHECK(hours.total == doctest::Approx(1845.0));
    CHECK(hours.codes.at("drill-a") == doctest::Approx(45.0));
    CHECK(hours.codes.at("drill-b") == doctest::Approx(1800.0));
    CHECK(hours.lastRunId > 0);

    // Incomplete round (quit early) is NOT counted.
    av::sim::add_round_hours(hours, "drill-a", 120.0, "2026-12-06", false, 999);
    CHECK(hours.total == doctest::Approx(1845.0));

    // Duplicate runId is NOT counted twice.
    av::sim::add_round_hours(hours, "drill-a", 60.0, "2026-12-06", true, hours.lastRunId);
    CHECK(hours.total == doctest::Approx(1845.0));

    // Completed new round updates total, day map, and per-code totals, and persists cleanly.
    av::sim::add_round_hours(hours, "drill-a", 155.0, "2026-12-06", true, hours.lastRunId + 1);
    CHECK(hours.total == doctest::Approx(2000.0));
    CHECK(hours.codes.at("drill-a") == doctest::Approx(200.0));
    CHECK(hours.days.at("2026-12-06") >= 155.0);

    av::sim::save_hours_played(hours_file, hours);
    const auto reloaded = av::sim::load_or_seed_hours_played(hours_file, nullptr);
    CHECK(reloaded.total == doctest::Approx(2000.0));
    CHECK(reloaded.codes.at("drill-a") == doctest::Approx(200.0));

    CHECK(av::sim::format_hours_played(30.0) == "<1 min");
    CHECK(av::sim::format_hours_played(900.0) == "15 min");
    CHECK(av::sim::format_hours_played(5400.0) == "1.5 h");
}

TEST_CASE("Drill tweaks round trip storage and apply cleanly to SceneDoc")
{
    const fs::path dir = lobby_scratch("tweaks");
    const fs::path file = dir / "drill-tweaks.json";

    av::sim::DrillTweaksMap initial;
    av::sim::DrillTweaks tw;
    tw.seconds = 120;
    tw.heads = true;
    tw.trSpeed = "fast";
    tw.trDist = "far";
    tw.trMove = "erratic";
    tw.trBots = "2";
    initial["a17a005000000110"] = tw;
    initial["noop-code"] = av::sim::DrillTweaks{};

    av::sim::save_drill_tweaks(file, initial);
    const auto loaded = av::sim::load_drill_tweaks(file);
    REQUIRE(loaded.contains("a17a005000000110"));
    CHECK_FALSE(loaded.contains("noop-code"));
    CHECK(loaded.at("a17a005000000110") == tw);

    av::sim::DrillFile drill;
    drill.item.name = "Aim Rush - Layout 1";
    drill.doc.rules.duration = 60.0;
    av::sim::SceneBlock smoke;
    smoke.id = "smoke-1";
    smoke.surface = "smoke";
    smoke.extras = {{"leaveAfter", 60.0}};
    drill.doc.blocks.push_back(smoke);
    av::sim::apply_drill_tweaks(drill, tw);
    CHECK(drill.doc.rules.duration == doctest::Approx(120.0));
    CHECK(drill.doc.rules.extras.at("headshotOnly") == true);

    CHECK(av::sim::heads_allowed(drill.doc, "Aim Rush - Layout 1"));
    CHECK(av::sim::heads_allowed(drill.doc, "Aim Reflex Rush"));
    CHECK_FALSE(av::sim::heads_allowed(drill.doc, "Ascent A Main"));
}

TEST_CASE("Lobby grouping, filtering per tab, and map picker ordering match openVaim")
{
    std::vector<av::sim::LobbyDrillEntry> entries;
    {
        av::sim::LobbyDrillEntry e1;
        e1.code = "ascent-easy";
        e1.fullName = "Easy-Ascent A Main";
        e1.name = av::sim::normalize_lobby_title(e1.fullName);
        e1.mapId = "ascent";
        e1.mapLabel = "Ascent";
        e1.mapKey = "ascent";
        e1.type = "aim";
        e1.typeLabel = "Pre-aim";
        e1.playCount = 100;
        e1.sortOrder = 2;
        e1.difficultyLevel = 1;
        e1.difficultyLabel = "Easy";
        entries.push_back(e1);

        av::sim::LobbyDrillEntry e2 = e1;
        e2.code = "ascent-hard";
        e2.fullName = "Hard-Ascent A Main";
        e2.difficultyLevel = 3;
        e2.difficultyLabel = "Hard";
        entries.push_back(e2);

        av::sim::LobbyDrillEntry e3;
        e3.code = "bonsai-hold";
        e3.fullName = "Split B Hold";
        e3.name = e3.fullName;
        e3.mapId = "bonsai";
        e3.mapLabel = "Split";
        e3.mapKey = "bonsai";
        e3.type = "hold";
        e3.typeLabel = "Angle holding";
        e3.playCount = 500;
        e3.sortOrder = 1;
        e3.fav = true;
        entries.push_back(e3);
    }

    std::map<std::string, av::sim::LobbyDrillEntry> by_code;
    for (const auto& e : entries) by_code.emplace(e.code, e);

    const auto groups = av::sim::build_lobby_groups(entries, {});
    REQUIRE(groups.size() == 2);
    CHECK(groups[0].versions.size() == 2);
    CHECK(groups[0].versions[0].label == "Easy");
    CHECK(groups[0].versions[1].label == "Hard");

    const auto ascent_tabs = av::sim::lobby_tabs_for_map(groups, by_code, "Ascent");
    REQUIRE(ascent_tabs.size() == 1);
    CHECK(ascent_tabs[0] == "Pre-aim");

    const auto all_tabs = av::sim::lobby_tabs_for_map(groups, by_code, "");
    REQUIRE(all_tabs.size() == 2);

    const auto only_hold = av::sim::filter_and_sort_groups(groups, by_code, "", "Angle holding", "", "rec", "");
    REQUIRE(only_hold.size() == 1);
    CHECK(only_hold[0]->code == "bonsai-hold");

    const auto only_fav = av::sim::filter_and_sort_groups(groups, by_code, "", "", "fav", "rec", "");
    REQUIRE(only_fav.size() == 1);
    CHECK(only_fav[0]->code == "bonsai-hold");

    const auto picker = av::sim::build_lobby_map_picker(groups, by_code, true, 3);
    REQUIRE(picker.size() == 5);
    CHECK(picker[0].id == "all");
    CHECK(picker[1].id == "ascent");
    CHECK(picker[2].id == "bonsai");
    CHECK(picker[3].id == "playlists");
    CHECK(picker[3].count == 3);
    CHECK(picker[4].isCreate);
}

TEST_CASE("Aim Rush picks, start weapon toggle, and DrillPlan builder")
{
    av::sim::DrillFile aim_rush;
    aim_rush.item.shareCode = "a17a005000000110";
    aim_rush.doc.rules.duration = 60.0;
    aim_rush.doc.playerSpawn = {{1.5, 0.0, 4.0}, 0.4};

    av::sim::SceneActor actor0;
    actor0.id = "actor-1";
    actor0.name = "Bot 1";
    av::sim::ReplayBehavior replay;
    replay.live = 2;
    actor0.behaviors.push_back(av::sim::Behavior{av::sim::BehaviorKind::replay, replay});
    aim_rush.doc.actors.push_back(actor0);

    aim_rush.doc.extras["dispatchers"] = nlohmann::json::array({
        {{"id", "dispatcher-1"}, {"routes", nlohmann::json::array({{{"templateId", "actor-1"}}})}}
    });
    aim_rush.doc.extras["waves"] = {
        {"plans", nlohmann::json::array({
            {{"bots", nlohmann::json::array({{{"d", "dispatcher-1"}, {"at", 0.0}}})}}
        })}
    };

    av::sim::apply_aim_rush_picks(aim_rush, av::sim::AimRushPick{.bots = 3, .mirror = true});
    CHECK(aim_rush.doc.actors.size() == 3);
    CHECK(aim_rush.doc.extras["dispatchers"].size() == 3);
    CHECK(aim_rush.doc.extras["waves"]["plans"][0]["bots"].size() == 3);
    const auto* r0 = aim_rush.doc.actors[0].behaviors[0].as<av::sim::ReplayBehavior>();
    REQUIRE(r0);
    CHECK(r0->extras.value("mimic", 0) == 1);

    av::sim::SceneSpawner sp;
    sp.id = "sp_0";
    sp.kind = av::sim::SpawnerKind::fixed;
    sp.actorTemplateId = "actor-1";
    sp.position = {0.0, 0.0, -5.0};
    aim_rush.doc.spawners.push_back(sp);

    const auto plan = av::sim::build_drill_plan(aim_rush.doc);
    CHECK(plan.count >= 1);
    REQUIRE(plan.starts.size() == 1);
    CHECK(plan.starts[0].x == doctest::Approx(1.5));

    av::sim::DrillLoadoutPick pick;
    pick = av::sim::toggle_start_gun("vandal", pick, "phantom");
    pick = av::sim::toggle_start_gun("vandal", pick, "sheriff");
    const auto guns = av::sim::resolve_start_guns("vandal", pick);
    REQUIRE(guns.main.has_value());
    CHECK(*guns.main == "phantom");
    CHECK(guns.side == "sheriff");
    CHECK(guns.first == "phantom");
    pick = av::sim::toggle_start_gun("vandal", pick, "reset");
    CHECK(pick == av::sim::DrillLoadoutPick{});
}
