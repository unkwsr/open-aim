#include "av/net/duel_bot.hpp"
#include "av/net/duels.hpp"
#include "av/net/map_assets.hpp"
#include "../netbot/simulated_link.hpp"

#include <algorithm>
#include <cmath>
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

TEST_CASE("Network movement rules match upstream for client and server")
{
    const auto data = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data";
    const auto network = network_movement_rules();
    const auto valorant = sim::MovementRules::load_ruleset(data / "rulesets", "valorant");
    const auto upstream = sim::MovementRules::load_ruleset(data / "rulesets", "upstream");
    CHECK(network.min_friction_while_moving());
    CHECK(valorant.min_friction_while_moving());
    CHECK(upstream.min_friction_while_moving());
    CHECK(network.document().at("base") == upstream.document().at("base"));

    const std::array<sim::Triangle, 2> floor{{
        {{{-30, 0, -30}, {-30, 0, 30}, {30, 0, -30}}},
        {{{-30, 0, 30}, {30, 0, 30}, {30, 0, -30}}}
    }};
    const sim::CollisionWorld world(floor);
    const auto ramp_speed = [&](const sim::MovementRules& rules) {
        sim::PlayerState player;
        sim::MovementInput input;
        input.forward = 1;
        const sim::MovementModifiers modifiers{rules.weapon_run_speed("vandal")};
        for (int tick = 0; tick < 16; ++tick) {
            rules.step(player, input, world, modifiers);
        }
        return std::hypot(player.velocity.x, player.velocity.z);
    };
    CHECK(ramp_speed(network) == doctest::Approx(ramp_speed(valorant)));
    CHECK(ramp_speed(network) == doctest::Approx(ramp_speed(upstream)));
}

