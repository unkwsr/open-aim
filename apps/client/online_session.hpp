#pragma once

#include "client.hpp"
#include "drill_session.hpp"
#include "av/input/raw_input.hpp"
#include "av/net/client.hpp"
#include "av/net/duels.hpp"
#include "av/net/udp_socket.hpp"
#include "viewmodel/procedural.hpp"

#include <bitset>
#include <future>

namespace aimval {

struct LocalDuel;

struct RoomConnection {
    std::string code, map, mode, weapon;
    av::net::RoomToken token;
    av::net::UdpEndpoint server;
    std::shared_ptr<av::net::MovementMap> terrain;
    std::shared_ptr<LocalDuel> local;
    std::string ticket;
    bool bot{};
};

[[nodiscard]] nlohmann::json duel_lobby_request(const std::filesystem::path& root,
                                                const nlohmann::json& command,
                                                std::wstring_view lobby_override);
[[nodiscard]] RoomConnection connect_room(const std::filesystem::path& root, RoomRequest request,
                                          std::wstring_view lobby_override);
[[nodiscard]] RoomConnection connect_local_duel(const std::filesystem::path& root,
    RoomRequest request, std::shared_ptr<av::net::MovementMap> terrain = {},
    std::optional<std::uint32_t> seed = std::nullopt,
    av::net::LoadDuelMap load_map = {});
[[nodiscard]] RoomConnection renew_room_token(const std::filesystem::path& root,
                                              RoomConnection connection,
                                              std::wstring_view lobby_override);
[[nodiscard]] std::shared_ptr<av::net::MovementMap> load_online_terrain(
    const std::filesystem::path& root, std::string_view map);

class OnlineSession {
public:
    OnlineSession(RoomConnection connection, const std::filesystem::path& root);
    ~OnlineSession();

    bool step(const av::InputSample&, const PlayerSettings&, const Settings&, double elapsed,
              const std::optional<av::net::ShotView>& displayed, bool active,
              DrillAudio* audio = nullptr);
    [[nodiscard]] double alpha() const { return std::clamp(ticks_.alpha(), 0.0, 1.0); }
    [[nodiscard]] av::MapCamera camera(double fov) const;
    [[nodiscard]] av::MapCamera camera(double fov, double alpha) const;
    [[nodiscard]] av::ViewmodelInput weapon_view() const;
    [[nodiscard]] av::ViewmodelInput weapon_view(double alpha) const;
    [[nodiscard]] std::optional<av::net::RemoteView> remote_view() const;
    [[nodiscard]] SessionPresentation presentation(
        const av::MapCamera&, const std::optional<av::net::RemoteView>&) const;
    [[nodiscard]] double seconds() const { return tick_ * av::sim::tick_seconds; }
    [[nodiscard]] std::string status() const;
    [[nodiscard]] const av::net::Client& client() const { return client_; }
    [[nodiscard]] const av::sim::MovementRules& rules() const { return rules_; }
    [[nodiscard]] const std::string& mode() const { return connection_.mode; }
    [[nodiscard]] const std::string& map() const { return connection_.map; }
    [[nodiscard]] const std::string& code() const { return connection_.code; }
    [[nodiscard]] const std::string& weapon() const { return connection_.weapon; }
    [[nodiscard]] int active_slot() const { return active_slot_; }
    [[nodiscard]] int magazine() const { return gun_.magazine; }
    [[nodiscard]] int reserve() const { return weapon_.reserveAmmo; }
    [[nodiscard]] bool preview() const { return bool(connection_.local); }
    [[nodiscard]] bool minimap_enemy_visible() const { return enemy_visible_on_minimap_; }
    [[nodiscard]] bool has_staged_map() const { return staged_map_.has_value(); }
    [[nodiscard]] const std::shared_ptr<av::net::MovementMap>& terrain() const
    {
        return connection_.terrain;
    }
    void stage_map(std::uint32_t loadId, std::string map,
                   std::shared_ptr<av::net::MovementMap> terrain);
    void fail_map_load(std::uint32_t load_id);

private:
    RoomConnection connection_;
    struct StagedMap {
        std::uint32_t load_id;
        std::string name;
        std::shared_ptr<av::net::MovementMap> terrain;
    };
    std::optional<StagedMap> staged_map_;
    av::sim::MovementRules rules_;
    av::sim::WeaponRules weapons_;
    const av::sim::WeaponDefinition& weapon_;
    int active_slot_{0};
    av::sim::WeaponState gun_;
    av::sim::WeaponState previous_gun_;
    av::sim::PlayerState previous_movement_;
    av::vm::AimSway aim_spring_;
    av::vm::LandingCameraShake land_shake_;
    std::optional<double> last_spring_yaw_, last_spring_pitch_;
    av::sim::ShotRandom spread_{0};
    DrillShotEffects shot_effects_;
    std::uint64_t shots_{};
    std::optional<av::net::UdpSocket> socket_;
    av::net::Client client_;
    av::sim::TickAccumulator ticks_;
    av::net::Tick tick_{};
    av::ViewAngles view_;
    std::bitset<257> held_;
    std::optional<std::uint32_t> round_;
    av::net::SightTracker sight_tracker_;
    bool enemy_visible_on_minimap_{false};
    av::sim::Vec3 round_spawn_{};
    av::net::Tick round_start_tick_{0};
    std::future<void> history_write_;
    std::uint32_t recorded_map_generation_{}, recorded_round_{};
    bool jump_{}, click_{}, reload_{}, ads_toggled_{}, walk_held_{}, crouch_held_{};
};

}
