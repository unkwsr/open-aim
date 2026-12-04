#include "av/net/client.hpp"
#include "../server/tick_scheduler.hpp"
#include "script.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace av::netbot {

int simulate(const char* reportPath);

namespace {

using namespace net;
using Clock = std::chrono::steady_clock;

int number(std::string_view text, int minimum, int maximum)
{
    int value = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size()
        || value < minimum || value > maximum) {
        throw std::runtime_error("Invalid port or player script");
    }
    return value;
}

RoomToken load_token()
{
    const auto* env = std::getenv("AIMVAL_ROOM_TOKEN");
    constexpr std::size_t claimSize = 56;
    if (!env || std::string_view(env).size() != claimSize * 2) {
        throw std::runtime_error("Set AIMVAL_ROOM_TOKEN to a lobby room token");
    }
    std::array<char, claimSize> raw{};
    for (std::size_t i = 0; i < raw.size(); ++i) {
        unsigned value = 0;
        const auto* begin = env + i * 2;
        const auto result = std::from_chars(begin, begin + 2, value, 16);
        if (result.ec != std::errc{} || result.ptr != begin + 2) {
            throw std::runtime_error("Invalid room token encoding");
        }
        raw[i] = static_cast<char>(value);
    }
    Reader reader({raw.data(), raw.size()});
    return *read_token(reader);
}

int run(const char* host, std::uint16_t port, int script)
{
    const auto token = load_token();
    const auto map = load_map();
    const auto rules = network_movement_rules();
    Client client(token, [&](PlayerState state, const sim::PlayerInput& input) {
        return predict_movement(state, input, rules, map.collision);
    });
    const auto endpoint = UdpSocket::resolve(host, port);
    UdpSocket socket;
    socket.bind(0);
    server::TickScheduler<Clock> schedule(Clock::now());
    std::optional<Tick> joined;
    std::uint32_t ackedLoadId = 0;
    std::uint64_t seenPeer = 0;
    std::optional<sim::PlayerState> spawn;
    while (true) {
        std::this_thread::sleep_until(schedule.deadline());
        const auto start = Clock::now();
        const auto now = schedule.tick();
        std::array<char, maxDatagram> buffer{};
        UdpEndpoint sender{};
        for (int i = 0; i < 64; ++i) {
            const auto packet = socket.receive(buffer, sender);
            if (!packet) {
                break;
            }
            if (sender == endpoint) {
                client.receive(*packet, now);
            }
        }
        if (client.snapshot_count() > 0) {
            if (const auto& duel = client.latest().duel; duel && duel->phase == DuelPhase::loading
                && !duel->loadingMap.empty() && duel->loadId != ackedLoadId) {
                client.map_ready(duel->loadId);
                ackedLoadId = duel->loadId;
            }
        }
        if (!joined && client.snapshot_count() > 0) {
            const auto initial = std::ranges::find(client.latest().players, client.id(),
                                                   &PlayerState::id);
            if (initial != client.latest().players.end()) {
                spawn = initial->movement;
                joined = now;
                std::cout << "Joined as " << client.id() << std::endl;
            }
        }
        if (const auto remote = client.remote_view()) {
            seenPeer = remote->player.id;
        }
        const auto input = scripted_input(joined ? now - *joined : movementTicks, script);
        const auto packet = client.step(now, input);
        if (!packet.empty()) {
            static_cast<void>(socket.send(endpoint, packet));
        }
        if (client.status() == Client::Status::timedOut) {
            throw std::runtime_error("AimVal netbot timed out");
        }
        if (joined && now - *joined >= movementTicks + tickRate) {
            const auto leave = client.leave();
            for (int i = 0; i < 3; ++i) {
                static_cast<void>(socket.send(endpoint, leave));
            }
            std::cout << "Received " << client.snapshot_count() << " snapshots at tick "
                      << client.latest().tick << '\n';
            if (seenPeer != 0) {
                std::cout << "Saw peer " << seenPeer << '\n';
            }
            auto expected = *spawn;
            for (Tick elapsed = 0; elapsed < movementTicks + tickRate; ++elapsed) {
                rules.step(expected, scripted_input(elapsed, script), map.collision,
                           {rules.weapon_run_speed("vandal")});
            }
            const auto& initial = spawn->position;
            const auto& end = expected.position;
            std::cout << std::setprecision(17) << "Spawned at " << initial.x << ' '
                      << initial.y << ' ' << initial.z << '\n';
            std::cout << "Expected final " << end.x << ' ' << end.y << ' ' << end.z << '\n';
            for (const auto& player : client.latest().players) {
                if (player.id != 0) {
                    const auto& p = player.movement.position;
                    std::cout << player.id << ' ' << p.x << ' ' << p.y << ' ' << p.z << '\n';
                }
            }
            return 0;
        }
        schedule.finish(start, Clock::now());
    }
}

} // namespace

} // namespace av::netbot

int main(int argc, char** argv)
{
    using namespace av::netbot;
    try {
        if ((argc == 2 || argc == 3) && std::string_view(argv[1]) == "--simulate") {
            return simulate(argc == 3 ? argv[2] : nullptr);
        }
        if ((argc == 4 || argc == 5) && std::string_view(argv[1]) == "--join") {
            return run(argv[2], static_cast<std::uint16_t>(number(argv[3], 1, 65535)),
                       argc == 5 ? number(argv[4], 0, 1) : 0);
        }
        throw std::runtime_error(
            "Usage: aimval_netbot --join HOST PORT [0|1] | --simulate [REPORT.json]");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
