#include "av/net/duels.hpp"
#include "av/net/map_assets.hpp"
#include "av/net/moves.hpp"
#include "av/core/json.hpp"

#include <doctest/doctest.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <numbers>
#include <set>
#include <vector>

using namespace av;

TEST_CASE("Network map catalog includes every Duel draft map")
{
    const auto ids = net::duel_map_ids();
    CHECK(ids.size() >= 11);
    for (const auto id : {"ascent", "bonsai", "duality", "infinity", "jam", "juliett", "pitt",
                          "plummet", "port", "rook", "triad"}) {
        CHECK(net::is_duel_map(id));
    }
    CHECK_FALSE(net::is_duel_map("boxyard"));
    for (const auto id : ids) {
        CAPTURE(id);
        const auto assets = net::map_assets(id);
        REQUIRE(assets);
        CHECK_FALSE(assets->terrain.empty());
        CHECK_FALSE(assets->spawns[0].path.empty());
        CHECK_FALSE(assets->spawns[1].path.empty());
    }
}

TEST_CASE("Duel setup files require approval unless draft mode is enabled")
{
    const auto folder = std::filesystem::path(AV_TEST_SCRATCH) / "duel-approval";
    std::filesystem::create_directories(folder);
    const auto approved = folder / "ascent.json";
    std::filesystem::remove(approved);
    const auto draft = folder / "ascent.draft.json";
    const auto source = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/duels/ascent.draft.json";
    std::filesystem::copy_file(source, draft, std::filesystem::copy_options::overwrite_existing);
    CHECK(net::load_duel_setups(folder, "ascent", false).empty());
    const auto drafts = net::load_duel_setups(folder, "ascent", true);
    REQUIRE_FALSE(drafts.empty());
    auto edited = read_json(draft);
    edited["setups"][0]["id"] = "approved-test";
    std::ofstream(approved) << edited.dump();
    for (bool allowDrafts : {false, true}) {
        const auto setups = net::load_duel_setups(folder, "ascent", allowDrafts);
        REQUIRE_FALSE(setups.empty());
        CHECK(setups.front().id == "approved-test");
    }
    std::filesystem::remove(approved);
    std::filesystem::remove(draft);
    std::filesystem::remove(folder);
}

TEST_CASE("Duel freeze, draws, setup rotation and seeded side assignment")
{
    const std::filesystem::path data = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data";
    const auto rules = std::make_shared<net::DuelRules>(data / "rulesets");
    const auto movement = net::network_movement_rules();
    const auto map = std::make_shared<net::MovementMap>();
    const auto drafts = net::load_duel_setups(data / "duels", "ascent", true);
    REQUIRE(drafts.size() > 2);
    auto setups = std::make_shared<std::vector<net::DuelSetup>>(drafts.begin(), drafts.begin() + 3);
    for (auto& setup : *setups) {
        setup.freeze = 4;
        setup.limit = 5;
    }
    auto room = net::make_duel_simulation(map, movement, rules, setups, 7);
    auto repeat = net::make_duel_simulation(map, movement, rules, setups, 7);
    std::array<net::PlayerMove, 2> moves{{{1, {}}, {2, {}}}};
    moves[0].input.yaw = 8192;
    moves[0].input.moveAxes[0] = 127;
    std::array<std::uint16_t, 3> used{};
    std::array<bool, 2> roles{};
    bool previousAttacker = false;
    net::Tick tick = 1;
    for (std::size_t round = 0; round < 12; ++round) {
        net::Snapshot start{tick, room->step(tick, moves)};
        room->personalize(start, 0);
        net::Snapshot repeated{tick, repeat->step(tick, moves)};
        repeat->personalize(repeated, 0);
        REQUIRE(start.duel);
        // Only the first scene holds its freeze; later scenes fight from the next tick.
        const net::Tick freeze = round == 0 ? 4 : 1;
        CHECK(start.duel->phase == net::DuelPhase::freeze);
        CHECK(start.duel->attacker == repeated.duel->attacker);
        if (round % 2) CHECK(start.duel->attacker != previousAttacker);
        previousAttacker = start.duel->attacker;
        roles[start.duel->attacker] = true;

        net::Snapshot frozen{tick + 1, room->step(tick + 1, moves)};
        room->personalize(frozen, 0);
        if (round == 0) {
            CHECK(frozen.players[0].movement.position == start.players[0].movement.position);
        }
        CHECK(frozen.players[0].movement.view.yaw == doctest::Approx(std::numbers::pi / 4));
        CHECK(frozen.players[1].id == 2);

        if (freeze > 1) room->step(tick + freeze, moves);
        repeat->step(tick + freeze, moves);
        net::Snapshot timeout{tick + freeze + 5, room->step(tick + freeze + 5, moves)};
        repeat->step(tick + freeze + 5, moves);
        room->personalize(timeout, 0);
        CHECK(timeout.duel->phase == net::DuelPhase::result);
        CHECK(timeout.duel->result.winner == 0);
        CHECK(timeout.duel->result.duration == 5);
        if (round < used.size()) used[round] = timeout.duel->result.setup;
        tick = timeout.duel->deadline;
    }
    CHECK(roles[0]);
    CHECK(roles[1]);
    CHECK(used[0] != used[1]);
    CHECK(used[0] != used[2]);
    CHECK(used[1] != used[2]);
}

namespace {

struct Scenes {
    net::Tick tick = 0;
    const sim::MovementRules movement = net::network_movement_rules();
    std::shared_ptr<net::DuelRules> rules = std::make_shared<net::DuelRules>(
        std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets");
    const std::array<sim::Triangle, 2> floor{{
        {{{-30, 0, -30}, {-30, 0, 30}, {30, 0, -30}}},
        {{{-30, 0, 30}, {30, 0, 30}, {30, 0, -30}}}
    }};
    std::shared_ptr<net::MovementMap> map = std::make_shared<net::MovementMap>(
        net::MovementMap{sim::CollisionWorld(floor), {}});
    std::shared_ptr<net::DuelSceneLists> revisions = std::make_shared<net::DuelSceneLists>();
    std::array<net::PlayerMove, 2> moves{{{1, {}}, {2, {}}}};
    std::unique_ptr<net::RoomSimulation> room;
    net::PlayerStates players;

    static net::DuelSetup scene(std::string id, double x = 0)
    {
        const sim::Vec3 a(x, 0, 5), b(x, 0, -5);
        return {std::move(id), {{{a, a, 0, 0, a}, {b, b, std::numbers::pi, std::numbers::pi, b}}},
                4, 400, 1};
    }

    bool publish(std::uint64_t revision, std::vector<net::DuelSetup> scenes)
    {
        return revisions->publish(std::make_shared<net::DuelSceneList>(
            net::DuelSceneList{revision, std::move(scenes)}));
    }

    void start(std::string_view mapId = {}, net::LoadDuelMap load = {}, std::uint16_t sceneLimit = 0,
               std::string_view weapon = "vandal")
    {
        REQUIRE(revisions->latest());
        room = net::make_duel_simulation({map, revisions}, movement, rules, 27, weapon,
                                         mapId, std::move(load), sceneLimit);
    }

    const net::DuelState& state() const { return *room->duel_state(); }

    void at(net::Tick now)
    {
        tick = now;
        players = room->step(tick, moves);
    }

    void command(std::size_t seat, net::DuelControl command, net::Tick now,
                 std::string_view map = {})
    {
        const auto seen = state();
        room->duel_control(seat, command, seen, now, map);
    }
};

} // namespace

TEST_CASE("Room timing overrides use ticks and preserve authored defaults")
{
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("timing")}));
    f.start();
    net::Tick freeze = 4, fight = 400;
    SUBCASE("Room-selected freeze and time limit") {
        freeze = 320;
        fight = 600 * net::tickRate;
        REQUIRE(f.room->set_duel_timing({freeze, fight}));
    }
    SUBCASE("Authored timing") {}
    f.at(1);
    CHECK(f.state().deadline == 1 + freeze);
    f.at(1 + freeze);
    CHECK(f.state().phase == net::DuelPhase::fight);
    CHECK(f.state().deadline == 1 + freeze + fight);
    f.at(1 + freeze + fight);
    CHECK(f.state().result.reason == net::DuelEnd::timeout);
}

TEST_CASE("D9 running emits positioned footsteps while walk and crouch stay silent")
{
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("footsteps")}));
    f.start();
    f.at(1);
    f.moves[0].input.moveAxes[1] = 127;
    const auto count_steps = [&](std::uint32_t buttons, int ticks) {
        unsigned steps = 0;
        f.moves[0].input.buttons = buttons;
        for (int i = 0; i < ticks; ++i) {
            f.at(f.tick + 1);
            for (const auto& event : f.room->events()) {
                const auto* foley = std::get_if<net::FoleyEvent>(&event);
                if (!foley || foley->cue != net::FoleyCue::footstep) continue;
                ++steps;
                CHECK(foley->seat == 0);
                CHECK(foley->position[0] == doctest::Approx(f.players[0].movement.position.x));
            }
        }
        return steps;
    };
    CHECK(count_steps(0, 90) > 0);
    CHECK(count_steps(static_cast<std::uint32_t>(sim::MoveButton::walk), 70) == 0);
    CHECK(count_steps(0, 90) > 0);
    CHECK(count_steps(static_cast<std::uint32_t>(sim::MoveButton::crouch), 70) == 0);
}

TEST_CASE("D7 Duel random tier draws one shared weapon, armor and slot layout")
{
    const auto verify = [](std::string_view choice, std::uint8_t initialSlot, int armor) {
        Scenes f;
        REQUIRE(f.publish(1, {Scenes::scene("loadout")}));
        f.start({}, {}, 0, choice);
        f.at(1);
        const auto& weapon = f.state().weapon;
        const auto& tier = f.rules->loadoutTiers.at(std::string(choice));
        CHECK(std::ranges::find(tier, weapon) != tier.end());
        net::Snapshot view{f.tick, f.players};
        f.room->personalize(view, 0);
        for (const auto& seat : view.players) {
            CHECK(seat.weapon.slot == initialSlot);
            CHECK(seat.weapon.armor == armor * 100);
            CHECK(seat.weapon.magazine == f.rules->weapons.weapon(weapon).magazineSize);
        }
        f.moves[0].input.buttons = 1u << 6;
        f.moves[1].input.buttons = 3u << 6;
        f.at(2);
        view = {f.tick, f.players};
        f.room->personalize(view, 1);
        CHECK(view.players[0].weapon.slot == initialSlot);
        CHECK(view.players[1].weapon.slot == 3);
        CHECK(view.players[1].weapon.equip > 0);
    };
    verify("random-early", 2, 25);
    verify("random-mid", 1, 25);
    verify("random-end", 1, 50);
}

