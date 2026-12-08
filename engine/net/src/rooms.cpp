#include "av/net/rooms.hpp"
#include "av/core/log.hpp"
#include "av/net/duels.hpp"
#include "av/net/duel_bot.hpp"
#include "av/net/moves.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace av::net {
namespace {

constexpr std::size_t maxRedemptions = 4096;
constexpr std::size_t maxAdminRequests = 4096;
constexpr Tick adminRetention = 8 * tickRate;
constexpr UdpEndpoint soloEndpoint{};
constexpr std::size_t credentialSaltSize = Tag{}.size() / 2;
struct SeatResults {
    std::uint32_t wins = 0;
    std::uint32_t losses = 0;
    std::uint32_t draws = 0;
};

struct SessionReport {
    std::uint32_t mapGeneration = 0;
    std::array<SeatResults, roomCapacity> results{};
};

Tag seat_nonce(const Tag& seat, Tag nonce)
{
    // Preserve the token size while giving each seat credential a fresh nonce.
    const auto proof = mac(bytes(seat), bytes(nonce).substr(0, credentialSaltSize));
    std::copy_n(proof.begin(), credentialSaltSize, nonce.begin() + credentialSaltSize);
    return nonce;
}

Tag token_signature(std::string_view secret, const RoomToken& token)
{
    Writer claim{"AimVal room token v1"};
    claim.put(token.room);
    claim.put(token.nonce);
    claim.put(token.expires);
    return mac(secret, claim.data);
}

struct Peer {
    UdpEndpoint endpoint{};
    std::uint64_t session = 0;
    Tag joinNonce{};
    Tag handshakeNonce{};
    Tag key{};
    Tick lastPacket = 0;
    Tick joined = 0;
    ReceiveWindow received;
    MoveQueue moves;
    SnapshotHistory snapshots;
    std::uint64_t nextSnapshot = 2; // Welcome uses 1.
    std::uint64_t snapshotAck = 0;
    std::uint64_t eventAck = 0, lastEventSent = 0;
};

struct Room {
    Tag id{};
    Tick emptySince = 0;
    std::optional<Tick> initialJoinUntil;
    bool everJoined = false;
    std::optional<Tick> reconnectUntil;
    std::optional<Tick> endedAt;
    std::array<Tag, roomCapacity> seats{};
    SessionReport report;
    std::array<Peer, roomCapacity> players{};
    std::unique_ptr<RoomSimulation> simulation;
    std::unique_ptr<DuelBot> bot;
    std::unique_ptr<Client> botClient;
    std::string map;
    std::vector<DuelResult> results;
    HitboxHistory hitboxes;
    DuelState lastState;
    std::uint32_t generation = 0;
    std::uint64_t lastEvent = 0;
    std::deque<RoomEvent> events;
    std::array<SlotSkins, roomCapacity> skins{};

    [[nodiscard]] std::optional<Tick> admission_deadline() const
    {
        return reconnectUntil ? reconnectUntil : initialJoinUntil;
    }

    void record_result(const Tag& id, const DuelHistory& history)
    {
        const auto* duel = simulation->duel_state();
        if (!duel || !duel->result.round ||
            (!results.empty() && results.back().round >= duel->result.round)) return;
        results.push_back(duel->result);
        const auto& result = results.back();
        if (result.reason != DuelEnd::skipped && result.reason != DuelEnd::abandoned) {
            for (std::size_t i = 0; i < report.results.size(); ++i) {
                auto& seat = report.results[i];
                if (!result.winner) ++seat.draws;
                else if (result.winner == i + 1) ++seat.wins;
                else ++seat.losses;
            }
        }
        if (history) history(id, result.map.empty() ? map : result.map, result.scene, *duel);
    }

    void add_event(Tick now, const EventPayload& payload)
    {
        const bool transient = std::holds_alternative<ShotEvent>(payload)
                            || std::holds_alternative<FoleyEvent>(payload);
        if (events.size() == eventHistory) events.pop_front();
        events.push_back({++lastEvent, now, transient ? now + effectLifetime : 0,
                          generation, payload});
    }

