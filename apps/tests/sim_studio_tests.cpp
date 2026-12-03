#include "av/core/json.hpp"
#include "av/sim/drill_round.hpp"
#include "av/sim/studio.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace {

using av::sim::ScenePoint;
using av::sim::StudioDrill;

std::filesystem::path fixture_root()
{
    return std::filesystem::path(AV_TEST_SOURCE_ROOT) / "apps/tests/fixtures/studio";
}

StudioDrill load_fixture(std::string_view name)
{
    return av::read_json(fixture_root() / "drills" / (std::string(name) + ".json"));
}

av::sim::ScenePoint point(double x, double y, double z)
{
    return {x, y, z};
}

} // namespace

TEST_CASE("Creator new drill matches upstream defaults")
{
    // app/studio/drill.js newDrill @f74986c
    const auto drill = av::sim::new_drill();
    CHECK(drill.at("v") == 1);
    CHECK(drill.at("place") == "range");
    CHECK(drill.at("rangeSize") == "medium");
    CHECK(drill.at("start").at("z") == 8);
    CHECK(drill.at("round").at("time") == 60);
    CHECK(drill.at("items").is_array());
    CHECK(drill.at("items").empty());
}

TEST_CASE("Creator item constructors and names")
{
    StudioDrill drill = av::sim::new_drill();
    drill["items"].push_back(av::sim::new_bot("still", point(0, 0, -2)));
    drill["items"].push_back(av::sim::new_bot("strafe", point(2, 0, -2)));
    drill["items"].push_back(av::sim::new_dot(point(1, 0, -3)));
    drill["items"].push_back(av::sim::new_wall(point(4, 0, 4)));
    drill["items"].push_back(av::sim::new_block("box", point(2, 0, 2)));
    const auto& holder = drill["items"][0];
    const auto& strafer = drill["items"][1];
    const auto& dot = drill["items"][2];
    const auto& wall = drill["items"][3];
    const auto& block = drill["items"][4];
    CHECK(av::sim::is_dot(dot));
    CHECK_FALSE(av::sim::is_dot(holder));
    CHECK(av::sim::item_name(drill, holder) == "Holder 1");
    CHECK(av::sim::item_name(drill, strafer) == "Strafer 1");
    CHECK(av::sim::item_name(drill, dot) == "Dot 1");
    CHECK(av::sim::item_name(drill, wall) == "Wall 1");
    CHECK(av::sim::item_name(drill, block) == "Box 1");
    // A second holder is number 2, the dot does not consume a holder number.
    drill["items"].push_back(av::sim::new_bot("still", point(-2, 0, -2)));
    CHECK(av::sim::item_name(drill, drill["items"][5]) == "Holder 2");
    // A detached copy is not in the drill, so upstream names it "Holder 0".
    auto copy = drill["items"][0];
    CHECK(av::sim::item_name(drill, copy) == "Holder 0");
    // A peek bot gets a two point cover, peek route, like newBot.
    const auto peeker = av::sim::new_bot("peek", point(0, 0, -3));
    CHECK(peeker.at("route").size() == 2);
    CHECK(peeker.at("route").at(0).at("x") == -2);
    CHECK(peeker.at("route").at(1).at("x") == 0);
}

TEST_CASE("Creator normalize fills options and cleans surfaces")
{
    StudioDrill drill = av::sim::new_drill();
    drill["items"].push_back(nlohmann::json{{"id", "bot-old"}, {"kind", "bot"}, {"move", "still"},
        {"x", 0}, {"y", 0}, {"z", 0}});
    drill["items"].push_back(nlohmann::json{{"id", "s"}, {"kind", "smoke"}, {"agent", "brimstone"}});
    drill["items"].push_back(nlohmann::json{{"id", "w"}, {"kind", "wall"}, {"surface", "stone"}});
    av::sim::normalize(drill);
    const auto& bot = drill["items"][0];
    CHECK(bot.contains("spots"));
    CHECK(bot.contains("flash"));
    CHECK(drill["items"][1].at("agent") == "omen");
    CHECK(drill["items"][2].at("surface") == "tile");
    CHECK(drill.at("arenaTheme") == "charcoal");
}

