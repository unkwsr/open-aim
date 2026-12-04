#pragma once

#include "av/net/transport.hpp"

#include <nlohmann/json.hpp>

#include <stdexcept>

namespace av::net {

inline constexpr int lobbyApiVersion = 2;

inline void require_lobby_protocols(const nlohmann::json& health)
{
    const auto matches = [&](const char* field, std::string_view expected) {
        const auto entry = health.find(field);
        if (entry == health.end()) return false;
        const auto* version = entry->get_ptr<const std::string*>();
        return version && *version == expected;
    };
    if (!health.is_object() || !health.contains("ok") || health["ok"] != true ||
        !health.contains("lobbyApiVersion") || !health["lobbyApiVersion"].is_number_integer() ||
        health["lobbyApiVersion"] != lobbyApiVersion ||
        !matches("gameUdpVersion", gameUdpVersion) ||
        !matches("adminProtocolVersion", adminProtocolVersion)) {
        throw std::runtime_error("Update AimVal to join");
    }
}

} // namespace av::net
