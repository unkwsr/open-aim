#include "online_session.hpp"
#include "combat_report.hpp"
#include "crouch_toggle.hpp"
#include "scroll_input.hpp"
#include "drill_session.hpp"
#include "map_session.hpp"

#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/net/map_assets.hpp"
#include "av/net/duel_bot.hpp"
#include "av/net/duels.hpp"
#include "av/net/lobby_protocol.hpp"

#include <glm/geometric.hpp>
#include <winhttp.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <numbers>

namespace aimval {

struct LocalDuel {
    av::sim::MovementRules rules = av::net::network_movement_rules();
    std::unique_ptr<av::net::Rooms> rooms;
};

namespace {

constexpr auto radians = std::numbers::pi / 180;
constexpr auto angle_units = 65536.0 / 360;
constexpr std::string_view code_chars =
    "23456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghjklmnpqrstuvwxyz";
constexpr av::net::UdpEndpoint local_endpoint{0, 1};
constexpr std::uint64_t local_time = 1;

std::string_view flag_name(av::net::DuelFlagReason reason)
{
    using enum av::net::DuelFlagReason;
    switch (reason) {
    case stuckSpawn: return "Stuck spawn";
    case seenAtSpawn: return "Seen at spawn";
    case unfairAngle: return "Unfair angle";
    case other: return "Other";
    }
    return "Other";
}

av::net::DuelControl flag_control(av::net::DuelFlagReason reason)
{
    using enum av::net::DuelFlagReason;
    switch (reason) {
    case stuckSpawn: return av::net::DuelControl::flagStuck;
    case seenAtSpawn: return av::net::DuelControl::flagSeen;
    case unfairAngle: return av::net::DuelControl::flagAngle;
    case other: return av::net::DuelControl::flagOther;
    }
    return av::net::DuelControl::flagOther;
}

struct HttpClose {
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using Http = std::unique_ptr<void, HttpClose>;

std::wstring lobby_key(const std::filesystem::path& root)
{
    std::string key;
    if (const auto* key_file = _wgetenv(L"AIMVAL_LOBBY_KEY_FILE")) {
        std::ifstream source{std::filesystem::path(key_file)};
        if (!std::getline(source, key)) throw std::runtime_error("Could not read AimVal access key");
    } else {
        auto launch_settings = root.parent_path().parent_path() / "launcher.json";
        if (root.parent_path().filename() != "versions") {
            const auto* local = _wgetenv(L"LOCALAPPDATA");
            if (!local) return {};
            launch_settings = std::filesystem::path(local) / "Programs/AimVal/launcher.json";
        }
        if (!std::filesystem::is_regular_file(launch_settings)) return {};
        key = av::read_json(launch_settings).at("key").get<std::string>();
    }
    if (key.empty() || key.size() > 32 || key.find_first_not_of(
        "0123456789abcdefABCDEF") != key.npos) {
        throw std::runtime_error("Invalid AimVal access key");
    }
    return {key.begin(), key.end()};
}

class Lobby {
public:
    Lobby(const std::filesystem::path& root, std::wstring_view lobby_override)
    {
        const auto url = lobby_url(lobby_override, _wgetenv(L"AIMVAL_LOBBY_URL"));
        URL_COMPONENTS parts{sizeof(parts)};
        parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
        if (!WinHttpCrackUrl(url.c_str(), 0, ICU_REJECT_USERPWD, &parts) ||
            !parts.dwHostNameLength || parts.dwExtraInfoLength) {
            throw std::runtime_error("Invalid lobby URL");
        }
        const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        secure_ = parts.nScheme == INTERNET_SCHEME_HTTPS;
        if (!secure_ && (parts.nScheme != INTERNET_SCHEME_HTTP || host != L"127.0.0.1")) {
            throw std::runtime_error("Lobby requires HTTPS");
        }
        if (parts.dwUrlPathLength) path_.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
        if (path_.ends_with(L'/')) path_.pop_back();
        session_.reset(WinHttpOpen(L"AimVal", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session_ || !WinHttpSetTimeouts(session_.get(), 5000, 5000, 5000, 30000)) {
            throw std::runtime_error("Could not initialize the lobby connection");
        }
        connection_.reset(WinHttpConnect(session_.get(), host.c_str(), parts.nPort, 0));
        if (!connection_) throw std::runtime_error("Could not connect to the lobby");
        headers_ = L"Content-Type: application/json\r\n";
        if (host == L"bambooz.dev" && secure_) {
            const auto key = lobby_key(root);
            if (!key.empty()) headers_ += L"X-AimVal-Key: " + key + L"\r\n";
        }
    }

    nlohmann::json post(std::wstring_view route, const nlohmann::json& payload)
    {
        return exchange(route, &payload);
    }

    void check_protocols()
    {
        av::net::require_lobby_protocols(exchange(L"/health", nullptr));
    }

private:
    nlohmann::json exchange(std::wstring_view route, const nlohmann::json* payload)
    {
        const auto path = path_ + std::wstring(route);
        Http request(WinHttpOpenRequest(connection_.get(), payload ? L"POST" : L"GET", path.c_str(),
            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
            secure_ ? WINHTTP_FLAG_SECURE : 0));
        DWORD disable = WINHTTP_DISABLE_REDIRECTS;
        auto body = payload ? payload->dump() : std::string{};
        const auto size = static_cast<DWORD>(body.size());
        // A cold local Debug server can take longer than 30 seconds to load collision.
        // The lobby waits up to 240 seconds for room creation, including the map load.
        const auto operation = payload ? payload->value("op", std::string{}) : std::string{};
        const bool local_create = !secure_ && (route == L"/rooms" || operation == "update");
        const bool session_action = operation == "reconnect" || operation == "finish" ||
                                    operation == "results";
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE,
                                          &disable, sizeof(disable)) ||
            (local_create && !WinHttpSetTimeouts(request.get(), 5000, 5000, 5000, 245000)) ||
            (session_action && !WinHttpSetTimeouts(request.get(), 2000, 2000, 2000, 5000)) ||
            !WinHttpSendRequest(request.get(), headers_.c_str(), DWORD(-1),
                                payload ? body.data() : nullptr, size, size, 0)
            || !WinHttpReceiveResponse(request.get(), nullptr)) {
            throw std::runtime_error(std::format("Lobby connection failed (WinHTTP {})", GetLastError()));
        }
        DWORD status = 0, length = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &length,
                                 WINHTTP_NO_HEADER_INDEX)) {
            throw std::runtime_error("Invalid lobby response");
        }
        std::array<char, 8193> response;
        DWORD used = 0;
        while (used < response.size()) {
            DWORD count = 0;
            if (!WinHttpReadData(request.get(), response.data() + used,
                                 static_cast<DWORD>(response.size() - used), &count)) {
                throw std::runtime_error("Could not read lobby response");
            }
            if (!count) break;
            used += count;
        }
        if (used == response.size()) throw std::runtime_error("Lobby response is too large");
        auto json = nlohmann::json::parse(response.data(), response.data() + used, nullptr, false);
        if (status >= 300) {
            if (status == 401 || status == 403) throw std::runtime_error("Lobby access denied");
            if (!payload && status == 404) return nullptr;
            if (json.is_object() && json.contains("error") && json["error"].is_string()) {
                if (status == 404 && route == L"/party" && payload && payload->at("op") == "join" &&
                    json["error"] == "Route not found") {
                    return {{"legacy", true}, {"code", payload->at("code")}};
                }
                throw std::runtime_error(json["error"].get<std::string>());
            }
            throw std::runtime_error(std::format("Lobby request failed ({})", status));
        }
        if (payload && !json.is_object()) throw std::runtime_error("Invalid lobby response");
        return json;
    }

    Http session_, connection_;
    std::wstring path_, headers_;
    bool secure_{};
};

av::net::RoomToken parse_token(std::string_view hex)
{
    std::array<char, 56> bytes;
    if (hex.size() != bytes.size() * 2) throw std::runtime_error("Invalid room token size");
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        unsigned byte{};
        const auto* start = hex.data() + i * 2;
        const auto parsed = std::from_chars(start, start + 2, byte, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != start + 2) {
            throw std::runtime_error("Invalid room token encoding");
        }
        bytes[i] = static_cast<char>(byte);
    }
    av::net::Reader reader({bytes.data(), bytes.size()});
    const auto token = av::net::read_token(reader);
    if (!token) throw std::runtime_error("Invalid room token");
    return *token;
}

}

RoomConnection connect_local_duel(const std::filesystem::path& root, RoomRequest request,
    std::shared_ptr<av::net::MovementMap> terrain, std::optional<std::uint32_t> seed,
    av::net::LoadDuelMap load_map)
{
    using namespace av::net;
    if (!map_assets(request.map)) throw std::runtime_error("Unsupported Duel map");
    const auto data = root / "data";
    if (!terrain) terrain = load_online_terrain(root, request.map);
    auto stages = parse_duel_setups(request.preview, request.map);
    auto setups = std::make_shared<std::vector<DuelSetup>>(std::move(stages));
    auto duel_rules = std::make_shared<DuelRules>(data / "rulesets");
    auto local = std::make_shared<LocalDuel>();
    find_duel_peeks(*setups, *terrain, local->rules);
    const auto* movement = &local->rules;
    const auto profile = BotProfile::load(data / "duels/bot-ranks.json", request.bot);
    const auto secret = random_secret();
    const auto weapon = request.weapon.empty() ? std::string("vandal") : request.weapon;
    const auto factory = [terrain, movement, duel_rules, setups, weapon, seed,
                          map_name = request.map, load_map = std::move(load_map)](
                             std::string_view, std::string_view) {
        if (load_map) {
            auto lists = std::make_shared<DuelSceneLists>();
            lists->publish(std::make_shared<DuelSceneList>(DuelSceneList{1, *setups}));
            return make_duel_simulation(DuelMap{terrain, std::move(lists)}, *movement, duel_rules,
                                        seed ? *seed : std::random_device{}(), weapon,
                                        map_name, load_map);
        }
        return make_duel_simulation(terrain, *movement, duel_rules, setups,
                                    seed ? *seed : std::random_device{}(), weapon);
    };
    const auto bot = [profile, seed](std::string_view) {
        return std::make_unique<DuelBot>(profile, seed ? *seed : std::random_device{}());
    };
    local->rooms = std::make_unique<Rooms>(1, secret, factory, RewindMode::enabled, bot);
    std::string reply;
    const SendPacket receive = [&](UdpEndpoint, std::string_view bytes) { reply = bytes; };
    const auto nonce = random_tag();
    local->rooms->admin(local_endpoint, hello(Kind::adminHello, nonce), 0, receive);
    Reader reader(reply);
    if (read_kind(reader) != Kind::adminChallenge) {
        throw std::runtime_error("Duel preview handshake failed");
    }
    const auto proof = read_challenge(reader);
    if (!proof) throw std::runtime_error("Duel preview handshake failed");
    local->rooms->admin(local_endpoint, create_room_request(
        *proof, secret, request.map, "duels", request.bot), 0, receive);
    reader = Reader(reply);
    Tag reply_nonce{}, id{};
    if (read_kind(reader) != Kind::roomCreated || !reader.get(reply_nonce) ||
        reply_nonce != nonce || !reader.get(id) || id == Tag{}) {
        throw std::runtime_error("Could not start Duel preview");
    }
    return {{}, std::move(request.map), "duels", weapon, issue_token(secret, id, local_time + 30),
            {}, std::move(terrain), std::move(local)};
}

