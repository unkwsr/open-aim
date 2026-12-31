#include "../client/death_camera.hpp"
#include "../client/drill_session.hpp"
#include "../client/ingame_hud.hpp"
#include "../client/overlay.hpp"

#include "av/core/json.hpp"
#include "av/core/log.hpp"

#include <d3d11.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <doctest/doctest.h>
#include <fstream>
#include <limits>
#include <numbers>
#include <set>
#include <thread>

TEST_CASE("Wave HUD shows current group and countdown")
{
    av::sim::DrillWaves waves;
    waves.wave = 2; waves.waves = 3; waves.group = 2; waves.groups = 2;
    waves.play = 1; waves.plays = 2; waves.next = 0.5; waves.first = false;
    auto text = aimval::wave_hud_text(waves);
    CHECK(text.label == "Next group in 0.5 s");
    CHECK(text.value == "2/2");
    CHECK(text.sub == "Wave 2/3");
    waves.phase = av::sim::DrillWaves::Phase::live;
    text = aimval::wave_hud_text(waves);
    CHECK(text.label == "Wave");
    CHECK(text.value == "2/3");
    CHECK(text.sub == "Group 2/2   Play 1/2");
    waves.phase = av::sim::DrillWaves::Phase::done;
    text = aimval::wave_hud_text(waves);
    CHECK(text.label == "All waves");
    CHECK(text.value == "Cleared");
}

// raze-ult-hud-native-v1
TEST_CASE("Counter Raze ult HUD prompts for the dot, then shows the result")
{
    using Hold = av::sim::DrillRazeIntercept::Hold;
    av::sim::DrillRazeIntercept raze;
    raze.attempt = 1;
    raze.launchT = 2.0;
    const auto title = [&] { return aimval::raze_intercept_hud_text(raze).title; };
    CHECK(title() == "AIM AT THE MIDDLE DOT TO START");
    raze.hold = Hold::hold;
    CHECK(title() == "HOLD: MOVE WHEN THE DOT IS GREEN");
    raze.hold = Hold::left;
    CHECK(title() == "LEFT THE MIDDLE: NEW WALL, AIM AT THE DOT");
    raze.hold = Hold::free;
    raze.t = 2.5;
    CHECK(title() == "KILL RAZE IN THE AIR, BEFORE HER ROCKET");
    raze.fired = true;
    CHECK(title() == "KILL RAZE, THEN DISMISS HER ROCKET");
    raze.killed = true;
    CHECK(title() == "DISMISS: ROCKET INCOMING");
    raze.result = "hit";
    CHECK(title() == "ROCKET HIT: TRY AGAIN");
    CHECK_FALSE(aimval::raze_intercept_hud_text(raze).win);
    raze.result = "win";
    raze.wins = raze.streak = raze.best = 1;
    raze.tries = 2;
    const auto text = aimval::raze_intercept_hud_text(raze);
    CHECK(text.win);
    CHECK(text.title == "RAZE KILLED + ROCKET DISMISSED: SUCCESS");
    CHECK(text.sub == "ATTEMPT 1  \xc2\xb7  1/2 SUCCESS  \xc2\xb7  STREAK 1  \xc2\xb7  BEST 1");
}

namespace {

using namespace aimval;
using namespace av::sim;
using av::audio::Cue;
using nlohmann::json;

using av::audio::cue_names;

}


