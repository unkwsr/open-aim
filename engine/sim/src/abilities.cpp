#include "av/sim/abilities.hpp"
#include "av/sim/hitscan.hpp"

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <numbers>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace av::sim {
namespace {

using json = nlohmann::json;

int ticks_for(double seconds)
{
    return std::max(0, static_cast<int>(std::llround(seconds * tick_rate)));
}

double sample_curve(const std::vector<std::array<double, 2>>& curve, double time)
{
    if (curve.empty()) {
        return 1;
    }
    if (time <= curve.front()[0]) {
        return curve.front()[1];
    }
    for (std::size_t i = 1; i < curve.size(); ++i) {
        if (time <= curve[i][0]) {
            const auto& [x0, y0] = curve[i - 1];
            const auto& [x1, y1] = curve[i];
            const double span = x1 - x0;
            return span > 0 ? y0 + (y1 - y0) * (time - x0) / span : y1;
        }
    }
    return curve.back()[1];
}

// port: app/site/local/jett-kit.mjs (updraftTimeCurve) @f74986c
double updraft_curve(double time, const UpdraftRules& rules)
{
    time = std::clamp(time, 0.0, 1.0);
    if (time >= rules.curveMidTime) {
        return rules.curveMidValue + (time - rules.curveMidTime)
            / (1 - rules.curveMidTime) * (1 - rules.curveMidValue);
    }
    const double u = time / rules.curveMidTime;
    const double u2 = u * u;
    const double u3 = u2 * u;
    return (u3 - 2 * u2 + u) * rules.curveMidTime * rules.curveStartTangent
        + (-2 * u3 + 3 * u2) * rules.curveMidValue
        + (u3 - u2) * rules.curveMidTime * rules.curveEndTangent;
}

// port: app/site/next/js/CnrSARj_.js (QP) @f74986c
Vec3 input_direction(const MovementInput& input, double yaw)
{
    const double length = std::hypot(input.strafe, input.forward);
    const double right = length > 0 ? input.strafe / length : 0;
    const double forward = length > 0 ? input.forward / length : 1;
    const double x = std::cos(yaw) * right - std::sin(yaw) * forward;
    const double z = -std::sin(yaw) * right - std::cos(yaw) * forward;
    const double magnitude = std::hypot(x, z) > 0 ? std::hypot(x, z) : 1;
    return {x / magnitude, 0, z / magnitude};
}

bool tailwind_blocking(const AbilityState& state)
{
    return state.tailwindPhase == 3;
}

} // namespace

AgentId agent_from_string(std::string_view id)
{
    if (id == "jett") return AgentId::jett;
    if (id == "neon") return AgentId::neon;
    if (id == "chamber") return AgentId::chamber;
    return AgentId::none;
}

std::string_view agent_name(AgentId id)
{
    switch (id) {
    case AgentId::jett: return "jett";
    case AgentId::neon: return "neon";
    case AgentId::chamber: return "chamber";
    default: return "none";
    }
}

AbilityRules AbilityRules::load(const json& ruleset)
{
    if (!ruleset.contains("abilities")) {
        throw std::invalid_argument(
            "abilities rules are required: the ruleset has no \"abilities\" object");
    }
    AbilityRules rules{};
    const auto& doc = ruleset.at("abilities");
    rules.enabled = doc.at("enabled").get<bool>();
    {
        const auto& jett = doc.at("jett");
        auto& out = rules.jett;
        out.unlimited = jett.at("unlimited").get<bool>();
        out.bladestorm = jett.at("bladestorm").get<bool>();
        out.bladestormWeapon = jett.at("bladestormWeapon").get<std::string>();
        out.bladestormKnives = jett.at("bladestormKnives").get<int>();
        const auto& cb = jett.at("cloudburst");
        auto& cloud = out.cloudburst;
        cloud.commitTicks = ticks_for(cb.at("commitSeconds"));
        cloud.castBlockTicks = ticks_for(cb.at("castBlockSeconds"));
        cloud.fuseTicks = ticks_for(cb.at("fuseSeconds"));
        cloud.expandTicks = ticks_for(cb.at("expandSeconds"));
        cloud.lifeTicks = ticks_for(cb.at("lifeSeconds"));
        cloud.telegraphTicks = ticks_for(cb.at("telegraphSeconds"));
        cloud.maxCharges = cb.at("maxCharges");
        cloud.speed = cb.at("speed");
        cloud.gravityScale = cb.at("gravityScale");
        cloud.arcDeg = cb.at("arcDeg");
        cloud.shiftUp = cb.at("shiftUp");
        cloud.shiftForward = cb.at("shiftForward");
        cloud.normalOffset = cb.at("normalOffset");
        cloud.bendGain = cb.at("bendGain");
        cloud.bendCapDegPerSec = cb.at("bendCapDegPerSec");
        cloud.radius = cb.at("radius");
        cloud.expandCurve = cb.at("expandCurve").get<std::vector<std::array<double, 2>>>();
        cloud.contractCurve = cb.at("contractCurve").get<std::vector<std::array<double, 2>>>();
        const auto& it = jett.at("tailwind");
        auto& t = out.tailwind;
        t.enabled = it.at("enabled").get<bool>();
        t.primingTicks = ticks_for(it.at("primingSeconds").get<double>());
        t.primedTicks = ticks_for(it.at("primedSeconds").get<double>());
        t.bonusTicks = ticks_for(it.at("bonusSeconds").get<double>());
        t.dashStateTicks = ticks_for(it.at("stateSeconds").get<double>());
        t.forceTicks = ticks_for(it.at("forceSeconds").get<double>());
        t.brakingStart = it.at("brakingStart").get<double>();
        t.stopSeconds = it.at("stopSeconds").get<double>();
        t.baseSpeed = it.at("baseSpeed").get<double>();
        t.accel = it.at("accel").get<double>();
        t.stopAccel = it.at("stopAccel").get<double>();
        t.stopLateralDecel = it.at("stopLateralDecel").get<double>();
        t.minAngleToStopDeg = it.at("minAngleToStopDeg").get<double>();
        t.maxCharges = it.at("maxCharges").get<int>();
        t.killsToRecharge = it.at("killsToRecharge").get<int>();
        t.gain = it.at("gain").get<double>();
        for (const auto& point : it.at("speedCurve")) {
            t.speedCurve.push_back({point.at(0).get<double>(), point.at(1).get<double>()});
        }
        const auto& up = jett.at("updraft");
        auto& u = out.updraft;
        u.enabled = up.at("enabled").get<bool>();
        u.recoverySeconds = up.at("recoverySeconds").get<double>();
        u.startSeconds = up.at("startSeconds").get<double>();
        u.endSeconds = up.at("endSeconds").get<double>();
        u.groundSpeed = up.at("groundSpeed").get<double>();
        u.airSpeed = up.at("airSpeed").get<double>();
        u.heightMeters = up.at("heightMeters").get<double>();
        u.maxImpulse = up.at("maxImpulse").get<double>();
        u.horizontalForce = up.at("horizontalForce").get<double>();
        u.maxCharges = up.at("maxCharges").get<int>();
        const auto& curve = up.at("curve");
        u.curveMidTime = curve.at("midTime").get<double>();
        u.curveMidValue = curve.at("midValue").get<double>();
        u.curveStartTangent = curve.at("startTangent").get<double>();
        u.curveEndTangent = curve.at("endTangent").get<double>();
        const auto& gl = jett.at("glide");
        auto& g = out.glide;
        g.enabled = gl.at("enabled").get<bool>();
        g.gravityScale = gl.at("gravityScale").get<double>();
        g.maxSpeedRatio = gl.at("maxSpeedRatio").get<double>();
        g.baseSpeed = gl.at("baseSpeed").get<double>();
        g.maxDownwardSpeed = gl.at("maxDownwardSpeed").get<double>();
        g.maxAcceleration = gl.at("maxAcceleration").get<double>();
        g.response = gl.at("response").get<double>();
        g.minimumFloorDistance = gl.at("minimumFloorDistance").get<double>();
        g.wallDisableSeconds = gl.at("wallDisableSeconds").get<double>();
        g.floorRayMeters = gl.at("floorRayMeters").get<double>();
        g.floorRayOffset = gl.at("floorRayOffset").get<double>();
        g.floorRayMinNormal = gl.at("floorRayMinNormal").get<double>();
    }
    {
        const auto& neon = doc.at("neon");
        auto& out = rules.neon;
        out.sprint = neon.at("sprint").get<bool>();
        out.slide = neon.at("slide").get<bool>();
        out.unlimited = neon.at("unlimited").get<bool>();
        out.sprintSpeed = neon.at("sprintSpeed").get<double>();
        out.unarmedRunSpeed = neon.at("unarmedRunSpeed").get<double>();
        out.equipSeconds = neon.at("equipSeconds").get<double>();
        out.unequipSeconds = neon.at("unequipSeconds").get<double>();
        out.slideSpeed = neon.at("slideSpeed").get<double>();
        out.slideSeconds = neon.at("slideSeconds").get<double>();
        out.slideMinSpeed = neon.at("slideMinSpeed").get<double>();
        out.slideBufferSeconds = neon.at("slideBufferSeconds").get<double>();
    }
    {
        const auto& chamber = doc.at("chamber");
        auto& out = rules.chamber;
        out.headhunter = chamber.at("headhunter").get<bool>();
        out.tourdeforce = chamber.at("tourdeforce").get<bool>();
        out.unlimited = chamber.at("unlimited").get<bool>();
        out.headhunterWeapon = chamber.at("headhunterWeapon").get<std::string>();
        out.tourdeforceWeapon = chamber.at("tourdeforceWeapon").get<std::string>();
    }
    return rules;
}

// port: app/site/next/js/CnrSARj_.js:26 (QC, EC, oP, YQ) @91eb5be
double cloudburst_scale(const CloudburstRules& rules, std::int64_t age)
{
    if (age < 0 || age >= rules.lifeTicks) return 0;
    double scale = age < rules.expandTicks
        ? sample_curve(rules.expandCurve, double(age) / rules.expandTicks) : 1;
    const auto fading = age - (rules.lifeTicks - rules.telegraphTicks);
    if (fading > 0) scale *= sample_curve(rules.contractCurve, double(fading) / rules.telegraphTicks);
    return scale;
}

void step_cloudburst(CloudburstState& state, const CloudburstRules& rules, bool unlimited,
                     std::int64_t tick, bool pressed, bool held, Vec3 eye,
                     ViewAngles view, double gravity, const ProjectileWorld& world)
{
    for (auto& zone : state.zones) {
        if (zone.bornTick >= 0 && tick - zone.bornTick >= rules.lifeTicks) zone.bornTick = -1;
    }
    const auto turn = [](Vec3 velocity, Vec3 target, double angle) {
        const double speed = glm::length(velocity);
        if (speed < 1e-9) return velocity;
        const Vec3 direction = velocity / speed;
        const double dot = std::clamp(glm::dot(direction, target), -1.0, 1.0);
        const double difference = std::acos(dot);
        if (difference < 1e-7) return velocity;
        const Vec3 perpendicular = target - direction * dot;
        const double length = glm::length(perpendicular);
        if (length < 1e-9) return velocity;
        const double turnAngle = std::min(difference, angle);
        return (direction * std::cos(turnAngle) + perpendicular / length * std::sin(turnAngle)) * speed;
    };
    const double cosine = std::cos(view.pitch);
    const Vec3 aim{-std::sin(view.yaw) * cosine, std::sin(view.pitch), -std::cos(view.yaw) * cosine};
    if (pressed && state.phase == 0 && (unlimited || state.charges > 0)) {
        if (!unlimited) --state.charges;
        state.phase = 1;
        state.since = tick;
        state.blockUntil = tick + rules.castBlockTicks;
        state.bending = true;
    }
    if (!held && !pressed) state.bending = false;
    if (state.phase == 1 && tick - state.since + 1 >= rules.commitTicks) {
        state.position = eye + aim * rules.shiftForward + Vec3{0, rules.shiftUp, 0};
        state.velocity = turn(aim, Vec3{0, 1, 0}, rules.arcDeg * std::numbers::pi / 180) * rules.speed;
        state.phase = 2;
        state.since = tick;
    } else if (state.phase == 2) {
        state.velocity.y -= gravity * rules.gravityScale * tick_seconds;
        if (state.bending) {
            const double speed = glm::length(state.velocity);
            const double dot = speed > 1e-9 ? glm::dot(state.velocity, aim) / speed : 1;
            const double angle = std::acos(std::clamp(dot, -1.0, 1.0));
            state.velocity = turn(state.velocity, aim,
                std::min(angle * rules.bendGain, rules.bendCapDegPerSec * std::numbers::pi / 180)
                    * tick_seconds);
        }
        const Vec3 delta = state.velocity * tick_seconds;
        const double distance = glm::length(delta);
        const auto hits = distance > 1e-9 ? world.crossings(state.position, delta / distance, distance)
                                         : std::vector<SurfaceCrossing>{};
        if (!hits.empty()) {
            const auto& hit = hits.front();
            const Vec3 dir = delta / distance;
            const double sign = glm::dot(hit.normal, dir) > 0 ? -1 : 1;
            state.position += dir * hit.distance + hit.normal * sign * rules.normalOffset;
        } else {
            state.position += delta;
        }
        if (!hits.empty() || tick - state.since + 1 >= rules.fuseTicks) {
            auto slot = state.zones.begin();
            for (auto it = state.zones.begin(); it != state.zones.end(); ++it) {
                if (it->bornTick < 0 || tick - it->bornTick >= rules.lifeTicks) { slot = it; break; }
                if (it->bornTick < slot->bornTick) slot = it;
            }
            *slot = {state.position, tick};
            state.phase = 0;
            state.bending = false;
        }
    }
}

AbilityStep ability_before_movement(AbilityState& state, const AbilityRules& rules,
                                    std::int64_t tick, const AbilityInput& input,
                                    const MovementInput& movement, PlayerState& player,
                                    bool previousGrounded, bool hitWall, Vec3 wallNormal,
                                    double floorDistance, double weaponRunSpeed)
{
    AbilityStep step;
    if (!state.enabled || state.agent == AgentId::none) {
        return step;
    }
    (void)weaponRunSpeed;
    const auto event = [&](AbilityEventType type, AbilitySlot slot, int amount,
                           std::string_view reason = {}) {
        step.events.push_back({type, slot, amount, reason});
    };

    if (state.agent == AgentId::jett) {
        const auto& jett = rules.jett;
        const auto& tailwind = jett.tailwind;
        // Upstream order: weapon toggle, then Updraft and glide flags, then Tailwind.
        if (input.xPressed && jett.bladestorm && state.tailwindPhase != 3) {
            step.weapon = AbilityWeaponRequest::bladeStorm;
        }
        const auto& updraft = jett.updraft;
        if (updraft.enabled && input.qPressed) {
            const bool blocked = tailwind_blocking(state)
                || (state.updraftAt >= 0
                    && (tick - state.updraftAt) * tick_seconds < updraft.recoverySeconds);
            if (blocked) {
                event(AbilityEventType::rejected, AbilitySlot::q, 0, "blocked");
            } else if (tick < state.updraftUntil) {
                event(AbilityEventType::rejected, AbilitySlot::q, 0, "recovery");
            } else if (!jett.unlimited && state.updraftCharges <= 0) {
                event(AbilityEventType::rejected, AbilitySlot::q, 0, "charges");
            } else {
                if (!jett.unlimited) {
                    --state.updraftCharges;
                    event(AbilityEventType::charge, AbilitySlot::q, state.updraftCharges);
                }
                state.updraftAt = tick;
                state.updraftUntil = tick + ticks_for(updraft.recoverySeconds);
                const double height = previousGrounded ? 0
                    : std::max(0.0, player.position.y - player.jumpStartY);
                const double drop = (updraft.groundSpeed - updraft.airSpeed)
                    * std::min(1.0, height / updraft.heightMeters);
                state.updraftSpeed = updraft.groundSpeed - drop;
                event(AbilityEventType::accepted, AbilitySlot::q, state.updraftCharges);
            }
        }
        if (state.updraftAt >= 0) {
            const double upTime = (tick - state.updraftAt) * tick_seconds;
            if (upTime >= updraft.startSeconds && upTime < updraft.endSeconds) {
                const double desired = updraft_curve(upTime / updraft.endSeconds, updraft)
                    * state.updraftSpeed;
                player.velocity.y += std::min(updraft.maxImpulse,
                                              std::max(0.0, desired - player.velocity.y));
                const double length = std::hypot(movement.strafe, movement.forward);
                if (length > 0) {
                    const double right = movement.strafe / length;
                    const double forward = movement.forward / length;
                    const double gain = updraft.horizontalForce * tick_seconds;
                    player.velocity.x += (std::cos(movement.view.yaw) * right
                                          - std::sin(movement.view.yaw) * forward) * gain;
                    player.velocity.z += (-std::sin(movement.view.yaw) * right
                                          - std::cos(movement.view.yaw) * forward) * gain;
                }
                player.grounded = false;
                step.blockFire = true;
            }
        }
        const auto& glide = jett.glide;
        const bool dashPush = state.tailwindPhase == 3 && state.tailwindForce;
        state.gliding = glide.enabled && !dashPush && input.glideHeld && !previousGrounded
            && player.velocity.y <= 0 && tick >= state.glideBlockedUntil;
        state.glideForce = state.gliding && floorDistance >= glide.minimumFloorDistance;
        if (state.gliding) {
            step.gravityScale *= glide.gravityScale;
            step.glide.gliding = true;
            if (state.glideForce) {
                step.glide.active = true;
                step.glide.baseSpeed = glide.baseSpeed;
                step.glide.maxSpeedRatio = glide.maxSpeedRatio;
                step.glide.maxDownwardSpeed = glide.maxDownwardSpeed;
                step.glide.maxAcceleration = glide.maxAcceleration;
                step.glide.response = glide.response;
            }
        }
        if (tailwind.enabled && input.ePressed) {
            if (state.tailwindPhase == 0) {
                if (jett.unlimited || state.tailwindCharges > 0) {
                    if (!jett.unlimited) {
                        --state.tailwindCharges;
                        event(AbilityEventType::charge, AbilitySlot::e, state.tailwindCharges);
                    }
                    state.tailwindPhase = 1;
                    state.tailwindSince = tick;
                    event(AbilityEventType::accepted, AbilitySlot::e, state.tailwindCharges);
                } else {
                    event(AbilityEventType::rejected, AbilitySlot::e, 0, "charges");
                }
            } else if (state.tailwindPhase == 2) {
                const auto direction = input_direction(movement, movement.view.yaw);
                state.tailwindPhase = 3;
                state.tailwindSince = tick;
                state.tailwindDirX = direction.x;
                state.tailwindDirZ = direction.z;
                state.tailwindStopAt = -1;
                state.tailwindForce = true;
                event(AbilityEventType::start, AbilitySlot::e, 0, "dash");
            } else {
                event(AbilityEventType::rejected, AbilitySlot::e, 0, "phase");
            }
        }
        if (state.tailwindPhase == 3 && state.tailwindForce) {
            const double dt = tick_seconds;
            const double module = static_cast<double>(tick - state.tailwindSince)
                / std::max(1, tailwind.forceTicks);
            if (state.tailwindStopAt < 0 && module >= tailwind.brakingStart) {
                state.tailwindStopAt = module;
            }
            const bool braking = state.tailwindStopAt >= 0;
            if ((braking && module - state.tailwindStopAt >= tailwind.stopSeconds)
                || module >= 1) {
                state.tailwindForce = false;
                event(AbilityEventType::end, AbilitySlot::e, 0, "dash");
            } else {
                const double dirX = state.tailwindDirX;
                const double dirZ = state.tailwindDirZ;
                double along = player.velocity.x * dirX + player.velocity.z * dirZ;
                double lateral = -player.velocity.x * dirZ + player.velocity.z * dirX;
                const double desired = braking ? 0
                    : tailwind.baseSpeed * sample_curve(tailwind.speedCurve, module)
                        * tailwind.gain;
                const double accel = (braking ? tailwind.stopAccel : tailwind.accel) * dt;
                along += std::clamp(desired - along, -accel, accel);
                if (braking) {
                    const double lateralStep = tailwind.stopLateralDecel * dt;
                    lateral += std::clamp(-lateral, -lateralStep, lateralStep);
                }
                player.velocity.x = dirX * along - dirZ * lateral;
                player.velocity.z = dirZ * along + dirX * lateral;
                step.blockFire = true;
                step.forceSlide = true;
            }
        }
    } else if (state.agent == AgentId::neon) {
        const auto& neon = rules.neon;
        const auto& tuning = neon;
        const auto at_least = [&](double seconds) { return ticks_for(seconds); };
        const bool crouchEdge = movement.crouch && !state.crouchHeld;
        state.crouchHeld = movement.crouch;
        const bool grounded = previousGrounded;
        if (state.groundLast != grounded) {
            if (grounded) state.landAt = tick;
            else state.jumpAt = tick;
        }
        state.groundLast = grounded;
        if (crouchEdge) state.crouchAt = tick;
        const auto putAway = [&] {
            state.highGear = false;
            state.highGearOff = tick + at_least(tuning.unequipSeconds);
            state.highGearAwayAt = tick;
        };
        if (input.ePressed && neon.sprint) {
            if (state.highGear) {
                putAway();
                event(AbilityEventType::end, AbilitySlot::e, 0, "put-away");
            } else if (state.slideAt < 0) {
                state.highGear = true;
                state.highGearAt = tick;
                state.highGearOff = -1;
                event(AbilityEventType::start, AbilitySlot::e, 0, "high-gear");
            }
        }
        if (state.highGear && input.fireHeld) {
            putAway();
            event(AbilityEventType::end, AbilitySlot::e, 0, "fire");
        }
        const bool sprinting = state.highGear
            && tick - state.highGearAt >= at_least(tuning.equipSeconds);
        if (input.alternatePressed && state.highGear) {
            state.slideBuffer = tick;
        }
        if (neon.slide && state.slideAt < 0 && sprinting && grounded
            && state.slideBuffer >= 0
            && tick - state.slideBuffer <= at_least(tuning.slideBufferSeconds)) {
            const double speed = std::hypot(player.velocity.x, player.velocity.z);
            if (speed >= tuning.slideMinSpeed) {
                state.slideAt = tick;
                state.slideDirX = player.velocity.x / speed;
                state.slideDirZ = player.velocity.z / speed;
                state.highGear = false;
                state.highGearOff = -1;
                state.slideBuffer = -1;
                event(AbilityEventType::start, AbilitySlot::q, 0, "slide");
            }
        }
        if (state.slideBuffer >= 0
            && tick - state.slideBuffer > at_least(tuning.slideBufferSeconds)) {
            state.slideBuffer = -1;
        }
        if (state.slideAt >= 0) {
            if (tick - state.slideAt < at_least(tuning.slideSeconds)) {
                step.forceSlide = true;
                player.velocity.x = state.slideDirX * tuning.slideSpeed;
                player.velocity.z = state.slideDirZ * tuning.slideSpeed;
                step.forceCrouch = true;
                step.blockJump = true;
                step.blockFire = false;
            } else {
                state.slideAt = -1;
                event(AbilityEventType::end, AbilitySlot::q, 0, "slide");
            }
        }
        if (state.highGearOff >= 0 && tick >= state.highGearOff) {
            state.highGearOff = -1;
        }
        const bool holstered = state.highGear || state.highGearOff >= 0;
        if (holstered) {
            step.blockFire = true;
        }
        if (sprinting) {
            step.runSpeedOverride = tuning.unarmedRunSpeed * tuning.sprintSpeed;
        }
    } else if (state.agent == AgentId::chamber) {
        if (input.qPressed || input.xPressed) {
            step.weapon = input.xPressed ? AbilityWeaponRequest::chamberTourdeForce
                                         : AbilityWeaponRequest::chamberHeadhunter;
        }
    }

    if (state.agent == AgentId::jett) {
        if (tailwind_blocking(state) || (state.updraftAt >= 0
            && (tick - state.updraftAt) * tick_seconds < rules.jett.updraft.recoverySeconds)) {
            step.blockFire = true;
        }
    }
    return step;
}

void ability_after_movement(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
                            const AbilityInput& input, const PlayerState& player,
                            bool hitWall, Vec3 wallNormal, std::vector<AbilityEvent>& events)
{
    (void)input;
    if (!state.enabled) {
        return;
    }
    if (state.agent == AgentId::jett) {
        const auto& tailwind = rules.jett.tailwind;
        if (state.tailwindPhase != 0) {
            if (state.tailwindPhase == 3 && state.tailwindForce && state.tailwindStopAt < 0
                && hitWall) {
                // port: app/site/next/js/CnrSARj_.js (IP wall stop) @f74986c
                const double impact = -(wallNormal.x * state.tailwindDirX
                                        + wallNormal.z * state.tailwindDirZ);
                if (impact > std::cos(tailwind.minAngleToStopDeg * 3.14159265358979323846 / 180)) {
                    state.tailwindStopAt = static_cast<double>(tick - state.tailwindSince)
                        / std::max(1, tailwind.forceTicks);
                }
            }
            const std::int64_t elapsed = tick - state.tailwindSince + 1;
            if (state.tailwindPhase == 1 && elapsed >= tailwind.primingTicks) {
                state.tailwindPhase = 2;
                state.tailwindSince = tick + 1;
            } else if (state.tailwindPhase == 2 && elapsed >= tailwind.primedTicks) {
                state.tailwindPhase = 0;
                state.tailwindSince = tick + 1;
            } else if (state.tailwindPhase == 3 && elapsed >= tailwind.dashStateTicks) {
                state.tailwindPhase = 0;
                state.tailwindSince = tick + 1;
                state.tailwindForce = false;
            }
        }
        if (state.gliding && hitWall) {
            state.glideBlockedUntil = tick + ticks_for(rules.jett.glide.wallDisableSeconds);
            state.gliding = false;
            state.glideForce = false;
        }
        (void)player;
    }
}

void ability_on_kill(AbilityState& state, const AbilityRules& rules, int kills,
                     std::vector<AbilityEvent>& events)
{
    if (!state.enabled || kills <= 0 || state.agent != AgentId::jett) {
        return;
    }
    const auto& tailwind = rules.jett.tailwind;
    if (!tailwind.enabled || rules.jett.unlimited || state.tailwindCharges >= tailwind.maxCharges) {
        return;
    }
    state.tailwindKills += kills;
    if (state.tailwindKills >= tailwind.killsToRecharge) {
        state.tailwindCharges = tailwind.maxCharges;
        state.tailwindKills = 0;
        events.push_back({AbilityEventType::refill, AbilitySlot::e, state.tailwindCharges,
                          "kills"});
    }
}

AbilityView ability_view(const AbilityState& state, const AbilityRules& rules,
                         std::int64_t tick)
{
    AbilityView view;
    view.agent = state.agent;
    view.enabled = state.enabled;
    view.tailwindPrimed = state.tailwindPhase == 2;
    view.tailwindDashing = state.tailwindPhase == 3;
    view.updraftActive = state.updraftAt >= 0
        && (tick - state.updraftAt) * tick_seconds < rules.jett.updraft.recoverySeconds;
    view.gliding = state.gliding;
    view.bladestormActive = state.bladestormActive;
    view.blades = state.blades;
    view.highGear = state.highGear;
    view.sprinting = state.highGear
        && tick - state.highGearAt >= ticks_for(rules.neon.equipSeconds);
    view.sliding = state.slideAt >= 0;
    view.holstered = state.highGear || state.highGearOff >= 0;
    view.chamberActive = state.chamberActive;
    view.headhunterAmmo = state.headhunterAmmo;
    view.tourdeforceAmmo = state.tourdeforceAmmo;
    view.fireBlocked = state.tailwindPhase == 3 || view.updraftActive || view.holstered;
    return view;
}

AbilityInput ability_input_from_buttons(std::uint32_t buttons, std::uint32_t previousButtons)
{
    const auto edge = [&](std::uint32_t bit) {
        return (buttons & bit) != 0 && (previousButtons & bit) == 0;
    };
    AbilityInput input;
    input.cPressed = edge(abilityButtonC);
    input.qPressed = edge(abilityButtonQ);
    input.ePressed = edge(abilityButtonE);
    input.xPressed = edge(abilityButtonX);
    input.alternatePressed = edge(abilityButtonAlternate);
    input.alternateHeld = (buttons & abilityButtonAlternate) != 0;
    input.glideHeld = (buttons & static_cast<std::uint32_t>(MoveButton::jump)) != 0;
    input.fireHeld = (buttons & abilityButtonFire) != 0;
    return input;
}

} // namespace av::sim
