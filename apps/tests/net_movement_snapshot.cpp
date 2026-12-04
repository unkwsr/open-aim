#include "av/net/snapshots.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>

using namespace av::net;

TEST_CASE("movement snapshots preserve replay fields and one-bit position changes")
{
    Snapshot before{510};
    auto& state = before.players[0];
    state.id = 17;
    state.movement = {
        {12.75, 4.001, -31.27}, {1.125, -3.5, 0.75}, {1.25, -0.625}, 0.5,
        false, 41, 4.001, 5.0, 0.75, 0.25, true
    };
    state.weapon = {1, 1, 0, 0, 25, 0, 0, 0, 0, 10000, 5000};
    before.players[1] = {29, -4.2, 2.0};
    Snapshot after = before;
    ++after.tick;
    auto& movement = after.players[0].movement;
    movement.position.z = std::nextafter(movement.position.z, 0.0);
    movement.grounded = true;
    movement.inKillVolume = false;
    after.players[0].weapon.stance = 3;
    after.players[0].weapon.magazine = 24;
    after.players[1] = {};

    SnapshotHistory history;
    const auto full = encode_snapshot(before, 0, history);
    Reader baseline(full);
    REQUIRE(decode_snapshot(baseline, history) == before);
    history.save(42, before);
    const auto delta = encode_snapshot(after, 42, history);
    Reader updated(delta);
    REQUIRE(decode_snapshot(updated, history) == after);
    Reader truncated(std::string_view(delta).substr(0, delta.size() - 1));
    CHECK_FALSE(decode_snapshot(truncated, history));

    movement.velocity.y = std::numeric_limits<double>::infinity();
    const auto invalid = encode_snapshot(after, 42, history);
    Reader nonfinite(invalid);
    CHECK_FALSE(decode_snapshot(nonfinite, history));
}

TEST_CASE("Two full player deltas pack the largest event burst across the UDP budget")
{
    Snapshot snapshot{90};
    snapshot.generation = 5;
    for (std::size_t i = 0; i < roomCapacity; ++i) {
        snapshot.players[i] = {i + 1, av::sim::PlayerState{
            {12.75, 4.001, -31.27}, {1.125, -3.5, 0.75}, {1.25, -0.625}, 0.5,
            false, 41, 4.001, 5.0, 0.75, 0.25, true
        }};
        snapshot.players[i].weapon = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10000, 5000, 0x00000c19, 133};
    }
    snapshot.duel = DuelState{DuelPhase::result, 5, 128, 1, true, {20, -60}, {30, -40}, {1, 2},
        {5, 4, 2, {1800, 15000}, {12, 9}, 23}, true, 3, 3};
    snapshot.duel->result.scene.assign(maxDuelSceneId, 's');
    snapshot.duel->result.map.assign(maxDuelMapId, 'o');
    snapshot.duel->result.mapGeneration = 9;
    snapshot.duel->result.duration = 76'800;
    snapshot.duel->result.shots[0] = {true, true, true, {10, 20, 15}};
    snapshot.duel->map.assign(maxDuelMapId, 'm');
    snapshot.duel->loadingMap.assign(maxDuelMapId, 'n');
    snapshot.duel->weapon.assign(maxDuelWeaponId, 'w');

    std::array<RoomEvent, maxEventsPerSnapshot> events;
    for (std::size_t i = 0; i < events.size(); ++i) {
        events[i] = {10 + i, 90, 0, 5, KillEvent{1, 0, 10000, 5000, true,
                                               std::string(33, 'w'), std::string(32, 's')}};
    }
    const SnapshotHistory history;
    std::size_t written = 0;
    const auto payload = encode_snapshot(snapshot, 0, history, 9, events, &written);
    const auto datagram = seal(Kind::snapshot, {1, 2, 0}, payload, random_tag());
    CAPTURE(datagram.size());
    CHECK(datagram.size() <= maxDatagram - 32);

    Reader reader(payload);
    EventBatch batch;
    CHECK(decode_snapshot(reader, history, &batch) == snapshot);
    REQUIRE(written > 0);
    REQUIRE(written < events.size());
    REQUIRE(batch.events.size() == written);
    for (auto& event : events) std::get<KillEvent>(event.payload).weapon.resize(32);
    CHECK(batch.events == std::vector<RoomEvent>(events.begin(), events.begin() + written));
    CHECK(batch.through == 9);

    auto carried = written;
    while (carried < events.size()) {
        std::size_t sent = 0;
        const auto next = encode_snapshot(snapshot, 0, history, 9 + carried,
                                          std::span(events).subspan(carried), &sent);
        REQUIRE(sent > 0);
        CHECK(seal(Kind::snapshot, {1, 3, 0}, next, Tag{}).size() <= maxDatagram - 32);
        Reader nextReader(next);
        CHECK(decode_snapshot(nextReader, history, &batch) == snapshot);
        CHECK(batch.events == std::vector<RoomEvent>(events.begin() + carried,
                                                     events.begin() + carried + sent));
        carried += sent;
    }

    reader = Reader(payload);
    Tick tick = 0;
    std::uint64_t baseline = 0, mask = 0;
    std::uint32_t generation = 0;
    REQUIRE(reader.get(tick));
    REQUIRE(reader.get(baseline));
    REQUIRE(reader.get(generation));
    REQUIRE(read_events(reader, tick, generation, batch));
    REQUIRE(reader.get(mask));
    CHECK(std::popcount(mask) == 60);
}

