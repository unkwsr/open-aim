#include "av/net/duels.hpp"
#include "av/net/map_assets.hpp"
#include "av/net/moves.hpp"
#include "av/sim/scene_doc.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <set>
#include <stdexcept>
#include <utility>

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
    EventPoint point, origin;
};

using enum DuelPhase;
constexpr Tick deathPresentation = 154;
constexpr Tick sceneTransition = 256;
constexpr Tick resumeCountdown = 3 * tickRate;
constexpr unsigned phase_bit(DuelPhase phase) { return 1u << static_cast<unsigned>(phase); }

bool valid_map_id(std::string_view name)
{
    return !name.empty() && name.size() <= maxDuelMapId
        && std::ranges::all_of(name, [](char c) {
               return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
           });
}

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
             std::string_view name, LoadDuelMap load, std::uint16_t sceneLimit, bool freePlay = false)
        : map_(std::move(map)), loadMap_(std::move(load)), movement_(movement),
          rules_(std::move(rules)), random_(seed), loadoutChoice_(weapon),
          anyLoadout_(weapon == "any"), freePlay_(freePlay),
          loadouts_{CombatLoadout(rules_->weapons, rules_->loadout),
                    CombatLoadout(rules_->weapons, rules_->loadout)}
    {
        seatWeapons_.fill(anyLoadout_ ? "vandal" : loadoutChoice_);
        state_.anyLoadout = anyLoadout_;
        state_.map = name;
        state_.mapGeneration = 1;
        state_.sceneLimit = sceneLimit;
        if (freePlay_) state_.phase = fight;
    }

    bool set_duel_timing(DuelTiming timing) override
    {
        if (freePlay_) return RoomSimulation::set_duel_timing(timing);
        timing_ = timing;
        return true;
    }

    PlayerStates step(Tick now, const std::array<PlayerMove, roomCapacity>& moves) override
    {
        now_ = now;
        moves_ = moves;
        fired_ = {};
        events_.clear();
        for (auto& hits : pendingHits_) hits.clear();
        if (freePlay_) {
            for (std::size_t i = 0; i < moves.size(); ++i) {
                const auto id = moves[i].id;
                if (!id) {
                    players_[i] = {};
                    stepTime_[i] = 0;
                    continue;
                }
                if (players_[i].id == id && health_[i] <= 0 && now < respawnAt_[i]) continue;
                if (players_[i].id != id || health_[i] <= 0) {
                    players_[i] = {id, map_.movement->spawns[i]};
                    loadouts_[i].reset(loadoutChoice_);
                    health_[i] = rules_->health;
                    armor_[i] = rules_->loadoutArmor.at(loadoutChoice_);
                    damage_[i] = 0;
                    stepTime_[i] = 0;
                    foley(i, FoleyCue::equip);
                }
                prepare_weapon(i);
                move_player(i);
            }
            return players_;
        }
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
        if (state_.phase == paused) {
            if (!state_.deadline || now < state_.deadline) return players_;
            const auto suspended = now - pausedAt_;
            state_.deadline = now + pausedRemaining_;
            if (state_.deathTick) state_.deathTick += suspended;
            if (state_.nextFreeze) state_.nextFreeze += suspended;
            if (fightStart_) fightStart_ += suspended;
            for (auto& sight : firstSight_) if (sight) *sight += suspended;
            transition(pausedPhase_);
            state_.paused = false;
        }
        if ((state_.phase == freeze || state_.phase == fight)
            && (state_.votes == 3 || (solo_ && (state_.votes & 1) != 0))) {
            conclude(0, DuelEnd::skipped);
            return players_;
        }
        if (state_.phase == freeze && now >= state_.deadline) {
            transition(fight);
            fightStart_ = now;
            state_.deadline = now + timing_.limit.value_or(scene_.limit);
        }
        if (state_.phase == fight && now >= state_.deadline) {
            conclude(0, DuelEnd::timeout);
        }
        for (std::size_t i = 0; i < players_.size(); ++i) {
            auto& p = players_[i];
            const bool postKill = survivor_active() && health_[i] > 0;
            if (state_.phase == freeze || state_.phase == fight || postKill) prepare_weapon(i);
            if (state_.phase == DuelPhase::freeze) {
                const auto& input = moves[i].input;
                constexpr double radians = 2 * std::numbers::pi / 65536;
                p.movement.view = {input.yaw * radians,
                                   std::clamp(input.pitch * radians, -std::numbers::pi / 2,
                                              std::numbers::pi / 2)};
            } else if (state_.phase == DuelPhase::fight || postKill) {
                previousVelocity_[i] = p.movement.velocity;
                move_player(i);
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

    bool continuing_burst(std::size_t i) const override
    {
        if (!players_[i].id) return false;
        if (state_.phase != fight && !(survivor_active() && health_[i] > 0)) return false;
        const auto& gun = loadouts_[i].gun();
        return gun.zoomLevel > 0 && gun.burstRemaining > 0;
    }

    void set_skins(std::size_t seat, const SlotSkins& skins) override { skins_[seat] = skins; }

    Hitboxes hitboxes(const PlayerStates& players) const override
    {
        Hitboxes result{};
        for (std::size_t i = 0; i < players.size(); ++i) {
            if (players[i].id != 0 && health_[i] > 0 && state_.phase == DuelPhase::fight) {
                result[i].id = players[i].id;
                result[i].pose = players[i].movement;
            }
        }
        return result;
    }

    std::uint64_t fire(const PlayerMove& shooter, sim::ShotInput, const Hitboxes& targets) override
    {
        const bool postKill = survivor_active();
        if (state_.phase != DuelPhase::fight && !postKill) return 0;
        const std::size_t i = shooter.id == players_[0].id ? 0 : 1;
        if (!shooter.id || fired_[i] || shooter.id != players_[i].id || health_[i] <= 0) return 0;
        fired_[i] = true;
        const auto shot = advance_weapon(i, true);
        if (!shot) return 0;
        if (postKill) {
            const auto resolved = sim::resolve_weapon_shot(map_.movement->projectiles, rules_->weapons,
                                                           loadouts_[i].weapon(), *shot, {});
            const auto shotId = combat_shot_id(now_);
            for (const auto& pellet : resolved.pellets) {
                ShotEvent trace{shotId, static_cast<std::uint8_t>(i),
                    static_cast<std::uint8_t>(loadouts_[i].active() + 1), event_point(pellet.origin),
                    event_point(pellet.direction)};
                if (pellet.first) {
                    trace.impact = event_point(pellet.first->point);
                    trace.contact = true;
                }
                events_.emplace_back(trace);
            }
            return 0;
        }
        const bool firstShot = !shotStats_[i].fired;
        if (firstShot) {
            shotStats_[i].fired = true;
            shotStats_[i].counterStrafe = counter_strafing(i);
            if (firstSight_[i])
                reaction_[i] = static_cast<std::uint32_t>(now_ - *firstSight_[i]);
        }

        const std::size_t other = 1 - i;
        const auto& target = targets[other];
        sim::DrillBodies::Shapes storage;
        std::span<const sim::HitShape> shapes;
        if (target.pose && target.id == players_[other].id && health_[other] > 0) {
            const auto& p = *target.pose;
            shapes = rules_->bodies.place(body_, {p.position, p.view.yaw, 1, p.crouchAmount}, storage);
        }
        const std::array actors{sim::ShotTarget{1, shapes}};
        const auto resolved = sim::resolve_weapon_shot(map_.movement->projectiles, rules_->weapons,
                                                       loadouts_[i].weapon(), *shot, actors);
        if (resolved.pellets.empty()) return 0;
        const auto shotId = combat_shot_id(now_);
        double damage = 0;
        for (const auto& pellet : resolved.pellets) {
            ShotEvent trace{shotId, static_cast<std::uint8_t>(i),
                static_cast<std::uint8_t>(loadouts_[i].active() + 1), event_point(pellet.origin),
                event_point(pellet.direction)};
            if (pellet.first) {
                trace.impact = event_point(pellet.first->point);
                trace.contact = true;
            }
            auto contact = pellet.holes.begin();
            const auto apply_contact = [&](const sim::WallImpact& hole) {
                trace.impact = event_point(hole.point);
                trace.normal = event_point(hole.normal);
                trace.surface = static_cast<std::uint8_t>(hole.surface);
                trace.contact = true;
            };
            // A player impact belongs to the tracer. Emit separate events for wall decals.
            if (contact != pellet.holes.end() &&
                (!pellet.first || (!pellet.first->actor &&
                 glm::length(contact->point - pellet.origin) <= pellet.first->distance + 1e-6))) {
                apply_contact(*contact++);
            }
            events_.emplace_back(trace);
            for (; contact != pellet.holes.end(); ++contact) {
                apply_contact(*contact);
                trace.contactOnly = true;
                events_.emplace_back(trace);
            }
            const auto hit = [&](const sim::ShotImpact& impact) {
                if (impact.actor && impact.zone && impact.damage > 0) {
                    pendingHits_[other].push_back({shotId, *impact.zone, impact.damage,
                                                 event_point(impact.point), trace.origin});
                    damage += impact.damage;
                }
            };
            if (pellet.first) hit(*pellet.first);
            for (const auto& impact : pellet.additional) hit(impact);
        }
        if (firstShot) shotStats_[i].hit = damage > 0;
        return damage > 0 ? target.id : 0;
    }

    void finish_tick() override
    {
        const bool postKill = survivor_active();
        if (state_.phase != fight && state_.phase != freeze && !postKill) return;
        std::array<bool, roomCapacity> dead{}, lethalHit{}, headshots{};
        for (std::size_t i = 0; i < players_.size(); ++i) {
            if (!players_[i].id || health_[i] <= 0) continue;
            if (!fired_[i]) static_cast<void>(advance_weapon(i, false));
            if (state_.phase != fight) continue;
            for (const auto& hit : pendingHits_[i]) {
                const auto absorbed = health_[i] > 0
                    ? std::min(armor_[i], hit.damage * rules_->absorption) : 0;
                const auto lost = std::min(health_[i], hit.damage - absorbed);
                health_[i] -= lost;
                armor_[i] -= absorbed;
                damage_[1 - i] += lost + absorbed;
                if (lost + absorbed > 0) {
                    const auto zone = static_cast<std::size_t>(hit.zone);
                    if (zone < shotStats_[1 - i].zoneHits.size())
                        ++shotStats_[1 - i].zoneHits[zone];
                }
                if (lost > 0 && health_[i] <= 0) headshots[i] = hit.zone == sim::HitZone::head;
                events_.emplace_back(HitEvent{hit.shot, static_cast<std::uint8_t>(1 - i),
                    static_cast<std::uint8_t>(i), static_cast<std::uint8_t>(hit.zone),
                    hundredths(lost + absorbed), hundredths(absorbed), hit.point, hit.origin});
            }
            lethalHit[i] = health_[i] <= 0;
            dead[i] = lethalHit[i] || players_[i].movement.inKillVolume;
            if (dead[i]) health_[i] = 0;
        }
        if (state_.phase != fight) return;
        for (std::size_t victim = 0; victim < players_.size(); ++victim) {
            if (!dead[victim]) continue;
            if (freePlay_) respawnAt_[victim] = now_ + sceneTransition;
            const auto killer = 1 - victim;
            if (!players_[killer].id) continue;
            const auto& loadout = loadouts_[killer];
            events_.emplace_back(KillEvent{static_cast<std::uint8_t>(killer),
                static_cast<std::uint8_t>(victim), hundredths(health_[killer]),
                hundredths(armor_[killer]), headshots[victim],
                lethalHit[victim] ? loadout.weapon().id : std::string{},
                lethalHit[victim] ? skins_[killer][loadout.active()] : std::string{}});
        }
        if (!freePlay_ && (dead[0] || dead[1]))
            conclude(dead[0] == dead[1] ? 0 : (dead[0] ? 2 : 1), DuelEnd::elimination);
    }

    std::span<const EventPayload> events() const override { return events_; }

    void personalize(Snapshot& snapshot, std::size_t i) const override
    {
        auto view = state_;
        view.slot = static_cast<std::uint8_t>(i);
        view.attacker = state_.round != 0 && i == attacker_;
        view.anyLoadout = anyLoadout_;
        if (state_.round != 0) {
            view.weapon = seatWeapons_[i];
            view.otherWeapon = seatWeapons_[1 - i];
            const auto peek = scene_.sides[view.attacker ? 0 : 1].peek;
            view.peek = {static_cast<std::int32_t>(std::lround(peek.x * 1000)),
                         static_cast<std::int32_t>(std::lround(peek.z * 1000))};
            view.enemyPulse = enemyPulse_[i];
        }
        if (!freePlay_ && state_.round == 0)
            snapshot.players[1 - i] = {};
        for (std::size_t seat = 0; seat < roomCapacity; ++seat) {
            if (!snapshot.players[seat].id) continue;
            if (!freePlay_ && !state_.round) continue;
            auto& weapon = snapshot.players[seat].weapon;
            weapon = loadouts_[seat].snapshot();
            weapon.health = hundredths(health_[seat]);
            weapon.armor = hundredths(armor_[seat]);
        }
        if (!freePlay_) snapshot.duel = std::move(view);
    }

    std::uint32_t round() const override { return state_.round; }
    bool finished() const override { return state_.phase == DuelPhase::complete; }
    const DuelState* duel_state() const override { return freePlay_ ? nullptr : &state_; }
    void wait_for_reconnect(Tick now) override
    {
        abandon_scene(now);
        if (!transition(waiting)) return;
        clear_load();
        state_.deadline = 0;
        state_.paused = false;
        state_.votes = 0;
        previousIds_ = {};
    }
    void end_session(Tick now = 0) override
    {
        abandon_scene(now);
        if (!transition(complete)) return;
        clear_load();
        state_.deadline = 0;
        state_.paused = false;
        state_.votes = 0;
    }
    bool request_map(std::string_view name) override
    {
        if (!loadMap_ || finished() || state_.phase == loading || !valid_map_id(name)
            || name == state_.map) {
            return false;
        }
        requestedMap_ = name;
        return true;
    }
    void duel_control(std::size_t seat, DuelControl command, const DuelState& seen, Tick now,
                      std::string_view map = {}) override
    {
        if (seat >= roomCapacity) return;
        const auto bit = static_cast<std::uint8_t>(1u << seat);
        if (state_.phase == loading && seen.phase == loading && seen.loadId == state_.loadId) {
            if (command == DuelControl::mapReady) mapReady_ |= bit;
            if (command == DuelControl::mapFailed) state_.deadline = now;
        }
        if (seat == 0 && command == DuelControl::endSession) {
            const bool sameScene = seen.round == state_.round
                && seen.mapGeneration == state_.mapGeneration;
            const bool sameLoad = state_.phase == loading && seen.phase == loading
                && seen.loadId == state_.loadId;
            if ((sameScene || sameLoad) && !finished() && state_.phase != waiting) end_session(now);
            return;
        }
        if (seen.round == 0 || seen.round != state_.round || seen.mapGeneration != state_.mapGeneration)
            return;
        const auto phase = state_.phase;
        const bool playing = phase == freeze || phase == fight;
        if (command == DuelControl::skip && playing) state_.votes |= bit;
        if (is_flag_control(command) && !((state_.flags | state_.flagFailures) & bit)
            && (playing || phase == death || phase == result)) {
            state_.flags |= bit;
            pendingFlags_.push_back({static_cast<std::uint8_t>(seat), flag_reason(command),
                                     state_.round, state_.mapGeneration, now, scene_.id});
        }
        if (seat == 0 && command == DuelControl::changeMap) {
            if (map == "random" && state_.phase != loading && !finished() && requestedMap_.empty()) {
                std::vector<std::string_view> choices;
                for (const auto id : duel_map_ids()) {
                    if (id != state_.map) choices.push_back(id);
                }
                if (!choices.empty()) {
                    std::uniform_int_distribution<std::size_t> choose(0, choices.size() - 1);
                    (void)request_map(choices[choose(random_)]);
                }
            } else if (map != "random") {
                (void)request_map(map);
            }
        }
        if (seat == 0 && command == DuelControl::pause && (playing || phase == death)) {
            pausedPhase_ = phase;
            pausedAt_ = now;
            pausedRemaining_ = state_.deadline > now ? state_.deadline - now : 0;
            transition(paused);
            state_.paused = true;
            state_.deadline = 0;
        }
        if (seat == 0 && command == DuelControl::resume && phase == paused && !state_.deadline)
            state_.deadline = now + resumeCountdown;
        if (command == DuelControl::buyWeapon && anyLoadout_ && phase == freeze
            && rules_->loadoutArmor.contains(map)) {
            seatWeapons_[seat] = std::string(map);
            loadouts_[seat].reset(seatWeapons_[seat]);
            armor_[seat] = rules_->loadoutArmor.at(seatWeapons_[seat]);
            foley(seat, FoleyCue::equip);
        }
    }
    [[nodiscard]] std::vector<DuelFlag> take_flags() override
    {
        return std::exchange(pendingFlags_, {});
    }
    void fail_flag(const DuelFlag& flag) override
    {
        if (flag.round != state_.round || flag.mapGeneration != state_.mapGeneration) return;
        const auto bit = static_cast<std::uint8_t>(1u << flag.seat);
        state_.flags &= static_cast<std::uint8_t>(~bit);
        state_.flagFailures |= bit;
    }
    void set_solo(bool solo) override { solo_ = solo; }
    std::size_t duel_storage_bytes() const override { return sizeof(*this); }
    std::string_view setup_id() const override { return scene_.id; }
    const sim::ProjectileWorld* projectile_world() const override
    {
        return &map_.movement->projectiles;
    }

private:
    bool survivor_active() const
    {
        return state_.phase == death
            || (state_.phase == result && state_.result.reason == DuelEnd::elimination);
    }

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
        // Only the first scene holds players in freeze. Any rooms keep it because the buy
        // menu opens only during freeze.
        const auto freeze = timing_.freeze.value_or(scene_.freeze);
        state_.deadline = now_ + (state_.round == 1 || anyLoadout_ ? freeze : decltype(freeze){});
        state_.deathTick = state_.nextFreeze = 0;
        state_.votes = state_.flags = state_.flagFailures = 0;
        fightStart_ = 0;
        firstSight_ = {};
        reaction_ = {};
        damage_ = {};
        stepTime_ = {};
        shotStats_ = {};
        previousVelocity_ = {};
        health_.fill(rules_->health);
        if (anyLoadout_) {
            state_.anyLoadout = true;
            state_.weapon = "vandal";
        } else {
            state_.anyLoadout = false;
            state_.weapon = loadoutChoice_;
            if (const auto found = rules_->loadoutTiers.find(loadoutChoice_);
                found != rules_->loadoutTiers.end()) {
                const auto& tier = found->second;
                std::uniform_int_distribution<std::size_t> index(0, tier.size() - 1);
                state_.weapon = tier[index(random_)];
            }
            seatWeapons_.fill(state_.weapon);
        }
        for (std::size_t i = 0; i < roomCapacity; ++i) {
            armor_[i] = rules_->loadoutArmor.at(seatWeapons_[i]);
        }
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
            loadouts_[i].reset(seatWeapons_[i]);
            foley(i, FoleyCue::equip);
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

    void prepare_weapon(std::size_t i)
    {
        auto& loadout = loadouts_[i];
        const auto buttons = moves_[i].input.buttons;
        if (loadout.select(requested_slot(buttons))) foley(i, FoleyCue::equip);
        loadout.aim(buttons);
    }

    void move_player(std::size_t i)
    {
        auto& p = players_[i];
        const auto& loadout = loadouts_[i];
        const auto& input = moves_[i].input;
        const bool walking = input.buttons & static_cast<std::uint32_t>(sim::MoveButton::walk);
        const bool crouching = input.buttons & static_cast<std::uint32_t>(sim::MoveButton::crouch);
        const bool grounded = p.movement.grounded;
        p = predict_movement(p, input, movement_, map_.movement->collision,
            loadout.weapon().id, sim::weapon_movement_ratio(loadout.gun(), loadout.weapon()));
        if (!grounded && p.movement.grounded) foley(i, FoleyCue::land);
        if (!walking && !crouching && grounded && !p.movement.grounded && p.movement.velocity.y > 0)
            foley(i, FoleyCue::jump);
        // Running cadence from app/site/next/js/OkAdunfX.js:33 @ f74986c.
        const auto speed = std::hypot(p.movement.velocity.x, p.movement.velocity.z);
        const auto run = loadout.weapon().runSpeed;
        const auto walk = .6 * run;
        if (!walking && !crouching && grounded && p.movement.grounded &&
            p.movement.crouchAmount <= .5 && speed >= (walk + run) * .5) {
            stepTime_[i] += sim::tick_seconds;
            if (stepTime_[i] >= .29) {
                stepTime_[i] -= .29;
                foley(i, FoleyCue::footstep);
            }
        } else {
            stepTime_[i] = 0;
        }
    }

    // A counter strafe is opposing movement input held against the previous velocity.
    bool counter_strafing(std::size_t i) const
    {
        const auto& player = players_[i].movement;
        const auto& previous = previousVelocity_[i];
        const auto speed = std::hypot(previous.x, previous.z);
        if (!player.grounded || speed < .5) return false;
        const auto& input = moves_[i].input;
        const auto forward = input.moveAxes[0] / 127.0;
        const auto right = input.moveAxes[1] / 127.0;
        if (std::hypot(forward, right) < .1) return false;
        const auto yaw = player.view.yaw;
        const auto wishX = std::cos(yaw) * right - std::sin(yaw) * forward;
        const auto wishZ = -std::sin(yaw) * right - std::cos(yaw) * forward;
        return wishX * previous.x / speed + wishZ * previous.z / speed < -.25;
    }

    std::optional<sim::WeaponShot> advance_weapon(std::size_t i, bool fire)
    {
        auto input = moves_[i].input;
        if (!fire) {
            input.shotCount = 0;
            input.buttons &= ~alternateButton;
        } else if (!continuing_burst(i)) {
            input.shotCount = 1;
        }
        auto& loadout = loadouts_[i];
        const auto previousReload = loadout.gun().reloadEndTick;
        sim::ShotRandom spread(combat_shot_id(now_));
        auto shot = loadout.advance(input, players_[i].movement, eye(i), spread, state_.phase == freeze);
        if (loadout.gun().reloadEndTick > loadout.gun().tick &&
            loadout.gun().reloadEndTick != previousReload)
            foley(i, FoleyCue::reload);
        return shot;
    }

    void abandon_scene(Tick now)
    {
        if (state_.round == 0 || state_.result.round >= state_.round) return;
        now_ = state_.phase == paused ? pausedAt_ : std::max(now, now_);
        conclude(0, DuelEnd::abandoned);
    }

    void conclude(std::uint8_t winner, DuelEnd reason)
    {
        auto& outcome = state_.result;
        outcome = {state_.round, setup_, winner};
        outcome.reason = reason;
        outcome.scene = scene_.id;
        outcome.duration = fightStart_ ? static_cast<std::uint32_t>(now_ - fightStart_) : 0;
        outcome.map = state_.map;
        outcome.mapGeneration = state_.mapGeneration;
        for (std::size_t i = 0; i < roomCapacity; ++i) {
            outcome.damage[i] = static_cast<std::uint16_t>(
                std::clamp(std::lround(damage_[i] * 100), 0L, 65535L));
            outcome.reaction[i] = reaction_[i].value_or(missingReaction);
        }
        outcome.shots = shotStats_;
        state_.votes = 0;
        if (winner != 0) ++state_.score[winner - 1];
        if (state_.sceneLimit > 0 && state_.round >= state_.sceneLimit) sessionWon_ = true;
        if (reason == DuelEnd::abandoned) return;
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
    DuelTiming timing_;
    std::mt19937 random_;
    std::string loadoutChoice_;
    bool anyLoadout_ = false;
    std::array<std::string, roomCapacity> seatWeapons_{"vandal", "vandal"};
    bool freePlay_;
    sim::ActorBody body_;
    std::size_t attacker_{};
    DuelState state_;
    Tick now_ = 0, fightStart_ = 0;
    std::uint16_t setup_ = 0;
    bool sessionWon_ = false;
    bool solo_ = false;
    DuelPhase pausedPhase_ = waiting;
    Tick pausedAt_ = 0, pausedRemaining_ = 0;
    std::array<PlayerMove, roomCapacity> moves_;
    PlayerStates players_;
    std::array<std::uint64_t, roomCapacity> previousIds_{};
    std::array<CombatLoadout, roomCapacity> loadouts_;
    std::array<SlotSkins, roomCapacity> skins_;
    std::array<double, roomCapacity> health_{}, armor_{}, damage_{};
    std::array<Tick, roomCapacity> respawnAt_{};
    std::array<double, roomCapacity> stepTime_{};
    std::array<DuelShotStats, roomCapacity> shotStats_{};
    std::array<sim::Vec3, roomCapacity> previousVelocity_{};
    std::array<std::vector<PendingHit>, roomCapacity> pendingHits_;
    std::vector<EventPayload> events_;
    std::vector<DuelFlag> pendingFlags_;
    std::array<bool, roomCapacity> visible_{}, fired_{};
    std::array<std::array<std::int32_t, 2>, roomCapacity> enemyPulse_{};
    std::array<std::optional<Tick>, roomCapacity> firstSight_;
    std::array<std::optional<std::uint32_t>, roomCapacity> reaction_;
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
    const auto tier = rules->loadoutTiers.find(weapon);
    if (weapon != "any" && !rules->loadoutArmor.contains(weapon) &&
        (tier == rules->loadoutTiers.end() || tier->second.empty())) {
        throw std::invalid_argument("Unknown Duel loadout");
    }
    return std::make_unique<DuelRoom>(std::move(map), movement, rules, seed, weapon,
                                      name, std::move(load), sceneLimit);
}

std::unique_ptr<RoomSimulation> make_pvp_simulation(std::shared_ptr<const MovementMap> map,
    const sim::MovementRules& movement, std::shared_ptr<const DuelRules> rules)
{
    return std::make_unique<DuelRoom>(DuelMap{std::move(map), {}}, movement, std::move(rules),
                                     0, "vandal", "", LoadDuelMap{}, 0, true);
}

} // namespace av::net
