#include <doctest/doctest.h>

#include "av/core/json.hpp"
#include "av/sim/scene_doc.hpp"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// Fixtures are synthetic and carry no Riot content. The upstream corpus test
// reads the read-only clone when it is present.

namespace {

namespace fs = std::filesystem;
using nlohmann::json;

const fs::path scratch = fs::path(AV_TEST_SCRATCH) / "sim_scene_doc";

const char* kFixture = R"json({
 "item": {
  "name": "Fixture drill",
  "description": "Synthetic fixture, no map geometry.",
  "type": "aim",
  "mapId": null,
  "shareCode": "0123456789abcdef",
  "sceneKey": "set-0123456789abcdef",
  "sort": 0,
  "featured": false,
  "status": 1,
  "playCount": 0,
  "parSeconds": null,
  "docBytes": 4096,
  "createTime": "2026-12-02 00:00:00",
  "updateTime": "2026-12-02 00:00:00"
 },
 "scene": {
  "authorNickname": "Fixture",
  "authorUid": "fixture-uid",
  "blockCount": 1,
  "description": "Synthetic fixture, no map geometry.",
  "doc": {
   "schemaVersion": 2,
   "meta": { "id": "scene-fixture", "name": "Fixture drill", "seed": 7, "createdAt": 0 },
   "environment": {
    "skyColor": "#111820", "fogNear": 14, "fogFar": 33,
    "ambientIntensity": 1.55, "keyLightIntensity": 2.2,
    "fogEnabled": false, "map": null
   },
   "blocks": [
    { "id": "ground", "shape": "plane",
      "position": { "x": 0, "y": 0, "z": 0 }, "rotationY": 0,
      "size": { "x": 40, "y": 0.4, "z": 40 },
      "color": "#18222b", "collidable": true }
   ],
   "playerSpawn": { "position": { "x": 1, "y": 0, "z": 2 }, "yaw": 1.5 },
   "spawners": [
    { "id": "spawner-1", "kind": "fixed", "actorTemplateId": "actor-1",
      "position": { "x": 3, "y": 0, "z": 4 }, "size": { "x": 0, "y": 0, "z": 0 },
      "maxAlive": 1, "spawnDelay": [0.2, 0.5],
      "faceTarget": true, "groundSnap": true, "name": "Spawn 1" }
   ],
   "actors": [
    { "id": "actor-1", "name": "Target",
      "body": { "shape": "humanoid", "headSize": 1, "bodyWidth": 0.44,
                "bodyHeight": 0, "weapon": "vandal", "look": "jett" },
      "color": "#ff4655",
      "behaviors": [
       { "kind": "respawn", "delay": [0.4, 0.9], "mode": "never" },
       { "kind": "shooter", "difficulty": "hard", "reaction": [0.2, 0.4],
         "cadence": "weapon", "aimErrorDeg": 2.5, "maxRangeM": 40,
         "engage": "stop", "resumeDelay": [1, 2] },
       { "kind": "cross",
         "waypoints": [ { "x": 0, "y": 1, "z": 0 }, { "x": 5, "y": 1, "z": 0 } ],
         "speed": 4, "interval": [1, 2], "killImmediate": false, "respawn": true,
         "counterStrafe": true, "pauses": [ { "at": 1, "wait": 0.5 } ],
         "legSpeeds": [ { "at": 1, "speed": 4.5 } ],
         "flashStops": [ { "at": 1, "target": { "x": 1, "y": 2, "z": 3 },
                           "wait": 0.7, "agent": "kayo" } ] },
       { "kind": "strafe", "speed": [3, 4], "travel": [1, 2], "dwell": [0.2, 0.3],
         "tap": [0.35, 0.5, 1.2], "counterStrafe": true },
       { "kind": "path",
         "waypoints": [ { "x": 0, "y": 1, "z": 0 }, { "x": 2, "y": 1, "z": 2 } ],
         "speed": 3, "loop": true, "pauses": [ { "at": 1, "wait": 0.2 } ] },
       { "kind": "replay", "hz": 30, "playback": "loop", "hold": "move",
         "fireWhen": "mine", "randomStart": false, "speed": 1,
         "frames": [0, 0, 0, 0, 0, 0], "smokes": [1, 2, 3, 4] },
       { "kind": "jump", "height": 0.6, "interval": [2, 4], "playerGravity": true }
      ] }
   ],
   "rules": {
    "duration": 60, "scoring": "clicking", "weapon": "vandal",
    "playerMovable": true, "fireMode": "hold", "playerDeath": "endRound",
    "spawnerPick": { "pool": ["spawner-1"], "count": 1 }
   }
  }
 }
})json";

