#include "av/core/json.hpp"
#include "av/net/duel_bot.hpp"
#include "av/net/map_assets.hpp"
#include "../server/tick_scheduler.hpp"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

using namespace av;
using namespace av::net;
using Clock = std::chrono::steady_clock;

struct LobbyJoin {
    std::string host;
    std::uint16_t port;
    RoomToken token;
    std::string map;
};

std::optional<MovementMap> try_load_map(std::string_view mapName, std::string& lastWarnedMap)
{
    if (mapName.empty() || mapName == "empty") return std::nullopt;
    const auto assets = map_assets(mapName);
    if (!assets) return std::nullopt;
    const char* upstream = std::getenv("AIMVAL_UPSTREAM");
    const std::array<std::filesystem::path, 3> roots{
        upstream && *upstream ? std::filesystem::u8path(upstream) : std::filesystem::path{},
        std::filesystem::path(".upstream/open-aim"),
        std::filesystem::path("assets-local/server-maps"),
    };
    for (const auto& root : roots) {
        if (root.empty() || !std::filesystem::is_directory(root)) continue;
        try {
            return load_movement_map(root, *assets, true);
        } catch (...) {
        }
    }
    if (lastWarnedMap != mapName) {
        lastWarnedMap = std::string(mapName);
        std::cerr << "Warning: collision assets for '" << mapName
                  << "' not found; standalone bot running without wall occlusion.\n";
    }
    return std::nullopt;
}

LobbyJoin join_lobby(std::string_view code)
{
    constexpr std::string_view alphabet = "23456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghjklmnpqrstuvwxyz";
    if (code.size() != 6 || code.find_first_not_of(alphabet) != code.npos) {
        throw std::runtime_error("Invalid room code");
    }
    const auto* configured = std::getenv("AIMVAL_LOBBY_URL");
    std::string base = configured ? configured : "https://bambooz.dev/aimval/lobby";
    constexpr std::string_view urlChars =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:/-_";
    if ((!base.starts_with("https://") && !base.starts_with("http://127.0.0.1:"))
        || base.find_first_not_of(urlChars) != base.npos) {
        throw std::runtime_error("Invalid AIMVAL_LOBBY_URL");
    }
    if (base.ends_with('/')) base.pop_back();
    // Both URL and room code are constrained above before invoking the system curl.
    std::string authorization;
    if (const auto* headerFile = std::getenv("AIMVAL_LOBBY_HEADER_FILE")) {
        const std::string_view path(headerFile);
        constexpr std::string_view pathChars =
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.:/\\-_ ";
        if (path.empty() || path.find_first_not_of(pathChars) != path.npos) {
            throw std::runtime_error("Invalid AIMVAL_LOBBY_HEADER_FILE");
        }
        authorization = "--header \"@" + std::string(path) + "\" ";
    }
    const auto command = "curl -q --fail --silent --max-time 10 --max-filesize 4096 "
        + authorization +
        "--header \"Content-Type: application/json\" --data \"{\\\"code\\\":\\\""
        + std::string(code) + "\\\"}\" \"" + base + "/join\"";
#ifdef _WIN32
    const auto open = _popen;
    const auto close = _pclose;
#else
    const auto open = popen;
    const auto close = pclose;
#endif
    std::unique_ptr<FILE, decltype(close)> pipe(open(command.c_str(), "r"), close);
    if (!pipe) throw std::runtime_error("Could not start curl for lobby join");
    std::array<char, 4097> response;
    const auto size = std::fread(response.data(), 1, response.size(), pipe.get());
    if (close(pipe.release()) != 0 || size == response.size()) {
        throw std::runtime_error("Lobby join failed");
    }
    const auto json = nlohmann::json::parse(response.data(), response.data() + size, nullptr, false);
    if (!json.is_object() || !json.contains("address") || !json.contains("port")
        || !json.contains("token") || !json["address"].is_string()
        || !json["token"].is_string() || !json["port"].is_number_integer()) {
        throw std::runtime_error("Invalid lobby join response");
    }
    const auto port = json["port"].get<int>();
    const auto token = json["token"].get<std::string>();
    std::array<char, 56> raw;
    if (port < 1 || port > 65535 || token.size() != raw.size() * 2) {
        throw std::runtime_error("Invalid lobby game endpoint or token");
    }
    for (std::size_t i = 0; i < raw.size(); ++i) {
        unsigned byte = 0;
        const auto* begin = token.data() + 2 * i;
        const auto result = std::from_chars(begin, begin + 2, byte, 16);
        if (result.ec != std::errc{} || result.ptr != begin + 2) {
            throw std::runtime_error("Invalid lobby room token encoding");
        }
        raw[i] = static_cast<char>(byte);
    }
    Reader reader({raw.data(), raw.size()});
    std::string map;
    if (json.contains("map") && json["map"].is_string()) {
        map = json["map"].get<std::string>();
    }
    return {json["address"].get<std::string>(), static_cast<std::uint16_t>(port),
            *read_token(reader), std::move(map)};
}

