#include "av/net/rooms.hpp"
#include "av/net/client.hpp"
#include "av/core/rng.hpp"
#include "av/net/moves.hpp"

#include <doctest/doctest.h>

#include <vector>

namespace {

using namespace av::net;

struct Exchange {
    std::string secret = random_secret();
    Rooms rooms;
    UdpEndpoint lobby{42, 7010};
    std::vector<std::string> replies;
    SendPacket send = [&](UdpEndpoint, std::string_view bytes) {
        replies.emplace_back(bytes);
    };

    explicit Exchange(std::size_t limit = 1) : rooms(limit, secret) {}

    Challenge challenge(UdpEndpoint from, Tick tick, Kind kind = Kind::hello)
    {
        const auto nonce = random_tag();
        replies.clear();
        if (kind == Kind::adminHello) {
            rooms.admin(from, hello(kind, nonce), tick, send);
        } else {
            rooms.receive(from, hello(kind, nonce), tick, 1000, send);
        }
        REQUIRE(replies.size() == 1);
        Reader body(replies[0]);
        const auto actual = read_kind(body);
        REQUIRE(actual == (kind == Kind::hello ? Kind::challenge : Kind::adminChallenge));
        const auto result = read_challenge(body);
        REQUIRE(result.has_value());
        REQUIRE(result->nonce == nonce);
        return *result;
    }

    std::string create_request(Tick tick)
    {
        const auto proof = challenge(lobby, tick, Kind::adminHello);
        return create_room_request(proof, secret, "ascent", "duel");
    }

    Tag create(std::string_view packet, Tick tick)
    {
        replies.clear();
        rooms.admin(lobby, packet, tick, send);
        REQUIRE(replies.size() == 1);
        Reader body(replies[0]);
        REQUIRE(read_kind(body) == Kind::roomCreated);
        Tag nonce, id, signature;
        REQUIRE(body.get(nonce));
        REQUIRE(body.get(id));
        REQUIRE(body.get(signature));
        REQUIRE(body.rest.empty());
        REQUIRE(same_tag(signature, mac(secret, std::string_view(replies[0]).substr(0, 36))));
        return id;
    }

    static std::string connect(const Challenge& proof, const RoomToken& token)
    {
        auto writer = message(Kind::connect);
        writer.put(proof.nonce);
        writer.put(proof.cookie);
        write_token(writer, token);
        return writer.data;
    }

