#include "av/net/snapshots.hpp"
#include <nlohmann/json.hpp>

#include <cmath>
#include <tuple>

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

const Snapshot emptySnapshot;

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

constexpr auto fieldCount = std::tuple_size_v<decltype(fields(emptySnapshot.players[0]))>;
using Mask = std::uint64_t;
static_assert(fieldCount * roomCapacity < sizeof(Mask) * 8);

void write_text(Writer& writer, std::string_view text, std::size_t limit)
{
    text = text.substr(0, limit);
    writer.put(static_cast<std::uint8_t>(text.size()));
    writer.data.append(text);
}

bool read_shots(Reader& reader, std::array<DuelShotStats, 2>& shots)
{
    for (auto& stats : shots) {
        std::uint8_t fired = 0, hit = 0, counterStrafe = 0;
        if (!reader.get(fired) || fired > 1 || !reader.get(hit) || hit > 1
            || !reader.get(counterStrafe) || counterStrafe > 1) return false;
        stats.fired = fired != 0;
        stats.hit = hit != 0;
        stats.counterStrafe = counterStrafe != 0;
        for (auto& count : stats.zoneHits) {
            if (!reader.get(count)) return false;
        }
    }
    return true;
}

bool read_text(Reader& reader, std::string& text, std::size_t limit)
{
    std::uint8_t size = 0;
    if (!reader.get(size) || size > limit || size > reader.rest.size()) return false;
    text = reader.rest.substr(0, size);
    reader.rest.remove_prefix(size);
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
    const auto* prior = history.find(baseline);
    if (!prior || prior->generation != snapshot.generation) {
        prior = &emptySnapshot;
        baseline = 0;
    }
    Writer writer;
    writer.put(snapshot.tick);
    writer.put(baseline);
    writer.put(snapshot.generation);
    const auto maskIndex = writer.data.size();
    writer.put(Mask{});
    Mask bit = 1;
    Mask mask = 0;
    for (std::size_t i = 0; i < roomCapacity; ++i) {
        const auto player = fields(snapshot.players[i]);
        const auto old = fields(prior->players[i]);
        auto write_field = [&](auto field, auto previous) {
            if (field != previous) {
                using T = decltype(field);
                if constexpr (std::same_as<T, double>) {
                    writer.put(std::bit_cast<std::uint64_t>(field));
                } else if constexpr (std::same_as<T, bool>) {
                    writer.put(static_cast<std::uint8_t>(field));
                } else {
                    writer.put(field);
                }
                mask |= bit;
            }
            bit <<= 1;
        };
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (write_field(std::get<I>(player), std::get<I>(old)), ...);
        }(std::make_index_sequence<fieldCount>{});
    }
    Writer encodedMask;
    encodedMask.put(mask);
    writer.data.replace(maskIndex, sizeof(mask), encodedMask.data);
    if (snapshot.duel) {
        const auto& d = *snapshot.duel;
        writer.put(static_cast<std::uint8_t>(d.phase));
        writer.put(d.round);
        writer.put(d.deadline);
        writer.put(d.slot);
        writer.put(static_cast<std::uint8_t>(d.attacker));
        for (auto value : d.peek) writer.put(value);
        for (auto value : d.enemyPulse) writer.put(value);
        for (auto value : d.score) writer.put(value);
        writer.put(d.result.round);
        writer.put(d.result.setup);
        writer.put(d.result.winner);
        for (auto value : d.result.damage) writer.put(value);
        for (auto value : d.result.reaction) writer.put(value);
        writer.put(d.result.duration);
        for (const auto& shots : d.result.shots) {
            writer.put(static_cast<std::uint8_t>(shots.fired));
            writer.put(static_cast<std::uint8_t>(shots.hit));
            writer.put(static_cast<std::uint8_t>(shots.counterStrafe));
            for (auto value : shots.zoneHits) writer.put(value);
        }
        writer.put(static_cast<std::uint8_t>(d.paused));
        writer.put(d.votes);
        writer.put(d.flags);
        writer.put(d.flagFailures);
        writer.put(static_cast<std::uint8_t>(d.result.reason));
        write_text(writer, d.result.scene, maxDuelSceneId);
        write_text(writer, d.result.map, maxDuelMapId);
        writer.put(d.result.mapGeneration);
        writer.put(d.mapGeneration);
        writer.put(d.loadId);
        writer.put(d.sceneLimit);
        writer.put(d.deathTick);
        writer.put(d.nextFreeze);
        write_text(writer, d.map, maxDuelMapId);
        write_text(writer, d.loadingMap, maxDuelMapId);
        write_text(writer, d.weapon, maxDuelWeaponId);
    }
    constexpr auto eventHeader = sizeof(eventThrough) + sizeof(std::uint8_t);
    constexpr std::size_t reservedBytes = 32;
    const auto baseSize = writer.data.size() + eventHeader;
    const auto eventBytes = baseSize < maxSealedBody - reservedBytes
        ? maxSealedBody - reservedBytes - baseSize : 0;
    Writer encodedEvents;
    const auto count = write_events(encodedEvents, eventThrough, events, eventBytes);
    if (eventsWritten) *eventsWritten = count;
    writer.data.insert(sizeof(snapshot.tick) + sizeof(baseline) + sizeof(snapshot.generation),
                       encodedEvents.data);
    return writer.data;
}