TEST_CASE("P5 Any loadout starts with Vandal, accepts buyWeapon in freeze, rejects in fight/fixed/unknown, and persists")
{
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("any1"), Scenes::scene("any2")}));
    f.start({}, {}, 0, "any");
    f.at(1);
    REQUIRE(f.state().phase == net::DuelPhase::freeze);

    auto snapshot_for = [&](std::size_t seat) {
        net::Snapshot view{f.tick, f.players};
        f.room->personalize(view, seat);
        return view;
    };

    auto v0 = snapshot_for(0);
    REQUIRE(v0.duel);
    CHECK(v0.duel->anyLoadout);
    CHECK(v0.duel->weapon == "vandal");
    CHECK(v0.duel->otherWeapon == "vandal");
    CHECK(v0.players[0].weapon.magazine == f.rules->weapons.weapon("vandal").magazineSize);

    // Valid pick in freeze for seat 0 and seat 1
    f.command(0, DuelControl::buyWeapon, 2, "operator");
    f.command(1, DuelControl::buyWeapon, 2, "spectre");
    // Unknown id is rejected
    f.command(1, DuelControl::buyWeapon, 2, "nonexistent_gun");
    f.at(3);

    v0 = snapshot_for(0);
    CHECK(v0.duel->weapon == "operator");
    CHECK(v0.duel->otherWeapon == "spectre");
    CHECK(v0.players[0].weapon.magazine == f.rules->weapons.weapon("operator").magazineSize);
    CHECK(v0.players[0].weapon.armor == 50 * 100);
    CHECK(v0.players[1].weapon.magazine == f.rules->weapons.weapon("spectre").magazineSize);
    CHECK(v0.players[1].weapon.armor == 25 * 100);

    // Advance to fight; buyWeapon must be rejected in fight
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == net::DuelPhase::fight);
    f.command(0, DuelControl::buyWeapon, f.tick + 1, "phantom");
    f.at(f.tick + 1);
    v0 = snapshot_for(0);
    CHECK(v0.duel->weapon == "operator");

    // Advance to next round; picks persist
    f.command(0, DuelControl::skip, f.tick + 1);
    f.command(1, DuelControl::skip, f.tick + 1);
    f.at(f.tick + 2);
    REQUIRE(f.state().phase == net::DuelPhase::result);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == net::DuelPhase::freeze);
    CHECK(f.state().round == 2);
    v0 = snapshot_for(0);
    CHECK(v0.duel->weapon == "operator");
    CHECK(v0.duel->otherWeapon == "spectre");
    CHECK(v0.players[0].weapon.magazine == f.rules->weapons.weapon("operator").magazineSize);
    CHECK(v0.players[1].weapon.magazine == f.rules->weapons.weapon("spectre").magazineSize);

    // Fixed room rejects buyWeapon even in freeze
    Scenes fixed;
    REQUIRE(fixed.publish(1, {Scenes::scene("fixed")}));
    fixed.start({}, {}, 0, "vandal");
    fixed.at(1);
    REQUIRE(fixed.state().phase == net::DuelPhase::freeze);
    fixed.command(0, DuelControl::buyWeapon, 2, "phantom");
    fixed.at(3);
    net::Snapshot fv{fixed.tick, fixed.players};
    fixed.room->personalize(fv, 0);
    REQUIRE(fv.duel);
    CHECK_FALSE(fv.duel->anyLoadout);
    CHECK(fv.duel->weapon == "vandal");
}

TEST_CASE("D7 Duel zoom works during freeze and Classic alternate traces three pellets")
{
    Scenes scope;
    REQUIRE(scope.publish(1, {Scenes::scene("scope")}));
    scope.start({}, {}, 0, "operator");
    scope.at(1);
    scope.moves[0].input.buttons = net::aimButton | net::secondZoomButton;
    scope.at(2);
    scope.room->finish_tick();
    net::Snapshot view{scope.tick, scope.players};
    scope.room->personalize(view, 0);
    CHECK(scope.state().phase == net::DuelPhase::freeze);
    CHECK(view.players[0].weapon.zoom == 2);
    CHECK(view.players[0].weapon.ads > 0);

    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("burst")}));
    f.start({}, {}, 0, "classic");
    f.at(1);
    f.moves[0].input.buttons = net::alternateButton;
    f.moves[0].input.shotCount = 1;
    f.at(f.state().deadline);
    const auto targets = f.room->hitboxes(f.players);
    f.room->fire(f.moves[0], {}, targets);
    f.room->finish_tick();
    const auto events = f.room->events();
    CHECK(std::ranges::count_if(events, [&](const auto& event) {
        const auto* shot = std::get_if<net::ShotEvent>(&event);
        return shot && shot->slot == 2 && shot->shot == net::combat_shot_id(f.tick);
    }) == 3);
    view = {f.tick, f.players};
    f.room->personalize(view, 0);
    CHECK(view.players[0].weapon.magazine == f.rules->weapons.weapon("classic").magazineSize - 3);
}

TEST_CASE("Duel wallbang tracer reaches the hit and preserves wall decals")
{
    const sim::Triangle entry{{{-3, -3, 0}, {3, -3, 0}, {0, 4, 0}}};
    const sim::Triangle exit{{{-3, -3, -.05f}, {0, 4, -.05f}, {3, -3, -.05f}}};
    const std::array walls{sim::ProjectileTriangle{entry, sim::ShotSurface::wood},
                           sim::ProjectileTriangle{exit, sim::ShotSurface::wood}};
    Scenes f;
    f.map->projectiles = sim::ProjectileWorld(walls);
    REQUIRE(f.publish(1, {Scenes::scene("wallbang")}));
    f.start();
    f.at(1);
    const std::size_t seat = f.players[0].movement.position.z > 0 ? 0 : 1;
    f.moves[seat].input.shotCount = 1;
    f.at(f.state().deadline);
    const auto targets = f.room->hitboxes(f.players);
    REQUIRE(f.room->fire(f.moves[seat], {}, targets) == f.moves[1 - seat].id);
    f.room->finish_tick();

    const auto events = f.room->events();
    REQUIRE_FALSE(events.empty());
    const auto* tracer = std::get_if<net::ShotEvent>(&events[0]);
    REQUIRE(tracer);
    CHECK_FALSE(tracer->contactOnly);
    CHECK(tracer->contact);
    const auto hit = std::ranges::find_if(events, [](const auto& event) {
        return std::holds_alternative<net::HitEvent>(event);
    });
    REQUIRE(hit != events.end());
    CHECK(tracer->impact == std::get<net::HitEvent>(*hit).point);
    CHECK(tracer->impact[2] < -4);
    REQUIRE(events.size() >= 4);
    for (std::size_t i = 1; i <= 2; ++i) {
        const auto* decal = std::get_if<net::ShotEvent>(&events[i]);
        REQUIRE(decal);
        CHECK(decal->contactOnly);
        CHECK(decal->contact);
        CHECK(decal->surface == static_cast<std::uint8_t>(sim::ShotSurface::wood));
        CHECK(decal->impact[2] == doctest::Approx(i == 1 ? 0 : -.05));
    }
}

TEST_CASE("Duel map load commits two current acknowledgments and falls back on failure")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("old")}));
    auto next = std::make_shared<net::DuelSceneLists>();
    REQUIRE(next->publish(std::make_shared<net::DuelSceneList>(
        net::DuelSceneList{1, {Scenes::scene("new", 5)}})));
    bool serverReady = false;
    f.start("ascent", [&](std::string_view map) -> std::optional<net::DuelMap> {
        if (map == "invalid") return std::nullopt;
        if (!serverReady) throw net::MapLoading{};
        return net::DuelMap{f.map, next};
    });
    CHECK(f.state().phase == waiting);
    f.at(1);
    REQUIRE(f.state().phase == loading);
    CHECK(f.state().loadingMap == "ascent");
    const auto initialLoad = f.state();
    f.command(1, DuelControl::mapReady, 2);
    f.at(2);
    CHECK(f.state().phase == loading);
    f.command(0, DuelControl::mapReady, 3);
    f.at(3);
    CHECK(f.state().phase == freeze);
    CHECK(f.state().mapGeneration == 1);
    REQUIRE(f.room->request_map("abyss"));
    f.at(7);
    CHECK(f.state().phase == fight);
    f.at(407);
    CHECK(f.state().phase == result);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == loading);
    CHECK(f.state().loadingMap == "abyss");
    const auto deadline = f.state().deadline;
    const auto begin = f.tick;
    f.room->duel_control(1, DuelControl::mapReady, initialLoad, begin + 1);
    f.command(0, DuelControl::mapReady, begin + 1);
    f.at(begin + 1);
    CHECK(f.state().map == "ascent");
    serverReady = true;
    f.at(begin + 2);
    CHECK(f.state().phase == loading);
    CHECK(f.state().mapGeneration == 1);
    CHECK(f.room->setup_id() == "old");

    SUBCASE("Two matching seats commit a ready map")
    {
        f.command(1, DuelControl::mapReady, begin + 3);
        f.at(begin + 3);
        CHECK(f.state().phase == freeze);
        CHECK(f.state().map == "abyss");
        CHECK(f.state().mapGeneration == 2);
        CHECK(f.room->setup_id() == "new");
        CHECK(f.players[0].movement.position.x == doctest::Approx(5));
    }
    SUBCASE("An absent seat keeps the prior map at the capped deadline")
    {
        f.at(deadline - 1);
        CHECK(f.state().phase == loading);
        f.at(deadline);
        CHECK(f.state().phase == freeze);
        CHECK(f.state().map == "ascent");
        CHECK(f.state().mapGeneration == 1);
        CHECK(f.room->setup_id() == "old");
        CHECK(f.players[0].movement.position.x == doctest::Approx(0));
    }
    SUBCASE("An unavailable server map resumes the old map immediately")
    {
        f.at(deadline);
        REQUIRE(f.room->request_map("invalid"));
        f.at(f.state().deadline);
        f.at(f.state().deadline);
        f.at(f.state().deadline);
        REQUIRE(f.state().phase == loading);
        f.at(f.tick + 1);
        CHECK(f.state().phase == freeze);
        CHECK(f.state().mapGeneration == 1);
        CHECK(f.room->setup_id() == "old");
    }
}

