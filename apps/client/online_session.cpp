#include "online_session.hpp"
#include "drill_session.hpp"
#include "map_session.hpp"

#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/net/map_assets.hpp"
#include "av/net/duel_bot.hpp"
#include "av/net/duels.hpp"
#include "av/net/lobby_protocol.hpp"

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
        const bool local_create = !secure_ && route == L"/rooms";
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE,
                                          &disable, sizeof(disable)) ||
            (local_create && !WinHttpSetTimeouts(request.get(), 5000, 5000, 5000, 245000)) ||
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
    if (operation != "list" && operation != "poll" && operation != "leave") lobby.check_protocols();
    return lobby.post(L"/party", command);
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
    if (weapon.empty() || weapon.size() > 24 ||
        weapon.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") != weapon.npos) {
        throw std::runtime_error("Invalid room loadout");
    }
    if (!request.map.empty() && map != request.map) {
        throw std::runtime_error("Room map changed while loading");
    }
    if (!terrain) terrain = load_online_terrain(root, map);
    return {std::move(request.code), map, mode, weapon, {}, {}, std::move(terrain), {},
            std::move(request.ticket), join.contains("bot") || !request.bot.empty()};
}

RoomConnection renew_room_token(const std::filesystem::path& root, RoomConnection connection,
                                std::wstring_view lobby_override)
{
    Lobby lobby(root, lobby_override);
    lobby.check_protocols();
    const auto join = lobby.post(L"/join", {{"code", connection.code}, {"ticket", connection.ticket}});
    if (join.value("map", connection.map) != connection.map ||
        join.value("mode", connection.mode) != connection.mode ||
        join.value("weapon", connection.weapon) != connection.weapon) {
        throw std::runtime_error("Room changed while loading");
    }
    const auto address = join.at("address").get<std::string>();
    const auto port = join.at("port").get<int>();
    if (address.empty() || address.size() > 253 || address.find('\0') != address.npos ||
        port < 1 || port > 65535) {
        throw std::runtime_error("Invalid lobby game endpoint");
    }
    connection.token = parse_token(join.at("token").get<std::string>());
    av::net::UdpSocket sockets;
    connection.server = av::net::UdpSocket::resolve(address.c_str(), static_cast<std::uint16_t>(port));
    return connection;
}

