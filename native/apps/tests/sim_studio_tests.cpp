#include "av/core/json.hpp"
#include "av/sim/drill_round.hpp"
#include "av/sim/studio.hpp"
#include "av/sim/drill_shuffle.hpp"
#include "drill_runtime.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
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
             "range-waves-trade", "range-waves-trade-start", "zone-spot", "zone-turn-spot",
             "zone-spot-far", "zone-dot-wall", "range-peek-flash",
             "range-peek-flash-zone-spot"}) {
        CAPTURE(name);
        const auto drill = load_fixture(name);
        const auto compiled = av::sim::compile(drill);
        auto actual = av::sim::to_json(compiled.doc);
        auto expected = av::read_json(fixture_root() / "expected" / (std::string(name) + ".json"));
        actual["meta"]["seed"] = 1;
        expected["meta"]["seed"] = 1;
        // Legacy upstream fixtures predate live-facing A-D. Verify their original
        // routes unchanged; the extension itself has dedicated coverage below.
        for (auto& actor : actual["actors"]) for (auto& behavior : actor["behaviors"]) {
            behavior.erase("facePlayer");
            behavior.erase("facePlayerStrafe");
            behavior.erase("peekCombat");
        }
        CHECK(actual == expected);
        if (actual != expected) {
            MESSAGE("actual:   " << actual.dump());
            MESSAGE("expected: " << expected.dump());
        }
    }
}

TEST_CASE("Creator peek arrival shooting chance compiles and round trips")
{
    for (const double chance : {-5.0, 0.0, 25.0, 100.0, 150.0}) {
        CAPTURE(chance);
        auto drill = av::sim::new_drill("range");
        drill["round"]["order"] = "inOrder";
        auto bot = av::sim::new_bot("peek", point(0, 0, -8));
        bot["peekShootChance"] = chance;
        drill["items"].push_back(bot);
        av::sim::normalize(drill);
        CHECK(drill["items"][0]["peekShootChance"] == chance);
        const auto compiled = av::sim::to_json(av::sim::compile(drill).doc);
        bool found = false;
        for (const auto& behavior : compiled["actors"][0]["behaviors"]) {
            if (!behavior.contains("peekCombat")) continue;
            found = true;
            CHECK(behavior["peekCombat"]["firstShotChance"].get<double>()
                == doctest::Approx(std::clamp(chance, 0.0, 100.0) / 100.0));
        }
        CHECK(found);
        const auto parsed = av::sim::parse_drill(av::sim::export_scenario(drill), "arrival-chance.json");
        const auto imported = av::sim::import_drill(parsed);
        bool importedPeeker = false;
        for (const auto& item : imported["items"]) {
            if (item.value("move", "") != "peek") continue;
            importedPeeker = true;
            CHECK(item["peekShootChance"].get<double>()
                == doctest::Approx(std::clamp(chance, 0.0, 100.0)));
        }
        CHECK(importedPeeker);
    }
}

