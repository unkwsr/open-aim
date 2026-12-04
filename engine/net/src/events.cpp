#include "av/net/events.hpp"
#include "av_net_codec.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace av::net {
namespace {

AvSlice to_slice(std::string_view sv)
{
    return {reinterpret_cast<const std::uint8_t*>(sv.data()), sv.size()};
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

void copy_point_to_c(const EventPoint& src, float (&dst)[3])
{
    std::copy_n(src.begin(), 3, dst);
}

EventPoint copy_point_from_c(const float (&src)[3])
{
    return {src[0], src[1], src[2]};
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
            copy_point_to_c(p.origin, out.payload.shot.origin);
            copy_point_to_c(p.direction, out.payload.shot.direction);
            copy_point_to_c(p.impact, out.payload.shot.impact);
            copy_point_to_c(p.normal, out.payload.shot.normal);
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
            copy_point_to_c(p.point, out.payload.hit.point);
            copy_point_to_c(p.origin, out.payload.hit.origin);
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
            copy_point_to_c(p.position, out.payload.foley.position);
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
            copy_point_from_c(s.origin), copy_point_from_c(s.direction),
            copy_point_from_c(s.impact), copy_point_from_c(s.normal),
            s.surface, s.contact, s.contact_only
        };
        break;
    }
    case 1: {
        const auto& h = e.payload.hit;
        out.payload = HitEvent{
            h.shot, h.shooter, h.victim, h.zone, h.damage, h.absorbed,
            copy_point_from_c(h.point), copy_point_from_c(h.origin)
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
            f.seat, static_cast<FoleyCue>(f.cue), copy_point_from_c(f.position)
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

} // namespace

void write_slot_skins(Writer& writer, const SlotSkins& skins)
{
    const AvBytes encoded = av_net_write_slot_skins(
        to_slice(skins[0]), to_slice(skins[1]), to_slice(skins[2]));
    if (encoded.data && encoded.len > 0) {
        writer.data.append(reinterpret_cast<const char*>(encoded.data), encoded.len);
    }
    av_net_bytes_free(encoded);
}

bool read_slot_skins(Reader& reader, SlotSkins& skins)
{
    AvStr48 out[3]{};
    std::size_t consumed = 0;
    if (!av_net_read_slot_skins(to_slice(reader.rest), &out, &consumed)) {
        return false;
    }
    for (std::size_t i = 0; i < 3; ++i) {
        skins[i] = from_av_str(out[i]);
    }
    reader.rest.remove_prefix(consumed);
    return true;
}

std::size_t write_events(Writer& writer, std::uint64_t through,
                         std::span<const RoomEvent> events, std::size_t eventBytes)
{
    std::vector<AvRoomEvent> avEvents;
    avEvents.reserve(events.size());
    for (const auto& e : events) {
        avEvents.push_back(to_av_event(e));
    }
    std::size_t written = 0;
    const AvBytes encoded = av_net_write_events(
        through, avEvents.empty() ? nullptr : avEvents.data(), avEvents.size(),
        eventBytes, &written);
    if (encoded.data && encoded.len > 0) {
        writer.data.append(reinterpret_cast<const char*>(encoded.data), encoded.len);
    }
    av_net_bytes_free(encoded);
    return written;
}

bool read_events(Reader& reader, Tick tick, std::uint32_t generation, EventBatch& batch)
{
    AvEventBatch avBatch{};
    std::size_t consumed = 0;
    if (!av_net_read_events(to_slice(reader.rest), tick, generation, &avBatch, &consumed)) {
        return false;
    }
    batch.through = avBatch.through;
    batch.events.clear();
    batch.events.reserve(avBatch.count);
    for (std::uint8_t i = 0; i < avBatch.count; ++i) {
        batch.events.push_back(from_av_event(avBatch.events[i]));
    }
    reader.rest.remove_prefix(consumed);
    return true;
}

} // namespace av::net