OnlineSession::OnlineSession(RoomConnection connection, const std::filesystem::path& root)
    : connection_(std::move(connection)), rules_(av::net::network_movement_rules()),
      weapons_(av::sim::WeaponRules::load(root / "data/rulesets/upstream-weapons.json",
                                          root / "data/rulesets/upstream.json")),
      weapon_(weapons_.weapon(connection_.weapon)),
      active_slot_(DrillLoadoutRules::load(root / "data/rulesets/player-loadout.json")
                       .slot_for(connection_.weapon)),
      gun_(av::sim::equip_weapon(weapon_)),
      previous_gun_(gun_),
      client_(connection_.token, [this](auto state, const auto& input) {
          const bool aiming = connection_.mode == "duels" && !weapon_.levels.empty() &&
                              (input.buttons & av::net::aimButton) != 0;
          return av::net::predict_movement(state, input, rules_, connection_.terrain->collision,
                                           connection_.weapon, aiming ? weapon_.zoomMoveRatio : 1);
      })
{
    if (!connection_.local) socket_.emplace().bind(0);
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
    aim_spring_.step(static_cast<float>(elapsed));
    land_shake_.advance(static_cast<float>(elapsed));
    const auto bound = [&](const char* action, unsigned key) {
        return key && std::ranges::any_of(player.binds.at(action), [key](const auto& slot) {
            return slot == key;
        });
    };
    if (!active) {
        held_.reset();
        jump_ = click_ = reload_ = false;
        if (connection_.mode != "duels") ads_toggled_ = false;
    }
    for (const auto& edge : sample.edges) {
        if (!active || edge.key >= held_.size()) continue;
        const bool fresh_down = edge.down && !held_[edge.key];
        held_.set(edge.key, edge.down);
        if (edge.down) {
            jump_ |= bound("jump", edge.key);
            click_ |= bound("fire", edge.key);
            reload_ |= bound("reload", edge.key);
            if (fresh_down && connection_.mode == "duels" && player.ads_toggle &&
                !weapon_.levels.empty() && bound("ads", edge.key)) {
                ads_toggled_ = !ads_toggled_;
            }
        }
    }
    const auto pressed = [&](const char* action) {
        return std::ranges::any_of(player.binds.at(action), [&](const auto& slot) {
            const auto key = slot.template get<unsigned>();
            return key && key < held_.size() && held_[key];
        });
    };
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
    if (history_write_.valid() && history_write_.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        try {
            history_write_.get();
        } catch (const std::exception& error) {
            av::log(av::LogLevel::warning, std::string("Could not record Duel scene: ") + error.what());
        }
    }
    if (duel && duel->mapGeneration != recorded_map_generation_) {
        recorded_map_generation_ = duel->mapGeneration;
        recorded_round_ = 0;
    }
    if (!player.profile_directory.empty() && !preview() && !history_write_.valid() &&
        duel && duel->result.round > recorded_round_) {
        recorded_round_ = duel->result.round;
        const auto& room = connection_.token.room;
        history_write_ = std::async(std::launch::async,
            [directory = player.profile_directory, session = std::string(room.begin(), room.end()),
             generation = duel->mapGeneration, result = duel->result,
             slot = duel->slot, bot = connection_.bot] {
                const bool won = result.winner == slot + 1;
                const bool skipped = result.reason == av::net::DuelEnd::skipped;
                constexpr double tick_ms = av::sim::tick_seconds * 1000;
                std::optional<double> reaction, ttk;
                if (result.reaction[slot] != UINT16_MAX) reaction = result.reaction[slot] * tick_ms;
                if (won && result.reason == av::net::DuelEnd::elimination) ttk = result.duration * tick_ms;
                av::sim::DrillHistory(directory).append_duel(session, generation, result.round,
                                                           bot, won, skipped, reaction, ttk);
            });
    }
    if (staged_map_ && (!duel || duel->phase != av::net::DuelPhase::loading ||
                        duel->loadId != staged_map_->load_id)) {
        if (duel && duel->loadId == staged_map_->load_id && duel->map == staged_map_->name &&
            staged_map_->terrain) {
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
            gun_ = av::sim::equip_weapon(weapon_);
            previous_gun_ = gun_;
            previous_movement_ = self->movement;
            aim_spring_.reset();
            land_shake_.reset();
            last_spring_yaw_ = view_.yaw;
            last_spring_pitch_ = view_.pitch;
            ads_toggled_ = false;
            shot_effects_.clear();
            sight_tracker_.reset();
            enemy_visible_on_minimap_ = false;
            round_spawn_ = self->movement.position;
            round_start_tick_ = snapshot.tick;
            if (audio) audio->reset_equip();
            round_ = round;
        }
    }
    if (active) {
        view_.apply_look(sample, settings.yaw_per_count * player.sensitivity,
            settings.pitch_limit, av::sim::weapon_sensitivity(gun_, weapon_, player.ads, player.scope));
        aim_spring_.configure(connection_.weapon);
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
    crouch_held_ = pressed("crouch");
    walk_held_ = pressed("walk");
    if (crouch_held_) input.buttons |= static_cast<std::uint32_t>(MoveButton::crouch);
    if (walk_held_) input.buttons |= static_cast<std::uint32_t>(MoveButton::walk);
    if (!player.ads_toggle || reload_ || gun_.reloadEndTick != 0) ads_toggled_ = false;
    if (duel && (player.ads_toggle ? ads_toggled_ : pressed("ads"))) {
        input.buttons |= av::net::aimButton;
    }
    bool fired = false;
    for (int n = ticks_.advance(elapsed); n > 0; --n) {
        if (std::exchange(jump_, false)) input.buttons |= static_cast<std::uint32_t>(MoveButton::jump);
        if (std::exchange(reload_, false)) input.buttons |= av::net::reloadButton;
        const bool trigger = std::exchange(click_, false) || pressed("fire");
        input.shotCount = trigger && round_ &&
            (!duel || duel->phase == av::net::DuelPhase::fight) ? 1 : 0;
        previous_movement_ = client_.predicted().movement;
        previous_gun_ = gun_;
        av::net::ShotViews shot_views{displayed};
        const auto packet = client_.step(++tick_, input, &shot_views);
        if (!previous_movement_.grounded && client_.predicted().movement.grounded) {
            land_shake_.trigger(static_cast<float>(std::max(0.0, -previous_movement_.velocity.y)));
        }
        if (round_ && (!duel || duel->phase == av::net::DuelPhase::fight)) {
            auto state = client_.predicted().movement;
            state.view = {view_.yaw * radians, view_.pitch * radians};
            av::sim::WeaponInput weapon_input;
            av::sim::update_weapon_zoom(gun_, weapon_, (input.buttons & av::net::aimButton) != 0 ? 1 : 0);
            weapon_input.fire = input.shotCount != 0;
            weapon_input.reload = (input.buttons & av::net::reloadButton) != 0;
            weapon_input.limitedAmmo = duel.has_value();
            weapon_input.crouchHeld = (input.buttons & static_cast<std::uint32_t>(MoveButton::crouch)) != 0;
            const auto pose = rules_.interpolate(state, state, 1);
            if (const auto shot = av::sim::step_weapon(
                    gun_, weapon_, weapon_input, state, pose.eye, spread_)) {
                fired = true;
                ++shots_;
                // Predict map contacts only. D7 feeds confirmed actor hits and remote shots.
                const auto resolved = av::sim::resolve_weapon_shot(
                    connection_.terrain->projectiles, weapons_, weapon_, *shot, {});
                shot_effects_.add(resolved.pellets, state.view, seconds());
            }
            if (gun_.zoomLevel == 0) ads_toggled_ = false;
        }
        if (round_ && audio) {
            const auto& movement = client_.predicted().movement;
            audio->step(movement, rules_.interpolate(movement, movement, 1), weapon_, gun_, shots_);
        }
        input.buttons &= ~(static_cast<std::uint32_t>(MoveButton::jump) | av::net::reloadButton);
        if (auto& local = connection_.local) {
            const av::net::SendPacket receive = [&](auto, std::string_view reply) {
                client_.receive(reply, tick_);
            };
            if (!packet.empty()) local->rooms->receive(local_endpoint, packet, tick_, local_time, receive);
            (void)local->rooms->step(tick_, receive);
        } else if (!packet.empty()) {
            (void)socket_->send(connection_.server, packet);
        }
    }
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
    const double interp = std::clamp(a, 0.0, 1.0);
    const auto& cur_move = client_.predicted().movement;
    const av::sim::Vec3 vel{
        std::lerp(previous_movement_.velocity.x, cur_move.velocity.x, interp),
        std::lerp(previous_movement_.velocity.y, cur_move.velocity.y, interp),
        std::lerp(previous_movement_.velocity.z, cur_move.velocity.z, interp),
    };
    av::ViewmodelInput model;
    const double prev_sec = previous_gun_.tick * av::sim::tick_seconds;
    const double cur_sec = gun_.tick * av::sim::tick_seconds;
    model.seconds = model.equip_seconds = static_cast<float>(std::lerp(prev_sec, cur_sec, interp));
    model.ads = static_cast<float>(std::lerp(previous_gun_.adsAmount, gun_.adsAmount, interp));
    model.moving = av::vm::movement_alpha(static_cast<float>(std::hypot(vel.x, vel.z)),
        static_cast<float>(weapon_.runSpeed), crouch_held_, walk_held_,
        static_cast<float>(gun_.zoomLevel > 0 ? weapon_.zoomMoveRatio : 1.0));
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
    model.run_speed = static_cast<float>(weapon_.runSpeed);
    model.zoomable = !weapon_.levels.empty();
    model.is_melee = connection_.weapon == "melee";
    if (gun_.lastFireTick >= 0) {
        if (gun_.lastFireTick == gun_.tick && interp < 1.0 && previous_gun_.lastFireTick >= 0) {
            model.fire_seconds = static_cast<float>(
                (previous_gun_.tick - previous_gun_.lastFireTick + interp) * av::sim::tick_seconds);
            model.fire_tick = previous_gun_.lastFireTick;
        } else {
            model.fire_seconds = static_cast<float>(
                std::max(0.0, (gun_.tick - gun_.lastFireTick - 1 + interp) * av::sim::tick_seconds));
            model.fire_tick = gun_.lastFireTick;
        }
    }
    if (gun_.reloadEndTick) {
        model.reload_seconds = static_cast<float>(std::max(0.0, weapon_.reloadSeconds -
            (gun_.reloadEndTick - (gun_.tick - 1 + interp)) * av::sim::tick_seconds));
    }
    // Upstream hands the viewmodel -recoilYaw, matching the spring's yaw sign.
    model.recoil_yaw = static_cast<float>(
        -std::lerp(previous_gun_.shotRecoil.yaw, gun_.shotRecoil.yaw, interp) / radians);
    model.recoil_pitch = static_cast<float>(
        std::lerp(previous_gun_.shotRecoil.pitch, gun_.shotRecoil.pitch, interp) / radians);
    const auto& spray = gun_.zoomLevel > 0 ? gun_.zoom : gun_.hip;
    const auto& spread = spray.spread;
    const double progress = spread.duration > 0 ? 1.0 - spread.remaining / spread.duration : 1.0;
    model.firing_error = static_cast<float>(std::lerp(spread.start, spread.target, progress));
    return model;
}

SessionPresentation OnlineSession::presentation(
    const av::MapCamera& camera, const std::optional<av::net::RemoteView>& remote) const
{
    // D7 supplies slot switching and authoritative combat feedback through this payload.
    SessionPresentation out(weapon_, gun_, active_slot_);
    out.effects = &shot_effects_;
    auto& h = out.hud;
    h.map_id = map();
    h.player_x = camera.eye[0];
    h.player_z = camera.eye[2];
    h.player_yaw = camera.yaw;
    const auto& snapshot = client_.latest();
    if (const auto self = std::ranges::find(snapshot.players, client_.id(), &av::net::PlayerState::id);
        self != snapshot.players.end() && (snapshot.duel || self->weapon.health > 0)) {
        h.health = static_cast<int>(std::ceil(self->weapon.health / 100.0));
    }
    h.timer_seconds = snapshot.tick * av::sim::tick_seconds;
    if (snapshot.duel) {
        const auto& duel = *snapshot.duel;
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

std::string OnlineSession::status() const
{
    using av::net::DuelPhase;
    const auto& snapshot = client_.latest();
    const auto room = preview() ? std::string("Duel preview") : "Room " + connection_.code;
    if (!client_.snapshot_count()) return "Connecting | " + room;
    if (!snapshot.duel) return "PvP | " + room;
    const auto& duel = *snapshot.duel;
    if (duel.phase == DuelPhase::waiting) {
        return "Waiting for opponent | " + room;
    }
    if (duel.phase == DuelPhase::loading) return "Loading map | " + room;
    if (duel.phase == DuelPhase::paused) return "Paused | " + room;
    const auto you = duel.slot;
    const auto round = duel.sceneLimit > 0
        ? std::format("Scene {} / {} | {} - {}", duel.round, duel.sceneLimit,
                      duel.score[you], duel.score[1 - you])
        : std::format("Scene {} | {} - {}", duel.round, duel.score[you], duel.score[1 - you]);
    if (duel.phase == DuelPhase::complete) return "Match complete | " + room;
    if (duel.phase == DuelPhase::death || duel.phase == DuelPhase::result) {
        const auto& result = duel.result;
        const auto outcome = result.reason == av::net::DuelEnd::skipped ? "Round skipped" :
                             !result.winner ? "Round drawn" :
                             result.winner == you + 1 ? "Round won" : "Round lost";
        auto text = std::format("{} | {} | {:.0f} damage | {:.2f} s", outcome, round,
                                result.damage[you] / 100.0, result.duration * av::sim::tick_seconds);
        if (result.reaction[you] != UINT16_MAX) {
            text += std::format(" | {:.0f} ms reaction",
                                result.reaction[you] * av::sim::tick_seconds * 1000);
        }
        return text;
    }
    if (duel.phase == DuelPhase::freeze) {
        const auto seconds = (duel.deadline > snapshot.tick ? duel.deadline - snapshot.tick : 0) *
                             av::sim::tick_seconds;
        return std::format("Get ready | {} | {:.1f} s", round, seconds);
    }
    return round + " | " + room;
}

}
