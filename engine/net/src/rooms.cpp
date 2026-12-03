#include "av/net/rooms.hpp"
#include "av/net/duel_bot.hpp"
#include "av/net/moves.hpp"

#include <algorithm>
#include <cmath>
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
};

struct Room {
    Tick emptySince = 0;
    std::array<Peer, roomCapacity> players{};
    std::unique_ptr<RoomSimulation> simulation;
    std::unique_ptr<DuelBot> bot;
    std::unique_ptr<Client> botClient;
    std::string map;
    std::uint32_t recordedRound = 0;
    HitboxHistory hitboxes;
};

struct AdminResult {
    Tick expires;
    Tag room;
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

void welcome(const Peer& peer, const SendPacket& send)
{
    Writer payload;
    payload.put(peer.joined);
    send(peer.endpoint, seal(Kind::welcome, {peer.session, 1, 0}, payload.data, peer.key));
}

} // namespace

struct Rooms::State {
    std::size_t limit;
    std::string secret;
    SimulationFactory simulation;
    RewindMode rewind;
    SoloBotFactory soloBot;
    DuelHistory history;
    Cookies cookies;
    std::map<Tag, Room> rooms;
    std::map<std::uint64_t, std::pair<Room*, Peer*>> sessions;
    std::map<Tag, std::uint64_t> redeemed;
    std::map<Tag, AdminResult> adminResults;
    std::uint64_t unixSeconds = 0;
    std::uint64_t nextSession = 1;
    std::uint64_t hits = 0;

    State(std::size_t limit, std::string secret, SimulationFactory simulation, RewindMode rewind,
          SoloBotFactory soloBot, DuelHistory history)
        : limit(limit), secret(std::move(secret)), simulation(std::move(simulation)), rewind(rewind),
          soloBot(std::move(soloBot)), history(std::move(history)) {}