int play(LobbyJoin join, DuelBot bot)
{
    Client client(join.token, [](PlayerState state, const sim::PlayerInput&) { return state; });
    UdpSocket socket;
    const auto server = UdpSocket::resolve(join.host.c_str(), join.port);
    socket.bind(0);
    av::server::TickScheduler<Clock> schedule(Clock::now());
    std::uint32_t resultRound = 0;
    std::optional<Tick> complete;
    std::string loadedMapName = join.map;
    std::string lastWarnedMap;
    std::optional<MovementMap> loadedMap = try_load_map(loadedMapName, lastWarnedMap);
    for (;;) {
        std::this_thread::sleep_until(schedule.deadline());
        const auto started = Clock::now();
        const auto now = schedule.tick();
        std::array<char, maxDatagram> buffer;
        UdpEndpoint sender{};
        for (int i = 0; i < 64; ++i) {
            const auto packet = socket.receive(buffer, sender);
            if (!packet) break;
            if (sender == server) client.receive(*packet, now);
        }
        if (const auto& duel = client.latest().duel) {
            if (duel->phase == DuelPhase::loading) {
                if (!duel->loadingMap.empty() && duel->loadingMap != loadedMapName) {
                    loadedMapName = duel->loadingMap;
                    loadedMap = try_load_map(loadedMapName, lastWarnedMap);
                }
                client.map_ready(duel->loadId);
            } else if (!duel->map.empty() && duel->map != loadedMapName) {
                loadedMapName = duel->map;
                loadedMap = try_load_map(loadedMapName, lastWarnedMap);
            }
            const auto& r = duel->result;
            if (r.round > resultRound) {
                resultRound = r.round;
                const auto line = nlohmann::json{{"round", r.round}, {"setup", r.setup},
                    {"winner", r.winner}, {"damageHundredths", r.damage}, {"durationTicks", r.duration},
                    {"reactionTicks", r.reaction}, {"score", duel->score}};
                std::cout << line.dump() << std::endl;
            }
            if (!complete && duel->phase == DuelPhase::complete) complete = now;
        }
        if (complete && now - *complete >= tickRate / 2) {
            const auto leave = client.leave();
            for (int i = 0; i < 3; ++i) static_cast<void>(socket.send(server, leave));
            return 0;
        }
        const sim::ProjectileWorld* world = loadedMap ? &loadedMap->projectiles : nullptr;
        const auto packet = client.step(now, bot.input(client, now, world));
        if (!packet.empty()) static_cast<void>(socket.send(server, packet));
        if (client.status() == Client::Status::timedOut) {
            throw std::runtime_error("Duel bot timed out");
        }
        schedule.finish(started, Clock::now());
    }
}

} // namespace

int main(int argc, char** argv)
{
    try {
        if ((argc != 5 && argc != 7) || std::string_view(argv[1]) != "--join"
            || std::string_view(argv[3]) != "--rank"
            || (argc == 7 && std::string_view(argv[5]) != "--seed")) {
            throw std::runtime_error("Usage: aimval_bot --join CODE --rank RANK [--seed N]");
        }
        std::uint32_t seed = std::random_device{}();
        if (argc == 7) {
            const std::string_view value(argv[6]);
            const auto result = std::from_chars(value.data(), value.data() + value.size(), seed);
            if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) {
                throw std::runtime_error("Invalid duel bot seed");
            }
        }
        auto profile = BotProfile::load("data/duels/bot-ranks.json", argv[4]);
        return play(join_lobby(argv[2]), DuelBot(profile, seed));
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
