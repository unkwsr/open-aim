#pragma once

#include "client.hpp"
#include "av/input/raw_input.hpp"
#include "av/net/client.hpp"
#include "av/net/udp_socket.hpp"

#include <bitset>

namespace aimval {

struct LocalDuel;

struct RoomConnection {
    std::string code, map, mode, weapon;
    av::net::RoomToken token;
    av::net::UdpEndpoint server;
    std::shared_ptr<av::net::MovementMap> terrain;
    std::shared_ptr<LocalDuel> local;
};

[[nodiscard]] RoomConnection connect_room(const std::filesystem::path& root, RoomRequest request);
[[nodiscard]] RoomConnection renew_room_token(const std::filesystem::path& root,
                                              RoomConnection connection);

class OnlineSession {
public:
    OnlineSession(RoomConnection connection, const std::filesystem::path& root);
    ~OnlineSession();

    bool step(const av::InputSample&, const PlayerSettings&, const Settings&, double elapsed,
              const std::optional<av::net::ShotView>& displayed, bool active);
    [[nodiscard]] av::MapCamera camera(double fov) const;
    [[nodiscard]] av::ViewmodelInput weapon_view() const;
    [[nodiscard]] std::optional<av::net::RemoteView> remote_view() const;
    [[nodiscard]] bool scoped() const;
    [[nodiscard]] std::string status() const;
    [[nodiscard]] const av::net::Client& client() const { return client_; }
    [[nodiscard]] const av::sim::MovementRules& rules() const { return rules_; }
    [[nodiscard]] const std::string& mode() const { return connection_.mode; }
    [[nodiscard]] const std::string& code() const { return connection_.code; }
    [[nodiscard]] const std::string& weapon() const { return connection_.weapon; }
    [[nodiscard]] bool preview() const { return bool(connection_.local); }

private:
    RoomConnection connection_;
    av::sim::MovementRules rules_;
    av::sim::WeaponRules weapons_;
    const av::sim::WeaponDefinition& weapon_;
    av::sim::WeaponState gun_;
    av::sim::ShotRandom spread_{0};
    std::optional<av::net::UdpSocket> socket_;
    av::net::Client client_;
    av::sim::TickAccumulator ticks_;
    av::net::Tick tick_{};
    av::ViewAngles view_;
    std::bitset<257> held_;
    std::optional<std::uint32_t> round_;
    bool jump_{}, click_{}, reload_{};
};

}
