// run-replay-v1 (16 Dec 2026): can a ranked run be watched (and checked) by replaying only its inputs?
// Plays every shipped drill once with the scripted player while recording each tick's input,
// then replays those inputs into a fresh round with the same seed and checks that every tick and
// the final result are identical. Also replays inputs rounded to float (how a recording would be
// stored) and runs a different seed to show the seed matters.
#include "av/sim/drill_round.hpp"
#include "av/sim/scene_doc.hpp"
#include "av/sim/collision.hpp"
#include "av/core/json.hpp"
#include "../client/loadout_rules.hpp"
#include "sim_drill_player.hpp"

#include <doctest/doctest.h>

#include <iostream>
#include <map>

using namespace av::sim;
using namespace av::sim::test;

namespace {

struct Trace {
    std::vector<double> fingerprint; // per tick: player position/view + live bot positions
    DrillResult result;
    std::uint64_t ticks = 0;
};

double fingerprint(const DrillRound& round)
{
    const auto& p = round.player();
    double f = p.position.x * 1.0 + p.position.y * 3.0 + p.position.z * 7.0 + p.view.yaw * 11.0
        + p.view.pitch * 13.0 + round.health() * 17.0;
    for (const auto& bot : round.bots()) {
        if (!bot.alive) continue;
        f += (bot.id + 1) * (bot.position.x * 19.0 + bot.position.y * 23.0 + bot.position.z * 29.0);
    }
    return f;
}

constexpr std::uint64_t kMaxTicks = 128 * 120;

Trace play(const DrillFile& file, const DrillResources& res, const DrillWorld& world,
           std::uint32_t seed, std::vector<DrillInput>* record, const std::vector<DrillInput>* replay)
{
    DrillRound round(file, rules, res.bodies, res.movement, res.weapons, world.collision,
                     world.projectiles, {.seed = seed, .botGround = &world.ground});
    const auto& weapon = res.weapons.weapon(file.doc.rules.weapon);
    const bool scope = !weapon.levels.empty() && weapon.levels.front().scoped;
    ScriptedPlayer player(res.bodies, world.projectiles, {round.player().view.yaw, 0},
                          file.doc.rules.playerMovable, file.doc.rules.fireMode == "hold", scope);
    Trace t;
    std::size_t i = 0;
    while (!round.result().complete && round.tick() < kMaxTicks) {
        DrillInput in;
        if (replay) {
            if (i >= replay->size()) break;
            in = (*replay)[i++];
        } else {
            in = player.next(round);
            if (record) record->push_back(in);
        }
        round.step(in);
        t.fingerprint.push_back(fingerprint(round));
    }
    t.result = round.result();
    t.ticks = round.tick();
    return t;
}

std::vector<DrillInput> as_float(std::vector<DrillInput> inputs)
{
    for (auto& in : inputs) {
        in.movement.view.yaw = static_cast<float>(in.movement.view.yaw);
        in.movement.view.pitch = static_cast<float>(in.movement.view.pitch);
        in.movement.forward = static_cast<float>(in.movement.forward);
        in.movement.strafe = static_cast<float>(in.movement.strafe);
    }
    return inputs;
}

std::int64_t first_difference(const Trace& a, const Trace& b)
{
    const auto n = std::min(a.fingerprint.size(), b.fingerprint.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (a.fingerprint[i] != b.fingerprint[i]) return static_cast<std::int64_t>(i);
    }
    return a.fingerprint.size() == b.fingerprint.size() ? -1 : static_cast<std::int64_t>(n);
}

bool same_result(const Trace& a, const Trace& b)
{
    return a.ticks == b.ticks && a.result.score == b.result.score && a.result.kills == b.result.kills
        && a.result.hits == b.result.hits && a.result.shots == b.result.shots
        && a.result.headshots == b.result.headshots && a.result.endReason == b.result.endReason;
}

}

TEST_CASE("Replaying a recorded run's inputs reproduces it exactly" * doctest::skip(std::getenv("AIMVAL_REPLAY_SIM") == nullptr))
{
    const DrillResources res;
    const auto scenarios = upstream() / "scenarios";
    REQUIRE(std::filesystem::is_directory(scenarios));
    int drills = 0, exact = 0, exactFloat = 0, seedMatters = 0, scored = 0;
    std::map<std::string, int> types;
    for (const auto& entry : std::filesystem::directory_iterator(scenarios)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        DrillFile file;
        try { file = load_drill(entry.path()); } catch (...) { continue; }
        const auto world = drill_world(file.doc, res.movement.capsule().walkableNormal);
        std::vector<DrillInput> inputs;
        const auto live = play(file, res, world, 7, &inputs, nullptr);
        const auto again = play(file, res, world, 7, nullptr, &inputs);
        const auto rounded = as_float(inputs);
        const auto again32 = play(file, res, world, 7, nullptr, &rounded);
        const auto other = play(file, res, world, 8, nullptr, &inputs);
        ++drills;
        scored += live.result.kills > 0 || live.result.score > 0;
        const auto d = first_difference(live, again), d32 = first_difference(live, again32);
        const bool ok = d < 0 && same_result(live, again);
        const bool ok32 = same_result(live, again32);
        exact += ok;
        exactFloat += ok32;
        seedMatters += !same_result(live, other) || first_difference(live, other) >= 0;
        if (!ok || !ok32) {
            std::cout << "  MISMATCH " << entry.path().filename().string() << ": exact replay diverges at tick "
                      << d << ", float replay " << (ok32 ? "same result" : "different result")
                      << " (score " << live.result.score << " vs " << again32.result.score << ")\n";
        }
        std::cout << drills << " " << entry.path().filename().string() << " ticks " << live.ticks << " score "
                  << live.result.score << (ok ? " exact" : " DIFF") << std::endl;
        CHECK_MESSAGE(ok, entry.path().filename().string());
    }
    std::cout << "replay sim: " << drills << " drills, " << scored << " where the bot player scored; "
              << exact << " replayed exactly (every tick), " << exactFloat
              << " gave the same result from float-rounded inputs, seed changes the run in " << seedMatters
              << "\n";
}