TEST_CASE("Duel pause offsets phase clocks and skips close after one scene")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("one")}));
    f.start();
    f.at(1);
    auto deadline = f.state().deadline;
    f.command(0, DuelControl::pause, 2);
    REQUIRE(f.state().phase == paused);
    f.at(40);
    CHECK(f.state().deadline == 0);
    f.command(1, DuelControl::resume, 41);
    CHECK(f.state().phase == paused);
    f.command(0, DuelControl::resume, 41);
    CHECK(f.state().phase == paused);
    CHECK(f.state().deadline == 41 + 384);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == freeze);
    CHECK(f.state().deadline == 41 + 384 + deadline - 2);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == fight);
    deadline = f.state().deadline;
    const auto fightPause = f.tick + 1;
    f.command(0, DuelControl::pause, fightPause);
    f.at(deadline + 15);
    CHECK(f.state().phase == paused);
    f.command(0, DuelControl::resume, f.tick);
    CHECK(f.state().phase == paused);
    CHECK(f.state().deadline == f.tick + 384);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == fight);
    CHECK(f.state().deadline == f.tick + deadline - fightPause);
    const auto previous = f.state();
    f.command(0, DuelControl::skip, f.tick + 1);
    f.at(f.tick + 1);
    CHECK(f.state().phase == fight);
    f.command(0, DuelControl::skip, f.tick + 1);
    CHECK(f.state().votes == 1);
    f.command(1, DuelControl::skip, f.tick + 1);
    f.at(f.tick + 1);
    REQUIRE(f.state().phase == result);
    CHECK(f.state().votes == 0);
    CHECK(f.state().score == std::array<std::uint32_t, 2>{});
    CHECK(f.state().result.reason == net::DuelEnd::skipped);
    CHECK(f.state().result.round == 1);
    f.command(0, DuelControl::skip, f.tick + 1);
    CHECK(f.state().votes == 0);
    f.at(f.state().deadline);
    REQUIRE(f.state().round == 2);
    f.room->duel_control(0, DuelControl::skip, previous, f.tick);
    CHECK(f.state().votes == 0);
    f.room->end_session();
    CHECK(f.state().phase == complete);
    f.at(f.tick + 400);
    CHECK(f.state().phase == complete);
}

TEST_CASE("D13 scene result records first shot, counter strafe and zone hits")
{
    using enum net::DuelPhase;
    Scenes f;
    f.rules->health = 1;
    f.rules->loadoutArmor["vandal"] = 0;
    REQUIRE(f.publish(1, {Scenes::scene("stats")}));
    f.start();
    f.at(1);
    for (std::size_t i = 0; i < f.moves.size(); ++i)
        f.moves[i].input.yaw = f.players[i].movement.position.z > 0 ? 0 : 32768;
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == fight);
    // Build forward speed, then hold the opposite key on the first shot.
    f.moves[0].input.moveAxes[0] = 127;
    for (int i = 0; i < 20; ++i) f.at(f.tick + 1);
    REQUIRE(std::hypot(f.players[0].movement.velocity.x, f.players[0].movement.velocity.z) > 1.0);
    f.moves[0].input.moveAxes[0] = -127;
    f.moves[0].input.shotCount = 1;
    f.at(f.tick + 1);
    REQUIRE(f.room->fire(f.moves[0], {}, f.room->hitboxes(f.players)) == f.moves[1].id);
    f.room->finish_tick();
    REQUIRE(f.state().phase == death);
    const auto& sceneResult = f.state().result;
    CHECK(sceneResult.reason == net::DuelEnd::elimination);
    CHECK(sceneResult.winner == 1);
    CHECK(sceneResult.shots[0].fired);
    CHECK(sceneResult.shots[0].hit);
    CHECK(sceneResult.shots[0].counterStrafe);
    CHECK_FALSE(sceneResult.shots[1].fired);
    CHECK(sceneResult.shots[0].zoneHits[0] + sceneResult.shots[0].zoneHits[1] +
          sceneResult.shots[0].zoneHits[2] == 1);
    CHECK(sceneResult.shots[1].zoneHits[0] + sceneResult.shots[1].zoneHits[1] +
          sceneResult.shots[1].zoneHits[2] == 0);
    CHECK(sceneResult.damage[0] > 0);
    CHECK(sceneResult.reaction[0] != net::missingReaction);

    Scenes miss;
    miss.rules->health = 1;
    miss.rules->loadoutArmor["vandal"] = 0;
    REQUIRE(miss.publish(1, {Scenes::scene("miss")}));
    miss.start();
    miss.at(1);
    for (std::size_t i = 0; i < miss.moves.size(); ++i)
        miss.moves[i].input.yaw = miss.players[i].movement.position.z > 0 ? 16384 : 49152;
    miss.at(miss.state().deadline);
    REQUIRE(miss.state().phase == fight);
    miss.moves[0].input.shotCount = 1;
    miss.at(miss.tick + 1);
    CHECK(miss.room->fire(miss.moves[0], {}, miss.room->hitboxes(miss.players)) == 0);
    miss.room->finish_tick();
    REQUIRE(miss.state().phase == fight);
    for (std::size_t i = 0; i < miss.moves.size(); ++i)
        miss.moves[i].input.yaw = miss.players[i].movement.position.z > 0 ? 0 : 32768;
    bool lethal = false;
    for (int i = 0; i < 40 && !lethal; ++i) {
        miss.at(miss.tick + 1);
        miss.moves[0].input.shotCount = 1;
        lethal = miss.room->fire(miss.moves[0], {}, miss.room->hitboxes(miss.players)) != 0;
        miss.room->finish_tick();
    }
    REQUIRE(lethal);
    CHECK(miss.state().result.shots[0].fired);
    CHECK_FALSE(miss.state().result.shots[0].hit);
    CHECK(miss.state().result.reaction[0] == net::missingReaction);
    CHECK(miss.state().result.shots[0].zoneHits[0] + miss.state().result.shots[0].zoneHits[1] +
          miss.state().result.shots[0].zoneHits[2] == 1);
}

TEST_CASE("Duel flags record one reason per seat and scene for the website")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    using net::DuelFlagReason;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("one"), Scenes::scene("two")}));
    f.start();
    f.at(1);
    REQUIRE(f.state().phase == freeze);
    const auto first = f.room->setup_id();
    f.command(0, DuelControl::flagStuck, 2);
    auto flags = f.room->take_flags();
    REQUIRE(flags.size() == 1);
    CHECK(flags[0].seat == 0);
    CHECK(flags[0].reason == DuelFlagReason::stuckSpawn);
    CHECK(flags[0].round == 1);
    CHECK(flags[0].tick == 2);
    CHECK(flags[0].scene == first);
    CHECK(f.state().flags == 1);
    f.command(0, DuelControl::flagSeen, 3);
    CHECK(f.room->take_flags().empty());
    CHECK(f.state().flags == 1);
    f.command(1, DuelControl::flagAngle, 4);
    flags = f.room->take_flags();
    REQUIRE(flags.size() == 1);
    CHECK(flags[0].seat == 1);
    CHECK(flags[0].reason == DuelFlagReason::unfairAngle);
    CHECK(f.state().flags == 3);
    f.at(f.state().deadline);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == result);
    f.command(0, DuelControl::flagOther, f.tick + 1);
    CHECK(f.room->take_flags().empty());
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == freeze);
    CHECK(f.state().round == 2);
    CHECK(f.state().flags == 0);
    const auto second = f.room->setup_id();
    f.command(1, DuelControl::flagOther, f.tick + 1);
    flags = f.room->take_flags();
    REQUIRE(flags.size() == 1);
    CHECK(flags[0].reason == DuelFlagReason::other);
    CHECK(flags[0].scene == second);
    CHECK(flags[0].round == 2);
}

TEST_CASE("A pause during death keeps the 256 tick gap between death and next freeze")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("death")}));
    f.start("ascent");
    f.at(1);
    REQUIRE(f.state().phase == loading);
    f.command(1, DuelControl::mapReady, 2);
    f.at(2);
    f.command(0, DuelControl::mapReady, 3);
    f.at(3);
    REQUIRE(f.state().phase == freeze);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == fight);

    const std::size_t shooter = f.players[0].movement.position.z > 0 ? 0 : 1;
    for (int attempt = 0; attempt < 300 && f.state().phase == fight; ++attempt) {
        f.at(f.tick + 1);
        if (f.state().phase != fight) break;
        f.moves[shooter].input.shotCount = 1;
        f.room->fire(f.moves[shooter], {}, f.room->hitboxes(f.players));
        f.moves[shooter].input.shotCount = 0;
        f.room->finish_tick();
    }
    REQUIRE(f.state().phase == death);
    const auto deathTick = f.state().deathTick;
    const auto nextFreeze = f.state().nextFreeze;
    CHECK(nextFreeze == deathTick + 256);

    const auto pauseAt = f.tick + 1;
    f.command(0, DuelControl::pause, pauseAt);
    REQUIRE(f.state().phase == paused);
    f.at(pauseAt + 20);
    CHECK(f.state().phase == paused);
    f.command(0, DuelControl::resume, pauseAt + 20);
    CHECK(f.state().phase == paused);
    f.at(pauseAt + 20 + 384);
    CHECK(f.state().phase == death);
    CHECK(f.state().deathTick == deathTick + 404);
    CHECK(f.state().nextFreeze == f.state().deathTick + 256);
    CHECK(f.state().nextFreeze == nextFreeze + 404);
    CHECK(f.state().deadline == deathTick + 154 + 404);

    f.at(f.state().deadline - 1);
    CHECK(f.state().phase == death);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == result);
    f.at(f.state().nextFreeze);
    REQUIRE(f.state().phase == freeze);
    CHECK(f.state().deathTick == 0);
}