TEST_CASE("Duel result round trips D13 first shot and zone stats")
{
    Snapshot snapshot{32};
    snapshot.generation = 7;
    snapshot.players[0].id = 1;
    snapshot.players[1].id = 2;
    snapshot.players[0].weapon.slot = 1;
    snapshot.players[1].weapon.slot = 1;
    snapshot.players[0].weapon.health = 0;
    snapshot.players[1].weapon.health = 10000;
    DuelState duel;
    duel.phase = DuelPhase::death;
    duel.round = 3;
    duel.slot = 0;
    duel.mapGeneration = 2;
    duel.result.round = 3;
    duel.result.setup = 1;
    duel.result.winner = 1;
    duel.result.damage = {1500, 0};
    duel.result.reaction = {70'000, missingReaction};
    duel.result.duration = 76'800;
    duel.result.reason = DuelEnd::elimination;
    duel.result.scene = "ascent-3";
    duel.result.map = "ascent";
    duel.result.mapGeneration = 2;
    duel.result.shots[0] = {true, true, true, {2, 3, 1}};
    duel.result.shots[1] = {true, false, false, {0, 1, 0}};
    snapshot.duel = duel;

    const SnapshotHistory history;
    const auto encoded = encode_snapshot(snapshot, 0, history);
    Reader reader(encoded);
    const auto decoded = decode_snapshot(reader, history);
    REQUIRE(decoded);
    REQUIRE(decoded->duel);
    CHECK(decoded->duel->result.shots[0].fired);
    CHECK(decoded->duel->result.shots[0].hit);
    CHECK(decoded->duel->result.shots[0].counterStrafe);
    CHECK(decoded->duel->result.shots[0].zoneHits == std::array<std::uint16_t, 3>{2, 3, 1});
    CHECK(decoded->duel->result.shots[1].fired);
    CHECK_FALSE(decoded->duel->result.shots[1].hit);
    CHECK_FALSE(decoded->duel->result.shots[1].counterStrafe);
    CHECK(decoded->duel->result.shots[1].zoneHits == std::array<std::uint16_t, 3>{0, 1, 0});
    CHECK(*decoded == snapshot);
}

TEST_CASE("Event payloads round trip with separate IDs, generation and expiry")
{
    const std::array<RoomEvent, maxEventsPerSnapshot> events{{
        {3, 50, 62, 1, ShotEvent{4, 0, 1, {1, 2, 3}, {1, 0, 0}, {4, 2, 3}, {-1, 0, 0}, 5, true}},
        {4, 50, 0, 1, HitEvent{4, 0, 1, 2, 2900, 1900}},
        {5, 51, 0, 1, PhaseEvent{DuelPhase::result}},
        {6, 52, 0, 1, PauseEvent{true}},
        {7, 53, 0, 1, VoteEvent{3}},
        {8, 54, 0, 1, SkinsEvent{1, {"prelude-chaos-vandal-standard", "sheriff-reaver", "melee-prime"}}},
    }};
    Snapshot snapshot{55};
    snapshot.generation = 1;
    const auto encoded = encode_snapshot(snapshot, 0, SnapshotHistory{}, 2, events);
    EventBatch batch;
    Reader reader(encoded);
    CHECK(decode_snapshot(reader, SnapshotHistory{}, &batch) == snapshot);
    CHECK(batch.events == std::vector<RoomEvent>(events.begin(), events.end()));

    auto invalid = events;
    invalid[0].expiry = 0;
    const auto invalidPacket = encode_snapshot(snapshot, 0, SnapshotHistory{}, 2, invalid);
    reader = Reader(invalidPacket);
    CHECK_FALSE(decode_snapshot(reader, SnapshotHistory{}, &batch));
}
