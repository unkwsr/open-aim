#include "av/net/duels.hpp"
#include "av/net/moves.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <stdexcept>

namespace av::net {
namespace {

class DuelRoom final : public RoomSimulation {
public:
    DuelRoom(std::shared_ptr<const MovementMap> map, const sim::MovementRules& movement,
             std::shared_ptr<const DuelRules> rules,
             std::shared_ptr<const std::vector<DuelSetup>> setups, std::uint32_t seed,
             std::string_view weapon, double armor)
        : map_(std::move(map)), movement_(movement), rules_(std::move(rules)),
          setups_(std::move(setups)), random_(seed), weapon_(rules_->weapons.weapon(weapon)),
          startingArmor_(armor) {}

    PlayerStates step(Tick now, const std::array<PlayerMove, roomCapacity>& moves) override
    {
        now_ = now;
        moves_ = moves;
        fired_ = {};
        pendingDamage_ = {};
        if (moves[0].id == 0 || moves[1].id == 0) {
            if (state_.round != 0 && state_.phase != DuelPhase::waiting)
                state_.phase = DuelPhase::complete;
            for (std::size_t i = 0; i < moves.size(); ++i) {
                if (moves[i].id == 0) players_[i] = {};
            }
            return players_;
        }
        if (state_.phase == DuelPhase::complete) return players_;
        if (state_.phase != DuelPhase::waiting && previousIds_[0] != 0 &&
            (moves[0].id != previousIds_[0] || moves[1].id != previousIds_[1])) {
            state_.phase = DuelPhase::complete;
            return players_;
        }
        if (state_.phase == DuelPhase::waiting ||
            (state_.phase == DuelPhase::result && now >= state_.deadline)) {
            begin_round();
            return players_;
        }
        if (state_.phase == DuelPhase::freeze && now >= state_.deadline) {
            state_.phase = DuelPhase::fight;
            fightStart_ = now;
            state_.deadline = now + (*setups_)[setup_].limit;
        }
        if (state_.phase == DuelPhase::fight && now >= state_.deadline) {
            conclude(0);
        }
        for (std::size_t i = 0; i < players_.size(); ++i) {
            auto& p = players_[i];
            if (state_.phase == DuelPhase::freeze) {
                const auto& input = moves[i].input;
                constexpr double radians = 2 * std::numbers::pi / 65536;
                p.movement.view = {input.yaw * radians,
                                   std::clamp(input.pitch * radians, -std::numbers::pi / 2,
                                              std::numbers::pi / 2)};
            } else if (state_.phase == DuelPhase::fight) {
                const auto& input = moves[i].input;
                sim::update_weapon_zoom(weapons_[i], weapon_, (input.buttons & aimButton) != 0 ? 1 : 0);
                p = predict_movement(p, input, movement_, map_->collision, weapon_.id,
                                     sim::weapon_movement_ratio(weapons_[i], weapon_));
            }
        }
        if (state_.phase == DuelPhase::fight) {
            const bool visible = duel_visible(map_->projectiles, eye(0), eye(1));
            visible_.fill(visible);
            if (visible) {
                for (auto& sight : firstSight_) {
                    if (!sight) sight = now;
                }
            }
        }
        return players_;
    }

    Hitboxes hitboxes(const PlayerStates& players) const override
    {
        Hitboxes result{};
        for (std::size_t i = 0; i < players.size(); ++i) {
            if (players[i].id != 0 && state_.phase == DuelPhase::fight) {
                result[i].id = players[i].id;
                result[i].pose = players[i].movement;
            }
        }
        return result;
    }