TEST_CASE("Host change map control waits for the next draw and keeps session counters")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("old")}));
    auto next = std::make_shared<net::DuelSceneLists>();
    REQUIRE(next->publish(std::make_shared<net::DuelSceneList>(
        net::DuelSceneList{1, {Scenes::scene("new", 5)}})));
    f.start("ascent", [&](std::string_view map) -> std::optional<net::DuelMap> {
        if (map == "abyss") return net::DuelMap{f.map, next};
        return std::nullopt;
    });
    f.at(1);
    REQUIRE(f.state().phase == loading);
    f.command(1, DuelControl::mapReady, 2);
    f.at(2);
    f.command(0, DuelControl::mapReady, 3);
    f.at(3);
    REQUIRE(f.state().phase == freeze);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == fight);

    const auto round = f.state().round;
    const auto score = f.state().score;
    f.command(1, DuelControl::changeMap, f.tick, "abyss");
    f.command(0, DuelControl::changeMap, f.tick + 1, "abyss");
    f.command(0, DuelControl::skip, f.tick + 1);
    f.command(1, DuelControl::skip, f.tick + 1);
    f.at(f.tick + 1);
    REQUIRE(f.state().phase == result);
    CHECK(f.state().result.reason == net::DuelEnd::skipped);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == loading);
    CHECK(f.state().loadingMap == "abyss");

    f.command(1, DuelControl::mapReady, f.tick + 1);
    f.command(0, DuelControl::mapReady, f.tick + 1);
    f.at(f.tick + 1);
    REQUIRE(f.state().phase == freeze);
    CHECK(f.state().map == "abyss");
    CHECK(f.state().mapGeneration == 2);
    CHECK(f.state().round == round + 1);
    CHECK(f.state().score == score);
    CHECK(f.room->setup_id() == "new");
    CHECK(f.players[0].movement.position.x == doctest::Approx(5));
}

TEST_CASE("Host end session leaves a paused Duel, guests cannot end it")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("end")}));
    f.start("ascent");
    f.at(1);
    REQUIRE(f.state().phase == loading);
    f.command(1, DuelControl::mapReady, 2);
    f.at(2);
    f.command(0, DuelControl::mapReady, 3);
    f.at(3);
    REQUIRE(f.state().phase == freeze);
    f.command(0, DuelControl::pause, 4);
    REQUIRE(f.state().phase == paused);
    f.command(1, DuelControl::endSession, 5);
    CHECK(f.state().phase == paused);
    f.command(0, DuelControl::endSession, 5);
    CHECK(f.state().phase == complete);
    f.at(200);
    CHECK(f.state().phase == complete);
}

TEST_CASE("Host end session works while the first map is loading")
{
    using enum net::DuelPhase;
    using net::DuelControl;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("load-end")}));
    f.start("ascent");
    f.at(1);
    REQUIRE(f.state().phase == loading);
    f.command(1, DuelControl::endSession, 2);
    CHECK(f.state().phase == loading);
    f.command(0, DuelControl::endSession, 2);
    CHECK(f.state().phase == complete);
}

TEST_CASE("Duel scene revisions keep results pinned and take effect at the next draw")
{
    using enum net::DuelPhase;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("stable")}));
    f.start();
    f.at(1);
    CHECK(f.room->setup_id() == "stable");
    CHECK(f.players[0].movement.position.x == doctest::Approx(0));
    REQUIRE(f.publish(2, {Scenes::scene("stable", 6)}));
    CHECK_FALSE(f.publish(1, {Scenes::scene("stale")}));
    CHECK_FALSE(f.publish(3, {}));
    f.at(5);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == result);
    f.command(0, net::DuelControl::flag, f.tick + 1);
    CHECK(f.state().flags == 1);
    CHECK(f.room->setup_id() == "stable");
    CHECK(f.state().result.scene == "stable");
    CHECK(f.players[0].movement.position.x == doctest::Approx(0));
    f.at(f.state().deadline);
    CHECK(f.state().phase == freeze);
    CHECK(f.state().flags == 0);
    CHECK(f.players[0].movement.position.x == doctest::Approx(6));
    REQUIRE(f.publish(3, {Scenes::scene("replacement", 8)}));
    f.at(f.state().deadline);
    f.at(f.state().deadline);
    CHECK(f.state().result.scene == "stable");
    f.at(f.state().deadline);
    CHECK(f.room->setup_id() == "replacement");
    CHECK(f.players[0].movement.position.x == doctest::Approx(8));
}

TEST_CASE("Duel simultaneous lethal hits draw and retain both players through death and result")
{
    using enum net::DuelPhase;
    Scenes f;
    f.rules->health = 1;
    f.rules->loadoutArmor["vandal"] = 0;
    REQUIRE(f.publish(1, {Scenes::scene("trade")}));
    f.start();
    f.room->set_skins(0, {"reaver-vandal", "", ""});
    f.room->set_skins(1, {"prime-vandal", "", ""});
    f.at(1);
    for (std::size_t i = 0; i < f.moves.size(); ++i)
        f.moves[i].input.yaw = f.players[i].movement.position.z > 0 ? 0 : 32768;
    const auto fightTick = f.state().deadline;
    for (auto tick = fightTick; tick < fightTick + 200; ++tick) {
        f.at(tick);
        f.room->finish_tick();
    }
    f.at(fightTick + 200);
    const auto targets = f.room->hitboxes(f.players);
    REQUIRE(f.room->fire(f.moves[0], {}, targets) == 2);
    REQUIRE(f.room->fire(f.moves[1], {}, targets) == 1);
    f.room->finish_tick();
    REQUIRE(f.state().phase == death);
    const auto events = f.room->events();
    for (std::size_t i = 0; i < net::roomCapacity; ++i) {
        const auto kill = std::ranges::find_if(events, [i](const auto& event) {
            const auto* payload = std::get_if<net::KillEvent>(&event);
            return payload && payload->killer == i;
        });
        REQUIRE(kill != events.end());
        const auto& payload = std::get<net::KillEvent>(*kill);
        CHECK(payload.weapon == "vandal");
        CHECK(payload.skin == (i == 0 ? "reaver-vandal" : "prime-vandal"));
        CHECK(payload.health == 0);
        CHECK(payload.armor == 0);
    }
    CHECK(f.state().score == std::array<std::uint32_t, 2>{});
    CHECK(f.state().result.winner == 0);
    CHECK(f.state().result.reason == net::DuelEnd::elimination);
    const auto killed = f.state().deathTick;
    CHECK(killed == f.tick);
    CHECK(f.state().nextFreeze == killed + 256);
    for (std::size_t seat = 0; seat < f.moves.size(); ++seat) {
        net::Snapshot view{f.tick, f.players};
        f.room->personalize(view, seat);
        CHECK(view.players[0].id == 1);
        CHECK(view.players[1].id == 2);
        CHECK(view.players[0].weapon.health == 0);
        CHECK(view.players[1].weapon.health == 0);
    }
    f.command(0, net::DuelControl::pause, killed + 1);
    f.at(killed + 258);
    CHECK(f.state().phase == paused);
    f.command(0, net::DuelControl::resume, killed + 258);
    CHECK(f.state().phase == paused);
    f.at(killed + 258 + 384);
    CHECK(f.state().phase == death);
    CHECK(f.state().deathTick == killed + 257 + 384);
    const auto next = killed + 256 + 257 + 384;
    CHECK(f.state().nextFreeze == next);
    CHECK(f.state().nextFreeze - f.state().deathTick == 256);
    f.at(next - 1);
    REQUIRE(f.state().phase == result);
    net::Snapshot view{f.tick, f.players};
    f.room->personalize(view, 0);
    CHECK(view.players[0].id == 1);
    CHECK(view.players[1].id == 2);
    f.at(next);
    CHECK(f.state().phase == freeze);
}

TEST_CASE("D8 PvP keeps a corpse in snapshots until the respawn tick")
{
    Scenes f;
    f.rules->health = 1;
    f.rules->loadoutArmor["vandal"] = 0;
    f.map->spawns[0].position = {0, 0, 5};
    f.map->spawns[1].position = {0, 0, -5};
    f.room = net::make_pvp_simulation(f.map, f.movement, f.rules);
    for (net::Tick tick = 1; tick < 200; ++tick) {
        f.at(tick);
        f.room->finish_tick();
    }
    f.at(200);
    REQUIRE(f.room->fire(f.moves[0], {}, f.room->hitboxes(f.players)) == 2);
    f.room->finish_tick();
    REQUIRE(std::ranges::count_if(f.room->events(), [](const auto& event) {
        return std::holds_alternative<net::KillEvent>(event);
    }) == 1);
    f.moves[1].input.moveAxes[0] = 127;
    f.at(455);
    const auto targets = f.room->hitboxes(f.players);
    CHECK_FALSE(targets[1].pose);
    CHECK(f.room->fire(f.moves[1], {}, targets) == 0);
    f.room->finish_tick();
    CHECK(std::ranges::none_of(f.room->events(), [](const auto& event) {
        return std::holds_alternative<net::KillEvent>(event);
    }));
    net::Snapshot last{f.tick, f.players};
    f.room->personalize(last, 0);
    CHECK(last.players[1].id == 2);
    CHECK(last.players[1].weapon.health == 0);
    f.at(456);
    net::Snapshot respawn{f.tick, f.players};
    f.room->personalize(respawn, 1);
    CHECK(respawn.players[1].weapon.health == 100);
}

