#include "av/net/duel_bot.hpp"
#include "av/net/duels.hpp"
#include "av/net/map_assets.hpp"
#include "../netbot/simulated_link.hpp"

#include <algorithm>
#include <doctest/doctest.h>
#include <numbers>

namespace {

using namespace av;
using namespace av::net;

Tag create_test_room(Rooms& rooms, std::string_view secret)
{
    constexpr UdpEndpoint lobby{11, 7001};
    const auto nonce = random_tag();
    std::string packet;
    const SendPacket receive = [&](UdpEndpoint, std::string_view bytes) { packet = bytes; };
    rooms.admin(lobby, hello(Kind::adminHello, nonce), 0, receive);
    Reader reader(packet);
    REQUIRE(read_kind(reader) == Kind::adminChallenge);
    const auto proof = read_challenge(reader);
    REQUIRE(proof);
    rooms.admin(lobby, create_room_request(*proof, secret, "test", "duels"), 0, receive);
    reader = Reader(packet);
    REQUIRE(read_kind(reader) == Kind::roomCreated);
    Tag replyNonce{}, room{};
    REQUIRE(reader.get(replyNonce));
    REQUIRE(reader.get(room));
    REQUIRE(room != Tag{});
    return room;
}

std::vector<DuelResult> simulate()
{
    const std::filesystem::path data = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data";
    const std::array<sim::Triangle, 2> floor{{
        {{{-30, 0, -30}, {-30, 0, 30}, {30, 0, -30}}},
        {{{-30, 0, 30}, {30, 0, 30}, {30, 0, -30}}}
    }};
    const auto map = std::make_shared<const MovementMap>(
        MovementMap{sim::CollisionWorld(floor), {}});
    auto rules = std::make_shared<DuelRules>(data / "rulesets");
    constexpr std::size_t roundCount = 30;
    const auto movement = network_movement_rules();
    auto setups = std::make_shared<std::vector<DuelSetup>>();
    for (int i = 0; i < 3; ++i) {
        const sim::Vec3 a(i, 0, 5 + i), b(i, 0, -5 - i);
        setups->push_back({std::to_string(i),
            {{{a, a, 0, 0, a}, {b, b, std::numbers::pi, std::numbers::pi, b}}},
            tickRate / 3, tickRate * 4, 1});
    }
    const auto secret = random_secret();
    Rooms rooms(1, secret, [&](std::string_view, std::string_view) {
        return make_duel_simulation(map, movement, rules, setups, 105, "vandal", roundCount);
    });
    const auto room = create_test_room(rooms, secret);

    const auto noPrediction = [](PlayerState p, const sim::PlayerInput&) { return p; };
    std::array clients{Client(issue_token(secret, room, 1030), noPrediction),
                       Client(issue_token(secret, room, 1030), noPrediction)};
    const auto profiles = data / "duels/bot-ranks.json";
    std::array bots{DuelBot(BotProfile::load(profiles, "iron"), 991),
                    DuelBot(BotProfile::load(profiles, "radiant"), 488)};
    constexpr std::array<UdpEndpoint, 2> endpoints{{{10, 9000}, {10, 9001}}};
    netbot::SimulatedLink link(40'000);
    std::array<std::vector<DuelResult>, 2> history;
    std::array<std::uint64_t, 2> lastEvent{};
    std::array<unsigned, 2> shots{}, impacts{}, kills{};
    std::size_t radiantSlot = 0;
    for (Tick now = 0; now < tickRate * 240 && history[1].size() < roundCount; ++now) {
        const SendPacket serverSend = [&](UdpEndpoint to, std::string_view packet) {
            REQUIRE((to == endpoints[0] || to == endpoints[1]));
            link.send(now, to == endpoints[1] ? 1 : 0, false, packet);
        };
        const auto receive = [&](const netbot::Delivery& delivery) {
            if (delivery.toServer) {
                rooms.receive(endpoints[delivery.player], delivery.packet, now, 1000, serverSend);
            } else {
                clients[delivery.player].receive(delivery.packet, now);
            }
        };
        link.deliver(now, receive);
        for (std::size_t i = 0; i < clients.size(); ++i) {
            auto& client = clients[i];
            REQUIRE(client.status() != Client::Status::timedOut);
            if (const auto& duel = client.latest().duel; duel && duel->result.round != 0) {
                const auto& result = duel->result;
                if (history[i].size() < result.round) history[i].push_back(result);
                if (i == 1) radiantSlot = duel->slot + 1;
            }
            for (const auto& event : client.take_events(now)) {
                CHECK(event.id > lastEvent[i]);
                lastEvent[i] = event.id;
                CHECK(event.generation > 0);
                if (const auto* shot = std::get_if<ShotEvent>(&event.payload)) {
                    ++shots[i];
                    CHECK(shot->slot == 1);
                    CHECK(shot->shot > 0);
                } else if (const auto* hit = std::get_if<HitEvent>(&event.payload)) {
                    ++impacts[i];
                    CHECK(hit->absorbed <= hit->damage);
                    CHECK(hit->shot > 0);
                } else if (const auto* kill = std::get_if<KillEvent>(&event.payload)) {
                    ++kills[i];
                    CHECK(kill->weapon == "vandal");
                    CHECK(kill->killer != kill->victim);
                }
            }
            const auto packet = client.step(now, bots[i].input(client, now, &map->projectiles));
            if (!packet.empty()) link.send(now, i, true, packet);
        }
        rooms.step(now, serverSend);
    }
    for (std::size_t i = 0; i < clients.size(); ++i) {
        CHECK(shots[i] > 0);
        CHECK(impacts[i] > 0);
        CHECK(kills[i] > 0);
    }
    REQUIRE(link.dropped > 0);
    REQUIRE(rooms.hit_count() >= roundCount);
    REQUIRE(history[0].size() == roundCount);
    REQUIRE(history[1].size() == roundCount);
    CHECK(history[0] == history[1]);
    int radiantWins = 0;
    int ironWins = 0;
    for (std::size_t i = 0; i < roundCount; ++i) {
        const auto& r = history[1][i];
        CHECK(r.round == i + 1);
        CHECK(r.setup < setups->size());
        CHECK(r.duration > 0);
        CHECK(r.duration <= tickRate * 4);
        if (r.winner != 0) {
            CHECK(r.damage[r.winner - 1] > 0);
            CHECK(r.reaction[r.winner - 1] <= r.duration);
            if (r.winner == radiantSlot) ++radiantWins;
            else ++ironWins;
        }
    }
    INFO("Radiant wins: ", radiantWins, ", Iron wins: ", ironWins);
    CHECK(radiantWins >= 20);
    CHECK(radiantWins >= ironWins + 10);
    MESSAGE("40 ms one-way, 2% loss: Radiant ", radiantWins, ", Iron ", ironWins,
            ", draws ", roundCount - radiantWins - ironWins);
    return history[1];
}

} // namespace

TEST_CASE("Duel bots finish 30 deterministic network rounds at 40 ms and 2 percent loss")
{
    const auto first = simulate();
    const auto second = simulate();
    CHECK(first == second);
}