std::shared_ptr<av::net::MovementMap> load_online_terrain(const std::filesystem::path& root,
                                                        std::string_view map)
{
    const auto path = map_collision_path(root, map);
    return std::make_shared<av::net::MovementMap>(av::net::MovementMap{
        av::sim::CollisionWorld::load_map(path), {}, av::sim::ProjectileWorld::load_map(path)});
}

nlohmann::json duel_lobby_request(const std::filesystem::path& root, const nlohmann::json& command,
                                 std::wstring_view lobby_override)
{
    Lobby lobby(root, lobby_override);
    const auto& operation = command.at("op");
    if (operation == "host" || operation == "join") lobby.check_protocols();
    return lobby.post(L"/party", command);
}

bool valid_room_loadout(std::string_view weapon)
{
    return weapon == "random-early" || weapon == "random-mid" || weapon == "random-end" ||
        (!weapon.empty() && weapon.size() <= 24 &&
         weapon.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == weapon.npos);
}

RoomConnection connect_room(const std::filesystem::path& root, RoomRequest request,
                            std::wstring_view lobby_override)
{
    if (!request.preview.is_null()) return connect_local_duel(root, std::move(request));
    std::shared_ptr<av::net::MovementMap> terrain;
    Lobby lobby(root, lobby_override);
    lobby.check_protocols();
    if (request.code.empty()) {
        if (!av::net::map_assets(request.map)) throw std::runtime_error("Unsupported room map");
        terrain = load_online_terrain(root, request.map);
        nlohmann::json payload{{"map", request.map}, {"mode", request.mode}};
        if (!request.bot.empty()) payload["bot"] = request.bot;
        if (!request.weapon.empty()) payload["weapon"] = request.weapon;
        request.code = lobby.post(L"/rooms", payload).at("code").get<std::string>();
    }
    if (request.code.size() != 6 || request.code.find_first_not_of(code_chars) != request.code.npos) {
        throw std::runtime_error("Invalid room code");
    }
    const auto join = lobby.post(L"/join",
                                 {{"code", request.code}, {"describe", true}, {"ticket", request.ticket}});
    const auto map = join.value("map", request.map);
    const auto mode = join.value("mode", request.mode);
    const auto weapon = join.value("weapon", std::string("vandal"));
    if (!av::net::map_assets(map) || mode.empty()) {
        throw std::runtime_error("Lobby did not provide a supported map and mode");
    }
    if (!valid_room_loadout(weapon)) {
        throw std::runtime_error("Invalid room loadout");
    }
    if (!request.map.empty() && map != request.map) {
        throw std::runtime_error("Room map changed while loading");
    }
    if (!terrain) terrain = load_online_terrain(root, map);
    RoomConnection result{std::move(request.code), map, mode, weapon, {}, {}, std::move(terrain),
                          {}, std::move(request.ticket),
                          join.contains("bot") || !request.bot.empty()};
    result.lobby = std::wstring(lobby_override);
    return result;
}

namespace {

RoomConnection exchanged_room_token(const std::filesystem::path& root, RoomConnection connection,
                                    std::wstring_view lobby_override)
{
    Lobby lobby(root, lobby_override);
    lobby.check_protocols();
    const auto join = lobby.post(L"/join", {{"code", connection.code}, {"ticket", connection.ticket}});
    if (join.value("mode", connection.mode) != connection.mode ||
        join.value("weapon", connection.weapon) != connection.weapon ||
        join.value("map", connection.map) != connection.map) {
        throw std::runtime_error("Room changed while loading");
    }
    const auto address = join.at("address").get<std::string>();
    const auto port = join.at("port").get<int>();
    if (address.empty() || address.size() > 253 || address.find('\0') != address.npos ||
        port < 1 || port > 65535) {
        throw std::runtime_error("Invalid lobby game endpoint");
    }
    connection.token = parse_token(join.at("token").get<std::string>());
    connection.server = av::net::UdpSocket::resolve(address.c_str(), static_cast<std::uint16_t>(port));
    connection.lobby = std::wstring(lobby_override);
    return connection;
}

} // namespace

RoomConnection renew_room_token(const std::filesystem::path& root, RoomConnection connection,
                                std::wstring_view lobby_override)
{
    return exchanged_room_token(root, std::move(connection), lobby_override);
}

OnlineSession::OnlineSession(RoomConnection connection, const std::filesystem::path& root)
    : connection_(std::move(connection)), root_(root),
      rules_(av::net::network_movement_rules()),
      weapons_(av::sim::WeaponRules::load(root / "data/rulesets/upstream-weapons.json",
                                          root / "data/rulesets/upstream.json")),
      loadout_rules_(DrillLoadoutRules::load(root / "data/rulesets/player-loadout.json")),
      loadout_(weapons_, loadout_rules_),
      client_(connection_.token, [this](auto state, const auto& input) {
          return predict(state, input);
      })
{
    loadout_.reset(connection_.weapon == "any" || connection_.weapon.starts_with("random-")
                       ? "vandal" : connection_.weapon);
    remote_primary_weapon_ = std::string(loadout_.start_weapon());
    for (const unsigned char byte : connection_.token.room) session_ += std::format("{:02x}", byte);
    gun_ = previous_gun_ = loadout_.gun();
    client_.set_weapon_reconcile([this](const auto& snapshot, const auto& player) {
        reconcile_weapon(snapshot, player);
    });
    if (const auto file = root / "data/render/hit-fx.json"; std::filesystem::is_regular_file(file)) {
        shot_effects_.configure(av::read_json(file).at("headshot"));
    }
    if (const auto file = root / "data/rulesets/duels.json"; std::filesystem::is_regular_file(file)) {
        const auto doc = av::read_json(file);
        if (const auto it = doc.find("loadouts"); it != doc.end() && it->is_array()) {
            for (const auto& entry : *it) {
                const double armor = entry.value("armor", 0.0);
                if (const auto wit = entry.find("weapons"); wit != entry.end() && wit->is_array()) {
                    for (const auto& w : *wit) {
                        if (w.is_string()) loadout_armor_[w.get<std::string>()] = armor;
                    }
                }
            }
        }
    }
    if (!connection_.local) socket_.emplace().bind(0);
}

void OnlineSession::set_replicated_ability(std::size_t seat, ReplicatedAbilityState ability)
{
    if (seat < replicated_abilities_.size()) {
        replicated_abilities_[seat] = std::move(ability);
    }
}

void OnlineSession::finish_match(bool leave_party)
{
    if (duel_sync_ != DuelSync::playing && duel_sync_ != DuelSync::admitting &&
        duel_sync_ != DuelSync::reconnecting) return;
    if (!handles_disconnect()) {
        end_session();
        return;
    }
    requested_leave_ = true;
    finish_for_leave_ = leave_party;
    duel_sync_ = DuelSync::finishing;
    reconnect_deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    next_duel_request_ = {};
}

void OnlineSession::record_result(const av::net::DuelResult& result, std::size_t seat)
{
    using namespace av::net;
    if (!result.round || seat >= roomCapacity || result.winner > roomCapacity ||
        result.reason > DuelEnd::abandoned || scene_results_.contains(result.round)) return;
    av::sim::DuelSceneRecord row;
    row.session = session_;
    row.mapGeneration = result.mapGeneration;
    row.scene = result.round;
    row.sceneId = result.scene;
    row.map = result.map.empty() ? connection_.map : result.map;
    row.opponent = !opponent_name_.empty() ? opponent_name_ : connection_.bot ? "Bot" : "Opponent";
    row.bot = connection_.bot;
    row.won = result.winner == seat + 1;
    row.skipped = result.reason == DuelEnd::skipped;
    using av::sim::DuelOutcome;
    switch (result.reason) {
    case DuelEnd::timeout: row.outcome = DuelOutcome::timeout; break;
    case DuelEnd::elimination:
        row.outcome = result.winner ? DuelOutcome::elimination : DuelOutcome::trade;
        break;
    case DuelEnd::skipped: row.outcome = DuelOutcome::skipped; break;
    case DuelEnd::abandoned: row.outcome = DuelOutcome::abandoned; break;
    }
    constexpr double tick_ms = av::sim::tick_seconds * 1000;
    if (result.reaction[seat] != missingReaction) row.reactionMs = result.reaction[seat] * tick_ms;
    if (row.won && result.reason == DuelEnd::elimination)
        row.timeToKillMs = result.duration * tick_ms;
    row.damageDealt = result.damage[seat];
    row.damageTaken = result.damage[1 - seat];
    const auto& shots = result.shots[seat];
    std::ranges::copy(shots.zoneHits, row.hits.begin());
    if (shots.fired) {
        row.firstShotHit = shots.hit;
        row.counterStrafe = shots.counterStrafe;
    }
    scene_results_.emplace(result.round, std::move(row));
    pending_history_.insert(result.round);
    while (scene_results_.contains(result_cursor_ + 1)) ++result_cursor_;
}