TEST_CASE("D8 last scene plays the death presentation before the summary")
{
    using enum net::DuelPhase;
    Scenes f;
    f.rules->health = 1;
    f.rules->loadoutArmor["vandal"] = 0;
    REQUIRE(f.publish(1, {Scenes::scene("last"), Scenes::scene("unused")}));
    f.start({}, {}, 1);
    f.at(1);
    f.moves[0].input.yaw = f.players[0].movement.position.z > 0 ? 0 : 32768;
    const auto fightTick = f.state().deadline;
    for (auto tick = fightTick; tick < fightTick + 200; ++tick) {
        f.at(tick);
        f.room->finish_tick();
    }
    f.at(fightTick + 200);
    REQUIRE(f.room->fire(f.moves[0], {}, f.room->hitboxes(f.players)) == 2);
    f.room->finish_tick();
    REQUIRE(f.state().phase == death);
    CHECK(f.state().score == std::array<std::uint32_t, 2>{1, 0});
    const auto killed = f.state().deathTick;
    CHECK(f.state().nextFreeze == killed + 256);
    f.at(killed + 153);
    CHECK(f.state().phase == death);
    f.at(killed + 154);
    REQUIRE(f.state().phase == result);
    for (std::size_t seat = 0; seat < f.moves.size(); ++seat) {
        net::Snapshot view{f.tick, f.players};
        f.room->personalize(view, seat);
        CHECK(view.players[0].id == 1);
        CHECK(view.players[1].id == 2);
    }
    f.at(killed + 255);
    REQUIRE(f.state().phase == result);
    for (std::size_t seat = 0; seat < f.moves.size(); ++seat) {
        net::Snapshot view{f.tick, f.players};
        f.room->personalize(view, seat);
        CHECK(view.players[0].id == 1);
        CHECK(view.players[1].id == 2);
    }
    f.at(killed + 256);
    CHECK(f.state().phase == complete);
    CHECK(f.state().result.winner == 1);
    CHECK(f.state().result.reason == net::DuelEnd::elimination);
}

TEST_CASE("Duel scene validation skips invalid capsules and awards environmental deaths")
{
    using enum net::DuelPhase;
    Scenes f;
    const auto path = std::filesystem::path(AV_TEST_SCRATCH) / "duel-kill-volume.json";
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << R"({
        "space":"studio-m", "walkSets":[], "killSets":["volume"],
        "sets":{"volume":{"prim":[0],"m":[1,0,0,0,0,1,0,0,0,0,1,0],"count":1,"tris":12}},
        "prims":[{"pos":[-1,-1,4,1,-1,4,1,1,4,-1,1,4,-1,-1,6,1,-1,6,1,1,6,-1,1,6],
        "idx":[0,1,2,0,2,3,4,6,5,4,7,6,0,4,5,0,5,1,3,2,6,3,6,7,0,3,7,0,7,4,1,5,6,1,6,2],
        "tris":12}]})";
    f.map->collision = sim::CollisionWorld::load(path, f.floor);
    std::filesystem::remove(path);
    REQUIRE(f.map->collision.in_kill_volume({0, 0, 5}));

    using Json = nlohmann::json;
    const auto entry = [](const char* id, std::array<double, 3> a, std::array<double, 3> b) {
        const auto side = [](const auto& p) {
            return Json{{"spawn", {{"area", {p, p}}, {"yaw", {0, 0}}}}};
        };
        return Json{{"id", id}, {"freezeSeconds", 0}, {"timeLimit", 3},
                    {"sides", {{"attacker", side(a)}, {"defender", side(b)}}}};
    };
    const Json doc{{"map", "test"}, {"revision", 2u}, {"setups", {
        entry("dead", {0, 0, 5}, {0, 0, -5}),
        entry("overlap", {3, 0, 5}, {3, 0, 5}),
        entry("floating", {4, 2, 5}, {4, 0, -5}),
        entry("valid", {3, 0, 5}, {3, 0, -5})}}};
    std::vector<std::string> skipped;
    const auto list = net::validate_duel_list(doc, "test", *f.map, f.movement,
        [&](std::string_view id, std::string_view) { skipped.emplace_back(id); });
    CHECK(list.revision == 2);
    CHECK(skipped == std::vector<std::string>{"dead", "overlap", "floating"});
    REQUIRE(list.scenes.size() == 1);
    CHECK(list.scenes.front().id == "valid");

    REQUIRE(f.publish(1, {Scenes::scene("environment")}));
    f.start({}, {}, 1);
    f.at(1);
    const auto victim = f.players[0].movement.position.z > 0 ? 0 : 1;
    f.at(f.state().deadline);
    f.room->finish_tick();
    REQUIRE(f.state().phase == death);
    CHECK(f.state().result.winner == 2 - victim);
    CHECK(f.state().score[1 - victim] == 1);
    const auto events = f.room->events();
    const auto kill = std::ranges::find_if(events, [](const auto& event) {
        return std::holds_alternative<net::KillEvent>(event);
    });
    REQUIRE(kill != events.end());
    CHECK(std::get<net::KillEvent>(*kill).weapon.empty());
    const auto next = f.state().nextFreeze;
    CHECK(next == f.state().deathTick + 256);
    REQUIRE(f.state().phase == death);
    f.at(next - 1);
    CHECK(f.state().phase == result);
    f.at(next);
    CHECK(f.state().phase == complete);
}

TEST_CASE("Duel scene list disk fallback uses cache when primary is absent or corrupt")
{
    Scenes f;
    const auto folder = std::filesystem::path(AV_TEST_SCRATCH) / "duel-disk-fallback";
    std::filesystem::create_directories(folder);
    const auto primary = folder / "test.json";
    const auto cache = folder / "test.cache.json";
    std::filesystem::remove(primary);
    std::filesystem::remove(cache);

    const nlohmann::json cachedDoc{
        {"map", "test"},
        {"revision", 4u},
        {"setups", {{
            {"id", "cached-scene"},
            {"freezeSeconds", 0},
            {"timeLimit", 3},
            {"sides", {
                {"attacker", {{"spawn", {{"area", {{-2, 0, 5}, {2, 0, 5}}}, {"yaw", {0, 0}}}}}},
                {"defender", {{"spawn", {{"area", {{-2, 0, -5}, {2, 0, -5}}}, {"yaw", {0, 0}}}}}}
            }}
        }}}
    };
    std::ofstream(cache) << cachedDoc.dump();

    std::vector<std::string> errors;
    auto lists = net::load_duel_scene_lists(folder, "test", false, *f.map, f.movement,
        [&](std::string_view, std::string_view) {},
        [&](std::string_view err) { errors.emplace_back(err); });
    REQUIRE(lists->latest());
    CHECK(lists->latest()->revision == 4);
    REQUIRE(lists->latest()->scenes.size() == 1);
    CHECK(lists->latest()->scenes.front().id == "cached-scene");
    CHECK(errors.empty());

    std::ofstream(primary) << "{not valid json";
    lists = net::load_duel_scene_lists(folder, "test", false, *f.map, f.movement,
        [&](std::string_view, std::string_view) {},
        [&](std::string_view err) { errors.emplace_back(err); });
    REQUIRE(lists->latest());
    CHECK(lists->latest()->revision == 4);
    CHECK(lists->latest()->scenes.front().id == "cached-scene");
    CHECK(errors.size() == 1);

    std::filesystem::remove(primary);
    std::filesystem::remove(cache);
    std::filesystem::remove(folder);
}

TEST_CASE("Duel spawns sample randomly inside the box instead of only 27 fixed points")
{
    Scenes f;
    const nlohmann::json doc{
        {"map", "test"},
        {"revision", 1u},
        {"setups", {{
            {"id", "box-scene"},
            {"freezeSeconds", 1},
            {"timeLimit", 1},
            {"sides", {
                {"attacker", {{"spawn", {{"area", {{-4, 0, 4}, {4, 0, 6}}}, {"yaw", {0, 0}}}}}},
                {"defender", {{"spawn", {{"area", {{-4, 0, -6}, {4, 0, -4}}}, {"yaw", {0, 0}}}}}}
            }}
        }}}
    };
    const auto list = net::validate_duel_list(doc, "test", *f.map, f.movement,
        [](std::string_view, std::string_view) {});
    REQUIRE(list.scenes.size() == 1);
    REQUIRE(f.publish(1, list.scenes));
    f.start();
    std::vector<double> xs;
    for (int round = 0; round < 6; ++round) {
        f.at(f.tick + 1);
        const auto pos = f.players[0].movement.position;
        CHECK(pos.x >= -4.0);
        CHECK(pos.x <= 4.0);
        xs.push_back(pos.x);
        f.at(f.state().deadline);
        f.at(f.state().deadline);
        f.at(f.state().deadline);
    }
    const bool anyNonGrid = std::ranges::any_of(xs, [](double x) {
        return std::abs(x - (-4.0)) > 1e-4 && std::abs(x) > 1e-4 && std::abs(x - 4.0) > 1e-4;
    });
    CHECK(anyNonGrid);
}