TEST_CASE("Ingame HUD ability bar uses the scaled bottom-center anchors")
{
    const auto hd = ability_bar_layout(1920, 1080);
    CHECK(hd.row_left == 734.f);
    CHECK(hd.pitch == 113.f);
    CHECK(hd.slot == 93.f);
    CHECK(hd.icon_size == 45.f);
    CHECK(hd.charge_width == 96.f);
    CHECK(hd.charge_height == 20.f);
    CHECK(hd.icon_cy == 1018.f);
    CHECK(hd.charge_top == 1042.f);
    CHECK(hd.key_cy == 1066.f);
    CHECK(hd.slot_cx(0) == 790.5f);
    CHECK(hd.slot_cx(1) == 903.5f);
    CHECK(hd.slot_cx(2) == 1016.5f);
    CHECK(hd.slot_cx(3) == 1129.5f);

    const auto qhd = ability_bar_layout(2560, 1440);
    CHECK(qhd.row_left == doctest::Approx(978.6667f));
    CHECK(qhd.pitch == doctest::Approx(150.6667f));
    CHECK(qhd.slot == 124.f);
    CHECK(qhd.icon_size == 60.f);
    CHECK(qhd.charge_width == 128.f);
    CHECK(qhd.charge_height == doctest::Approx(26.6667f));
    CHECK(qhd.icon_cy == doctest::Approx(1357.3333f));
    CHECK(qhd.charge_top == doctest::Approx(1389.3333f));
    CHECK(qhd.key_cy == doctest::Approx(1421.3333f));
    CHECK(qhd.slot_cx(0) == 1054.f);
    CHECK(qhd.slot_cx(1) == doctest::Approx(1204.6667f));
    CHECK(qhd.slot_cx(2) == doctest::Approx(1355.3333f));
    CHECK(qhd.slot_cx(3) == 1506.f);

    for (const auto layout : {hd, qhd}) {
        CHECK(layout.icon_cy + .5f * layout.icon_size < layout.charge_top);
        CHECK(layout.charge_top < layout.pip_cy);
        CHECK(layout.pip_cy < layout.charge_top + layout.charge_height);
        CHECK(layout.charge_top + layout.charge_height < layout.key_cy);
    }
    const auto legacy = ability_bar_layout(1920, 1080, true);
    CHECK(legacy.pitch == 108.f);
    CHECK(legacy.icon_cy == 969.f);
    CHECK(legacy.charge_top == 994.f);
    CHECK(legacy.pip_cy == 1016.f);
    CHECK(legacy.key_cy == 1031.f);
}

TEST_CASE("H4 drill enemy portrait count rule")
{
    CHECK(drill_enemy_portrait_count(8, true, false, true) == 5);
    CHECK(drill_enemy_portrait_count(6, true, false, true) == 5);
    CHECK(drill_enemy_portrait_count(5, true, false, true) == 5);
    CHECK(drill_enemy_portrait_count(4, true, false, true) == 4);
    CHECK(drill_enemy_portrait_count(1, true, false, true) == 1);
    CHECK(drill_enemy_portrait_count(0, true, false, false) == 0);
    CHECK(drill_enemy_portrait_count(0, false, false, true) == 5);
    CHECK(drill_enemy_portrait_count(0, false, false, false) == 0);
    CHECK(drill_enemy_portrait_count(2, true, true, true) == 5);
    CHECK(drill_enemy_portrait_count(0, true, true, false) == 0);
}

TEST_CASE("D8 combat report uses the lethal drill shooter")
{
    namespace fs = std::filesystem;
    const fs::path source = AV_TEST_SOURCE_ROOT;
    const auto root = fs::path(AV_TEST_SCRATCH) / "d8-drill";
    fs::create_directories(root / "data/drills");
    fs::create_directories(root / "data/rulesets");
    for (const auto* file : {"upstream-drills.json", "upstream.json", "upstream-weapons.json",
                             "player-loadout.json", "valorant.json"}) {
        fs::copy_file(source / "data/rulesets" / file, root / "data/rulesets" / file,
                      fs::copy_options::overwrite_existing);
    }
    auto arena = av::read_json(source / "data/drills/arena.json");
    arena["spawners"] = json::array({arena["spawners"][1]});
    arena["spawners"][0]["position"]["y"] = 0;
    auto& actor = arena["actors"][0];
    actor["name"] = "Training bot";
    actor["body"] = {{"shape", "humanoid"}, {"headSize", 1}, {"bodyWidth", .44},
                     {"bodyHeight", 1.8}, {"look", "kayo"}, {"weapon", "vandal"}};
    actor["health"] = 200;
    actor["armor"] = 50;
    actor["behaviors"] = json::parse(R"([{
        "kind": "shooter", "difficulty": "hard", "reaction": [0.2, 0.5],
        "fireInterval": [0.35, 0.5], "aimErrorDeg": 4, "maxRangeM": 40
    }])");
    arena["rules"]["playerDeath"] = "endRound";
    std::ofstream(root / "data/drills/arena.json") << arena.dump();
    DrillSession drill(root, {"aimval-arena", "", "", "", "vandal", "arena.json"}, 8);
    for (int i = 0; i < 1280 && !drill.result().complete; ++i)
        drill.advance(tick_seconds, nullptr);
    REQUIRE(drill.result().playerDied);
    const auto frame = drill.presentation();
    REQUIRE(frame.combat_report);
    REQUIRE(frame.death_age == 0);
    REQUIRE(frame.killer_id != 0);
    const auto& report = *frame.combat_report;
    REQUIRE(report.opponents.size() == 1);
    CHECK(report.killer_player_name == "Training bot");
    CHECK(report.killer_health == 200);
    CHECK(report.killer_armor == 50);
    CHECK(report.killer_agent_name == "KAY/O");
    CHECK(report.killer_weapon_name == "Vandal");
    const auto& row = report.opponents.front();
    CHECK(row.is_killer);
    CHECK(row.damage_taken == doctest::Approx(drill.result().damageTaken));
    CHECK(row.hits_taken.total_hits() == drill.result().enemyShotsHit);
    CHECK(row.hits_dealt.total_hits() == drill.result().hits);
    CHECK(row.hits_dealt.total_hits() == 0);
}