void OnlineSession::poll_history(const std::filesystem::path& profile)
{
    using namespace std::chrono_literals;
    const auto now = std::chrono::steady_clock::now();
    if (history_write_.valid() && history_write_.wait_for(0s) == std::future_status::ready) {
        try {
            for (const auto round : history_write_.get()) pending_history_.erase(round);
        } catch (const std::exception& error) {
            next_history_write_ = now + 2s;
            av::log(av::LogLevel::warning, std::string("Could not record Duel scene: ") + error.what());
        }
    }
    if (profile.empty() || preview() || history_write_.valid() || pending_history_.empty() ||
        now < next_history_write_) return;
    std::vector<av::sim::DuelSceneInput> rows;
    for (const auto round : pending_history_) {
        rows.push_back(scene_results_.at(round));
        if (rows.size() == 32) break;
    }
    history_write_ = std::async(std::launch::async, [profile, rows = std::move(rows)] {
        av::sim::DrillHistory db(profile);
        std::vector<std::uint32_t> written;
        for (const auto& row : rows) {
            db.append_duel(row);
            written.push_back(row.scene);
        }
        return written;
    });
}

void OnlineSession::sync_duel(const std::optional<av::net::DuelState>& duel)
{
    using namespace av::net;
    using namespace std::chrono_literals;
    const auto now = std::chrono::steady_clock::now();
    const auto status = client_.status();
    if (duel && duel->result.round && !preview()) record_result(duel->result, duel->slot);

    if (duel && duel->phase == DuelPhase::complete) {
        if (!handles_disconnect()) duel_sync_ = DuelSync::completed;
        else if (duel_sync_ == DuelSync::playing || duel_sync_ == DuelSync::admitting) {
            duel_sync_ = DuelSync::finishing;
            reconnect_deadline_ = now + 60s;
        }
    }
    if (duel_sync_ == DuelSync::admitting && status == Client::Status::connected) {
        duel_sync_ = DuelSync::playing;
        reconnect_deadline_ = {};
        duel_retries_ = 0;
    }
    if (handles_disconnect() && status == Client::Status::timedOut &&
        (duel_sync_ == DuelSync::playing || duel_sync_ == DuelSync::admitting)) {
        duel_sync_ = DuelSync::reconnecting;
        if (reconnect_deadline_ == std::chrono::steady_clock::time_point{})
            reconnect_deadline_ = now + 60s;
    }

    if (duel_request_.valid() && duel_request_.wait_for(0s) == std::future_status::ready) {
        try {
            const auto response = duel_request_.get();
            if (response.at("state") == "expired") {
                duel_sync_ = DuelSync::expired;
            } else if (response.contains("token") && duel_sync_ == DuelSync::reconnecting) {
                const auto token = parse_token(response.at("token").get<std::string>());
                if (token.room != connection_.token.room)
                    throw std::runtime_error("Lobby returned another Duel session");
                if (response.at("reservationTicks").is_number_unsigned()) {
                    const auto ticks = response.at("reservationTicks").get<Tick>();
                    const auto remaining = std::chrono::milliseconds(ticks * 1000 / tickRate);
                    reconnect_deadline_ = std::min(reconnect_deadline_, now + remaining + 1s);
                }
                if (now < reconnect_deadline_) {
                    socket_.emplace().bind(0);
                    connection_.token = token;
                    staged_map_.reset();
                    client_.reconnect(token);
                    duel_sync_ = DuelSync::admitting;
                }
            } else if (response.contains("rows")) {
                const auto seat = response.at("seat").get<std::size_t>();
                server_scene_count_ = response.at("count").get<std::uint32_t>();
                for (const auto& row : response.at("rows")) record_result(row.get<DuelResult>(), seat);
                if (response.at("state") == "completed") {
                    requested_leave_ = false;
                    if (result_cursor_ >= server_scene_count_) duel_sync_ = DuelSync::completed;
                    else if (duel_sync_ != DuelSync::finishing) {
                        duel_sync_ = DuelSync::finishing;
                        reconnect_deadline_ = now + 60s;
                    }
                }
            }
            duel_retries_ = 0;
            next_duel_request_ = now + 500ms;
        } catch (const std::exception& error) {
            const auto delay = 1u << std::min(duel_retries_++, 2u);
            next_duel_request_ = now + std::chrono::seconds(delay);
            av::log(av::LogLevel::warning, std::string("Duel lobby request failed: ") + error.what());
        }
    }
    if (duel_sync_ == DuelSync::reconnecting || duel_sync_ == DuelSync::admitting ||
        duel_sync_ == DuelSync::finishing) {
        if (now >= reconnect_deadline_) duel_sync_ = DuelSync::expired;
    }

    if (duel_sync_ == DuelSync::completed || duel_sync_ == DuelSync::expired) {
        if (!summary_attempted_ && !preview()) {
            summary_attempted_ = true;
            std::vector<av::sim::DuelSceneRecord> rows;
            for (const auto& [round, row] : scene_results_) rows.push_back(row);
            summary_ = av::sim::summarize_duel_session(session_, std::move(rows));
            if (summary_->map.empty()) summary_->map = connection_.map;
            if (summary_->opponent.empty()) summary_->opponent = opponent_name_;
        }
        return;
    }
    if (!handles_disconnect() || duel_request_.valid() || now < next_duel_request_) return;
    const bool gap = duel && duel->result.round > result_cursor_;
    const char* operation = nullptr;
    if (duel_sync_ == DuelSync::reconnecting) operation = "reconnect";
    if (duel_sync_ == DuelSync::finishing) operation = requested_leave_ ? "finish" : "results";
    if (duel_sync_ == DuelSync::playing && gap) operation = "results";
    if (operation) {
        nlohmann::json command{{"op", operation}, {"code", connection_.code},
            {"ticket", connection_.ticket}, {"session", session_}, {"from", result_cursor_}};
        if (finish_for_leave_) command["leave"] = true;
        duel_request_ = std::async(std::launch::async, duel_lobby_request, root_,
                                   std::move(command), connection_.lobby);
    }
}

std::string_view OnlineSession::slot_weapon(int slot) const
{
    const auto* definition = loadout_.weapon(slot);
    return definition ? std::string_view(definition->id) : std::string_view{};
}

std::string_view OnlineSession::remote_slot_weapon(int slot) const
{
    return slot == 0 ? std::string_view(remote_primary_weapon_) : slot_weapon(slot);
}

std::string OnlineSession::skin_key(int slot) const
{
    return slot == 2 ? loadout_rules_.meleeSkin : std::string(slot_weapon(slot));
}

std::string OnlineSession::viewmodel_weapon(int slot) const
{
    return slot == 2 ? loadout_rules_.meleeViewmodel : std::string(slot_weapon(slot));
}

void OnlineSession::reconcile_weapon(const av::net::Snapshot& snapshot,
                                      const av::net::PlayerState& state)
{
    const auto& entry = weapon_history_[snapshot.tick % weapon_history_.size()];
    if (weapon_generation_ != snapshot.generation) {
        weapon_generation_ = snapshot.generation;
        weapon_history_ = {};
        if (snapshot.duel && !snapshot.duel->weapon.empty()) loadout_.reset(snapshot.duel->weapon);
    } else if (snapshot.duel && !snapshot.duel->weapon.empty() &&
               snapshot.duel->weapon != loadout_.start_weapon()) {
        weapon_history_ = {};
        loadout_.reset(snapshot.duel->weapon);
    } else if (entry && entry->tick == snapshot.tick) {
        loadout_ = entry->loadout;
    }
    if (snapshot.duel && !snapshot.duel->otherWeapon.empty()) {
        remote_primary_weapon_ = snapshot.duel->otherWeapon;
    } else {
        remote_primary_weapon_ = std::string(loadout_.start_weapon());
    }
    loadout_.restore(state.weapon);
    const auto& previous = client_.predicted().weapon;
    // Health can only rise on respawn in PvP.
    const bool respawn = !snapshot.duel && previous.slot && state.weapon.health > previous.health;
    const bool dead = state.weapon.slot && state.weapon.health == 0;
    const bool confirmed_slot = desired_slot_ && desired_slot_->first_sent &&
        snapshot.tick >= *desired_slot_->first_sent && state.weapon.slot == desired_slot_->slot + 1;
    if (dead || respawn || confirmed_slot) desired_slot_.reset();
}

av::net::PlayerState OnlineSession::predict(av::net::PlayerState state,
                                            const av::sim::PlayerInput& input)
{
    using namespace av::net;
    const auto& snapshot = client_.latest();
    if (state.weapon.slot && state.weapon.health == 0) {
        predicted_shot_.reset();
        return state;
    }
    if (const auto& duel = snapshot.duel) {
        const bool active_post_kill = duel->phase == DuelPhase::death
            || (duel->phase == DuelPhase::result && duel->result.reason == DuelEnd::elimination);
        if (duel->phase != DuelPhase::freeze && duel->phase != DuelPhase::fight && !active_post_kill) {
            predicted_shot_.reset();
            return state;
        }
    }
    const bool frozen = snapshot.duel && snapshot.duel->phase == DuelPhase::freeze;
    loadout_.select(requested_slot(input.buttons));
    loadout_.aim(input.buttons);
    const auto& definition = loadout_.weapon();
    if (frozen) {
        constexpr double turn = 2 * std::numbers::pi / 65536;
        state.movement.view = {input.yaw * turn,
            std::clamp(input.pitch * turn, -std::numbers::pi / 2, std::numbers::pi / 2)};
    } else {
        state = predict_movement(state, input, rules_, connection_.terrain->collision,
            definition.id, av::sim::weapon_movement_ratio(loadout_.gun(), definition));
    }
    predicted_shot_id_ = combat_shot_id(input.tick);
    av::sim::ShotRandom spread(predicted_shot_id_);
    const auto pose = rules_.interpolate(state.movement, state.movement, 1);
    predicted_shot_ = loadout_.advance(input, state.movement, pose.eye, spread, frozen);
    const auto health = state.weapon.health;
    const auto armor = state.weapon.armor;
    state.weapon = loadout_.snapshot();
    state.weapon.health = health;
    state.weapon.armor = armor;
    weapon_history_[input.tick % weapon_history_.size()].emplace(WeaponPrediction{input.tick, loadout_});
    return state;
}