    std::uint64_t fire(const PlayerMove& shooter, sim::ShotInput, const Hitboxes& targets) override
    {
        if (state_.phase != DuelPhase::fight) return 0;
        const std::size_t i = shooter.id == players_[0].id ? 0 : 1;
        if (fired_[i] || shooter.id != players_[i].id) return 0;
        fired_[i] = true;
        const auto shot = advance_weapon(i, true);
        if (!shot) return 0;
        if (firstSight_[i] && !reaction_[i]) {
            reaction_[i] = static_cast<std::uint16_t>(now_ - *firstSight_[i]);
        }

        const std::size_t other = 1 - i;
        const auto& target = targets[other];
        if (!target.pose || target.id != players_[other].id) return 0;
        const auto& p = *target.pose;
        sim::DrillBodies::Shapes storage;
        const auto shapes = rules_->bodies.place(
            body_, {p.position, p.view.yaw, 1, p.crouchAmount}, storage);
        const std::array actors{sim::ShotTarget{1, shapes}};
        const auto resolved = sim::resolve_weapon_shot(map_->projectiles, rules_->weapons,
                                                       weapon_, *shot, actors);
        double damage = 0;
        for (const auto& pellet : resolved.pellets) {
            if (pellet.first && pellet.first->actor) damage += pellet.first->damage;
            for (const auto& impact : pellet.additional) {
                if (impact.actor) damage += impact.damage;
            }
        }
        pendingDamage_[other] += damage;
        return damage > 0 ? target.id : 0;
    }

    void finish_tick() override
    {
        if (state_.phase != DuelPhase::fight) return;
        for (std::size_t i = 0; i < players_.size(); ++i) {
            if (!fired_[i]) static_cast<void>(advance_weapon(i, false));
            const auto absorbed = std::min(armor_[i], pendingDamage_[i] * rules_->absorption);
            const auto lost = std::min(health_[i], pendingDamage_[i] - absorbed);
            health_[i] -= lost;
            armor_[i] -= absorbed;
            damage_[1 - i] += lost + absorbed;
        }
        const auto dead = [&](std::size_t i) {
            return health_[i] <= 0 || players_[i].movement.inKillVolume;
        };
        if (dead(0) || dead(1)) {
            conclude(dead(0) == dead(1) ? 0 : (dead(0) ? 2 : 1));
        }
    }

    void personalize(Snapshot& snapshot, std::size_t i) const override
    {
        auto view = state_;
        view.slot = static_cast<std::uint8_t>(i);
        view.attacker = state_.round != 0 && i == attacker_;
        if (state_.round != 0) {
            const auto peek = (*setups_)[setup_].sides[view.attacker ? 0 : 1].peek;
            view.peek = {static_cast<std::int32_t>(std::lround(peek.x * 1000)),
                         static_cast<std::int32_t>(std::lround(peek.z * 1000))};
        }
        if (state_.phase != DuelPhase::fight || !visible_[i]) snapshot.players[1 - i] = {};
        snapshot.duel = view;
    }

    std::uint32_t round() const override { return state_.round; }
    bool finished() const override { return state_.phase == DuelPhase::complete; }
    const DuelState* duel_state() const override { return &state_; }
    void wait_for_reconnect() override
    {
        if (!finished()) state_.phase = DuelPhase::waiting;
    }
    void end_session() override { state_.phase = DuelPhase::complete; }
    std::size_t duel_storage_bytes() const override { return sizeof(*this); }
    std::string_view setup_id() const override { return (*setups_)[setup_].id; }

private:
    double sample(double low, double high)
    {
        return std::lerp(low, high, std::generate_canonical<double, 53>(random_));
    }

    bool eligible(std::size_t i) const
    {
        return i != recent_[0] && (setups_->size() <= 2 || i != recent_[1]);
    }

    void begin_round()
    {
        double total = 0;
        for (std::size_t i = 0; i < setups_->size(); ++i) {
            if (eligible(i)) total += (*setups_)[i].weight;
        }
        if (total > 0) {
            double remaining = sample(0, total);
            for (std::size_t i = 0; i < setups_->size(); ++i) {
                if (!eligible(i)) continue;
                setup_ = i;
                remaining -= (*setups_)[i].weight;
                if (remaining < 0) break;
            }
        }
        recent_ = {setup_, recent_[0]};
        const auto& setup = (*setups_)[setup_];
        attacker_ = random_() & 1;
        ++state_.round;
        state_.phase = DuelPhase::freeze;
        state_.deadline = now_ + setup.freeze;
        firstSight_ = {};
        reaction_ = {};
        damage_ = {};
        health_.fill(rules_->health);
        armor_.fill(startingArmor_);
        const auto& capsule = movement_.capsule();
        const sim::Vec3 lift(0, capsule.halfHeight, 0);
        for (std::size_t i = 0; i < players_.size(); ++i) {
            const auto& side = setup.sides[i == attacker_ ? 0 : 1];
            sim::PlayerState p;
            p.position = {sample(side.low.x, side.high.x), sample(side.low.y, side.high.y),
                          sample(side.low.z, side.high.z)};
            const auto ground = map_->collision.move(p.position + lift, {}, capsule, true);
            p.position = ground.center - lift;
            p.grounded = ground.grounded;
            p.view.yaw = sample(side.yawLow, side.yawHigh);
            players_[i] = {moves_[i].id, p};
            previousIds_[i] = moves_[i].id;
            weapons_[i] = sim::equip_weapon(weapon_);
            spread_[i] = sim::ShotRandom(static_cast<std::uint32_t>(random_()));
        }
    }

