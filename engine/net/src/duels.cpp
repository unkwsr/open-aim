#include "av/net/duels.hpp"
#include "av/net/moves.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>

namespace av::net {
namespace {

EventPoint event_point(sim::Vec3 v)
{
    return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}

std::uint16_t hundredths(double value)
{
    return static_cast<std::uint16_t>(std::clamp(std::lround(value * 100), 0L, 65535L));
}

struct PendingHit {
    std::uint32_t shot;
    sim::HitZone zone;
    double damage;
};

using enum DuelPhase;
constexpr Tick deathPresentation = 154;
constexpr Tick sceneTransition = 256;
constexpr unsigned phase_bit(DuelPhase phase) { return 1u << static_cast<unsigned>(phase); }

// Indexed by DuelPhase. Reconnect and termination use the same transitions as the tick.
constexpr std::array transitions{
    phase_bit(loading) | phase_bit(freeze) | phase_bit(complete),
    phase_bit(waiting) | phase_bit(freeze) | phase_bit(complete),
    phase_bit(waiting) | phase_bit(fight) | phase_bit(result) | phase_bit(paused) | phase_bit(complete),
    phase_bit(waiting) | phase_bit(death) | phase_bit(result) | phase_bit(paused) | phase_bit(complete),
    phase_bit(waiting) | phase_bit(result) | phase_bit(paused) | phase_bit(complete),
    phase_bit(waiting) | phase_bit(loading) | phase_bit(freeze) | phase_bit(complete),
    phase_bit(waiting) | phase_bit(freeze) | phase_bit(fight) | phase_bit(death) | phase_bit(complete),
    0u
};

class DuelRoom final : public RoomSimulation {
public:
    DuelRoom(DuelMap map, const sim::MovementRules& movement,
             std::shared_ptr<const DuelRules> rules, std::uint32_t seed, std::string_view weapon,
             double armor, std::string_view name, LoadDuelMap load, std::uint16_t sceneLimit)
        : map_(std::move(map)), loadMap_(std::move(load)), movement_(movement),
          rules_(std::move(rules)), random_(seed), weapon_(rules_->weapons.weapon(weapon)),
          startingArmor_(armor),
          slot_(weapon == "classic" || weapon == "ghost" || weapon == "sheriff" ? 2 : 1)
    {
        state_.map = name;
        state_.mapGeneration = 1;
        state_.sceneLimit = sceneLimit;
    }