OnlineSession::~OnlineSession()
{
    try {
        if (const auto packet = client_.leave(); socket_ && !packet.empty()) {
            (void)socket_->send(connection_.server, packet);
        }
    } catch (...) {
        // The server expires the session if a final datagram cannot be sent.
    }
}

bool OnlineSession::step(const av::InputSample& sample, const PlayerSettings& player,
                         const Settings& settings, double elapsed,
                         const std::optional<av::net::ShotView>& displayed, bool active,
                         DrillAudio* audio)
{
    using av::sim::MoveButton;
    using namespace av::net;
    shot_effects_.set_headshot_effect(player.headshot_effect);
    shot_effects_.set_tracer_settings(player.tracers);
    kayo_arms_ = settings.kayo_arms_override.value_or(player.kayo_arms);
    capture_fire_seconds_ = settings.duel_capture_pose.fire_seconds;
    capture_reload_seconds_ = settings.duel_capture_pose.reload_seconds;
    kills_.clear();
    aim_spring_.step(static_cast<float>(elapsed));
    land_shake_.advance(static_cast<float>(elapsed));
    slot_keys_ = {
        hud_keybind_label(player.binds, "equipPrimary", "1"),
        hud_keybind_label(player.binds, "equipSecondary", "2"),
        hud_keybind_label(player.binds, "equipMelee", "3"),
    };
    const auto bound = [&](const char* action, unsigned key) {
        return key && std::ranges::any_of(player.binds.at(action), [key](const auto& slot) {
            return slot == key;
        });
    };
    const auto pressed = [&](const char* action) {
        return std::ranges::any_of(player.binds.at(action), [&](const auto& slot) {
            const auto key = slot.template get<unsigned>();
            return key && key < held_.size() && held_[key];
        });
    };
    if (!active) {
        held_.reset();
        if (!player.ads_toggle) desired_zoom_ = 0;
        jump_ = click_ = reload_ = alternate_ = false;
        inspect_start_.reset();
        crouch_last_pressed_ = crouch_toggled_ = false;
        melee_inspect_start_ = -1;
        melee_inspect_queued_ = false;
    }
    const auto& current_duel = client_.latest().duel;
    bool inspect_down = false;
    const bool zoom2_bound = scope_zoom_key_bound(player);
    for (const auto& edge : sample.edges) {
        if (!active || edge.key >= held_.size()) continue;
        const bool fresh_down = edge.down && !held_[edge.key];
        held_.set(edge.key, edge.down);
        if (edge.down) {
            jump_ |= bound("jump", edge.key);
            click_ |= bound("fire", edge.key);
            reload_ |= bound("reload", edge.key);
            inspect_down |= fresh_down && bound("inspect", edge.key);
            if (fresh_down && bound("ads", edge.key)) {
                alternate_ = true;
                if (player.ads_toggle && !loadout_.weapon().levels.empty()) {
                    const auto count = static_cast<int>(loadout_.weapon().levels.size());
                    desired_zoom_ = av::sim::scope_click_zoom(desired_zoom_, count,
                        player.scope_zoom_key_only && zoom2_bound, seconds(), scope_opened_at_);
                } else if (!player.ads_toggle && !loadout_.weapon().levels.empty()) {
                    desired_zoom_ = 1;
                    scope_opened_at_ = seconds();
                }
            }
            if (fresh_down && zoom2_bound && bound("adsZoom2", edge.key) && player.ads_toggle) {
                desired_zoom_ = av::sim::scope_second_zoom(desired_zoom_,
                    static_cast<int>(loadout_.weapon().levels.size()), true);
            }
            if (fresh_down && zoom2_bound && bound("adsZoom2", edge.key) && !player.ads_toggle &&
                !loadout_.weapon().levels.empty()) {
                desired_zoom_ = av::sim::scope_second_zoom(desired_zoom_,
                    static_cast<int>(loadout_.weapon().levels.size()), false);
            }
            if (fresh_down) {
                if (weapon() == "melee" && bound("inspect", edge.key)) {
                    inspect_start_ = seconds();
                }
                constexpr std::array actions{"equipPrimary", "equipSecondary", "equipMelee"};
                for (int i = 0; i < static_cast<int>(actions.size()); ++i) {
                    const int effective_slot = desired_slot_ ? desired_slot_->slot : active_slot();
                    if (bound(actions[i], edge.key) && !slot_weapon(i).empty() && i != effective_slot) {
                        desired_slot_ = SlotRequest{i, std::nullopt};
                        desired_zoom_ = 0;
                    }
                }
                const bool can_flag = current_duel
                    && (current_duel->phase == DuelPhase::freeze
                        || current_duel->phase == DuelPhase::fight
                        || current_duel->phase == DuelPhase::death
                        || current_duel->phase == DuelPhase::result)
                    && !(current_duel->flags & (1u << current_duel->slot));
                if (can_flag) {
                    const auto reason = [&]() -> std::optional<DuelFlagReason> {
                        if (bound("flagStuck", edge.key)) return DuelFlagReason::stuckSpawn;
                        if (bound("flagSeen", edge.key)) return DuelFlagReason::seenAtSpawn;
                        if (bound("flagAngle", edge.key)) return DuelFlagReason::unfairAngle;
                        if (bound("flagOther", edge.key)) return DuelFlagReason::other;
                        return std::nullopt;
                    }();
                    if (reason) flag_scene(*reason);
                }
                if (current_duel && bound("skipVote", edge.key)
                    && (current_duel->phase == DuelPhase::freeze
                        || current_duel->phase == DuelPhase::fight)) {
                    client_.duel_control(DuelControl::skip);
                }
            }
        } else if (!player.ads_toggle) {
            if (bound("ads", edge.key)) desired_zoom_ = zoom2_bound && pressed("adsZoom2")
                ? std::min(2, static_cast<int>(loadout_.weapon().levels.size())) : 0;
            if (zoom2_bound && bound("adsZoom2", edge.key))
                desired_zoom_ = pressed("ads") && desired_zoom_ > 0 ? 1 : 0;
        }
    }
    if (active) {
        const auto scroll = scroll_action(sample.wheel, player.scroll_jump, player.scroll_cycle);
        jump_ |= scroll.jump;
        if (scroll.cycle != 0) {
            const int from = desired_slot_ ? desired_slot_->slot : active_slot();
            const int to = cycle_slot(from, scroll.cycle, 3,
                [&](int slot) { return !slot_weapon(slot).empty(); });
            if (to != from) {
                desired_slot_ = SlotRequest{to, std::nullopt};
                desired_zoom_ = 0;
            }
        }
    }
    // port: app/site/next/js/OkAdunfX.js:5 (inspect press while the knife is held) @91eb5be
    const bool melee_held = active_slot() == 2 && loadout_.weapon().id == "melee";
    if (audio && inspect_down && !melee_held && !desired_slot_ && !click_ && !reload_ &&
        !alternate_ && !gun_.reloadEndTick && !gun_.zoomLevel && gun_.adsAmount <= 0 &&
        gun_.tick >= gun_.equipReadyTick)
        audio->gun_inspect(loadout_.weapon().id);
    // An inspect pressed while the knife switch is still pending plays as soon as it lands.
    const bool melee_pending = desired_slot_ && desired_slot_->slot == 2 && slot_weapon(2) == "melee";
    if (inspect_down && !alternate_ && (melee_pending || (melee_held && !desired_slot_))) {
        melee_inspect_queued_ = true;
    }
    if (click_ || reload_ || alternate_ || (desired_slot_ && !melee_pending) ||
        (!melee_held && !melee_pending)) {
        melee_inspect_start_ = -1;
        melee_inspect_queued_ = false;
    } else if (desired_slot_) {
        melee_inspect_start_ = -1;
    } else if (melee_inspect_queued_) {
        melee_inspect_start_ = gun_.tick * av::sim::tick_seconds;
        if (audio) audio->melee_inspect(gun_.melee.form);
        melee_inspect_queued_ = false;
    }
    client_.set_remote_buffer_ticks(static_cast<av::net::Tick>(
        network_buffering_ticks(player.network_buffering)));
    std::array<char, av::net::maxDatagram> buffer;
    av::net::UdpEndpoint sender{};
    for (int i = 0; socket_ && i < av::net::tickRate; ++i) {
        const auto packet = socket_->receive(buffer, sender);
        if (!packet) break;
        // Packets received before ticks_.advance belong to the upcoming tick_ + 1 step.
        if (sender == connection_.server) client_.receive(*packet, tick_ + 1);
    }
    const auto& snapshot = client_.latest();
    const auto& duel = snapshot.duel;
    if (pending_flag_) {
        if (!duel || pending_flag_scene_ != std::pair(duel->mapGeneration, duel->round)) {
            pending_flag_.reset();
        } else if ((duel->flags | duel->flagFailures) & (1u << duel->slot)) {
            flag_notice_ = duel->flagFailures & (1u << duel->slot) ? "Could not record flag" :
                std::string("Flag recorded: ") + std::string(flag_name(*pending_flag_));
            flag_notice_until_ = tick_ + 3 * av::net::tickRate;
            pending_flag_.reset();
        }
    }
    sync_duel(duel);
    poll_history(player.profile_directory);
    if (duel && duel->phase == av::net::DuelPhase::loading) {
        if (!duel->loadingMap.empty() && duel->loadingMap != duel->map) {
            pending_map_outcome_ = {duel->loadId, duel->mapGeneration};
        } else {
            pending_map_outcome_.reset();
        }
        map_failure_until_ = 0;
    } else if (pending_map_outcome_) {
        if (duel && duel->phase != av::net::DuelPhase::complete &&
            *pending_map_outcome_ == std::pair(duel->loadId, duel->mapGeneration)) {
            map_failure_until_ = tick_ + 4 * av::net::tickRate;
        }
        pending_map_outcome_.reset();
    }
    if (staged_map_ && (!duel || duel->phase != av::net::DuelPhase::loading ||
                        duel->loadId != staged_map_->load_id)) {
        // A load that falls back keeps the current map and terrain. A same-map
        // reload has nothing to commit either, so only a real map change moves
        // the staged terrain into the session.
        if (duel && duel->loadId == staged_map_->load_id && duel->map == staged_map_->name &&
            staged_map_->name != connection_.map && staged_map_->terrain) {
            connection_.map = std::move(staged_map_->name);
            connection_.terrain = std::move(staged_map_->terrain);
        }
        staged_map_.reset();
        client_.map_ready(0);
    }
    const auto round = duel ? duel->round : 0;
    if (round_ != round && client_.id() && (!duel || round)) {
        const auto self = std::ranges::find(snapshot.players, client_.id(), &av::net::PlayerState::id);
        if (self != snapshot.players.end()) {
            view_.yaw = self->movement.view.yaw / radians;
            view_.pitch = self->movement.view.pitch / radians;
            gun_ = loadout_.gun();
            previous_gun_ = gun_;
            previous_movement_ = self->movement;
            aim_spring_.reset();
            land_shake_.reset();
            last_spring_yaw_ = view_.yaw;
            last_spring_pitch_ = view_.pitch;
            desired_zoom_ = 0;
            desired_slot_.reset();
            crouch_last_pressed_ = crouch_toggled_ = false;
            shot_effects_.clear();
            shot_errors_ = {};
            predicted_ids_ = {};
            enemy_audio_ids_ = {};
            hit_audio_shot_ = 0;
            hit_audio_head_ = false;
            confirmed_hit_until_ = 0;
            sight_tracker_.reset();
            enemy_visible_on_minimap_ = false;
            round_spawn_ = self->movement.position;
            round_start_tick_ = snapshot.tick;
            replicated_abilities_ = {};
            if (audio) audio->reset_equip();
            round_ = round;
        }
    }
    gun_ = loadout_.gun();
    const auto self_it = std::ranges::find(snapshot.players, client_.id(), &av::net::PlayerState::id);
    const bool local_dead = self_it != snapshot.players.end() &&
                            self_it->weapon.slot != 0 && self_it->weapon.health == 0;
    if (active && !local_dead) {
        view_.apply_look(sample, settings.yaw_per_count * player.sensitivity,
            settings.pitch_limit,
            av::sim::look_sensitivity(gun_, loadout_.weapon(), desired_zoom_, player.ads,
                                      player.scope),
            player.invert_mouse_y);
        aim_spring_.configure(weapon());
        if (last_spring_yaw_ && last_spring_pitch_) {
            // Upstream feeds the spring -yaw (AdsSession yawDeg): a turn to the right is negative.
            const auto d_yaw = static_cast<float>(std::remainder(view_.yaw - *last_spring_yaw_, 360.0));
            const auto d_pitch = static_cast<float>(*last_spring_pitch_ - view_.pitch);
            aim_spring_.add_delta(d_yaw, d_pitch);
        }
        last_spring_yaw_ = view_.yaw;
        last_spring_pitch_ = view_.pitch;
    }
    av::sim::PlayerInput input;
    input.moveAxes = {static_cast<std::int8_t>(127 * (int(pressed("moveForward")) - int(pressed("moveBack")))),
                      static_cast<std::int8_t>(127 * (int(pressed("moveRight")) - int(pressed("moveLeft"))))};
    input.yaw = static_cast<std::uint16_t>(std::lround(view_.yaw * angle_units));
    input.pitch = static_cast<std::int16_t>(std::lround(view_.pitch * angle_units));
    // port: openVaim 1.5.0 (crouchToggle) the toggle setting flips on each rising edge;
    // with it off the crouch key simply follows the held state.
    if (player.crouch_toggle) {
        crouch_held_ = crouch_toggle_step(true, pressed("crouch"),
                                          crouch_last_pressed_, crouch_toggled_);
    } else {
        crouch_last_pressed_ = pressed("crouch");
        crouch_toggled_ = false;
        crouch_held_ = crouch_last_pressed_;
    }
    walk_held_ = pressed("walk");
    if (crouch_held_) input.buttons |= static_cast<std::uint32_t>(MoveButton::crouch);
    if (walk_held_) input.buttons |= static_cast<std::uint32_t>(MoveButton::walk);
    bool fired = false;
    for (int n = ticks_.advance(elapsed); n > 0; --n) {
        const bool post_kill = duel && (duel->phase == DuelPhase::death
            || (duel->phase == DuelPhase::result && duel->result.reason == DuelEnd::elimination));
        const bool combat = round_ && !local_dead
            && (!duel || duel->phase == DuelPhase::fight || post_kill);
        const auto zoom = desired_zoom_;
        if (zoom > 0) input.buttons |= aimButton;
        if (zoom == 2) input.buttons |= secondZoomButton;
        if (desired_slot_) {
            input.buttons |= static_cast<std::uint32_t>(desired_slot_->slot + 1) << 6;
            if (!desired_slot_->first_sent && client_.status() == av::net::Client::Status::connected)
                desired_slot_->first_sent = client_.next_move_tick();
        }
        if (std::exchange(jump_, false)) input.buttons |= static_cast<std::uint32_t>(MoveButton::jump);
        if (std::exchange(reload_, false)) input.buttons |= reloadButton;
        const bool alternate = std::exchange(alternate_, false) && combat &&
            (weapon() == "classic" || weapon() == "melee");
        if (alternate) input.buttons |= alternateButton;
        const bool trigger = std::exchange(click_, false) || pressed("fire");
        const bool burst_view = combat && !trigger && !alternate && zoom > 0 &&
            gun_.burstRemaining > 0;
        if (burst_view) input.buttons |= burstViewButton;
        input.shotCount = combat && (trigger || alternate || burst_view) ? 1 : 0;
        previous_movement_ = client_.predicted().movement;
        previous_gun_ = gun_;
        const int previous_slot = active_slot();
        predicted_shot_.reset();
        av::net::ShotViews shot_views{displayed};
        const auto packet = client_.step(++tick_, input, &shot_views);
        gun_ = loadout_.gun();
        if (active_slot() != previous_slot) {
            ++swaps_;
            previous_gun_ = gun_;
            last_slot_change_seconds_ = seconds();
            inspect_start_.reset();
        }
        if (!previous_movement_.grounded && client_.predicted().movement.grounded) {
            land_shake_.trigger(static_cast<float>(std::max(0.0, -previous_movement_.velocity.y)));
        }
        if (predicted_shot_) {
            fired = true;
            ++shots_;
            shot_errors_.push(av::sim::DrillResult::ErrorSample::from_shot(tick_, *predicted_shot_));
            const auto& state = client_.predicted().movement;
            const auto resolved = av::sim::resolve_weapon_shot(connection_.terrain->projectiles,
                weapons_, loadout_.weapon(), *predicted_shot_, {});
            shot_effects_.add(resolved.pellets, state.view, seconds(), true, {},
                              loadout_.weapon().id, tracer_skins_[active_slot()], predicted_shot_id_);
            predicted_ids_[predicted_shot_id_ % predicted_ids_.size()] = predicted_shot_id_;
        }
        if (gun_.reloadEndTick || (predicted_shot_ && loadout_.weapon().unscopeAfterShot))
            desired_zoom_ = 0;
        if (round_ && audio) {
            const auto& movement = client_.predicted().movement;
            const auto& latest = client_.latest();
            const auto self = std::ranges::find(latest.players, client_.id(),
                                                &av::net::PlayerState::id);
            const std::size_t local_seat = self != latest.players.end()
                ? static_cast<std::size_t>(self - latest.players.begin()) : 0;
            auto& local_ability = replicated_abilities_[local_seat];
            const bool active_local = !local_dead;
            auto state = local_ability.state;
            auto view = local_ability.view;
            if (!active_local) {
                state.enabled = false;
                view.sprinting = view.sliding = false;
            }
            const bool neon_foley_active = state.enabled &&
                state.agent == av::sim::AgentId::neon && state.highGear;
            const auto events = active_local
                ? std::span<const av::sim::AbilityEvent>(local_ability.events)
                : std::span<const av::sim::AbilityEvent>{};
            audio->ability_step(state, view, events, tick_,
                                active_local && local_ability.shot,
                                active_local && local_ability.alternate,
                                local_ability.pellets);
            audio->neon_foley(state, view, movement, tick_);
            audio->step(movement, rules_.interpolate(movement, movement, 1),
                        loadout_.weapon(), gun_, shots_, alternate, swaps_,
                        walk_held_ || crouch_held_ || neon_foley_active,
                        state.enabled && state.bladestormActive, neon_foley_active);
            local_ability.events.clear();
            local_ability.shot = local_ability.alternate = false;
        }
        input.buttons &= static_cast<std::uint32_t>(MoveButton::crouch) |
                         static_cast<std::uint32_t>(MoveButton::walk);
        if (auto& local = connection_.local) {
            const av::net::SendPacket receive = [&](auto, std::string_view reply) {
                client_.receive(reply, tick_);
            };
            if (!packet.empty()) local->rooms->receive(local_endpoint, packet, tick_, local_time, receive);
            (void)local->rooms->step(tick_, receive);
        } else if (socket_ && !packet.empty()) {
            (void)socket_->send(connection_.server, packet);
        }
    }
    if (audio) audio->set_announcer_volume(player.announcer_volume);
    combat_feedback(audio);
    shot_effects_.expire(seconds());
    const auto active_remote = remote_view();
    bool direct_sight = false;
    if (active_remote && (!duel || duel->phase == av::net::DuelPhase::fight)) {
        av::sim::PlayerState viewer = client_.predicted().movement;
        viewer.view = {view_.yaw * radians, view_.pitch * radians};
        av::sim::PlayerState target;
        target.position = {active_remote->player.x, active_remote->player.y,
                           active_remote->player.z};
        target.crouchAmount = active_remote->crouch;
        const auto* world = connection_.terrain ? &connection_.terrain->projectiles : nullptr;
        direct_sight = av::net::duel_can_see(world, rules_, viewer, target);
    }
    enemy_visible_on_minimap_ = sight_tracker_.update(snapshot.tick, direct_sight);
    return fired;
}

