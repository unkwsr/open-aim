#include "av/sim/movement.hpp"
#include "movement_math.hpp"

#include <algorithm>
#include <limits>

namespace av::sim {

namespace {

using movement_math::length;
using movement_math::mix;
using movement_math::pi;

// port: app/site/local/jett-glide.mjs (stepGlideVelocity) @f74986c
// Runs after gravity inside the movement step, then air acceleration is skipped.
void glide_velocity(PlayerState& player, const MovementInput& input, double runSpeed,
                    const GlideForce& glide)
{
    if (!glide.active) {
        return;
    }
    const double speed = std::min(glide.baseSpeed, std::max(0.0, runSpeed) * glide.maxSpeedRatio);
    const double length = std::hypot(input.strafe, input.forward);
    double wishX = 0;
    double wishZ = 0;
    if (length > 0) {
        const double right = input.strafe / length;
        const double forward = input.forward / length;
        wishX = (std::cos(input.view.yaw) * right - std::sin(input.view.yaw) * forward) * speed;
        wishZ = (-std::sin(input.view.yaw) * right - std::cos(input.view.yaw) * forward) * speed;
    }
    const double wishY = std::max(player.velocity.y, glide.maxDownwardSpeed);
    double fx = (wishX - player.velocity.x) * glide.response;
    double fy = (wishY - player.velocity.y) * glide.response;
    double fz = (wishZ - player.velocity.z) * glide.response;
    const double magnitude = std::hypot(fx, fy, fz);
    if (magnitude > glide.maxAcceleration) {
        const double scale = glide.maxAcceleration / magnitude;
        fx *= scale;
        fy *= scale;
        fz *= scale;
    }
    const double factor = std::min(tick_seconds, 1 / glide.response);
    player.velocity.x += fx * factor;
    player.velocity.y += fy * factor;
    player.velocity.z += fz * factor;
}

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6240-6246) @f74986c
double MovementRules::speed_cap(const Mode& mode, double multiplier,
                                const MovementModifiers& modifiers) const
{
    const double friction = base_.friction * mode.friction * modifiers.frictionMultiplier;
    const double terminal = friction > 0
        ? (base_.accel * mode.accel * modifiers.accelMultiplier) / friction
        : std::numeric_limits<double>::infinity();
    return multiplier * std::min(base_.maxSpeed * mode.maxSpeed, terminal);
}

// player-hit-slow-v1 (port: BiMsX6Xn.js df, SM, Jg and A5). Upstream slows the player when
// a bot's shot lands; the native engine had only the bot half.
double MovementRules::hit_slow_scale(const PlayerState& player) const
{
    if (player.hitSlowType < 0 || player.hitSlowType >= static_cast<int>(hitSlow_.size())) {
        return 1;
    }
    const auto& slow = hitSlow_[player.hitSlowType];
    return curve(slow.curve, std::clamp(player.hitSlowTime / slow.duration, 0.0, 1.0));
}

void MovementRules::hit_slow(PlayerState& player, int type, unsigned stance) const
{
    if (type < 0 || type >= static_cast<int>(hitSlow_.size())) {
        return;
    }
    const bool running = player.hitSlowType >= 0
        && player.hitSlowTime < hitSlow_[player.hitSlowType].duration;
    if (running) {
        if (hit_slow_scale(player) <= curve(hitSlow_[type].curve, 0)) {
            return;
        }
    } else {
        player.hitSlowStance = stance;
        player.hitSlowSpeed = length(player.velocity.x, player.velocity.z);
    }
    player.hitSlowType = type;
    player.hitSlowTime = 0;
    player.hitSlowAirDrag = false;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6247-6269) @f74986c
void MovementRules::ground_velocity(PlayerState& player, Vec3 wish, bool moving,
                                     const Mode& mode, double multiplier, bool crouch,
                                     double hitScale, double hitBrake,
                                     const MovementModifiers& modifiers) const
{
    double accel = mode.accel;
    if (!crouch && player.crouchAmount > 0) {
        accel -= (accel - crouch_.accel) * player.crouchAmount;
    }
    accel = base_.accel * accel * multiplier * modifiers.accelMultiplier;
    const double friction = base_.friction * mode.friction * modifiers.frictionMultiplier;
    const double minFriction = base_.frictionMin * mode.frictionMin * multiplier;
    const double braking = moving ? 0 : base_.braking * mode.braking * multiplier * modifiers.brakingMultiplier;
    const double floor = moving && !minFrictionWhileMoving_ ? 0.0 : minFriction;
    const double speed = length(player.velocity.x, player.velocity.z);
    const double drag = std::max(friction * speed, floor);
    const double slowed = std::max(0.0, speed - (drag + braking) * tick_seconds);
    double x = 0;
    double z = 0;
    if (speed * speed >= 1e-12) {
        x = (player.velocity.x / speed) * slowed;
        z = (player.velocity.z / speed) * slowed;
    }
    if (moving) {
        x += wish.x * accel * tick_seconds;
        z += wish.z * accel * tick_seconds;
    }
    const double nextSpeed = length(x, z);
    // tag-cap-only-v1: a hit lowers the top speed, never the acceleration.
    const double excess = nextSpeed - speed_cap(mode, multiplier * hitScale, modifiers);
    if (excess > 0) {
        const double decay = modifiers.aboveMaxDecayOverride.value_or(aboveMaxDecay_) * hitBrake;
        const double keep = modifiers.hardSpeedCap
            ? nextSpeed - excess
            : std::max(0.0, nextSpeed - std::min(decay * tick_seconds, excess));
        x *= keep / nextSpeed;
        z *= keep / nextSpeed;
    }
    player.velocity.x = x;
    player.velocity.z = z;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6270-6306) @f74986c
void MovementRules::air_velocity(PlayerState& player, Vec3 wish, bool moving, bool diagonal,
                                  double multiplier, const MovementModifiers& modifiers) const
{
    const double accel = base_.accel * air_.accel * multiplier * modifiers.accelMultiplier;
    double x = player.velocity.x;
    double z = player.velocity.z;
    const double speed = length(x, z);
    if (moving) {
        const double control = speed < boostThreshold_
            ? std::min(1.0, boostMultiplier_ * airControl_) : airControl_;
        double gain = std::min(accel, accel * control) * tick_seconds;
        double dirX = 0;
        double dirZ = 0;
        if (speed * speed >= 1e-12) {
            dirX = x / speed;
            dirZ = z / speed;
        }
        const double cosine = std::clamp(wish.x * dirX + wish.z * dirZ, -1.0, 1.0);
        if (cosine <= counterSteerCos_) {
            gain *= counterSteerMult_;
        }
        if (diagonal && speed > airSpeedLimit_ && cosine < diagonalAngleCos_ && cosine > 0) {
            wish.x -= dirX * cosine;
            wish.z -= dirZ * cosine;
            const double perpendicular = length(wish.x, wish.z);
            if (perpendicular * perpendicular > 1e-8) {
                wish.x /= perpendicular;
                wish.z /= perpendicular;
            }
        }
        const double projected = x * wish.x + z * wish.z;
        if (projected + gain > airSpeedLimit_) {
            gain = std::max(airSpeedLimit_ - projected, 0.0);
        }
        x += wish.x * gain;
        z += wish.z * gain;
    }
    const double nextSpeed = length(x, z);
    const double excess = nextSpeed - speed_cap(air_, multiplier, modifiers);
    if (excess > 0) {
        const double decay = modifiers.aboveMaxDecayOverride.value_or(aboveMaxDecay_);
        const double keep = modifiers.hardSpeedCap
            ? nextSpeed - excess
            : std::max(0.0, nextSpeed - std::min(decay * tick_seconds, excess));
        x *= keep / nextSpeed;
        z *= keep / nextSpeed;
    }
    player.velocity.x = x;
    player.velocity.z = z;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6527-6573) @f74986c
ViewAngles MovementRules::mouse_look(ViewAngles view, double dx, double dy,
                                     double sensitivity) const
{
    const double scale = sensitivity * degreesPerCount_ * pi / 180;
    return {view.yaw - dx * scale, std::clamp(view.pitch - dy * scale, -pitchLimit_, pitchLimit_)};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6576-6604, 6703-6820) @f74986c
void MovementRules::step(PlayerState& player, const MovementInput& input, const CollisionWorld& world,
                          MovementModifiers modifiers) const
{
    player.view = input.view;
    const double crouchDelta = tick_seconds / crouchTransition_;
    player.crouchAmount = input.crouch ? std::min(1.0, player.crouchAmount + crouchDelta)
                                       : std::max(0.0, player.crouchAmount - crouchDelta);
    if (player.hitSlowType >= static_cast<int>(hitSlow_.size())
        || (player.hitSlowType >= 0
            && player.hitSlowTime >= hitSlow_[player.hitSlowType].duration)) {
        player.hitSlowType = -1;
        player.hitSlowAirDrag = false;
    }
    if (input.jump && player.grounded) {
        player.grounded = false;
        player.hitSlowAirDrag = player.hitSlowType >= 0;
        player.velocity.y = launch_ * (1 + (crouchHop_ - 1) * player.crouchAmount);
        player.jumpStartY = player.position.y;
        player.jumpHighY = player.position.y;
        player.landSlowIntensity = 0;
    }

    const bool airborne = !player.grounded;
    const double lastVertical = player.velocity.y;
    if (airborne) {
        player.velocity.y -= gravity_ * modifiers.gravityScale * tick_seconds;
    }
    if (airborne && player.hitSlowAirDrag && player.hitSlowType >= 0 && !modifiers.forceVelocity) {
        const double keep = std::max(0.0, 1 - hitSlow_[player.hitSlowType].airDrag * tick_seconds);
        player.velocity.x *= keep;
        player.velocity.z *= keep;
    }
    // Glide force runs after gravity and air acceleration is skipped while gliding.
    const bool gliding = airborne && modifiers.glide.gliding;
    if (gliding && modifiers.glide.active) {
        glide_velocity(player, input, modifiers.weaponRunSpeed * modifiers.zoomMoveRatio,
                       modifiers.glide);
    }
    const double rise = 0.5 * (lastVertical + player.velocity.y) * tick_seconds;
    const double magnitude = length(input.strafe, input.forward);
    const double right = magnitude > 0 ? input.strafe / magnitude : 0;
    const double forward = magnitude > 0 ? input.forward / magnitude : 0;
    const auto [sine, cosine] = movement_math::sin_cos(player.view.yaw);
    const Vec3 wish(cosine * right - sine * forward, 0, -sine * right - cosine * forward);

    const double gunRatio = modifiers.weaponRunSpeed / base_.maxSpeed;
    if (modifiers.forceVelocity || gliding) {
        // Forced movement keeps its captured velocity; glide force already ran.
    } else if (airborne) {
        const bool diagonal = std::abs(right) > diagonalAxisMin_
            && std::abs(forward) > diagonalAxisMin_;
        air_velocity(player, wish, magnitude > 0, diagonal, gunRatio, modifiers);
    } else {
        const auto& mode = input.crouch ? crouch_ : (input.walk ? walk_ : run_);
        double landMultiplier = 1;
        if (player.landSlowIntensity > 0) {
            const double t = player.landSlowElapsed / landSlowDuration_;
            landMultiplier = 1 + (curve(landCurve_, t) - 1) * player.landSlowIntensity;
        }
        ground_velocity(player, wish, magnitude > 0, mode,
                        gunRatio * (modifiers.zoomMoveRatio * landMultiplier), input.crouch,
                        hit_slow_scale(player),
                        player.hitSlowType >= 0 ? hitSlow_[player.hitSlowType].brake : 1,
                        modifiers);
    }

    // port: BiMsX6Xn.js:48 (__aimBotClip) @91eb5be.
    double pushX = 0, pushZ = 0;
    for (const auto& bot : modifiers.blockers) {
        if (player.position.y >= bot.position.y + 1.96 * bot.scale
            || player.position.y + 1.96 - .6 * player.crouchAmount <= bot.position.y) continue;
        const double radius = capsule_.radius + .2 * bot.scale;
        const double dx = player.position.x - bot.position.x;
        const double dz = player.position.z - bot.position.z;
        const double distance2 = dx * dx + dz * dz;
        const double fx = dx + player.velocity.x * tick_seconds;
        const double fz = dz + player.velocity.z * tick_seconds;
        if (distance2 >= radius * radius && fx * fx + fz * fz >= radius * radius) continue;
        const double distance = std::sqrt(distance2);
        const double nx = distance > 1e-6 ? dx / distance : 1;
        const double nz = distance > 1e-6 ? dz / distance : 0;
        const double toward = player.velocity.x * nx + player.velocity.z * nz;
        if (toward < 0) {
            player.velocity.x -= nx * toward;
            player.velocity.z -= nz * toward;
        }
        if (distance < radius) {
            const double push = std::min(radius - distance, 12 * tick_seconds);
            pushX += nx * push;
            pushZ += nz * push;
        }
    }
    const Vec3 offset(0, capsule_.halfHeight, 0);
    const Vec3 displacement(player.velocity.x * tick_seconds + pushX, rise,
                            player.velocity.z * tick_seconds + pushZ);
    const auto collision = world.move(player.position + offset, displacement, capsule_,
                                      player.grounded);
    player.position = collision.center - offset;
    player.hitWall = collision.hitWall;
    player.wallNormal = collision.wallNormal;
    if (collision.hitWall) {
        const Vec3 normal = collision.wallNormal;
        const double toward = player.velocity.x * normal.x + player.velocity.z * normal.z;
        if (toward < 0) {
            player.velocity.x -= normal.x * toward;
            player.velocity.z -= normal.z * toward;
        }
    }

    player.grounded = collision.grounded;
    if (airborne && player.grounded) {
        const double top = std::max(player.jumpHighY, player.position.y);
        const double fall = top - player.position.y;
        const double climb = top - player.jumpStartY;
        const double strength = climb > 0 ? std::clamp(fall / climb, 0.0, 1.0) : 1;
        player.landSlowIntensity = fall > minFallForSlow_ ? strength * curve(landIntensity_, fall) : 0;
        player.landSlowElapsed = 0;
        player.hitSlowAirDrag = false;
    } else {
        player.landSlowElapsed += tick_seconds;
    }
    if (!player.grounded) {
        if (!airborne) {
            player.jumpStartY = player.position.y;
            player.jumpHighY = player.position.y;
            player.landSlowIntensity = 0;
            player.hitSlowAirDrag = player.hitSlowType >= 0;
        }
        player.jumpHighY = std::max(player.jumpHighY, player.position.y);
    } else {
        player.velocity.y = 0;
        if (player.hitSlowType >= 0) {
            player.hitSlowTime += tick_seconds;
        }
    }
    if (player.landSlowElapsed >= landSlowDuration_) {
        player.landSlowIntensity = 0;
    }
    const bool stationary = length(player.velocity.x, player.velocity.z) == 0
        && player.velocity.y == 0;
    player.stationaryTicks = stationary ? player.stationaryTicks + 1 : 0;
    player.inKillVolume = world.in_kill_volume(player.position);
}

void MovementRules::step(PlayerState& player, const PlayerInput& input, const CollisionWorld& world,
                          MovementModifiers modifiers) const
{
    constexpr double radiansPerUnit = 2 * pi / 65536;
    const auto held = [&](MoveButton button) {
        return (input.buttons & static_cast<std::uint32_t>(button)) != 0;
    };
    const double yaw = static_cast<double>(input.yaw) * radiansPerUnit;
    const double pitch = std::clamp(static_cast<double>(input.pitch) * radiansPerUnit,
                                    -pitchLimit_, pitchLimit_);
    const MovementInput movement{static_cast<double>(input.moveAxes[0]) / 127,
                                 static_cast<double>(input.moveAxes[1]) / 127, {yaw, pitch},
                                 held(MoveButton::jump), held(MoveButton::crouch),
                                 held(MoveButton::walk)};
    step(player, movement, world, modifiers);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6562-6569) @f74986c
MovementPose MovementRules::interpolate(const PlayerState& previous, const PlayerState& current,
                                        double alpha) const
{
    const auto feet = previous.position + (current.position - previous.position) * alpha;
    const double crouch = mix(previous.crouchAmount, current.crouchAmount, alpha);
    const auto eye = feet + Vec3(0, mix(eyeStand_, eyeCrouch_, crouch), 0);
    const double deltaYaw = std::remainder(current.view.yaw - previous.view.yaw, 2 * pi);
    return {feet, eye, {previous.view.yaw + deltaYaw * alpha,
                       mix(previous.view.pitch, current.view.pitch, alpha)}};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 2936-2954) @f74986c
int TickAccumulator::advance(double seconds)
{
    if (!std::isfinite(seconds) || seconds < 0) {
        return 0;
    }
    remainder_ += seconds;
    const double ticks = std::floor(remainder_ / tick_seconds);
    remainder_ = std::max(0.0, remainder_ - ticks * tick_seconds);
    constexpr double maxTicks = 8;
    return static_cast<int>(std::min(ticks, maxTicks));
}

}