    void record_controls(Tick now)
    {
        const auto* duel = simulation->duel_state();
        if (!duel) return;
        if (duel->round != lastState.round || (lastState.mapGeneration != 0
            && duel->mapGeneration != lastState.mapGeneration)) ++generation;
        if (duel->mapGeneration != 0) report.mapGeneration = duel->mapGeneration;
        if (!duel->map.empty()) map = duel->map;
        if (duel->phase != lastState.phase || duel->round != lastState.round)
            add_event(now, PhaseEvent{duel->phase});
        if (duel->paused != lastState.paused) add_event(now, PauseEvent{duel->paused});
        if (duel->votes != lastState.votes) add_event(now, VoteEvent{duel->votes});
        if (duel->flags != lastState.flags)
            add_event(now, FlagEvent{duel->flags, std::string(simulation->setup_id())});
        lastState = *duel;
    }

    void load(std::unique_ptr<RoomSimulation> next)
    {
        if (simulation) ++generation;
        simulation = std::move(next);
        lastState = {};
        ++report.mapGeneration;
        results.clear();
        hitboxes = {};
    }

    void end(Tick now)
    {
        if (endedAt) return;
        endedAt = now;
        initialJoinUntil.reset();
        reconnectUntil.reset();
        simulation->end_session(now);
    }
};

struct AdminResult {
    Tick expires;
    Tag room;
    RoomError error = RoomError::none;
};

struct ClosedSession {
    Tag id;
    Tick expires;
    SessionReport report;
    std::vector<DuelResult> results;
};

bool read_label(Reader& reader, std::string_view& label)
{
    std::uint8_t length = 0;
    if (!reader.get(length) || length == 0 || length > 32 || length > reader.rest.size()) {
        return false;
    }
    label = reader.rest.substr(0, length);
    reader.rest.remove_prefix(length);
    return std::ranges::all_of(label, [](unsigned char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

bool read_room_options(Reader& reader, std::string_view mode, std::string_view& bot,
                       std::array<Tag, roomCapacity>& seats)
{
    if (reader.rest.size() == Tag{}.size()) return true;
    if (reader.rest.empty()) return false;
    if (reader.rest.front() != 0) {
        if (!read_label(reader, bot) || (mode != "duels" && !mode.starts_with("duels-"))
            || !duel_bot_rank(bot)) return false;
    }
    if (reader.rest.size() == Tag{}.size()) return true;
    std::uint8_t marker = 0;
    return reader.get(marker) && marker == 0 && reader.get(seats[0]) && reader.get(seats[1])
        && seats[0] != Tag{} && seats[0] != seats[1]
        && (bot.empty() ? seats[1] != Tag{} : seats[1] == Tag{});
}

constexpr std::uint32_t authoredTiming = 0xffffffff;

bool read_timing(Reader& reader, DuelTiming& timing)
{
    std::uint32_t freeze, limit;
    if (!reader.get(freeze) || !reader.get(limit)
        || (freeze != authoredTiming && freeze > 60 * tickRate)
        || (limit != authoredTiming && limit > 600 * tickRate)) return false;
    if (freeze != authoredTiming) timing.freeze = freeze;
    if (limit != authoredTiming) timing.limit = limit;
    return true;
}

void send_challenge(const Cookies& cookies, UdpEndpoint from, Kind kind, Reader& body,
                    Tick now, const SendPacket& send)
{
    const auto hello = read_challenge(body);
    if (!hello || hello->cookie != Tag{}) {
        return;
    }
    auto reply = message(kind == Kind::hello ? Kind::challenge : Kind::adminChallenge);
    reply.put(hello->nonce);
    reply.put(cookies.issue(from, hello->nonce, now, kind));
    send(from, reply.data);
}

void welcome(const Room& room, const Peer& peer, std::size_t seat, const SendPacket& send)
{
    Writer payload;
    write_welcome(payload, peer.joined, static_cast<std::uint8_t>(seat), room.skins);
    send(peer.endpoint, seal(Kind::welcome, {peer.session, 1, 0}, payload.data, peer.key));
}

} // namespace

void write_welcome(Writer& writer, Tick tick, std::uint8_t seat,
                   const std::array<SlotSkins, roomCapacity>& skins)
{
    writer.put(tick);
    writer.put(seat);
    for (const auto& slots : skins) write_slot_skins(writer, slots);
}

struct Rooms::State {
    std::size_t limit;
    std::string secret;
    SimulationFactory simulation;
    RewindMode rewind;
    SoloBotFactory soloBot;
    DuelHistory history;
    DuelFlagSink flags;
    std::function<bool(std::string_view)> refreshScenes;
    Cookies cookies;
    std::map<Tag, Room> rooms;
    std::map<std::uint64_t, std::pair<Room*, Peer*>> sessions;
    std::map<Tag, std::uint64_t> redeemed;
    std::map<Tag, AdminResult> adminResults;
    std::deque<ClosedSession> closedSessions;
    std::uint64_t unixSeconds = 0;
    std::uint64_t nextSession = 1;
    std::uint64_t hits = 0;

    State(std::size_t limit, std::string secret, SimulationFactory simulation, RewindMode rewind,
          SoloBotFactory soloBot, DuelHistory history,
          std::function<bool(std::string_view)> refreshScenes, DuelFlagSink flags)
        : limit(limit), secret(std::move(secret)), simulation(std::move(simulation)), rewind(rewind),
          soloBot(std::move(soloBot)), history(std::move(history)),
          refreshScenes(std::move(refreshScenes)), flags(std::move(flags)) {}

    void remove(Room& room, Peer& peer, Tick now)
    {
        const auto seat = static_cast<std::size_t>(&peer - room.players.data());
        room.skins[seat] = {};
        sessions.erase(peer.session);
        peer = {};
        if (std::ranges::all_of(room.players, [](const Peer& p) { return p.session == 0; })) {
            room.emptySince = now;
        }
    }

    void connect(UdpEndpoint from, Reader& body, Tick now, const SendPacket& send)
    {
        Challenge proof;
        if (!body.get(proof.nonce) || !body.get(proof.cookie)) {
            return;
        }
        const auto token = read_token(body);
        SlotSkins joinSkins{};
        if (!token || !read_slot_skins(body, joinSkins) || !body.rest.empty()
            || !cookies.verify(from, proof, now, Kind::hello)
            || token->expires <= unixSeconds || token->expires - unixSeconds > maxTokenLifetime
            || !same_tag(token->signature, token_signature(secret, *token))) {
            return;
        }
        const auto found = rooms.find(token->room);
        if (found == rooms.end()) {
            return;
        }
        auto& room = found->second;
        const auto deadline = room.admission_deadline();
        if (room.endedAt || (deadline && now >= *deadline)) return;
        for (std::size_t i = 0; i < room.players.size(); ++i) {
            const auto& peer = room.players[i];
            if (peer.session != 0 && peer.endpoint == from && peer.joinNonce == token->nonce
                && peer.handshakeNonce == proof.nonce
                && same_tag(peer.key, session_key(proof, *token))) {
                welcome(room, peer, i, send);
                return;
            }
        }
        if (room.simulation->finished() && !room.reconnectUntil) return;
        if (redeemed.size() >= maxRedemptions || redeemed.contains(token->nonce)) {
            return;
        }
        auto slot = std::ranges::find_if(room.players, [](const Peer& p) {
            return p.session == 0;
        });
        if (room.bot && from == soloEndpoint) {
            if (!room.botClient) return;
            slot = room.players.begin() + 1;
        } else if (room.seats[0] != Tag{}) {
            const auto seat = std::ranges::find_if(room.seats, [&](const Tag& seat) {
                return seat != Tag{} && same_tag(token->nonce, seat_nonce(seat, token->nonce));
            });
            if (seat == room.seats.end()) return;
            slot = room.players.begin() + (seat - room.seats.begin());
        } else if (room.bot) {
            slot = room.players.begin();
        }
        if (slot == room.players.end() || slot->session != 0
            || std::ranges::any_of(room.players, [&](const Peer& p) {
                return p.session != 0 && p.endpoint == from;
            })) {
            return;
        }
        const auto seat = static_cast<std::size_t>(slot - room.players.begin());
        if (room.skins[seat] != joinSkins) {
            room.skins[seat] = joinSkins;
            room.simulation->set_skins(seat, joinSkins);
            room.add_event(now, SkinsEvent{static_cast<std::uint8_t>(seat), joinSkins});
        }
        redeemed.emplace(token->nonce, token->expires);
        slot->endpoint = from;
        slot->session = nextSession++;
        slot->joinNonce = token->nonce;
        slot->handshakeNonce = proof.nonce;
        slot->key = session_key(proof, *token);
        slot->lastPacket = slot->joined = now;
        slot->eventAck = slot->lastEventSent = room.lastEvent;
        sessions.emplace(slot->session, std::pair(&room, &*slot));
        if (room.initialJoinUntil && !room.everJoined) {
            room.initialJoinUntil = now + duelLoadTimeout;
            room.everJoined = true;
        }
        if ((room.bot && from != soloEndpoint)
            || std::ranges::all_of(room.players, [](const Peer& p) { return p.session != 0; })) {
            room.initialJoinUntil.reset();
            room.reconnectUntil.reset();
        }
        welcome(room, *slot, seat, send);
    }
};

void write_token(Writer& writer, const RoomToken& token)
{
    writer.put(token.room);
    writer.put(token.nonce);
    writer.put(token.expires);
    writer.put(token.signature);
}

std::optional<RoomToken> read_token(Reader& reader)
{
    RoomToken token;
    if (reader.get(token.room) && reader.get(token.nonce) && reader.get(token.expires)
        && reader.get(token.signature)) {
        return token;
    }
    return std::nullopt;
}

RoomToken issue_token(std::string_view secret, const Tag& room, std::uint64_t expires,
                     const Tag& seat)
{
    RoomToken token{room, random_tag(), expires, {}};
    if (seat != Tag{}) token.nonce = seat_nonce(seat, token.nonce);
    token.signature = token_signature(secret, token);
    return token;
}

Tag session_key(const Challenge& proof, const RoomToken& token)
{
    Writer material{"AimVal session v1"};
    material.put(proof.nonce);
    material.put(token.signature);
    return mac(bytes(proof.cookie), material.data);
}

std::string create_room_request(const Challenge& proof, std::string_view secret,
                                std::string_view map, std::string_view mode, std::string_view bot,
                                const std::array<Tag, roomCapacity>& seats, DuelTiming timing)
{
    auto request = message(Kind::createRoom);
    request.put(proof.nonce);
    request.put(proof.cookie);
    if (map.empty() || mode.empty()) throw std::invalid_argument("Empty map or mode");
    if (timing.freeze.value_or(0) > 60 * tickRate || timing.limit.value_or(0) > 600 * tickRate) {
        throw std::invalid_argument("Invalid duel timing");
    }
    for (const auto label : {map, mode}) {
        if (label.empty()) continue;
        if (label.size() > 32) {
            throw std::invalid_argument("Invalid map or mode length");
        }
        request.put(static_cast<std::uint8_t>(label.size()));
        request.data.append(label);
    }
    request.put(static_cast<std::uint32_t>(timing.freeze.value_or(authoredTiming)));
    request.put(static_cast<std::uint32_t>(timing.limit.value_or(authoredTiming)));
    if (!bot.empty()) {
        if (bot.size() > 32) throw std::invalid_argument("Invalid bot rank length");
        request.put(static_cast<std::uint8_t>(bot.size()));
        request.data.append(bot);
    }
    if (seats[0] != Tag{}) {
        request.put(std::uint8_t{0});
        for (const auto& seat : seats) request.put(seat);
    }
    request.put(mac(secret, request.data));
    return request.data;
}

Rooms::Rooms(std::size_t limit, std::string secret, SimulationFactory simulation, RewindMode rewind,
             SoloBotFactory soloBot, DuelHistory history,
             std::function<bool(std::string_view)> refreshScenes, DuelFlagSink flags)
    : state_(std::make_unique<State>(limit, std::move(secret), std::move(simulation), rewind,
                                     std::move(soloBot), std::move(history), std::move(refreshScenes),
                                     std::move(flags)))
{
    if (!state_->simulation || limit == 0 || limit > 1024 || state_->secret.size() > 1024
        || (!state_->secret.empty() && state_->secret.size() < 32)) {
        throw std::invalid_argument("Invalid room limit or lobby secret length");
    }
}

Rooms::~Rooms() = default;

void Rooms::receive(UdpEndpoint from, std::string_view packet, Tick now,
                    std::uint64_t unixSeconds, const SendPacket& send)
{
    auto& state = *state_;
    if (state.secret.empty()) {
        return;
    }
    if (unixSeconds > state.unixSeconds) {
        state.unixSeconds = unixSeconds;
        std::erase_if(state.redeemed, [&](const auto& entry) {
            return entry.second <= unixSeconds;
        });
    }
    Reader body(packet);
    const auto kind = read_kind(body);
    if (kind == Kind::hello) {
        send_challenge(state.cookies, from, *kind, body, now, send);
    } else if (kind == Kind::connect) {
        state.connect(from, body, now, send);
    } else if (kind == Kind::leave || kind == Kind::input) {
        std::uint64_t session = 0;
        if (!body.get(session)) {
            return;
        }
        const auto found = state.sessions.find(session);
        if (found == state.sessions.end()) {
            return;
        }
        auto [room, peer] = found->second;
        Header header;
        if (peer->endpoint != from || !open(*kind, packet, peer->key, header, body)) {
            return;
        }
        if (kind == Kind::leave) {
            if (body.rest.empty() && header.sequence > peer->received.newest()) {
                if (room->simulation->duel_state() || room->seats[0] != Tag{} || room->bot)
                    room->end(now);
                state.remove(*room, *peer, now);
            }
            return;
        }
        auto batch = decode_moves(body);
        const bool newest = header.sequence > peer->received.newest();
        if (!batch || !peer->received.accept(header.sequence)) {
            return;
        }
        peer->lastPacket = now;
        if (newest && batch->skins) {
            const auto seat = static_cast<std::size_t>(peer - room->players.data());
            if (room->skins[seat] != *batch->skins) {
                room->skins[seat] = *batch->skins;
                room->simulation->set_skins(seat, *batch->skins);
                room->add_event(now, SkinsEvent{static_cast<std::uint8_t>(seat), *batch->skins});
            }
        }
        if (batch->eventAck > peer->eventAck && batch->eventAck <= peer->lastEventSent)
            peer->eventAck = batch->eventAck;
        const auto* ack = peer->snapshots.find(header.ack);
        if (header.ack > peer->snapshotAck && ack) {
            peer->snapshotAck = header.ack;
        }
        if (newest && ack && ack->duel && batch->control != DuelControl::none) {
            const std::string_view arg = batch->control == DuelControl::buyWeapon
                ? std::string_view(batch->weapon) : std::string_view(batch->map);
            room->simulation->duel_control(static_cast<std::size_t>(peer - room->players.data()),
                                           batch->control, *ack->duel, now, arg);
            for (const auto& flag : room->simulation->take_flags()) {
                if (!state.flags || !state.flags(room->id, room->map, flag))
                    room->simulation->fail_flag(flag);
            }
            room->record_controls(now);
        }
        for (auto& views : batch->views) {
            for (auto& view : views) {
                // Keep the shot's original snapshot bound on retransmission.
                if (view && view->snapshotSequence > header.ack) {
                    view.reset();
                }
            }
        }
        const auto round = room->simulation->round();
        if (round == 0 || (ack && ack->duel && ack->duel->round == round)) {
            peer->moves.insert(now, *batch);
        }
    }
}

void Rooms::admin(UdpEndpoint from, std::string_view packet, Tick now, const SendPacket& send)
{
    auto& state = *state_;
    if (state.secret.empty()) {
        return;
    }
    Reader body(packet);
    const auto kind = read_kind(body);
    if (kind == Kind::adminHello) {
        send_challenge(state.cookies, from, *kind, body, now, send);
        return;
    }
    Challenge proof;
    std::string_view map;
    std::string_view mode;
    std::string_view botRank;
    DuelTiming timing;
    std::array<Tag, roomCapacity> seats{};
    Tag roomId{};
    Tag signature;
    std::uint32_t sceneIndex = 0;
    if (!is_admin_request(kind)
        || !body.get(proof.nonce) || !body.get(proof.cookie)
        || (kind == Kind::createRoom && (!read_label(body, map) || !read_label(body, mode)))
        || (kind == Kind::createRoom && !read_timing(body, timing))
        || (kind == Kind::createRoom && !read_room_options(body, mode, botRank, seats))
        || (kind != Kind::createRoom && kind != Kind::refreshScenes && !body.get(roomId))
        || (kind == Kind::sessionScene && !body.get(sceneIndex))
        || ((kind == Kind::loadRoomMap || kind == Kind::refreshScenes) && !read_label(body, map))
        || !body.get(signature) || !body.rest.empty()
        || !state.cookies.verify(from, proof, now, Kind::adminHello)
        || !same_tag(signature, mac(state.secret, packet.substr(0, packet.size() - 16)))) {
        return;
    }
    if (kind == Kind::loadRoomMap || kind == Kind::refreshScenes) {
        std::erase_if(state.adminResults, [&](const auto& entry) { return entry.second.expires <= now; });
        auto prior = state.adminResults.find(proof.nonce);
        if (prior == state.adminResults.end() && state.adminResults.size() < maxAdminRequests) {
            Tag response{};
            if (kind == Kind::refreshScenes) {
                if (state.refreshScenes && state.refreshScenes(map)) response = proof.nonce;
            } else if (const auto found = state.rooms.find(roomId);
                       found != state.rooms.end() && !found->second.endedAt
                       && found->second.simulation->request_map(map)) {
                response = roomId;
            }
            prior = state.adminResults.emplace(proof.nonce,
                AdminResult{now + adminRetention, response}).first;
        }
        auto reply = message(Kind::roomStatus);
        reply.put(proof.nonce);
        reply.put(prior != state.adminResults.end() ? prior->second.room : Tag{});
        reply.put(mac(state.secret, reply.data));
        send(from, reply.data);
        return;
    }
    if (kind == Kind::sessionStatus || kind == Kind::endSession || kind == Kind::sessionScene) {
        const auto found = state.rooms.find(roomId);
        Room* room = found == state.rooms.end() ? nullptr : &found->second;
        if (room && kind == Kind::endSession) room->end(now);
        if (room) room->record_result(roomId, state.history);
        const auto closed = std::ranges::find(state.closedSessions, roomId, &ClosedSession::id);
        const auto* results = room ? &room->results :
            closed != state.closedSessions.end() ? &closed->results : nullptr;
        if (kind == Kind::sessionScene) {
            auto reply = message(Kind::sceneReport);
            reply.put(proof.nonce);
            const nlohmann::json result = results && sceneIndex < results->size()
                ? nlohmann::json((*results)[sceneIndex]) : nlohmann::json(nullptr);
            reply.data.append(result.dump());
            reply.put(mac(state.secret, reply.data));
            if (reply.data.size() <= maxDatagram) send(from, reply.data);
            return;
        }
        SessionReport report;
        if (room) {
            report = room->report;
        } else {
            if (closed != state.closedSessions.end()) report = closed->report;
        }
        auto reply = message(Kind::sessionReport);
        reply.put(proof.nonce);
        reply.put(static_cast<std::uint8_t>(room && !room->endedAt));
        reply.put(report.mapGeneration);
        for (const auto& seat : report.results) {
            reply.put(seat.wins);
            reply.put(seat.losses);
            reply.put(seat.draws);
        }
        reply.put(static_cast<std::uint32_t>(results ? results->size() : 0));
        const auto deadline = room ? room->admission_deadline() : std::nullopt;
        reply.put(deadline ? static_cast<std::uint32_t>(*deadline > now ? *deadline - now : 0)
                           : std::uint32_t{0xffffffff});
        reply.put(mac(state.secret, reply.data));
        send(from, reply.data);
        return;
    }
    if (kind == Kind::lookupRoom) {
        auto reply = message(Kind::roomStatus);
        reply.put(proof.nonce);
        const auto found = state.rooms.find(roomId);
        reply.put(found != state.rooms.end() && !found->second.endedAt ? roomId : Tag{});
        reply.put(mac(state.secret, reply.data));
        send(from, reply.data);
        return;
    }
    std::erase_if(state.adminResults, [&](const auto& entry) {
        return entry.second.expires <= now;
    });
    roomId = {};
    RoomError roomError = RoomError::none;
    auto prior = state.adminResults.find(proof.nonce);
    if (prior != state.adminResults.end()) {
        roomId = prior->second.room;
        roomError = prior->second.error;
    } else if (state.adminResults.size() < maxAdminRequests) {
        std::unique_ptr<RoomSimulation> simulation;
        std::unique_ptr<DuelBot> bot;
        try {
            if (state.rooms.size() < state.limit && (botRank.empty() || state.soloBot)) {
                simulation = state.simulation(map, mode);
                if (simulation && !simulation->set_duel_timing(timing)) simulation.reset();
                if (simulation && !botRank.empty()) {
                    bot = state.soloBot(botRank);
                    if (bot) simulation->set_solo(true);
                }
            }
        } catch (const MapLoading&) {
            return;
        } catch (const NoPlayableScenes&) {
            roomError = RoomError::noPlayableScenes;
        } catch (const MapBusy&) {
            roomError = RoomError::mapBusy;
        } catch (const RulesetMissing& error) {
            av::log(av::LogLevel::error, error.what());
            roomError = RoomError::rulesetMissing;
        }
        if (simulation && (botRank.empty() || bot)) {
            do {
                roomId = random_tag();
            } while (roomId == Tag{} || state.rooms.contains(roomId)
                || std::ranges::find(state.closedSessions, roomId, &ClosedSession::id)
                       != state.closedSessions.end());
            auto [room, inserted] = state.rooms.try_emplace(roomId);
            room->second.id = roomId;
            room->second.emptySince = now;
            room->second.load(std::move(simulation));
            room->second.map = map;
            room->second.bot = std::move(bot);
            room->second.seats = seats;
            if (room->second.simulation->duel_state())
                room->second.initialJoinUntil = now + emptyRoomTimeout;
        }
        state.adminResults.emplace(proof.nonce, AdminResult{now + adminRetention, roomId, roomError});
    }
    if (roomError != RoomError::none) {
        auto reply = message(Kind::roomError);
        reply.put(proof.nonce);
        reply.put(static_cast<std::uint8_t>(roomError));
        reply.put(mac(state.secret, reply.data));
        send(from, reply.data);
        return;
    }
    auto reply = message(Kind::roomCreated);
    reply.put(proof.nonce);
    reply.put(roomId);
    reply.put(mac(state.secret, reply.data));
    send(from, reply.data);
}

std::size_t Rooms::step(Tick now, const SendPacket& send)
{
    auto& state = *state_;
    std::size_t activeRooms = 0;
    for (auto& [id, room] : state.rooms) {
        if (room.endedAt && !room.simulation->duel_state()) {
            for (auto& peer : room.players) state.remove(room, peer, now);
            continue;
        }
        const SendPacket sendPeer = [&](UdpEndpoint to, std::string_view packet) {
            if (to == soloEndpoint && room.botClient) room.botClient->receive(packet, now);
            else send(to, packet);
        };
        for (auto& peer : room.players) {
            if (!peer.session || now - peer.lastPacket < peerTimeout) continue;
            state.remove(room, peer, now);
            if (!room.endedAt && (room.seats[0] != Tag{} || room.bot)) {
                if (!room.initialJoinUntil && !room.reconnectUntil)
                    room.reconnectUntil = now + emptyRoomTimeout;
                room.simulation->wait_for_reconnect(now);
                for (auto& member : room.players) member.moves = {};
                room.hitboxes = {};
            } else if (room.simulation->duel_state()) {
                room.end(now);
            }
        }
        if (const auto deadline = room.admission_deadline(); deadline && now >= *deadline)
            room.end(now);
        room.record_result(id, state.history);
        if (room.bot) {
            if (room.endedAt || room.players[0].session == 0) {
                if (room.players[1].session != 0) state.remove(room, room.players[1], now);
                room.botClient.reset();
                if (room.endedAt) room.bot.reset();
            } else {
                if (!room.botClient) {
                    auto token = issue_token(state.secret, id, state.unixSeconds + maxTokenLifetime);
                    room.botClient = std::make_unique<Client>(token,
                        [](PlayerState p, const sim::PlayerInput&) { return p; });
                    room.botClient->set_skins(room.bot->skins());
                }
                auto& client = *room.botClient;
                if (const auto& duel = client.latest().duel; duel && duel->phase == DuelPhase::loading)
                    client.map_ready(duel->loadId);
                const auto packet = client.step(
                    now, room.bot->input(client, now, room.simulation->projectile_world()));
                if (!packet.empty()) receive(soloEndpoint, packet, now, state.unixSeconds, sendPeer);
            }
        }
        std::array<PlayerMove, roomCapacity> moves{};
        std::array<ShotViews, roomCapacity> views{};
        bool active = false;
        for (std::size_t i = 0; i < room.players.size(); ++i) {
            auto& peer = room.players[i];
            if (peer.session != 0) {
                moves[i] = {peer.session, peer.moves.take(now, &views[i])};
                active = true;
            }
        }
        if (!active) {
            continue;
        }
        ++activeRooms;
        const auto previousRound = room.simulation->round();
        const auto* beforeDuel = room.simulation->duel_state();
        const auto previousMapGeneration = beforeDuel ? beforeDuel->mapGeneration : 0;
        const auto players = room.simulation->step(now, moves);
        room.record_controls(now);
        const auto round = room.simulation->round();
        const auto* afterDuel = room.simulation->duel_state();
        const auto currentMapGeneration = afterDuel ? afterDuel->mapGeneration : 0;
        if (round != previousRound || currentMapGeneration != previousMapGeneration) {
            room.hitboxes = {};
            for (std::size_t i = 0; i < moves.size(); ++i) {
                const auto yaw = players[i].movement.view.yaw;
                room.players[i].moves.reset(static_cast<std::uint16_t>(
                    std::lround(yaw * 65536 / (2 * std::numbers::pi))));
            }
        }
        const auto current = room.simulation->hitboxes(players);
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const auto& move = moves[i];
            const auto count = std::max<std::size_t>(move.input.shotCount,
                room.simulation->continuing_burst(i) ? 1 : 0);
            for (std::size_t shot = 0; shot < count; ++shot) {
                const auto& view = views[i][shot];
                const auto& snapshots = room.players[i].snapshots;
                const auto* first = view ? snapshots.find(view->previousSequence) : nullptr;
                const auto* last = view ? snapshots.find(view->snapshotSequence) : nullptr;
                if (state.rewind == RewindMode::enabled && view && (!first || !last)) {
                    av::log(av::LogLevel::warning,
                            "Rewind rejected: shot snapshot sequence missing from peer history");
                }
                const auto targets = state.rewind == RewindMode::enabled && first && last
                    ? room.hitboxes.sample(now, *view, {first->tick, last->tick}, current)
                    : current;
                if (room.simulation->fire(move, move.input.shots[shot], targets) != 0) {
                    ++state.hits;
                }
            }
        }
        room.simulation->finish_tick();
        for (const auto& event : room.simulation->events()) room.add_event(now, event);
        room.record_controls(now);
        while (!room.events.empty() && now - room.events.front().tick >= eventRetention)
            room.events.pop_front();
        const auto retiredThrough = room.events.empty() ? room.lastEvent : room.events.front().id - 1;
        room.hitboxes.save(now, current);
        room.record_result(id, state.history);
        for (std::size_t i = 0; i < room.players.size(); ++i) {
            auto& peer = room.players[i];
            if (peer.session == 0) {
                continue;
            }
            const auto sequence = peer.nextSnapshot++;
            Snapshot view{now, players};
            view.generation = room.generation;
            room.simulation->personalize(view, i);
            const auto through = std::max(peer.eventAck, retiredThrough);
            const auto start = static_cast<std::size_t>(through - retiredThrough);
            std::array<RoomEvent, maxEventsPerSnapshot> events;
            const auto count = std::min(events.size(), room.events.size() - start);
            for (std::size_t event = 0; event < count; ++event)
                events[event] = room.events[start + event];
            const auto baseline = peer.eventAck < retiredThrough ? 0 : peer.snapshotAck;
            std::size_t written = 0;
            const auto body = encode_snapshot(view, baseline, peer.snapshots, through,
                                              std::span(events).first(count), &written);
            peer.lastEventSent = std::max(peer.lastEventSent, through + written);
            peer.snapshots.save(sequence, view);
            const Header header{peer.session, sequence, peer.received.newest()};
            sendPeer(peer.endpoint, seal(Kind::snapshot, header, body, peer.key));
        }
    }
    while (!state.closedSessions.empty() && state.closedSessions.front().expires <= now)
        state.closedSessions.pop_front();
    std::erase_if(state.rooms, [&](const auto& entry) {
        const auto& room = entry.second;
        const bool empty = std::ranges::all_of(room.players, [](const Peer& p) { return !p.session; });
        if (room.endedAt && (empty || now - *room.endedAt >= emptyRoomTimeout)) {
            for (const auto& peer : room.players) state.sessions.erase(peer.session);
            if (state.closedSessions.size() == maxAdminRequests) state.closedSessions.pop_front();
            state.closedSessions.push_back({entry.first, now + emptyRoomTimeout,
                                            room.report, room.results});
            return true;
        }
        return !room.endedAt && !room.admission_deadline()
            && now - room.emptySince >= emptyRoomTimeout && empty;
    });
    return activeRooms;
}

std::size_t Rooms::room_count() const { return state_->rooms.size(); }
std::size_t Rooms::peer_count() const { return state_->sessions.size(); }
std::uint64_t Rooms::hit_count() const { return state_->hits; }

DuelStorage Rooms::duel_storage() const
{
    DuelStorage result;
    for (const auto& [id, room] : state_->rooms) {
        if (const auto simulation = room.simulation->duel_storage_bytes()) {
            auto& peak = room.bot ? result.solo : result.pvp;
            const auto bot = room.bot ? sizeof(DuelBot) + sizeof(Client) : 0;
            peak = std::max(peak, sizeof(Room) + simulation + bot);
        }
    }
    return result;
}

} // namespace av::net