TEST_CASE("Overlay row layout places stats left-to-right and room code top-right")
{
    for (const auto& [w, h] : std::array<std::pair<float, float>, 2>{
             {{1920.f, 1080.f}, {2560.f, 1440.f}}}) {
        const float scale = h / 1080.f;
        const auto row = aimval::overlay_row_layout(
            {175.f * scale, 230.f * scale, 200.f * scale, 150.f * scale},
            true, true, 181.f * scale, w, scale, true, true);
        REQUIRE(row.error.has_value());
        CHECK(row.error->x0 == doctest::Approx(row.loss->x1 + 13.f * scale));
        CHECK(row.room->x0 > row.error->x1);
        REQUIRE(row.rtt.has_value());
        REQUIRE(row.loss.has_value());
        REQUIRE(row.room.has_value());
        for (const auto& box : {row.fps, *row.rtt, *row.loss, *row.room}) {
            CHECK(box.y0 == 0.f);
            CHECK(box.y1 == doctest::Approx(16.f * scale));
            CHECK(box.x1 > box.x0);
        }
        CHECK(row.fps.x0 == doctest::Approx(14.f * scale));
        CHECK(row.fps.x1 - row.fps.x0 == doctest::Approx(179.f * scale));
        CHECK(row.rtt->x0 == doctest::Approx(row.fps.x1 + 13.f * scale));
        CHECK(row.loss->x0 == doctest::Approx(row.rtt->x1 + 13.f * scale));
        CHECK(row.room->x0 > row.loss->x1);
        CHECK(row.room->x1 == doctest::Approx(w - 14.f * scale));
    }
    const auto drill = aimval::overlay_row_layout({175.f, 0.f, 0.f, 0.f}, false, false, 0.f, 1920.f, 1.f);
    CHECK_FALSE(drill.rtt.has_value());
    CHECK_FALSE(drill.loss.has_value());
    CHECK_FALSE(drill.room.has_value());
}

TEST_CASE("FPS graph sits in VALORANT's box at the right edge")
{
    for (const auto& [w, h] : std::array<std::pair<float, float>, 3>{
             {{1920.f, 1080.f}, {2560.f, 1440.f}, {1280.f, 960.f}}}) {
        const float scale = h / 1080.f;
        const auto graph = aimval::overlay_graph_layout(w, h, scale);
        CHECK(graph.slot.x1 == w);
        CHECK(graph.slot.x0 == doctest::Approx(w - 157.5f * scale));
        CHECK(graph.slot.y0 == doctest::Approx(h * .2f));
        CHECK(graph.slot.y1 - graph.slot.y0 == doctest::Approx(60.f * scale));
        CHECK(graph.frame.x0 > graph.slot.x0);
        CHECK(graph.frame.x1 < graph.slot.x1);
        CHECK(graph.frame.y0 > graph.slot.y0 + 16.f * scale);
        CHECK(graph.frame.y1 < graph.slot.y1);
    }
    // With both graphs on, Client FPS takes the left box.
    const auto left = aimval::overlay_graph_layout(1920, 1080, 1, true), right = aimval::overlay_graph_layout(1920, 1080, 1);
    CHECK(left.slot.x1 == right.slot.x0);
    CHECK(left.slot.y0 == right.slot.y0);
    CHECK(aimval::overlay_shot_graph_top(0) == .2);
    CHECK(aimval::overlay_shot_graph_top(3.5) == 3.5);
    CHECK(aimval::overlay_shot_graph_top(45) == 20);
    CHECK(aimval::overlay_graph_top(20) == 60);
    CHECK(aimval::overlay_graph_top(240) == 250);
    CHECK(aimval::overlay_graph_top(2000) == 1000);
}