void OnlineSession::combat_feedback(DrillAudio* audio)
{
    using namespace av::net;
    const auto& snapshot = client_.latest();
    const auto self = std::ranges::find(snapshot.players, client_.id(), &PlayerState::id);
    if (!client_.id() || self == snapshot.players.end()) return;
    const auto seat = static_cast<std::size_t>(self - snapshot.players.begin());
    if (combat_generation_ != snapshot.generation) {
        if (dead_since_[0] || dead_since_[1] || scene_fade_hold_) reveal_tick_ = snapshot.tick;
        combat_generation_ = snapshot.generation;
        combat_participant_ = {};
        death_kill_.reset();
        dead_since_ = {};
        paused_death_tick_.reset();
        scene_fade_hold_ = false;
        kill_streak_ = 0;
        last_slot_change_seconds_ = seconds();
        inspect_start_.reset();
        melee_inspect_start_ = -1;
        replicated_abilities_ = {};
    }
    if (!snapshot.duel) {
        scene_fade_hold_ = false;
    } else {
        switch (snapshot.duel->phase) {
        case av::net::DuelPhase::death:
        case av::net::DuelPhase::result:
            if (snapshot.duel->nextFreeze) scene_fade_hold_ = true;
            break;
        case av::net::DuelPhase::freeze:
            if (scene_fade_hold_) {
                reveal_tick_ = snapshot.tick;
                scene_fade_hold_ = false;
            }
            break;
        case av::net::DuelPhase::complete:
            // The last scene keeps its fade until the match summary replaces the world.
            if (snapshot.duel->nextFreeze) scene_fade_hold_ = true;
            break;
        default:
            break;
        }
    }
    if (!snapshot.duel && combat_opponent_ != snapshot.players[1 - seat].id) {
        combat_opponent_ = snapshot.players[1 - seat].id;
        if (!dead_since_[seat]) combat_participant_ = {};
    }
    if (snapshot.duel && snapshot.duel->paused && snapshot.duel->deathTick) {
        if (!paused_death_tick_) paused_death_tick_ = snapshot.tick;
    } else {
        paused_death_tick_.reset();
    }
    for (std::size_t i = 0; i < snapshot.players.size(); ++i) {
        const auto& combatant = snapshot.players[i];
        if (combatant.id && combatant.weapon.slot && combatant.weapon.health == 0) {
            if (!dead_since_[i]) dead_since_[i] = snapshot.tick;
        } else if (dead_since_[i]) {
            if (i == seat || snapshot.duel) reveal_tick_ = snapshot.tick;
            if (i == seat) combat_life_ended_ = *dead_since_[i];
            dead_since_[i].reset();
            if (i == seat) {
                death_kill_.reset();
                combat_participant_ = {};
            }
        }
    }
    const auto vector = [](const EventPoint& p) { return av::sim::Vec3{p[0], p[1], p[2]}; };
    using av::audio::Cue;
    auto listener = client_.predicted().movement;
    listener.view = {view_.yaw * radians, view_.pitch * radians};
    const auto pose = rules_.interpolate(listener, listener, 1);
    if (audio) audio->listen(pose);
    const auto positioned = [&](Cue cue, std::string_view weapon, const EventPoint& origin) {
        const auto point = vector(origin);
        auto ray_end = point;
        if (cue != Cue::enemy) ray_end.y += rules_.capsule().radius;
        const bool occluded = audio->bank().occlusion_enabled() && connection_.terrain &&
            !duel_visible(connection_.terrain->projectiles, pose.eye, ray_end);
        audio->positioned(cue, weapon, point, occluded);
    };
    const auto enemy_fire = [&](std::string_view weapon, const EventPoint& origin,
                                const EventPoint& direction) {
        const auto point = vector(origin);
        const bool occluded = audio->bank().occlusion_enabled() && connection_.terrain &&
            !duel_visible(connection_.terrain->projectiles, pose.eye, point);
        audio->enemy_fire(weapon, point, vector(direction), occluded);
    };
    for (const auto& event : client_.take_events(tick_)) {
        if (event.generation != snapshot.generation) continue;
        if (const auto* shot = std::get_if<ShotEvent>(&event.payload)) {
            const bool predicted = shot->shooter == seat &&
                predicted_ids_[shot->shot % predicted_ids_.size()] == shot->shot;
            shot_effects_.add_authoritative(*shot, seconds(), predicted, shot->shooter != seat);
            if (audio && shot->shooter != seat && !shot->contactOnly) {
                auto& heard = enemy_audio_ids_[shot->shot % enemy_audio_ids_.size()];
                if (heard != shot->shot) {
                    heard = shot->shot;
                    enemy_fire(remote_slot_weapon(int(shot->slot) - 1), shot->origin, shot->direction);
                }
            }
        } else if (const auto* foley = std::get_if<FoleyEvent>(&event.payload);
                   audio && foley && foley->seat != seat) {
            const auto& remote_ability = replicated_abilities_[foley->seat];
            const bool neon_foley_active = remote_ability.state.enabled &&
                remote_ability.state.agent == av::sim::AgentId::neon &&
                remote_ability.state.highGear;
            if (!neon_foley_active || (foley->cue != FoleyCue::jump &&
                                       foley->cue != FoleyCue::land &&
                                       foley->cue != FoleyCue::footstep)) {
                constexpr std::array cues{Cue::jump, Cue::land, Cue::reload, Cue::equip, Cue::step};
                const auto cue = cues[static_cast<unsigned>(foley->cue)];
                const auto slot = snapshot.players[foley->seat].weapon.slot;
                positioned(cue, slot ? remote_slot_weapon(int(slot) - 1) : remote_start_weapon(), foley->position);
            }
        } else if (const auto* hit = std::get_if<HitEvent>(&event.payload);
                   hit && hit->damage && event.generation == snapshot.generation &&
                   event.tick > combat_life_ended_) {
            combat_participant_.record(hit->shooter == seat, static_cast<av::sim::HitZone>(hit->zone),
                                       hit->damage / 100.0);
            if (hit->victim == seat) {
                shot_effects_.damage_from(vector(hit->origin), seconds());
            } else if (hit->shooter == seat) {
                const auto zone = hit->zone <= static_cast<std::uint8_t>(av::sim::HitZone::legs)
                    ? static_cast<av::sim::HitZone>(hit->zone)
                    : av::sim::HitZone::body;
                const bool head = zone == av::sim::HitZone::head;
                const auto point = vector(hit->point);
                const auto origin = vector(hit->origin);
                const auto delta = point - origin;
                const std::optional<av::sim::Vec3> dir = glm::dot(delta, delta) > 1e-9
                    ? std::optional<av::sim::Vec3>(glm::normalize(delta))
                    : std::nullopt;
                confirmed_hit_until_ = seconds() + .16;
                shot_effects_.confirm_hit(point, zone, dir, true, seconds(), remote_agent_id);
                if (audio && (hit_audio_shot_ != hit->shot || (head && !hit_audio_head_))) {
                    audio->confirm_hit(weapon(), head);
                    hit_audio_shot_ = hit->shot;
                    hit_audio_head_ = head;
                }
            }
        } else if (const auto* kill = std::get_if<KillEvent>(&event.payload)) {
            if (dead_since_[kill->victim]) dead_since_[kill->victim] = event.tick;
            if (kill->victim == seat && dead_since_[seat]) death_kill_ = *kill;
            if (kill->killer == seat && !kill->weapon.empty()) {
                kill_streak_ = std::min(kill_streak_ + 1, 5u);
                kills_.push_back({seconds(), kill->headshot, kill_streak_, kill->skin});
                if (audio) audio->confirm_kill(kill->weapon, kill->skin, kill_streak_);
            }
        }
    }
    if (audio) {
        const auto remote_seat = 1 - seat;
        const auto& remote = snapshot.players[remote_seat];
        if (remote.id != 0) {
            auto& remote_ability = replicated_abilities_[remote_seat];
            const bool remote_dead = (remote.weapon.slot && remote.weapon.health == 0) ||
                dead_since_[remote_seat].has_value();
            auto state = remote_ability.state;
            auto view = remote_ability.view;
            if (remote_dead) {
                state.enabled = false;
                view.sprinting = view.sliding = false;
            }
            const auto ray_end = remote.movement.position +
                av::sim::Vec3{0, rules_.capsule().radius, 0};
            const bool occluded = audio->bank().occlusion_enabled() && connection_.terrain &&
                !duel_visible(connection_.terrain->projectiles, pose.eye, ray_end);
            const auto events = !remote_dead
                ? std::span<const av::sim::AbilityEvent>(remote_ability.events)
                : std::span<const av::sim::AbilityEvent>{};
            audio->remote_ability_step(remote.id, state, view, events, snapshot.tick,
                                       remote.movement, !remote_dead && remote_ability.shot,
                                       !remote_dead && remote_ability.alternate,
                                       remote_ability.pellets, occluded);
            remote_ability.events.clear();
            remote_ability.shot = remote_ability.alternate = false;
        }
        round_audio(*audio, snapshot);
    }
}