    void remove(Room& room, Peer& peer, Tick now)
    {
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
        if (!token || !body.rest.empty() || !cookies.verify(from, proof, now, Kind::hello)
            || token->expires <= unixSeconds || token->expires - unixSeconds > maxTokenLifetime
            || !same_tag(token->signature, token_signature(secret, *token))) {
            return;
        }
        const auto found = rooms.find(token->room);
        if (found == rooms.end()) {
            return;
        }
        auto& room = found->second;
        for (const auto& peer : room.players) {
            if (peer.session != 0 && peer.endpoint == from && peer.joinNonce == token->nonce
                && peer.handshakeNonce == proof.nonce
                && same_tag(peer.key, session_key(proof, *token))) {
                welcome(peer, send);
                return;
            }
        }
        if (room.simulation->finished()) return;
        if (redeemed.size() >= maxRedemptions || redeemed.contains(token->nonce)) {
            return;
        }
        auto slot = std::ranges::find_if(room.players, [](const Peer& p) {
            return p.session == 0;
        });
        if (room.bot) {
            slot = room.players.begin() + (from == soloEndpoint ? 1 : 0);
            if (slot->session != 0 || (from == soloEndpoint && !room.botClient)) return;
        }
        if (slot == room.players.end() || std::ranges::any_of(room.players, [&](const Peer& p) {
                return p.session != 0 && p.endpoint == from;
            })) {
            return;
        }
        redeemed.emplace(token->nonce, token->expires);
        slot->endpoint = from;
        slot->session = nextSession++;
        slot->joinNonce = token->nonce;
        slot->handshakeNonce = proof.nonce;
        slot->key = session_key(proof, *token);
        slot->lastPacket = slot->joined = now;
        sessions.emplace(slot->session, std::pair(&room, &*slot));
        welcome(*slot, send);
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

RoomToken issue_token(std::string_view secret, const Tag& room, std::uint64_t expires)
{
    RoomToken token{room, random_tag(), expires, {}};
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
                                std::string_view map, std::string_view mode, std::string_view bot)
{
    auto request = message(Kind::createRoom);
    request.put(proof.nonce);
    request.put(proof.cookie);
    if (map.empty() || mode.empty()) throw std::invalid_argument("Empty map or mode");
    for (const auto label : {map, mode, bot}) {
        if (label.empty()) continue;
        if (label.size() > 32) {
            throw std::invalid_argument("Invalid map or mode length");
        }
        request.put(static_cast<std::uint8_t>(label.size()));
        request.data.append(label);
    }
    request.put(mac(secret, request.data));
    return request.data;
}

Rooms::Rooms(std::size_t limit, std::string secret, SimulationFactory simulation, RewindMode rewind,
             SoloBotFactory soloBot, DuelHistory history)
    : state_(std::make_unique<State>(limit, std::move(secret), std::move(simulation), rewind,
                                     std::move(soloBot), std::move(history)))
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
                state.remove(*room, *peer, now);
            }
            return;
        }
        auto batch = decode_moves(body);
        if (!batch || !peer->received.accept(header.sequence)) {
            return;
        }
        peer->lastPacket = now;
        const auto* ack = peer->snapshots.find(header.ack);
        if (header.ack > peer->snapshotAck && ack) {
            peer->snapshotAck = header.ack;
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
    Tag roomId;
    Tag signature;
    if ((kind != Kind::createRoom && kind != Kind::lookupRoom)
        || !body.get(proof.nonce) || !body.get(proof.cookie)
        || (kind == Kind::createRoom && (!read_label(body, map) || !read_label(body, mode)))
        || (kind == Kind::createRoom && body.rest.size() > signature.size()
            && (!read_label(body, botRank) ||
                (mode != "duels" && !mode.starts_with("duels-")) || !duel_bot_rank(botRank)))
        || (kind == Kind::lookupRoom && !body.get(roomId))
        || !body.get(signature) || !body.rest.empty()
        || !state.cookies.verify(from, proof, now, Kind::adminHello)
        || !same_tag(signature, mac(state.secret, packet.substr(0, packet.size() - 16)))) {
        return;
    }
    if (kind == Kind::lookupRoom) {
        auto reply = message(Kind::roomStatus);
        reply.put(proof.nonce);
        reply.put(state.rooms.contains(roomId) ? roomId : Tag{});
        reply.put(mac(state.secret, reply.data));
        send(from, reply.data);
        return;
    }
    std::erase_if(state.adminResults, [&](const auto& entry) {
        return entry.second.expires <= now;
    });
    roomId = {};
    auto prior = state.adminResults.find(proof.nonce);
    if (prior != state.adminResults.end()) {
        roomId = prior->second.room;
    } else if (state.adminResults.size() < maxAdminRequests) {
        std::unique_ptr<RoomSimulation> simulation;
        std::unique_ptr<DuelBot> bot;
        try {
            if (state.rooms.size() < state.limit && (botRank.empty() || state.soloBot)) {
                simulation = state.simulation(map, mode);
                if (simulation && !botRank.empty()) bot = state.soloBot(botRank);
            }
        } catch (const MapLoading&) {
            return;
        }
        if (simulation && (botRank.empty() || bot)) {
            do {
                roomId = random_tag();
            } while (roomId == Tag{} || state.rooms.contains(roomId));
            auto [room, inserted] = state.rooms.try_emplace(roomId);
            room->second.emptySince = now;
            room->second.simulation = std::move(simulation);
            room->second.map = map;
            room->second.bot = std::move(bot);
        }
        state.adminResults.emplace(proof.nonce, AdminResult{now + adminRetention, roomId});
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
        const SendPacket sendPeer = [&](UdpEndpoint to, std::string_view packet) {
            if (to == soloEndpoint && room.botClient) room.botClient->receive(packet, now);
            else send(to, packet);
        };
        if (room.bot) {
            if (room.players[0].session == 0) {
                if (room.players[1].session != 0) state.remove(room, room.players[1], now);
                room.botClient.reset();
            } else {
                if (!room.botClient) {
                    auto token = issue_token(state.secret, id, state.unixSeconds + maxTokenLifetime);
                    room.botClient = std::make_unique<Client>(token,
                        [](PlayerState p, const sim::PlayerInput&) { return p; });
                }
                auto& client = *room.botClient;
                const auto packet = client.step(now, room.bot->input(client, now));
                if (!packet.empty()) receive(soloEndpoint, packet, now, state.unixSeconds, sendPeer);
            }
        }
        std::array<PlayerMove, roomCapacity> moves{};
        std::array<ShotViews, roomCapacity> views{};
        bool active = false;
        for (std::size_t i = 0; i < room.players.size(); ++i) {
            auto& peer = room.players[i];
            if (peer.session != 0 && now - peer.lastPacket >= peerTimeout) {
                state.remove(room, peer, now);
            }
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
        const Snapshot snapshot{now, room.simulation->step(now, moves)};
        const auto round = room.simulation->round();
        if (round != previousRound) {
            room.hitboxes = {};
            for (std::size_t i = 0; i < moves.size(); ++i) {
                const auto yaw = snapshot.players[i].movement.view.yaw;
                room.players[i].moves.reset(static_cast<std::uint16_t>(
                    std::lround(yaw * 65536 / (2 * std::numbers::pi))));
            }
        }
        const auto current = room.simulation->hitboxes(snapshot.players);
        for (std::size_t i = 0; i < moves.size(); ++i) {
            const auto& move = moves[i];
            for (std::size_t shot = 0; shot < move.input.shotCount; ++shot) {
                const auto& view = views[i][shot];
                const auto& snapshots = room.players[i].snapshots;
                const auto* first = view ? snapshots.find(view->previousSequence) : nullptr;
                const auto* last = view ? snapshots.find(view->snapshotSequence) : nullptr;
                const auto targets = state.rewind == RewindMode::enabled && first && last
                    ? room.hitboxes.sample(now, *view, {first->tick, last->tick}, current)
                    : current;
                if (room.simulation->fire(move, move.input.shots[shot], targets) != 0) {
                    ++state.hits;
                }
            }
        }
        room.simulation->finish_tick();
        room.hitboxes.save(now, current);
        for (std::size_t i = 0; i < room.players.size(); ++i) {
            auto& peer = room.players[i];
            if (peer.session == 0) {
                continue;
            }
            const auto sequence = peer.nextSnapshot++;
            auto view = snapshot;
            room.simulation->personalize(view, i);
            if (state.history && view.duel && view.duel->result.round > room.recordedRound) {
                room.recordedRound = view.duel->result.round;
                state.history(id, room.map, room.simulation->setup_id(), *view.duel);
            }
            const auto body = encode_snapshot(view, peer.snapshotAck, peer.snapshots);
            peer.snapshots.save(sequence, view);
            const Header header{peer.session, sequence, peer.received.newest()};
            sendPeer(peer.endpoint, seal(Kind::snapshot, header, body, peer.key));
        }
    }
    std::erase_if(state.rooms, [&](const auto& entry) {
        const auto& room = entry.second;
        return now - room.emptySince >= emptyRoomTimeout
            && std::ranges::all_of(room.players, [](const Peer& p) { return p.session == 0; });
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
