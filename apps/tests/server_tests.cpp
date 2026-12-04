#include <doctest/doctest.h>

#include "../server/status.hpp"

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
    CHECK(status.size() == 10);
    CHECK(status.at("name") == "AimVal \"test\"");
    CHECK(status.at("version") == "0.1.0");
    CHECK(status.at("commit") == "abc123");
    CHECK(status.at("tick") == 896);
    CHECK(status.at("uptimeSeconds") == 7);
    CHECK(status.at("tickRate") == 128);
    CHECK(status.at("rooms") == 0);
    CHECK(status.at("maxRooms") == 42);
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

} // namespace
