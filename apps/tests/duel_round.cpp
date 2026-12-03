#include "av/net/duels.hpp"
#include "av/net/map_assets.hpp"
#include "av/core/json.hpp"

#include <doctest/doctest.h>
#include <fstream>
#include <numbers>

using namespace av;

TEST_CASE("Network map catalog includes every Duel draft map")
{
    for (const auto id : sim::upstream_map_ids()) {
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
    net::Tick tick = 1;
    for (std::size_t round = 0; round < 12; ++round) {
        net::Snapshot start{tick, room->step(tick, moves)};
        room->personalize(start, 0);
        net::Snapshot repeated{tick, repeat->step(tick, moves)};
        repeat->personalize(repeated, 0);
        REQUIRE(start.duel);
        CHECK(start.duel->phase == net::DuelPhase::freeze);
        CHECK(start.duel->attacker == repeated.duel->attacker);
        roles[start.duel->attacker] = true;

        net::Snapshot frozen{tick + 1, room->step(tick + 1, moves)};
        room->personalize(frozen, 0);
        CHECK(frozen.players[0].movement.position == start.players[0].movement.position);
        CHECK(frozen.players[0].movement.view.yaw == doctest::Approx(std::numbers::pi / 4));
        CHECK(frozen.players[1].id == 0);

        room->step(tick + 4, moves);
        repeat->step(tick + 4, moves);
        net::Snapshot timeout{tick + 9, room->step(tick + 9, moves)};
        repeat->step(tick + 9, moves);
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
