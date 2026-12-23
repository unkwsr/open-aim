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

bool can_see(const Frame& frame, Vec3 origin, Vec3 target)
{
    return frame.projectiles.sight_clear(origin, target, frame.settings.minTargetDistance,
                                         ProjectileWorld::SightMode::bot)
        && (!frame.botSmokes || !smoke_blocks(origin, target, frame));
}

// Probe the torso only if the eye ray is blocked. Use the same exposed point for
// detection, aim and damage, including when just one side clears a corner.
std::optional<Vec3> visible_body(const Frame& frame, Vec3 origin)
{
    if (can_see(frame, origin, frame.chest)) return frame.chest;
    if (can_see(frame, origin, frame.waist)) return frame.waist;
    const auto delta = frame.chest - origin;
    const double range = std::hypot(delta.x, delta.z);
    if (range > 0.01) {
        const auto side = Vec3{delta.z, 0, -delta.x} * (0.19 / range);
        for (const auto& point : {frame.chest + side, frame.chest - side}) {
            if (can_see(frame, origin, point)) return point;
        }
    }
    return {};
}

}

int burst_length(const AimTuning& tuning, double distance)
{
    const double scale = distance < 10 ? 1.5 : distance > 30 ? 0.5 : 1.0;
    return std::clamp(static_cast<int>(std::lround(tuning.burst * scale)), 1, 12);
}

void track_aim(BotAim& aim, const AimTuning& tuning, Vec3 eye, Vec3 origin,
               std::int64_t tick, double facing, double pitch, double side)
{
    constexpr double turn = 2 * std::numbers::pi;
    const bool fresh = aim.acquired < 0;
    if (fresh || tick != aim.sampled + 1) {
        aim.history.assign(static_cast<std::size_t>(tuning.lagTicks + 1), eye);
        aim.cursor = 0;
        aim.velocity = {};
    }
    if (fresh) {
        aim.acquired = tick;
        aim.yaw = facing;
        aim.pitch = pitch;
        aim.fired = 0;
        // A fraction of acquisitions run past the target, then settle back.
        aim.bias = std::abs(side) < tuning.overshoot
            ? std::copysign(0.018 + 0.045 * tuning.overshoot, side) : 0;
    }
    aim.sampled = tick;
    const auto previous = aim.history[aim.cursor];
    aim.history[aim.cursor] = eye;
    aim.cursor = (aim.cursor + 1) % aim.history.size();
    const auto observed = aim.history[aim.cursor];
    auto velocity = (observed - previous) / tick_seconds;
    const double speed = glm::length(velocity);
    if (speed > 12) velocity *= 12 / speed;
    aim.velocity += (velocity - aim.velocity) * 0.22;
    const auto delta = observed + aim.velocity * (tuning.predictionMs / 1000) - origin;
    const double horizontal = std::hypot(delta.x, delta.z);
    const double ageMs = (tick - aim.acquired) * tick_seconds * 1000;
    const double bias = aim.bias * std::exp(-std::max(0.0, ageMs - tuning.smoothMs)
                                          / std::max(1.0, tuning.correctionMs));
    const double yawError = std::remainder(std::atan2(delta.x, delta.z) + bias - aim.yaw, turn);
    const double pitchError = std::atan2(delta.y, horizontal) - aim.pitch;
    const double ms = std::hypot(yawError, pitchError) < 0.05 ? tuning.correctionMs : tuning.smoothMs;
    const double gain = ms > 0 ? 1 - std::exp(-1000 * tick_seconds / ms) : 1;
    aim.yaw = std::remainder(aim.yaw + gain * yawError, turn);
    aim.pitch += gain * pitchError;
}

bool sight_clear(const Frame& frame, Vec3 origin, bool includeBody)
{
    return can_see(frame, origin, frame.eye) || (includeBody && visible_body(frame, origin).has_value());
}

