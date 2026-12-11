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
    if (id == "reyna") return AgentId::reyna;
    if (id == "iso") return AgentId::iso;
    if (id == "raze") return AgentId::raze;
    return AgentId::none;
}

std::string_view agent_name(AgentId id)
{
    switch (id) {
    case AgentId::jett: return "jett";
    case AgentId::neon: return "neon";
    case AgentId::chamber: return "chamber";
    case AgentId::reyna: return "reyna";
    case AgentId::iso: return "iso";
    case AgentId::raze: return "raze";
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
    {
        const auto& reyna = doc.at("reyna");
        auto& out = rules.reyna;
        out.orbSeconds = reyna.at("orbSeconds").get<double>();
        out.orbSearchMeters = reyna.at("orbSearchMeters").get<double>();
        out.orbHeightMeters = reyna.at("orbHeightMeters").get<double>();
        out.devourCharges = reyna.at("devourCharges").get<int>();
        out.devourHeal = reyna.at("devourHeal").get<double>();
        out.devourSeconds = reyna.at("devourSeconds").get<double>();
        out.losGraceSeconds = reyna.at("losGraceSeconds").get<double>();
        out.overhealMax = reyna.at("overhealMax").get<double>();
        out.overhealSustainSeconds = reyna.at("overhealSustainSeconds").get<double>();
        out.overhealDecayPerSecond = reyna.at("overhealDecayPerSecond").get<double>();
        out.dismissSeconds = reyna.at("dismissSeconds").get<double>();
        out.dismissRecoverySeconds = reyna.at("dismissRecoverySeconds").get<double>();
        out.dismissReleaseAfterSeconds = reyna.at("dismissReleaseAfterSeconds").get<double>();
        out.empressSeconds = reyna.at("empressSeconds").get<double>();
        out.empressCastSeconds = reyna.at("empressCastSeconds").get<double>();
        out.empressAutoHeal = reyna.at("empressAutoHeal").get<double>();
        out.empressAutoHealSeconds = reyna.at("empressAutoHealSeconds").get<double>();
        out.fastEquipRatio = reyna.at("fastEquipRatio").get<double>();
        out.gunBackSeconds = reyna.at("gunBackSeconds").get<double>();
    }
    {
        const auto& iso = doc.at("iso");
        auto& out = rules.iso;
        out.focusSeconds = iso.at("focusSeconds").get<double>();
        out.castSeconds = iso.at("castSeconds").get<double>();
        out.orbSeconds = iso.at("orbSeconds").get<double>();
        out.orbHitRadius = iso.at("orbHitRadius").get<double>();
        out.orbSize = iso.at("orbSize").get<double>();
        out.orbMinMeters = iso.at("orbMinMeters").get<double>();
        out.orbMaxMeters = iso.at("orbMaxMeters").get<double>();
        out.victimHeight = iso.at("victimHeight").get<double>();
        out.angleRange = iso.at("angleRange").get<double>();
        out.extraAngles = iso.at("extraAngles").get<int>();
        out.angleInterval = iso.at("angleInterval").get<double>();
        out.centerProbability = iso.at("centerProbability").get<double>();
        out.charges = iso.at("charges").get<int>();
        out.killsToRecharge = iso.at("killsToRecharge").get<int>();
    }
    {
        const auto& raze = doc.at("raze");
        auto& out = rules.raze;
        out.charges = raze.at("charges").get<int>();
        out.throwSpeed = raze.at("throwSpeed").get<double>();
        out.throwGravity = raze.at("throwGravity").get<double>();
        out.throwArcDeg = raze.at("throwArcDeg").get<double>();
        out.throwOffset = raze.at("throwOffset").get<double>();
        out.throwInherit = raze.at("throwInherit").get<double>();
        out.radius = raze.at("radius").get<double>();
        out.unequipDelay = raze.at("unequipDelay").get<double>();
        out.throttle = raze.at("throttle").get<double>();
        out.armSeconds = raze.at("armSeconds").get<double>();
        out.satchelLife = raze.at("satchelLife").get<double>();
        out.blastRadius = raze.at("blastRadius").get<double>();
        out.damageInner = raze.at("damageInner").get<double>();
        out.damageBase = raze.at("damageBase").get<double>();
        out.damageMin = raze.at("damageMin").get<double>();
        out.forceSeconds = raze.at("forceSeconds").get<double>();
        out.strength = raze.at("strength").get<double>();
        out.horizontal = raze.at("horizontal").get<double>();
        out.knockUp = raze.at("knockUp").get<double>();
        out.knockUpFadeHeight = raze.at("knockUpFadeHeight").get<double>();
        out.equipSeconds = raze.at("equipSeconds").get<double>();
        out.quickEquipSeconds = raze.at("quickEquipSeconds").get<double>();
        out.ultSeconds = raze.at("ultSeconds").get<double>();
        out.fireSeconds = raze.at("fireSeconds").get<double>();
        out.afterFireSeconds = raze.at("afterFireSeconds").get<double>();
        out.timeoutSeconds = raze.at("timeoutSeconds").get<double>();
        out.ultStrength = raze.at("ultStrength").get<double>();
        out.ultKnockUp = raze.at("ultKnockUp").get<double>();
        out.ultForceSeconds = raze.at("ultForceSeconds").get<double>();
        out.rocketLife = raze.at("rocketLife").get<double>();
        out.rocketInner = raze.at("rocketInner").get<double>();
        out.rocketRadius = raze.at("rocketRadius").get<double>();
        out.rocketMax = raze.at("rocketMax").get<double>();
        out.rocketMin = raze.at("rocketMin").get<double>();
        out.runSpeed = raze.at("runSpeed").get<double>();
        out.capsuleHalf = raze.at("capsuleHalf").get<double>();
        out.capsuleRadius = raze.at("capsuleRadius").get<double>();
        for (const auto& k : raze.at("rocketSpeed")) {
            out.rocketSpeed.push_back({
                k.at("time").get<double>(),
                k.at("value").get<double>(),
                k.at("cubic").get<bool>(),
                k.at("arrive").get<double>(),
                k.at("leave").get<double>(),
            });
        }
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
        // neon-melee-block-v1 (web abilitiesBlocked, read before the step): a right-click while High
        // Gear has the hands goes to the slide, never to a heavy knife attack.
        step.blockAlternate = state.highGear || state.highGearOff >= 0;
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
        // neon-switch-holster-v1: firing or a weapon key (also the gun already in hand) puts High Gear away.
        if (state.highGear && (input.fireHeld || input.weaponKeyPressed)) {
            putAway();
            event(AbilityEventType::end, AbilitySlot::e, 0, input.fireHeld ? "fire" : "switch");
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
    } else if (state.agent == AgentId::reyna) {
        const Vec3 eye{player.position.x, player.position.y + 1.5 - 0.5 * player.crouchAmount,
                       player.position.z};
        step_reyna(state, rules, tick, input.qPressed, input.ePressed, eye,
                   [](Vec3, Vec3) { return true; }, state.reHealth, step.events);
        const auto mod = reyna_movement(state, rules, tick);
        step.runSpeedMultiplier = mod.speed;
        // reyna-dismiss-web-move-v1: the web "game" movement (CnrSARj_.js __aimReynaA -> gunM)
        // only raises the run speed; mod.acceleration never reaches its ground/air step.
        step.blockFire = reyna_fire_blocked(state, rules, tick);
    } else if (state.agent == AgentId::iso) {
        step_iso(state, rules, tick, input.ePressed, state.reHealth, step.events);
        step.blockFire = iso_hands_busy(state, tick);
    } else if (state.agent == AgentId::raze) {
        if (input.weaponKeyPressed) {
            (void)raze_holster(state);
        }
        const Vec3 eye{player.position.x, player.position.y + 1.5 - 0.5 * player.crouchAmount,
                       player.position.z};
        step_raze(state, rules, tick, input.qPressed, input.xPressed, input.fireHeld, false,
                  player, eye, nullptr, nullptr, step.events);
        step.blockFire = raze_hands_busy(state, rules, tick);
        if (step.blockFire && weaponRunSpeed > 0) {
            step.runSpeedOverride = rules.raze.runSpeed;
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
    view.bladeThrowIndex = state.bladeThrowIndex > 0 ? state.bladeThrowIndex : 1;
    view.bladeBurst = state.bladeBurst;
    view.highGear = state.highGear;
    view.sprinting = state.highGear
        && tick - state.highGearAt >= ticks_for(rules.neon.equipSeconds);
    view.sliding = state.slideAt >= 0;
    view.holstered = state.highGear || state.highGearOff >= 0;
    view.chamberActive = state.chamberActive;
    view.headhunterAmmo = state.headhunterAmmo;
    view.tourdeforceAmmo = state.tourdeforceAmmo;
    view.fireBlocked = state.tailwindPhase == 3 || view.updraftActive || view.holstered;
    // ability-ring-v1 (web OkAdunfX.js tailwind view; warnFromEndTicks = SA(3) in CnrSARj_.js UA).
    const auto& tw = rules.jett.tailwind;
    const std::int64_t tw_elapsed = tick - state.tailwindSince;
    if (state.tailwindPhase == 1 && tw.primingTicks > 0) {
        view.tailwindRing = static_cast<float>(
            std::min(1.0, static_cast<double>(tw_elapsed + 1) / tw.primingTicks));
    } else if (state.tailwindPhase == 2 && tw.primedTicks > 0) {
        const auto left = std::max<std::int64_t>(0, tw.primedTicks - tw_elapsed);
        view.tailwindRing = static_cast<float>(static_cast<double>(left) / tw.primedTicks);
        view.tailwindRingWarn = left <= ticks_for(3.0);
    }
    if (state.highGear && !view.sprinting && rules.neon.equipSeconds > 0) {
        view.highGearRing = static_cast<float>(std::clamp(
            static_cast<double>(tick - state.highGearAt) * tick_seconds / rules.neon.equipSeconds, 0.0, 1.0));
    }
    if (state.agent == AgentId::reyna) {
        view.reynaCharges = state.reCharges;
        view.reynaDevouring = state.reHealActive;
        view.reynaDismissing = reyna_protected(state, tick);
        view.reynaDismissSeconds = view.reynaDismissing
            ? static_cast<float>(std::max<std::int64_t>(0, state.reDismissUntil - tick) * tick_seconds)
            : 0.f;
        view.reynaHealth = state.reHealth;
        view.reynaOverheal = state.reOverheal;
        view.reynaHandsBusy = reyna_hands_busy(state, tick);
        view.reynaDevourAt = state.reDevourAt;
        view.reynaDismissAt = state.reDismissAt;
        view.reynaDismissUntil = state.reDismissUntil;
        view.reynaHealPos = state.reHealPos;
        view.fireBlocked = reyna_fire_blocked(state, rules, tick);
        float soonest = 0.f;
        for (const auto& orb : state.reOrbs) {
            if (orb.untilTick <= tick) continue;
            view.reynaOrbs.push_back(orb);
            const float sec = static_cast<float>((orb.untilTick - tick) * tick_seconds);
            if (view.reynaOrbCount == 0 || sec < soonest) soonest = sec;
            ++view.reynaOrbCount;
        }
        view.reynaSoonestOrbSeconds = soonest;
    }
    if (state.agent == AgentId::iso) {
        view.isoCharges = state.isoCharges;
        view.isoKills = state.isoKills;
        view.isoKillsToRecharge = rules.iso.killsToRecharge;
        view.isoFocusSeconds = iso_focused(state, tick)
            ? static_cast<float>(static_cast<double>(state.isoFocusUntil - tick) * tick_seconds)
            : 0.f;
        view.isoFocusTotalSeconds = static_cast<float>(rules.iso.focusSeconds);
        view.isoShield = state.isoShield;
        view.isoHandsBusy = iso_hands_busy(state, tick);
        view.isoCastAt = state.isoFocusAt;
        view.fireBlocked = view.isoHandsBusy;
        for (const auto& orb : state.isoOrbs) {
            if (orb.untilTick <= tick) continue;
            view.isoOrbs.push_back(orb);
            ++view.isoOrbCount;
        }
    }
    if (state.agent == AgentId::raze) {
        view.razeCharges = state.rzCharges;
        view.razeLauncher = state.rzEquipAt >= 0 || state.rzFireAt >= 0;
        view.razeUltSeconds = state.rzUntil >= 0 && state.rzUntil > tick
            ? static_cast<float>(static_cast<double>(state.rzUntil - tick) * tick_seconds)
            : 0.f;
        view.razeHandsBusy = raze_hands_busy(state, rules, tick);
        view.razeSatchelActive = state.rzSat.has_value();
        view.razeSatchelArmed = state.rzSat && state.rzSat->armed;
        view.razeUltUsed = state.rzUltUsed;
        view.razeThrowAt = state.rzThrowAt;
        view.razeEquipAt = state.rzEquipAt;
        view.razeQuick = state.rzQuick;
        view.razeFireAt = state.rzFireAt;
        if (state.rzSat) view.razeSatchelPos = state.rzSat->position;
        if (state.rzRocket) view.razeRocketPos = state.rzRocket->position;
        view.razeSatchelBoomPos = state.rzSatchelBoom;
        view.razeSatchelBoomTick = state.rzSatchelBoomTick;
        view.razeRocketBoomPos = state.rzRocketBoom;
        view.razeRocketBoomTick = state.rzRocketBoomTick;
        view.fireBlocked = view.razeHandsBusy;
    }
    return view;
}

namespace {

// agent-kits-v1: port: app/site/local/reyna-kit.mjs
std::int64_t reyna_ticks(double seconds)
{
    return std::max<std::int64_t>(1, static_cast<std::int64_t>(std::ceil(seconds / tick_seconds)));
}

void reyna_add_healing(AbilityState& state, const ReynaRules& rules, double& health, double amount)
{
    if (!(amount > 0)) {
        return;
    }
    const double maxHp = 100.0 + rules.overhealMax;
    const double hp = std::max(0.0, health);
    health = std::min(maxHp, hp + amount);
    state.reOverheal = std::max(0.0, health - 100.0);
}

std::optional<std::size_t> reyna_nearest_orb(const AbilityState& state, const ReynaRules& rules,
                                             std::int64_t tick, Vec3 eye,
                                             const std::function<bool(Vec3, Vec3)>& sight)
{
    std::optional<std::size_t> best;
    double bestDist2 = rules.orbSearchMeters * rules.orbSearchMeters;
    for (std::size_t i = 0; i < state.reOrbs.size(); ++i) {
        const auto& orb = state.reOrbs[i];
        if (orb.untilTick <= tick) {
            continue;
        }
        const double dx = orb.position.x - eye.x;
        const double dy = orb.position.y - eye.y;
        const double dz = orb.position.z - eye.z;
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 <= bestDist2 && (!sight || sight(eye, orb.position))) {
            bestDist2 = d2;
            best = i;
        }
    }
    return best;
}

double reyna_curve(double a, double b, double u, double outTangent, double inTangent, double span)
{
    const double u2 = u * u;
    const double u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * a + (u3 - 2 * u2 + u) * outTangent * span
        + (-2 * u3 + 3 * u2) * b + (u3 - u2) * inTangent * span;
}

} // namespace

void reyna_on_kill(AbilityState& state, const AbilityRules& rules, std::uint64_t actorId,
                   Vec3 actorPos, std::int64_t tick, std::vector<AbilityEvent>& events)
{
    if (!state.enabled || state.agent != AgentId::reyna) {
        return;
    }
    const auto& r = rules.reyna;
    AbilityState::SoulOrb orb{
        actorId,
        {actorPos.x, actorPos.y + r.orbHeightMeters, actorPos.z},
        tick + reyna_ticks(r.orbSeconds),
    };
    std::erase_if(state.reOrbs, [&](const AbilityState::SoulOrb& o) {
        return o.untilTick <= tick || o.id == actorId;
    });
    state.reOrbs.push_back(orb);
    if (state.reEmpressUntil > tick) {
        state.reEmpressUntil = tick + reyna_ticks(r.empressSeconds);
        state.reAutoHealUntil = tick + reyna_ticks(r.empressAutoHealSeconds);
        const double firstTick = r.empressAutoHeal / r.empressAutoHealSeconds * tick_seconds;
        reyna_add_healing(state, r, state.reHealth, firstTick);
        state.reAutoHealLeft = r.empressAutoHeal - firstTick;
    }
    events.push_back({AbilityEventType::charge, AbilitySlot::q,
                      static_cast<int>(state.reOrbs.size()), "soulOrb"});
}

void reyna_damage(AbilityState& state, const AbilityRules& rules, double damage,
                  double& playerHealth, std::int64_t tick)
{
    if (!(damage > 0)) {
        return;
    }
    state.reHealth = playerHealth;
    state.reOverheal = std::max(0.0, playerHealth - 100.0);
    if (state.reOverheal > 0) {
        state.reOverhealUntil = tick + reyna_ticks(rules.reyna.overhealSustainSeconds);
    }
}

bool reyna_protected(const AbilityState& state, std::int64_t tick)
{
    return state.reDismissUntil > tick;
}

bool reyna_hands_busy(const AbilityState& state, std::int64_t tick)
{
    return reyna_protected(state, tick) || state.reRecoveryUntil > tick
        || state.reEmpressCastUntil > tick;
}

bool reyna_fire_blocked(const AbilityState& state, const AbilityRules& rules, std::int64_t tick)
{
    if (reyna_hands_busy(state, tick)) {
        return true;
    }
    // reyna-dismiss-reequip-v4: fire as soon as the gun shows again after Dismiss.
    if (state.reEquipFastAt >= 0) {
        const auto gunBackTicks = static_cast<std::int64_t>(
            std::ceil(rules.reyna.gunBackSeconds * tick_rate - 1e-9));
        if (tick - state.reEquipFastAt < gunBackTicks) {
            return true;
        }
    }
    return false;
}

ReynaMovementMod reyna_movement(const AbilityState& state, const AbilityRules& rules,
                              std::int64_t tick)
{
    if (!reyna_protected(state, tick)) {
        return {1.0, 1.0};
    }
    const double start = static_cast<double>(state.reDismissAt >= 0 ? state.reDismissAt : tick);
    const double u = std::clamp((static_cast<double>(tick) - start) * tick_seconds
                                / rules.reyna.dismissSeconds, 0.0, 1.0);
    if (u <= 0.6) {
        return {2.0, 2.25};
    }
    const double v = (u - 0.6) / 0.4;
    return {
        std::clamp(reyna_curve(2.0, 1.0, v, -0.12323897, -2.9888504, 0.4), 1.0, 2.0),
        std::clamp(reyna_curve(2.25, 1.0, v, -1.25, -4.533293, 0.4), 1.0, 2.25),
    };
}

void step_reyna(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
                bool devourPressed, bool dismissPressed, Vec3 eye,
                const std::function<bool(Vec3, Vec3)>& sight, double& playerHealth,
                std::vector<AbilityEvent>& events)
{
    const auto& r = rules.reyna;
    std::erase_if(state.reOrbs, [&](const AbilityState::SoulOrb& o) { return o.untilTick <= tick; });
    const bool alive = playerHealth > 0 && tick >= state.reEmpressCastUntil;
    const bool wasDismissed = state.reDismissAt >= 0 && state.reDismissUntil <= tick
        && state.reDismissUntil > tick - 1;
    if (wasDismissed) {
        state.reRecoveryUntil = tick + reyna_ticks(r.dismissRecoverySeconds);
        state.reEquipPending = true;
        events.push_back({AbilityEventType::end, AbilitySlot::e, 0, "dismiss"});
    }
    if (state.reEquipPending && !reyna_hands_busy(state, tick)) {
        state.reEquipPending = false;
        state.reEquipFastAt = tick;
        events.push_back({AbilityEventType::swap, AbilitySlot::e, 0, "reequip"});
    }
    const double dismissStart = static_cast<double>(state.reDismissAt >= 0 ? state.reDismissAt : tick);
    if (dismissPressed && reyna_protected(state, tick)
        && (static_cast<double>(tick) - dismissStart) * tick_seconds >= r.dismissReleaseAfterSeconds) {
        state.reDismissUntil = tick;
        state.reRecoveryUntil = tick + reyna_ticks(r.dismissRecoverySeconds);
        state.reEquipPending = true;
        events.push_back({AbilityEventType::end, AbilitySlot::e, 0, "early"});
    } else if (dismissPressed && alive && !reyna_hands_busy(state, tick)) {
        if (const auto idx = reyna_nearest_orb(state, r, tick, eye, sight)) {
            const auto orbId = state.reOrbs[*idx].id;
            state.reOrbs.erase(state.reOrbs.begin() + static_cast<std::ptrdiff_t>(*idx));
            state.reHealActive = false;
            state.reHealLostAt = -1;
            state.reDismissAt = tick;
            state.reDismissUntil = tick + reyna_ticks(r.dismissSeconds);
            events.push_back({AbilityEventType::start, AbilitySlot::e, static_cast<int>(orbId),
                              "dismiss"});
        }
    }
    if (devourPressed && alive && !reyna_hands_busy(state, tick) && state.reCharges > 0) {
        if (const auto idx = reyna_nearest_orb(state, r, tick, eye, sight)) {
            const auto orb = state.reOrbs[*idx];
            state.reOrbs.erase(state.reOrbs.begin() + static_cast<std::ptrdiff_t>(*idx));
            --state.reCharges;
            state.reDevourAt = tick;
            state.reHealActive = true;
            state.reHealPos = orb.position;
            state.reHealUntil = tick + reyna_ticks(r.devourSeconds);
            state.reHealLostAt = -1;
            events.push_back({AbilityEventType::start, AbilitySlot::q, static_cast<int>(orb.id),
                              "devour"});
        }
    }
    if (state.reHealActive) {
        if (tick >= state.reHealUntil || reyna_protected(state, tick)) {
            state.reHealActive = false;
            state.reHealLostAt = -1;
            events.push_back({AbilityEventType::end, AbilitySlot::q, 0, "devour"});
        } else if (sight && !sight(eye, state.reHealPos)) {
            if (state.reHealLostAt < 0) {
                state.reHealLostAt = tick;
            }
            if ((tick - state.reHealLostAt) * tick_seconds >= r.losGraceSeconds) {
                state.reHealActive = false;
                state.reHealLostAt = -1;
                events.push_back({AbilityEventType::end, AbilitySlot::q, 0, "lineOfSight"});
            }
        } else {
            state.reHealLostAt = -1;
            reyna_add_healing(state, r, playerHealth, r.devourHeal / r.devourSeconds * tick_seconds);
            if (state.reOverheal > 0) {
                state.reOverhealUntil = tick + reyna_ticks(r.overhealSustainSeconds);
            }
        }
    }
    if (state.reAutoHealUntil > tick && state.reAutoHealLeft > 0) {
        const double amount = std::min(state.reAutoHealLeft,
            r.empressAutoHeal / r.empressAutoHealSeconds * tick_seconds);
        reyna_add_healing(state, r, playerHealth, amount);
        state.reAutoHealLeft -= amount;
        state.reOverhealUntil = tick + reyna_ticks(r.overhealSustainSeconds);
    }
    if (playerHealth > 100.0 && state.reOverhealUntil >= 0 && tick > state.reOverhealUntil) {
        playerHealth = std::max(100.0, playerHealth - r.overhealDecayPerSecond * tick_seconds);
    }
    state.reOverheal = std::max(0.0, playerHealth - 100.0);
    state.reHealth = playerHealth;
}

namespace {

// agent-kits-v1: port: app/site/local/iso-kit.mjs
double iso_hash(std::int64_t a, std::uint64_t b, int c)
{
    std::int32_t h = static_cast<std::int32_t>(
        static_cast<std::int64_t>(static_cast<std::int32_t>(a)) * 374761393LL
        + static_cast<std::int64_t>(static_cast<std::int32_t>(b)) * 668265263LL
        + static_cast<std::int64_t>(c) * 2147483647LL);
    h = static_cast<std::int32_t>(
        static_cast<std::uint32_t>(h ^ (static_cast<std::uint32_t>(h) >> 13)) * 1274126177u);
    const std::uint32_t u = static_cast<std::uint32_t>(h) ^ (static_cast<std::uint32_t>(h) >> 16);
    return static_cast<double>(u) / 4294967296.0;
}

AbilityState::IsoOrb iso_spawn_orb(
    AbilityState& state, const IsoRules& r, std::int64_t tick, const IsoKillTarget& actor, Vec3 eye,
    const std::function<bool(Vec3, Vec3)>& sight,
    const std::function<std::optional<double>(Vec3, Vec3, double)>& ray)
{
    const Vec3 victim{actor.position.x, actor.position.y + r.victimHeight, actor.position.z};
    const std::uint64_t id = ++state.isoOrbN;
    const auto rnd = [&](int k) { return iso_hash(tick, id, k); };
    const double offset = rnd(1) <= r.centerProbability ? r.angleRange / 2.0
        : (rnd(2) <= 0.5 ? 0.0 : r.angleRange);
    const int steps = std::max(1, static_cast<int>(std::floor((180.0 - r.angleRange) / r.angleInterval)) - 1);
    const double start = offset + (1 + std::min(steps - 1, static_cast<int>(std::floor(rnd(3) * steps)))) * r.angleInterval;
    const int inc = static_cast<int>(std::floor(r.angleRange / std::max(1, r.extraAngles)));
    double fx = victim.x - eye.x;
    double fz = victim.z - eye.z;
    const double fl = std::hypot(fx, fz);
    if (fl > 0) { fx /= fl; fz /= fl; } else { fx = 0; fz = 1; }
    std::vector<Vec3> spots;
    constexpr double degToRad = 3.14159265358979323846 / 180.0;
    for (int k = 0; k <= r.extraAngles; ++k) {
        const double deg = std::fmod(k * inc + start, 180.0) - 90.0;
        const double a = deg * degToRad;
        const Vec3 dir{-fz * std::sin(a), std::cos(a), fx * std::sin(a)};
        const auto hit = ray ? ray(victim, dir, r.orbMaxMeters) : std::nullopt;
        const double d = hit.value_or(r.orbMaxMeters) - r.orbSize;
        if (d >= r.orbMinMeters) {
            spots.push_back({dir.x * d, dir.y * d, dir.z * d});
        }
    }
    std::optional<Vec3> spot;
    for (std::size_t i = 0; i < spots.size() && i < 64; ++i) {
        const Vec3 o = spots[i];
        const Vec3 at{victim.x + o.x, victim.y + o.y, victim.z + o.z};
        if (!sight || sight(eye, at)) {
            spot = at;
            break;
        }
        const double len = std::hypot(o.x, o.y, o.z);
        if (len - r.orbSize >= r.orbMinMeters) {
            const double scale = (len - r.orbSize) / len;
            spots.push_back({o.x * scale, o.y * scale, o.z * scale});
        }
    }
    const AbilityState::IsoOrb orb{id, spot.value_or(victim), tick + reyna_ticks(r.orbSeconds)};
    state.isoOrbs.push_back(orb);
    return orb;
}

} // namespace

bool iso_focused(const AbilityState& state, std::int64_t tick)
{
    return state.isoFocusUntil > tick;
}

bool iso_hands_busy(const AbilityState& state, std::int64_t tick)
{
    return state.isoCastUntil > tick;
}

void step_iso(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
              bool activatePressed, double playerHealth, std::vector<AbilityEvent>& events)
{
    const auto& r = rules.iso;
    for (auto it = state.isoOrbs.begin(); it != state.isoOrbs.end();) {
        if (it->untilTick > tick) {
            ++it;
        } else {
            events.push_back({AbilityEventType::end, AbilitySlot::e, static_cast<int>(it->id),
                              "isoOrbTimeout"});
            it = state.isoOrbs.erase(it);
        }
    }
    if (state.isoFocusUntil == tick) {
        events.push_back({AbilityEventType::end, AbilitySlot::e, 0, "isoFocusEnd"});
        if (state.isoShield) {
            state.isoShield = false;
            events.push_back({AbilityEventType::end, AbilitySlot::e, 0, "isoShieldTimeout"});
        }
    }
    if (activatePressed && playerHealth > 0 && !iso_focused(state, tick)
        && !iso_hands_busy(state, tick) && state.isoCharges > 0) {
        --state.isoCharges;
        state.isoFocusAt = tick;
        state.isoCastUntil = tick + reyna_ticks(r.castSeconds);
        state.isoFocusUntil = tick + reyna_ticks(r.focusSeconds);
        state.isoShield = true;
        state.isoShieldAt = tick;
        events.push_back({AbilityEventType::start, AbilitySlot::e, state.isoCharges, "isoFocusStart"});
        events.push_back({AbilityEventType::start, AbilitySlot::e, 1, "isoShieldForm"});
    }
}

bool iso_absorb(AbilityState& state, std::int64_t tick, double damage)
{
    if (!(damage > 0) || !state.isoShield) {
        return false;
    }
    state.isoShield = false;
    state.isoBreakAt = tick;
    return true;
}

std::vector<std::size_t> iso_after_tick(
    AbilityState& state, const AbilityRules& rules, std::int64_t tick,
    std::span<const IsoShotRay> shots, std::span<const IsoKillTarget> kills, Vec3 eye,
    const std::function<bool(Vec3, Vec3)>& sight,
    const std::function<std::optional<double>(Vec3, Vec3, double)>& ray,
    std::vector<AbilityEvent>& events)
{
    const auto& r = rules.iso;
    std::vector<std::size_t> orbOnlyShots;
    if (!state.isoOrbs.empty()) {
        for (std::size_t si = 0; si < shots.size(); ++si) {
            const auto& s = shots[si];
            const double dl = std::hypot(s.direction.x, s.direction.y, s.direction.z);
            const double inv = dl > 0 ? 1.0 / dl : 1.0;
            const Vec3 d{s.direction.x * inv, s.direction.y * inv, s.direction.z * inv};
            double bestT = std::numeric_limits<double>::infinity();
            if (s.hasHitPoint && !s.hitActor) {
                bestT = std::hypot(s.hitPoint.x - s.origin.x, s.hitPoint.y - s.origin.y,
                                   s.hitPoint.z - s.origin.z) + 0.05;
            }
            std::optional<std::size_t> bestIdx;
            for (std::size_t oi = 0; oi < state.isoOrbs.size(); ++oi) {
                const auto& orb = state.isoOrbs[oi];
                const double ox = orb.position.x - s.origin.x;
                const double oy = orb.position.y - s.origin.y;
                const double oz = orb.position.z - s.origin.z;
                const double t = ox * d.x + oy * d.y + oz * d.z;
                if (t < 0) continue;
                const double px = ox - d.x * t, py = oy - d.y * t, pz = oz - d.z * t;
                if (px * px + py * py + pz * pz > r.orbHitRadius * r.orbHitRadius) continue;
                if (t < bestT) { bestT = t; bestIdx = oi; }
            }
            if (!bestIdx) continue;
            if (!s.hitActor) orbOnlyShots.push_back(si);
            const auto orb = state.isoOrbs[*bestIdx];
            state.isoOrbs.erase(state.isoOrbs.begin() + static_cast<std::ptrdiff_t>(*bestIdx));
            const bool refresh = state.isoShield;
            state.isoShield = true;
            state.isoShieldAt = tick;
            state.isoFocusUntil = tick + reyna_ticks(r.focusSeconds);
            events.push_back({AbilityEventType::refill, AbilitySlot::e, static_cast<int>(orb.id),
                              refresh ? "isoShieldRefresh" : "isoShieldForm"});
            if (state.isoOrbs.empty()) break;
        }
    }
    for (const auto& k : kills) {
        if (state.isoCharges < r.charges) {
            ++state.isoKills;
            if (state.isoKills >= r.killsToRecharge) {
                state.isoKills = 0;
                state.isoCharges = r.charges;
                events.push_back({AbilityEventType::charge, AbilitySlot::e, state.isoCharges,
                                  "isoRecharge"});
            }
        }
        if (!iso_focused(state, tick)) continue;
        const auto orb = iso_spawn_orb(state, r, tick, k, eye, sight, ray);
        events.push_back({AbilityEventType::start, AbilitySlot::e, static_cast<int>(orb.id),
                          "isoOrbSpawn"});
    }
    return orbOnlyShots;
}

namespace {

// agent-kits-v1: port: app/site/local/raze-kit.mjs
double raze_len(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

Vec3 raze_unit(Vec3 v)
{
    const double d = raze_len(v);
    return d < 1e-9 ? Vec3{0, 0, 0} : Vec3{v.x / d, v.y / d, v.z / d};
}

Vec3 raze_view(const PlayerState& p, double upRad = 0.0)
{
    const double pitch = std::min(1.5707963267948966, p.view.pitch + upRad);
    const double c = std::cos(pitch);
    return {-std::sin(p.view.yaw) * c, std::sin(pitch), -std::cos(p.view.yaw) * c};
}

double raze_cubic(double t, double a, double b, double la, double tb)
{
    t = std::clamp(t, 0.0, 1.0);
    const double t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * a + (t3 - 2 * t2 + t) * la
        + (3 * t2 - 2 * t3) * b + (t3 - t2) * tb;
}

double raze_half_height(const RazeRules& r, const PlayerState& p)
{
    return r.capsuleHalf - 0.3 * p.crouchAmount;
}

double raze_pitch_forgiveness(double deg)
{
    return raze_cubic((deg + 88.0) / 176.0, -90.0, 90.0, 0.0, 0.0);
}

Vec3 raze_applied_force(Vec3 v, Vec3 dir, double strength, double knockUp, double horizontal,
                        const std::function<double(double)>& curve)
{
    const double s = strength * curve((v.x * dir.x + v.y * dir.y + v.z * dir.z) / strength);
    const double up = knockUp * curve(raze_unit(v).y);
    return {v.x + dir.x * s * horizontal, v.y + dir.y * s + up, v.z + dir.z * s * horizontal};
}

Vec3 raze_satchel_velocity(const RazeRules& r, Vec3 v, Vec3 centre, Vec3 source, double jumpHeight)
{
    const Vec3 d = raze_unit({centre.x - source.x, centre.y - source.y, centre.z - source.z});
    constexpr double degToRad = 3.14159265358979323846 / 180.0;
    const double pitch = raze_pitch_forgiveness(std::asin(std::clamp(d.y, -1.0, 1.0)) / degToRad) * degToRad;
    const double yaw = std::atan2(d.z, d.x);
    const double c = std::cos(pitch);
    const Vec3 dir{std::cos(yaw) * c, std::sin(pitch), std::sin(yaw) * c};
    const double fade = 1.0 - std::clamp(jumpHeight / r.knockUpFadeHeight, 0.0, 1.0);
    return raze_applied_force(v, dir, r.strength, r.knockUp * fade, r.horizontal,
                              [](double x) { return 1.0 - std::clamp(x, -1.0, 1.0); });
}

Vec3 raze_rocket_velocity(const RazeRules& r, Vec3 v, Vec3 look)
{
    return raze_applied_force(v, {-look.x, -look.y, -look.z}, r.ultStrength, r.ultKnockUp, 1.0,
                              [](double x) {
                                  return 1.75 + (std::clamp(x, -1.0, 1.0) + 1.0) / 2.0 * (0.2 - 1.75);
                              });
}

void raze_launch(AbilityState& state, PlayerState& player, Vec3 v, bool ult, std::int64_t tick)
{
    player.velocity = v;
    if (v.y > 0) {
        if (player.grounded) {
            player.jumpStartY = player.position.y;
            player.jumpHighY = player.position.y;
        }
        player.grounded = false;
    }
    state.rzMods.push_back({ult, tick});
    if (state.rzMods.size() > 4) {
        state.rzMods.erase(state.rzMods.begin(),
                           state.rzMods.begin() + static_cast<std::ptrdiff_t>(state.rzMods.size() - 4));
    }
}

double raze_to_capsule(const RazeRules& r, Vec3 point, Vec3 feet, double half)
{
    const double seg = half - r.capsuleRadius;
    const double cy = feet.y + half;
    const double dy = std::max(0.0, std::abs(point.y - cy) - seg);
    return std::max(0.0, std::hypot(point.x - feet.x, dy, point.z - feet.z) - r.capsuleRadius);
}

} // namespace

double raze_rocket_speed(const RazeRules& rules, double ageSeconds)
{
    const auto& keys = rules.rocketSpeed;
    if (keys.empty()) return 5.0;
    if (ageSeconds <= keys.front().time) return keys.front().value;
    for (std::size_t k = 1; k < keys.size(); ++k) {
        if (ageSeconds <= keys[k].time) {
            const auto& a = keys[k - 1];
            const auto& b = keys[k];
            const double dt = b.time - a.time;
            const double u = dt > 0 ? (ageSeconds - a.time) / dt : 1.0;
            if (!a.cubic) {
                return a.value + (b.value - a.value) * u;
            }
            const double u2 = u * u, u3 = u2 * u;
            return (2 * u3 - 3 * u2 + 1) * a.value
                + (u3 - 2 * u2 + u) * dt * a.leave
                + (-2 * u3 + 3 * u2) * b.value
                + (u3 - u2) * dt * b.arrive;
        }
    }
    return keys.back().value;
}

bool raze_hands_busy(const AbilityState& state, const AbilityRules& rules, std::int64_t tick)
{
    return state.rzEquipAt >= 0 || state.rzFireAt >= 0 || state.rzAwayAt > tick
        || (state.rzThrowAt >= 0 && tick - state.rzThrowAt < ticks_for(rules.raze.unequipDelay));
}

bool raze_holster(AbilityState& state)
{
    if (state.rzEquipAt >= 0 && state.rzFireAt < 0) {
        state.rzEquipAt = -1;
        return true;
    }
    return false;
}

std::optional<RazeMoveMods> raze_mods(const AbilityState& state, const AbilityRules& rules,
                                      std::int64_t tick)
{
    const auto& r = rules.raze;
    std::optional<RazeMoveMods> out;
    for (const auto& m : state.rzMods) {
        const double span = m.ult ? r.ultForceSeconds : r.forceSeconds;
        const double u = static_cast<double>(tick - m.at) * tick_seconds / span;
        if (u < 0 || u >= 1.0) continue;
        if (!out) out = RazeMoveMods{};
        if (!m.ult) {
            out->accel *= raze_cubic(u, 0.2, 1.0, 1.3245, 0.0);
            out->friction *= raze_cubic(u, 0.4, 1.0, 0.0, 1.1383231);
            out->braking *= raze_cubic(u, 0.0, 1.0, 0.0, 3.0147748);
            out->decay = raze_cubic(u, -0.05, 0.0, 0.0, 0.0);
        } else {
            out->accel *= raze_cubic(u, 2.0, 1.0, 0.0, 0.0);
            out->friction *= raze_cubic(u, 0.0, 1.0, 0.0, 3.5054529);
            out->braking *= raze_cubic(u, 0.0, 1.0, 0.0, 3.1683908);
            out->decay = raze_cubic(u, -0.07, 0.0, 0.0, 0.0);
        }
    }
    return out;
}

void step_raze(AbilityState& state, const AbilityRules& rules, std::int64_t tick,
               bool qPressed, bool xPressed, bool fireHeld, bool limited,
               PlayerState& player, Vec3 eye,
               const std::function<std::optional<RazeRayHit>(Vec3, Vec3, double)>& ray,
               const std::function<void(Vec3, double, double, double, double)>& hurt,
               std::vector<AbilityEvent>& events)
{
    const auto& r = rules.raze;
    const bool pressed = fireHeld && !state.rzHeld;
    state.rzHeld = fireHeld;
    if (pressed) state.rzPressAt = tick;
    std::erase_if(state.rzMods, [&](const AbilityState::RazeMod& m) {
        return static_cast<double>(tick - m.at) * tick_seconds >= r.forceSeconds;
    });
    const bool alive = state.reHealth > 0;

    if (state.rzSat) {
        auto& s = *state.rzSat;
        if (!s.stuck && tick > s.born) {
            const Vec3 move{
                s.velocity.x * tick_seconds,
                s.velocity.y * tick_seconds - 0.5 * r.throwGravity * tick_seconds * tick_seconds,
                s.velocity.z * tick_seconds,
            };
            const double L = raze_len(move);
            const Vec3 d = raze_unit(move);
            const auto hit = ray ? ray(s.position, d, L + r.radius) : std::nullopt;
            if (hit && hit->t <= L + r.radius) {
                Vec3 n = hit->normal;
                if (n.x * d.x + n.y * d.y + n.z * d.z > 0) n = {-n.x, -n.y, -n.z};
                s.position.x += d.x * hit->t + n.x * r.radius;
                s.position.y += d.y * hit->t + n.y * r.radius;
                s.position.z += d.z * hit->t + n.z * r.radius;
                s.normal = n;
                s.stuck = true;
                s.stuckAt = tick;
                events.push_back({AbilityEventType::start, AbilitySlot::q, static_cast<int>(s.id),
                                  "razeSatchelStick"});
            } else {
                s.position.x += move.x;
                s.position.y += move.y;
                s.position.z += move.z;
                s.velocity.y -= r.throwGravity * tick_seconds;
            }
        }
        if (s.stuck && !s.armed && tick - s.stuckAt >= ticks_for(r.armSeconds)) {
            s.armed = true;
            events.push_back({AbilityEventType::charge, AbilitySlot::q, static_cast<int>(s.id),
                              "razeSatchelArmed"});
        }
    }

    const auto boom = [&] {
        const auto& s = *state.rzSat;
        const Vec3 at = s.position;
        const double half = raze_half_height(r, player);
        const Vec3 c{player.position.x, player.position.y + half, player.position.z};
        const Vec3 from{at.x + s.normal.x * 0.05, at.y + s.normal.y * 0.05, at.z + s.normal.z * 0.05};
        const auto clear = [&](Vec3 to) {
            if (!ray) return true;
            const Vec3 v{to.x - from.x, to.y - from.y, to.z - from.z};
            const double L = raze_len(v);
            if (L < 0.1) return true;
            const auto h = ray(from, raze_unit(v), L);
            return !h || h->t >= L - 0.05;
        };
        const bool reach = raze_to_capsule(r, at, player.position, half) <= r.blastRadius
            && (clear(c) || clear({c.x, player.position.y + 0.1, c.z})
                || clear({c.x, player.position.y + 2.0 * half - 0.1, c.z}));
        if (alive && reach) {
            const double height = player.grounded ? 0.0
                : std::max(0.0, player.position.y - player.jumpStartY);
            raze_launch(state, player, raze_satchel_velocity(r, player.velocity, c, at, height),
                        false, tick);
        }
        if (s.armed && hurt) {
            hurt(from, r.blastRadius, r.damageInner, r.damageBase, r.damageMin);
        }
        state.rzSatchelBoom = at;
        state.rzSatchelBoomTick = tick;
        state.rzSatchelBoomArmed = s.armed;
        events.push_back({AbilityEventType::end, AbilitySlot::q, reach ? 1 : 0, "razeSatchelBoom"});
        state.rzSat.reset();
        state.rzBoomAt = tick;
    };

    if (state.rzSat && (tick - state.rzSat->born >= ticks_for(r.satchelLife)
        || (qPressed && alive && tick - state.rzSat->born >= ticks_for(r.throttle)))) {
        boom();
    } else if (qPressed && alive && !state.rzSat && state.rzCharges > 0) {
        const std::int64_t ready = std::max(
            state.rzThrowAt < 0 ? std::numeric_limits<std::int64_t>::lowest() / 2
                                : state.rzThrowAt + ticks_for(r.unequipDelay),
            state.rzBoomAt < 0 ? std::numeric_limits<std::int64_t>::lowest() / 2 : state.rzBoomAt)
            + ticks_for(r.throttle);
        if (tick >= ready && state.rzFireAt < 0 && state.rzAwayAt <= tick) {
            if (state.rzEquipAt >= 0) {
                state.rzEquipAt = -1;
                state.rzBack = true;
            }
            if (limited) --state.rzCharges;
            constexpr double degToRad = 3.14159265358979323846 / 180.0;
            const Vec3 d = raze_view(player, r.throwArcDeg * degToRad);
            const Vec3 f = raze_view(player);
            const auto hit = ray ? ray(eye, f, r.throwOffset) : std::nullopt;
            const double k = hit ? std::max(0.0, hit->t - r.radius) : r.throwOffset;
            state.rzThrowAt = tick;
            state.rzSat = AbilityState::RazeSatchel{
                ++state.rzN,
                tick,
                {eye.x + f.x * k, eye.y + f.y * k, eye.z + f.z * k},
                {d.x * r.throwSpeed + player.velocity.x * r.throwInherit,
                 d.y * r.throwSpeed + player.velocity.y * r.throwInherit,
                 d.z * r.throwSpeed + player.velocity.z * r.throwInherit},
            };
            events.push_back({AbilityEventType::start, AbilitySlot::q, static_cast<int>(state.rzN),
                              "razeSatchelThrow"});
        }
    }

    const bool on = state.rzUntil >= 0;
    if (state.rzBack && (!on || !alive)) state.rzBack = false;
    const bool launcherOut = state.rzEquipAt >= 0 || state.rzFireAt >= 0;
    if (state.rzBack && !launcherOut && tick - state.rzThrowAt >= ticks_for(r.unequipDelay)) {
        state.rzBack = false;
        state.rzEquipAt = tick;
        state.rzQuick = true;
        events.push_back({AbilityEventType::swap, AbilitySlot::x, 1, "razeUltReequip"});
    }
    if (xPressed && alive && !launcherOut && !raze_hands_busy(state, rules, tick)) {
        if (on) {
            state.rzEquipAt = tick;
            state.rzQuick = true;
            events.push_back({AbilityEventType::swap, AbilitySlot::x, 0, "razeUltReequip"});
        } else if (!limited || !state.rzUltUsed) {
            state.rzUntil = tick + ticks_for(r.ultSeconds);
            state.rzUltAt = tick;
            state.rzEquipAt = tick;
            state.rzQuick = false;
            state.rzUltUsed = true;
            events.push_back({AbilityEventType::start, AbilitySlot::x, 0, "razeUltEquip"});
        }
    }
    const bool equipped = state.rzEquipAt >= 0 && state.rzFireAt < 0
        && tick - state.rzEquipAt >= ticks_for(state.rzQuick ? r.quickEquipSeconds : r.equipSeconds);
    if (fireHeld && equipped && alive && state.rzUntil >= 0 && tick < state.rzUntil
        && (pressed || (state.rzPressAt >= 0 && state.rzPressAt >= state.rzUltAt))) {
        const Vec3 look = raze_view(player);
        state.rzFireAt = tick;
        state.rzUntil = -1;
        state.rzRocket = AbilityState::RazeRocket{++state.rzN, tick, 0.0, eye, look};
        events.push_back({AbilityEventType::shot, AbilitySlot::x, static_cast<int>(state.rzN),
                          "razeRocketFire"});
        raze_launch(state, player, raze_rocket_velocity(r, player.velocity, look), true, tick);
    }
    if (state.rzUntil >= 0 && tick >= state.rzUntil) {
        state.rzUntil = -1;
        if (state.rzEquipAt >= 0) {
            state.rzEquipAt = -1;
            state.rzAwayAt = tick + ticks_for(r.timeoutSeconds);
        }
        events.push_back({AbilityEventType::end, AbilitySlot::x, 0, "razeUltTimeout"});
    }
    if (state.rzFireAt >= 0 && tick - state.rzFireAt >= ticks_for(r.fireSeconds + r.afterFireSeconds)) {
        state.rzFireAt = -1;
        state.rzEquipAt = -1;
    }

    if (state.rzRocket && tick > state.rzRocket->born) {
        auto& rk = *state.rzRocket;
        const double d = raze_rocket_speed(r, rk.age + tick_seconds * 0.5) * tick_seconds;
        const auto hit = ray ? ray(rk.position, rk.direction, d) : std::nullopt;
        const double k = hit ? hit->t : d;
        rk.age += tick_seconds;
        rk.position.x += rk.direction.x * k;
        rk.position.y += rk.direction.y * k;
        rk.position.z += rk.direction.z * k;
        if (hit.has_value() || rk.age >= r.rocketLife) {
            const Vec3 at = rk.position;
            const Vec3 from{at.x - rk.direction.x * 0.05, at.y - rk.direction.y * 0.05,
                            at.z - rk.direction.z * 0.05};
            if (hurt) hurt(from, r.rocketRadius, r.rocketInner, r.rocketMax, r.rocketMin);
            state.rzRocketBoom = at;
            state.rzRocketBoomTick = tick;
            state.rzRocket.reset();
            events.push_back({AbilityEventType::end, AbilitySlot::x, 0, "razeRocketBoom"});
        }
    }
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
