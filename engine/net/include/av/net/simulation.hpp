#pragma once

#include "av/net/rewind.hpp"
#include "av/sim/hitscan.hpp"

#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <vector>

namespace av::net {

struct PlayerMove {
    std::uint64_t id = 0;
    sim::PlayerInput input;
};

using PredictMove = std::function<PlayerState(PlayerState, const sim::PlayerInput&)>;

[[nodiscard]] PlayerState predict_placeholder_move(PlayerState state, const sim::PlayerInput& input);

struct DuelTiming {
    std::optional<Tick> freeze;
    std::optional<Tick> limit;
};

class RoomSimulation {
public:
    virtual ~RoomSimulation() = default;
    virtual PlayerStates step(Tick tick, const std::array<PlayerMove, roomCapacity>& moves) = 0;
    virtual Hitboxes hitboxes(const PlayerStates& state) const = 0;
    virtual std::uint64_t fire(const PlayerMove& shooter, sim::ShotInput shot,
                               const Hitboxes& targets) = 0;
    virtual bool continuing_burst(std::size_t) const { return false; }
    virtual void set_skins(std::size_t, const SlotSkins&) {}
    virtual void finish_tick() {}
    virtual std::span<const EventPayload> events() const { return {}; }
    virtual void personalize(Snapshot&, std::size_t) const {}
    [[nodiscard]] virtual std::uint32_t round() const { return 0; }
    [[nodiscard]] virtual bool finished() const { return false; }
    [[nodiscard]] virtual const DuelState* duel_state() const { return nullptr; }
    virtual void wait_for_reconnect(Tick = 0) {}
    virtual void end_session(Tick = 0) {}
    virtual bool request_map(std::string_view) { return false; }
    virtual void duel_control(std::size_t, DuelControl, const DuelState&, Tick, std::string_view = {}) {}
    [[nodiscard]] virtual std::vector<DuelFlag> take_flags() { return {}; }
    virtual void fail_flag(const DuelFlag&) {}
    virtual void set_solo(bool) {}
    virtual bool set_duel_timing(DuelTiming timing) { return !timing.freeze && !timing.limit; }
    [[nodiscard]] virtual std::size_t duel_storage_bytes() const { return 0; }
    [[nodiscard]] virtual std::string_view setup_id() const { return {}; }
    [[nodiscard]] virtual const sim::ProjectileWorld* projectile_world() const { return nullptr; }
};

using SimulationFactory = std::function<std::unique_ptr<RoomSimulation>(
    std::string_view map, std::string_view mode)>;

// The admin client retries with the same nonce while collision loads.
struct MapLoading {};
struct NoPlayableScenes {};
struct MapBusy {};
struct RulesetMissing : std::runtime_error {
    std::filesystem::path path;
    explicit RulesetMissing(std::filesystem::path missingPath)
        : std::runtime_error("Missing ruleset file: " + missingPath.string()),
          path(std::move(missingPath)) {}
};

struct MovementMap {
    sim::CollisionWorld collision;
    std::array<sim::PlayerState, roomCapacity> spawns;
    sim::ProjectileWorld projectiles{};
};

[[nodiscard]] PlayerState predict_movement(PlayerState state, const sim::PlayerInput& input,
                                            const sim::MovementRules& rules,
                                            const sim::CollisionWorld& world,
                                            std::string_view weapon = "vandal",
                                            double zoomMoveRatio = 1);
[[nodiscard]] std::unique_ptr<RoomSimulation> make_movement_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& rules);

[[nodiscard]] std::unique_ptr<RoomSimulation> make_placeholder_simulation(std::string_view map,
                                                                         std::string_view mode);

} // namespace av::net
