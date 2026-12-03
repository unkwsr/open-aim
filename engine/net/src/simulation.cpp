#include "av/net/simulation.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace av::net {
namespace {

double ray_distance(const std::array<double, 3>& origin,
                    const std::array<double, 3>& direction, const Bounds& bounds)
{
    double enter = 0;
    double exit = std::numeric_limits<double>::infinity();
    for (std::size_t axis = 0; axis < origin.size(); ++axis) {
        if (direction[axis] == 0) {
            if (origin[axis] < bounds.min[axis] || origin[axis] > bounds.max[axis]) {
                return std::numeric_limits<double>::infinity();
            }
            continue;
        }
        const double a = (bounds.min[axis] - origin[axis]) / direction[axis];
        const double b = (bounds.max[axis] - origin[axis]) / direction[axis];
        enter = std::max(enter, std::min(a, b));
        exit = std::min(exit, std::max(a, b));
    }
    return enter <= exit ? enter : std::numeric_limits<double>::infinity();
}

std::uint64_t trace_players(const std::array<double, 3>& origin,
                            const std::array<double, 3>& direction,
                            std::uint64_t shooter, const Hitboxes& targets)
{
    double nearest = std::numeric_limits<double>::infinity();
    std::uint64_t hit = 0;
    for (const auto& target : targets) {
        if (target.id == 0 || target.id == shooter) continue;
        for (std::size_t i = 0; i < target.count; ++i) {
            const double distance = ray_distance(origin, direction, target.bounds[i]);
            if (distance < nearest) {
                nearest = distance;
                hit = target.id;
            }
        }
    }
    return hit;
}

class MovementRoom final : public RoomSimulation {
public:
    MovementRoom(std::shared_ptr<const MovementMap> map, const sim::MovementRules& rules)
        : map_(std::move(map)), rules_(rules) {}

    PlayerStates step(Tick, const std::array<PlayerMove, roomCapacity>& moves) override
    {
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const auto& [id, input] = moves[i];
            auto& state = players_[i];
            if (id == 0) {
                state = {};
                continue;
            }
            if (state.id != id || state.movement.inKillVolume) state = {id, map_->spawns[i]};
            state = predict_movement(state, input, rules_, map_->collision);
        }
        return players_;
    }

    Hitboxes hitboxes(const PlayerStates& states) const override
    {
        Hitboxes result{};
        const auto& capsule = rules_.capsule();
        for (std::size_t i = 0; i < states.size(); ++i) {
            const auto& state = states[i];
            if (state.id == 0) continue;
            const auto& p = state.movement.position;
            const double radius = capsule.radius;
            const auto eye = rules_.interpolate(state.movement, state.movement, 1).eye;
            result[i].id = state.id;
            result[i].count = 1;
            result[i].bounds[0] = {{p.x - radius, p.y, p.z - radius},
                                   {p.x + radius, eye.y + radius, p.z + radius}};
        }
        return result;
    }

    std::uint64_t fire(const PlayerMove& shooter, sim::ShotInput,
                      const Hitboxes& targets) override
    {
        const auto player = std::ranges::find(players_, shooter.id, &PlayerState::id);
        if (player == players_.end()) return 0;
        const auto pose = rules_.interpolate(player->movement, player->movement, 1);
        const auto [yaw, pitch] = pose.view;
        const std::array origin{pose.eye.x, pose.eye.y, pose.eye.z};
        const std::array direction{-std::cos(pitch) * std::sin(yaw),
                                   std::sin(pitch), -std::cos(pitch) * std::cos(yaw)};
        return trace_players(origin, direction, shooter.id, targets);
    }

private:
    std::shared_ptr<const MovementMap> map_;
    const sim::MovementRules& rules_;
    PlayerStates players_{};
};

// Placeholder only: integer movement, a small box per player and a single ray.
class PlaceholderMover final : public RoomSimulation {
public:
    PlayerStates step(Tick, const std::array<PlayerMove, roomCapacity>& moves) override
    {
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const auto& [id, input] = moves[i];
            auto& state = players_[i];
            if (state.id != id) {
                state = {id, 0, 0};
            }
            if (id != 0) {
                state = predict_placeholder_move(state, input);
            }
        }
        return players_;
    }

    Hitboxes hitboxes(const PlayerStates& state) const override
    {
        constexpr double halfSize = 2;
        Hitboxes result{};
        for (std::size_t i = 0; i < state.size(); ++i) {
            const auto& player = state[i];
            if (player.id == 0) continue;
            result[i].id = player.id;
            result[i].count = 1;
            const auto& p = player.movement.position;
            result[i].bounds[0] = {{p.x - halfSize, p.y - halfSize, -halfSize},
                                   {p.x + halfSize, p.y + halfSize, halfSize}};
        }
        return result;
    }

    std::uint64_t fire(const PlayerMove& shooter, sim::ShotInput,
                      const Hitboxes& targets) override
    {
        const auto player = std::ranges::find(players_, shooter.id, &PlayerState::id);
        if (player == players_.end()) return 0;

        constexpr double radiansPerUnit = 2 * std::numbers::pi / 65536;
        const double yaw = shooter.input.yaw * radiansPerUnit;
        const double pitch = shooter.input.pitch * radiansPerUnit;
        const auto& p = player->movement.position;
        const std::array origin{p.x, p.y, 0.0};
        const std::array direction{std::cos(pitch) * std::cos(yaw),
                                   std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
        return trace_players(origin, direction, shooter.id, targets);
    }

private:
    PlayerStates players_{};
};

} // namespace

PlayerState predict_placeholder_move(PlayerState state, const sim::PlayerInput& input)
{
    state.movement.position.x += input.moveAxes[0];
    state.movement.position.y += input.moveAxes[1];
    return state;
}

std::unique_ptr<RoomSimulation> make_placeholder_simulation(std::string_view, std::string_view)
{
    return std::make_unique<PlaceholderMover>();
}

PlayerState predict_movement(PlayerState state, const sim::PlayerInput& input,
                             const sim::MovementRules& rules, const sim::CollisionWorld& world,
                             std::string_view weapon, double zoomMoveRatio)
{
    rules.step(state.movement, input, world, {rules.weapon_run_speed(weapon), zoomMoveRatio});
    return state;
}

std::unique_ptr<RoomSimulation> make_movement_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& rules)
{
    return std::make_unique<MovementRoom>(std::move(map), rules);
}

} // namespace av::net