json fixture()
{
    return json::parse(kFixture);
}

void write_fixture(const fs::path& path, std::string_view text)
{
    fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file << text;
    file.close();
    REQUIRE(file.good());
}

void check_error(const json& file, const std::string& drill, const std::string& field,
    const std::string& contains)
{
    try {
        const auto parsed = av::sim::parse_drill(file, drill);
        (void)parsed;
    } catch (const av::sim::SceneDocError& error) {
        CHECK(error.drill() == drill);
        CHECK(error.field() == field);
        CHECK_MESSAGE(std::string(error.what()).find(contains) != std::string::npos, error.what());
        return;
    }
    FAIL("expected a SceneDocError for " << field);
}

fs::path upstream_scenarios()
{
    if (const char* env = std::getenv("AIMVAL_UPSTREAM")) {
        return fs::path(env) / "scenarios";
    }
    return fs::path(AV_UPSTREAM_DIR) / "scenarios";
}

} // namespace

TEST_CASE("Scene doc keeps identity, ranges and every behavior kind")
{
    const auto drill = av::sim::parse_drill(fixture(), "fixture-drill.json");
    CHECK(drill.item.name == "Fixture drill");
    CHECK(drill.item.type == av::sim::DrillType::aim);
    CHECK_FALSE(drill.item.mapId.has_value());
    CHECK(drill.scene.authorNickname == "Fixture");
    CHECK(drill.doc.schemaVersion == 2);
    CHECK(drill.doc.meta.seed == 7);
    CHECK(drill.doc.empty_arena());
    CHECK_FALSE(drill.doc.environment.fog_enabled());
    CHECK(drill.doc.environment.legacy_lighting());

    REQUIRE(drill.doc.blocks.size() == 1);
    CHECK(drill.doc.blocks[0].shape == av::sim::BlockShape::plane);
    CHECK(drill.doc.blocks[0].collidable);
    CHECK(drill.doc.blocks[0].stops_bullets());

    REQUIRE(drill.doc.spawners.size() == 1);
    CHECK(drill.doc.spawners[0].kind == av::sim::SpawnerKind::fixed);
    CHECK(drill.doc.spawners[0].spawnDelay.min == doctest::Approx(0.2));
    CHECK(drill.doc.spawners[0].spawnDelay.max == doctest::Approx(0.5));

    REQUIRE(drill.doc.actors.size() == 1);
    const auto& actor = drill.doc.actors[0];
    CHECK(actor.body.shape == av::sim::BodyShape::humanoid);
    CHECK(actor.body.hitbox_scale() == doctest::Approx(1.0));
    CHECK(actor.body.animation_motion() == "stand");
    REQUIRE(actor.behaviors.size() == 7);
    CHECK(actor.behaviors[0].kind == av::sim::BehaviorKind::respawn);
    const auto* respawn = actor.behaviors[0].as<av::sim::RespawnBehavior>();
    REQUIRE(respawn != nullptr);
    CHECK_FALSE(respawn->respawns());
    CHECK(respawn->delay.min == doctest::Approx(0.4));
    CHECK(respawn->delay.max == doctest::Approx(0.9));

    const auto* shooter = actor.behaviors[1].as<av::sim::ShooterBehavior>();
    REQUIRE(shooter != nullptr);
    CHECK(shooter->difficulty == "hard");
    CHECK(shooter->reaction.max == doctest::Approx(0.4));
    REQUIRE(shooter->resumeDelay.has_value());
    CHECK(shooter->resumeDelay->max == doctest::Approx(2.0));

    const auto* cross = actor.behaviors[2].as<av::sim::CrossBehavior>();
    REQUIRE(cross != nullptr);
    REQUIRE(cross->waypoints.size() == 2);
    CHECK(cross->waypoints[1].x == doctest::Approx(5.0));
    REQUIRE(cross->pauses.size() == 1);
    CHECK(cross->pauses[0].at == doctest::Approx(1.0));
    REQUIRE(cross->flashStops.size() == 1);
    CHECK(cross->flashStops[0].agent == "kayo");

    const auto* strafe = actor.behaviors[3].as<av::sim::StrafeBehavior>();
    REQUIRE(strafe != nullptr);
    REQUIRE(strafe->tap.has_value());
    CHECK(strafe->tap->size() == 3);

    const auto* path = actor.behaviors[4].as<av::sim::PathBehavior>();
    REQUIRE(path != nullptr);
    CHECK(path->loop);
    CHECK(path->waypoints.size() == 2);

    const auto* replay = actor.behaviors[5].as<av::sim::ReplayBehavior>();
    REQUIRE(replay != nullptr);
    CHECK(replay->hz == doctest::Approx(30.0));
    CHECK(replay->frames.size() == 6);
    CHECK(replay->smokes.size() == 4);

    const auto* jump = actor.behaviors[6].as<av::sim::JumpBehavior>();
    REQUIRE(jump != nullptr);
    CHECK(jump->interval.max == doctest::Approx(4.0));
    CHECK(jump->playerGravity.value_or(false));

    REQUIRE(drill.doc.rules.spawnerPick.has_value());
    CHECK(drill.doc.rules.spawnerPick->pool.size() == 1);
    CHECK(drill.doc.rules.spawnerPick->count == 1);

    const auto dumped = av::sim::to_json(drill.doc);
    const auto reloaded = av::sim::parse_scene_doc(dumped, "fixture-drill.json");
    CHECK(reloaded.actors[0].behaviors.size() == 7);
    CHECK(reloaded.spawners[0].spawnDelay.max == doctest::Approx(0.5));
    CHECK(reloaded.rules.spawnerPick->pool[0] == "spawner-1");
}