void OnlineSession::round_audio(DrillAudio& audio, const av::net::Snapshot& snapshot)
{
    using av::audio::Cue;
    using av::net::DuelPhase;
    if (!snapshot.duel || !snapshot.duel->round) return;
    const auto& duel = *snapshot.duel;
    if (audio_generation_ != snapshot.generation) {
        audio_generation_ = snapshot.generation;
        countdown_second_.reset();
        fight_cue_played_ = result_cue_played_ = false;
    }
    if (duel.phase == DuelPhase::freeze && duel.deadline > snapshot.tick) {
        const auto second = (duel.deadline - snapshot.tick - 1) / av::net::tickRate + 1;
        if (countdown_second_ != second) {
            countdown_second_ = second;
            audio.round_cue(Cue::countdown);
        }
    }
    if (duel.phase == DuelPhase::fight && !std::exchange(fight_cue_played_, true)) {
        audio.round_cue(Cue::fight);
    }
    if (duel.result.round == duel.round && duel.result.winner &&
        !std::exchange(result_cue_played_, true)) {
        audio.round_cue(duel.result.winner == duel.slot + 1 ? Cue::win : Cue::loss);
    }
    announcer_.update(snapshot, audio);
}

av::MapCamera OnlineSession::camera(double fov) const
{
    return camera(fov, alpha());
}