TEST_CASE("Creator compile matches upstream for range fixtures")
{
    // The expected docs were produced by compiling the same drill JSON with
    // app/studio/drill.js at f74986c and pinning meta.seed to 1.
    for (const auto* name : {"range-holder", "range-strafe", "range-peek", "range-cross",
             "range-patrol", "range-copycat", "range-trigger-trade", "range-waves",
             "range-onebyone", "range-dot", "range-clear", "range-zone", "range-spots",
             "range-trade-start", "range-spots-trade", "range-spots-trade-start",
             "range-waves-trade", "range-waves-trade-start"}) {
        CAPTURE(name);
        const auto drill = load_fixture(name);
        const auto compiled = av::sim::compile(drill);
        auto actual = av::sim::to_json(compiled.doc);
        auto expected = av::read_json(fixture_root() / "expected" / (std::string(name) + ".json"));
        actual["meta"]["seed"] = 1;
        expected["meta"]["seed"] = 1;
        CHECK(actual == expected);
        if (actual != expected) {
            MESSAGE("actual:   " << actual.dump());
            MESSAGE("expected: " << expected.dump());
        }
    }
}

TEST_CASE("Creator compile categories match upstream")
{
    CHECK(av::sim::compile(load_fixture("range-holder")).type == "basic");
    CHECK(av::sim::compile(load_fixture("range-holder")).doc.environment.map.has_value() == false);
    CHECK(av::sim::compile(load_fixture("range-clear")).type == "moment");
    auto map_drill = load_fixture("range-holder");
    map_drill["place"] = "ascent";
    map_drill["items"][7]["shoots"] = "off";
    const auto compiled = av::sim::compile(map_drill);
    CHECK(compiled.type == "aim");
    CHECK(compiled.doc.environment.map.value_or("") == "ascent");
    map_drill["items"][7]["shoots"] = "gold";
    CHECK(av::sim::compile(map_drill).type == "hold");
}

TEST_CASE("Creator export produces a loadable lobby drill")
{
    auto drill = load_fixture("range-strafe");
    drill["shareCode"] = "0123456789abcdef";
    drill["createTime"] = "2026-12-03 10:00:00";
    const auto exported = av::sim::export_scenario(drill);
    REQUIRE(exported.contains("item"));
    REQUIRE(exported.contains("scene"));
    CHECK(exported["item"]["type"] == "basic");
    CHECK(exported["scene"]["authorNickname"] == "AimVal");
    CHECK(exported["scene"]["schemaVersion"] == 2);
    CHECK(exported["item"]["shareCode"].get<std::string>().size() == 16);
    CHECK(exported["item"]["sceneKey"] == "set-" + exported["item"]["shareCode"].get<std::string>());
    // The same input gives the same share code and doc, so a re-export replaces
    // its file instead of creating a second drill.
    const auto again = av::sim::export_scenario(drill);
    CHECK(again["item"]["shareCode"] == exported["item"]["shareCode"]);
    // The output must parse through the same path the client uses.
    const auto parsed = av::sim::parse_drill(exported, "creator-test.json");
    CHECK(parsed.doc.schemaVersion == 2);
    CHECK(parsed.item.name == drill.at("name").get<std::string>());
    CHECK(parsed.scene.blockCount == parsed.doc.blocks.size());
    CHECK(av::sim::export_file_name(drill).starts_with("creator-range-"));
}

TEST_CASE("Creator import decompiles a lobby drill")
{
    auto drill = load_fixture("range-holder");
    drill["shareCode"] = "fedcba9876543210";
    drill["createTime"] = "2026-12-03 10:00:00";
    const auto exported = av::sim::export_scenario(drill);
    const auto parsed = av::sim::parse_drill(exported, "creator-import.json");
    const auto imported = av::sim::import_drill(parsed);
    CHECK(imported.at("place") == "range");
    CHECK(imported.at("name") == drill.at("name").get<std::string>());
    const auto items = imported.at("items");
    std::size_t bots = 0;
    std::size_t walls = 0;
    std::size_t blocks = 0;
    std::size_t smokes = 0;
    std::size_t targets = 0;
    for (const auto& item : items) {
        const auto kind = item.at("kind").get<std::string>();
        if (kind == "bot") {
            ++bots;
        } else if (kind == "wall") {
            ++walls;
        } else if (kind == "block") {
            ++blocks;
        } else if (kind == "smoke") {
            ++smokes;
        } else if (kind == "targets") {
            ++targets;
        }
    }
    CHECK(bots >= 1);
    CHECK(walls == 2);
    CHECK(blocks == 3);
    CHECK(smokes == 1);
    CHECK(targets == 1);
    // And the imported model compiles again without throwing.
    const auto recompiled = av::sim::compile(imported);
    CHECK(recompiled.doc.actors.size() == 2);
    CHECK(recompiled.doc.spawners.size() >= 2);
}

