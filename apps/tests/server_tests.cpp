#include <doctest/doctest.h>

#include "../server/map_cache.hpp"
#include "../server/status.hpp"
#include "av/core/rng.hpp"
#include "av/net/rooms.hpp"

#include <filesystem>
#include <fstream>
#include <thread>

namespace {

using namespace std::chrono_literals;

struct FakeClock {
    using duration = std::chrono::nanoseconds;
    using time_point = std::chrono::time_point<FakeClock>;
};

TEST_CASE("server ticks retain their absolute deadlines after overruns")
{
    const auto epoch = FakeClock::time_point(123ms);
    av::server::TickScheduler<FakeClock> schedule(epoch);
    for (int i = 0; i < 10'000; ++i) {
        const auto expected = epoch + std::chrono::nanoseconds(1s) * i / 128;
        REQUIRE(schedule.deadline() == expected);
        const auto work = i % 100 == 0 ? 8ms : 1ms;
        schedule.finish(expected, expected + work);
    }
    CHECK(schedule.tick() == 10'000);
    const auto health = schedule.take_health();
    CHECK(health.ticks == 10'000);
    CHECK(health.late == 100);
    CHECK(health.maximum == 8ms);
    CHECK(health.total == 10'700ms);
    CHECK(schedule.take_health().ticks == 0);
}

TEST_CASE("server status JSON exposes the version, tick and room counts")
{
    const auto status = av::server::status_json({"AimVal \"test\"", 42}, "0.1.0", "abc123",
                                               896, 7s);
    CHECK(status.size() == 11);
    CHECK(status.at("name") == "AimVal \"test\"");
    CHECK(status.at("version") == "0.1.0");
    CHECK(status.at("commit") == "abc123");
    CHECK(status.at("tick") == 896);
    CHECK(status.at("uptimeSeconds") == 7);
    CHECK(status.at("tickRate") == 128);
    CHECK(status.at("rooms") == 0);
    CHECK(status.at("maxRooms") == 42);
    CHECK(status.at("movementRuleset") == "valorant");
}

TEST_CASE("UDP status request and response travel over loopback")
{
    av::net::UdpSocket server;
    server.bind(0, true);
    av::net::UdpSocket client;
    const auto endpoint = av::net::UdpSocket::resolve("127.0.0.1", server.port());
    REQUIRE(client.send(endpoint, av::server::statusQuery));

    const auto expected = av::server::status_json({}, "0.1.0", "abc123", 12, 0s);
    const auto deadline = std::chrono::steady_clock::now() + 1s;
    std::array<char, 1024> buffer{};
    av::net::UdpEndpoint sender{};
    std::optional<std::string_view> reply;
    while (!reply && std::chrono::steady_clock::now() < deadline) {
        av::server::handle_status_requests(server, [&] { return expected.dump(); });
        reply = client.receive(buffer, sender);
        if (!reply) {
            std::this_thread::sleep_for(1ms);
        }
    }
    REQUIRE(reply.has_value());
    CHECK(sender == endpoint);
    CHECK(nlohmann::json::parse(*reply) == expected);
}

TEST_CASE("Duel scene cache omits If-None-Match and restores deleted cache.json")
{
    namespace fs = std::filesystem;
    const auto dir = fs::path(AV_TEST_SCRATCH) / "scene-cache-etag";
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir);

    const std::array<av::sim::Triangle, 2> floor{{
        {{{-30, 0, -30}, {-30, 0, 30}, {30, 0, -30}}},
        {{{-30, 0, 30}, {30, 0, 30}, {30, 0, -30}}}
    }};
    const av::net::MovementMap movement{av::sim::CollisionWorld(floor), {}};
    const auto rules = av::net::network_movement_rules();
    CHECK_FALSE(rules.min_friction_while_moving());

    const nlohmann::json sceneDoc = {
        {"map", "ascent"},
        {"revision", 1},
        {"setups", {{
            {"id", "scene-1"},
            {"freezeSeconds", 1.0},
            {"timeLimit", 5.0},
            {"sides", {
                {"attacker", {{"spawn", {{"area", {{0, 0, 5}, {0, 0, 5}}}, {"yaw", {0, 0}}}}}},
                {"defender", {{"spawn", {{"area", {{0, 0, -5}, {0, 0, -5}}}, {"yaw", {0, 0}}}}}}
            }}
        }}}
    };

    std::vector<std::string> sentEtags;
    bool return304 = false;
    const av::server::SceneDownload mockDownload = [&](const std::string&, const fs::path& output,
        std::uintmax_t, const fs::path* headersOut, std::string_view ifNoneMatch) {
        sentEtags.emplace_back(ifNoneMatch);
        REQUIRE(headersOut != nullptr);
        std::ofstream hdr(*headersOut, std::ios::binary | std::ios::trunc);
        if (return304 && !ifNoneMatch.empty()) {
            hdr << "HTTP/1.1 304 Not Modified\r\n\r\n";
            return true;
        }
        hdr << "HTTP/1.1 200 OK\r\nETag: \"rev-1\"\r\n\r\n";
        std::ofstream out(output, std::ios::binary | std::ios::trunc);
        out << sceneDoc.dump();
        return out.good();
    };

    const auto first = av::server::fetch_duel_scenes("https://example.invalid/scenes", dir, "ascent",
                                                     movement, rules, 0, mockDownload);
    REQUIRE(first != nullptr);
    CHECK(first->revision == 1);
    CHECK(sentEtags.back().empty());
    const auto cacheFile = dir / "ascent.cache.json";
    const auto etagFile = dir / "ascent.etag";
    CHECK(fs::exists(cacheFile));
    CHECK(fs::exists(etagFile));

    return304 = true;
    const auto unchanged = av::server::fetch_duel_scenes("https://example.invalid/scenes", dir, "ascent",
                                                         movement, rules, 1, mockDownload);
    CHECK(unchanged == nullptr);
    CHECK(sentEtags.back() == "\"rev-1\"");

    // Deleting cache.json while .etag remains must omit If-None-Match and restore cache.json.
    fs::remove(cacheFile);
    REQUIRE_FALSE(fs::exists(cacheFile));
    REQUIRE(fs::exists(etagFile));
    const auto restored = av::server::fetch_duel_scenes("https://example.invalid/scenes", dir, "ascent",
                                                        movement, rules, 0, mockDownload);
    REQUIRE(restored != nullptr);
    CHECK(restored->revision == 1);
    CHECK(sentEtags.back().empty());
    CHECK(fs::exists(cacheFile));

    fs::remove_all(dir, ignored);
}

TEST_CASE("Room creation with empty rulesets folder returns RoomError::rulesetMissing")
{
    namespace fs = std::filesystem;
    const auto dir = fs::path(AV_TEST_SCRATCH) / "empty-rulesets";
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir);

    const auto secret = av::net::random_secret();
    av::net::Rooms rooms(4, secret, [&](std::string_view, std::string_view)
                                        -> std::unique_ptr<av::net::RoomSimulation> {
        const auto rules = std::make_shared<av::net::DuelRules>(dir);
        return nullptr;
    });

    constexpr av::net::UdpEndpoint lobby{11, 7001};
    std::string reply;
    const av::net::SendPacket send = [&](av::net::UdpEndpoint, std::string_view bytes) {
        reply = bytes;
    };
    const auto nonce = av::net::random_tag();
    rooms.admin(lobby, av::net::hello(av::net::Kind::adminHello, nonce), 0, send);
    av::net::Reader r(reply);
    REQUIRE(av::net::read_kind(r) == av::net::Kind::adminChallenge);
    const auto proof = av::net::read_challenge(r);
    REQUIRE(proof.has_value());

    const auto request = av::net::create_room_request(*proof, secret, "ascent", "pvp");
    rooms.admin(lobby, request, 1, send);
    r = av::net::Reader(reply);
    REQUIRE(av::net::read_kind(r) == av::net::Kind::roomError);
    av::net::Tag replyNonce{};
    std::uint8_t errorCode = 0;
    av::net::Tag signature{};
    REQUIRE(r.get(replyNonce));
    REQUIRE(r.get(errorCode));
    REQUIRE(r.get(signature));
    REQUIRE(r.rest.empty());
    CHECK(replyNonce == nonce);
    CHECK(errorCode == static_cast<std::uint8_t>(av::net::RoomError::rulesetMissing));
    CHECK(av::net::same_tag(
        signature, av::net::mac(secret, std::string_view(reply).substr(0, reply.size() - 16))));
    CHECK(rooms.room_count() == 0);

    fs::remove_all(dir, ignored);
}

} // namespace