    sim::Vec3 eye(std::size_t i) const
    {
        const auto& p = players_[i].movement;
        return movement_.interpolate(p, p, 1).eye;
    }

    std::optional<sim::WeaponShot> advance_weapon(std::size_t i, bool fire)
    {
        const auto& p = players_[i].movement;
        sim::WeaponInput input;
        input.fire = fire;
        input.reload = (moves_[i].input.buttons & reloadButton) != 0;
        input.crouchHeld =
            (moves_[i].input.buttons & static_cast<std::uint32_t>(sim::MoveButton::crouch)) != 0;
        return sim::step_weapon(weapons_[i], weapon_, input, p, eye(i), spread_[i]);
    }

    void conclude(std::uint8_t winner)
    {
        auto& result = state_.result;
        result = {state_.round, static_cast<std::uint16_t>(setup_), winner};
        result.duration = static_cast<std::uint16_t>(now_ - fightStart_);
        for (std::size_t i = 0; i < roomCapacity; ++i) {
            result.damage[i] = static_cast<std::uint16_t>(
                std::clamp(std::lround(damage_[i] * 100), 0L, 65535L));
            result.reaction[i] = reaction_[i].value_or(UINT16_MAX);
        }
        state_.phase = DuelPhase::result;
        if (winner != 0 && ++state_.score[winner - 1] == rules_->targetScore) {
            state_.phase = DuelPhase::complete;
        }
        state_.deadline = now_ + rules_->resultTicks;
    }

    std::shared_ptr<const MovementMap> map_;
    const sim::MovementRules& movement_;
    std::shared_ptr<const DuelRules> rules_;
    std::shared_ptr<const std::vector<DuelSetup>> setups_;
    std::mt19937 random_;
    const sim::WeaponDefinition& weapon_;
    double startingArmor_;
    sim::ActorBody body_;
    std::size_t attacker_{};
    DuelState state_;
    Tick now_ = 0, fightStart_ = 0;
    std::size_t setup_ = 0;
    std::array<std::size_t, 2> recent_{SIZE_MAX, SIZE_MAX};
    std::array<PlayerMove, roomCapacity> moves_;
    PlayerStates players_;
    std::array<std::uint64_t, roomCapacity> previousIds_{};
    std::array<sim::WeaponState, roomCapacity> weapons_;
    std::array<sim::ShotRandom, roomCapacity> spread_{sim::ShotRandom(0), sim::ShotRandom(0)};
    std::array<double, roomCapacity> health_, armor_, damage_, pendingDamage_;
    std::array<bool, roomCapacity> visible_{}, fired_{};
    std::array<std::optional<Tick>, roomCapacity> firstSight_;
    std::array<std::optional<std::uint16_t>, roomCapacity> reaction_;
};

} // namespace

std::unique_ptr<RoomSimulation> make_duel_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& movement,
    std::shared_ptr<const DuelRules> rules, std::shared_ptr<const std::vector<DuelSetup>> setups,
    std::uint32_t seed, std::string_view weapon)
{
    if (!map || !rules || !setups || setups->empty()) {
        throw std::invalid_argument("Duel rooms require a map, rules and setups");
    }
    const auto armor = rules->loadoutArmor.find(weapon);
    if (armor == rules->loadoutArmor.end()) throw std::invalid_argument("Unknown Duel loadout");
    return std::make_unique<DuelRoom>(std::move(map), movement, rules,
                                      std::move(setups), seed, weapon, armor->second);
}

} // namespace av::net