TEST_CASE("Creator build shapes produce collision")
{
    // app/studio/drill.js gameBlock @f74986c shapes that the shipped corpus did
    // not use: window, door, room, stairs, ramp and pillar.
    auto drill = av::sim::new_drill();
    drill["items"].push_back(av::sim::new_block("window", ScenePoint{-4, 0, 0}));
    drill["items"].push_back(av::sim::new_block("door", ScenePoint{-2, 0, 0}));
    drill["items"].push_back(av::sim::new_block("room", ScenePoint{2, 0, 0}));
    drill["items"].push_back(av::sim::new_block("stairs", ScenePoint{6, 0, 0}));
    drill["items"].push_back(av::sim::new_block("ramp", ScenePoint{8, 0, 0}));
    drill["items"].push_back(av::sim::new_block("pillar", ScenePoint{10, 0, 0}));
    const auto compiled = av::sim::compile(drill);
    REQUIRE(compiled.doc.blocks.size() == 7);
    const auto triangles = av::sim::drill_blocks(compiled.doc, false);
    CHECK(triangles.size() > 12 * 6);
    // A window wall is one box with a hole: more parts than a plain box.
    const auto plain = av::sim::drill_blocks([&] {
        auto box = av::sim::new_drill();
        box["items"].push_back(av::sim::new_block("box", ScenePoint{0, 0, 0}));
        return av::sim::compile(box).doc;
    }(), false);
    CHECK(triangles.size() > plain.size());
}

TEST_CASE("Creator copycat recording keeps the recorded run")
{
    // A take from the game: ticks of [x, y, z, crouch, firing, in the air],
    // 0.1 s apart, moving 1 m in z on the second tick.
    nlohmann::json take{{"dt", 0.1}, {"last", 4},
        {"ticks", nlohmann::json::array({nlohmann::json::array({0, 0, 0, 0, 0, 0}),
                      nlohmann::json::array({0, 0, 0, 0, 0, 0}),
                      nlohmann::json::array({0, 0, 1, 0, 1, 0}),
                      nlohmann::json::array({0.5, 0, 2, 0, 1, 0}),
                      nlohmann::json::array({1, 0, 3, 0, 0, 0})})},
        {"smokes", nlohmann::json{{"2", nlohmann::json::array({1, 0, 2})}}}};
    auto bot = av::sim::new_bot("copycat", ScenePoint{0, 0, 0});
    const auto track = av::sim::track_from_take(take, bot, ScenePoint{0, 0, 10});
    REQUIRE(track.is_object());
    CHECK(track.at("hz") == 30);
    CHECK(track.at("secs").get<double>() > 0);
    CHECK(track.at("p").size() % 6 == 0);
    bot["track"] = track;
    const auto frames = av::sim::copycat_frames(bot, ScenePoint{0, 0, 10});
    REQUIRE(frames.size() >= 6);
    CHECK((frames[4] == 0.0 || frames[4] == 1.0));
    auto drill = av::sim::new_drill();
    drill["items"].push_back(bot);
    const auto compiled = av::sim::compile(drill);
    CHECK(compiled.doc.actors.size() == 1);
    const auto* replay = [&]() -> const av::sim::ReplayBehavior* {
        for (const auto& behavior : compiled.doc.actors[0].behaviors) {
            if (const auto* data = behavior.as<av::sim::ReplayBehavior>()) {
                return data;
            }
        }
        return nullptr;
    }();
    REQUIRE(replay != nullptr);
    CHECK(replay->frames.size() >= 6);
}