// run-replay-v1: replay one real run saved by the game (AIMVAL_RECORD_DIR) and compare with what the
// player got. AIMVAL_REPLAY_FILE=<run-*.json> aimval_tests --source-file="*sim_replay*"
namespace {

DrillInput decode_run_input(const nlohmann::json& a)
{
    DrillInput in;
    in.movement.view = {a[0].get<double>(), a[1].get<double>()};
    in.movement.forward = a[2].get<double>();
    in.movement.strafe = a[3].get<double>();
    const auto f = a[4].get<std::uint32_t>();
    in.movement.jump = f & 1; in.movement.crouch = f & 2; in.movement.walk = f & 4; in.fire = f & 8;
    in.reload = f & 16; in.alternate = f & 32; in.inspect = f & 64; in.inspectHeld = f & 128;
    in.naruKami = f & 256; in.kuronamiMelee = f & 512; in.ability1 = f & 1024; in.ability1Held = f & 2048;
    in.ability2 = f & 4096; in.ability3 = f & 8192; in.ultimate = f & 16384; in.glide = f & 32768;
    in.weaponSelect = f & 65536; in.use = f & 131072;
    if (!a[5].is_null()) in.zoom = a[5].get<int>();
    in.meleeSwingCount = a[6].get<unsigned>();
    return in;
}

}

TEST_CASE("A recorded real run replays to the same result" * doctest::skip(std::getenv("AIMVAL_REPLAY_FILE") == nullptr))
{
    const auto rec = av::read_json(std::getenv("AIMVAL_REPLAY_FILE"));
    const DrillResources res;
    const auto movement = MovementRules::load_ruleset(rules.parent_path(), rec.value("ruleset", "upstream"));
    DrillFile file;
    file.source = rec.value("source", "");
    file.item.shareCode = rec.value("shareCode", "");
    file.doc = parse_scene_doc(rec["doc"], file.source);
    const auto blocks = drill_blocks(file.doc, false), projBlocks = drill_blocks(file.doc, true);
    const std::filesystem::path collision = rec.value("collision", "");
    std::optional<DrillMapWorlds> mapWorlds;
    std::optional<DrillWorld> plain;
    const CollisionWorld* cw; const ProjectileWorld* pw; const ProjectileWorld* gw;
    if (!collision.empty()) {
        mapWorlds.emplace(load_drill_map_worlds(collision, blocks, projBlocks, movement.capsule().walkableNormal));
        cw = &mapWorlds->collision; pw = &mapWorlds->projectiles; gw = &mapWorlds->ground;
    } else {
        plain.emplace(drill_world(file.doc, movement.capsule().walkableNormal));
        cw = &plain->collision; pw = &plain->projectiles; gw = &plain->ground;
    }
    DrillOptions options{.botGround = gw, .agent = agent_from_string(rec.value("agent", "jett"))};
    if (rec["rank"].is_string()) options.rank = rec["rank"].get<std::string>();
    DrillRound round(file, rules, res.bodies, movement, res.weapons, *cw, *pw, options);
    // Weapon switches and buys, as DrillLoadout::select / buy build them (fresh state; a gun drawn
    // before keeps its magazine; draw time from player-loadout.json).
    const auto loadout = aimval::DrillLoadoutRules::load(rules.parent_path() / "player-loadout.json");
    std::map<std::string, int> magazine;
    std::size_t ev = 0, tick = 0;
    const auto& events = rec["events"];
    for (const auto& a : rec["inputs"]) {
        while (ev < events.size() && events[ev]["at"].get<std::size_t>() == tick) {
            const auto& e = events[ev++];
            if (e["kind"] == "armor") { round.buy_armor(e["id"].get<std::string>()); continue; }
            const auto name = e["weapon"].get<std::string>();
            magazine[round.weapon().id] = round.weapon_state().magazine;
            const auto& def = res.weapons.weapon(name);
            auto state = equip_weapon(def);
            if (e["kind"] == "equip" && magazine.contains(name)) state.magazine = magazine[name];
            round.cancel_ability_weapon();
            round.equip(name, state, loadout.ready_seconds(loadout.slot_for(name), def));
        }
        round.step(decode_run_input(a));
        ++tick;
    }
    const auto& r = round.result();
    const auto& want = rec["result"];
    std::cout << "recorded run " << file.source << ": " << rec["inputs"].size() << " ticks, "
              << rec["events"].size() << " weapon/armor events\n"
              << "  played:   score " << want["score"] << ", kills " << want["kills"] << ", hits " << want["hits"]
              << "/" << want["shots"] << ", headshots " << want["headshots"] << ", end " << want["endReason"] << "\n"
              << "  replayed: score " << r.score << ", kills " << r.kills << ", hits " << r.hits << "/" << r.shots
              << ", headshots " << r.headshots << ", end " << r.endReason << (r.complete ? "" : " (not finished)") << "\n";
    CHECK(r.score == want["score"].get<double>());
    CHECK(r.kills == want["kills"].get<std::uint64_t>());
    CHECK(r.hits == want["hits"].get<std::uint64_t>());
    CHECK(r.shots == want["shots"].get<std::uint64_t>());
}
