#include "av/net/moves.hpp"
#include "av/net/snapshots.hpp"

#include <doctest/doctest.h>

using namespace av::net;
using av::sim::MoveButton;

TEST_CASE("Full input packet with shot views and event ack fits the UDP budget")
{
    MoveBatch batch;
    batch.count = moveRedundancy;
    batch.eventAck = 0x100000000ULL;
    batch.control = DuelControl::changeMap;
    batch.map = std::string(maxDuelMapId, 'm');
    batch.skins = SlotSkins{std::string(maxSkinIdentity, 'a'), std::string(maxSkinIdentity, 'b'),
                             std::string(maxSkinIdentity, 'c')};
    for (std::size_t i = 0; i < batch.count; ++i) {
        auto& move = batch.moves[i];
        move.tick = 100 - i;
        move.shotCount = static_cast<std::uint8_t>(move.shots.size());
        for (auto& view : batch.views[i]) view = ShotView{81, 2, 3, 4};
    }
    const Header header{1, 2, 3};
    const Tag key{};
    const auto packet = seal(Kind::input, header, encode_moves(batch), key);
    CHECK(packet.size() <= maxDatagram - 32);
    Header opened;
    Reader payload("");
    REQUIRE(open(Kind::input, packet, key, opened, payload));
    const auto decoded = decode_moves(payload);
    REQUIRE(decoded);
    CHECK(decoded->eventAck == batch.eventAck);
    CHECK(decoded->control == batch.control);
    CHECK(decoded->map == batch.map);
    CHECK(decoded->count == batch.count);
    CHECK(decoded->views == batch.views);
    CHECK(decoded->skins == batch.skins);

    MoveBatch steady;
    steady.count = 1;
    steady.moves[0].tick = 101;
    const auto steadyWire = encode_moves(steady);
    Reader steadyReader(steadyWire);
    const auto steadyDecoded = decode_moves(steadyReader);
    REQUIRE(steadyDecoded);
    CHECK_FALSE(steadyDecoded->skins.has_value());
}

TEST_CASE("Host map change control carries the map id inside the UDP budget")
{
    MoveBatch batch;
    batch.count = moveRedundancy;
    batch.control = DuelControl::changeMap;
    batch.map = std::string(maxDuelMapId, 'a');
    for (std::size_t i = 0; i < batch.count; ++i) {
        auto& move = batch.moves[i];
        move.tick = 100 - i;
        move.shotCount = static_cast<std::uint8_t>(move.shots.size());
        for (auto& view : batch.views[i]) view = ShotView{81, 2, 3, 4};
    }
    const auto packet = seal(Kind::input, {1, 2, 3}, encode_moves(batch), Tag{});
    CHECK(packet.size() <= maxDatagram - 32);
    Header opened;
    Reader payload("");
    REQUIRE(open(Kind::input, packet, Tag{}, opened, payload));
    const auto decoded = decode_moves(payload);
    REQUIRE(decoded);
    CHECK(decoded->control == DuelControl::changeMap);
    CHECK(decoded->map == batch.map);

    batch.map.clear();
    CHECK_THROWS(static_cast<void>(encode_moves(batch)));
    batch.map = std::string(maxDuelMapId + 1, 'a');
    CHECK_THROWS(static_cast<void>(encode_moves(batch)));

    batch.map = "abyss";
    const auto encoded = encode_moves(batch);
    Reader shortWire(encoded);
    const auto shortDecoded = decode_moves(shortWire);
    REQUIRE(shortDecoded);
    CHECK(shortDecoded->map == "abyss");

    auto hostile = encoded;
    hostile.resize(hostile.size() - 1);
    Reader hostileWire(hostile);
    CHECK_FALSE(decode_moves(hostileWire));

    auto badControl = encoded;
    badControl[sizeof(std::uint64_t)] =
        static_cast<char>(static_cast<std::uint8_t>(DuelControl::buyWeapon) + 1);
    Reader badWire(badControl);
    CHECK_FALSE(decode_moves(badWire));

    MoveBatch buy;
    buy.count = 1;
    buy.moves[0].tick = 50;
    buy.control = DuelControl::buyWeapon;
    buy.weapon = "phantom";
    const auto buyEncoded = encode_moves(buy);
    Reader buyWire(buyEncoded);
    const auto buyDecoded = decode_moves(buyWire);
    REQUIRE(buyDecoded);
    CHECK(buyDecoded->control == DuelControl::buyWeapon);
    CHECK(buyDecoded->weapon == "phantom");
}