namespace {

bool safe_step(const Frame& frame, Vec3 feet)
{
    const Vec3 center = feet + Vec3{0, 0.98, 0};
    return !frame.collision.overlaps_capsule(center, 0.32, 0.60)
        && frame.collision.floor_distance(feet + Vec3{0, 0.08, 0}, 0.20, 0.7) < 0.20
        && !frame.collision.in_kill_volume(feet);
}

// Stretch both legs of the reactive sidestep equally, including short steps
// that never reach cruise speed. Keep the stationary firing window unchanged.
constexpr double stepRamp = 0.065;

// Integrate a linear acceleration, cruise and braking profile. Counter-input
// shortens the braking phase while keeping the endpoint and speed cap intact.
double step_fraction(const SightReaction& r, double time)
{
    const double area = r.travel - (stepRamp + r.brake) * 0.5;
    if (time <= 0) return 0;
    if (time >= r.travel) return 1;
    if (time < stepRamp) return time * time / (2 * stepRamp * area);
    const double remaining = r.travel - time;
    if (remaining < r.brake) return 1 - remaining * remaining / (2 * r.brake * area);
    return (time - stepRamp * 0.5) / area;
}

void begin_reaction(Bot& bot, const Frame& frame)
{
    auto& r = bot.reaction;
    if (frame.tick < r.cooldown || r.start >= 0) return;
    const auto& config = *bot.combat;
    // Keep reaction decisions independent of the weapon and route random streams.
    auto rng = bot.rng.fork(bot.view.id * 7919u + static_cast<std::uint32_t>(frame.tick));
    // Default to crouch if neither direction is safe.
    r.start = config.crouchDelay < 0 ? std::max(frame.tick + 1, bot.stopTick)
                                     : frame.tick + ticks(config.crouchDelay);
    r.cooldown = r.start + ticks(0.75 + config.crouchHold);
    r.step = {};
    r.tagDelay = 0;
    if (rng.next() < 1 - config.strafeChance && (bot.view.crouch < 0.5 || config.strafeChance == 0)) return;
    const auto feet = bot.view.position + bot.view.offset;
    const auto delta = frame.eye - feet;
    const double length = std::hypot(delta.x, delta.z);
    if (length < 0.1) return;
    const auto side = Vec3{delta.z, 0, -delta.x} / length;
    const double distance = config.stepMeters > 0 ? config.stepMeters : rng.range({0.62, 0.90});
    const auto shift = side * distance * (rng.next() < 0.5 ? -1.0 : 1.0);
    for (const auto& step : {shift, -shift}) {
        const int probes = static_cast<int>(std::ceil(distance / 0.25));
        bool clear = true;
        for (int i = 1; i <= probes && clear; ++i)
            clear = safe_step(frame, feet + step * (static_cast<double>(i) / probes));
        if (!clear) continue;
        r.step = step;
        r.start = std::max(frame.tick + 1, bot.stopTick);
        r.brake = 0.21 - 0.16 * config.counterStrength;
        const double ramps = stepRamp + r.brake;
        r.travel = std::max(ramps, distance / 5.4 + ramps * 0.5);
        // This is the earliest allowed movement tick. Fire gates (including
        // reloads and recorded fire windows) can postpone the opening shot.
        r.awaitingShot = config.shootFirst;
        r.cooldown = config.shootFirst ? -1 : r.start + ticks(2 * r.travel / config.stepSpeed + 0.70);
        break;
    }
}

// Overlay the dip on the current authored pose. update_bot restores that pose
// before the next tick, so sight rays, hit zones and rendering see one height.
void crouch_overlay(Bot& bot, double phase, double depth)
{
    const double t = std::clamp(phase, 0.0, 1.0);
    bot.reaction.baseCrouch = bot.view.crouch;
    bot.view.crouch = std::max(bot.view.crouch, depth * t * t * (3 - 2 * t));
}

void apply_reaction(Bot& bot, const Frame& frame)
{
    auto& r = bot.reaction;
    r.moving = false;
    if (r.start < 0 || r.awaitingShot || frame.tick < r.start) return;
    const bool stepping = r.step != Vec3{};
    const double travel = r.travel / bot.combat->stepSpeed;
    constexpr double hold = 0.40;
    // Slow only the moving legs. Accumulate lost travel time so a hit or
    // recovery cannot snap the bot backwards or stretch its firing pause.
    double elapsed = (frame.tick - r.start) * tick_seconds;
    if (stepping) {
        elapsed -= r.tagDelay;
        const double previous = elapsed - tick_seconds;
        if (frame.tick > r.start && bot.tagType >= 0 && (previous < travel || previous >= travel + hold)) {
            const double delay = tick_seconds * (1 - bot.speedScale);
            r.tagDelay += delay;
            elapsed -= delay;
        }
    }
    const double duration = stepping ? 2 * travel + hold : 0.44 + bot.combat->crouchHold;
    if (elapsed >= duration || bot.replayAir || bot.cross.airborne || bot.path.airborne || bot.jumpStart >= 0
        || bot.cypherHoldTick == frame.tick || bot.cypherDazed || !bot.view.visible) {
        r.start = -1;
        return;
    }
    // Ease out, hold a firing window, then return to the authored position.
    if (stepping) {
        const double speed = bot.combat->stepSpeed;
        const double returning = elapsed - travel - hold;
        const double weight = elapsed < travel ? step_fraction(r, elapsed * speed)
            : 1 - step_fraction(r, returning * speed);
        const auto offset = r.step * weight;
        if (safe_step(frame, bot.view.position + bot.view.offset + offset)) {
            bot.view.offset += offset;
            r.moving = elapsed < travel || returning > 0;
            if (r.moving && bot.crouchTaps)
                crouch_tap(bot, returning > 0 ? returning : elapsed, travel);
            return;
        }
        r.step = {};
        r.start = frame.tick;
        return;
    }
    crouch_overlay(bot, std::min(elapsed, duration - elapsed) / 0.22, 1.0);
}

}

