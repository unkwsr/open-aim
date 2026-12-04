#include "av/net/events.hpp"

#include <algorithm>
#include <cmath>

namespace av::net {
namespace {

enum class WireEvent : std::uint8_t { shot, hit, kill, phase, pause, vote, flag, foley, skins };

void write_point(Writer& w, const EventPoint& point)
{
    for (const auto value : point) w.put(std::bit_cast<std::uint32_t>(value));
}

bool read_point(Reader& r, EventPoint& point)
{
    for (auto& value : point) {
        std::uint32_t bits = 0;
        if (!r.get(bits)) return false;
        value = std::bit_cast<float>(bits);
        if (!std::isfinite(value)) return false;
    }
    return true;
}

void write_identity(Writer& w, std::string_view id, std::size_t limit = maxEventIdentity)
{
    id = id.substr(0, limit);
    w.put(static_cast<std::uint8_t>(id.size()));
    w.data.append(id);
}

bool read_identity(Reader& r, std::string& id, std::size_t limit = maxEventIdentity)
{
    std::uint8_t length = 0;
    if (!r.get(length) || length > limit || length > r.rest.size()) return false;
    id.assign(r.rest.substr(0, length));
    r.rest.remove_prefix(length);
    return true;
}

bool read_bool(Reader& r, bool& out)
{
    std::uint8_t b = 0;
    if (!r.get(b) || b > 1) return false;
    out = b != 0;
    return true;
}

void write_payload(Writer& w, const ShotEvent& s)
{
    w.put(static_cast<std::uint8_t>(WireEvent::shot));
    w.put(s.shot);
    w.put(s.shooter);
    w.put(s.slot);
    write_point(w, s.origin);
    write_point(w, s.direction);
    write_point(w, s.impact);
    write_point(w, s.normal);
    w.put(s.surface);
    w.put(static_cast<std::uint8_t>(s.contactOnly ? 3 : s.contact ? 1 : 0));
}

void write_payload(Writer& w, const HitEvent& h)
{
    w.put(static_cast<std::uint8_t>(WireEvent::hit));
    w.put(h.shot);
    w.put(h.shooter);
    w.put(h.victim);
    w.put(h.zone);
    w.put(h.damage);
    w.put(h.absorbed);
    write_point(w, h.point);
    write_point(w, h.origin);
}

void write_payload(Writer& w, const KillEvent& k)
{
    w.put(static_cast<std::uint8_t>(WireEvent::kill));
    w.put(k.killer);
    w.put(k.victim);
    w.put(k.health);
    w.put(k.armor);
    w.put(static_cast<std::uint8_t>(k.headshot));
    write_identity(w, k.weapon);
    write_identity(w, k.skin);
}

void write_payload(Writer& w, const PhaseEvent& p)
{
    w.put(static_cast<std::uint8_t>(WireEvent::phase));
    w.put(static_cast<std::uint8_t>(p.phase));
}

void write_payload(Writer& w, const PauseEvent& p)
{
    w.put(static_cast<std::uint8_t>(WireEvent::pause));
    w.put(static_cast<std::uint8_t>(p.paused));
}

void write_payload(Writer& w, const VoteEvent& v)
{
    w.put(static_cast<std::uint8_t>(WireEvent::vote));
    w.put(v.seats);
}

void write_payload(Writer& w, const FlagEvent& f)
{
    w.put(static_cast<std::uint8_t>(WireEvent::flag));
    w.put(f.seats);
    write_identity(w, f.scene, maxDuelSceneId);
}

void write_payload(Writer& w, const FoleyEvent& f)
{
    w.put(static_cast<std::uint8_t>(WireEvent::foley));
    w.put(f.seat);
    w.put(static_cast<std::uint8_t>(f.cue));
    write_point(w, f.position);
}

void write_payload(Writer& w, const SkinsEvent& s)
{
    w.put(static_cast<std::uint8_t>(WireEvent::skins));
    w.put(s.seat);
    write_slot_skins(w, s.skins);
}

bool read_payload(Reader& r, Tick tick, Tick expiry, EventPayload& payload)
{
    std::uint8_t type = 0;
    if (!r.get(type)) return false;
    const auto kind = static_cast<WireEvent>(type);
    const bool shortLived = kind == WireEvent::shot || kind == WireEvent::foley;
    if (shortLived ? (expiry <= tick || expiry - tick > effectLifetime) : expiry != 0) return false;
    switch (kind) {
    case WireEvent::shot: {
        auto& s = payload.emplace<ShotEvent>();
        std::uint8_t contact = 0;
        if (!(r.get(s.shot) && s.shot != 0 && r.get(s.shooter) && s.shooter < 2
            && r.get(s.slot) && s.slot >= 1 && s.slot <= 3
            && read_point(r, s.origin) && read_point(r, s.direction)
            && read_point(r, s.impact) && read_point(r, s.normal)
            && r.get(s.surface) && s.surface <= 7 && r.get(contact)
            && (contact == 0 || contact == 1 || contact == 3))) return false;
        s.contact = (contact & 1) != 0;
        s.contactOnly = (contact & 2) != 0;
        return true;
    }
    case WireEvent::hit: {
        auto& h = payload.emplace<HitEvent>();
        return r.get(h.shot) && h.shot != 0 && r.get(h.shooter) && h.shooter < 2
            && r.get(h.victim) && h.victim == 1 - h.shooter && r.get(h.zone) && h.zone <= 2
            && r.get(h.damage) && r.get(h.absorbed) && h.absorbed <= h.damage
            && read_point(r, h.point) && read_point(r, h.origin);
    }
    case WireEvent::kill: {
        auto& k = payload.emplace<KillEvent>();
        return r.get(k.killer) && k.killer < 2 && r.get(k.victim) && k.victim == 1 - k.killer
            && r.get(k.health) && r.get(k.armor) && read_bool(r, k.headshot)
            && read_identity(r, k.weapon) && read_identity(r, k.skin);
    }
    case WireEvent::phase: {
        std::uint8_t phase = 0;
        if (!r.get(phase) || phase > static_cast<std::uint8_t>(DuelPhase::complete)) return false;
        payload = PhaseEvent{static_cast<DuelPhase>(phase)};
        return true;
    }
    case WireEvent::pause:
        return read_bool(r, payload.emplace<PauseEvent>().paused);
    case WireEvent::vote: {
        auto& seats = payload.emplace<VoteEvent>().seats;
        return r.get(seats) && seats <= 3;
    }
    case WireEvent::flag: {
        auto& flag = payload.emplace<FlagEvent>();
        return r.get(flag.seats) && flag.seats <= 3 && read_identity(r, flag.scene, maxDuelSceneId);
    }
    case WireEvent::foley: {
        auto& f = payload.emplace<FoleyEvent>();
        std::uint8_t cue = 0;
        if (!r.get(f.seat) || f.seat >= 2 || !r.get(cue)
            || cue > static_cast<std::uint8_t>(FoleyCue::footstep)) return false;
        f.cue = static_cast<FoleyCue>(cue);
        return read_point(r, f.position);
    }
    case WireEvent::skins: {
        auto& s = payload.emplace<SkinsEvent>();
        return r.get(s.seat) && s.seat < 2 && read_slot_skins(r, s.skins);
    }
    }
    return false;
}

} // namespace

void write_slot_skins(Writer& writer, const SlotSkins& skins)
{
    for (const auto& skin : skins) {
        write_identity(writer, skin, maxSkinIdentity);
    }
}

bool read_slot_skins(Reader& reader, SlotSkins& skins)
{
    for (auto& skin : skins) {
        if (!read_identity(reader, skin, maxSkinIdentity)) return false;
    }
    return true;
}

std::size_t write_events(Writer& writer, std::uint64_t through,
                         std::span<const RoomEvent> events, std::size_t eventBytes)
{
    writer.put(through);
    const auto countIndex = writer.data.size();
    writer.put(std::uint8_t{0});
    std::size_t count = 0;
    for (const auto& event : events) {
        if (count == maxEventsPerSnapshot || eventBytes == 0) break;
        // IDs are contiguous from through + 1. Expiry is a short lifetime or zero.
        if (event.id <= through || event.id - through != count + 1) break;
        const auto start = writer.data.size();
        writer.put(event.tick);
        writer.put(event.generation);
        writer.put(static_cast<std::uint8_t>(event.expiry
            ? std::min<Tick>(event.expiry - event.tick, UINT8_MAX) : 0));
        std::visit([&](const auto& payload) { write_payload(writer, payload); }, event.payload);
        const auto size = writer.data.size() - start;
        if (size > eventBytes) {
            writer.data.resize(start);
            break;
        }
        eventBytes -= size;
        ++count;
    }
    writer.data[countIndex] = static_cast<char>(count);
    return count;
}

bool read_events(Reader& reader, Tick tick, std::uint32_t generation, EventBatch& batch)
{
    std::uint8_t count = 0;
    if (!reader.get(batch.through) || !reader.get(count) || count > maxEventsPerSnapshot) return false;
    batch.events.clear();
    if (count > UINT64_MAX - batch.through) return false;
    for (std::uint8_t i = 0; i < count; ++i) {
        RoomEvent event;
        event.id = batch.through + i + 1;
        std::uint8_t lifetime = 0;
        if (!reader.get(event.tick) || event.tick > tick
            || !reader.get(event.generation) || event.generation > generation
            || !reader.get(lifetime) || lifetime > UINT64_MAX - event.tick) return false;
        event.expiry = lifetime ? event.tick + lifetime : 0;
        if (!read_payload(reader, event.tick, event.expiry, event.payload)) return false;
        batch.events.push_back(std::move(event));
    }
    return true;
}

} // namespace av::net