TEST_CASE("Duel wide and jiggle peek stay smooth without jumps and match shared LOS minimap")
{
    const std::filesystem::path data = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data";
    const std::vector<sim::Triangle> collisionTriangles{
        {{{-20, 0, -20}, {-20, 0, 20}, {20, 0, -20}}},
        {{{-20, 0, 20}, {20, 0, 20}, {20, 0, -20}}},
        {{{0, 0, -20}, {0, 4, -20}, {0, 0, 0}}},
        {{{0, 4, -20}, {0, 4, 0}, {0, 0, 0}}},
    };
    std::vector<sim::ProjectileTriangle> projectileTriangles;
    projectileTriangles.reserve(collisionTriangles.size());
    for (const auto& tri : collisionTriangles) {
        projectileTriangles.push_back({tri, sim::ShotSurface::concrete});
    }
    const auto map = std::make_shared<const MovementMap>(MovementMap{
        sim::CollisionWorld(collisionTriangles), {}, sim::ProjectileWorld(projectileTriangles)});
    auto rules = std::make_shared<DuelRules>(data / "rulesets");
    const auto movement = network_movement_rules();
    const double holdYawRad = std::atan2(-6.0, -3.5);
    const auto holdYawUnits = static_cast<std::uint16_t>(
        std::lround(std::fmod(holdYawRad + 2 * std::numbers::pi, 2 * std::numbers::pi)
                    * 65536.0 / (2 * std::numbers::pi)));
    const sim::Vec3 holderPos{-3.0, 0.0, -1.5};
    const sim::Vec3 peekerPos{3.0, 0.0, -2.5};
    auto setups = std::make_shared<std::vector<DuelSetup>>();
    setups->push_back({"peek",
        {{{holderPos, holderPos, holdYawRad, holdYawRad, holderPos},
          {peekerPos, peekerPos, 0.0, 0.0, peekerPos}}},
        tickRate / 4, tickRate * 10, 1});

    for (const int latencyMs : {0, 40, 80, 150}) {
        CAPTURE(latencyMs);
        const auto secret = random_secret();
        Rooms rooms(1, secret, [&](std::string_view, std::string_view) {
            return make_duel_simulation(map, movement, rules, setups, 105, "vandal", 1);
        });
        const auto room = create_test_room(rooms, secret);
        auto make_client = [&] {
            return Client(issue_token(secret, room, 1030),
                [&](PlayerState p, const sim::PlayerInput& in) {
                    return predict_movement(p, in, movement, map->collision);
                });
        };
        std::array clients{make_client(), make_client()};
        constexpr std::array<UdpEndpoint, 2> endpoints{{{10, 9000}, {10, 9001}}};
        netbot::SimulatedLink link(latencyMs * 1000);

        constexpr Tick wideOut = 120, wideHold = 20, wideBack = 120, settle = 80;
        constexpr Tick jiggleOut = 105, jiggleBack = 105;
        constexpr Tick jiggleStart = wideOut + wideHold + wideBack + settle;
        constexpr Tick totalPeekTicks = jiggleStart + 2 * (jiggleOut + jiggleBack + settle);

        auto peeker_input = [&](Tick elapsed) {
            sim::PlayerInput in;
            in.yaw = 0;
            if (elapsed < wideOut) in.moveAxes[0] = -127;
            else if (elapsed < wideOut + wideHold) {}
            else if (elapsed < wideOut + wideHold + wideBack) in.moveAxes[0] = 127;
            else if (elapsed < jiggleStart) {}
            else {
                const Tick j = elapsed - jiggleStart;
                const Tick cycle = jiggleOut + jiggleBack + settle;
                const Tick phase = j % cycle;
                if (phase < jiggleOut) in.moveAxes[0] = -127;
                else if (phase < jiggleOut + jiggleBack) in.moveAxes[0] = 127;
            }
            return in;
        };

        SightTracker tracker;
        std::optional<Tick> fightStart;
        std::optional<sim::Vec3> prevPos;
        int wideSightFrames = 0, jiggleSightFrames = 0, occludedFrames = 0;
        std::optional<Tick> lastDirectSightTick;

        for (Tick now = 0; now <= tickRate * 8; ++now) {
            const SendPacket serverSend = [&](UdpEndpoint to, std::string_view bytes) {
                link.send(now, to.port - endpoints.front().port, false, bytes);
            };
            const auto receive = [&](const netbot::Delivery& delivery) {
                if (delivery.toServer) {
                    rooms.receive(endpoints[delivery.player], delivery.packet, now, 1000, serverSend);
                } else {
                    clients[delivery.player].receive(delivery.packet, now);
                }
            };
            link.deliver(now, receive);

            const auto& duel0 = clients[0].latest().duel;
            const auto& duel1 = clients[1].latest().duel;
            const bool fighting = duel0 && duel0->phase == DuelPhase::fight
                && duel1 && duel1->phase == DuelPhase::fight;
            if (fighting && !fightStart) fightStart = now;
            if (fightStart && now - *fightStart >= totalPeekTicks) break;

            const std::size_t holderIdx = (duel0 && duel0->slot == 0) ? 0 : 1;
            const std::size_t peekerIdx = 1 - holderIdx;

            std::array<sim::PlayerInput, 2> inputs{};
            inputs[holderIdx].yaw = holdYawUnits;
            if (fightStart) inputs[peekerIdx] = peeker_input(now - *fightStart);

            for (std::size_t i = 0; i < 2; ++i) {
                const auto pkt = clients[i].step(now, inputs[i]);
                if (!pkt.empty()) link.send(now, i, true, pkt);
            }
            link.deliver(now, receive);
            rooms.step(now, serverSend);
            link.deliver(now, receive);

            if (!fightStart) continue;
            const auto view = clients[holderIdx].remote_view();
            REQUIRE(view);
            const sim::Vec3 cur{view->player.x, view->player.y, view->player.z};
            if (prevPos) {
                CHECK(glm::length(cur - *prevPos) <= 0.05);
            }
            prevPos = cur;

            sim::PlayerState viewer = clients[holderIdx].predicted().movement;
            viewer.view = {holdYawRad, 0.0};
            sim::PlayerState target;
            target.position = cur;
            target.crouchAmount = view->crouch;
            const Tick snapTick = clients[holderIdx].latest().tick;
            const bool directSight = duel_can_see(&map->projectiles, movement, viewer, target);
            if (directSight) lastDirectSightTick = snapTick;
            const bool expectedMarker = lastDirectSightTick
                && snapTick >= *lastDirectSightTick
                && snapTick - *lastDirectSightTick <= defaultSightConfig.lingerTicks;
            CHECK(tracker.update(snapTick, directSight) == expectedMarker);
            if (directSight) {
                if (now - *fightStart < jiggleStart) ++wideSightFrames;
                else ++jiggleSightFrames;
            } else {
                ++occludedFrames;
            }
        }
        CHECK(wideSightFrames > 0);
        CHECK(jiggleSightFrames > 0);
        CHECK(occludedFrames > 0);
    }
}