    Header welcome(const Tag& key)
    {
        REQUIRE(replies.size() == 1);
        Header header;
        Reader body({});
        REQUIRE(open(Kind::welcome, replies[0], key, header, body));
        return header;
    }
};

TEST_CASE("Network stats use recent ack RTTs and count snapshot gaps after reordering")
{
    using namespace std::chrono_literals;
    Exchange fixture;
    const auto room = fixture.create(fixture.create_request(0), 0);
    const auto token = issue_token(fixture.secret, room, 1030);
    const UdpEndpoint endpoint{40, 9000};
    Client::Clock::time_point now{};
    Client client(token, [](auto state, const auto&) { return state; }, [&] { return now; });
    const auto helloPacket = client.step(0, {});
    fixture.replies.clear();
    fixture.rooms.receive(endpoint, helloPacket, 0, 1000, fixture.send);
    REQUIRE(fixture.replies.size() == 1);
    Reader challengeBody(fixture.replies.front());
    REQUIRE(read_kind(challengeBody) == Kind::challenge);
    const auto proof = read_challenge(challengeBody);
    REQUIRE(proof.has_value());
    client.receive(fixture.replies.front(), 0);
    const auto connectPacket = client.step(0, {});
    fixture.replies.clear();
    fixture.rooms.receive(endpoint, connectPacket, 0, 1000, fixture.send);
    REQUIRE(fixture.replies.size() == 1);
    client.receive(fixture.replies.front(), 0);
    REQUIRE(client.status() == Client::Status::connected);
    const auto key = session_key(*proof, token);

    Tick tick = 0;
    const auto send = [&](auto elapsed) {
        now = Client::Clock::time_point{} + elapsed;
        REQUIRE_FALSE(client.step(++tick, {}).empty());
    };
    const auto snapshot = [&](auto elapsed, std::uint64_t sequence, std::uint64_t ack) {
        now = Client::Clock::time_point{} + elapsed;
        const auto payload = encode_snapshot(Snapshot{sequence, {}}, 0, SnapshotHistory{});
        client.receive(seal(Kind::snapshot, {client.id(), sequence, ack}, payload, key), tick);
    };

    send(0ms);
    snapshot(20ms, 2, 1);
    send(30ms);
    snapshot(70ms, 4, 2);
    snapshot(75ms, 3, 1);
    send(100ms);
    snapshot(180ms, 6, 3);
    snapshot(190ms, 6, 3);
    snapshot(350ms, 7, 3);
    CHECK_FALSE(client.network_stats().rttMs.has_value());

    send(500ms);
    REQUIRE(client.network_stats().rttMs.has_value());
    CHECK(*client.network_stats().rttMs == doctest::Approx(40));
    REQUIRE(client.network_stats().packetLossPercent.has_value());
    CHECK(*client.network_stats().packetLossPercent == doctest::Approx(100.0 / 6));
    CHECK(client.snapshot_count() == 4);

    send(1500ms);
    CHECK_FALSE(client.network_stats().rttMs.has_value());
    CHECK(client.network_stats().packetLossPercent.has_value());
    snapshot(4900ms, 8, 3);
    send(5500ms);
    REQUIRE(client.network_stats().packetLossPercent.has_value());
    CHECK(*client.network_stats().packetLossPercent == 0);
    send(10000ms);
    CHECK_FALSE(client.network_stats().packetLossPercent.has_value());

    for (int i = 0; i < 256; ++i) {
        send(10000ms + i * 1ms);
    }
    snapshot(10400ms, 9, 4);
    send(10500ms);
    CHECK_FALSE(client.network_stats().rttMs.has_value());
}

TEST_CASE("lobby create is authenticated, idempotent and limited")
{
    Exchange fixture;
    const auto request = fixture.create_request(0);
    const auto room = fixture.create(request, 1);
    CHECK(room != Tag{});
    CHECK(fixture.create(request, 2) == room);
    CHECK(fixture.create(fixture.create_request(3), 4) == Tag{});
    CHECK(fixture.rooms.room_count() == 1);
    fixture.rooms.step(emptyRoomTimeout, fixture.send);
    CHECK(fixture.rooms.room_count() == 1);
    fixture.rooms.step(emptyRoomTimeout + 1, fixture.send);
    CHECK(fixture.rooms.room_count() == 0);

    const auto fresh = fixture.create_request(emptyRoomTimeout + 2);
    auto wrong = fresh;
    wrong.back() ^= 1;
    fixture.replies.clear();
    fixture.rooms.admin(fixture.lobby, wrong, emptyRoomTimeout + 2, fixture.send);
    fixture.rooms.admin({42, 7011}, fresh, emptyRoomTimeout + 2, fixture.send);
    fixture.rooms.admin(fixture.lobby, request, emptyRoomTimeout + 2, fixture.send);
    CHECK(fixture.replies.empty());
    CHECK(fixture.rooms.room_count() == 0);
}

TEST_CASE("room accepts two single-use tokens and closes after leave and timeout")
{
    Exchange fixture;
    const auto room = fixture.create(fixture.create_request(0), 0);
    const UdpEndpoint a{40, 9000}, b{40, 9001}, c{40, 9002};
    const auto tokenA = issue_token(fixture.secret, room, 1030);
    const auto tokenB = issue_token(fixture.secret, room, 1030);
    const auto proofA = fixture.challenge(a, 1);
    const auto proofB = fixture.challenge(b, 1);
    const auto proofC = fixture.challenge(c, 1);
    const auto keyA = session_key(proofA, tokenA);
    const auto connectA = fixture.connect(proofA, tokenA);
    auto join = [&](UdpEndpoint from, std::string_view packet, Tick tick = 2) {
        fixture.replies.clear();
        fixture.rooms.receive(from, packet, tick, 1000, fixture.send);
    };
    join(a, connectA);
    const auto sessionA = fixture.welcome(keyA).session;
    join(a, connectA);
    CHECK(fixture.welcome(keyA).session == sessionA);
    join(b, fixture.connect(proofB, tokenB));
    CHECK(fixture.welcome(session_key(proofB, tokenB)).session != sessionA);
    REQUIRE(fixture.rooms.peer_count() == 2);
    join(c, fixture.connect(proofC, issue_token(fixture.secret, room, 1030)));
    CHECK(fixture.replies.empty());
    join(c, seal(Kind::leave, {sessionA, 50, 0}, {}, keyA));
    CHECK(fixture.rooms.peer_count() == 2);
    join(a, seal(Kind::leave, {sessionA, 50, 0}, {}, keyA));
    CHECK(fixture.rooms.peer_count() == 1);
    join(a, connectA, 3);
    CHECK(fixture.replies.empty());
    join(c, fixture.connect(proofC, tokenA), 3);
    CHECK(fixture.replies.empty());
    join(c, fixture.connect(proofC, issue_token(fixture.secret, room, 1000)), 3);
    CHECK(fixture.replies.empty());

    const Tick empty = 2 + peerTimeout;
    fixture.rooms.step(empty - 1, fixture.send);
    CHECK(fixture.rooms.peer_count() == 1);
    fixture.rooms.step(empty, fixture.send);
    CHECK(fixture.rooms.peer_count() == 0);
    fixture.rooms.step(empty + emptyRoomTimeout - 1, fixture.send);
    CHECK(fixture.rooms.room_count() == 1);
    fixture.rooms.step(empty + emptyRoomTimeout, fixture.send);
    CHECK(fixture.rooms.room_count() == 0);
}

TEST_CASE("malformed game and lobby packets cannot amplify or change persistent room state")
{
    Exchange fixture(2);
    const auto adminRequest = fixture.create_request(0);
    const auto room = fixture.create(adminRequest, 0);
    const UdpEndpoint player{40, 9000};
    const auto proof = fixture.challenge(player, 0);
    const auto token = issue_token(fixture.secret, room, 1030);
    const auto connect = fixture.connect(proof, token);
    const auto key = session_key(proof, token);
    fixture.replies.clear();
    fixture.rooms.receive(player, connect, 1, 1000, fixture.send);
    const auto session = fixture.welcome(key).session;
    MoveBatch batch;
    batch.count = 1;
    batch.moves[0].tick = 3;
    batch.moves[0].moveAxes = {7, 0};
    const auto input = seal(Kind::input, {session, 1, 0}, encode_moves(batch), key);
    const auto malformedInput = seal(Kind::input, {session, 999, 0}, "\xff", key);
    const auto badSnapshotAck = seal(Kind::input, {session, 2, 9999}, encode_moves(batch), key);
    const auto leave = seal(Kind::leave, {session, 999, 0}, {}, key);
    fixture.rooms.receive(player, input, 2, 1000, fixture.send);

    auto probe = [&](bool admin, UdpEndpoint from, std::string_view packet, Tick tick) {
        std::size_t replies = 0;
        std::size_t replyBytes = 0;
        const SendPacket capture = [&](UdpEndpoint to, std::string_view reply) {
            CHECK(to == from);
            ++replies;
            replyBytes += reply.size();
        };
        if (admin) {
            fixture.rooms.admin(from, packet, tick, capture);
        } else {
            fixture.rooms.receive(from, packet, tick, 1000, capture);
        }
        CHECK(replies <= 1);
        CHECK(replyBytes <= packet.size());
        return replies;
    };

    constexpr Tick late = peerTimeout - 2;
    CHECK(probe(false, player, input, late) == 0); // Replay cannot reset idle timeout.
    CHECK(probe(false, player, malformedInput, late) == 0);
    CHECK(probe(false, {41, 9000}, badSnapshotAck, late) == 0);
    CHECK(probe(false, {41, 9000}, leave, late) == 0);
    CHECK(probe(false, {41, 9000}, connect, late) == 0);
    CHECK(probe(false, player, connect, late) == 1); // Retry only returns the existing welcome.
    CHECK(probe(true, {42, 7011}, adminRequest, late) == 0);
    CHECK(probe(true, fixture.lobby, adminRequest, late) == 1); // Same room, no allocation.

    const std::array<std::string, 6> seeds{
        hello(Kind::hello, random_tag()), hello(Kind::adminHello, random_tag()),
        adminRequest, connect, input, leave,
    };
    for (const auto& seed : seeds) {
        for (std::size_t length = 0; length < seed.size(); ++length) {
            CHECK(probe(false, player, std::string_view(seed).substr(0, length), late) == 0);
            CHECK(probe(true, fixture.lobby, std::string_view(seed).substr(0, length), late) == 0);
        }
        auto oversized = seed;
        oversized.resize(maxDatagram + 1, '\0');
        CHECK(probe(false, player, oversized, late) == 0);
        CHECK(probe(true, fixture.lobby, oversized, late) == 0);
    }
    av::Rng random(1864);
    for (int i = 0; i < 8'192; ++i) {
        auto packet = seeds[static_cast<std::size_t>(i) % seeds.size()];
        const auto index = random.uniform_int(0, static_cast<int>(packet.size() - 1));
        packet[static_cast<std::size_t>(index)] ^= static_cast<char>(random.uniform_int(1, 255));
        if (i % 4 == 0) {
            packet.resize(random.uniform_int(0, 1400), static_cast<char>(random.next_u32()));
        }
        const UdpEndpoint spoof{random.next_u32(), static_cast<std::uint16_t>(i)};
        probe(false, spoof, packet, late);
        probe(true, spoof, packet, late);
    }
    CHECK(fixture.rooms.room_count() == 1);
    CHECK(fixture.rooms.peer_count() == 1);
    fixture.rooms.step(peerTimeout + 2, fixture.send);
    CHECK(fixture.rooms.peer_count() == 0);
    CHECK(probe(false, player, connect, peerTimeout + 2) == 0);
    CHECK(fixture.rooms.room_count() == 1);
}

TEST_CASE("server selects only a snapshot that this peer actually acked")
{
    Exchange fixture;
    const auto room = fixture.create(fixture.create_request(0), 0);
    const UdpEndpoint player{40, 9000};
    const auto proof = fixture.challenge(player, 0);
    const auto token = issue_token(fixture.secret, room, 1030);
    const auto key = session_key(proof, token);
    fixture.replies.clear();
    fixture.rooms.receive(player, fixture.connect(proof, token), 1, 1000, fixture.send);
    const auto session = fixture.welcome(key).session;
    auto snapshot_header = [&](Tick tick, std::uint64_t expectedBaseline) {
        fixture.replies.clear();
        fixture.rooms.step(tick, fixture.send);
        REQUIRE(fixture.replies.size() == 1);
        Reader body({});
        Header header;
        REQUIRE(open(Kind::snapshot, fixture.replies[0], key, header, body));
        Tick actualTick = 0;
        std::uint64_t baseline = 0;
        REQUIRE(body.get(actualTick));
        REQUIRE(body.get(baseline));
        CHECK(actualTick == tick);
        CHECK(baseline == expectedBaseline);
        return header;
    };
    const auto initial = snapshot_header(1, 0);
    MoveBatch batch;
    batch.count = 1;
    batch.moves[0].tick = 2;
    auto ack = [&](Tick tick, std::uint64_t sequence, std::uint64_t baseline) {
        batch.moves[0].tick = tick;
        const auto packet = seal(Kind::input, {session, sequence, baseline},
                                 encode_moves(batch), key);
        fixture.rooms.receive(player, packet, tick, 1000, fixture.send);
    };
    ack(2, 1, initial.sequence);
    const auto delta = snapshot_header(2, initial.sequence);
    CHECK(delta.ack == 1);
    ack(3, 2, delta.sequence + 200);
    CHECK(snapshot_header(3, initial.sequence).ack == 2);
    ack(4, 3, delta.sequence);
    CHECK(snapshot_header(4, delta.sequence).ack == 3);
    ack(5, 4, initial.sequence);
    CHECK(snapshot_header(5, delta.sequence).ack == 4);
}

} // namespace
