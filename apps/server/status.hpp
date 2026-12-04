#pragma once

#include "av/net/map_assets.hpp"
#include "av/net/transport.hpp"
#include "tick_scheduler.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace av::server {

inline constexpr std::string_view statusPrefix = "AIMVAL_STATUS v1";
inline constexpr auto statusPadding = [] {
    std::array<char, net::maxDatagram> bytes{};
    std::copy(statusPrefix.begin(), statusPrefix.end(), bytes.begin());
    return bytes;
}();
inline constexpr std::string_view statusQuery(statusPadding.data(), statusPadding.size());

struct Config {
    std::string name = "AimVal";
    int maxRooms = 16;
};

inline nlohmann::json status_json(const Config& config, std::string_view version,
                                  std::string_view commit, std::uint64_t tick,
                                  std::chrono::seconds uptime, std::size_t rooms = 0)
{
    return {
        {"name", config.name},
        {"version", version},
        {"commit", commit},
        {"tick", tick},
        {"uptimeSeconds", uptime.count()},
        {"tickRate", tickRate},
        {"rooms", rooms},
        {"maxRooms", config.maxRooms},
        {"gameUdpVersion", net::gameUdpVersion},
        {"movementRuleset", net::networkMovementRuleset},
        {"adminProtocolVersion", net::adminProtocolVersion},
    };
}

template <class Status>
bool respond_to_status(const net::UdpSocket& socket, net::UdpEndpoint from,
                       std::string_view packet, Status make_status)
{
    if (packet != statusQuery) {
        return false;
    }
    const auto reply = make_status();
    if (reply.size() <= packet.size()) {
        static_cast<void>(socket.send(from, reply));
    }
    return true;
}

template <class Receive>
void receive_datagrams(const net::UdpSocket& socket, int budget, Receive receive)
{
    std::array<char, net::maxDatagram> buffer{};
    net::UdpEndpoint sender{};
    for (int i = 0; i < budget; ++i) {
        const auto packet = socket.receive(buffer, sender);
        if (!packet) {
            break;
        }
        if (!packet->empty()) {
            receive(sender, *packet);
        }
    }
}

template <class Status>
void handle_status_requests(const net::UdpSocket& socket, Status make_status)
{
    receive_datagrams(socket, 8, [&](net::UdpEndpoint from, std::string_view packet) {
        respond_to_status(socket, from, packet, make_status);
    });
}

} // namespace av::server