    PlayerStates step(Tick now, const std::array<PlayerMove, roomCapacity>& moves) override
    {
        now_ = now;
        moves_ = moves;
        fired_ = {};
        events_.clear();
        for (auto& hits : pendingHits_) hits.clear();
        if (moves[0].id == 0 || moves[1].id == 0) {
            if (state_.phase != waiting) end_session();
            for (std::size_t i = 0; i < moves.size(); ++i) {
                if (moves[i].id == 0) players_[i] = {};
            }
            return players_;
        }
        if (finished()) return players_;
        if (state_.phase != waiting && previousIds_[0] != 0 &&
            (moves[0].id != previousIds_[0] || moves[1].id != previousIds_[1])) {
            end_session();
            return players_;
        }
        if (state_.phase == death && now >= state_.deadline) {
            transition(result);
            state_.deadline = state_.nextFreeze;
        }
        if (state_.phase == waiting || (state_.phase == result && now >= state_.deadline)) {
            if (sessionWon_) end_session();
            else if (state_.phase == waiting && requestedMap_.empty() && !state_.map.empty()) {
                requestedMap_ = state_.map;
                begin_load();
                pendingMap_ = map_;
            } else if (requestedMap_.empty()) begin_round();
            else begin_load();
            return players_;
        }
        if (state_.phase == loading) {
            advance_load();
            return players_;
        }
        if (state_.phase == paused) return players_;
        if ((state_.phase == freeze || state_.phase == fight)
            && (state_.votes == 3 || (solo_ && (state_.votes & 1) != 0))) {
            conclude(0, DuelEnd::skipped);
            return players_;
        }
        if (state_.phase == freeze && now >= state_.deadline) {
            transition(fight);
            fightStart_ = now;
            state_.deadline = now + scene_.limit;
        }
        if (state_.phase == fight && now >= state_.deadline) {
            conclude(0, DuelEnd::timeout);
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
                const bool grounded = p.movement.grounded;
                p = predict_movement(p, input, movement_, map_.movement->collision, weapon_.id,
                                     sim::weapon_movement_ratio(weapons_[i], weapon_));
                if (!grounded && p.movement.grounded) foley(i, FoleyCue::land);
                if (grounded && !p.movement.grounded && p.movement.velocity.y > 0)
                    foley(i, FoleyCue::jump);
            }
        }
        if (state_.phase == DuelPhase::fight) {
            for (std::size_t i = 0; i < roomCapacity; ++i) {
                const bool visible = duel_can_see(&map_.movement->projectiles, movement_,
                                                  players_[i].movement, players_[1 - i].movement);
                visible_[i] = visible;
                if (visible && !firstSight_[i]) firstSight_[i] = now;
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
        sim::DrillBodies::Shapes storage;
        std::span<const sim::HitShape> shapes;
        if (target.pose && target.id == players_[other].id) {
            const auto& p = *target.pose;
            shapes = rules_->bodies.place(body_, {p.position, p.view.yaw, 1, p.crouchAmount}, storage);
        }
        const std::array actors{sim::ShotTarget{1, shapes}};
        const auto resolved = sim::resolve_weapon_shot(map_.movement->projectiles, rules_->weapons,
                                                       weapon_, *shot, actors);
        if (resolved.pellets.empty()) return 0;
        const auto shotId = ++shotId_;
        const auto& primary = resolved.pellets[resolved.primary];
        ShotEvent trace{shotId, static_cast<std::uint8_t>(i), slot_, event_point(primary.origin),
                        event_point(primary.direction)};
        if (primary.first) {
            trace.impact = event_point(primary.first->point);
            trace.contact = true;
        }
        if (!primary.holes.empty()) {
            const auto& hole = primary.holes.front();
            const auto offset = hole.point - primary.origin;
            if (!primary.first || glm::dot(offset, offset) <= primary.first->distance
                                                             * primary.first->distance + 1e-6) {
                trace.impact = event_point(hole.point);
                trace.normal = event_point(hole.normal);
                trace.surface = static_cast<std::uint8_t>(primary.firstWallSurface);
                trace.contact = true;
            }
        }
        events_.emplace_back(trace);
        double damage = 0;
        const auto hit = [&](const sim::ShotImpact& impact) {
            if (impact.actor && impact.zone && impact.damage > 0) {
                pendingHits_[other].push_back({shotId, *impact.zone, impact.damage});
                damage += impact.damage;
            }
        };
        for (const auto& pellet : resolved.pellets) {
            if (pellet.first) hit(*pellet.first);
            for (const auto& impact : pellet.additional) hit(impact);
        }
        return damage > 0 ? target.id : 0;
    }

    void finish_tick() override
    {
        if (state_.phase != DuelPhase::fight) return;
        std::array<bool, roomCapacity> dead{}, lethalHit{}, headshots{};
        for (std::size_t i = 0; i < players_.size(); ++i) {
            if (!fired_[i]) static_cast<void>(advance_weapon(i, false));
            for (const auto& hit : pendingHits_[i]) {
                const auto absorbed = std::min(armor_[i], hit.damage * rules_->absorption);
                const auto lost = std::min(health_[i], hit.damage - absorbed);
                health_[i] -= lost;
                armor_[i] -= absorbed;
                damage_[1 - i] += lost + absorbed;
                if (lost > 0 && health_[i] <= 0) headshots[i] = hit.zone == sim::HitZone::head;
                events_.emplace_back(HitEvent{hit.shot, static_cast<std::uint8_t>(1 - i),
                    static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(hit.zone),
                    hundredths(lost + absorbed), hundredths(absorbed)});
            }
            lethalHit[i] = health_[i] <= 0;
            dead[i] = lethalHit[i] || players_[i].movement.inKillVolume;
            if (dead[i]) health_[i] = 0;
        }
        for (std::size_t victim = 0; victim < players_.size(); ++victim) {
            if (!dead[victim]) continue;
            const auto killer = 1 - victim;
            events_.emplace_back(KillEvent{static_cast<std::uint8_t>(killer),
                static_cast<std::uint8_t>(victim), hundredths(health_[killer]),
                hundredths(armor_[killer]), headshots[victim],
                lethalHit[victim] ? weapon_.id : std::string{}, {}});
        }
        if (dead[0] || dead[1])
            conclude(dead[0] == dead[1] ? 0 : (dead[0] ? 2 : 1), DuelEnd::elimination);
    }

    std::span<const EventPayload> events() const override { return events_; }

    void personalize(Snapshot& snapshot, std::size_t i) const override
    {
        auto view = state_;
        view.slot = static_cast<std::uint8_t>(i);
        view.attacker = state_.round != 0 && i == attacker_;
        if (state_.round != 0) {
            const auto peek = scene_.sides[view.attacker ? 0 : 1].peek;
            view.peek = {static_cast<std::int32_t>(std::lround(peek.x * 1000)),
                         static_cast<std::int32_t>(std::lround(peek.z * 1000))};
            view.enemyPulse = enemyPulse_[i];
        }
        if (state_.round == 0)
            snapshot.players[1 - i] = {};
        for (std::size_t seat = 0; seat < roomCapacity; ++seat) {
            if (!snapshot.players[seat].id) continue;
            const auto& w = weapons_[seat];
            const auto remaining = [&](std::int64_t end) {
                return static_cast<std::uint16_t>(std::clamp<std::int64_t>(end - w.tick, 0, 65535));
            };
            snapshot.players[seat].weapon = {
                static_cast<std::uint8_t>(w.stance), slot_, static_cast<std::uint8_t>(w.zoomLevel),
                static_cast<std::uint8_t>(w.burstRemaining), static_cast<std::uint16_t>(w.magazine),
                static_cast<std::uint16_t>(std::lround(std::clamp(w.adsAmount, 0.0, 1.0) * 65535)),
                remaining(w.reloadEndTick), remaining(w.equipReadyTick), remaining(w.zoomUnlockTick),
                hundredths(health_[seat]), hundredths(armor_[seat])
            };
        }
        snapshot.duel = view;
    }

    std::uint32_t round() const override { return state_.round; }
    bool finished() const override { return state_.phase == DuelPhase::complete; }
    const DuelState* duel_state() const override { return &state_; }
    void wait_for_reconnect() override
    {
        if (!transition(waiting)) return;
        clear_load();
        state_.deadline = 0;
        state_.paused = false;
        state_.votes = 0;
        previousIds_ = {};
    }
    void end_session() override
    {
        if (!transition(complete)) return;
        clear_load();
        state_.deadline = 0;
        state_.paused = false;
        state_.votes = 0;
    }
    bool request_map(std::string_view name) override
    {
        if (!loadMap_ || finished() || state_.phase == loading || name.empty()
            || name.size() > maxDuelMapId || name == state_.map) return false;
        requestedMap_ = name;
        return true;
    }
    void duel_control(std::size_t seat, DuelControl command, const DuelState& seen, Tick now) override
    {
        if (seat >= roomCapacity) return;
        const auto bit = static_cast<std::uint8_t>(1u << seat);
        if (state_.phase == loading && seen.phase == loading && seen.loadId == state_.loadId) {
            if (command == DuelControl::mapReady) mapReady_ |= bit;
            if (command == DuelControl::mapFailed) state_.deadline = now;
        }
        if (seen.round == 0 || seen.round != state_.round || seen.mapGeneration != state_.mapGeneration)
            return;
        const auto phase = state_.phase;
        const bool playing = phase == freeze || phase == fight;
        if (command == DuelControl::skip && playing) state_.votes |= bit;
        if (command == DuelControl::flag && (playing || phase == death || phase == result))
            state_.flags |= bit;
        if (seat == 0 && command == DuelControl::pause && (playing || phase == death)) {
            pausedPhase_ = phase;
            pausedAt_ = now;
            transition(paused);
            state_.paused = true;
        }
        if (seat == 0 && command == DuelControl::resume && phase == paused) {
            const auto elapsed = now - pausedAt_;
            state_.deadline += elapsed;
            if (state_.deathTick) state_.deathTick += elapsed;
            if (state_.nextFreeze) state_.nextFreeze += elapsed;
            if (pausedPhase_ == fight) {
                fightStart_ += elapsed;
                for (auto& sight : firstSight_) if (sight) *sight += elapsed;
            }
            transition(pausedPhase_);
            state_.paused = false;
        }
    }
    void set_solo(bool solo) override { solo_ = solo; }
    std::size_t duel_storage_bytes() const override { return sizeof(*this); }
    std::string_view setup_id() const override { return scene_.id; }
    const sim::ProjectileWorld* projectile_world() const override
    {
        return &map_.movement->projectiles;
    }

private:
    bool transition(DuelPhase next)
    {
        if (!(transitions[static_cast<std::size_t>(state_.phase)] & phase_bit(next))) return false;
        state_.phase = next;
        return true;
    }

    void clear_load()
    {
        requestedMap_.clear();
        state_.loadingMap.clear();
        pendingMap_.reset();
        mapReady_ = 0;
    }

    void begin_load()
    {
        transition(loading);
        state_.loadingMap = std::move(requestedMap_);
        ++state_.loadId;
        state_.deadline = now_ + duelLoadTimeout;
        state_.nextFreeze = 0;
    }

    void advance_load()
    {
        if (now_ < state_.deadline) {
            if (!pendingMap_) {
                try {
                    pendingMap_ = loadMap_(state_.loadingMap);
                } catch (const MapLoading&) {
                    return;
                }
            }
            if (pendingMap_ && mapReady_ != 3) return;
            if (pendingMap_ && state_.loadingMap != state_.map) {
                map_ = std::move(*pendingMap_);
                state_.map = state_.loadingMap;
                ++state_.mapGeneration;
                state_.result = {};
                list_.reset();
                deck_.clear();
                used_.clear();
            }
        }
        clear_load();
        begin_round();
    }

    double sample(double low, double high)
    {
        return std::lerp(low, high, std::generate_canonical<double, 53>(random_));
    }

    void refresh_deck()
    {
        const auto& latest = map_.lists->latest();
        if (latest != list_) {
            std::set<std::string_view> current;
            for (const auto& setup : latest->scenes) current.insert(setup.id);
            std::erase_if(deck_, [&](const auto& id) { return !current.contains(id); });
            std::set<std::string_view> remaining;
            for (const auto& id : deck_) remaining.insert(id);
            std::vector<std::string> added;
            for (const auto& setup : latest->scenes) {
                if (!used_.contains(setup.id) && !remaining.contains(setup.id))
                    added.push_back(setup.id);
            }
            if (!added.empty()) {
                for (auto& id : added) deck_.push_back(std::move(id));
                std::shuffle(deck_.begin(), deck_.end(), random_);
            }
            list_ = latest;
        }
        if (deck_.empty()) {
            used_.clear();
            for (const auto& setup : list_->scenes) deck_.push_back(setup.id);
            std::shuffle(deck_.begin(), deck_.end(), random_);
        }
        if (deck_.size() > 1 && deck_.back() == scene_.id)
            std::swap(deck_.front(), deck_.back());
    }

    void begin_round()
    {
        refresh_deck();
        const auto selected = std::ranges::find(list_->scenes, deck_.back(), &DuelSetup::id);
        scene_ = *selected;
        setup_ = static_cast<std::uint16_t>(selected - list_->scenes.begin());
        used_.insert(std::move(deck_.back()));
        deck_.pop_back();
        attacker_ = state_.round % 2 == 0 ? random_() & 1 : 1 - attacker_;
        ++state_.round;
        transition(freeze);
        state_.deadline = now_ + scene_.freeze;
        state_.deathTick = state_.nextFreeze = 0;
        state_.votes = state_.flags = 0;
        fightStart_ = 0;
        firstSight_ = {};
        reaction_ = {};
        damage_ = {};
        health_.fill(rules_->health);
        armor_.fill(startingArmor_);
        const auto& capsule = movement_.capsule();
        const sim::Vec3 lift(0, capsule.halfHeight, 0);
        constexpr int maxSpawnAttempts = 32;
        const auto separated = [&](std::size_t seat, sim::Vec3 stand) {
            if (seat == 0) return true;
            const auto delta = stand - players_[0].movement.position;
            const auto vertical = std::max(0.0, std::abs(delta.y)
                - 2 * (capsule.halfHeight - capsule.radius));
            return std::hypot(delta.x, delta.z, vertical) >= 2 * capsule.radius;
        };
        for (std::size_t i = 0; i < players_.size(); ++i) {
            const auto& side = scene_.sides[i == attacker_ ? 0 : 1];
            sim::PlayerState p;
            bool spawned = false;
            for (int attempt = 0; attempt < maxSpawnAttempts; ++attempt) {
                const sim::Vec3 feet{sample(side.low.x, side.high.x),
                                     sample(side.low.y, side.high.y),
                                     sample(side.low.z, side.high.z)};
                const auto landed = map_.movement->collision.move(feet + lift, {}, capsule, true);
                const auto stand = landed.center - lift;
                if (landed.grounded && !landed.hitWall && std::abs(stand.y - feet.y) <= 0.16
                    && !map_.movement->collision.in_kill_volume(feet)
                    && !map_.movement->collision.in_kill_volume(stand)
                    && separated(i, stand)) {
                    p.position = stand;
                    p.grounded = true;
                    spawned = true;
                    break;
                }
            }
            if (!spawned) {
                if (!side.checkedSpawns.empty()) {
                    std::vector<sim::Vec3> candidates;
                    for (const auto& candidate : side.checkedSpawns) {
                        if (separated(i, candidate)) candidates.push_back(candidate);
                    }
                    const auto& pool = candidates.empty() ? side.checkedSpawns : candidates;
                    std::uniform_int_distribution<std::size_t> index(0, pool.size() - 1);
                    p.position = pool[index(random_)];
                    p.grounded = true;
                } else {
                    p.position = {sample(side.low.x, side.high.x), sample(side.low.y, side.high.y),
                                  sample(side.low.z, side.high.z)};
                    const auto ground = map_.movement->collision.move(p.position + lift, {}, capsule, true);
                    p.position = ground.center - lift;
                    p.grounded = ground.grounded;
                }
            }
            p.view.yaw = sample(side.yawLow, side.yawHigh);
            players_[i] = {moves_[i].id, p};
            previousIds_[i] = moves_[i].id;
            weapons_[i] = sim::equip_weapon(weapon_);
            foley(i, FoleyCue::equip);
            spread_[i] = sim::ShotRandom(static_cast<std::uint32_t>(random_()));
        }
        constexpr double pulseScatterMeters = 4.5;
        for (std::size_t i = 0; i < players_.size(); ++i) {
            const double radius = pulseScatterMeters * std::sqrt(sample(0.0, 1.0));
            const double angle = sample(0.0, 2.0 * std::numbers::pi);
            const auto& enemyPos = players_[1 - i].movement.position;
            enemyPulse_[i] = {
                static_cast<std::int32_t>(std::lround((enemyPos.x + radius * std::cos(angle)) * 1000)),
                static_cast<std::int32_t>(std::lround((enemyPos.z + radius * std::sin(angle)) * 1000))};
        }
    }

    sim::Vec3 eye(std::size_t i) const
    {
        const auto& p = players_[i].movement;
        return movement_.interpolate(p, p, 1).eye;
    }

    void foley(std::size_t i, FoleyCue cue)
    {
        events_.emplace_back(FoleyEvent{static_cast<std::uint8_t>(i), cue,
                                        event_point(players_[i].movement.position)});
    }

    std::optional<sim::WeaponShot> advance_weapon(std::size_t i, bool fire)
    {
        const auto& p = players_[i].movement;
        sim::WeaponInput input;
        input.fire = fire;
        input.reload = (moves_[i].input.buttons & reloadButton) != 0;
        input.crouchHeld =
            (moves_[i].input.buttons & static_cast<std::uint32_t>(sim::MoveButton::crouch)) != 0;
        auto& weapon = weapons_[i];
        const auto previousReload = weapon.reloadEndTick;
        auto shot = sim::step_weapon(weapon, weapon_, input, p, eye(i), spread_[i]);
        if (weapon.reloadEndTick > weapon.tick && weapon.reloadEndTick != previousReload)
            foley(i, FoleyCue::reload);
        return shot;
    }

    void conclude(std::uint8_t winner, DuelEnd reason)
    {
        auto& outcome = state_.result;
        outcome = {state_.round, setup_, winner};
        outcome.reason = reason;
        outcome.scene = scene_.id;
        outcome.duration = fightStart_ ? static_cast<std::uint16_t>(now_ - fightStart_) : 0;
        for (std::size_t i = 0; i < roomCapacity; ++i) {
            outcome.damage[i] = static_cast<std::uint16_t>(
                std::clamp(std::lround(damage_[i] * 100), 0L, 65535L));
            outcome.reaction[i] = reaction_[i].value_or(UINT16_MAX);
        }
        state_.votes = 0;
        if (winner != 0) ++state_.score[winner - 1];
        if (state_.sceneLimit > 0 && state_.round >= state_.sceneLimit) sessionWon_ = true;
        if (reason == DuelEnd::elimination) {
            transition(death);
            state_.deathTick = now_;
            state_.nextFreeze = now_ + sceneTransition;
            state_.deadline = now_ + deathPresentation;
        } else {
            transition(result);
            state_.deadline = now_ + (reason == DuelEnd::skipped ? sceneTransition : rules_->resultTicks);
            state_.nextFreeze = state_.deadline;
        }
    }

    DuelMap map_;
    LoadDuelMap loadMap_;
    std::optional<DuelMap> pendingMap_;
    std::string requestedMap_;
    std::uint8_t mapReady_ = 0;
    const sim::MovementRules& movement_;
    std::shared_ptr<const DuelRules> rules_;
    std::shared_ptr<const DuelSceneList> list_;
    std::vector<std::string> deck_;
    std::set<std::string, std::less<>> used_;
    DuelSetup scene_;
    std::mt19937 random_;
    const sim::WeaponDefinition& weapon_;
    double startingArmor_;
    std::uint8_t slot_;
    std::uint32_t shotId_ = 0;
    sim::ActorBody body_;
    std::size_t attacker_{};
    DuelState state_;
    Tick now_ = 0, fightStart_ = 0;
    std::uint16_t setup_ = 0;
    bool sessionWon_ = false;
    bool solo_ = false;
    DuelPhase pausedPhase_ = waiting;
    Tick pausedAt_ = 0;
    std::array<PlayerMove, roomCapacity> moves_;
    PlayerStates players_;
    std::array<std::uint64_t, roomCapacity> previousIds_{};
    std::array<sim::WeaponState, roomCapacity> weapons_;
    std::array<sim::ShotRandom, roomCapacity> spread_{sim::ShotRandom(0), sim::ShotRandom(0)};
    std::array<double, roomCapacity> health_{}, armor_{}, damage_{};
    std::array<std::vector<PendingHit>, roomCapacity> pendingHits_;
    std::vector<EventPayload> events_;
    std::array<bool, roomCapacity> visible_{}, fired_{};
    std::array<std::array<std::int32_t, 2>, roomCapacity> enemyPulse_{};
    std::array<std::optional<Tick>, roomCapacity> firstSight_;
    std::array<std::optional<std::uint16_t>, roomCapacity> reaction_;
};

} // namespace

std::unique_ptr<RoomSimulation> make_duel_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& movement,
    std::shared_ptr<const DuelRules> rules, std::shared_ptr<const std::vector<DuelSetup>> setups,
    std::uint32_t seed, std::string_view weapon, std::uint16_t sceneLimit)
{
    auto lists = std::make_shared<DuelSceneLists>();
    if (setups) lists->publish(std::make_shared<DuelSceneList>(DuelSceneList{0, *setups}));
    return make_duel_simulation({std::move(map), std::move(lists)}, movement, std::move(rules),
                                seed, weapon, {}, {}, sceneLimit);
}

std::unique_ptr<RoomSimulation> make_duel_simulation(
    DuelMap map, const sim::MovementRules& movement, std::shared_ptr<const DuelRules> rules,
    std::uint32_t seed, std::string_view weapon, std::string_view name, LoadDuelMap load,
    std::uint16_t sceneLimit)
{
    if (!map.movement || !rules || !map.lists || !map.lists->latest()) {
        throw std::invalid_argument("Duel rooms require a map, rules and setups");
    }
    const auto armor = rules->loadoutArmor.find(weapon);
    if (armor == rules->loadoutArmor.end()) throw std::invalid_argument("Unknown Duel loadout");
    return std::make_unique<DuelRoom>(std::move(map), movement, rules, seed, weapon, armor->second,
                                      name, std::move(load), sceneLimit);
}

} // namespace av::net
