#include "av/net/transport.hpp"
#include "../server/status.hpp"

#include <doctest/doctest.h>

#include <thread>
#include <vector>

using namespace av::net;

TEST_CASE("UDP cookie is bound to datagram source, purpose, server and lifetime")
{
    const auto endpoint = UdpSocket::resolve("127.0.0.1", 5700);
    const auto nonce = random_tag();
    const Cookies cookies;
    constexpr Tick issued = 511;
    const Challenge proof{nonce, cookies.issue(endpoint, nonce, issued, Kind::hello)};
    CHECK(cookies.verify(endpoint, proof, issued, Kind::hello));
    CHECK(cookies.verify(endpoint, proof, issued + 1, Kind::hello));
    CHECK_FALSE(cookies.verify(endpoint, proof, issued + 513, Kind::hello));
    CHECK_FALSE(cookies.verify(endpoint, proof, issued, Kind::adminHello));
    CHECK_FALSE(cookies.verify({endpoint.ipv4, 5701}, proof, issued, Kind::hello));
    CHECK_FALSE(Cookies{}.verify(endpoint, proof, issued, Kind::hello));
}

TEST_CASE("authenticated UDP headers carry a sequence and ack with a replay window")
{
    const auto key = random_tag();
    auto packet = seal(Kind::input, {12, 100, 75}, "inputs", key);
    Header header;
    Reader payload({});
    REQUIRE(open(Kind::input, packet, key, header, payload));
    CHECK(header.session == 12);
    CHECK(header.sequence == 100);
    CHECK(header.ack == 75);
    CHECK(payload.rest == "inputs");
    CHECK_FALSE(open(Kind::snapshot, packet, key, header, payload));
    packet.back() ^= 1;
    CHECK_FALSE(open(Kind::input, packet, key, header, payload));
    CHECK_THROWS(static_cast<void>(
        seal(Kind::input, {12, 100, 75}, std::string(maxDatagram, 'a'), key)));

    ReceiveWindow window;
    CHECK_FALSE(window.accept(0));
    CHECK(window.accept(100));
    CHECK(window.accept(98));
    CHECK_FALSE(window.accept(98));
    CHECK(window.accept(37));
    CHECK_FALSE(window.accept(36));
    CHECK(window.accept(164));
    CHECK_FALSE(window.accept(100));
}

TEST_CASE("short and truncated UDP status requests elicit no reply")
{
    using namespace std::chrono_literals;
    const UdpSocket client;
    UdpSocket server;
    server.bind(0, true);
    const auto endpoint = UdpSocket::resolve("127.0.0.1", server.port());
    auto oversized = std::string(av::server::statusQuery);
    oversized.push_back('\0');
    REQUIRE(client.send(endpoint, av::server::statusPrefix));
    REQUIRE(client.send(endpoint, oversized));
    REQUIRE(client.send(endpoint, av::server::statusQuery));

    std::array<char, maxDatagram> buffer{};
    UdpEndpoint from{};
    int statuses = 0;
    std::vector<std::string> replies;
    const auto deadline = std::chrono::steady_clock::now() + 200ms;
    while (std::chrono::steady_clock::now() < deadline) {
        av::server::handle_status_requests(server, [&] {
            ++statuses;
            return std::string{"{\"status\":\"ready\"}"};
        });
        while (const auto reply = client.receive(buffer, from)) {
            CHECK(from == endpoint);
            replies.emplace_back(*reply);
        }
        std::this_thread::sleep_for(1ms);
    }
    CHECK(statuses == 1);
    REQUIRE(replies.size() == 1);
    CHECK(replies.front() == "{\"status\":\"ready\"}");
}
