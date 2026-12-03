#include "av/sim/abilities.hpp"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>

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
double updraft_curve(double time)
{
    time = std::clamp(time, 0.0, 1.0);
    if (time >= 0.35) {
        return 0.1 + (time - 0.35) / 0.65 * 0.9;
    }
    const double u = time / 0.35;
    const double u2 = u * u;
    const double u3 = u2 * u;
    return (u3 - 2 * u2 + u) * 0.35 * 0.5681018 + (-2 * u3 + 3 * u2) * 0.1
        + (u3 - u2) * 0.35 * 0.6187686;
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

// port: app/site/local/jett-glide.mjs (stepGlideVelocity) @f74986c
void glide_velocity(AbilityState& state, const GlideRules& glide, const MovementInput& input,
                    PlayerState& player, double runSpeed, double dt)
{    if (!state.glideForce) {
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
    const double step = std::min(dt, 1 / glide.response);
    player.velocity.x += fx * step;
    player.velocity.y += fy * step;
    player.velocity.z += fz * step;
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
    AbilityRules rules;
    if (!ruleset.contains("abilities")) {
        rules.enabled = false;
        return rules;
    }
    const auto& doc = ruleset.at("abilities");
    rules.enabled = doc.value("enabled", true);
    if (const auto jett = doc.find("jett"); jett != doc.end()) {
        auto& out = rules.jett;
        out.unlimited = jett->value("unlimited", true);
        out.bladestorm = jett->value("bladestorm", true);
        out.bladestormWeapon = jett->value("bladestormWeapon", std::string("bladestorm"));
        out.bladestormKnives = jett->value("bladestormKnives", 5);
        if (const auto it = jett->find("tailwind"); it != jett->end()) {
            auto& t = out.tailwind;
            t.enabled = it->value("enabled", true);
            t.primingTicks = ticks_for(it->value("primingSeconds", 1.0));
            t.primedTicks = ticks_for(it->value("primedSeconds", 7.5));
            t.bonusTicks = ticks_for(it->value("bonusSeconds", 0.2));
            t.dashStateTicks = ticks_for(it->value("stateSeconds", 0.45));
            t.forceTicks = ticks_for(it->value("forceSeconds", 0.45));
            t.brakingStart = it->value("brakingStart", 0.85);
            t.stopSeconds = it->value("stopSeconds", 0.15);
            t.baseSpeed = it->value("baseSpeed", 45.0);
            t.accel = it->value("accel", 1000.0);
            t.stopAccel = it->value("stopAccel", 270.0);
            t.stopLateralDecel = it->value("stopLateralDecel", 500.0);
            t.minAngleToStopDeg = it->value("minAngleToStopDeg", 50.0);
            t.maxCharges = it->value("maxCharges", 1);
            t.killsToRecharge = it->value("killsToRecharge", 2);
            t.gain = it->value("gain", 0.945);
            for (const auto& point : it->value("speedCurve", json::array())) {
                t.speedCurve.push_back({point.at(0).get<double>(), point.at(1).get<double>()});
            }
        }
        if (const auto it = jett->find("updraft"); it != jett->end()) {
            auto& u = out.updraft;
            u.enabled = it->value("enabled", true);
            u.recoverySeconds = it->value("recoverySeconds", 0.6);
            u.startSeconds = it->value("startSeconds", 0.1);
            u.endSeconds = it->value("endSeconds", 0.35);
            u.groundSpeed = it->value("groundSpeed", 11.5);
            u.airSpeed = it->value("airSpeed", 7.0);
            u.heightMeters = it->value("heightMeters", 2.0);
            u.maxImpulse = it->value("maxImpulse", 20.0);
            u.horizontalForce = it->value("horizontalForce", 10.0);
            u.maxCharges = it->value("maxCharges", 1);
        }
        if (const auto it = jett->find("glide"); it != jett->end()) {
            auto& g = out.glide;
            g.enabled = it->value("enabled", true);
            g.gravityScale = it->value("gravityScale", 0.06);
            g.maxSpeedRatio = it->value("maxSpeedRatio", 0.8);
            g.baseSpeed = it->value("baseSpeed", 5.2);
            g.maxDownwardSpeed = it->value("maxDownwardSpeed", -2.1);
            g.maxAcceleration = it->value("maxAcceleration", 5.5);
            g.response = it->value("response", 30.0);
            g.minimumFloorDistance = it->value("minimumFloorDistance", 0.35);
            g.wallDisableSeconds = it->value("wallDisableSeconds", 0.1);
        }
    }
    if (const auto neon = doc.find("neon"); neon != doc.end()) {
        auto& out = rules.neon;
        out.sprint = neon->value("sprint", true);
        out.slide = neon->value("slide", true);
        out.unlimited = neon->value("unlimited", true);
        out.sprintSpeed = neon->value("sprintSpeed", 1.35);
        out.unarmedRunSpeed = neon->value("unarmedRunSpeed", 6.75);
        out.equipSeconds = neon->value("equipSeconds", 0.6);
        out.unequipSeconds = neon->value("unequipSeconds", 0.2);
        out.slideSpeed = neon->value("slideSpeed", 12.0);
        out.slideSeconds = neon->value("slideSeconds", 0.6);
        out.slideMinSpeed = neon->value("slideMinSpeed", 3.0);
        out.slideBufferSeconds = neon->value("slideBufferSeconds", 0.1);
    }
    if (const auto chamber = doc.find("chamber"); chamber != doc.end()) {
        auto& out = rules.chamber;
        out.headhunter = chamber->value("headhunter", true);
        out.tourdeforce = chamber->value("tourdeforce", true);
        out.unlimited = chamber->value("unlimited", true);
        out.headhunterWeapon = chamber->value("headhunterWeapon", std::string("headhunter"));
        out.tourdeforceWeapon = chamber->value("tourdeforceWeapon", std::string("tourdeforce"));
    }
    return rules;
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
    const auto event = [&](AbilityEventType type, AbilitySlot slot, int amount,
                           std::string_view reason = {}) {
        step.events.push_back({type, slot, amount, reason});
    };

    if (state.agent == AgentId::jett) {
        const auto& jett = rules.jett;
        const auto& tailwind = jett.tailwind;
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
            }
        }
        const auto& updraft = jett.updraft;
        if (updraft.enabled && input.qPressed && state.agent == AgentId::jett) {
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
                const double desired = updraft_curve(upTime / updraft.endSeconds)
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
            step.runSpeedMultiplier *= glide.maxSpeedRatio;
            glide_velocity(state, glide, movement, player, weaponRunSpeed, tick_seconds);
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

    // Blade Storm is the Jett ultimate, toggled on the same slot.
    if (state.agent == AgentId::jett && input.xPressed && rules.jett.bladestorm) {
        step.weapon = AbilityWeaponRequest::bladeStorm;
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

void ability_reset(AbilityState& state, const AbilityRules& rules)
{
    state.tailwindPhase = 0;
    state.tailwindSince = 0;
    state.tailwindStopAt = -1;
    state.tailwindForce = false;
    state.updraftAt = -1;
    state.updraftUntil = 0;
    state.gliding = false;
    state.glideForce = false;
    state.glideBlockedUntil = 0;
    state.bladeBurst = false;
    state.highGear = false;
    state.highGearOff = -1;
    state.slideAt = -1;
    state.slideBuffer = -1;
    state.crouchHeld = false;
    state.groundLast = true;
    state.tailwindCharges = rules.jett.tailwind.maxCharges;
    state.tailwindKills = 0;
    state.updraftCharges = rules.jett.updraft.maxCharges;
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

double ability_run_speed(const AbilityState& state, const AbilityRules& rules,
                         double weaponRunSpeed)
{
    if (state.enabled && state.agent == AgentId::neon && state.highGear
        && state.slideAt < 0
        && state.highGearAt >= 0
        && state.highGearOff < 0) {
        return rules.neon.unarmedRunSpeed * rules.neon.sprintSpeed;
    }
    return weaponRunSpeed;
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