TEST_CASE("Creator trades compile as spawnDelay with a top-level start")
{
    // No spots: the trade is a spawner. studio-trade-start-v1 writes
    // afterKillFirst true, which the parser accepts and the writer keeps.
    const auto start = av::sim::to_json(av::sim::compile(load_fixture("range-trade-start")).doc);
    REQUIRE(start["spawners"].size() == 2);
    const auto& spawner = start["spawners"][1];
    CHECK(spawner.contains("spawnDelay"));
    CHECK(spawner["afterKillFirst"] == true);
    CHECK_FALSE(spawner.contains("delay"));
    CHECK_FALSE(spawner.contains("first"));

    // Random spots: randomSpotDispatcher maps the trade delay to spawnDelay and
    // spreads the first-appearance fields at the top level.
    const auto spots =
        av::sim::to_json(av::sim::compile(load_fixture("range-spots-trade-start")).doc);
    REQUIRE(spots.contains("dispatchers"));
    const auto& dispatcher = spots["dispatchers"][0];
    CHECK(dispatcher.contains("afterKill"));
    CHECK(dispatcher.contains("spawnDelay"));
    CHECK(dispatcher["afterKillFirst"] == nlohmann::json::array({0.2, 0.6}));
    CHECK_FALSE(dispatcher.contains("delay"));
    CHECK_FALSE(dispatcher.contains("first"));

    // A wave trade maps the delay to spawnDelay and the plan marks the start.
    const auto waves =
        av::sim::to_json(av::sim::compile(load_fixture("range-waves-trade-start")).doc);
    REQUIRE(waves.contains("dispatchers"));
    bool wave_trade = false;
    for (const auto& entry : waves["dispatchers"]) {
        if (!entry.contains("afterKill")) {
            continue;
        }
        wave_trade = true;
        CHECK(entry.contains("spawnDelay"));
        CHECK_FALSE(entry.contains("delay"));
        CHECK_FALSE(entry.contains("first"));
        CHECK(entry["wave"] == true);
    }
    CHECK(wave_trade);
    REQUIRE(waves["waves"]["plans"][0]["bots"].size() == 2);
    CHECK(waves["waves"]["plans"][0]["bots"][1]["first"] == true);
    CHECK(waves["waves"]["plans"][0]["bots"][1]["n"] == 2);
}

TEST_CASE("Creator import keeps per-bot dispatchers")
{
    // Three holders with two random spots each. Before the fix the import made
    // one bot per actor and the compile merged them into one shared queue.
    auto drill = av::sim::new_drill();
    for (int i = 0; i < 3; ++i) {
        auto bot = av::sim::new_bot("still", point(-6.0 + i * 6.0, 0, -4));
        bot["spots"] = nlohmann::json::array(
            {nlohmann::json{{"x", -5.0 + i * 6.0}, {"y", 0}, {"z", -3}},
                nlohmann::json{{"x", -7.0 + i * 6.0}, {"y", 0}, {"z", -5}}});
        drill["items"].push_back(bot);
    }
    const auto parsed = av::sim::parse_drill(av::sim::export_scenario(drill), "creator-spots");
    const auto imported = av::sim::import_drill(parsed);
    const auto doc = av::sim::to_json(av::sim::compile(imported).doc);
    const bool has_spawners = doc.contains("spawners") && !doc["spawners"].empty();
    CHECK_FALSE(has_spawners);
    REQUIRE(doc.contains("dispatchers"));
    CHECK(doc["dispatchers"].size() == 3);
    for (const auto& dispatcher : doc["dispatchers"]) {
        CHECK(dispatcher["routes"].size() == 3);
        CHECK(dispatcher["order"] == "random");
    }
}

TEST_CASE("Creator import keeps independent spawners")
{
    // Twelve holders with no spots: the scene has one spawner per bot and the
    // import must not turn them into one turn queue.
    auto drill = av::sim::new_drill();
    for (int i = 0; i < 12; ++i) {
        drill["items"].push_back(av::sim::new_bot("still", point(-11.0 + i * 2.0, 0, -4)));
    }
    const auto exported = av::sim::export_scenario(drill);
    const auto parsed = av::sim::parse_drill(exported, "creator-pre-aim");
    const auto imported = av::sim::import_drill(parsed);
    CHECK(imported["round"]["order"] == "together");
    const auto doc = av::sim::to_json(av::sim::compile(imported).doc);
    CHECK(doc["spawners"].size() == 12);
    CHECK_FALSE(doc.contains("dispatchers"));

    // Pre-aim with fewer than four eligible spots leaves spawnerPick alone
    // instead of writing null (the flashers stay out of the pool).
    auto flashy = av::sim::new_drill();
    for (int i = 0; i < 10; ++i) {
        auto bot = av::sim::new_bot("still", point(-9.0 + i * 2.0, 0, -4));
        bot["flash"]["on"] = i < 8;
        flashy["items"].push_back(bot);
    }
    const auto flash_doc = av::sim::export_scenario(flashy)["scene"]["doc"];
    CHECK_FALSE(flash_doc["rules"].contains("spawnerPick"));
}