TEST_CASE("Scene doc round trips the agent and abilities overrides")
{
    auto file = fixture();
    file["scene"]["doc"]["rules"]["agent"] = "chamber";
    file["scene"]["doc"]["rules"]["abilities"] = false;
    const auto drill = av::sim::parse_drill(file, "agent-override.json");
    REQUIRE(drill.doc.rules.agent.has_value());
    CHECK(*drill.doc.rules.agent == "chamber");
    REQUIRE(drill.doc.rules.abilities.has_value());
    CHECK_FALSE(*drill.doc.rules.abilities);

    const auto dumped = av::sim::to_json(drill.doc);
    CHECK(dumped.at("rules").at("agent") == "chamber");
    CHECK(dumped.at("rules").at("abilities") == false);
    const auto reloaded = av::sim::parse_scene_doc(dumped, "agent-override.json");
    REQUIRE(reloaded.rules.agent.has_value());
    CHECK(*reloaded.rules.agent == "chamber");
    REQUIRE(reloaded.rules.abilities.has_value());
    CHECK_FALSE(*reloaded.rules.abilities);
}

TEST_CASE("Scene agent overrides accept the native roster and reject unknown IDs")
{
    auto file = fixture();
    auto& agent = file["scene"]["doc"]["rules"]["agent"];
    for (const auto* id : {"jett", "neon", "chamber", "reyna", "iso", "raze", "cypher", "smonk", "none"}) {
        agent = id;
        const auto drill = av::sim::parse_drill(file, "agent-override.json");
        CHECK(drill.doc.rules.agent == id);
    }
    agent = "unknown";
    CHECK_THROWS(av::sim::parse_drill(file, "agent-override.json"));
}

TEST_CASE("Scene doc may be stored as a JSON string")
{
    auto file = fixture();
    const auto doc = file["scene"]["doc"];
    file["scene"]["doc"] = doc.dump();
    const auto drill = av::sim::parse_drill(file, "string-doc.json");
    CHECK(drill.doc.actors.size() == 1);
    CHECK(drill.doc.rules.duration == doctest::Approx(60.0));
}

TEST_CASE("A drill file loads from disk")
{
    const auto path = scratch / "fixture-drill.json";
    write_fixture(path, kFixture);
    const auto drill = av::sim::load_drill(path);
    CHECK(drill.source == "fixture-drill.json");
    CHECK(drill.doc.spawners.size() == 1);
}

TEST_CASE("Unknown schema version names the drill and field")
{
    auto file = fixture();
    file["scene"]["doc"]["schemaVersion"] = 3;
    check_error(file, "future.json", "scene.doc.schemaVersion", "unsupported scene version 3");
}

TEST_CASE("Unknown behavior kind names the drill and field")
{
    auto file = fixture();
    file["scene"]["doc"]["actors"][0]["behaviors"][2]["kind"] = "dance";
    check_error(file, "creator.json", "scene.doc.actors[0].behaviors[2].kind",
        "unknown behavior kind \"dance\"");
}