// One dip per leg, capped at 180 ms. A very short leg gets a shallower
// tap so a direction change cannot snap a full head height in a few ticks.
void crouch_tap(Bot& bot, double elapsed, double travel)
{
    if (travel <= 0 || elapsed <= 0 || elapsed >= travel) return;
    const double half = std::min(0.09, travel * 0.45);
    const double phase = 1 - std::abs(elapsed - 0.55 * travel) / half;
    if (phase > 0) crouch_overlay(bot, phase, 0.76 * std::min(1.0, half / 0.065));
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 46860-46950, 47007-47179) @f74986c
void update_shooter(Bot& bot, const ShooterBehavior& behavior, const Frame& frame)
{
    const auto& s = frame.settings;
    const auto* tuning = bot.combat && bot.combat->aiming ? &*bot.combat->aiming : nullptr;
    bot.exposedBody.reset();
    if (!bot.view.alive) {
        bot.readyTick = bot.seenTick = bot.resumeTick = bot.reloadTick = -1;
        bot.aim.acquired = -1;
        bot.stopTick = -1;
        bot.reaction = {};
        bot.peeked = false;
        bot.magazine = -1;
        bot.shooterPosition.reset();
        bot.shooterWeapon = {};
        bot.combatHold = false;
        return;
    }
    const auto& weapon = frame.weapons.weapon(bot.actor->body.weapon.value_or("vandal"));
    if (!weapon.canFire || !weapon.model) {
        return;
    }
    const bool reactive = bot.combat && bot.combat->reactive;
    if (reactive) apply_reaction(bot, frame);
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
        bot.aim.fired = 0;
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
    const bool inRange = glm::length(frame.eye - origin) <= behavior.maxRangeM;
    const bool headVisible = inRange && can_see(frame, origin, frame.eye);
    if (bot.combat && inRange && !headVisible) bot.exposedBody = visible_body(frame, origin);
    const auto target = bot.exposedBody.value_or(frame.eye);
    const auto delta = target - origin;
    const double distance = glm::length(delta);
    const bool sees = (headVisible || bot.exposedBody) && distance <= behavior.maxRangeM;
    if (sees) {
        if (bot.readyTick < 0 || frame.tick - bot.seenTick > s.sightGraceTicks) {
            const auto reaction = bot.peeked ? behavior.rePeekReaction.value_or(behavior.reaction)
                                             : behavior.reaction;
            if (bot.combat) {
                // Both clocks start on sight. Use the bot seed for repeatable variation.
                const auto delay = [&](double ms) {
                    return ms == 0 ? 0 : ticks(ms * bot.rng.range({0.0009, 0.0011}));
                };
                bot.readyTick = frame.tick + delay(bot.combat->reactionMs);
                bot.nextFireTick = std::max(bot.nextFireTick, bot.readyTick);
                bot.stopTick = frame.tick + delay(bot.combat->stopMs);
                if (reactive && !airborne && bot.view.visible && bot.cypherHoldTick != frame.tick)
                    begin_reaction(bot, frame);
                bot.combatHold = false;
            } else {
                bot.nextFireTick = bot.readyTick = frame.tick + ticks(bot.rng.range(reaction) * bot.reactScale);
            }
            bot.peeked = true;
        }
        if (tuning) {
            if (frame.tick - bot.seenTick > s.sightGraceTicks) bot.aim.acquired = -1;
            const double side = bot.aim.acquired < 0 ? 2 * bot.rng.next() - 1 : 0;
            track_aim(bot.aim, *tuning, target, origin, frame.tick, bot.view.yaw, bot.view.pitch, side);
        }
        bot.seenTick = frame.tick;
        bot.resumeTick = -1;
    } else if (bot.seenTick >= 0 && frame.tick - bot.seenTick > s.sightGraceTicks) {
        bot.aim.acquired = -1;
        if (bot.reaction.awaitingShot) bot.reaction = {};
        else if (bot.reaction.start >= frame.tick) bot.reaction.start = -1;
        bot.stopTick = bot.readyTick = bot.seenTick = -1;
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
    if (bot.combat && bot.combat->mobile && sees && bot.replayFire) {
        bot.combatHold = frame.tick >= bot.stopTick;
        if (!bot.combatHold || airborne || speed > s.stopEpsilon || movementError > 0) return;
    }
    auto& reaction = bot.reaction;
    if (reactive && !bot.combat->scripted && !reaction.awaitingShot &&
        reaction.start >= 0 && reaction.step != Vec3{} &&
        (frame.tick < reaction.start || reaction.moving || movementError > 0)) return;
    if (!sees || bot.readyTick < 0 || frame.tick < bot.nextFireTick || bot.reloadTick >= 0
        || !bot.replayFire) {
        return;
    }
    bool routed = false;
    bool strafe = false;
    for (const auto& entry : bot.actor->behaviors) {
        routed |= entry.as<PathBehavior>() || entry.as<CrossBehavior>()
               || entry.as<ReplayBehavior>();
        if (const auto* side = entry.as<StrafeBehavior>()) {
            strafe |= side->counterStrafe;
        }
    }
    if (!bot.combat && behavior.engage != "move") {
        if (!routed && strafe && (airborne || speed > s.strafeFireRatio * weapon.runSpeed)) {
            return;
        }
        if (routed) {
            bot.combatHold = true;
            if (airborne || movementError > 0) {
                return;
            }
        }
    }

    const auto interval = cadence ? ticks(1 / (zoom ? weapon.zoomFireRate : weapon.fireRate)) : 0;
    const auto recoil = tuning && cadence ? spray_recoil(spray) : ViewAngles{};
    double spread = movementError;
    if (cadence) {
        spread += firing_error(spray, fire, stance, zoom);
        ShotRandom fixed(0);
        begin_spray_shot(spray, fire, stance, interval * tick_seconds, tuning ? bot.shooterSpray : fixed);
    }
    const double zoneRoll = bot.rng.next();
    const HitZone zone = bot.exposedBody ? HitZone::body : bot.combat
        ? (zoneRoll < bot.combat->headShare ? HitZone::head : HitZone::body)
        : behavior.difficulty == "hard"
        ? (zoneRoll < s.zoneChance ? HitZone::head : HitZone::body)
        : (zoneRoll < 1 - s.zoneChance ? HitZone::body : HitZone::legs);
    constexpr double radians = std::numbers::pi / 180;
    const double radius = radians * behavior.aimErrorDeg * std::sqrt(bot.rng.next());
    const double angle = 2 * std::numbers::pi * bot.rng.next();
    double yaw = radius * std::cos(angle);
    double pitch = radius * std::sin(angle);
    bool onTarget = true;
    if (bot.combat) {
        // One decision per trigger pull, before weapon spread and movement dodge.
        onTarget = bot.rng.next() < bot.combat->accuracy;
        const double length = std::max(s.minTargetDistance, distance);
        const double offset = onTarget ? 0.35 : 1.35;
        yaw = offset * std::atan2(s.targetRadius, length) * std::cos(angle);
        pitch = offset * std::atan2(s.targetHalfHeight, length) * std::sin(angle);
    }
    if (tuning) {
        yaw += std::remainder(bot.aim.yaw - std::atan2(delta.x, delta.z), 2 * std::numbers::pi)
             + recoil.yaw * (1 - tuning->control);
        pitch += bot.aim.pitch - std::atan2(delta.y, std::hypot(delta.x, delta.z))
               + recoil.pitch * (1 - tuning->control);
    }
    int hits = 0;
    for (int pellet = 0; pellet < (cadence ? model.pellets : 1); ++pellet) {
        const double theta = 2 * std::numbers::pi * bot.rng.next();
        const double power = std::pow(bot.rng.next(), fire.spreadPower[stance]);
        const double error = radians * std::max(0.0, spread) * power;
        hits += onTarget && shot_hits(yaw + error * std::cos(theta), pitch + error * std::sin(theta),
                          distance, s);
    }
    const double aimYaw = std::atan2(-delta.x, -delta.z) + yaw;
    const double aimPitch = std::atan2(delta.y, std::hypot(delta.x, delta.z)) + pitch;
    const double horizontal = std::cos(aimPitch);
    bot.pendingShot = DrillEnemyShot{bot.view.id, hits > 0, zone,
        hits * weapon_damage(weapon, zone, distance), distance, 0, origin,
        {-std::sin(aimYaw) * horizontal, std::sin(aimPitch), -std::cos(aimYaw) * horizontal}};
    if (reaction.awaitingShot) {
        // Give the opening shot five ticks (~39 ms at 128 Hz) before pushing
        // off. A miss counts too. Keep the configured movement delay as a floor.
        reaction.awaitingShot = false;
        reaction.start = std::max(reaction.start, frame.tick + ticks(0.04));
        reaction.cooldown = reaction.start + ticks(2 * reaction.travel / bot.combat->stepSpeed + 0.70);
    }
    if (cadence && --bot.magazine <= 0) {
        bot.reloadTick = frame.tick + ticks(weapon.reloadSeconds);
    }
    bot.nextFireTick = frame.tick + (cadence ? interval
        : ticks(bot.rng.range(behavior.fireInterval.value_or(s.fireInterval))));
    if (tuning && cadence && ++bot.aim.fired >= burst_length(*tuning, distance)) {
        bot.aim.fired = 0;
        if (tuning->pauseMs > 0 && interval * tick_seconds < 0.25) {
            bot.nextFireTick += ticks(tuning->pauseMs * bot.rng.range({0.0009, 0.0011}));
        }
    }
}

}
