#include "sim_drill_fixture.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <glm/geometric.hpp>

using namespace av::sim;
using namespace av::sim::test;
using nlohmann::json;

int aimval_weapon_main(int argc, char** argv);
int run_ability_trace(int argc, char** argv);

namespace {

Vec3 point(const json& value)
{
    return {value.at("x"), value.at("y"), value.at("z")};
}

std::string_view zone(HitZone hit)
{
    return hit == HitZone::head ? "head" : hit == HitZone::body ? "body" : "legs";
}

// These are the fixture edits used by tools/trace/scenarios.mjs when recording the tapes.
DrillFile fixture(std::string_view name)
{
    const auto dir = upstream() / "scenarios";
    if (name == "drill-cross") {
        auto file = load_drill(dir / "ascent-dock-hold-vs-flashes-hard.json");
        file.doc.rules.playerDeath.reset();
        return file;
    }
    if (name == "drill-strafe" || name == "drill-replay") {
        const bool replay = name == "drill-replay";
        const auto* actor = replay ? "actor-1" : "actor-3";
        auto file = load_drill(dir / (replay ? "creator-ascent-mid-hold-snipers.json"
            : "ascent-b-retake-from-ct-pre-aim-hard.json"));
        auto& doc = file.doc;
        std::erase_if(doc.actors, [&](const SceneActor& a) { return a.id != actor; });
        std::erase_if(doc.spawners, [&](const SceneSpawner& s) {
            return s.actorTemplateId != actor;
        });
        doc.extras.erase("dispatchers");
        doc.rules.playerDeath.reset();
        doc.rules.spawnerPick.reset();
        return file;
    }
    if (name != "drill-respawn" && name != "drill-shooter") {
        throw std::runtime_error("Unknown drill trace " + std::string(name));
    }
    auto file = load_drill(dir / "ascent-a-main-attack-pre-aim-easy.json");
    auto& doc = file.doc;
    doc.environment.map.reset();
    doc.blocks.resize(1);
    doc.playerSpawn = {};
    doc.spawners.resize(1);
    doc.spawners.front().position = {0, 0, -8};
    doc.spawners.front().spawnDelay = {};
    doc.rules.weapon = "vandal";
    doc.rules.playerDeath.reset();
    auto& actor = doc.actors.front();
    const bool respawn = name == "drill-respawn";
    std::erase_if(actor.behaviors, [&](const Behavior& behavior) {
        return behavior.kind != (respawn ? BehaviorKind::respawn : BehaviorKind::shooter);
    });
    if (respawn) {
        actor.health = 1;
        auto& behavior = std::get<RespawnBehavior>(actor.behaviors.front().data);
        behavior.mode = "reSpawner";
        behavior.delay = {0.4, 0.9};
    } else {
        // The tape used 91eb5be's easy shooter. Later releases changed this actor to hard.
        auto& shooter = std::get<ShooterBehavior>(actor.behaviors.at(0).data);
        shooter.difficulty = "easy";
        shooter.reaction = {0.6, 0.75};
        shooter.aimErrorDeg = 5.5;
    }
    return file;
}

int replay_trace(const fs::path& path)
{
    auto file = fixture(path.stem().string());
    const DrillResources resources;
    const auto world = drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(std::move(file), rules, resources.bodies, resources.movement,
                    resources.weapons, world.collision, world.projectiles,
                    {.seed = 8675309u, .botGround = &world.ground});

    std::ifstream stream(path);
    if (!stream) {
        throw std::runtime_error("Cannot open trace " + path.string());
    }
    constexpr double meters = 0.001;
    constexpr double scalar = 1e-6;
    double maxPositionError = 0;
    std::size_t spawnCount = 0, enemyShotCount = 0, hitCount = 0;
    const auto equal = [&](std::string_view field, const json& expected, const json& actual) {
        if (expected != actual) {
            throw std::runtime_error(json{{"tick", round.tick()}, {"field", field},
                {"expected", expected}, {"actual", actual}}.dump());
        }
    };
    const auto near = [&](std::string_view field, double expected, double actual, double epsilon) {
        if (std::abs(expected - actual) > epsilon) {
            equal(field, expected, actual);
        }
    };
    const auto position = [&](std::string_view field, const json& expected, Vec3 actual) {
        const double error = glm::length(point(expected) - actual);
        maxPositionError = std::max(maxPositionError, error);
        if (error > meters) {
            equal(field, expected, json{{"x", actual.x}, {"y", actual.y}, {"z", actual.z}});
        }
    };
    try {
        for (std::string line; std::getline(stream, line);) {
            const auto row = json::parse(line);
            const auto& input = row.at("input").at("resolved");
            const auto view = resources.movement.mouse_look(round.player().view,
                input.at("mouseDx"), input.at("mouseDy"), 0.4);
            DrillInput step;
            step.movement = {input.at("forward"), input.at("strafe"), view, input.at("jump"),
                             input.at("crouch"), input.at("walk")};
            step.fire = input.at("fire");
            const auto shotsBefore = round.result().shots;
            round.step(step);
            equal("tick", row.at("tick"), round.tick());
            equal("shots.count", row.at("shots").size(), round.result().shots - shotsBefore);

            const auto bots = round.bots();
            equal("botCount", row.at("bots").size(), bots.size());
            for (std::size_t i = 0; i < bots.size(); ++i) {
                const auto& expected = row.at("bots").at(i);
                const auto& bot = bots[i];
                equal("bot.id", expected.at("id"), bot.id);
                equal("bot.templateId", expected.at("templateId"), bot.templateId);
                equal("bot.spawnerId", expected.at("spawnerId"), bot.spawnerId);
                equal("bot.alive", expected.at("alive"), bot.alive);
                equal("bot.visible", expected.at("visible"), bot.visible);
                equal("bot.bornTick", expected.at("bornTick"), bot.bornTick);
                position("bot.position", expected.at("position"), bot.position);
                position("bot.home", expected.at("home"), bot.home);
                position("bot.offset", expected.at("offset"), bot.offset);
            }

            const auto spawns = round.spawns();
            equal("spawns.count", row.at("spawns").size(), spawns.size());
            for (std::size_t i = 0; i < spawns.size(); ++i) {
                const auto& expected = row.at("spawns").at(i);
                equal("spawn.id", expected.at("actorId"), spawns[i].id);
                equal("spawn.template", expected.at("templateId"), spawns[i].templateId);
                position("spawn.position", expected.at("position"), spawns[i].position);
                ++spawnCount;
            }

            const auto enemyShots = round.enemy_shots();
            equal("enemyShots.count", row.at("enemyShots").size(), enemyShots.size());
            for (std::size_t i = 0; i < enemyShots.size(); ++i) {
                const auto& expected = row.at("enemyShots").at(i);
                const auto& shot = enemyShots[i];
                equal("enemyShot.actor", expected.at("actorId"), shot.id);
                equal("enemyShot.hit", expected.at("hit"), shot.hit);
                equal("enemyShot.zone", expected.at("zone"), zone(shot.zone));
                near("enemyShot.damage", expected.at("damage"), shot.damage, scalar);
                near("enemyShot.healthAfter", expected.at("healthAfter"), shot.healthAfter, scalar);
                near("enemyShot.distance", expected.at("distance"), shot.distance, meters);
                ++enemyShotCount;
            }
            std::vector<json> expectedHits;
            for (const auto& shot : row.at("shots")) {
                const auto& damage = shot.at("damage");
                expectedHits.insert(expectedHits.end(), damage.begin(), damage.end());
            }
            const auto hits = round.hits();
            equal("hitCount", expectedHits.size(), hits.size());
            for (std::size_t i = 0; i < hits.size(); ++i) {
                equal("hit.actor", expectedHits[i].at("actorId"), hits[i].id);
                equal("hit.zone", expectedHits[i].at("zone"), zone(hits[i].zone));
                near("hit.damage", expectedHits[i].at("damage"), hits[i].damage, scalar);
                ++hitCount;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << path.filename().string() << " first divergence " << error.what() << '\n';
        return 1;
    }
    if (!stream.eof() || !round.tick()) {
        throw std::runtime_error("Empty or unreadable drill trace " + path.string());
    }
    std::cout << json{{"trace", path.filename().string()}, {"ticks", round.tick()},
        {"spawns", spawnCount}, {"enemyShots", enemyShotCount}, {"hits", hitCount},
        {"maxPositionErrorMeters", maxPositionError}}.dump() << '\n';
    return 0;
}

}

int main(int argc, char** argv)
{
    if (argc >= 2 && (std::string_view(argv[1]) == "--ability-trace"
                      || std::string_view(argv[1]) == "--ability-record")) {
        return run_ability_trace(argc - 1, argv + 1);
    }
    if (argc >= 2 && std::string_view(argv[1]) == "--trace"
        && (argc == 2 || (argc == 3 && fs::path(argv[2]).stem().string().starts_with("drill-")))) {
        if (!fs::is_directory(upstream() / "scenarios")) {
            std::cerr << "Set AIMVAL_UPSTREAM to the open-aim clone to run drill traces.\n";
            return 77;
        }
        try {
            if (argc == 3) {
                return replay_trace(argv[2]);
            }
            int failed = 0;
            // drill-replay.jsonl was recorded from upstream 91eb5be, before the web smoothed copycat paths
            // (copycat-smooth-v1, Hermite between samples). Native follows the current web now, so that tape is
            // stale until it is re-recorded from a web build with the smoothing; run it by hand with --trace <file>.
            for (const auto* kind : {"respawn", "shooter", "cross", "strafe"}) {
                failed |= replay_trace(root / "traces" / (std::string("drill-") + kind + ".jsonl"));
            }
            return failed;
        } catch (const std::exception& error) {
            std::cerr << error.what() << '\n';
            return 2;
        }
    }
    return aimval_weapon_main(argc, argv);
}