TEST_CASE("Creator orbit compiles and round trips full circles and partial arcs")
{
    for (const double degrees : {90.0, 180.0, 360.0}) for (const bool clockwise : {false, true}) {
        auto drill = av::sim::new_drill("range");
        drill["round"]["order"] = "inOrder";
        auto bot = av::sim::new_bot("orbit", point(4, 0, -8));
        bot["orbitArc"] = degrees;
        bot["orbitClockwise"] = clockwise;
        bot["orbitFacing"] = "tangent";
        drill["items"].push_back(bot);
        av::sim::normalize(drill);
        const auto compiled = av::sim::to_json(av::sim::compile(drill).doc);
        const auto& behaviors = compiled["actors"][0]["behaviors"];
        const auto path = std::ranges::find_if(behaviors, [](const auto& b) { return b.contains("arc"); });
        REQUIRE(path != behaviors.end());
        CHECK((*path)["kind"] == "path");
        CHECK((*path)["loop"] == true);
        CHECK((*path)["arc"]["degrees"] == degrees);
        CHECK((*path)["arc"]["direction"] == (clockwise ? 1 : -1));
        CHECK_FALSE(path->contains("facePlayer"));
        const auto& points = (*path)["waypoints"];
        for (std::size_t i = 0; i < points.size(); ++i) {
            const auto& p = points[i]; const auto& q = points[(i + 1) % points.size()];
            CHECK(std::hypot(p["x"].template get<double>(), p["z"].template get<double>() + 8) == doctest::Approx(4).epsilon(.003));
            CHECK(std::hypot(q["x"].template get<double>() - p["x"].template get<double>(),
                q["z"].template get<double>() - p["z"].template get<double>()) <= .27);
        }
        const auto parsed = av::sim::parse_drill(av::sim::export_scenario(drill), "orbit.json");
        const auto imported = av::sim::import_drill(parsed);
        bool found = false;
        for (const auto& item : imported["items"]) {
            if (item.value("move", "") != "orbit") continue;
            found = true;
            CHECK(item["orbitArc"] == degrees);
            CHECK(item["orbitRadius"] == 4);
            CHECK(item["orbitClockwise"] == clockwise);
            CHECK(item["orbitFacing"] == "tangent");
            CHECK_FALSE(item.contains("route"));
        }
        CHECK(found);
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

TEST_CASE("Scene shuffle is deterministic and stays inside its group")
{
    // Two groups of two actors each; one crouchable, one keepWeapon.
    const auto run = [](std::uint32_t seedValue) {
        av::sim::SceneDoc doc;
        for (const auto& id : {"a1", "a2", "b1", "b2"}) {
            av::sim::SceneActor actor;
            actor.id = id;
            actor.body.motion = "walk";
            doc.actors.push_back(std::move(actor));
        }
        nlohmann::json shuffle;
        shuffle["groups"] = nlohmann::json::array({
            {{"actors", {"a1", "a2"}}, {"crouchable", true}},
            {{"actors", {"b1", "b2"}}, {"keepWeapon", true}},
        });
        shuffle["crouch"] = 1;
        doc.extras["aimShuffle"] = std::move(shuffle);
        av::sim::drill_detail::Random rng{seedValue};
        av::sim::drill_detail::apply_scene_shuffle(doc, rng, nullptr);
        return doc;
    };

    auto first = run(7);
    auto second = run(7);
    for (std::size_t i = 0; i < first.actors.size(); ++i) {
        CHECK(first.actors[i].body.look == second.actors[i].body.look);
        CHECK(first.actors[i].body.weapon == second.actors[i].body.weapon);
        CHECK(first.actors[i].body.motion == second.actors[i].body.motion);
    }

    // Every bot got a choice: look is set on every actor.
    for (const auto& actor : first.actors) {
        REQUIRE(actor.body.look.has_value());
    }
    // Find actors by id using indices.
    int a1Idx = -1, b1Idx = -1;
    for (std::size_t i = 0; i < first.actors.size(); ++i) {
        if (first.actors[i].id == "a1") a1Idx = static_cast<int>(i);
        if (first.actors[i].id == "b1") b1Idx = static_cast<int>(i);
    }
    REQUIRE(a1Idx >= 0);
    REQUIRE(b1Idx >= 0);
    CHECK(first.actors[a1Idx].body.weapon.has_value());
    const auto& a1Weapon = *first.actors[a1Idx].body.weapon;
    bool isRifle = (a1Weapon == "vandal") || (a1Weapon == "phantom");
    CHECK(isRifle);
    // keepWeapon group keeps no weapon, crouchable group got exactly one crouching group (2 actors).
    CHECK_FALSE(first.actors[b1Idx].body.weapon.has_value());
    int crouchers = 0;
    for (const auto& actor : first.actors) {
        if (actor.body.motion && *actor.body.motion == "crouch") {
            ++crouchers;
        }
    }
    // With crouch=1 and a group of 2 actors, both in that group crouch.
    CHECK(crouchers == 2);

    // A scene without aimShuffle is untouched.
    av::sim::SceneDoc plain;
    av::sim::SceneActor actor;
    actor.id = "solo";
    plain.actors.push_back(std::move(actor));
    auto before = plain;
    av::sim::drill_detail::Random plainRng{7};
    av::sim::drill_detail::apply_scene_shuffle(plain, plainRng, nullptr);
    CHECK(plain.actors.size() == 1);
    CHECK_FALSE(plain.actors[0].body.look.has_value());
    CHECK_FALSE(plain.actors[0].body.weapon.has_value());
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

TEST_CASE("Creator import keeps peek spots, runner spots and random peeks stable")
{
    const auto as_scene = [](const av::sim::StudioDrill& drill) {
        return av::sim::parse_drill(av::sim::export_scenario(drill), "creator-roundtrip.json");
    };

    // A peeker with a strafe and a hold at the same spot, plus a second spot.
    // The import must take the peek spot (route[1]), not the end of the A-D
    // strafe, or it walks half the peek width further out on every pass.
    auto peeker = av::sim::new_drill();
    auto peek = av::sim::new_bot("peek", point(0, 0, -3));
    peek["peekStrafe"] = "random";
    peek["spots"] = nlohmann::json::array({nlohmann::json{{"x", 4}, {"y", 0}, {"z", -3},
        {"route", nlohmann::json::array({nlohmann::json{{"x", 2}, {"y", 0}, {"z", -3}},
                      nlohmann::json{{"x", 4}, {"y", 0}, {"z", -3}}})}}});
    peeker["items"].push_back(peek);
    av::sim::StudioDrill peek_now = peeker;
    for (int pass = 0; pass < 4; ++pass) {
        CAPTURE(pass);
        const auto parsed = as_scene(peek_now);
        const auto& dispatcher = parsed.doc.extras["dispatchers"][0];
        REQUIRE(dispatcher["routes"].size() == 4);
        peek_now = av::sim::import_drill(parsed);
        const auto& bot = peek_now["items"][0];
        CHECK(bot["peekStrafe"] == "random");
        REQUIRE(bot["spots"].size() == 1);
        CHECK(bot["route"][1]["x"] == 0.0);
        CHECK(bot["route"][1]["z"] == -3.0);
        CHECK(bot["spots"][0]["route"][1]["x"] == 4.0);
        CHECK(bot["spots"][0]["route"][1]["z"] == -3.0);
    }

    // A runner with an extra spot keeps one route per spot instead of losing
    // the extra spot (bot_spots needs a route on every extra spot).
    auto runner = av::sim::new_drill();
    auto cross = av::sim::new_bot("cross", point(0, 0, -3));
    cross["spots"] = nlohmann::json::array({nlohmann::json{{"x", 0}, {"y", 0}, {"z", -6},
        {"route", nlohmann::json::array({nlohmann::json{{"x", -4}, {"y", 0}, {"z", -6}},
                      nlohmann::json{{"x", 4}, {"y", 0}, {"z", -6}}})}}});
    runner["items"].push_back(cross);
    av::sim::StudioDrill runner_now = runner;
    for (int pass = 0; pass < 4; ++pass) {
        CAPTURE(pass);
        const auto parsed = as_scene(runner_now);
        const auto& dispatcher = parsed.doc.extras["dispatchers"][0];
        CHECK(dispatcher["routes"].size() == 2);
        runner_now = av::sim::import_drill(parsed);
        CHECK(runner_now["items"][0]["spots"].size() == 1);
        CHECK(runner_now["items"][0]["x"] == -4.0);
    }
}

TEST_CASE("Creator preserves weighted flash peeks")
{
    auto drill = av::sim::new_drill();
    auto bot = av::sim::new_bot("peek", point(0, 0, -3));
    bot["peekStrafe"] = "random";
    bot["flash"]["on"] = true;
    bot["flash"]["chance"] = 75;
    bot["flash"]["agent"] = "breach";
    bot["flash"]["target"] = {{"x", 2}, {"z", -4}};
    drill["items"].push_back(bot);
    for (int pass = 0; pass < 2; ++pass) {
        const auto scene = av::sim::parse_drill(av::sim::export_scenario(drill), "flash");
        REQUIRE(scene.doc.extras["dispatchers"][0]["routes"].size() == 8);
        drill = av::sim::import_drill(scene);
        CHECK(drill["items"][0]["peekStrafe"] == "random");
        CHECK(drill["items"][0]["flash"]["on"] == true);
        CHECK(drill["items"][0]["flash"]["chance"] == 75);
        CHECK(drill["items"][0]["flash"]["agent"] == "breach");
    }
}

TEST_CASE("Creator import round trips every shipped creator scenario")
{
    // The same loop as tools/studio/roundtrip.mjs, reduced to the structure of
    // the three scenarios that used to lose dispatchers or double routes.
    const auto compare_structure = [](const av::sim::DrillFile& original,
                                       const av::sim::StudioDrill& drill) {
        const auto doc = av::sim::to_json(av::sim::compile(drill).doc);
        const auto count = [](const nlohmann::json& value) {
            return value.is_array() ? value.size() : (value.is_null() ? 0 : 1);
        };
        return count(doc["spawners"]) == original.doc.spawners.size()
            && count(doc["dispatchers"]) == original.doc.extras.value("dispatchers",
                   nlohmann::json::array())
                   .size()
            && count(doc["actors"]) == original.doc.actors.size();
    };
    for (const auto* name : {"creator-fracture-drill-300-hp-tracking",
             "creator-fracture-drill-hold-a-site", "creator-haven-a-long-hold", "creator-icebox-hold-site",
             "creator-sunset-drill-top-mid-holding"}) {
        CAPTURE(name);
        const auto scenario = std::filesystem::path(AV_UPSTREAM_DIR) / "scenarios"
            / (std::string(name) + ".json");
        if (!std::filesystem::exists(scenario)) {
            MESSAGE("skipping: upstream scenario missing");
            continue;
        }
        const auto original = av::sim::load_drill(scenario);
        auto exported = av::sim::export_scenario(av::sim::import_drill(original));
        for (int pass = 0; pass < 4; ++pass) {
            CAPTURE(pass);
            const auto parsed = av::sim::parse_drill(exported, "creator-roundtrip.json");
            const auto imported = av::sim::import_drill(parsed);
            CHECK(compare_structure(original, imported));
            exported = av::sim::export_scenario(imported);
        }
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

TEST_CASE("Creator block defaults match upstream mt")
{
    // A scene block may omit steps: mt defaults stairs to 8, not round(height /
    // 0.25). A 3 m tall stair then has 8 steps, 96 triangles.
    const auto stair_doc = [](std::optional<std::int64_t> steps) {
        auto doc = [&] {
            auto drill = av::sim::new_drill();
            drill["items"].push_back(av::sim::new_block("box", point(0, 0, 0)));
            return av::sim::compile(drill).doc;
        }();
        doc.blocks.erase(std::remove_if(doc.blocks.begin(), doc.blocks.end(),
                             [](const av::sim::SceneBlock& block) {
                                 return block.id != "block-1";
                             }),
            doc.blocks.end());
        auto& block = doc.blocks.front();
        block.shape = av::sim::BlockShape::stairs;
        block.size = {4, 3, 1};
        block.steps = steps;
        return doc;
    };
    const auto implicit_stairs = av::sim::drill_blocks(stair_doc(std::nullopt), false);
    const auto eight_stairs = av::sim::drill_blocks(stair_doc(8), false);
    CHECK(implicit_stairs.size() == 8 * 12);
    REQUIRE(implicit_stairs.size() == eight_stairs.size());
    for (std::size_t i = 0; i < implicit_stairs.size(); ++i) {
        CHECK(implicit_stairs[i] == eight_stairs[i]);
    }

    // A missing arch rise is half of min(hole.width, size.x), not half the
    // clipped hole. Here the hole is 1.2 wide and offset to the edge, so the
    // clipped width is 1.1: the default rise is 0.6, not 0.55.
    const auto arch_doc = [](std::optional<double> rise) {
        auto doc = [&] {
            auto drill = av::sim::new_drill();
            drill["items"].push_back(av::sim::new_block("box", point(0, 0, 0)));
            return av::sim::compile(drill).doc;
        }();
        doc.blocks.erase(std::remove_if(doc.blocks.begin(), doc.blocks.end(),
                             [](const av::sim::SceneBlock& block) {
                                 return block.id != "block-1";
                             }),
            doc.blocks.end());
        auto& block = doc.blocks.front();
        block.shape = av::sim::BlockShape::arch;
        block.size = {4, 6, 1};
        block.hole = av::sim::BlockHole{1.2, 3.0, 1.5, 0.0};
        block.steps = 4;
        block.archRise = rise;
        return doc;
    };
    const auto implicit_arch = av::sim::drill_blocks(arch_doc(std::nullopt), false);
    const auto default_rise = av::sim::drill_blocks(arch_doc(0.6), false);
    const auto clipped_rise = av::sim::drill_blocks(arch_doc(0.55), false);
    REQUIRE(implicit_arch.size() == default_rise.size());
    for (std::size_t i = 0; i < implicit_arch.size(); ++i) {
        CHECK(implicit_arch[i] == default_rise[i]);
    }
    bool differs = implicit_arch.size() != clipped_rise.size();
    for (std::size_t i = 0; !differs && i < implicit_arch.size(); ++i) {
        differs = implicit_arch[i] != clipped_rise[i];
    }
    CHECK(differs);
}

TEST_CASE("Creator zone samples keep points apart and follow the map floor")
{
    // Port: app/studio/drill.js zoneSamples @f74986c. One still bot with a turned
    // zone gets 12 hidden points, all at least 0.6 m apart.
    auto drill = av::sim::new_drill();
    auto bot = av::sim::new_bot("still", point(0, 0, -4));
    bot["facing"] = 0;
    bot["zone"] = nlohmann::json{{"on", true}, {"w", 6}, {"d", 2}, {"turn", 30}};
    drill["items"].push_back(bot);
    const auto plain = av::sim::to_json(av::sim::compile(drill).doc);
    REQUIRE(plain.contains("dispatchers"));
    const auto& routes = plain["dispatchers"][0]["routes"];
    REQUIRE(routes.size() == 12);
    for (std::size_t i = 0; i < routes.size(); ++i) {
        CHECK(routes[i]["at"]["y"] == 0.0);
        for (std::size_t j = i + 1; j < routes.size(); ++j) {
            CHECK(std::hypot(routes[i]["at"]["x"].get<double>()
                        - routes[j]["at"]["x"].get<double>(),
                      routes[i]["at"]["z"].get<double>()
                          - routes[j]["at"]["z"].get<double>())
                >= 0.6);
        }
    }

    // With a map floor: every point takes the floor height, and a point the
    // floor rejects is dropped instead of keeping the spot height.
    const av::sim::StudioFloor floor_at = [](double x, double, double) {
        if (x > 0) {
            return std::optional<double>{};
        }
        return std::optional<double>{1.5};
    };
    const auto on_floor = av::sim::to_json(av::sim::compile(drill, 1, floor_at).doc);
    REQUIRE(on_floor.contains("dispatchers"));
    const auto& floor_routes = on_floor["dispatchers"][0]["routes"];
    REQUIRE(floor_routes.size() == 12);
    for (const auto& route : floor_routes) {
        CHECK(route["at"]["x"].get<double>() <= 0.0);
        CHECK(route["at"]["y"] == 1.5);
    }
}

TEST_CASE("Duel strafe settings and legs")
{
    // Port: app/studio/strafe.js strafeSettings @v1.5.0 duel branch.
    auto drill = av::sim::new_drill();
    auto bot = av::sim::new_bot("strafe", point(0, 0, -4));
    bot["unpredictable"] = "duel";
    bot["width"] = 3.0;
    drill["items"].push_back(bot);

    const auto compiled = av::sim::compile(drill);
    REQUIRE(compiled.doc.actors.size() == 1);
    REQUIRE(compiled.doc.actors[0].behaviors.size() >= 1);

    // Find the strafe behavior and verify duel fields are present.
    const av::sim::StrafeBehavior* strafe = nullptr;
    for (const auto& behavior : compiled.doc.actors[0].behaviors) {
        if (const auto* data = behavior.as<av::sim::StrafeBehavior>()) {
            strafe = data;
            break;
        }
    }
    REQUIRE(strafe != nullptr);

    // Duel settings: speed [speed, speed], dwell [.08, .3], travel [round2(width*.5), round2(width)]
    CHECK(strafe->speed.min == strafe->speed.max);
    REQUIRE(strafe->dwell.has_value());
    CHECK(strafe->dwell->min == 0.08);
    CHECK(strafe->dwell->max == 0.3);
    CHECK(strafe->travel.min == 1.5); // round2(3.0 * 0.5)
    CHECK(strafe->travel.max == 3.0);

    // Burst and hold must be present for duel.
    REQUIRE(strafe->burst.has_value());
    REQUIRE(strafe->hold.has_value());
    const auto& burst = *strafe->burst;
    const auto& hold = *strafe->hold;

    // Burst: [.45, 2, 5, round2(min(.35,width*.3)), round2(min(.8,width*.5)), .02, .1]
    REQUIRE(burst.size() == 7);
    CHECK(burst[0] == 0.45); // chance to start burst
    CHECK(burst[1] == 2);    // min taps
    CHECK(burst[2] == 5);    // max taps
    CHECK(burst[3] == 0.35); // round2(min(0.35, width*0.3)) = round2(min(0.35, 0.9))
    CHECK(burst[4] == 0.8);  // round2(min(0.8, width*0.5)) = round2(min(0.8, 1.5))
    CHECK(burst[5] == 0.02); // tap pause min
    CHECK(burst[6] == 0.1);  // tap pause max

    // Hold: [.2, .45, 1.1]
    REQUIRE(hold.size() == 3);
    CHECK(hold[0] == 0.2); // chance to hold
    CHECK(hold[1] == 0.45); // min hold duration
    CHECK(hold[2] == 1.1);  // max hold duration

    // Verify the duel fields serialize correctly through JSON.
    const auto doc_json = av::sim::to_json(compiled.doc);
    REQUIRE(doc_json.contains("actors"));
    const auto& actor = doc_json["actors"][0];
    REQUIRE(actor.contains("behaviors"));
    bool found_strafe = false;
    for (const auto& behavior : actor["behaviors"]) {
        if (behavior["kind"] == "strafe") {
            found_strafe = true;
            CHECK(behavior.contains("burst"));
            CHECK(behavior.contains("hold"));
            REQUIRE(behavior["burst"].is_array());
            REQUIRE(behavior["hold"].is_array());
            CHECK(behavior["burst"].size() == 7);
            CHECK(behavior["hold"].size() == 3);
        }
    }
    CHECK(found_strafe);
}


TEST_CASE("Scene shuffle matches upstream for a fixed drill code")
{
    // Expected values come from openVaim v1.5.0 app/drill-shuffle.js shuffleScene(scene, rnd, "TESTCODE").
    av::sim::SceneDoc doc;
    const char* ids[] = {"g1", "g2", "g3", "g4", "g5"};
    nlohmann::json groups = nlohmann::json::array();
    for (const auto* id : ids) {
        av::sim::SceneActor actor;
        actor.id = id;
        doc.actors.push_back(std::move(actor));
        groups.push_back({{"actors", {id}}});
    }
    doc.extras["aimShuffle"] = {{"groups", groups}, {"agentCount", 3}};
    av::sim::drill_detail::Random rng{1};
    const std::string code = "TESTCODE";
    av::sim::drill_detail::apply_scene_shuffle(doc, rng, &code);
    const char* looks[] = {"killjoy", "jett", "skye", "killjoy", "jett"};
    const char* weapons[] = {"vandal", "phantom", "phantom", "phantom", "phantom"};
    for (std::size_t i = 0; i < 5; ++i) {
        CAPTURE(i);
        REQUIRE(doc.actors[i].body.look.has_value());
        CHECK(*doc.actors[i].body.look == looks[i]);
        REQUIRE(doc.actors[i].body.weapon.has_value());
        CHECK(*doc.actors[i].body.weapon == weapons[i]);
    }
}

TEST_CASE("Creator S11a compiles and round trips Mirror, leaveAfter, HP, Dot and shield refill")
{
    StudioDrill drill = av::sim::new_drill("range");
    drill["start"] = {{"x", 0}, {"y", 0}, {"z", 8}, {"facing", 0}};
    drill["round"]["heal"] = false;
    drill["round"]["shield"] = true;
    drill["round"]["shieldAmt"] = 25;

    auto mirror = av::sim::new_bot("mirror", point(2, 0, -6));
    CHECK(av::sim::item_name(drill, mirror) == "Mirror 0");
    CHECK(mirror.at("mirrorSide") == "same");
    CHECK(mirror.at("mirrorDepth") == "toward");
    CHECK(mirror.at("mirrorDelay") == 0);
    CHECK(mirror.at("mirrorReach") == 1);
    mirror["mirrorSide"] = "flip";
    mirror["mirrorDepth"] = "away";
    mirror["mirrorDelay"] = 0.25;
    mirror["mirrorReach"] = 1.5;
    mirror["hp"] = 1000;
    mirror["leaveAfter"] = 2;

    auto dot = av::sim::new_dot(point(-2, 0, -6));
    CHECK(dot.at("dotHp") == 150);
    dot["dotColor"] = "#00FFAA";
    dot["leaveAfter"] = 45; // clamped to 30 at compile

    auto box = av::sim::new_block("box", point(1, 0, -6));
    box["w"] = 1.0;
    box["d"] = 2.0;
    box["h"] = 2.0;

    drill["items"].push_back(mirror);
    drill["items"].push_back(dot);
    drill["items"].push_back(box);

    av::sim::normalize(drill);
    CHECK(av::sim::item_name(drill, drill["items"][0]) == "Mirror 1");

    const auto compiled = av::sim::compile(drill);
    CHECK_FALSE(compiled.doc.rules.healOnKill.value_or(false));
    CHECK(compiled.doc.rules.shieldOnKill == true);
    CHECK(compiled.doc.rules.shieldAmount == doctest::Approx(25.0));

    REQUIRE(compiled.doc.actors.size() == 2);
    const auto& mirrorActor = compiled.doc.actors[0];
    CHECK(mirrorActor.health == doctest::Approx(1000.0));
    CHECK(mirrorActor.leaveAfter == doctest::Approx(2.0));

    const av::sim::ReplayBehavior* replay = nullptr;
    for (const auto& behavior : mirrorActor.behaviors) {
        if (const auto* r = behavior.as<av::sim::ReplayBehavior>()) {
            replay = r;
        }
    }
    REQUIRE(replay != nullptr);
    CHECK(replay->live.value_or(0) == 1);
    CHECK(replay->tx == doctest::Approx(-0.141));
    CHECK(replay->tz == doctest::Approx(0.99));
    CHECK(replay->side == -1);
    CHECK(replay->depth == 1);
    CHECK(replay->lag == doctest::Approx(0.25));
    CHECK(replay->reach == doctest::Approx(1.5));
    CHECK(replay->maxSpeed == doctest::Approx(14.0));
    CHECK(replay->solids.size() == 6);
    CHECK(replay->bounds.size() == 4);
    REQUIRE(replay->gridKey.has_value());
    CHECK(replay->gridKey->starts_with("range:"));

    const auto& dotActor = compiled.doc.actors[1];
    CHECK(dotActor.dotBody.value_or(false));
    CHECK(dotActor.color == "#00ffaa");
    CHECK(dotActor.health == doctest::Approx(150.0));
    CHECK(dotActor.leaveAfter == doctest::Approx(30.0));

    // SceneDoc JSON round trip preserves every new S11a field.
    const auto docJson = av::sim::to_json(compiled.doc);
    const auto reparsed = av::sim::parse_scene_doc(docJson, "s11a-roundtrip");
    CHECK(reparsed.rules.shieldOnKill == true);
    CHECK(reparsed.rules.shieldAmount == doctest::Approx(25.0));
    REQUIRE(reparsed.actors.size() == 2);
    CHECK(reparsed.actors[0].leaveAfter == doctest::Approx(2.0));
    CHECK(reparsed.actors[1].dotBody == true);
    const av::sim::ReplayBehavior* parsedReplay = nullptr;
    for (const auto& behavior : reparsed.actors[0].behaviors) {
        if (const auto* r = behavior.as<av::sim::ReplayBehavior>()) {
            parsedReplay = r;
        }
    }
    REQUIRE(parsedReplay != nullptr);
    CHECK(parsedReplay->live == 1);
    CHECK(parsedReplay->side == -1);
    CHECK(parsedReplay->depth == 1);
    CHECK(parsedReplay->lag == doctest::Approx(0.25));
    CHECK(parsedReplay->reach == doctest::Approx(1.5));
    CHECK(parsedReplay->maxSpeed == doctest::Approx(14.0));
    CHECK(parsedReplay->solids == replay->solids);
    CHECK(parsedReplay->bounds == replay->bounds);
    CHECK(parsedReplay->gridKey == replay->gridKey);

    // Creator import round trip recovers Mirror and shield settings.
    const auto reimported = av::sim::import_drill(
        av::sim::parse_drill(av::sim::export_scenario(drill), "s11a-roundtrip.json"));
    CHECK(reimported.at("round").at("shield") == true);
    CHECK(reimported.at("round").at("shieldAmt") == doctest::Approx(25.0));
    std::vector<nlohmann::json> bots;
    for (const auto& item : reimported.at("items")) {
        if (item.value("kind", "") == "bot") {
            bots.push_back(item);
        }
    }
    REQUIRE(bots.size() == 2);
    const auto& importedMirror = bots.at(0);
    CHECK(importedMirror.at("move") == "mirror");
    CHECK(importedMirror.at("mirrorSide") == "flip");
    CHECK(importedMirror.at("mirrorDepth") == "away");
    CHECK(importedMirror.at("mirrorDelay") == doctest::Approx(0.25));
    CHECK(importedMirror.at("mirrorReach") == doctest::Approx(1.5));
    CHECK(importedMirror.at("hp") == 1000);
    CHECK(importedMirror.at("leaveAfter") == doctest::Approx(2.0));
    CHECK(bots.at(1).at("dotHp") == 150);
    CHECK(bots.at(1).at("dotColor") == "#00ffaa");

    // Existing dot without dotHp compiles to 1 HP; legacy heal without shield enables shieldOnKill.
    StudioDrill legacy = av::sim::new_drill("range");
    legacy["round"]["heal"] = true;
    auto oldDot = av::sim::new_dot(point(0, 0, -4));
    oldDot.erase("dotHp");
    legacy["items"].push_back(oldDot);
    const auto legacyCompiled = av::sim::compile(legacy);
    CHECK(legacyCompiled.doc.rules.shieldOnKill == true);
    CHECK(legacyCompiled.doc.actors[0].health == doctest::Approx(1.0));
    CHECK(legacyCompiled.doc.actors[0].dotBody.value_or(false));

    // Explicit shield = false with heal = true keeps shieldOnKill = false.
    legacy["round"]["shield"] = false;
    const auto noShieldCompiled = av::sim::compile(legacy);
    CHECK(noShieldCompiled.doc.rules.healOnKill == true);
    CHECK(noShieldCompiled.doc.rules.shieldOnKill == false);
}

TEST_CASE("Boxyard drill loads with 19 solid crates and 5 starts")
{
    const auto scenario =
        std::filesystem::path(AV_UPSTREAM_DIR) / "scenarios" / "aim-rush-boxyard.json";
    if (!std::filesystem::exists(scenario)) {
        MESSAGE("skipping: upstream scenario missing");
        return;
    }
    const auto drill = av::sim::load_drill(scenario);
    CHECK_FALSE(drill.item.mapId.has_value());
    CHECK_FALSE(drill.doc.environment.map.has_value());
    CHECK(drill.doc.environment.studioArenaSize == doctest::Approx(40.0));
    CHECK(drill.doc.playerSpawns.size() == 4);
    REQUIRE(drill.doc.blocks.size() == 24);

    int crates = 0;
    for (const auto& block : drill.doc.blocks) {
        CHECK(block.collidable);
        CHECK(block.stops_bullets());
        if (block.id.starts_with("block-")) {
            ++crates;
            CHECK(block.surfaceStyle == "crates");
        }
    }
    CHECK(crates == 19);
    CHECK(drill.doc.blocks.front().surfaceStyle == "crates-floor");
    CHECK(drill.doc.blocks.at(1).surfaceStyle == "crates-wall");

    const auto movement_tris = av::sim::drill_blocks(drill.doc, false);
    const auto bullet_tris = av::sim::drill_blocks(drill.doc, true);
    CHECK(movement_tris.size() == 24 * 12);
    CHECK(bullet_tris.size() == 24 * 12);
}

TEST_CASE("Boxyard Creator drill compiles and round trips arena fields")
{
    auto boxyard = av::sim::boxyard_drill();
    CHECK(boxyard.at("place") == "range");
    CHECK(boxyard.at("arena").at("x0") == -18);
    CHECK(boxyard.at("arena").at("x1") == 18);
    CHECK(boxyard.at("arena").at("z0") == -20);
    CHECK(boxyard.at("arena").at("z1") == 20);
    CHECK(boxyard.at("arenaWallHeight") == 4);
    CHECK(boxyard.at("arenaTheme") == "light");
    CHECK(boxyard.at("floorSurface") == "crates");
    CHECK(boxyard.at("wallSurface") == "crates");
    CHECK(boxyard.at("floorTileScale") == doctest::Approx(2.4));
    CHECK(boxyard.at("items").size() == 19);
    CHECK(boxyard.at("start").at("spots").size() == 4);

    const auto compiled_empty = av::sim::compile(boxyard);
    REQUIRE(compiled_empty.doc.blocks.size() == 24);
    CHECK(compiled_empty.doc.blocks.at(0).surfaceStyle == "crates-floor");
    CHECK(compiled_empty.doc.blocks.at(1).surfaceStyle == "crates-wall");
    CHECK(compiled_empty.doc.blocks.at(5).surfaceStyle == "crates");
    CHECK(compiled_empty.doc.blocks.at(5).color == "#b96508");

    boxyard["items"].push_back(av::sim::new_bot("still", {0.0, 0.0, 0.0}));
    const auto exported = av::sim::export_scenario(boxyard);
    const auto parsed = av::sim::parse_drill(exported, "creator-boxyard.json");
    REQUIRE(parsed.doc.blocks.size() == 24);
    CHECK(parsed.doc.environment.studioArenaSize == doctest::Approx(40.0));
    CHECK(parsed.doc.playerSpawns.size() == 4);
    CHECK(parsed.doc.blocks.at(0).surfaceStyle == "crates-floor");
    CHECK(parsed.doc.blocks.at(1).surfaceStyle == "crates-wall");
    CHECK(parsed.doc.blocks.at(5).surfaceStyle == "crates");
    CHECK(parsed.doc.blocks.at(5).color == "#b96508");

    const auto imported = av::sim::import_drill(parsed);
    CHECK(imported.at("arena").at("x0") == -18);
    CHECK(imported.at("arena").at("x1") == 18);
    CHECK(imported.at("arena").at("z0") == -20);
    CHECK(imported.at("arena").at("z1") == 20);
    CHECK(imported.at("arenaWallHeight") == 4);
    CHECK(imported.at("arenaTheme") == "light");
    CHECK(imported.at("floorSurface") == "crates");
    CHECK(imported.at("wallSurface") == "crates");
    CHECK(imported.at("floorTileScale") == doctest::Approx(2.4));
    CHECK(imported.at("items").size() == 20);

    const auto recompiled = av::sim::compile(imported);
    CHECK(av::sim::to_json(recompiled.doc).at("blocks") ==
          av::sim::to_json(parsed.doc).at("blocks"));
}

TEST_CASE("Creator Hunter v1 and v2 round trip, toHunter2 and walk grid")
{
    auto freshHunter = av::sim::new_bot("hunter", point(5, 0, -10));
    CHECK(freshHunter.at("shoots") == "gold");
    CHECK(freshHunter.at("hunterV") == 2);
    CHECK(av::sim::is_hunter2(freshHunter));

    StudioDrill drill = av::sim::new_drill("range");
    drill["start"] = {{"x", 0.0}, {"y", 0.0}, {"z", 8.0}, {"facing", 0.0}};

    // Hunter v1 (wide peek once with jigglePeek, crouch pose, custom stopAt and line)
    auto v1Peek = av::sim::new_bot("hunter", point(6, 0, -12));
    v1Peek["hunterV"] = 1;
    v1Peek["hunterFight"] = "peek";
    v1Peek["hunterJiggle2"] = "jiggle";
    v1Peek["hunterPose"] = "crouch";
    v1Peek["hunterLine"] = {{"a", {{"x", -4.0}, {"z", 2.0}}}, {"b", {{"x", 4.0}, {"z", 2.0}}}};
    v1Peek["hunterStop"] = {{"x", 2.5}, {"z", -3.5}};
    CHECK_FALSE(av::sim::is_hunter2(v1Peek));

    // Hunter v1 (swing + A-D, custom holdRange and jiggle)
    auto v1Ad = av::sim::new_bot("hunter", point(-6, 0, -12));
    v1Ad["hunterV"] = 1;
    v1Ad["hunterFight"] = true;
    v1Ad["hunterHold"] = 14;
    v1Ad["hunterJiggle"] = 1.25;
    v1Ad["hunterPose"] = "jump";

    // Hunter v1 (run in)
    auto v1Rush = av::sim::new_bot("hunter", point(0, 0, -16));
    v1Rush["hunterV"] = 1;
    v1Rush["hunterFight"] = "rush";

    // Hunter v2 with custom dots, vias, moves, after, fights, chaos
    auto v2 = av::sim::new_bot("hunter", point(4, 0, -14));
    v2["hunterDots"] = {{{"x", 1.5}, {"z", -2.0}}, {{"x", -1.5}, {"z", -3.0}}};
    v2["hunterVias"] = {{{"x", 3.0}, {"z", -8.0}}};
    v2["hunterMoves"] = {"wide", "jump"};
    v2["hunterAfter"] = {"repeek", "push"};
    v2["hunterFights"] = {"ad", "crouch"};
    v2["hunterChaos"] = 35;

    drill["items"].push_back(v1Peek);
    drill["items"].push_back(v1Ad);
    drill["items"].push_back(v1Rush);
    drill["items"].push_back(v2);

    const auto exported = av::sim::export_scenario(drill);
    const auto reparsed = av::sim::parse_drill(exported, "s11b-hunter-roundtrip.json");
    const auto docJson = av::sim::to_json(reparsed.doc);
    const auto reparsed2 = av::sim::parse_scene_doc(docJson, "s11b-hunter-reparse");
    REQUIRE(reparsed2.actors.size() == 4);

    auto getReplay = [](const av::sim::SceneActor& actor) {
        const av::sim::ReplayBehavior* out = nullptr;
        for (const auto& b : actor.behaviors) {
            if (const auto* r = b.as<av::sim::ReplayBehavior>()) {
                out = r;
            }
        }
        return out;
    };

    const auto* rPeek = getReplay(reparsed2.actors[0]);
    REQUIRE(rPeek != nullptr);
    CHECK(rPeek->live == 2);
    CHECK_FALSE(rPeek->hv.has_value());
    CHECK(rPeek->fight == 2);
    CHECK(rPeek->jigglePeek == "jiggle");
    CHECK(rPeek->pose == "crouch");
    REQUIRE(rPeek->stopAt.has_value());
    CHECK(rPeek->stopAt->x == doctest::Approx(2.5));
    CHECK(rPeek->stopAt->z == doctest::Approx(-3.5));
    REQUIRE(rPeek->peekA.has_value());
    REQUIRE(rPeek->peekB.has_value());

    const auto* rRush = getReplay(reparsed2.actors[2]);
    REQUIRE(rRush != nullptr);
    CHECK(rRush->fight == 3);
    CHECK(rRush->leakRange == doctest::Approx(1.3));
    CHECK(rRush->closeRange == doctest::Approx(0.9));

    const auto* rV2 = getReplay(reparsed2.actors[3]);
    REQUIRE(rV2 != nullptr);
    CHECK(rV2->live == 2);
    CHECK(rV2->hv == 2);
    CHECK(rV2->dots.size() == 2);
    CHECK(rV2->vias.size() == 1);
    CHECK(rV2->moves == std::vector<std::string>{"wide", "jump"});
    CHECK(rV2->after == std::vector<std::string>{"repeek", "push"});
    CHECK(rV2->fights == std::vector<std::string>{"ad", "crouch"});
    CHECK(rV2->chaos == doctest::Approx(0.35));

    // Creator import recovers both v1 and v2 Hunters faithfully.
    const auto imported = av::sim::import_drill(reparsed);
    REQUIRE(imported.at("items").size() == 4);
    const auto& impPeek = imported["items"][0];
    CHECK(impPeek.at("move") == "hunter");
    CHECK(impPeek.at("hunterV") == 1);
    CHECK(impPeek.at("hunterFight") == "peek");
    CHECK(impPeek.at("hunterJiggle2") == "jiggle");
    CHECK(impPeek.at("hunterPose") == "crouch");
    CHECK(impPeek.at("hunterStop").at("x") == doctest::Approx(2.5));
    CHECK(impPeek.at("hunterLine").is_object());

    const auto& impAd = imported["items"][1];
    CHECK(impAd.at("hunterV") == 1);
    CHECK(impAd.at("hunterFight") == true);
    CHECK(impAd.at("hunterHold") == doctest::Approx(14.0));
    CHECK(impAd.at("hunterJiggle") == doctest::Approx(1.25));
    CHECK(impAd.at("hunterPose") == "jump");

    const auto& impRush = imported["items"][2];
    CHECK(impRush.at("hunterFight") == "rush");

    const auto& impV2 = imported["items"][3];
    CHECK(impV2.at("move") == "hunter");
    CHECK(impV2.at("hunterV") == 2);
    CHECK(impV2.at("hunterDots").size() == 2);
    CHECK(impV2.at("hunterVias").size() == 1);
    CHECK(impV2.at("hunterMoves") == nlohmann::json::array({"wide", "jump"}));
    CHECK(impV2.at("hunterAfter") == nlohmann::json::array({"repeek", "push"}));
    CHECK(impV2.at("hunterFights") == nlohmann::json::array({"ad", "crouch"}));
    CHECK(impV2.at("hunterChaos") == 35);

    // to_hunter2 preserves v1 stop spot and fight style.
    StudioDrill switched = v1Peek;
    av::sim::to_hunter2(switched);
    CHECK(av::sim::is_hunter2(switched));
    CHECK(switched.at("hunterDots").size() == 1);
    CHECK(switched.at("hunterDots")[0].at("x") == doctest::Approx(2.5));
    CHECK(switched.at("hunterMoves") == nlohmann::json::array({"jiggle"}));
    CHECK(switched.at("hunterAfter") == nlohmann::json::array({"hold"}));
    CHECK(switched.at("hunterFights") == nlohmann::json::array({"crouch"}));

    // Walk grid compile + packWalk + unpackWalk + walkFloor on a two-level sloped map.
    StudioDrill mapDrill = av::sim::new_drill("canyon");
    mapDrill["start"] = {{"x", 0.0}, {"y", 0.0}, {"z", 4.0}, {"facing", 0.0}};
    auto mapHunter = av::sim::new_bot("hunter", point(0, 0, -4));
    mapDrill["items"].push_back(mapHunter);
    av::sim::StudioLevels levels;
    levels.at = [](double x, double z) -> std::vector<double> {
        // Sloped ramp from z = 4 (y = 0) down to z = -4 (y = -0.8), blocked outside |x| > 5 or |z| > 8.
        if (std::abs(x) > 5.0 || std::abs(z) > 8.0) {
            return {};
        }
        // Gap simulating a waist/chest wall segment around (0, 0).
        if (std::abs(x) < 1.0 && std::abs(z) < 0.6) {
            return {};
        }
        return {std::round((z - 4.0) * 0.1 * 100.0) / 100.0};
    };
    const auto grid = av::sim::hunter_map_grid(mapDrill, mapHunter, levels);
    REQUIRE(grid.has_value());
    CHECK(grid->cells > 20);
    const auto packed = av::sim::pack_walk(*grid);
    const auto unpacked = av::sim::unpack_walk(packed);
    CHECK(unpacked.w == grid->w);
    CHECK(unpacked.h == grid->h);
    const auto floorStart = av::sim::walk_floor(unpacked, 0.0, 3.0);
    REQUIRE(floorStart.has_value());
    CHECK(*floorStart == doctest::Approx(-0.1).epsilon(0.05));
    CHECK_FALSE(av::sim::walk_floor(unpacked, 0.0, 0.0).has_value());

    const auto compiledWalk = av::sim::compile(mapDrill, 1, {}, levels);
    const auto* rMap = getReplay(compiledWalk.doc.actors[0]);
    REQUIRE(rMap != nullptr);
    REQUIRE(rMap->walk.has_value());
    REQUIRE(rMap->gridKey.has_value());
    CHECK(rMap->gridKey->find(":w") != std::string::npos);

    // Creator Play uses the exported scenario, not the direct compile result.
    const auto exportedMap = av::sim::export_scenario(mapDrill, 1, {}, levels);
    const auto parsedMap = av::sim::parse_scene_doc(exportedMap["scene"]["doc"], "hunter-map-export");
    const auto* exportedReplay = getReplay(parsedMap.actors[0]);
    REQUIRE(exportedReplay != nullptr);
    REQUIRE(exportedReplay->walk.has_value());
    REQUIRE(exportedReplay->gridKey.has_value());
    CHECK(exportedReplay->gridKey->find(":w") != std::string::npos);
}

TEST_CASE("Creator patrol bot with random spots produces usable point routes")
{
    StudioDrill drill = av::sim::new_drill();
    auto rusher = av::sim::new_bot("patrol", point(-3, 0, -2));
    rusher["spots"] = nlohmann::json::array({
        nlohmann::json{{"x", 0}, {"y", 0}, {"z", -4},
            {"route", nlohmann::json::array({
                nlohmann::json{{"x", 0}, {"y", 0}, {"z", -4}, {"wait", 0}},
                nlohmann::json{{"x", 0}, {"y", 0}, {"z", 1}, {"wait", 1}}})}},
        nlohmann::json{{"x", 4}, {"y", 0}, {"z", -3},
            {"route", nlohmann::json::array({
                nlohmann::json{{"x", 4}, {"y", 0}, {"z", -3}, {"wait", 0}},
                nlohmann::json{{"x", 2}, {"y", 0}, {"z", 2}, {"wait", 0.5}}})}},
    });
    drill["items"].push_back(rusher);

    const auto compiled = av::sim::compile(drill);
    REQUIRE(compiled.doc.extras.contains("dispatchers"));
    REQUIRE(compiled.doc.extras["dispatchers"].size() == 1);
    const auto& routes = compiled.doc.extras["dispatchers"][0]["routes"];
    REQUIRE(routes.size() == 3);

    for (const auto& route : routes) {
        CHECK(route.value("point", false));
        REQUIRE(route.contains("at"));
        const auto tid = route.at("templateId").get<std::string>();
        const auto actorIt = std::ranges::find(compiled.doc.actors, tid, &av::sim::SceneActor::id);
        REQUIRE(actorIt != compiled.doc.actors.end());
        const av::sim::PathBehavior* path = nullptr;
        for (const auto& entry : actorIt->behaviors) {
            if (const auto* p = entry.as<av::sim::PathBehavior>()) {
                path = p;
                break;
            }
        }
        REQUIRE(path != nullptr);
        REQUIRE_FALSE(path->waypoints.empty());
        CHECK(route["at"].at("x").get<double>() == doctest::Approx(path->waypoints[0].x));
        CHECK(route["at"].at("y").get<double>() == doctest::Approx(path->waypoints[0].y));
        CHECK(route["at"].at("z").get<double>() == doctest::Approx(path->waypoints[0].z));
    }

    const auto dispatchers = av::sim::drill_detail::make_dispatchers(
        compiled.doc, av::sim::drill_detail::Random{1});
    REQUIRE(dispatchers.size() == 1);
    REQUIRE(dispatchers[0].routes.size() == 3);
    for (std::size_t i = 0; i < dispatchers[0].routes.size(); ++i) {
        CHECK(dispatchers[0].routes[i].point);
        CHECK(dispatchers[0].routes[i].position.x == doctest::Approx(routes[i]["at"].at("x").get<double>()));
        CHECK(dispatchers[0].routes[i].position.y == doctest::Approx(routes[i]["at"].at("y").get<double>()));
        CHECK(dispatchers[0].routes[i].position.z == doctest::Approx(routes[i]["at"].at("z").get<double>()));
    }
}

TEST_CASE("Creator compiles and round trips CrosshairTrigger in hold and spawn modes")
{
    StudioDrill drill = av::sim::new_drill("range");
    drill["start"] = {{"x", 0}, {"y", 0}, {"z", 8}, {"facing", 0}};

    auto holder = av::sim::new_bot("still", point(0, 0, -6));
    auto holdPeeker = av::sim::new_bot("patrol", point(3, 0, -6));
    holdPeeker["crosshairTrigger"] = nlohmann::json{
        {"target", holder["id"]},
        {"mode", "hold"},
        {"zone", "head"},
        {"coneDeg", 1.5},
        {"requireSight", true},
        {"dwell", 0.1},
        {"delay", 0.05},
        {"resetOnLeave", false},
        {"repeatable", true},
        {"holdShooter", true}};

    auto spawnPeeker = av::sim::new_bot("still", point(-3, 0, -6));
    spawnPeeker["crosshairTrigger"] = nlohmann::json{
        {"target", holder["id"]},
        {"mode", "spawn"},
        {"zone", "body"},
        {"coneDeg", 0.0},
        {"requireSight", false},
        {"dwell", 0.0},
        {"delay", 0.2},
        {"resetOnLeave", true},
        {"repeatable", false},
        {"holdShooter", false}};

    drill["items"].push_back(holder);
    drill["items"].push_back(holdPeeker);
    drill["items"].push_back(spawnPeeker);
    av::sim::normalize(drill);

    const auto compiled = av::sim::compile(drill);
    REQUIRE(compiled.doc.actors.size() == 3);
    REQUIRE(compiled.doc.spawners.size() == 3);

    REQUIRE(compiled.doc.actors[1].crosshairTrigger.has_value());
    CHECK(compiled.doc.actors[1].crosshairTrigger->zone == av::sim::CrosshairZone::head);
    CHECK(compiled.doc.actors[1].crosshairTrigger->coneDeg == doctest::Approx(1.5));
    CHECK(compiled.doc.actors[1].crosshairTrigger->dwell.min == doctest::Approx(0.1));
    CHECK(compiled.doc.actors[1].crosshairTrigger->delay.min == doctest::Approx(0.05));
    CHECK_FALSE(compiled.doc.actors[1].crosshairTrigger->resetOnLeave);
    CHECK(compiled.doc.actors[1].crosshairTrigger->holdShooter);
    CHECK_FALSE(compiled.doc.spawners[1].crosshairTrigger.has_value());

    REQUIRE(compiled.doc.spawners[2].crosshairTrigger.has_value());
    CHECK(compiled.doc.spawners[2].crosshairTrigger->zone == av::sim::CrosshairZone::body);
    CHECK_FALSE(compiled.doc.spawners[2].crosshairTrigger->requireSight);
    CHECK(compiled.doc.spawners[2].crosshairTrigger->delay.min == doctest::Approx(0.2));
    CHECK_FALSE(compiled.doc.spawners[2].crosshairTrigger->repeatable);
    CHECK_FALSE(compiled.doc.actors[2].crosshairTrigger.has_value());

    const auto scenario = av::sim::export_scenario(drill);
    const auto parsed = av::sim::parse_drill(scenario, "crosshair-sensor-roundtrip.json");
    const auto exported = av::sim::import_drill(parsed);
    REQUIRE(exported["items"].size() == 3);
    REQUIRE(exported["items"][1].contains("crosshairTrigger"));
    CHECK(exported["items"][1]["crosshairTrigger"]["target"] == exported["items"][0]["id"]);
    CHECK(exported["items"][1]["crosshairTrigger"]["mode"] == "hold");
    CHECK(exported["items"][1]["crosshairTrigger"]["zone"] == "head");
    CHECK(exported["items"][1]["crosshairTrigger"]["holdShooter"] == true);

    REQUIRE(exported["items"][2].contains("crosshairTrigger"));
    CHECK(exported["items"][2]["crosshairTrigger"]["target"] == exported["items"][0]["id"]);
    CHECK(exported["items"][2]["crosshairTrigger"]["mode"] == "spawn");
    CHECK(exported["items"][2]["crosshairTrigger"]["zone"] == "body");
    CHECK(exported["items"][2]["crosshairTrigger"]["repeatable"] == false);
}

TEST_CASE("Target zone HP works like a dot's (zone-hp-v1)")
{
    for (const double hp : {0.0, 1.0, 300.0, 5000.0}) {
        CAPTURE(hp);
        auto drill = av::sim::new_drill();
        auto zone = av::sim::new_targets({0, 0, 10});
        if (hp > 0) {
            zone["dotHp"] = hp;
        }
        drill["items"] = nlohmann::json::array({zone});
        const auto compiled = av::sim::compile(drill);
        REQUIRE(compiled.doc.actors.size() == 1);
        const auto& actor = compiled.doc.actors.front();
        if (hp > 1) {
            CHECK(actor.health == std::min(hp, 1000.0));
            CHECK(actor.dotBody.value_or(false));
        } else {
            CHECK(!actor.health);
            CHECK(!actor.dotBody);
        }
    }
}

TEST_CASE("Studio tracking No gun switch and Damage compile like drill.js (track-nogun-v1)")
{
    const auto rules = [](bool noGun, double damage) {
        auto drill = av::sim::new_drill();
        drill["round"]["goal"] = "track";
        drill["round"]["noGun"] = noGun;
        drill["round"]["trackDamage"] = damage;
        drill["items"] = nlohmann::json::array({av::sim::new_bot("strafe", {0, 0, 10})});
        return av::sim::to_json(av::sim::compile(drill).doc)["rules"];
    };
    const auto off = rules(false, 300);
    CHECK(!off.contains("trackNoFire"));
    CHECK(!off.contains("trackDamage"));
    CHECK(off.value("targetsInvincible", false));
    const auto pure = rules(true, 0);
    CHECK(pure.value("trackNoFire", false));
    CHECK(pure.value("targetsInvincible", false));
    const auto dmg = rules(true, 5000);
    CHECK(dmg.value("trackDamage", 0) == 1000);
    CHECK(!dmg.contains("targetsInvincible"));
}

TEST_CASE("Studio gun and agent locks compile like drill.js (drill-locks-v1)")
{
    const auto rules = [](const nlohmann::json& round) {
        auto drill = av::sim::new_drill();
        for (const auto& [k, v] : round.items()) drill["round"][k] = v;
        drill["items"] = nlohmann::json::array({av::sim::new_bot("still", {0, 0, 10})});
        return av::sim::to_json(av::sim::compile(drill).doc)["rules"];
    };
    const auto none = rules(nlohmann::json::object());
    CHECK(!none.contains("buyMenu"));
    CHECK(!none.contains("lockAgent"));
    const auto locked = rules({{"lockGun", true}, {"lockAgent", "reyna"}});
    CHECK(locked.value("buyMenu", true) == false);
    CHECK(locked.value("lockAgent", "") == "reyna");
    const auto no_agent = rules({{"lockAgent", "none"}});
    CHECK(no_agent.value("lockAgent", "") == "none");
    CHECK(no_agent.value("abilities", true) == false);
    CHECK(!rules({{"lockAgent", "sova"}}).contains("lockAgent")); // not an agent the game has
}

TEST_CASE("Studio random zone keeps multiple peek arrivals on every turn")
{
    for (const auto* order : {"random", "inOrder", "together"}) {
        CAPTURE(order);
        auto drill = av::sim::new_drill();
        drill["round"]["order"] = order;
        auto bot = av::sim::new_bot("peek", point(0, 0, -8));
        bot["peekAd"] = true;
        bot["zone"] = {{"on", true}, {"w", 8}, {"d", 4}};
        drill["items"].push_back(bot);
        const auto doc = av::sim::to_json(av::sim::compile(drill).doc);
        REQUIRE(doc["actors"].size() == 12);
        std::set<std::pair<double, double>> arrivals;
        for (const auto& actor : doc["actors"]) {
            const auto& points = actor["behaviors"][0]["waypoints"];
            CHECK(points[0]["x"] == bot["route"][0]["x"]);
            CHECK(points[0]["z"] == bot["route"][0]["z"]);
            arrivals.emplace(points[1]["x"].get<double>(), points[1]["z"].get<double>());
        }
        CHECK(arrivals.size() == 12);
        const auto& dispatcher = doc["dispatchers"][0];
        CHECK(dispatcher["maxAlive"] == 1);
        REQUIRE(dispatcher["routes"].size() == 12);
        if (std::string_view(order) != "together") {
            for (const auto& route : dispatcher["routes"]) {
                CHECK(route["group"] == "actor-1:0");
            }
        }
        drill["round"]["goal"] = "clear";
        drill["round"]["order"] = "random";
        const auto clear_doc = av::sim::to_json(av::sim::compile(drill).doc);
        CHECK(clear_doc["dispatchers"][0]["total"] == 1);
        CHECK(clear_doc["dispatchers"][0]["routes"].size() == 1);
    }
}

TEST_CASE("Studio Custom A-D compiles timed turns (ad-custom-v1)")
{
    auto drill = av::sim::new_drill();
    auto bot = av::sim::new_bot("strafe", point(0, 0, -4));
    bot["unpredictable"] = "custom";
    bot["width"] = 3.0;
    bot["adTurn"] = nlohmann::json::array({0.25, 0.75});
    bot["adPause"] = nlohmann::json::array({0.05, 0.2});
    bot["adBurst"] = 40;
    bot["adBurstTaps"] = 5;
    bot["adHold"] = 20;
    bot["adHoldMin"] = 0.5;
    bot["adHoldMax"] = 1.2;
    drill["items"].push_back(bot);
    const auto compiled = av::sim::compile(drill);
    REQUIRE(compiled.doc.actors.size() == 1);
    const av::sim::StrafeBehavior* strafe = nullptr;
    for (const auto& behavior : compiled.doc.actors[0].behaviors) {
        if (const auto* data = behavior.as<av::sim::StrafeBehavior>()) {
            strafe = data;
        }
    }
    REQUIRE(strafe != nullptr);
    REQUIRE(strafe->turn.has_value());
    CHECK(strafe->turn->min == 0.25);
    CHECK(strafe->turn->max == 0.75);
    REQUIRE(strafe->dwell.has_value());
    CHECK(strafe->dwell->min == 0.05);
    CHECK(strafe->dwell->max == 0.2);
    CHECK(strafe->travel.min == 3.0);
    CHECK(strafe->travel.max == 3.0);
    REQUIRE(strafe->burst.has_value());
    CHECK((*strafe->burst)[0] == 0.4);
    CHECK((*strafe->burst)[1] == 2.0);
    CHECK((*strafe->burst)[2] == 5.0);
    REQUIRE(strafe->hold.has_value());
    CHECK((*strafe->hold)[0] == 0.2);
    CHECK((*strafe->hold)[1] == 0.5);
    CHECK((*strafe->hold)[2] == 1.2);
    // The fields survive the JSON round trip and parse back.
    const auto doc_json = av::sim::to_json(compiled.doc);
    const auto& behavior = doc_json["actors"][0]["behaviors"][0];
    CHECK(behavior["kind"] == "strafe");
    CHECK(behavior["turn"] == nlohmann::json::array({0.25, 0.75}));
    const auto parsed = av::sim::parse_scene_doc(doc_json, "ad-custom");
    REQUIRE(parsed.actors[0].behaviors.size() >= 1);
    const auto* reparsed = parsed.actors[0].behaviors[0].as<av::sim::StrafeBehavior>();
    REQUIRE(reparsed != nullptr);
    REQUIRE(reparsed->turn.has_value());
    CHECK(reparsed->turn->max == 0.75);
    // Defaults when the bot has no Custom fields at all.
    auto plain = av::sim::new_drill();
    auto plain_bot = av::sim::new_bot("strafe", point(0, 0, -4));
    plain_bot["unpredictable"] = "custom";
    plain["items"].push_back(plain_bot);
    const auto plain_compiled = av::sim::compile(plain);
    const auto* plain_strafe = plain_compiled.doc.actors[0].behaviors[0].as<av::sim::StrafeBehavior>();
    REQUIRE(plain_strafe != nullptr);
    REQUIRE(plain_strafe->turn.has_value());
    CHECK(plain_strafe->turn->min == 0.2);
    CHECK(plain_strafe->turn->max == 0.45);
    CHECK(!plain_strafe->burst.has_value());
    CHECK(!plain_strafe->hold.has_value());
}

TEST_CASE("Studio Custom A-D works for Peeker and Hunter too (ad-custom-v1)")
{
    // Peeker: Custom steps are rolled from adTurn / adPause instead of the fixed jiggle.
    auto peek_drill = av::sim::new_drill();
    auto peeker = av::sim::new_bot("peek", point(0, 0, -3));
    peeker["peekAd"] = true;
    peeker["wait"] = 2.0;
    peeker["adTurn"] = nlohmann::json::array({0.3, 0.6});
    peeker["adPause"] = nlohmann::json::array({0.1, 0.2});
    peek_drill["items"].push_back(peeker);
    const auto peek_doc = av::sim::to_json(av::sim::compile(peek_drill).doc);
    const auto& path = peek_doc["actors"][0]["behaviors"][0];
    REQUIRE(path["kind"] == "path");
    REQUIRE(path["waypoints"].size() > 3);
    CHECK(path["peekCombat"]["at"] == 1);
    CHECK(path.contains("facePlayerStrafe"));
    // A Custom peeker's first step is timed (speed x 0.3..0.6 s), not the 0.7 m jiggle.
    const double first = std::abs(path["waypoints"][2]["x"].get<double>()
        - path["waypoints"][1]["x"].get<double>());
    CHECK(first >= 0.4);
    CHECK(first <= 4.0);
    // Hunter: adTurn / adPause land on the replay behavior.
    auto hunter_drill = av::sim::new_drill();
    auto hunter = av::sim::new_bot("hunter", point(0, 0, -4));
    hunter["hunterAdCustom"] = true;
    hunter["adTurn"] = nlohmann::json::array({0.3, 0.6});
    hunter["adPause"] = nlohmann::json::array({0.1, 0.2});
    hunter_drill["items"].push_back(hunter);
    const auto hunter_doc = av::sim::to_json(av::sim::compile(hunter_drill).doc);
    const auto& replay = hunter_doc["actors"][0]["behaviors"][0];
    REQUIRE(replay["kind"] == "replay");
    CHECK(replay["adTurn"] == nlohmann::json::array({0.3, 0.6}));
    CHECK(replay["adPause"] == nlohmann::json::array({0.1, 0.2}));
    const auto hunter_parsed = av::sim::parse_scene_doc(hunter_doc, "ad-custom-hunter");
    const auto* hunter_replay = hunter_parsed.actors[0].behaviors[0].as<av::sim::ReplayBehavior>();
    REQUIRE(hunter_replay != nullptr);
    REQUIRE(hunter_replay->adTurn.has_value());
    CHECK(hunter_replay->adTurn->max == 0.6);
}

TEST_CASE("Studio A-D lane follows the live player without teleporting")
{
    using namespace av::sim::drill_detail;
    FacingStrafeState state;
    const std::array<ScenePoint, 2> route{{{0, 0, -8}, {-2, 0, -8}}};
    auto first = facing_waypoints(state, 1, 1, {0, 0, -8}, {0, 0, 0}, route, {0, 1, -1, 0});
    CHECK(first[1].x == -2);
    const auto turned = facing_waypoints(state, 1, 1, {-1, 0, -8}, {9, 0, -8}, route, {0, 1, -1, 0});
    CHECK(turned[1].x == -1);
    CHECK(turned[1].z == -7);
    CHECK(state.at == 1);
    const auto reset = facing_waypoints(state, 0, 1, {-1, 0, -8}, {9, 0, -8}, route, {0, 1, -1, 0});
    CHECK_FALSE(state.active);
    CHECK(reset[0].x == 0);
}