TEST_CASE("Duel deck draws 300 scenes on a 14-scene map with balanced sides, single-scene repeat and mid-cycle edits")
{
    using enum net::DuelPhase;
    Scenes f;
    std::vector<net::DuelSetup> fourteen;
    for (int i = 0; i < 14; ++i) fourteen.push_back(Scenes::scene("scene-" + std::to_string(i)));
    REQUIRE(f.publish(1, fourteen));
    f.start();

    std::vector<std::string> drawn;
    std::array<int, 2> attackerCounts{};
    std::string previousId;
    for (int round = 0; round < 300; ++round) {
        f.at(f.tick + 1);
        // Only the first scene holds a freeze; later scenes may already be fighting.
        const auto phase = f.state().phase;
        REQUIRE((phase == freeze || (round > 0 && phase == fight)));
        net::Snapshot view{f.tick, f.players};
        f.room->personalize(view, 0);
        const std::size_t attacker = view.duel->attacker ? 0 : 1;
        ++attackerCounts[attacker];
        CHECK(std::abs(attackerCounts[0] - attackerCounts[1]) <= 1);

        const std::string currentId(f.room->setup_id());
        if (!previousId.empty()) CHECK(currentId != previousId);
        previousId = currentId;
        drawn.push_back(currentId);

        if (phase == freeze) f.at(f.state().deadline);
        f.at(f.state().deadline);
        REQUIRE(f.state().phase == result);
        f.at(f.state().deadline);
    }
    REQUIRE(drawn.size() == 300);
    for (std::size_t cycle = 0; cycle + 14 <= drawn.size(); cycle += 14) {
        std::set<std::string> seen(drawn.begin() + cycle, drawn.begin() + cycle + 14);
        CHECK(seen.size() == 14);
    }
    const std::size_t fullCyclesEnd = (drawn.size() / 14) * 14;
    std::set<std::string> tail(drawn.begin() + fullCyclesEnd, drawn.end());
    CHECK(tail.size() == drawn.size() - fullCyclesEnd);
    for (const auto& id : tail) {
        CHECK(std::ranges::any_of(fourteen, [&](const auto& scene) { return scene.id == id; }));
    }

    SUBCASE("Single-scene map repeats cleanly")
    {
        Scenes single;
        REQUIRE(single.publish(1, {Scenes::scene("only")}));
        single.start();
        for (int round = 0; round < 5; ++round) {
            single.at(single.tick + 1);
            CHECK(single.room->setup_id() == "only");
            single.at(single.state().deadline);
            single.at(single.state().deadline);
            single.at(single.state().deadline);
        }
    }

    SUBCASE("Mid-cycle edit by stable website ID adds new scenes and drops deleted ones")
    {
        Scenes edited;
        std::vector<net::DuelSetup> initial;
        for (int i = 0; i < 6; ++i) initial.push_back(Scenes::scene("id-" + std::to_string(i)));
        REQUIRE(edited.publish(1, initial));
        edited.start();

        // Only the first scene has a freeze, so step phase by phase until the result.
        const auto to_result = [&] {
            for (int guard = 0; guard < 4 && edited.state().phase != net::DuelPhase::result; ++guard) {
                edited.at(std::max(edited.state().deadline, edited.tick + 1));
            }
            REQUIRE(edited.state().phase == net::DuelPhase::result);
        };
        std::vector<std::string> cycle;
        for (int i = 0; i < 3; ++i) {
            edited.at(edited.tick + 1);
            cycle.emplace_back(edited.room->setup_id());
            to_result();
            if (i < 2) edited.at(edited.state().deadline);
        }
        // Delete one remaining scene, keep the rest, and add a brand-new scene mid-cycle.
        std::vector<net::DuelSetup> updated;
        std::string removed;
        for (const auto& setup : initial) {
            if (removed.empty() && std::ranges::find(cycle, setup.id) == cycle.end()) {
                removed = setup.id;
                continue;
            }
            updated.push_back(setup);
        }
        REQUIRE_FALSE(removed.empty());
        updated.push_back(Scenes::scene("id-added"));
        REQUIRE(edited.publish(2, updated));

        for (int i = 0; i < 3; ++i) {
            edited.at(edited.state().deadline);
            const std::string id(edited.room->setup_id());
            CHECK(id != removed);
            cycle.push_back(id);
            to_result();
        }
        CHECK(std::ranges::find(cycle, "id-added") != cycle.end());
        CHECK(std::ranges::find(cycle, removed) == cycle.end());
    }

    SUBCASE("Moved scene uses updated spawn coordinates and empty revision keeps last valid list")
    {
        Scenes moved;
        REQUIRE(moved.publish(1, {Scenes::scene("moved", 0.0)}));
        moved.start();
        moved.at(moved.tick + 1);
        REQUIRE(moved.state().phase == freeze);
        CHECK(moved.players[0].movement.position.x == doctest::Approx(0.0));
        CHECK(moved.players[1].movement.position.x == doctest::Approx(0.0));

        REQUIRE(moved.publish(2, {Scenes::scene("moved", 8.0)}));
        CHECK_FALSE(moved.publish(3, {}));

        moved.at(moved.state().deadline);
        moved.at(moved.state().deadline);
        moved.at(moved.state().deadline);
        REQUIRE(moved.state().phase == freeze);
        CHECK(moved.room->setup_id() == "moved");
        CHECK(moved.players[0].movement.position.x == doctest::Approx(8.0));
        CHECK(moved.players[1].movement.position.x == doctest::Approx(8.0));
    }
}

TEST_CASE("Duel solo room skip commits on player vote and session length counts draws and skips")
{
    using enum net::DuelPhase;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("a"), Scenes::scene("b")}));
    f.start({}, {}, 2);
    f.room->set_solo(true);
    f.at(1);
    REQUIRE(f.state().phase == freeze);
    CHECK(f.state().sceneLimit == 2);
    f.command(0, net::DuelControl::skip, 2);
    f.at(2);
    REQUIRE(f.state().phase == result);
    CHECK(f.state().result.reason == net::DuelEnd::skipped);
    CHECK(f.state().round == 1);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == freeze);
    CHECK(f.state().round == 2);
    f.at(f.state().deadline);
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == result);
    CHECK(f.state().result.reason == net::DuelEnd::timeout);
    f.at(f.state().deadline);
    CHECK(f.state().phase == complete);
}

TEST_CASE("Duel snapshot preserves 32-bit score fields and sceneLimit")
{
    net::Snapshot original;
    original.tick = 42;
    auto& duel = original.duel.emplace();
    duel.phase = net::DuelPhase::fight;
    duel.round = 37;
    duel.sceneLimit = 100;
    duel.score = {70000u, 123456u};
    duel.map = "ascent";
    net::SnapshotHistory history;
    const auto encoded = net::encode_snapshot(original, 0, history, 0, {});
    net::Reader reader(encoded);
    const auto decoded = net::decode_snapshot(reader, history);
    REQUIRE(decoded);
    REQUIRE(decoded->duel);
    CHECK(decoded->duel->round == 37);
    CHECK(decoded->duel->sceneLimit == 100);
    CHECK(decoded->duel->score == std::array<std::uint32_t, 2>{70000u, 123456u});
}

TEST_CASE("Duel per-viewer sight check checks cone, range, glass, sample points and linger")
{
    const auto rules = net::network_movement_rules();
    // Wall blocking eye-level and chest-level, leaving feet visible (gap at bottom).
    const std::vector<sim::ProjectileTriangle> gapWall{
        {{{ {-2, 1.2, -2}, {2, 1.2, -2}, {2, 2.2, -2} }}, sim::ShotSurface::impenetrable},
        {{{ {-2, 1.2, -2}, {2, 2.2, -2}, {-2, 2.2, -2} }}, sim::ShotSurface::impenetrable},
    };
    const sim::ProjectileWorld gapWorld(gapWall);
    sim::PlayerState viewer{{0, 0, 0}, {}, {0, 0}, 0, true};
    sim::PlayerState target{{0, 0, -5}, {}, {std::numbers::pi, 0}, 0, true};
    CHECK(net::duel_can_see(&gapWorld, rules, viewer, target));

    // Solid wall blocking head, chest, and feet.
    const std::vector<sim::ProjectileTriangle> solidWall{
        {{{ {-2, 0.0, -2}, {2, 0.0, -2}, {2, 2.5, -2} }}, sim::ShotSurface::impenetrable},
        {{{ {-2, 0.0, -2}, {2, 2.5, -2}, {-2, 2.5, -2} }}, sim::ShotSurface::impenetrable},
    };
    const sim::ProjectileWorld solidWorld(solidWall);
    CHECK_FALSE(net::duel_can_see(&solidWorld, rules, viewer, target));

    // Glass wall allows sight.
    const std::vector<sim::ProjectileTriangle> glassWall{
        {{{ {-2, 0.0, -2}, {2, 0.0, -2}, {2, 2.5, -2} }}, sim::ShotSurface::glass},
        {{{ {-2, 0.0, -2}, {2, 2.5, -2}, {-2, 2.5, -2} }}, sim::ShotSurface::glass},
    };
    const sim::ProjectileWorld glassWorld(glassWall);
    CHECK(net::duel_can_see(&glassWorld, rules, viewer, target));

    // Outside vision cone.
    sim::PlayerState behind{{0, 0, 5}, {}, {0, 0}, 0, true};
    CHECK_FALSE(net::duel_can_see(&glassWorld, rules, viewer, behind));

    // Outside range.
    sim::PlayerState farTarget{{0, 0, -95}, {}, {0, 0}, 0, true};
    CHECK_FALSE(net::duel_can_see(&glassWorld, rules, viewer, farTarget));

    // Linger time keeps target visible for lingerTicks after losing LOS.
    net::SightTracker tracker;
    CHECK_FALSE(tracker.update(10, false, 4));
    CHECK(tracker.update(11, true, 4));
    CHECK(tracker.update(15, false, 4));
    CHECK_FALSE(tracker.update(16, false, 4));
}

TEST_CASE("Duel scene start pulse picks one random offset per seat and scene")
{
    const std::filesystem::path data = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data";
    const auto rules = std::make_shared<net::DuelRules>(data / "rulesets");
    const auto movement = net::network_movement_rules();
    const auto map = std::make_shared<net::MovementMap>();
    auto setups = std::make_shared<std::vector<net::DuelSetup>>();
    setups->push_back({"pulse",
        {{{ {0, 0, 5}, {0, 0, 5}, 0, 0, {0, 0, 5} },
          { {0, 0, -5}, {0, 0, -5}, std::numbers::pi, std::numbers::pi, {0, 0, -5} }}},
        4, 10, 1});
    auto room = net::make_duel_simulation(map, movement, rules, setups, 77);
    std::array<net::PlayerMove, 2> moves{{{1, {}}, {2, {}}}};
    const auto p1 = room->step(1, moves);
    net::Snapshot s1a{1, p1}, s1b{1, p1};
    room->personalize(s1a, 0);
    room->personalize(s1b, 1);
    const auto p2 = room->step(2, moves);
    net::Snapshot s2a{2, p2};
    room->personalize(s2a, 0);
    REQUIRE(s1a.duel);
    REQUIRE(s1b.duel);
    REQUIRE(s2a.duel);
    // Repeated packets for the same seat and scene carry the exact same pulse offset.
    CHECK(s2a.duel->enemyPulse == s1a.duel->enemyPulse);
    // Rough circle center stays within 4.5 m of enemy spawn for seat 0.
    const double dx = s1a.duel->enemyPulse[0] / 1000.0 - p1[1].movement.position.x;
    const double dz = s1a.duel->enemyPulse[1] / 1000.0 - p1[1].movement.position.z;
    CHECK(std::hypot(dx, dz) <= 4.51);
}