TEST_CASE("Creator export accepts wave drills")
{
    // Upstream names wave actors "Holder 0" because the dispatcher gets a
    // detached item copy; the exporter must match them through dispatcher-<n>.
    for (const auto* name : {"range-waves", "range-waves-trade"}) {
        CAPTURE(name);
        const auto drill = load_fixture(name);
        const auto exported = av::sim::export_scenario(drill);
        CHECK(exported["item"]["name"] == drill["name"]);
        const auto parsed = av::sim::parse_drill(exported, "creator-waves");
        CHECK(parsed.doc.extras.contains("waves"));
        CHECK(parsed.doc.extras.contains("dispatchers"));
    }
}

TEST_CASE("Creator {item, drill} draft shape round trips")
{
    const auto drill = load_fixture("range-spots");
    CHECK(av::sim::is_creator_draft(drill));
    const auto draft = av::sim::export_creator_draft(drill);
    REQUIRE(draft.contains("item"));
    REQUIRE(draft.contains("drill"));
    CHECK(draft["drill"]["name"] == drill["name"]);
    CHECK(av::sim::is_creator_draft(draft));
    const auto imported = av::sim::import_creator_draft(draft);
    CHECK(imported["items"].size() == drill["items"].size());
    CHECK(imported["round"]["order"] == drill["round"]["order"]);
    const auto item_only = nlohmann::json{{"item", draft["item"]}, {"drill", drill}};
    CHECK(av::sim::import_creator_draft(item_only)["items"].size() == drill["items"].size());
}

TEST_CASE("Creator collision ports upstream block parts")
{
    const auto doc_for = [](av::sim::BlockShape shape) {
        auto drill = av::sim::new_drill();
        drill["items"].push_back(av::sim::new_block("box", point(0, 0, 0)));
        auto compiled = av::sim::compile(drill);
        compiled.doc.blocks.erase(
            std::remove_if(compiled.doc.blocks.begin(), compiled.doc.blocks.end(),
                [](const av::sim::SceneBlock& block) { return block.id != "block-1"; }),
            compiled.doc.blocks.end());
        for (auto& block : compiled.doc.blocks) {
            block.shape = shape;
        }
        return compiled.doc;
    };
    const auto item_block = [](const av::sim::SceneDoc& doc) -> const av::sim::SceneBlock& {
        for (const auto& block : doc.blocks) {
            if (block.id == "block-1") {
                return block;
            }
        }
        throw std::runtime_error("block-1 missing");
    };
    const auto triangles = [](const av::sim::SceneDoc& doc) {
        return av::sim::drill_blocks(doc, false).size();
    };
    CHECK(triangles(doc_for(av::sim::BlockShape::box)) == 12);
    // A missing opening hole is half the block, so four parts remain.
    CHECK(triangles(doc_for(av::sim::BlockShape::opening)) == 48);
    // A room without open faces has all six walls, floor and ceiling included.
    CHECK(triangles(doc_for(av::sim::BlockShape::hollow)) == 72);
    auto open_room = doc_for(av::sim::BlockShape::hollow);
    open_room.blocks[0].openFaces = {"ny", "py"};
    CHECK(triangles(open_room) == 48);
    // A pillar is a 16-sided prism with radius min(x, z) / 2.
    auto pillar = doc_for(av::sim::BlockShape::cylinder);
    CHECK(triangles(pillar) == 16 * 4);
    for (const auto& triangle : av::sim::drill_blocks(pillar, false)) {
        for (const auto& corner : triangle) {
            CHECK(std::hypot(corner.x - item_block(pillar).position.x,
                      corner.z - item_block(pillar).position.z)
                <= 1.0 + 1e-9);
        }
    }
    // An arch is not a solid box: four side parts plus the stepped crown (the
    // two segments that meet at the crown collapse to zero height).
    CHECK(triangles(doc_for(av::sim::BlockShape::arch)) == 14 * 12);
}