TEST_CASE("Spawner templates, spawner pick pools and map ids are validated")
{
    auto missingTemplate = fixture();
    missingTemplate["scene"]["doc"]["spawners"][0]["actorTemplateId"] = "actor-9";
    check_error(missingTemplate, "template.json", "scene.doc.spawners[0].actorTemplateId",
        "does not exist");

    auto stalePool = fixture();
    stalePool["scene"]["doc"]["rules"]["spawnerPick"]["pool"][0] = "spawner-9";
    const auto withStalePool = av::sim::parse_drill(stalePool, "pool.json");
    REQUIRE(withStalePool.warnings.size() == 1);
    CHECK(withStalePool.warnings[0].field == "scene.doc.rules.spawnerPick.pool[0]");
    CHECK(withStalePool.warnings[0].message.find("does not exist") != std::string::npos);

    auto badItemMap = fixture();
    badItemMap["item"]["mapId"] = "nowhere";
    check_error(badItemMap, "map.json", "item.mapId", "unknown map");

    auto badDocMap = fixture();
    badDocMap["scene"]["doc"]["environment"]["map"] = "nowhere";
    check_error(badDocMap, "map-doc.json", "scene.doc.environment.map", "unknown map");

    auto knownMap = fixture();
    knownMap["item"]["mapId"] = "ascent";
    knownMap["scene"]["doc"]["environment"]["map"] = "ascent";
    const auto ascent = av::sim::parse_drill(knownMap, "ascent.json");
    REQUIRE(ascent.doc.environment.map.has_value());
    CHECK(*ascent.doc.environment.map == "ascent");

    auto duplicateSpawners = fixture();
    duplicateSpawners["scene"]["doc"]["spawners"].push_back(
        duplicateSpawners["scene"]["doc"]["spawners"][0]);
    check_error(duplicateSpawners, "dupe.json", "scene.doc.spawners", "duplicate spawner id");
}

TEST_CASE("Malformed ranges, missing fields and bad doc storage are rejected")
{
    auto shortRange = fixture();
    shortRange["scene"]["doc"]["spawners"][0]["spawnDelay"] = {0.2, 0.5, 1.0};
    check_error(shortRange, "range.json", "scene.doc.spawners[0].spawnDelay",
        "expected a [min, max] pair");

    auto missingDelay = fixture();
    missingDelay["scene"]["doc"]["actors"][0]["behaviors"][0].erase("delay");
    check_error(
        missingDelay, "delay.json", "scene.doc.actors[0].behaviors[0].delay", "is required");

    auto badFrames = fixture();
    badFrames["scene"]["doc"]["actors"][0]["behaviors"][5]["frames"] = {0, 0, 0};
    check_error(badFrames, "frames.json", "scene.doc.actors[0].behaviors[5].frames",
        "six numbers");

    auto badType = fixture();
    badType["item"]["type"] = "race";
    check_error(badType, "type.json", "item.type", "unknown drill type");

    auto badShape = fixture();
    badShape["scene"]["doc"]["blocks"][0]["shape"] = "blob";
    check_error(badShape, "shape.json", "scene.doc.blocks[0].shape", "unknown block shape");

    auto arrayDoc = fixture();
    arrayDoc["scene"]["doc"] = json::array();
    check_error(arrayDoc, "doc.json", "scene.doc", "expected an object or a JSON string");

    auto badJsonDoc = fixture();
    badJsonDoc["scene"]["doc"] = "{ not json";
    check_error(badJsonDoc, "text.json", "scene.doc", "not valid JSON");

    auto zeroDuration = fixture();
    zeroDuration["scene"]["doc"]["rules"]["duration"] = 0;
    check_error(zeroDuration, "duration.json", "scene.doc.rules.duration", "between 0 and");
}

TEST_CASE("Spawner kind defaults to area and block rotation is required")
{
    auto area = fixture();
    area["scene"]["doc"]["spawners"][0].erase("kind");
    const auto parsed = av::sim::parse_drill(area, "kind.json");
    CHECK(parsed.doc.spawners[0].kind == av::sim::SpawnerKind::area);

    auto noRotation = fixture();
    noRotation["scene"]["doc"]["blocks"][0].erase("rotationY");
    check_error(noRotation, "rotation.json", "scene.doc.blocks[0].rotationY", "is required");
}

TEST_CASE("Summary carries type, map and behavior kinds")
{
    const auto drill = av::sim::parse_drill(fixture(), "fixture-drill.json");
    const auto summary = av::sim::summary_json(drill);
    CHECK(summary["type"] == "aim");
    CHECK(summary["mapId"].is_null());
    CHECK(summary["actors"] == 1);
    CHECK(summary["spawners"] == 1);
    const auto kinds = summary["behaviorKinds"].get<std::vector<std::string>>();
    CHECK(kinds.size() == 7);
    CHECK(std::is_sorted(kinds.begin(), kinds.end()));
}