namespace {

std::filesystem::path duel_upstream_dir(const std::filesystem::path& root)
{
    if (const char* env = std::getenv("AIMVAL_UPSTREAM"); env && *env) {
        return std::filesystem::path(env);
    }
    return root / ".upstream/open-aim";
}

double round2(double v)
{
    return std::round(v * 100.0) / 100.0;
}

sim::Vec3 side_center(const nlohmann::ordered_json& side)
{
    const auto& area = side.at("spawn").at("area");
    return {
        0.5 * (area[0][0].get<double>() + area[1][0].get<double>()),
        0.5 * (area[0][1].get<double>() + area[1][1].get<double>()),
        0.5 * (area[0][2].get<double>() + area[1][2].get<double>()),
    };
}

bool check_area_spawns(const sim::Vec3& low, const sim::Vec3& high,
                       const net::MovementMap& map, const sim::Capsule& capsule,
                       std::vector<sim::Vec3>& checked, double maxFloorDiff = 0.16)
{
    checked.clear();
    const sim::Vec3 lift(0, capsule.halfHeight, 0);
    const auto center = (low + high) * 0.5;
    const auto positions = [&](int axis) {
        return std::array{low[axis], center[axis], high[axis]};
    };
    for (const auto x : positions(0)) {
        for (const auto y : positions(1)) {
            for (const auto z : positions(2)) {
                const sim::Vec3 feet{x, y, z};
                const auto landed = map.collision.move(feet + lift, {}, capsule, true);
                const auto stand = landed.center - lift;
                if (!landed.grounded || landed.hitWall || std::abs(stand.y - feet.y) > maxFloorDiff
                    || map.collision.in_kill_volume(feet)
                    || map.collision.in_kill_volume(stand)) {
                    return false;
                }
                if (std::ranges::find(checked, stand) == checked.end()) {
                    checked.push_back(stand);
                }
            }
        }
    }
    return true;
}

bool capsules_clear(const std::vector<sim::Vec3>& a, const std::vector<sim::Vec3>& b,
                    const sim::Capsule& capsule)
{
    for (const auto& first : a) {
        for (const auto& second : b) {
            const auto delta = first - second;
            const auto vertical = std::max(0.0, std::abs(delta.y)
                - 2 * (capsule.halfHeight - capsule.radius));
            if (std::hypot(delta.x, delta.z, vertical) < 2 * capsule.radius) {
                return false;
            }
        }
    }
    return true;
}

bool area_los_blocked(const sim::ProjectileWorld& world, const sim::MovementRules& rules,
                      const sim::Vec3& lowA, const sim::Vec3& highA,
                      const sim::Vec3& lowB, const sim::Vec3& highB)
{
    const auto eyeAt = [&](double x, double y, double z) {
        sim::PlayerState p;
        p.position = {x, y, z};
        return rules.interpolate(p, p, 1).eye;
    };
    const double ay = 0.5 * (lowA.y + highA.y);
    const double by = 0.5 * (lowB.y + highB.y);
    std::array<sim::Vec3, 9> ptsA, ptsB;
    int idx = 0;
    for (int i = 0; i < 3; ++i) {
        const double tx = i * 0.5;
        for (int j = 0; j < 3; ++j) {
            const double tz = j * 0.5;
            ptsA[idx] = eyeAt(lowA.x + (highA.x - lowA.x) * tx, ay,
                              lowA.z + (highA.z - lowA.z) * tz);
            ptsB[idx] = eyeAt(lowB.x + (highB.x - lowB.x) * tx, by,
                              lowB.z + (highB.z - lowB.z) * tz);
            ++idx;
        }
    }
    for (const auto& ea : ptsA) {
        for (const auto& eb : ptsB) {
            if (net::duel_visible(world, ea, eb)) return false;
        }
    }
    return true;
}

std::optional<double> probe_floor_y(const net::MovementMap& map, const sim::Capsule& capsule,
                                    double x, double approxY, double z, double maxDeltaY)
{
    const sim::Vec3 lift(0, capsule.halfHeight, 0);
    for (const double dy : {0.0, 0.3, -0.3, 0.6, -0.6, 0.9, -0.9}) {
        const auto res = map.collision.move(
            {x, approxY + dy + lift.y, z}, {}, capsule, true);
        if (res.grounded && !res.hitWall) {
            const double sy = res.center.y - lift.y;
            if (std::abs(sy - approxY) <= maxDeltaY
                && !map.collision.in_kill_volume({x, sy, z})) {
                return sy;
            }
        }
    }
    return std::nullopt;
}

struct Offset2D {
    double dx, dz, r;
};

std::vector<Offset2D> search_offsets(double maxRadius, double step)
{
    std::vector<Offset2D> out;
    const int n = static_cast<int>(std::ceil(maxRadius / step));
    for (int ix = -n; ix <= n; ++ix) {
        for (int iz = -n; iz <= n; ++iz) {
            const double dx = ix * step;
            const double dz = iz * step;
            const double r = std::hypot(dx, dz);
            if (r <= maxRadius + 1e-9) {
                out.push_back({dx, dz, r});
            }
        }
    }
    std::ranges::sort(out, [](const Offset2D& a, const Offset2D& b) {
        return a.r < b.r;
    });
    return out;
}

bool move_side_to_valid(nlohmann::ordered_json& sideJson, const sim::Vec3& otherCenter,
                        const std::vector<sim::Vec3>& otherChecked,
                        const sim::Vec3& otherLow, const sim::Vec3& otherHigh,
                        double origDist2D,
                        const net::MovementMap& map, const sim::MovementRules& rules,
                        const std::vector<Offset2D>& offsets, bool verbose = false)
{
    const auto& capsule = rules.capsule();
    const auto& area = sideJson.at("spawn").at("area");
    const sim::Vec3 origLow{area[0][0].get<double>(), area[0][1].get<double>(), area[0][2].get<double>()};
    const sim::Vec3 origHigh{area[1][0].get<double>(), area[1][1].get<double>(), area[1][2].get<double>()};
    const sim::Vec3 orig = (origLow + origHigh) * 0.5;
    const double origHx = std::max(0.15, 0.5 * (origHigh.x - origLow.x));
    const double origHz = std::max(0.15, 0.5 * (origHigh.z - origLow.z));
    const double hy = 0.02;

    std::vector<std::pair<double, double>> halfSizes;
    halfSizes.emplace_back(origHx, origHz);
    for (double h = std::min(origHx, origHz) - 0.06; h >= 0.149; h -= 0.06) {
        halfSizes.emplace_back(h, h);
    }
    if (halfSizes.back().first > 0.151) {
        halfSizes.emplace_back(0.15, 0.15);
    }

    int nDist = 0, nFloor = 0, nSpawn = 0, nCap = 0, nLos = 0, nPeek = 0;
    std::vector<sim::Vec3> checked;
    const auto hasFastPeek = [&](const sim::Vec3& fromLow, const sim::Vec3& fromHigh,
                                 const sim::Vec3& toLow, const sim::Vec3& toHigh) {
        const sim::Vec3 from = (fromLow + fromHigh) * 0.5;
        const sim::Vec3 to = (toLow + toHigh) * 0.5;
        const auto eyeAt = [&](const sim::Vec3& feet) {
            sim::PlayerState p;
            p.position = feet;
            return rules.interpolate(p, p, 1).eye;
        };
        const sim::Vec3 targetEye = eyeAt(to);
        const sim::Vec3 lift(0, capsule.halfHeight, 0);
        for (int i = 0; i < 8; ++i) {
            const double yaw = i * 2.0 * std::numbers::pi / 8.0;
            const sim::Vec3 step(std::cos(yaw) * capsule.radius, 0, std::sin(yaw) * capsule.radius);
            auto p = from;
            for (double d = capsule.radius; d <= 5.0; d += capsule.radius) {
                const auto moved = map.collision.move(p + lift, step, capsule, true);
                if (!moved.grounded || moved.hitWall
                    || map.collision.in_kill_volume(moved.center - lift)) {
                    break;
                }
                p = moved.center - lift;
                if (net::duel_visible(map.projectiles, eyeAt(p), targetEye)) {
                    return true;
                }
            }
        }
        return false;
    };

    for (const double maxDeltaY : {0.15, 0.35, 0.60}) {
        for (const auto& off : offsets) {
            const double cx = round2(orig.x + off.dx);
            const double cz = round2(orig.z + off.dz);
            const double dist2D = std::hypot(cx - otherCenter.x, cz - otherCenter.z);
            if (dist2D < origDist2D * 0.9 || dist2D > origDist2D * 1.1
                || dist2D < 8.0 || dist2D > 45.0) {
                ++nDist;
                continue;
            }

            const auto floorY = probe_floor_y(map, capsule, cx, orig.y, cz, maxDeltaY);
            if (!floorY) {
                ++nFloor;
                continue;
            }
            const double cy = round2(*floorY);
            for (const auto& [hx, hz] : halfSizes) {
                const sim::Vec3 low{round2(cx - hx), round2(cy - hy), round2(cz - hz)};
                const sim::Vec3 high{round2(cx + hx), round2(cy + hy), round2(cz + hz)};
                if (!check_area_spawns(low, high, map, capsule, checked, 0.10)) {
                    ++nSpawn;
                    continue;
                }
                if (!otherChecked.empty() && !capsules_clear(checked, otherChecked, capsule)) {
                    ++nCap;
                    continue;
                }
                if (!area_los_blocked(map.projectiles, rules, low, high, otherLow, otherHigh)) {
                    ++nLos;
                    continue;
                }
                if (nPeek < 200 && (!hasFastPeek(low, high, otherLow, otherHigh)
                                    || !hasFastPeek(otherLow, otherHigh, low, high))) {
                    ++nPeek;
                    continue;
                }

                sideJson["spawn"]["area"] = {
                    {low.x, low.y, low.z},
                    {high.x, high.y, high.z}
                };
                return true;
            }
        }
    }
    if (verbose) {
        std::cout << "  diag: orig=(" << orig.x << "," << orig.y << "," << orig.z
                  << ") origDist=" << origDist2D
                  << " rejDist=" << nDist << " rejFloor=" << nFloor
                  << " rejSpawn=" << nSpawn << " rejCap=" << nCap << " rejLos=" << nLos << '\n';
    }
    return false;
}

} // namespace