TEST_CASE("redundant inputs fill gaps and only continue held inputs on missing moves")
{
    MoveQueue queue;
    MoveBatch critical;
    critical.count = 4;
    critical.moves[0].tick = 20;
    critical.moves[0].moveAxes = {0, -8};
    critical.moves[1].tick = 19;
    critical.moves[1].buttons = 1;
    critical.moves[1].moveAxes = {-17, 4};
    critical.moves[1].yaw = 60000;
    critical.moves[1].pitch = -7500;
    critical.moves[1].shotCount = 1;
    critical.moves[1].shots[0].fraction = 12500;
    const auto encoded = encode_moves(critical);
    Reader wire(encoded);
    const auto data = decode_moves(wire);
    REQUIRE(data.has_value());
    CHECK(data->moves[3].tick == 17);
    CHECK(data->moves[1].shots[0].fraction == 12500);

    queue.insert(19, *data);
    const auto criticalMove = queue.take(19);
    CHECK(criticalMove.buttons == 1);
    CHECK(criticalMove.yaw == 60000);
    CHECK(criticalMove.pitch == -7500);
    CHECK(criticalMove.shotCount == 1);
    const auto next = queue.take(20);
    CHECK(next.moveAxes[1] == -8);
    const auto held = queue.take(21);
    CHECK(held.moveAxes == next.moveAxes);
    CHECK(held.tick == 21);
    CHECK(held.shotCount == 0);

    MoveBatch isolated;
    isolated.count = 1;
    isolated.moves[0] = critical.moves[1];
    isolated.moves[0].tick = 22;
    const auto crouch = static_cast<std::uint32_t>(MoveButton::crouch);
    isolated.moves[0].buttons |= crouch;
    queue.insert(22, isolated);
    const auto jump = queue.take(22);
    CHECK(jump.buttons == isolated.moves[0].buttons);
    CHECK(jump.shotCount == 1);
    const auto missing = queue.take(23);
    CHECK(missing.buttons == crouch);
    CHECK(missing.moveAxes == isolated.moves[0].moveAxes);
    CHECK(missing.shotCount == 0);
    queue.insert(23, isolated); // Old ticks cannot replay a shot.
    isolated.moves[0].tick = 23 + maxMoveLead;
    queue.insert(23, isolated);
    CHECK(queue.take(23 + maxMoveLead).shotCount == 0);
}

TEST_CASE("snapshot deltas reconstruct against the exact baseline and recover on eviction")
{
    const Snapshot prior{810, {{{12, -23, 72}, {13, 8, -100}}}};
    const Snapshot next{811, {{{12, -25, 72}, {13, 8, -100}}}};
    SnapshotHistory history;
    history.save(220, prior);
    const auto delta = encode_snapshot(next, 220, history);
    const auto full = encode_snapshot(next, 0, history);
    CHECK(delta.size() < full.size());
    Reader reader(delta);
    CHECK(decode_snapshot(reader, history) == next);
    reader = Reader(delta);
    CHECK_FALSE(decode_snapshot(reader, SnapshotHistory{}));

    history.save(220 + snapshotHistory, next);
    CHECK(history.find(220) == nullptr);
    CHECK(encode_snapshot(next, 220, history) == full);
    reader = Reader(full);
    CHECK(decode_snapshot(reader, SnapshotHistory{}) == next);
}