TEST_CASE("The map id list is the fifteen upstream maps")
{
    auto ids = av::sim::upstream_map_ids();
    std::vector<std::string> sorted;
    for (const auto id : ids) {
        sorted.emplace_back(id);
    }
    std::sort(sorted.begin(), sorted.end());
    const std::vector<std::string> expected{
        "ascent", "bonsai", "duality", "jam", "juliett", "pitt", "plummet", "port", "rook",
        "triad", "infinity", "aimrush1", "aimrush2", "fastreflex", "canyon"};
    auto expectedSorted = expected;
    std::sort(expectedSorted.begin(), expectedSorted.end());
    CHECK(sorted == expectedSorted);
    CHECK(av::sim::is_upstream_map("infinity"));
    CHECK_FALSE(av::sim::is_upstream_map("boxyard"));
    CHECK_FALSE(av::sim::is_upstream_map(""));
    const auto maps_json = av::read_json(
        std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/maps.json").at("maps");
    CHECK_FALSE(maps_json.contains("boxyard"));
    CHECK(maps_json.size() == 15);
}

TEST_CASE("All 119 upstream drills load")
{
    const auto directory = upstream_scenarios();
    if (!fs::is_directory(directory)) {
        std::cout << "skipped: upstream clone not found at " << directory.string() << std::endl;
        return;
    }
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(directory)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    REQUIRE(files.size() == 119);

    std::map<std::string, int> types;
    int spawners = 0;
    int actors = 0;
    for (const auto& file : files) {
        CAPTURE(file.filename().string());
        const auto drill = av::sim::load_drill(file);
        CHECK(drill.doc.schemaVersion == 2);
        types[std::string(av::sim::to_string(drill.item.type))] += 1;
        spawners += static_cast<int>(drill.doc.spawners.size());
        actors += static_cast<int>(drill.doc.actors.size());
        for (const auto& actor : drill.doc.actors) {
            for (const auto& behavior : actor.behaviors) {
                CHECK(behavior.kind == static_cast<av::sim::BehaviorKind>(behavior.data.index()));
            }
        }
        if (drill.item.mapId) {
            CHECK(av::sim::is_upstream_map(*drill.item.mapId));
        }
        if (drill.doc.environment.map) {
            CHECK(av::sim::is_upstream_map(*drill.doc.environment.map));
        }
    }
    CHECK(types["aim"] == 93);
    CHECK(types["basic"] == 4);
    CHECK(types["hold"] == 19);
    CHECK(types["flash"] == 2);
    CHECK(types["moment"] == 1);
    CHECK(spawners > 0);
    CHECK(actors > 0);
}

TEST_CASE("Scene doc parses and round-trips sway and decay behaviors")
{
    auto file = fixture();
    file["scene"]["doc"]["actors"][0]["behaviors"] = json::array({
        {{"kind", "sway"}, {"amplitude", {{"x", 0.5}, {"y", 0.2}}}, {"frequency", 0.35},
         {"unit", "hz"}},
        {{"kind", "decay"}, {"lifetime", 2.5}, {"growTime", 0.08}, {"minScale", 0.55}},
    });
    const auto drill = av::sim::parse_drill(file, "sway-decay.json");
    REQUIRE(drill.doc.actors[0].behaviors.size() == 2);
    const auto* sway = drill.doc.actors[0].behaviors[0].as<av::sim::SwayBehavior>();
    REQUIRE(sway != nullptr);
    CHECK(sway->amplitude.x == doctest::Approx(0.5));
    CHECK(sway->amplitude.y == doctest::Approx(0.2));
    CHECK(sway->frequency == doctest::Approx(0.35));
    CHECK(sway->unit == "hz");

    const auto* decay = drill.doc.actors[0].behaviors[1].as<av::sim::DecayBehavior>();
    REQUIRE(decay != nullptr);
    CHECK(decay->lifetime == doctest::Approx(2.5));
    CHECK(decay->growTime == doctest::Approx(0.08));
    CHECK(decay->minScale == doctest::Approx(0.55));

    const auto dumped = av::sim::to_json(drill.doc);
    const auto reloaded = av::sim::parse_scene_doc(dumped, "sway-decay.json");
    REQUIRE(reloaded.actors[0].behaviors.size() == 2);
    CHECK(reloaded.actors[0].behaviors[0].kind == av::sim::BehaviorKind::sway);
    CHECK(reloaded.actors[0].behaviors[1].kind == av::sim::BehaviorKind::decay);

    auto badUnit = file;
    badUnit["scene"]["doc"]["actors"][0]["behaviors"][0]["unit"] = "rad";
    check_error(badUnit, "bad-sway.json", "scene.doc.actors[0].behaviors[0].unit",
        "unsupported sway unit");
}
