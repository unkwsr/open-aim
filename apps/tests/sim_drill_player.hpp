#pragma once

#include "sim_drill_fixture.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <glm/geometric.hpp>

namespace av::sim::test {

// A deterministic player for the corpus run. It looks for a bot with a clear line to its eye,
// aims at the chest, taps the trigger once it is standing still, and otherwise walks toward
// the nearest live bot, evading when it stops making progress.
class ScriptedPlayer {
public:
    ScriptedPlayer(const DrillBodies& bodies, const ProjectileWorld& world, ViewAngles opening,
                   bool movable, bool holdFire, bool scoped)
        : bodies_(bodies), world_(world), opening_(opening), movable_(movable),
          holdFire_(holdFire), scoped_(scoped)
    {
    }

    struct Observation {
        bool clear = false;      // A live bot had an unobstructed line to the eye this tick.
        std::size_t alive = 0;   // Live visible bots this tick.
        double closest = std::numeric_limits<double>::infinity(); // Eye to nearest live bot.
    };

    DrillInput next(const DrillRound& round)
    {
        DrillInput input;
        observation_ = {};
        const auto eye = round.pose().eye;
        const auto& player = round.player();
        input.movement.view = player.view;
        const auto shots = round.result().shots;
        if (shots != shots_) {
            shots_ = shots;
            lastShot_ = static_cast<std::int64_t>(round.tick());
            ++burst_;
        }
        double closest = std::numeric_limits<double>::infinity();
        std::optional<ViewAngles> aim;
        std::optional<Vec3> seek;
        double seekDistance = closest;
        for (const auto& bot : round.bots()) {
            if (!bot.alive || !bot.visible) {
                continue;
            }
            ++observation_.alive;
            const Vec3 position = bot.position + bot.offset;
            observation_.closest = std::min(observation_.closest, glm::length(position - eye));
            const auto flat = Vec3{position.x - eye.x, 0, position.z - eye.z};
            if (const double d = glm::dot(flat, flat); d < seekDistance) {
                seekDistance = d;
                seek = position;
            }
            const double distance = glm::dot(position - eye, position - eye);
            if (distance >= closest) {
                continue;
            }
            DrillBodies::Shapes buffer;
            const auto shapes = bodies_.place(
                *bot.body, {position, bot.yaw, bot.scale, bot.crouch}, buffer);
            auto zone = std::ranges::find(shapes, HitZone::body, &HitShape::zone);
            if (zone == shapes.end()) {
                zone = std::ranges::find(shapes, HitZone::head, &HitShape::zone);
            }
            const auto target = zone->center - eye;
            const double length = glm::length(target);
            if (length <= 0) {
                continue;
            }
            const auto crossings = world_.crossings(eye, target / length, length);
            if (std::ranges::any_of(crossings, [](const SurfaceCrossing& hit) {
                    return hit.surface != ShotSurface::ignored && hit.surface != ShotSurface::free;
                })) {
                continue;
            }
            closest = distance;
            aim = ViewAngles{std::atan2(-target.x, -target.z),
                             std::atan2(target.y, std::hypot(target.x, target.z))};
        }
        const auto tick = static_cast<std::int64_t>(round.tick());
        const double speed = std::hypot(player.velocity.x, player.velocity.z);
        if (aim) {
            observation_.clear = true;
            input.movement.view = *aim;
            if (scoped_) {
                input.zoom = 1;
            }
            const std::int64_t gap = tick - lastShot_;
            if (burst_ >= (holdFire_ ? 3 : 1) && gap >= 24) {
                burst_ = 0;
            }
            input.fire = speed < 0.3 && burst_ < (holdFire_ ? 3 : 1) && gap >= 2;
        } else if (movable_) {
            steer(input, tick, player, eye, seek);
        } else {
            input.movement.view = opening_;
        }
        return input;
    }

    [[nodiscard]] const Observation& observation() const { return observation_; }

private:
    void steer(DrillInput& input, std::int64_t tick, const PlayerState& player, Vec3 eye,
               const std::optional<Vec3>& seek)
    {
        // Eight second blocks: a sweep from the authored start, then a walk toward the nearest
        // bot that falls back to a side step when the player stops making progress.
        const bool walk = seek && (tick / (8 * tick_rate)) % 2 == 1;
        if (!walk) {
            input.movement.view = opening_;
            const auto phase = tick / (2 * tick_rate) % 4;
            input.movement.strafe = phase == 1 ? 1 : phase == 3 ? -1 : 0;
            input.movement.forward = phase == 2 ? -1 : 1;
            return;
        }
        if (tick % 64 == 0) {
            const auto moved = player.position - checkpoint_;
            if (std::hypot(moved.x, moved.z) < 0.5) {
                evadeUntil_ = tick + 48;
                evadeSide_ = -evadeSide_;
            }
            checkpoint_ = player.position;
        }
        const auto delta = *seek - eye;
        input.movement.view = {std::atan2(-delta.x, -delta.z), 0};
        input.movement.forward = 1;
        if (tick < evadeUntil_) {
            input.movement.strafe = evadeSide_;
            input.movement.jump = tick % 24 == 0;
        }
    }

    const DrillBodies& bodies_;
    const ProjectileWorld& world_;
    ViewAngles opening_;
    bool movable_, holdFire_, scoped_;
    Observation observation_;
    std::uint64_t shots_ = 0;
    std::int64_t lastShot_ = -1000;
    int burst_ = 0;
    Vec3 checkpoint_{};
    std::int64_t evadeUntil_ = -1;
    int evadeSide_ = 1;
};

}