av::MapCamera OnlineSession::camera(double fov, double a) const
{
    const double interp = std::clamp(a, 0.0, 1.0);
    auto state = client_.predicted().movement;
    const auto feet = client_.local_pose();
    state.position = {feet.x, feet.y, feet.z};
    state.crouchAmount = std::lerp(previous_movement_.crouchAmount, state.crouchAmount, interp);
    const auto eye = rules_.interpolate(state, state, 1).eye;
    const double cam_yaw = std::lerp(previous_gun_.cameraRecoil.yaw, gun_.cameraRecoil.yaw, interp);
    const double cam_pitch = std::lerp(previous_gun_.cameraRecoil.pitch, gun_.cameraRecoil.pitch, interp);
    const double zoom_mag = std::lerp(previous_gun_.zoomMagnification, gun_.zoomMagnification, interp);
    const auto zoom_fov = 2 * std::atan(std::tan(fov * radians / 2) / zoom_mag) / radians;
    const auto shake = land_shake_.sample();
    return {{float(eye.x), float(eye.y) + shake.eye_y_m, float(eye.z)},
            float(view_.yaw * radians + cam_yaw),
            float(view_.pitch * radians + cam_pitch), float(zoom_fov), shake.roll_rad};
}

av::ViewmodelInput OnlineSession::weapon_view() const
{
    return weapon_view(alpha());
}

av::ViewmodelInput OnlineSession::weapon_view(double a) const
{
    const auto& definition = loadout_.weapon();
    const double interp = std::clamp(a, 0.0, 1.0);
    const auto& cur_move = client_.predicted().movement;
    const av::sim::Vec3 vel{
        std::lerp(previous_movement_.velocity.x, cur_move.velocity.x, interp),
        std::lerp(previous_movement_.velocity.y, cur_move.velocity.y, interp),
        std::lerp(previous_movement_.velocity.z, cur_move.velocity.z, interp),
    };
    av::ViewmodelInput model;
    model.kayo_arms_enabled = kayo_arms_;
    const double prev_sec = previous_gun_.tick * av::sim::tick_seconds;
    const double cur_sec = gun_.tick * av::sim::tick_seconds;
    model.seconds = model.equip_seconds = static_cast<float>(std::lerp(prev_sec, cur_sec, interp));
    if (inspect_start_) model.inspect_seconds = static_cast<float>(seconds() - *inspect_start_);
    model.ads = static_cast<float>(std::lerp(previous_gun_.adsAmount, gun_.adsAmount, interp));
    model.moving = av::vm::movement_alpha(static_cast<float>(std::hypot(vel.x, vel.z)),
        static_cast<float>(definition.runSpeed), crouch_held_, walk_held_,
        static_cast<float>(av::sim::weapon_movement_ratio(gun_, definition)));
    const auto fwd = av::map_forward(float(view_.yaw * radians), 0.f);
    const auto right = av::map_forward(float(view_.yaw * radians - std::numbers::pi / 2), 0.f);
    model.forward_speed = static_cast<float>(vel.x * fwd[0] + vel.z * fwd[2]);
    model.right_speed = static_cast<float>(vel.x * right[0] + vel.z * right[2]);
    model.vertical_speed = static_cast<float>(vel.y);
    model.grounded = cur_move.grounded;
    model.crouch_alpha = static_cast<float>(
        std::lerp(previous_movement_.crouchAmount, cur_move.crouchAmount, interp));
    model.aim_yaw = aim_spring_.primary().aim_yaw();
    model.aim_pitch = aim_spring_.primary().aim_pitch();
    model.aim_yaw2 = aim_spring_.secondary().aim_yaw();
    model.aim_pitch2 = aim_spring_.secondary().aim_pitch();
    model.run_speed = static_cast<float>(definition.runSpeed);
    model.zoomable = !definition.levels.empty();
    model.is_melee = active_slot() == 2;
    model.native_graph_frame = !model.is_melee;
    if (gun_.zoomLevel > 0) {
        const auto fov = definition.levels.at(gun_.zoomLevel - 1).viewmodelFovDegrees;
        // ads-session.mjs viewFov: the setting scales by fov1PDegrees / 70 (BiMsX6Xn.js defaultViewFov).
        if (fov > 0) model.fov_horizontal *= std::lerp(1.f, float(fov) / 70.f, model.ads);
    }
    set_viewmodel_fire(model, previous_gun_, gun_, interp, definition);
    if (gun_.reloadEndTick) {
        model.reload_seconds = static_cast<float>(std::max(0.0, definition.reloadSeconds -
            (gun_.reloadEndTick - (gun_.tick - 1 + interp)) * av::sim::tick_seconds));
    }
    // port: app/site/next/js/DXHU7cEs.js:5 (br, melee event age) @91eb5be
    if (melee_inspect_start_ >= 0) {
        model.inspect_seconds = static_cast<float>(std::max(0.0, cur_sec - melee_inspect_start_));
    }
    if (capture_fire_seconds_ >= 0.f || capture_reload_seconds_ >= 0.f) {
        model.equip_seconds = -1.f;
        model.fire_seconds = capture_fire_seconds_;
        model.fire_tick = capture_fire_seconds_ >= 0.f ? 0 : -1;
        model.fire_burst_span = 0.f;
        model.fire_burst_index = 0;
        model.fire_heavy = false;
        model.fire_interval_seconds = 0.f;
        model.reload_seconds = capture_reload_seconds_;
    }
    // Upstream hands the viewmodel -recoilYaw, matching the spring's yaw sign.
    model.recoil_yaw = static_cast<float>(
        -std::lerp(previous_gun_.shotRecoil.yaw, gun_.shotRecoil.yaw, interp) / radians);
    model.recoil_pitch = static_cast<float>(
        std::lerp(previous_gun_.shotRecoil.pitch, gun_.shotRecoil.pitch, interp) / radians);
    // ads-recoil-v1: ads-session.mjs hands camRecoilYawDeg = -camRecoilYaw like recoilYawDeg.
    model.cam_recoil_yaw = static_cast<float>(
        -std::lerp(previous_gun_.cameraRecoil.yaw, gun_.cameraRecoil.yaw, interp) / radians);
    model.cam_recoil_pitch = static_cast<float>(
        std::lerp(previous_gun_.cameraRecoil.pitch, gun_.cameraRecoil.pitch, interp) / radians);
    model.view_pitch = static_cast<float>(view_.pitch);
    model.world_fov_ratio = static_cast<float>(1.0 / std::max(1e-3, std::lerp(
        previous_gun_.zoomMagnification, gun_.zoomMagnification, interp)));
    const auto& spray = gun_.zoomLevel > 0 ? gun_.zoom : gun_.hip;
    const auto& spread = spray.spread;
    const double progress = spread.duration > 0 ? 1.0 - spread.remaining / spread.duration : 1.0;
    model.firing_error = static_cast<float>(std::lerp(spread.start, spread.target, progress));
    return model;
}

