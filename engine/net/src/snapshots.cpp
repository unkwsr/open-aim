#include "av/net/snapshots.hpp"
#include "av_net_codec.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <tuple>
#include <vector>

namespace av::net {

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(DuelShotStats, fired, hit, counterStrafe, zoneHits)

void to_json(nlohmann::json& json, const DuelResult& result)
{
    json = {{"round", result.round}, {"setup", result.setup}, {"winner", result.winner},
            {"damage", result.damage}, {"reaction", result.reaction}, {"duration", result.duration},
            {"reason", result.reason}, {"scene", result.scene}, {"shots", result.shots},
            {"map", result.map}, {"mapGeneration", result.mapGeneration}};
}

void from_json(const nlohmann::json& json, DuelResult& result)
{
    json.at("round").get_to(result.round);
    json.at("setup").get_to(result.setup);
    json.at("winner").get_to(result.winner);
    json.at("damage").get_to(result.damage);
    json.at("reaction").get_to(result.reaction);
    json.at("duration").get_to(result.duration);
    json.at("reason").get_to(result.reason);
    json.at("scene").get_to(result.scene);
    json.at("shots").get_to(result.shots);
    json.at("map").get_to(result.map);
    json.at("mapGeneration").get_to(result.mapGeneration);
}

namespace {

auto movement_fields(auto& player)
{
    auto& m = player.movement;
    return std::tie(player.id, m.position.x, m.position.y, m.position.z, m.velocity.x,
        m.velocity.y, m.velocity.z, m.view.yaw, m.view.pitch, m.crouchAmount, m.grounded,
        m.stationaryTicks, m.jumpStartY, m.jumpHighY, m.landSlowElapsed, m.landSlowIntensity,
        m.inKillVolume);
}

auto fields(auto& player)
{
    auto& w = player.weapon;
    return std::tuple_cat(movement_fields(player), std::tie(w.stance, w.slot, w.zoom, w.burst,
        w.magazine, w.ads, w.reload, w.equip, w.zoomLock, w.health, w.armor,
        w.magazines, w.fireAge));
}

template <typename AvStr>
void copy_to_av_str(std::string_view src, AvStr& dst)
{
    const auto n = std::min(src.size(), sizeof(dst.data));
    std::memcpy(dst.data, src.data(), n);
    dst.len = static_cast<std::uint8_t>(n);
}

template <typename AvStr>
std::string from_av_str(const AvStr& src)
{
    const auto n = std::min<std::size_t>(src.len, sizeof(src.data));
    return std::string(reinterpret_cast<const char*>(src.data), n);
}

AvPlayerState to_av_player(const PlayerState& p)
{
    AvPlayerState out{};
    out.id = p.id;
    out.pos[0] = p.movement.position.x;
    out.pos[1] = p.movement.position.y;
    out.pos[2] = p.movement.position.z;
    out.vel[0] = p.movement.velocity.x;
    out.vel[1] = p.movement.velocity.y;
    out.vel[2] = p.movement.velocity.z;
    out.yaw = p.movement.view.yaw;
    out.pitch = p.movement.view.pitch;
    out.crouch_amount = p.movement.crouchAmount;
    out.grounded = p.movement.grounded;
    out.stationary_ticks = p.movement.stationaryTicks;
    out.jump_start_y = p.movement.jumpStartY;
    out.jump_high_y = p.movement.jumpHighY;
    out.land_slow_elapsed = p.movement.landSlowElapsed;
    out.land_slow_intensity = p.movement.landSlowIntensity;
    out.in_kill_volume = p.movement.inKillVolume;
    out.weapon.stance = p.weapon.stance;
    out.weapon.slot = p.weapon.slot;
    out.weapon.zoom = p.weapon.zoom;
    out.weapon.burst = p.weapon.burst;
    out.weapon.magazine = p.weapon.magazine;
    out.weapon.ads = p.weapon.ads;
    out.weapon.reload = p.weapon.reload;
    out.weapon.equip = p.weapon.equip;
    out.weapon.zoom_lock = p.weapon.zoomLock;
    out.weapon.health = p.weapon.health;
    out.weapon.armor = p.weapon.armor;
    out.weapon.magazines = p.weapon.magazines;
    out.weapon.fire_age = p.weapon.fireAge;
    return out;
}

PlayerState from_av_player(const AvPlayerState& p)
{
    PlayerState out;
    out.id = p.id;
    out.movement.position = {p.pos[0], p.pos[1], p.pos[2]};
    out.movement.velocity = {p.vel[0], p.vel[1], p.vel[2]};
    out.movement.view = {p.yaw, p.pitch};
    out.movement.crouchAmount = p.crouch_amount;
    out.movement.grounded = p.grounded;
    out.movement.stationaryTicks = p.stationary_ticks;
    out.movement.jumpStartY = p.jump_start_y;
    out.movement.jumpHighY = p.jump_high_y;
    out.movement.landSlowElapsed = p.land_slow_elapsed;
    out.movement.landSlowIntensity = p.land_slow_intensity;
    out.movement.inKillVolume = p.in_kill_volume;
    out.weapon.stance = p.weapon.stance;
    out.weapon.slot = p.weapon.slot;
    out.weapon.zoom = p.weapon.zoom;
    out.weapon.burst = p.weapon.burst;
    out.weapon.magazine = p.weapon.magazine;
    out.weapon.ads = p.weapon.ads;
    out.weapon.reload = p.weapon.reload;
    out.weapon.equip = p.weapon.equip;
    out.weapon.zoomLock = p.weapon.zoom_lock;
    out.weapon.health = p.weapon.health;
    out.weapon.armor = p.weapon.armor;
    out.weapon.magazines = p.weapon.magazines;
    out.weapon.fireAge = p.weapon.fire_age;
    return out;
}

AvSnapshot to_av_snapshot(const Snapshot& s)
{
    AvSnapshot out{};
    out.tick = s.tick;
    out.generation = s.generation;
    for (std::size_t i = 0; i < roomCapacity; ++i) {
        out.players[i] = to_av_player(s.players[i]);
    }
    if (s.duel) {
        out.has_duel = true;
        const auto& d = *s.duel;
        auto& dst = out.duel;
        dst.phase = static_cast<std::uint8_t>(d.phase);
        dst.round = d.round;
        dst.deadline = d.deadline;
        dst.slot = d.slot;
        dst.attacker = d.attacker;
        dst.peek[0] = d.peek[0];
        dst.peek[1] = d.peek[1];
        dst.enemy_pulse[0] = d.enemyPulse[0];
        dst.enemy_pulse[1] = d.enemyPulse[1];
        dst.score[0] = d.score[0];
        dst.score[1] = d.score[1];
        dst.result.round = d.result.round;
        dst.result.setup = d.result.setup;
        dst.result.winner = d.result.winner;
        dst.result.damage[0] = d.result.damage[0];
        dst.result.damage[1] = d.result.damage[1];
        dst.result.reaction[0] = d.result.reaction[0];
        dst.result.reaction[1] = d.result.reaction[1];
        dst.result.duration = d.result.duration;
        dst.result.reason = static_cast<std::uint8_t>(d.result.reason);
        copy_to_av_str(d.result.scene, dst.result.scene);
        for (std::size_t i = 0; i < 2; ++i) {
            dst.result.shots[i].fired = d.result.shots[i].fired;
            dst.result.shots[i].hit = d.result.shots[i].hit;
            dst.result.shots[i].counter_strafe = d.result.shots[i].counterStrafe;
            std::copy_n(d.result.shots[i].zoneHits.begin(), 3, dst.result.shots[i].zone_hits);
        }
        copy_to_av_str(d.result.map, dst.result.map);
        dst.result.map_generation = d.result.mapGeneration;
        dst.paused = d.paused;
        dst.votes = d.votes;
        dst.flags = d.flags;
        dst.map_generation = d.mapGeneration;
        dst.load_id = d.loadId;
        dst.scene_limit = d.sceneLimit;
        dst.death_tick = d.deathTick;
        dst.next_freeze = d.nextFreeze;
        copy_to_av_str(d.map, dst.map);
        copy_to_av_str(d.loadingMap, dst.loading_map);
        copy_to_av_str(d.weapon, dst.weapon);
        dst.flag_failures = d.flagFailures;
        dst.any_loadout = d.anyLoadout;
        copy_to_av_str(d.otherWeapon, dst.other_weapon);
    }
    return out;
}

Snapshot from_av_snapshot(const AvSnapshot& s)
{
    Snapshot out;
    out.tick = s.tick;
    out.generation = s.generation;
    for (std::size_t i = 0; i < roomCapacity; ++i) {
        out.players[i] = from_av_player(s.players[i]);
    }
    if (s.has_duel) {
        auto& d = out.duel.emplace();
        const auto& src = s.duel;
        d.phase = static_cast<DuelPhase>(src.phase);
        d.round = src.round;
        d.deadline = src.deadline;
        d.slot = src.slot;
        d.attacker = src.attacker;
        d.peek = {src.peek[0], src.peek[1]};
        d.enemyPulse = {src.enemy_pulse[0], src.enemy_pulse[1]};
        d.score = {src.score[0], src.score[1]};
        d.result.round = src.result.round;
        d.result.setup = src.result.setup;
        d.result.winner = src.result.winner;
        d.result.damage = {src.result.damage[0], src.result.damage[1]};
        d.result.reaction = {src.result.reaction[0], src.result.reaction[1]};
        d.result.duration = src.result.duration;
        d.result.reason = static_cast<DuelEnd>(src.result.reason);
        d.result.scene = from_av_str(src.result.scene);
        for (std::size_t i = 0; i < 2; ++i) {
            d.result.shots[i].fired = src.result.shots[i].fired;
            d.result.shots[i].hit = src.result.shots[i].hit;
            d.result.shots[i].counterStrafe = src.result.shots[i].counter_strafe;
            std::copy_n(src.result.shots[i].zone_hits, 3, d.result.shots[i].zoneHits.begin());
        }
        d.result.map = from_av_str(src.result.map);
        d.result.mapGeneration = src.result.map_generation;
        d.paused = src.paused;
        d.votes = src.votes;
        d.flags = src.flags;
        d.mapGeneration = src.map_generation;
        d.loadId = src.load_id;
        d.sceneLimit = src.scene_limit;
        d.deathTick = src.death_tick;
        d.nextFreeze = src.next_freeze;
        d.map = from_av_str(src.map);
        d.loadingMap = from_av_str(src.loading_map);
        d.weapon = from_av_str(src.weapon);
        d.flagFailures = src.flag_failures;
        d.anyLoadout = src.any_loadout;
        d.otherWeapon = from_av_str(src.other_weapon);
    }
    return out;
}

AvRoomEvent to_av_event(const RoomEvent& e)
{
    AvRoomEvent out{};
    out.id = e.id;
    out.tick = e.tick;
    out.expiry = e.expiry;
    out.generation = e.generation;
    std::visit([&](const auto& p) {
        using T = std::decay_t<decltype(p)>;
        if constexpr (std::same_as<T, ShotEvent>) {
            out.kind = 0;
            out.payload.shot.shot = p.shot;
            out.payload.shot.shooter = p.shooter;
            out.payload.shot.slot = p.slot;
            std::copy_n(p.origin.begin(), 3, out.payload.shot.origin);
            std::copy_n(p.direction.begin(), 3, out.payload.shot.direction);
            std::copy_n(p.impact.begin(), 3, out.payload.shot.impact);
            std::copy_n(p.normal.begin(), 3, out.payload.shot.normal);
            out.payload.shot.surface = p.surface;
            out.payload.shot.contact = p.contact;
            out.payload.shot.contact_only = p.contactOnly;
        } else if constexpr (std::same_as<T, HitEvent>) {
            out.kind = 1;
            out.payload.hit.shot = p.shot;
            out.payload.hit.shooter = p.shooter;
            out.payload.hit.victim = p.victim;
            out.payload.hit.zone = p.zone;
            out.payload.hit.damage = p.damage;
            out.payload.hit.absorbed = p.absorbed;
            std::copy_n(p.point.begin(), 3, out.payload.hit.point);
            std::copy_n(p.origin.begin(), 3, out.payload.hit.origin);
        } else if constexpr (std::same_as<T, KillEvent>) {
            out.kind = 2;
            out.payload.kill.killer = p.killer;
            out.payload.kill.victim = p.victim;
            out.payload.kill.health = p.health;
            out.payload.kill.armor = p.armor;
            out.payload.kill.headshot = p.headshot;
            copy_to_av_str(p.weapon, out.payload.kill.weapon);
            copy_to_av_str(p.skin, out.payload.kill.skin);
        } else if constexpr (std::same_as<T, PhaseEvent>) {
            out.kind = 3;
            out.payload.phase = static_cast<std::uint8_t>(p.phase);
        } else if constexpr (std::same_as<T, PauseEvent>) {
            out.kind = 4;
            out.payload.paused = p.paused;
        } else if constexpr (std::same_as<T, VoteEvent>) {
            out.kind = 5;
            out.payload.vote_seats = p.seats;
        } else if constexpr (std::same_as<T, FlagEvent>) {
            out.kind = 6;
            out.payload.flag.seats = p.seats;
            copy_to_av_str(p.scene, out.payload.flag.scene);
        } else if constexpr (std::same_as<T, FoleyEvent>) {
            out.kind = 7;
            out.payload.foley.seat = p.seat;
            out.payload.foley.cue = static_cast<std::uint8_t>(p.cue);
            std::copy_n(p.position.begin(), 3, out.payload.foley.position);
        } else if constexpr (std::same_as<T, SkinsEvent>) {
            out.kind = 8;
            out.payload.skins.seat = p.seat;
            for (std::size_t i = 0; i < 3; ++i) {
                copy_to_av_str(p.skins[i], out.payload.skins.skins[i]);
            }
        }
    }, e.payload);
    return out;
}

RoomEvent from_av_event(const AvRoomEvent& e)
{
    RoomEvent out;
    out.id = e.id;
    out.tick = e.tick;
    out.expiry = e.expiry;
    out.generation = e.generation;
    switch (e.kind) {
    case 0: {
        const auto& s = e.payload.shot;
        out.payload = ShotEvent{
            s.shot, s.shooter, s.slot,
            {s.origin[0], s.origin[1], s.origin[2]},
            {s.direction[0], s.direction[1], s.direction[2]},
            {s.impact[0], s.impact[1], s.impact[2]},
            {s.normal[0], s.normal[1], s.normal[2]},
            s.surface, s.contact, s.contact_only
        };
        break;
    }
    case 1: {
        const auto& h = e.payload.hit;
        out.payload = HitEvent{
            h.shot, h.shooter, h.victim, h.zone, h.damage, h.absorbed,
            {h.point[0], h.point[1], h.point[2]},
            {h.origin[0], h.origin[1], h.origin[2]}
        };
        break;
    }
    case 2: {
        const auto& k = e.payload.kill;
        out.payload = KillEvent{
            k.killer, k.victim, k.health, k.armor, k.headshot,
            from_av_str(k.weapon), from_av_str(k.skin)
        };
        break;
    }
    case 3:
        out.payload = PhaseEvent{static_cast<DuelPhase>(e.payload.phase)};
        break;
    case 4:
        out.payload = PauseEvent{e.payload.paused};
        break;
    case 5:
        out.payload = VoteEvent{e.payload.vote_seats};
        break;
    case 6:
        out.payload = FlagEvent{e.payload.flag.seats, from_av_str(e.payload.flag.scene)};
        break;
    case 7: {
        const auto& f = e.payload.foley;
        out.payload = FoleyEvent{
            f.seat, static_cast<FoleyCue>(f.cue),
            {f.position[0], f.position[1], f.position[2]}
        };
        break;
    }
    case 8: {
        const auto& s = e.payload.skins;
        out.payload = SkinsEvent{
            s.seat,
            {from_av_str(s.skins[0]), from_av_str(s.skins[1]), from_av_str(s.skins[2])}
        };
        break;
    }
    }
    return out;
}

bool lookup_history_snapshot(const void* ctx, std::uint64_t sequence, AvSnapshot* out)
{
    const auto* history = static_cast<const SnapshotHistory*>(ctx);
    const auto* found = history->find(sequence);
    if (!found) {
        return false;
    }
    *out = to_av_snapshot(*found);
    return true;
}

} // namespace

bool PlayerState::operator==(const PlayerState& other) const
{
    return fields(*this) == fields(other);
}

bool PlayerState::same_movement(const PlayerState& other) const
{
    return movement_fields(*this) == movement_fields(other);
}

void SnapshotHistory::save(std::uint64_t sequence, const Snapshot& snapshot)
{
    entries_[sequence % snapshotHistory] = {sequence, snapshot};
}

const Snapshot* SnapshotHistory::find(std::uint64_t sequence) const
{
    const auto& entry = entries_[sequence % snapshotHistory];
    return sequence != 0 && sequence == entry.sequence ? &entry.snapshot : nullptr;
}

std::string encode_snapshot(const Snapshot& snapshot, std::uint64_t baseline,
                            const SnapshotHistory& history, std::uint64_t eventThrough,
                            std::span<const RoomEvent> events, std::size_t* eventsWritten)
{
    const AvSnapshot avSnap = to_av_snapshot(snapshot);
    std::vector<AvRoomEvent> avEvents;
    avEvents.reserve(events.size());
    for (const auto& e : events) {
        avEvents.push_back(to_av_event(e));
    }
    std::size_t written = 0;
    const AvBytes encoded = av_net_encode_snapshot(
        &avSnap, baseline, lookup_history_snapshot, &history, eventThrough,
        avEvents.empty() ? nullptr : avEvents.data(), avEvents.size(), &written);
    if (eventsWritten) {
        *eventsWritten = written;
    }
    std::string out;
    if (encoded.data && encoded.len > 0) {
        out.assign(reinterpret_cast<const char*>(encoded.data), encoded.len);
    }
    av_net_bytes_free(encoded);
    return out;
}

std::optional<Snapshot> decode_snapshot(Reader& body, const SnapshotHistory& history,
                                        EventBatch* events)
{
    AvSnapshot avSnap{};
    AvEventBatch avBatch{};
    std::size_t consumed = 0;
    const AvSlice slice{reinterpret_cast<const std::uint8_t*>(body.rest.data()), body.rest.size()};
    if (!av_net_decode_snapshot(slice, lookup_history_snapshot, &history,
                                &avSnap, &avBatch, &consumed)) {
        return std::nullopt;
    }
    body.rest.remove_prefix(consumed);
    if (events) {
        events->through = avBatch.through;
        events->events.clear();
        events->events.reserve(avBatch.count);
        for (std::uint8_t i = 0; i < avBatch.count; ++i) {
            events->events.push_back(from_av_event(avBatch.events[i]));
        }
    }
    return from_av_snapshot(avSnap);
}

} // namespace av::net