int check_duel_drafts_cli(std::string_view mapFilter)
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto upstream = duel_upstream_dir(root);
    const auto rules = net::network_movement_rules();
    int total = 0;
    int passed = 0;
    int failed = 0;
    for (const auto id : net::duel_map_ids()) {
        if (!mapFilter.empty() && id != mapFilter) continue;
        const auto draftFile = root / "data/duels" / (std::string(id) + ".draft.json");
        const auto doc = read_json(draftFile);
        const auto& setups = doc.at("setups");
        total += static_cast<int>(setups.size());
        std::map<std::string, std::size_t, std::less<>> indexById;
        for (std::size_t i = 0; i < setups.size(); ++i) {
            if (setups[i].contains("id") && setups[i]["id"].is_string()) {
                indexById.emplace(setups[i]["id"].get<std::string>(), i);
            }
        }
        const auto assets = net::map_assets(id);
        if (!assets) {
            std::cerr << "Missing map_assets for " << id << '\n';
            return 2;
        }
        const auto movement = net::load_movement_map(upstream, *assets, true);
        const auto list = net::validate_duel_list(doc, id, movement, rules,
            [&](std::string_view sceneId, std::string_view reason) {
                const auto it = indexById.find(sceneId);
                const std::string idx = it != indexById.end() ? std::to_string(it->second) : "?";
                std::cout << id << " [" << idx << "] " << sceneId << ": " << reason << '\n';
                ++failed;
            });
        passed += static_cast<int>(list.scenes.size());
    }
    std::cout << "Draft scenes passed: " << passed << " / " << total << '\n';
    return failed == 0 ? 0 : 1;
}

int fix_duel_drafts_cli(std::string_view mapFilter)
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto upstream = duel_upstream_dir(root);
    const auto rules = net::network_movement_rules();
    const auto& capsule = rules.capsule();
    const auto offsets = search_offsets(6.0, 0.2);
    int fixedCount = 0;
    int unfixedCount = 0;

    for (const auto id : net::duel_map_ids()) {
        if (!mapFilter.empty() && id != mapFilter) continue;
        const auto draftFile = root / "data/duels" / (std::string(id) + ".draft.json");
        nlohmann::ordered_json doc;
        {
            std::ifstream in(draftFile, std::ios::binary);
            in >> doc;
        }
        auto& setups = doc.at("setups");
        const auto assets = net::map_assets(id);
        if (!assets) return 2;
        const auto movement = net::load_movement_map(upstream, *assets, true);

        bool modified = false;
        for (std::size_t idx = 0; idx < setups.size(); ++idx) {
            auto& entry = setups[idx];
            const std::string sceneId = entry.at("id").get<std::string>();
            auto& att = entry.at("sides").at("attacker");
            auto& def = entry.at("sides").at("defender");
            const auto& attArea = att.at("spawn").at("area");
            const auto& defArea = def.at("spawn").at("area");
            const sim::Vec3 attLow{attArea[0][0].get<double>(), attArea[0][1].get<double>(), attArea[0][2].get<double>()};
            const sim::Vec3 attHigh{attArea[1][0].get<double>(), attArea[1][1].get<double>(), attArea[1][2].get<double>()};
            const sim::Vec3 defLow{defArea[0][0].get<double>(), defArea[0][1].get<double>(), defArea[0][2].get<double>()};
            const sim::Vec3 defHigh{defArea[1][0].get<double>(), defArea[1][1].get<double>(), defArea[1][2].get<double>()};

            std::vector<sim::Vec3> attChecked, defChecked;
            bool attOk = check_area_spawns(attLow, attHigh, movement, capsule, attChecked);
            bool defOk = check_area_spawns(defLow, defHigh, movement, capsule, defChecked);
            if (attOk && defOk && capsules_clear(attChecked, defChecked, capsule)) {
                continue;
            }

            const sim::Vec3 origAtt = (attLow + attHigh) * 0.5;
            const sim::Vec3 origDef = (defLow + defHigh) * 0.5;
            const double origDist2D = std::hypot(origAtt.x - origDef.x, origAtt.z - origDef.z);

            bool ok = true;
            if (!attOk) {
                if (!move_side_to_valid(att, origDef, defChecked, defLow, defHigh, origDist2D,
                                       movement, rules, offsets, true)) {
                    ok = false;
                }
            }
            const auto& curAttArea = att.at("spawn").at("area");
            const sim::Vec3 curAttLow{curAttArea[0][0].get<double>(), curAttArea[0][1].get<double>(), curAttArea[0][2].get<double>()};
            const sim::Vec3 curAttHigh{curAttArea[1][0].get<double>(), curAttArea[1][1].get<double>(), curAttArea[1][2].get<double>()};
            const sim::Vec3 curAttCenter = (curAttLow + curAttHigh) * 0.5;
            check_area_spawns(curAttLow, curAttHigh, movement, capsule, attChecked);

            if (!defOk) {
                if (!move_side_to_valid(def, curAttCenter, attChecked, curAttLow, curAttHigh,
                                       origDist2D, movement, rules, offsets, true)) {
                    ok = false;
                }
            }
            if (ok) {
                modified = true;
                ++fixedCount;
                std::cout << "FIXED " << id << " [" << idx << "] " << sceneId
                          << " (attOk=" << attOk << " defOk=" << defOk << ")\n";
            } else {
                ++unfixedCount;
                std::cout << "UNFIXED " << id << " [" << idx << "] " << sceneId
                          << " (attOk=" << attOk << " defOk=" << defOk << ")\n";
            }
        }
        if (modified) {
            std::ofstream out(draftFile, std::ios::binary);
            out << doc.dump(2) << '\n';
        }
    }
    std::cout << "Summary: fixed=" << fixedCount << " unfixed=" << unfixedCount << '\n';
    return unfixedCount == 0 ? 0 : 1;
}

TEST_CASE("All 143 draft duel scenes pass C++ spawn validation")
{
    const auto root = std::filesystem::path(AV_TEST_SOURCE_ROOT);
    const auto upstream = duel_upstream_dir(root);
    if (!std::filesystem::exists(upstream / ".git")) {
        MESSAGE("Skipping draft duel spawn validation: upstream not present at ", upstream);
        return;
    }
    const auto rules = net::network_movement_rules();
    const std::set<std::string, std::less<>> allowlist{};
    int total = 0;
    int passed = 0;
    std::vector<std::string> failures;
    for (const auto id : net::duel_map_ids()) {
        const auto draftFile = root / "data/duels" / (std::string(id) + ".draft.json");
        const auto doc = read_json(draftFile);
        const auto& setups = doc.at("setups");
        total += static_cast<int>(setups.size());
        std::map<std::string, std::size_t, std::less<>> indexById;
        for (std::size_t i = 0; i < setups.size(); ++i) {
            if (setups[i].contains("id") && setups[i]["id"].is_string()) {
                indexById.emplace(setups[i]["id"].get<std::string>(), i);
            }
        }
        const auto assets = net::map_assets(id);
        REQUIRE(assets);
        const auto movement = net::load_movement_map(upstream, *assets, true);
        const auto list = net::validate_duel_list(doc, id, movement, rules,
            [&](std::string_view sceneId, std::string_view reason) {
                const auto it = indexById.find(sceneId);
                const std::string idx = it != indexById.end() ? std::to_string(it->second) : "?";
                const std::string key = std::string(id) + ":" + std::string(sceneId);
                const std::string msg = std::string(id) + " [" + idx + "] "
                    + std::string(sceneId) + ": " + std::string(reason);
                MESSAGE("Invalid draft scene ", msg);
                if (!allowlist.contains(key)) {
                    failures.push_back(msg);
                }
            });
        passed += static_cast<int>(list.scenes.size());
    }
    MESSAGE("Draft scenes passed: ", passed, " / ", total);
    CHECK(total == 143);
    CHECK(failures.empty());
    CHECK(passed == total);
}

TEST_CASE("Duel survivor keeps moving through death and result until next freeze")
{
    using enum net::DuelPhase;
    Scenes f;
    REQUIRE(f.publish(1, {Scenes::scene("one", 0), Scenes::scene("two", 6)}));
    f.start();
    f.at(1);
    REQUIRE(f.state().phase == freeze);
    const double round1X = f.players[0].movement.position.x;
    const double expectedRound2X = round1X < 3.0 ? 6.0 : 0.0;
    f.at(f.state().deadline);
    REQUIRE(f.state().phase == fight);

    // Aim seat 0 at seat 1 and keep firing until seat 1 dies.
    const auto delta = f.players[1].movement.position - f.players[0].movement.position;
    const double yaw = std::atan2(-delta.x, -delta.z);
    const std::uint16_t yawUnits = static_cast<std::uint16_t>(
        std::lround(yaw * 65536.0 / (2.0 * std::numbers::pi)));
    f.moves[0].input.yaw = yawUnits;
    for (int attempt = 0; attempt < 200 && f.state().phase == fight; ++attempt) {
        f.at(f.tick + 1);
        if (f.state().phase != fight) break;
        f.moves[0].input.shotCount = 1;
        f.room->fire(f.moves[0], {}, f.room->hitboxes(f.players));
        f.moves[0].input.shotCount = 0;
        f.room->finish_tick();
    }
    REQUIRE(f.state().phase == death);
    REQUIRE(f.state().result.reason == net::DuelEnd::elimination);
    REQUIRE(f.state().result.winner == 1);

    // Seat 0 holds forward and seat 1 also tries to hold forward; only seat 0 moves.
    f.moves[0].input.moveAxes = {127, 0};
    f.moves[1].input.moveAxes = {127, 0};
    const auto victimPosAtDeath = f.players[1].movement.position;
    auto prevSurvivorPos = f.players[0].movement.position;

    bool sawDeathMove = false;
    bool sawResultMove = false;
    while (f.state().phase == death || f.state().phase == result) {
        const auto beforePhase = f.state().phase;
        f.at(f.tick + 1);
        if (f.state().phase != death && f.state().phase != result) break;
        f.moves[0].input.shotCount = 1;
        CHECK(f.room->fire(f.moves[0], {}, f.room->hitboxes(f.players)) == 0);
        f.moves[0].input.shotCount = 0;
        f.room->finish_tick();

        CHECK(f.players[1].movement.position == victimPosAtDeath);
        const double stepDist = glm::length(f.players[0].movement.position - prevSurvivorPos);
        if (beforePhase == death && stepDist > 0.0) sawDeathMove = true;
        if (f.state().phase == result && stepDist > 0.0) sawResultMove = true;
        prevSurvivorPos = f.players[0].movement.position;
    }
    CHECK(sawDeathMove);
    CHECK(sawResultMove);
    REQUIRE(f.state().phase == freeze);
    REQUIRE(f.state().round == 2);
    // Both players reset to the new scene's spawns.
    CHECK(f.players[0].movement.position.x == doctest::Approx(expectedRound2X).epsilon(0.05));
    CHECK(f.players[1].movement.position.x == doctest::Approx(expectedRound2X).epsilon(0.05));
}