SessionPresentation OnlineSession::presentation(
    const av::MapCamera& camera, const std::optional<av::net::RemoteView>& remote) const
{
    SessionPresentation out(loadout_.weapon(), gun_, active_slot());
    out.effects = &shot_effects_;
    out.crosshair.hit = seconds() < confirmed_hit_until_;
    out.kills = kills_;
    out.damage_angle = shot_effects_.damage_angle(camera, seconds());
    auto& h = out.hud;
    h.shot_errors = shot_errors_;
    h.map_id = map();
    h.player_x = camera.eye[0];
    h.player_z = camera.eye[2];
    h.player_yaw = camera.yaw;
    h.hud_time_seconds = seconds();
    h.last_slot_change_seconds = last_slot_change_seconds_;
    for (const int slot : {2, 1, 0}) {
        const auto wid = slot_weapon(slot);
        if (wid.empty()) continue;
        h.weapons.push_back({
            std::string(wid),
            combat_display_name(wid),
            {},
            slot_keys_[static_cast<std::size_t>(slot)],
            slot == active_slot(),
        });
    }
    const auto& snapshot = client_.latest();
    if (const auto self = std::ranges::find(snapshot.players, client_.id(), &av::net::PlayerState::id);
        self != snapshot.players.end() && self->weapon.slot != 0) {
        h.health = static_cast<int>(std::ceil(self->weapon.health / 100.0));
        h.armor = static_cast<int>(std::ceil(self->weapon.armor / 100.0));
        double max_armor = 0.0;
        if (const auto found = loadout_armor_.find(start_weapon()); found != loadout_armor_.end()) {
            max_armor = found->second;
        } else if (*h.armor > 25) {
            max_armor = 50.0;
        } else if (*h.armor > 0) {
            max_armor = 25.0;
        }
        h.armor_type = max_armor >= 50.0 ? IngameHudData::ArmorType::heavy
                     : max_armor > 0.0   ? IngameHudData::ArmorType::light
                                         : IngameHudData::ArmorType::none;
        const auto seat = static_cast<std::size_t>(self - snapshot.players.begin());
        if (dead_since_[seat] && (!snapshot.duel || snapshot.duel->phase != av::net::DuelPhase::complete)) {
            const auto& enemy = snapshot.players[1 - seat];
            const auto beginning = snapshot.duel && snapshot.duel->deathTick
                ? snapshot.duel->deathTick : *dead_since_[seat];
            const auto now = paused_death_tick_.value_or(snapshot.tick);
            out.death_age = now >= beginning ? (now - beginning) * av::sim::tick_seconds : 0;
            auto& report = out.combat_report.emplace();
            report.active = true;
            auto row = combat_participant_;
            row.player_name = !opponent_name_.empty() ? opponent_name_ :
                connection_.bot || connection_.local ? "Bot" : "Opponent";
            if (snapshot.duel) {
                row.agent_id = std::string(duel_agent_id);
                row.agent_name = combat_display_name(row.agent_id);
                row.damage_dealt = snapshot.duel->result.damage[seat] / 100.0;
                row.damage_taken = snapshot.duel->result.damage[1 - seat] / 100.0;
            }
            row.weapon_id = death_kill_ ? death_kill_->weapon :
                std::string(enemy.weapon.slot ? remote_slot_weapon(enemy.weapon.slot - 1) : remote_start_weapon());
            const auto environmental = death_kill_ && row.weapon_id.empty();
            row.is_killer = !environmental && enemy.id != 0;
            row.weapon_name = combat_display_name(row.weapon_id);
            if (row.is_killer) {
                report.set_killer(row, (death_kill_ ? death_kill_->health : enemy.weapon.health) / 100.0,
                                  (death_kill_ ? death_kill_->armor : enemy.weapon.armor) / 100.0);
                out.killer_id = 1;
            } else {
                report.killer_player_name = "Environment";
            }
            if (enemy.id) report.opponents.push_back(std::move(row));
        }
        if (snapshot.duel && snapshot.duel->nextFreeze &&
            snapshot.duel->phase != av::net::DuelPhase::complete) {
            const auto now = paused_death_tick_.value_or(snapshot.tick);
            const auto end = snapshot.duel->nextFreeze;
            out.fade = std::clamp(
                1. - (double(end) - double(now)) * av::sim::tick_seconds / .8, 0., 1.);
        } else if (snapshot.duel && scene_fade_hold_) {
            out.fade = 1;
        } else if (out.death_age) {
            out.fade = std::clamp((*out.death_age - 1.2) / .8, 0., 1.);
        } else if (reveal_tick_) {
            out.fade = std::clamp(1. - (snapshot.tick - *reveal_tick_) * av::sim::tick_seconds / .35,
                                  0., 1.);
        }
    }
    h.timer_seconds = snapshot.tick * av::sim::tick_seconds;
    if (snapshot.duel) {
        const auto& duel = *snapshot.duel;
        h.show_scores = true;
        h.left_score = duel.score[duel.slot];
        h.right_score = duel.score[1 - duel.slot];
        h.timer_seconds = duel.deadline > snapshot.tick
            ? std::ceil((duel.deadline - snapshot.tick) * av::sim::tick_seconds) : 0;
        const double age = snapshot.tick >= round_start_tick_
            ? (snapshot.tick - round_start_tick_) * av::sim::tick_seconds : 0.0;
        if (duel.round != 0 && (duel.phase == av::net::DuelPhase::freeze
            || (duel.phase == av::net::DuelPhase::fight && age < 2.5))) {
            h.pulses.push_back({static_cast<float>(round_spawn_.x),
                                static_cast<float>(round_spawn_.z), 0.f,
                                static_cast<float>(age), false});
            h.pulses.push_back({duel.enemyPulse[0] / 1000.f, duel.enemyPulse[1] / 1000.f,
                                6.0f, static_cast<float>(age), true});
        }
    }
    const auto self = std::ranges::find(snapshot.players, client_.id(), &av::net::PlayerState::id);
    if (self != snapshot.players.end()) {
        const auto seat = static_cast<std::size_t>(self - snapshot.players.begin());
        const bool self_alive = !dead_since_[seat] && self->weapon.health > 0;
        const auto self_kind = h.agent != av::sim::AgentId::none
            ? portrait_for_agent(h.agent)
            : HudPortraitKind::kayo;
        h.ally_portraits.push_back({self_kind, self_alive});
        for (std::size_t i = 0; i < snapshot.players.size(); ++i) {
            const auto& p = snapshot.players[i];
            if (p.id == 0 || p.id == client_.id()) {
                continue;
            }
            const bool enemy_alive = !dead_since_[i] && p.weapon.health > 0;
            h.enemy_portraits.push_back({HudPortraitKind::kayo, enemy_alive});
        }
    }
    if (remote && enemy_visible_on_minimap_) {
        h.markers.push_back({static_cast<float>(remote->player.x),
                             static_cast<float>(remote->player.z), true});
    }
    // D13 supplies the result to record when the server session completes.
    return out;
}

std::optional<av::net::RemoteView> OnlineSession::remote_view() const
{
    const auto fraction = static_cast<std::uint16_t>(std::clamp(ticks_.alpha() * 65536, 0.0, 65535.0));
    return client_.remote_view(fraction);
}

std::optional<double> OnlineSession::opponent_death_age() const
{
    const auto& snapshot = client_.latest();
    const auto self = std::ranges::find(snapshot.players, client_.id(), &av::net::PlayerState::id);
    if (!client_.id() || self == snapshot.players.end()) return {};
    const auto& since = dead_since_[1 - (self - snapshot.players.begin())];
    if (!since) return {};
    const auto beginning = snapshot.duel && snapshot.duel->deathTick ? snapshot.duel->deathTick : *since;
    const auto now = paused_death_tick_.value_or(snapshot.tick);
    return now >= beginning ? (now - beginning) * av::sim::tick_seconds : 0.;
}

void OnlineSession::stage_map(std::uint32_t loadId, std::string map,
                              std::shared_ptr<av::net::MovementMap> terrain)
{
    const auto& duel = client_.latest().duel;
    if (!duel || duel->phase != av::net::DuelPhase::loading || duel->loadId != loadId ||
        duel->loadingMap != map) return;
    staged_map_ = StagedMap{loadId, std::move(map), std::move(terrain)};
    client_.map_ready(loadId);
}

void OnlineSession::fail_map_load(std::uint32_t load_id)
{
    const auto& duel = client_.latest().duel;
    if (duel && duel->phase == av::net::DuelPhase::loading && duel->loadId == load_id) {
        if (staged_map_ && staged_map_->load_id == load_id) {
            staged_map_.reset();
        }
        client_.map_ready(load_id, false);
    }
}

void OnlineSession::flag_scene(av::net::DuelFlagReason reason)
{
    using enum av::net::DuelPhase;
    const auto& duel = client_.latest().duel;
    if (!duel || !duel->round || (duel->flags & (1u << duel->slot))
        || (duel->phase != freeze && duel->phase != fight &&
            duel->phase != death && duel->phase != result)) return;
    client_.duel_control(flag_control(reason));
    pending_flag_ = reason;
    pending_flag_scene_ = {duel->mapGeneration, duel->round};
}

std::string OnlineSession::status() const
{
    using av::net::DuelPhase;
    const auto& snapshot = client_.latest();
    if (duel_sync_ == DuelSync::reconnecting || duel_sync_ == DuelSync::admitting) {
        return "Reconnecting";
    }
    if (duel_sync_ == DuelSync::finishing) return "Loading results";
    if (duel_sync_ == DuelSync::expired || client_.status() == av::net::Client::Status::timedOut) {
        return "Connection lost";
    }
    if (!client_.snapshot_count()) return "Connecting";
    if (!snapshot.duel) return "PvP";
    const auto& duel = *snapshot.duel;
    if (duel.phase == DuelPhase::waiting) {
        const auto& name = opponent_name_.empty() ? std::string("opponent") : opponent_name_;
        return std::format("Waiting for {}", name);
    }
    if (duel.phase == DuelPhase::loading) return "Loading map";
    if (duel.phase == DuelPhase::paused) {
        if (duel.deadline > snapshot.tick) {
            const auto seconds = (duel.deadline - snapshot.tick) * av::sim::tick_seconds;
            return std::format("Resuming in {:.1f} s", seconds);
        }
        return "Paused";
    }
    const auto you = duel.slot;
    const auto round = duel.sceneLimit > 0
        ? std::format("Scene {} / {}", duel.round, duel.sceneLimit)
        : std::format("Scene {}", duel.round);
    std::string suffix;
    if (map_failure_until_ > tick_) suffix += " | Map change failed";
    if (flag_notice_until_ > tick_ && !flag_notice_.empty()) suffix += " | " + flag_notice_;
    if (duel.votes && (duel.phase == DuelPhase::freeze || duel.phase == DuelPhase::fight)) {
        const auto votes = static_cast<unsigned>((duel.votes & 1) + ((duel.votes >> 1) & 1));
        suffix += std::format(" | Skip vote {}/2", votes);
    }
    if (duel.phase == DuelPhase::complete) return "Match complete | " + round;
    if (duel.phase == DuelPhase::death || duel.phase == DuelPhase::result) {
        const auto& result = duel.result;
        const auto outcome = result.reason == av::net::DuelEnd::skipped ? "Round skipped" :
                             result.reason == av::net::DuelEnd::timeout ? "Time" :
                             !result.winner ? "Round drawn" :
                             result.winner == you + 1 ? "Round won" : "Round lost";
        auto text = std::format("{} | {} | {:.0f} damage | {:.2f} s", outcome, round,
                                result.damage[you] / 100.0, result.duration * av::sim::tick_seconds);
        if (result.reaction[you] != av::net::missingReaction) {
            text += std::format(" | {:.0f} ms reaction",
                                result.reaction[you] * av::sim::tick_seconds * 1000);
        }
        return text + suffix;
    }
    if (duel.phase == DuelPhase::freeze) {
        const auto seconds = (duel.deadline > snapshot.tick ? duel.deadline - snapshot.tick : 0) *
                             av::sim::tick_seconds;
        return std::format("Get ready | {} | {:.1f} s", round, seconds) + suffix;
    }
    return round + suffix;
}

}
