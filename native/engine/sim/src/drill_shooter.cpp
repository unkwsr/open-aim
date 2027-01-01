#include "drill_runtime.hpp"
#include "weapon_model.hpp"

#include <algorithm>
#include <numbers>
#include <glm/geometric.hpp>

namespace av::sim::drill_detail {
namespace {

std::int64_t ticks(double seconds)
{
    return std::max<std::int64_t>(1, std::llround(seconds / tick_seconds));
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 44958-44996, 46951-46958) @f74986c
bool shot_hits(double yaw, double pitch, double distance, const Settings& rules)
{
    const double length = std::max(rules.minTargetDistance, distance);
    const double x = yaw / std::atan2(rules.targetRadius, length);
    const double y = pitch / std::atan2(rules.targetHalfHeight, length);
    return x * x + y * y <= 1;
}

bool can_see(const Frame& frame, Vec3 origin, Vec3 delta, double distance)
{
    const double limit = distance - frame.settings.minTargetDistance;
    if (limit <= 0) {
        return true;
    }
    const auto walls = frame.projectiles.crossings(origin, delta / distance, limit);
    return std::ranges::none_of(walls, [](const SurfaceCrossing& crossing) {
        return crossing.surface != ShotSurface::ignored && crossing.surface != ShotSurface::free;
    }) && (!frame.botSmokes || !smoke_blocks(origin, origin + delta, frame));
}

}

bool sight_clear(const Frame& frame, Vec3 origin)
{
    const auto delta = frame.eye - origin;
    return can_see(frame, origin, delta, glm::length(delta));
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 46860-46950, 47007-47179) @f74986c
void update_shooter(Bot& bot, const ShooterBehavior& behavior, const Frame& frame)
{
    const auto& s = frame.settings;
    if (!bot.view.alive) {
        bot.readyTick = bot.seenTick = bot.resumeTick = bot.reloadTick = -1;
        bot.magazine = -1;
        bot.shooterPosition.reset();
        bot.shooterWeapon = {};
        bot.combatHold = false;
        bot.stopShots = 0;
        bot.stopMoveUntil = -1;
        return;
    }
    const auto& weapon = frame.weapons.weapon(bot.actor->body.weapon.value_or("vandal"));
    if (!weapon.canFire || !weapon.model) {
        return;
    }
    const auto position = bot.view.position + bot.view.offset;
    Vec3 velocity = (position - bot.shooterPosition.value_or(position)) / tick_seconds;
    velocity.y = 0;
    bot.shooterPosition = position;
    const bool cadence = behavior.cadence == "weapon";
    const bool zoom = !weapon.levels.empty()
        && (bot.actor->body.weaponPose == "ads" || weapon.levels.front().scoped);
    if (bot.magazine < 0) {
        bot.magazine = weapon.magazineSize;
        bot.shooterWeapon = equip_weapon(weapon);
        bot.shooterWeapon.zoomLevel = zoom ? 1 : 0;
    }
    if (bot.reloadTick >= 0 && frame.tick >= bot.reloadTick) {
        bot.magazine = weapon.magazineSize;
        bot.reloadTick = -1;
    }
    const auto& model = *weapon.model;
    const auto& fire = zoom && model.zoom ? *model.zoom : model.hip;
    auto& spray = zoom && model.zoom ? bot.shooterWeapon.zoom : bot.shooterWeapon.hip;
    const double speed = glm::length(velocity);
    const bool airborne = bot.path.airborne || bot.cross.airborne || bot.replayAir
                      || bot.jumpStart >= 0;
    const bool crouch = bot.view.crouch > 0.5 || bot.actor->body.motion == "crouch"
                     || bot.actor->body.motion == "crouchWalk";
    PlayerState motion;
    motion.velocity = velocity;
    motion.grounded = !airborne;
    motion.crouchAmount = crouch ? 1 : 0;
    WeaponInput weaponInput;
    weaponInput.crouchHeld = crouch;
    (void)step_weapon(bot.shooterWeapon, weapon, weaponInput, motion, {}, bot.shooterSpray);
    const unsigned stance = bot.shooterWeapon.stance;
    const double movementError = bot.shooterWeapon.movementError;
    const double eye = s.eyeStand - (s.eyeStand - s.eyeCrouch) * bot.view.crouch;
    const Vec3 origin = position + Vec3{0, eye, 0};
    const auto delta = frame.eye - origin;
    const double distance = glm::length(delta);
    const bool sees = distance <= behavior.maxRangeM && can_see(frame, origin, delta, distance);
    if (sees) {
        if (bot.readyTick < 0 || frame.tick - bot.seenTick > s.sightGraceTicks) {
            const auto reaction = bot.peeked ? behavior.rePeekReaction.value_or(behavior.reaction)
                                             : behavior.reaction;
            bot.nextFireTick = bot.readyTick = frame.tick + ticks(bot.rng.range(reaction) * bot.reactScale);
            bot.peeked = true;
        }
        bot.seenTick = frame.tick;
        bot.resumeTick = -1;
    } else if (bot.seenTick >= 0 && frame.tick - bot.seenTick > s.sightGraceTicks) {
        bot.readyTick = bot.seenTick = -1;
        if (bot.combatHold) {
            bot.resumeTick = frame.tick + ticks(bot.rng.range(
                behavior.resumeDelay.value_or(s.resumeDelay)));
        }
        return;
    }
    if (bot.resumeTick >= 0 && frame.tick >= bot.resumeTick) {
        bot.resumeTick = -1;
        bot.combatHold = false;
    }
    if (!sees || bot.readyTick < 0 || frame.tick < bot.nextFireTick || bot.reloadTick >= 0
        || !bot.replayFire) {
        return;
    }
    bool routed = false;
    bool crossing = false;
    for (const auto& entry : bot.actor->behaviors) {
        routed |= entry.as<PathBehavior>() || entry.as<CrossBehavior>()
               || entry.as<ReplayBehavior>();
        crossing |= entry.as<PathBehavior>() || entry.as<CrossBehavior>();
    }
    if (behavior.engage != "move") {
        auto& route = bot.actor->behaviors.end() != std::ranges::find_if(bot.actor->behaviors,
            [](const Behavior& entry) { return entry.as<CrossBehavior>() != nullptr; }) ? bot.cross : bot.path;
        if (route.peekApproaching) return;
        if (route.peekFight) {
            using Fight = RouteState::PeekFight;
            if (frame.elapsed >= route.peekFight->until
                || (route.peekFight->phase != Fight::first && route.peekFight->phase != Fight::burst)) return;
        } else if (crossing && frame.tick < bot.stopMoveUntil) {
            bot.combatHold = false;
            return;
        }
        if (routed) {
            bot.combatHold = true;
        }
        // Fire during the stop between strafes, never while braking or accelerating.
        if (airborne || speed > 0.1 || movementError > 0) {
            return;
        }
    }

    const auto interval = cadence ? ticks(1 / (zoom ? weapon.zoomFireRate : weapon.fireRate)) : 0;
    double spread = movementError;
    if (cadence) {
        spread += firing_error(spray, fire, stance, zoom);
        ShotRandom fixed(0);
        begin_spray_shot(spray, fire, stance, interval * tick_seconds, fixed);
    }
    const double zoneRoll = bot.rng.next();
    const HitZone zone = behavior.difficulty == "hard"
        ? (zoneRoll < s.zoneChance ? HitZone::head : HitZone::body)
        : (zoneRoll < 1 - s.zoneChance ? HitZone::body : HitZone::legs);
    constexpr double radians = std::numbers::pi / 180;
    const double radius = radians * behavior.aimErrorDeg * std::sqrt(bot.rng.next());
    const double angle = 2 * std::numbers::pi * bot.rng.next();
    const double yaw = radius * std::cos(angle);
    const double pitch = radius * std::sin(angle);
    int hits = 0;
    for (int pellet = 0; pellet < (cadence ? model.pellets : 1); ++pellet) {
        const double theta = 2 * std::numbers::pi * bot.rng.next();
        const double power = std::pow(bot.rng.next(), fire.spreadPower[stance]);
        const double error = radians * std::max(0.0, spread) * power;
        hits += shot_hits(yaw + error * std::cos(theta), pitch + error * std::sin(theta),
                          distance, s);
    }
    const double aimYaw = std::atan2(-delta.x, -delta.z) + yaw;
    const double aimPitch = std::atan2(delta.y, std::hypot(delta.x, delta.z)) + pitch;
    const double horizontal = std::cos(aimPitch);
    bot.pendingShot = DrillEnemyShot{bot.view.id, hits > 0, zone,
        hits * weapon_damage(weapon, zone, distance), distance, 0, origin,
        {-std::sin(aimYaw) * horizontal, std::sin(aimPitch), -std::cos(aimYaw) * horizontal}};
    if (cadence && --bot.magazine <= 0) {
        bot.reloadTick = frame.tick + ticks(weapon.reloadSeconds);
    }
    bot.nextFireTick = frame.tick + (cadence ? interval
        : ticks(bot.rng.range(behavior.fireInterval.value_or(s.fireInterval))));
    auto& peek = bot.cross.peekFight ? bot.cross.peekFight : bot.path.peekFight;
    if (peek && behavior.engage != "move") {
        ++peek->shots;
        bot.combatHold = false;
    } else if (crossing && behavior.engage != "move" && ++bot.stopShots >= 3) {
        bot.stopShots = 0;
        bot.stopMoveUntil = frame.tick + ticks(bot.rng.range({0.3, 0.65}));
        bot.combatHold = false;
    }
}

}
