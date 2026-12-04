#include "av/net/client.hpp"
#include "av/net/duels.hpp"
#include "script.hpp"
#include "simulated_link.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <numbers>
#include <stdexcept>

namespace av::netbot {
namespace {

using namespace net;
using Json = nlohmann::json;

Tag create_room(Rooms& rooms, std::string_view secret)
{
    const UdpEndpoint lobby{11, 7001};
    const auto nonce = random_tag();
    std::string response;
    const SendPacket receive = [&](UdpEndpoint, std::string_view packet) { response = packet; };
    rooms.admin(lobby, hello(Kind::adminHello, nonce), 0, receive);
    Reader reader(response);
    if (read_kind(reader) != Kind::adminChallenge) {
        throw std::runtime_error("Simulator lobby received no challenge");
    }
    const auto proof = read_challenge(reader);
    if (!proof || proof->nonce != nonce) {
        throw std::runtime_error("Simulator lobby received an invalid challenge");
    }
    rooms.admin(lobby, create_room_request(*proof, secret, "ascent", "duel"), 0, receive);
    reader = Reader(response);
    Tag replyNonce, room, signature;
    if (read_kind(reader) != Kind::roomCreated || !reader.get(replyNonce)
        || !reader.get(room) || !reader.get(signature) || !reader.rest.empty() || room == Tag{}
        || replyNonce != nonce || !same_tag(signature, mac(secret, response.substr(0, 36)))) {
        throw std::runtime_error("Simulator lobby did not create a room");
    }
    return room;
}

using Positions = std::array<sim::Vec3, roomCapacity>;

enum class Drift { none, ulp, offset };

Json run_case(int latencyMs, Drift drift, const std::shared_ptr<const MovementMap>& map,
              const sim::MovementRules& rules)
{
    constexpr std::uint64_t unixSeconds = 1000;
    constexpr Tick start = tickRate;
    constexpr Tick stop = start + movementTicks;
    constexpr Tick end = stop + 2 * tickRate;
    constexpr std::array<UdpEndpoint, 2> endpoints{{{10, 9000}, {10, 9001}}};
    const auto secret = random_secret();
    Rooms rooms(1, secret, [&](std::string_view, std::string_view) {
        return make_movement_simulation(map, rules);
    });
    const auto room = create_room(rooms, secret);
    std::array<bool, roomCapacity> offsetApplied{};
    auto make_client = [&](std::size_t player) {
        return Client(issue_token(secret, room, unixSeconds + 30),
            [&, player](PlayerState state, const sim::PlayerInput& input) {
                state = predict_movement(state, input, rules, map->collision);
                auto& p = state.movement.position;
                if (input.moveAxes != std::array<std::int8_t, 2>{}) {
                    if (drift == Drift::ulp) {
                        p.z = std::nextafter(p.z, std::numeric_limits<double>::infinity());
                    } else if (drift == Drift::offset && !offsetApplied[player]) {
                        p.z += 0.25;
                        offsetApplied[player] = true;
                    }
                }
                return state;
            });
    };
    std::array clients{make_client(0), make_client(1)};
    SimulatedLink link(latencyMs * 1000);
    Positions expected{};
    Tick converged = 0;
    double maxCorrection = 0;
    int interpolatedGaps = 0;
    auto position_error = [](sim::Vec3 a, sim::Vec3 b) {
        const auto d = a - b;
        return std::hypot(d.x, d.y, d.z);
    };
    for (Tick now = 0; now <= end; ++now) {
        const SendPacket serverSend = [&](UdpEndpoint to, std::string_view packet) {
            const auto player = static_cast<std::size_t>(to.port - endpoints.front().port);
            if (player >= endpoints.size() || to != endpoints[player]) {
                throw std::runtime_error("Server sent to an unknown endpoint");
            }
            link.send(now, player, false, packet);
        };
        const auto receive = [&](const Delivery& delivery) {
            auto& client = clients[delivery.player];
            if (delivery.toServer) {
                rooms.receive(endpoints[delivery.player], delivery.packet, now, unixSeconds,
                              serverSend);
                return;
            }
            const auto previous = client.latest();
            const auto corrections = client.correction_count();
            const auto predicted = client.predicted().movement.position;
            const auto shown = client.local_pose();
            client.receive(delivery.packet, now);
            if (client.correction_count() != corrections) {
                const auto after = client.local_pose();
                const auto& expectedPose = client.predicted().movement.position;
                if (position_error({after.x, after.y, after.z}, expectedPose) > 1e-12) {
                    throw std::runtime_error("A prediction correction did not snap the rendered pose");
                }
                maxCorrection = std::max(maxCorrection,
                    position_error(predicted, client.predicted().movement.position));
            }
            if (client.latest().tick <= previous.tick + 1) return;
            if (const auto view = client.remote_view(32768); view && view->time.fraction == 32768) {
                const auto older = std::ranges::find(previous.players, view->player.id,
                                                     &PlayerState::id);
                const auto newer = std::ranges::find(client.latest().players, view->player.id,
                                                     &PlayerState::id);
                const auto a = older->movement.position;
                const auto b = newer->movement.position;
                const auto gap = static_cast<double>(client.latest().tick - previous.tick);
                const auto interpolated = b - (b - a) * (0.5 / gap);
                const auto& p = view->player;
                if (view->time.tick != client.latest().tick - 1
                    || position_error({p.x, p.y, p.z}, interpolated) > 1e-12) {
                    throw std::runtime_error("Remote pose was not interpolated one tick back");
                }
                if (a != b) ++interpolatedGaps;
            }
        };
        link.deliver(now, receive);
        if (now == start) {
            for (std::size_t i = 0; i < clients.size(); ++i) {
                const auto initial = clients[i].predicted();
                if (initial.id == 0 || rooms.peer_count() != 2 || !initial.movement.grounded) {
                    throw std::runtime_error("Both clients must spawn grounded before movement");
                }
                auto expectedState = initial.movement;
                for (Tick elapsed = 0; elapsed < movementTicks + tickRate; ++elapsed) {
                    rules.step(expectedState, scripted_input(elapsed, static_cast<int>(i)),
                               map->collision, {rules.weapon_run_speed("vandal")});
                }
                if (position_error(expectedState.position, initial.movement.position) < 0.5) {
                    throw std::runtime_error("Script did not move across the map");
                }
                expected[i] = expectedState.position;
            }
        }
        for (std::size_t i = 0; i < clients.size(); ++i) {
            const auto elapsed = now >= start ? now - start : movementTicks;
            const auto packet = clients[i].step(now, scripted_input(elapsed, static_cast<int>(i)));
            if (!packet.empty()) link.send(now, i, true, packet);
        }
        link.deliver(now, receive);
        rooms.step(now, serverSend);
        link.deliver(now, receive);
        if (now < stop) continue;
        const bool matches = std::ranges::all_of(clients, [&](const Client& client) {
            for (std::size_t i = 0; i < clients.size(); ++i) {
                const auto p = std::ranges::find(client.latest().players, clients[i].id(),
                                                 &PlayerState::id);
                if (p == client.latest().players.end()
                    || position_error(p->movement.position, expected[i]) > 1e-10) return false;
            }
            return true;
        });
        if (!matches) converged = 0;
        else if (converged == 0) converged = now;
    }
    for (std::size_t i = 0; i < clients.size(); ++i) {
        const auto& client = clients[i];
        const auto shown = client.local_pose();
        if (client.status() != Client::Status::connected || client.snapshot_count() < movementTicks
            || position_error(client.predicted().movement.position, expected[i]) > 1e-10
            || position_error({shown.x, shown.y, shown.z}, expected[i]) > 1e-10
            || (client.correction_count() == 0) != (drift == Drift::none)) {
            throw std::runtime_error("Prediction did not converge at " + std::to_string(latencyMs)
                + " ms with drift " + std::to_string(static_cast<int>(drift))
                + ", client " + std::to_string(i)
                + ", corrections " + std::to_string(client.correction_count())
                + ", predicted error " + std::to_string(
                    position_error(client.predicted().movement.position, expected[i]))
                + ", shown error " + std::to_string(
                    position_error({shown.x, shown.y, shown.z}, expected[i])));
        }
    }
    if (converged == 0 || link.dropped == 0 || interpolatedGaps == 0
        || (drift == Drift::ulp && maxCorrection > 1e-8)) {
        throw std::runtime_error("Missing convergence, loss or bounded drift evidence");
    }
    return {
        {"oneWayLatencyMs", latencyMs},
        {"oneWayDelayTicks", link.delay()},
        {"configuredLossPercent", SimulatedLink::lossPercent},
        {"packetsSent", link.sent},
        {"packetsDropped", link.dropped},
        {"disconnects", 0},
        {"convergenceTicksAfterInputStopped", converged - stop},
        {"snapshotsDecoded", {clients[0].snapshot_count(), clients[1].snapshot_count()}},
        {"corrections", {clients[0].correction_count(), clients[1].correction_count()}},
        {"maxCorrectionMeters", maxCorrection},
        {"interpolatedGaps", interpolatedGaps},
        {"finalPositions", {
            {expected[0].x, expected[0].y, expected[0].z},
            {expected[1].x, expected[1].y, expected[1].z}}}
    };
}
enum class ViewClaim { displayed, tooOld, future };

std::uint64_t shoot_strafing_target(int oneWayMicros, RewindMode mode, ViewClaim claim)
{
    constexpr Tick setup = 110;
    constexpr Tick strafe = setup + 17;
    constexpr Tick fire = 220;
    constexpr int strafeSpeed = 16;
    constexpr std::uint16_t fraction = 32768;
    constexpr std::array<UdpEndpoint, 2> endpoints{{{10, 9000}, {10, 9001}}};
    const auto secret = random_secret();
    Rooms rooms(1, secret, make_placeholder_simulation, mode);
    const auto room = create_room(rooms, secret);
    std::array clients{Client(issue_token(secret, room, 1030), predict_placeholder_move),
                       Client(issue_token(secret, room, 1030), predict_placeholder_move)};
    SimulatedLink link(oneWayMicros);
    for (Tick now = 0; now < fire + maxMoveLead; ++now) {
        const SendPacket serverSend = [&](UdpEndpoint to, std::string_view packet) {
            link.send(now, to.port - endpoints.front().port, false, packet);
        };
        const auto receive = [&](const Delivery& delivery) {
            if (delivery.toServer) {
                rooms.receive(endpoints[delivery.player], delivery.packet, now, 1000, serverSend);
            } else {
                clients[delivery.player].receive(delivery.packet, now);
            }
        };
        link.deliver(now, receive);
        sim::PlayerInput shooter;
        ShotViews forgedViews{};
        if (now == fire) {
            const auto displayed = clients[0].remote_view(fraction);
            if (!displayed || displayed->time.fraction != fraction
                || displayed->player.x != 2040) {
                throw std::runtime_error("Shooter did not see a strafing target");
            }
            double aimY = displayed->player.y;
            if (claim != ViewClaim::displayed) {
                const Tick claimed = claim == ViewClaim::tooOld
                    ? displayed->time.tick - rewindTicks - 1 : clients[0].latest().tick + 1;
                aimY += (double(claimed) - double(displayed->time.tick)) * strafeSpeed;
                forgedViews[0] = displayed->time;
                forgedViews[0]->tick = claimed;
                if (claim == ViewClaim::tooOld) {
                    auto& view = *forgedViews[0];
                    view.previousSequence = view.snapshotSequence
                        - (clients[0].latest().tick - claimed);
                    view.snapshotSequence = view.previousSequence + 1;
                }
            }
            shooter.yaw = static_cast<std::uint16_t>(
                std::lround(std::atan2(aimY, displayed->player.x) * 65536 / (2 * std::numbers::pi)));
            shooter.shotCount = 1;
            shooter.shots[0].fraction = fraction;
        }
        sim::PlayerInput target;
        if (now >= strafe) {
            target.moveAxes[1] = strafeSpeed;
        } else if (now >= setup) {
            target.moveAxes[0] = 120;
        }
        const auto fired = clients[0].step(now, shooter,
            claim == ViewClaim::displayed ? nullptr : &forgedViews);
        const auto strafing = clients[1].step(now, target);
        if (!fired.empty()) link.send(now, 0, true, fired);
        if (!strafing.empty()) link.send(now, 1, true, strafing);
        link.deliver(now, receive);
        rooms.step(now, serverSend);
        link.deliver(now, receive);
    }
    return rooms.hit_count();
}

Json run_peek_case(int latencyMs, const sim::MovementRules& rules)
{
    const std::vector<sim::Triangle> collisionTriangles{
        {{{-20, 0, -20}, {-20, 0, 20}, {20, 0, -20}}},
        {{{-20, 0, 20}, {20, 0, 20}, {20, 0, -20}}},
        {{{0, 0, -20}, {0, 4, -20}, {0, 0, 0}}},
        {{{0, 4, -20}, {0, 4, 0}, {0, 0, 0}}},
    };
    std::vector<sim::ProjectileTriangle> projectileTriangles;
    projectileTriangles.reserve(collisionTriangles.size());
    for (const auto& tri : collisionTriangles) {
        projectileTriangles.push_back({tri, sim::ShotSurface::concrete});
    }
    MovementMap mutableMap{
        sim::CollisionWorld(collisionTriangles), {}, sim::ProjectileWorld(projectileTriangles)};
    mutableMap.spawns[0].position = {-3.0, 0.0, -1.5};
    mutableMap.spawns[0].grounded = true;
    mutableMap.spawns[1].position = {3.0, 0.0, -2.5};
    mutableMap.spawns[1].grounded = true;
    const auto map = std::make_shared<const MovementMap>(std::move(mutableMap));
    const auto secret = random_secret();
    Rooms rooms(1, secret, [&](std::string_view, std::string_view) {
        return make_movement_simulation(map, rules);
    });
    const auto room = create_room(rooms, secret);
    auto make_client = [&] {
        return Client(issue_token(secret, room, 1030), [&](PlayerState state, const sim::PlayerInput& input) {
            return predict_movement(state, input, rules, map->collision);
        });
    };
    std::array clients{make_client(), make_client()};
    constexpr std::array<UdpEndpoint, 2> endpoints{{{10, 9000}, {10, 9001}}};
    SimulatedLink link(latencyMs * 1000);

    // Connect both clients and place them at the corner test positions:
    // Holder (0) at (-3, 0, -1.5) looking past the wall at (3, 0, 2);
    // Peeker (1) starts behind the wall at (3, 0, -2.5) with yaw 0.
    constexpr Tick start = 2 * tickRate;
    const double holdYawRad = std::atan2(-6.0, -3.5);
    const auto holdYawUnits = static_cast<std::uint16_t>(
        std::lround(std::fmod(holdYawRad + 2 * std::numbers::pi, 2 * std::numbers::pi)
                    * 65536.0 / (2 * std::numbers::pi)));

    constexpr Tick wideOut = 120, wideHold = 20, wideBack = 120, settle = 80;
    constexpr Tick jiggleOut = 105, jiggleBack = 105;
    constexpr Tick jiggleStart = wideOut + wideHold + wideBack + settle;
    constexpr Tick totalPeekTicks = jiggleStart + 2 * (jiggleOut + jiggleBack + settle);

    auto peeker_input = [&](Tick elapsed) {
        sim::PlayerInput in;
        in.yaw = 0;
        if (elapsed < wideOut) in.moveAxes[0] = -127;
        else if (elapsed < wideOut + wideHold) {}
        else if (elapsed < wideOut + wideHold + wideBack) in.moveAxes[0] = 127;
        else if (elapsed < jiggleStart) {}
        else {
            const Tick j = elapsed - jiggleStart;
            const Tick cycle = jiggleOut + jiggleBack + settle;
            const Tick phase = j % cycle;
            if (phase < jiggleOut) in.moveAxes[0] = -127;
            else if (phase < jiggleOut + jiggleBack) in.moveAxes[0] = 127;
        }
        return in;
    };

    SightTracker tracker;
    std::optional<Tick> lastDirectSightTick;
    std::optional<sim::Vec3> prevPos;
    double maxJumpMeters = 0.0;
    int wideSightFrames = 0, jiggleSightFrames = 0, occludedFrames = 0;
    int markerMatchesSightFrames = 0, totalFrames = 0;

    for (Tick now = 0; now <= start + totalPeekTicks; ++now) {
        const SendPacket serverSend = [&](UdpEndpoint to, std::string_view packet) {
            link.send(now, to.port - endpoints.front().port, false, packet);
        };
        const auto receive = [&](const Delivery& delivery) {
            if (delivery.toServer) {
                rooms.receive(endpoints[delivery.player], delivery.packet, now, 1000, serverSend);
            } else {
                clients[delivery.player].receive(delivery.packet, now);
            }
        };
        link.deliver(now, receive);

        sim::PlayerInput holderIn;
        holderIn.yaw = holdYawUnits;
        sim::PlayerInput peekerIn;
        if (now >= start) peekerIn = peeker_input(now - start);

        const auto p0 = clients[0].step(now, holderIn);
        const auto p1 = clients[1].step(now, peekerIn);
        if (!p0.empty()) link.send(now, 0, true, p0);
        if (!p1.empty()) link.send(now, 1, true, p1);
        link.deliver(now, receive);
        rooms.step(now, serverSend);
        link.deliver(now, receive);

        if (now < start) continue;
        const auto view = clients[0].remote_view();
        if (!view) {
            throw std::runtime_error("Opponent disappeared from holder remote_view at "
                + std::to_string(latencyMs) + " ms");
        }
        const sim::Vec3 cur{view->player.x, view->player.y, view->player.z};
        if (prevPos) {
            const double jump = glm::length(cur - *prevPos);
            maxJumpMeters = std::max(maxJumpMeters, jump);
            if (jump > 0.05) {
                throw std::runtime_error("Opponent position jump exceeded 5 cm ("
                    + std::to_string(jump) + " m) at " + std::to_string(latencyMs) + " ms");
            }
        }
        prevPos = cur;

        sim::PlayerState viewer = clients[0].predicted().movement;
        viewer.view = {holdYawRad, 0.0};
        sim::PlayerState target;
        target.position = cur;
        target.crouchAmount = view->crouch;
        const Tick snapTick = clients[0].latest().tick;
        const bool directSight = duel_can_see(&map->projectiles, rules, viewer, target);
        if (directSight) lastDirectSightTick = snapTick;
        const bool expectedMarker = lastDirectSightTick
            && snapTick >= *lastDirectSightTick
            && snapTick - *lastDirectSightTick <= defaultSightConfig.lingerTicks;
        const bool actualMarker = tracker.update(snapTick, directSight);
        if (actualMarker != expectedMarker) {
            throw std::runtime_error("Minimap marker disagreed with shared LOS SightTracker");
        }
        ++markerMatchesSightFrames;
        ++totalFrames;
        if (directSight) {
            if (now - start < jiggleStart) ++wideSightFrames;
            else ++jiggleSightFrames;
        } else {
            ++occludedFrames;
        }
    }

    if (wideSightFrames == 0 || jiggleSightFrames == 0 || occludedFrames == 0
        || markerMatchesSightFrames != totalFrames) {
        throw std::runtime_error("Peek test failed to exercise both wide/jiggle LOS and occlusion at "
            + std::to_string(latencyMs) + " ms");
    }
    return {
        {"oneWayLatencyMs", latencyMs},
        {"frames", totalFrames},
        {"wideSightFrames", wideSightFrames},
        {"jiggleSightFrames", jiggleSightFrames},
        {"occludedFrames", occludedFrames},
        {"maxPositionJumpMeters", maxJumpMeters}
    };
}

} // namespace

int simulate(const char* reportPath)
{
    if (!reportPath && !std::getenv("AIMVAL_UPSTREAM")
        && !std::filesystem::is_directory(".upstream/open-aim")) {
        std::cout << "Set AIMVAL_UPSTREAM to the pinned openVaim clone for map simulation.\n";
        return 77;
    }
    auto cases = Json::array();
    auto rewind = Json::array();
    auto peeks = Json::array();
    const auto map = std::make_shared<const MovementMap>(load_map());
    const auto rules = network_movement_rules();
    for (const int latencyMs : {0, 40, 80, 150}) {
        auto result = run_case(latencyMs, Drift::none, map, rules);
        result["lastBitCorrection"] = run_case(latencyMs, Drift::ulp, map, rules);
        result["forcedCorrection"] = run_case(latencyMs, Drift::offset, map, rules);
        cases.push_back(std::move(result));
        peeks.push_back(run_peek_case(latencyMs, rules));
        const int leg = latencyMs * 500;
        const auto withRewind = shoot_strafing_target(leg, RewindMode::enabled, ViewClaim::displayed);
        const auto without = shoot_strafing_target(leg, RewindMode::disabled, ViewClaim::displayed);
        const auto old = shoot_strafing_target(leg, RewindMode::enabled, ViewClaim::tooOld);
        const auto future = shoot_strafing_target(leg, RewindMode::enabled, ViewClaim::future);
        if (withRewind != 1 || without != 0 || old != 0 || future != 0) {
            throw std::runtime_error("Unexpected rewind results at " + std::to_string(latencyMs)
                + " ms RTT: " + Json::array({withRewind, without, old, future}).dump());
        }
        rewind.push_back({{"roundTripLatencyMs", latencyMs}, {"hitsWithRewind", withRewind},
                          {"hitsWithoutRewind", without}, {"hitsWithOldView", old},
                          {"hitsWithFutureView", future}});
    }
    const auto overLimit =
        shoot_strafing_target(150'000, RewindMode::enabled, ViewClaim::displayed);
    if (overLimit != 0) throw std::runtime_error("Rewind exceeded 250 ms at 150 ms one-way");
    const auto report = Json{{"tickRate", tickRate}, {"cases", std::move(cases)},
        {"peeks", std::move(peeks)}, {"rewind", std::move(rewind)},
        {"hitsAt150MsOneWay", overLimit}}.dump(2);
    if (reportPath) {
        const std::filesystem::path path(reportPath);
        if (path.has_parent_path()) {
            std::filesystem::create_directories(path.parent_path());
        }
        std::ofstream output(path);
        if (!(output << report << '\n') || !(output.flush())) {
            throw std::runtime_error("Could not write network simulation results");
        }
    }
    std::cout << report << '\n';
    return 0;
}

} // namespace av::netbot