std::optional<Snapshot> decode_snapshot(Reader& body, const SnapshotHistory& history,
                                        EventBatch* events)
{
    Tick tick = 0;
    std::uint64_t baseline = 0;
    std::uint32_t generation = 0;
    EventBatch batch;
    Mask mask = 0;
    if (!body.get(tick) || !body.get(baseline) || !body.get(generation)
        || !read_events(body, tick, generation, batch) || !body.get(mask)
        || (mask >> (fieldCount * roomCapacity)) != 0) {
        return std::nullopt;
    }
    const auto* prior = baseline == 0 ? &emptySnapshot : history.find(baseline);
    if (!prior || (baseline != 0 && prior->generation != generation)) {
        return std::nullopt;
    }
    Snapshot snapshot{tick, prior->players};
    snapshot.generation = generation;
    for (auto& player : snapshot.players) {
        bool ok = true;
        auto read_field = [&](auto& field) {
            using T = std::remove_reference_t<decltype(field)>;
            if ((mask & 1) != 0) {
                if constexpr (std::same_as<T, double>) {
                    std::uint64_t bits{};
                    ok = body.get(bits) && ok;
                    field = std::bit_cast<double>(bits);
                    ok = ok && std::isfinite(field);
                } else if constexpr (std::same_as<T, bool>) {
                    std::uint8_t value{};
                    ok = body.get(value) && value <= 1 && ok;
                    field = value != 0;
                } else {
                    ok = body.get(field) && ok;
                }
            }
            mask >>= 1;
        };
        std::apply([&](auto&... field) { (read_field(field), ...); }, fields(player));
        if (!ok || player.weapon.slot > 3 || (player.id == 0 && player != PlayerState{})) {
            return std::nullopt;
        }
    }
    if (!body.rest.empty()) {
        auto& d = snapshot.duel.emplace();
        std::uint8_t phase = 0;
        std::uint8_t attacker = 0, paused = 0, reason = 0;
        if (!body.get(phase) || phase > static_cast<std::uint8_t>(DuelPhase::complete)
            || !body.get(d.round) || !body.get(d.deadline) || !body.get(d.slot)
            || d.slot >= roomCapacity || !body.get(attacker) || attacker > 1
            || !body.get(d.peek[0]) || !body.get(d.peek[1])
            || !body.get(d.enemyPulse[0]) || !body.get(d.enemyPulse[1])
            || !body.get(d.score[0]) || !body.get(d.score[1])
            || !body.get(d.result.round) || d.result.round > d.round
            || !body.get(d.result.setup) || !body.get(d.result.winner)
            || d.result.winner > roomCapacity
            || !body.get(d.result.damage[0]) || !body.get(d.result.damage[1])
            || !body.get(d.result.reaction[0]) || !body.get(d.result.reaction[1])
            || !body.get(d.result.duration)
            || !read_shots(body, d.result.shots)
            || !body.get(paused) || paused > 1
            || !body.get(d.votes) || d.votes > 3 || !body.get(d.flags) || d.flags > 3
            || !body.get(d.flagFailures) || d.flagFailures > 3
            || !body.get(reason) || reason > static_cast<std::uint8_t>(DuelEnd::abandoned)
            || !read_text(body, d.result.scene, maxDuelSceneId)
            || !read_text(body, d.result.map, maxDuelMapId)
            || !body.get(d.result.mapGeneration)
            || !body.get(d.mapGeneration) || !body.get(d.loadId) || !body.get(d.sceneLimit)
            || !body.get(d.deathTick) || !body.get(d.nextFreeze)
            || !read_text(body, d.map, maxDuelMapId)
            || !read_text(body, d.loadingMap, maxDuelMapId)
            || !read_text(body, d.weapon, maxDuelWeaponId)) {
            return std::nullopt;
        }
        d.phase = static_cast<DuelPhase>(phase);
        d.attacker = attacker != 0;
        d.paused = paused != 0;
        d.result.reason = static_cast<DuelEnd>(reason);
    }
    if (!body.rest.empty()) return std::nullopt;
    if (events) *events = std::move(batch);
    return snapshot;
}

} // namespace av::net
