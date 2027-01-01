#include "drill_hunter.hpp"
#include "drill_runtime.hpp"

#include <algorithm>
#include <glm/geometric.hpp>
#include <numbers>

namespace av::sim::drill_detail {
namespace {

constexpr Vec3 up{0, 1, 0};
constexpr double never = -1;

// port: app/site/next/js/BiMsX6Xn.js (beautified 6457-6479, 44234-44269) @f74986c
double route_speed(double speed, double cap, int wish, const Settings& settings)
{
    const double ratio = std::max(0.0, cap) / settings.maxSpeed;
    const double friction = std::max(settings.friction * speed, settings.frictionMin * ratio);
    const double braking = wish == 0 ? settings.braking * ratio : 0;
    double next = std::max(0.0, speed - (friction + braking) * tick_seconds);
    next += wish * settings.accel * ratio * tick_seconds;
    if (next > cap) {
        next -= std::min(settings.aboveMaxDecay * tick_seconds, next - cap);
    }
    return next;
}

double stop_distance(double speed, double cap, const Settings& settings)
{
    double distance = speed * tick_seconds;
    for (int step = 0; step < 256 && speed > 0; ++step) {
        speed = route_speed(speed, cap, 0, settings);
        distance += speed * tick_seconds;
    }
    return distance;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 44189-44335) @f74986c
void follow_base(Bot& bot, RouteState& state, std::span<const ScenePoint> route, double cap,
            bool loop, std::size_t stop, bool brakeAtStop, bool runThrough,
            bool terrain, const Frame& frame, bool forceBrake = false)
{
    if (state.finished || route.size() < 2) {
        return;
    }
    cap *= bot.speedScale;
    const auto& settings = frame.settings;
    const bool last = state.index == stop || (!loop && state.index + 1 == route.size());
    const Vec3 delta = point(route[state.index]) - bot.view.position;
    const double distance = terrain ? std::hypot(delta.x, delta.z) : glm::length(delta);
    const double base = state.speed;
    const double braking = route_speed(base, cap, 0, settings);
    double speed = route_speed(base, cap, 1, settings);
    if (bot.combatHold || forceBrake) {
        speed = braking;
    } else if (last && brakeAtStop && distance < stop_distance(speed, cap, settings)) {
        double low = std::min(speed, braking);
        double high = std::max(speed, braking);
        if (stop_distance(low, cap, settings) < distance) {
            for (int attempt = 0; attempt < 40; ++attempt) {
                const double middle = (low + high) / 2;
                if (stop_distance(middle, cap, settings) > distance) {
                    high = middle;
                } else {
                    low = middle;
                }
            }
        }
        speed = low;
    } else if (last && !runThrough && !brakeAtStop
               && distance <= stop_distance(braking, cap, settings)) {
        speed = braking;
    }
    state.speed = speed;
    double budget = speed * tick_seconds;
    if (last && brakeAtStop && speed <= 0 && distance <= settings.stopEpsilon) {
        budget = distance;
        if (!terrain) {
            bot.view.position = point(route[state.index]);
            state.finished = true;
            return;
        }
    }
    const auto old = bot.view.position;
    for (int segment = 0; segment < 8 && (budget > 0 || terrain); ++segment) {
        const auto target = point(route[state.index]);
        const auto difference = target - bot.view.position;
        const double length = terrain ? std::hypot(difference.x, difference.z)
                                      : glm::length(difference);
        if (length > budget) {
            bot.view.position += difference * (budget / length);
            break;
        }
        bot.view.position = target;
        budget -= length;
        if (state.index == stop || (!loop && state.index + 1 == route.size())) {
            state.finished = true;
            state.speed = 0;
            break;
        }
        state.index = (state.index + 1) % route.size();
    }
    if (terrain) {
        Vec3 probe = bot.view.position;
        probe.y = old.y;
        if (const auto floor = ground(frame, probe, settings.groundFollow,
                                      settings.groundFollow)) {
            bot.view.position.y = *floor;
            state.airborne = false;
            state.vertical = 0;
        } else if (ground(frame, probe, 0, settings.groundDown)) {
            state.airborne = true;
            const double next = state.vertical - settings.gravity * tick_seconds;
            bot.view.position.y = old.y + (state.vertical + next) * tick_seconds / 2;
            state.vertical = next;
        }
    }
}

void follow(Bot& bot, RouteState& state, std::span<const ScenePoint> route, double cap,
            bool loop, std::size_t stop, bool brakeAtStop, bool runThrough,
            bool terrain, const Frame& frame, bool forceBrake = false)
{
    std::optional<std::array<double, 4>> lane;
    auto& facing = &state == &bot.strafe ? bot.strafeFacing : bot.routeFacing;
    for (const auto& entry : bot.actor->behaviors) {
        const nlohmann::json* extras = nullptr;
        if (const auto* value = entry.as<StrafeBehavior>(); value && &state == &bot.strafe) {
            if (value->extras.value("facePlayer", false)) {
                lane = std::array<double, 4>{0, 1, std::cos(bot.homeYaw), -std::sin(bot.homeYaw)};
            }
        } else if (const auto* value = entry.as<CrossBehavior>(); value && &state == &bot.cross) {
            extras = &value->extras;
        } else if (const auto* value = entry.as<PathBehavior>(); value && &state == &bot.path) {
            extras = &value->extras;
        }
        if (extras && extras->contains("facePlayerStrafe")) {
            lane = extras->at("facePlayerStrafe").get<std::array<double, 4>>();
        }
    }
    std::vector<ScenePoint> adjusted;
    if (lane) {
        const auto p = bot.view.position;
        adjusted = facing_waypoints(facing, state.index, bot.view.bornTick,
            {p.x, p.y, p.z}, {frame.eye.x, frame.eye.y, frame.eye.z}, route, *lane);
        route = adjusted;
    } else {
        facing.active = false;
    }
    follow_base(bot, state, route, cap, loop, stop, brakeAtStop, runThrough, terrain, frame, forceBrake);
}

double pause_at(std::span<const BehaviorPause> pauses, std::size_t index)
{
    const auto pause = std::ranges::find(pauses, static_cast<double>(index), &BehaviorPause::at);
    return pause == pauses.end() ? 0 : std::max(0.0, pause->wait);
}

void restart_cross(Bot& bot, const CrossBehavior& cross, const Frame& frame)
{
    if (!cross.waypoints.empty()) {
        bot.view.position = point(cross.waypoints.front());
    }
    bot.cross = {};
    bot.cross.index = 1;
    bot.crossAt = never;
    bot.flashThrow = {};
    bot.view.health = bot.fullHealth;
    if (const double delay = pause_at(cross.pauses, 0); delay > 0) {
        bot.cross.pauseUntil = frame.elapsed + delay;
    }
}

const BehaviorFlashStop* flash_at(const CrossBehavior& cross, std::size_t index)
{
    for (const auto& flash : cross.flashStops) {
        if (flash.at == static_cast<double>(index)) {
            return &flash;
        }
    }
    return nullptr;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 1066400-1066600) @f74986c
// Phoenix curveball launch: the curve bends the throw, and `wait` holds the bot after
// it leaves the hand. The stop's agent (web Z.fa) is kept for the pop and the whiteout.
void launch_flash(Bot& bot, const BehaviorFlashStop& flash, const Frame& frame)
{
    const auto& rules = frame.settings.flash;
    auto& throw_ = bot.flashThrow;
    throw_ = {};
    throw_.active = true;
    throw_.resolved = false;
    throw_.agent = flash.agent.value_or("phoenix");
    throw_.thrownAt = frame.elapsed;
    throw_.origin = bot.view.position + bot.view.offset + Vec3{0, rules.throwHeight, 0};
    throw_.target = point(flash.target);
    bot.cross.pauseUntil = frame.elapsed + std::max(0.0, flash.wait);
    if (throw_.agent == "phoenix") {
        throw_.detonateAt = frame.elapsed + rules.pop;
        throw_.teleAt = throw_.detonateAt - .3;
        throw_.endAt = throw_.detonateAt;
        throw_.boom = throw_.target;
        throw_.maxBlind = rules.maxBlind;
        throw_.right = flash.curve.value_or("right") != "left";
        flash_throw_curve(rules, throw_.origin, throw_.target, throw_.right, throw_.yaw,
                          throw_.scale);
        return;
    }
    // agent-flash-v1: port of BiMsX6Xn.js F0 for the other agents.
    const std::string& r = throw_.agent;
    Vec3 a{0, 1, 0};
    if (flash.normal) {
        const Vec3 n = point(*flash.normal);
        const double l = glm::length(n);
        if (l > 1e-9) a = n / l;
    }
    const double o = r == "skye" ? (flash.curve == "left" ? -1.0 : flash.curve == "right" ? 1.0 : 0.0) : 0.0;
    const Vec3* c = nullptr;
    Vec3 rebound{};
    if (r == "yoru") {
        if (const auto it = flash.extras.find("rebound"); it != flash.extras.end() && it->is_object()) {
            rebound = {it->value("x", 0.0), it->value("y", 0.0), it->value("z", 0.0)};
            c = &rebound;
        }
    }
    const auto l = flash_agent_launch(r, throw_.origin, throw_.target, a, o, c);
    throw_.detonateAt = frame.elapsed + l.pop;
    throw_.boom = l.boom;
    throw_.teleAt = frame.elapsed + l.tele;
    throw_.endAt = r == "reyna" ? frame.elapsed + l.end : throw_.detonateAt;
    if (r == "yoru" || r == "vyse") {
        throw_.normal = a;
        throw_.hasNormal = true;
    }
    if (r == "skye") throw_.swing = o;
    if (c) {
        throw_.hasRebound = true;
        throw_.rebound = rebound;
    }
    throw_.maxBlind = l.maxDuration;
    if (r == "kayo") {
        if (const auto it = flash.extras.find("throw"); it != flash.extras.end() && *it == "under") {
            throw_.kUnder = true;
            throw_.detonateAt = frame.elapsed + .7;
            throw_.teleAt = throw_.detonateAt - .3;
            throw_.endAt = throw_.detonateAt;
        }
    }
    throw_.fizzle = l.fizzle;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 44679-44771) @f74986c
bool prepare_peek_combat(Bot& bot, RouteState& state, const nlohmann::json& extras, const Frame& frame)
{
    if (!extras.contains("peekCombat")) return false;
    bot.combatHold = false;
    const auto& combat = extras.at("peekCombat");
    const auto at = combat.at("at").get<std::size_t>();
    const auto last = combat.at("last").get<std::size_t>();
    state.peekApproaching = state.index <= at || state.index > last + 1;
    if (!bot.view.alive || state.peekApproaching) {
        state.peekFight.reset();
        return false;
    }
    using Fight = RouteState::PeekFight;
    const bool shoots = std::ranges::any_of(bot.actor->behaviors,
        [](const Behavior& value) { return value.as<ShooterBehavior>() != nullptr; });
    if (!state.peekFight || state.peekFight->born != bot.view.bornTick) {
        const bool first = shoots && (combat.value("hold", false)
            || bot.rng.next() < combat.value("firstShotChance", 0.5));
        state.peekFight = Fight{first ? Fight::first : Fight::ad, bot.view.bornTick,
            state.index, 0, state.pauseUntil};
    }
    auto& fight = *state.peekFight;
    if (state.index > last && state.pauseUntil <= frame.elapsed && fight.phase == Fight::ad) {
        fight.phase = Fight::returning;
        return false;
    }
    if (fight.phase == Fight::ad && state.index != fight.stop) {
        fight.stop = state.index;
        if (shoots && state.pauseUntil > frame.elapsed) {
            fight.phase = Fight::burst;
            fight.shots = 0;
            fight.until = state.pauseUntil;
        }
    }
    if (fight.phase == Fight::first || fight.phase == Fight::burst) {
        if (frame.elapsed >= fight.until || !shoots) { fight.phase = Fight::ad; return false; }
        state.speed = 0;
        return true;
    }
    return false;
}

void cross_step(Bot& bot, const CrossBehavior& cross, const Frame& frame)
{
    if (cross.waypoints.size() < 2) {
        return;
    }
    if (!bot.view.alive) {
        if (!cross.respawn || bot.dispatch) {
            return;
        }
        if (bot.crossAt < 0) {
            const bool killed = bot.killedTick >= static_cast<std::int64_t>(bot.view.bornTick)
                && bot.killedTick > bot.expiredTick;
            bot.crossAt = frame.elapsed;
            if (!cross.killImmediate || bot.cross.finished) {
                bot.crossAt += bot.rng.range(killed ? cross.killDelay.value_or(cross.interval)
                                                   : cross.interval);
            }
        } else if (frame.elapsed >= bot.crossAt) {
            bot.view.alive = bot.view.visible = true;
            bot.view.bornTick = frame.tick;
            restart_cross(bot, cross, frame);
        }
        return;
    }
    auto& state = bot.cross;
    if (prepare_peek_combat(bot, state, cross.extras, frame)) return;
    if (frame.elapsed < state.pauseUntil) {
        return;
    }
    if (state.pendingFlash >= 0) {
        // The leg pause ran out: throw the held flash and pause for its own wait.
        if (const auto* flash = flash_at(cross, static_cast<std::size_t>(state.pendingFlash))) {
            launch_flash(bot, *flash, frame);
        }
        state.pendingFlash = -1;
        return;
    }
    if (state.index < cross.waypoints.size()) {
        auto stop = cross.waypoints.size();
        for (std::size_t i = state.index; i < cross.waypoints.size(); ++i) {
            if (pause_at(cross.pauses, i) > 0 || std::ranges::any_of(cross.flashStops,
                    [i](const auto& flash) { return flash.at == static_cast<double>(i); })) {
                stop = i;
                break;
            }
        }
        const auto leg = std::ranges::find(cross.legSpeeds, static_cast<double>(state.index - 1),
                                           &BehaviorLegSpeed::at);
        const double speed = leg == cross.legSpeeds.end() ? cross.speed : leg->speed;
        follow(bot, state, cross.waypoints, speed, false, stop,
               cross.counterStrafe && stop < cross.waypoints.size(), cross.counterStrafe,
               bot.actor->body.shape == BodyShape::humanoid, frame);
        if (!state.finished) {
            return;
        }
        if (stop < cross.waypoints.size()) {
            const double pause = pause_at(cross.pauses, stop);
            const auto* flash = flash_at(cross, stop);
            state.finished = false;
            state.index = stop + 1;
            if (pause > 0) {
                // Upstream queues the flash behind the leg pause and throws it when the
                // pause ends (BiMsX6Xn.js 1068200, pendingFlash).
                state.pauseUntil = frame.elapsed + pause;
                state.pendingFlash = flash ? static_cast<double>(stop) : -1;
                return;
            }
            if (flash) {
                launch_flash(bot, *flash, frame);
            }
            return;
        }
    }
    if (!bot.combatHold) {
        state.finished = true;
        bot.view.alive = bot.view.visible = false;
        bot.expiredTick = frame.tick;
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 44879-44929) @f74986c
void path_step(Bot& bot, const PathBehavior& path, const Frame& frame)
{
    if (prepare_peek_combat(bot, bot.path, path.extras, frame)) return;
    auto& state = bot.path;
    if (!bot.view.alive || frame.elapsed < state.pauseUntil || path.waypoints.size() < 2) {
        return;
    }
    std::size_t stop = path.waypoints.size();
    const auto count = path.loop ? stop : stop - 1 - state.index;
    for (std::size_t i = 0; i < count; ++i) {
        const auto index = (state.index + i) % path.waypoints.size();
        if (pause_at(path.pauses, index) > 0) {
            stop = index;
            break;
        }
    }
    follow(bot, state, path.waypoints, path.speed, path.loop, stop, path.counterStrafe, false,
           bot.actor->body.shape == BodyShape::humanoid, frame);
    if (state.finished && stop < path.waypoints.size()) {
        state.index = (stop + 1) % path.waypoints.size();
        state.pauseUntil = frame.elapsed + pause_at(path.pauses, stop);
        state.finished = false;
    }
}

Vec3 strafe_axis(const Bot& bot)
{
    return {std::cos(bot.homeYaw), 0, -std::sin(bot.homeYaw)};
}

// port: app/studio/strafe.js duelStep @v1.5.0 (game cb, tools/patch-duel-strafe.cjs).
// Keeps the exact draw order: burst start check, tap step range, one leg-speed draw.
void duel_step(Bot& bot, const StrafeBehavior& strafe)
{
    const auto& burst = *strafe.burst;
    if (!(bot.duelBurst > 0) && !bot.duelTapLeg && bot.rng.next() < burst[0]) {
        bot.duelBurst = static_cast<int>(burst[1] + std::floor(bot.rng.next() * (burst[2] - burst[1] + 1)));
    }
    if (bot.duelBurst > 0) {
        --bot.duelBurst;
        bot.duelTapLeg = true;
        const double half = strafe.travel.max / 2;
        const double step = bot.rng.range({burst[3], burst[4]});
        double point = bot.strafePoint + bot.strafeDirection * step;
        if (std::abs(point) > half) {
            bot.strafeDirection *= -1;
            point = bot.strafePoint + bot.strafeDirection * step;
        }
        bot.strafePoint = std::clamp(point, -half, half);
        bot.strafeCap = bot.rng.range(strafe.speed); // the game draws the leg speed here
        return;
    }
    bot.duelTapLeg = false;
    bot.strafePoint = bot.strafeDirection * bot.rng.range(strafe.travel) / 2;
    bot.strafeCap = bot.rng.range(strafe.speed);
}

// port: app/studio/strafe.js duelPause @v1.5.0 (game SN).
double duel_pause(Bot& bot, const StrafeBehavior& strafe)
{
    if (bot.duelTapLeg && strafe.burst) {
        return bot.rng.range({(*strafe.burst)[5], (*strafe.burst)[6]});
    }
    if (strafe.hold && bot.rng.next() < (*strafe.hold)[0]) {
        return bot.rng.range({(*strafe.hold)[1], (*strafe.hold)[2]});
    }
    return bot.rng.range(strafe.dwell.value_or(SceneRange{}));
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47180-47286) @f74986c
void strafe_plan(Bot& bot, const StrafeBehavior& strafe)
{
    if (!strafe.counterStrafe) {
        bot.strafePoint = bot.strafeDirection * bot.rng.range(strafe.travel) / 2;
        bot.rng.range(strafe.speed);
        return;
    }
    if (strafe.turn) {
        // ad-custom-v1: Custom A-D. Bursts first (same as Duel), then a timed leg:
        // distance = speed x range(turn), clamped to the lane edge (turning early there).
        // Same draw order as the game's cb in BiMsX6Xn.js.
        if (strafe.burst && strafe.burst->size() >= 7) {
            const auto& burst = *strafe.burst;
            if (!(bot.duelBurst > 0) && !bot.duelTapLeg && bot.rng.next() < burst[0]) {
                bot.duelBurst = static_cast<int>(
                    burst[1] + std::floor(bot.rng.next() * (burst[2] - burst[1] + 1)));
            }
            if (bot.duelBurst > 0) {
                --bot.duelBurst;
                bot.duelTapLeg = true;
                const double half = strafe.travel.max / 2;
                const double step = bot.rng.range({burst[3], burst[4]});
                double point = bot.strafePoint + bot.strafeDirection * step;
                if (std::abs(point) > half) {
                    bot.strafeDirection *= -1;
                    point = bot.strafePoint + bot.strafeDirection * step;
                }
                bot.strafePoint = std::clamp(point, -half, half);
                bot.strafeCap = bot.rng.range(strafe.speed);
                bot.strafe = {};
                bot.strafe.index = 1;
                bot.strafeWaiting = false;
                return;
            }
            bot.duelTapLeg = false;
        }
        const double half = strafe.travel.max / 2;
        const double time = bot.rng.range(*strafe.turn);
        bot.strafePoint = std::clamp(
            bot.strafePoint + bot.strafeDirection * strafe.speed.max * time, -half, half);
        bot.strafeCap = bot.rng.range(strafe.speed);
        bot.strafe = {};
        bot.strafe.index = 1;
        bot.strafeWaiting = false;
        return;
    }
    if (strafe.burst && strafe.burst->size() >= 7) {
        duel_step(bot, strafe);
        bot.strafe = {};
        bot.strafe.index = 1;
        bot.strafeWaiting = false;
        return;
    }
    const auto& tap = strafe.tap;
    if (tap && tap->size() >= 3 && bot.rng.next() < (*tap)[0]) {
        const double half = strafe.travel.max / 2;
        const double distance = bot.rng.range({(*tap)[1], (*tap)[2]});
        double next = bot.strafePoint + bot.strafeDirection * distance;
        if (std::abs(next) > half) {
            bot.strafeDirection *= -1;
            next = bot.strafePoint + bot.strafeDirection * distance;
        }
        bot.strafePoint = std::clamp(next, -half, half);
    } else {
        if (tap && bot.strafePoint != 0) {
            bot.strafeDirection = -std::copysign(1.0, bot.strafePoint);
        }
        bot.strafePoint = bot.strafeDirection * bot.rng.range(strafe.travel) / 2;
    }
    bot.strafeCap = bot.rng.range(strafe.speed);
    bot.strafe = {};
    bot.strafe.index = 1;
    bot.strafeWaiting = false;
}

// port: app/site/next/js/BiMsX6Xn.js wN (bot-airhop-v1, bot-orbit-v1, bot-tracking-v1) @91eb5be
void airhop_step(Bot& bot, const nlohmann::json& H, const Frame& frame)
{
    constexpr double dt = tick_seconds;
    const double G = H.value("gravity", 18.0);
    const double hv = H.value("hopVy", 5.2);
    const auto& speedArr = H.at("speed");
    const double speedMin = speedArr.at(0).get<double>();
    const double speedMax = speedArr.at(1).get<double>();
    const double padVy = H.value("padVy", 14.0);
    const double padSpeed = H.value("padSpeed", 7.0);
    const double padChance = H.value("padChance", 0.15);
    const double box = H.at("box").get<double>();

    auto& s = bot.airHop;
    if (!s.active) {
        const double a = bot.rng.next() * 6.283;
        s.active = true;
        s.x = bot.view.position.x;
        s.z = bot.view.position.z;
        s.y = 0.0;
        s.vx = std::cos(a) * speedMin;
        s.vz = std::sin(a) * speedMin;
        s.vy = 0.0;
        s.turn = 0.0;
        s.hasPad = false;
        s.since = 0.0;
    }
    const double sp = std::hypot(s.vx, s.vz);
    s.since += dt;
    if (s.y <= 0.0 && s.vy <= 0.0) {
        bool launched = false;
        if (const auto it = H.find("pads"); it != H.end() && it->is_array()) {
            for (const auto& p : *it) {
                const double px = p.at(0).get<double>();
                const double pz = p.at(1).get<double>();
                if (std::hypot(px - s.x, pz - s.z) < 1.3) {
                    const double a = std::atan2(-s.z, -s.x) + (bot.rng.next() - 0.5) * 2.2;
                    s.vx = std::cos(a) * padSpeed;
                    s.vz = std::sin(a) * padSpeed;
                    s.vy = padVy;
                    s.turn = 0.0;
                    s.hasPad = false;
                    launched = true;
                    break;
                }
            }
        }
        if (!launched) {
            if (!s.hasPad && bot.rng.next() < padChance) {
                if (const auto it = H.find("pads"); it != H.end() && it->is_array()) {
                    double bd = 1e9;
                    for (const auto& p : *it) {
                        const double px = p.at(0).get<double>();
                        const double pz = p.at(1).get<double>();
                        const double d = std::hypot(px - s.x, pz - s.z);
                        if (d > 3.0 && d < bd) {
                            bd = d;
                            s.hasPad = true;
                            s.padX = px;
                            s.padZ = pz;
                        }
                    }
                }
            }
            if (s.hasPad) {
                const double dx = s.padX - s.x;
                const double dz = s.padZ - s.z;
                const double d = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
                const double hops = std::max(1.0, std::round(d / 6.0));
                const double v = std::min(speedMax, d / hops / (2.0 * hv / G));
                s.vx = dx / d * v;
                s.vz = dz / d * v;
                s.turn = 0.0;
            } else {
                const double w = std::max(speedMin, std::min(speedMax, sp + 1.2));
                if (sp > 0.1) {
                    s.vx *= w / sp;
                    s.vz *= w / sp;
                }
                if (bot.rng.next() < 0.45) {
                    s.turn = (bot.rng.next() < 0.5 ? -1.0 : 1.0) * (0.8 + bot.rng.next() * 1.6);
                }
            }
            s.vy = hv;
        }
    } else if (!s.hasPad && s.turn != 0.0) {
        const double a = s.turn * dt;
        const double c = std::cos(a);
        const double q = std::sin(a);
        const double x = s.vx * c - s.vz * q;
        s.vz = s.vx * q + s.vz * c;
        s.vx = x;
    }
    const double edge = box - 2.5;
    if (!s.hasPad && (std::abs(s.x) > edge || std::abs(s.z) > edge)) {
        double d = std::atan2(-s.z, -s.x) - std::atan2(s.vz, s.vx);
        d = std::atan2(std::sin(d), std::cos(d));
        s.turn = (d > 0.0 ? 1.0 : (d < 0.0 ? -1.0 : 0.0)) * 3.2;
    }
    s.vy -= G * dt;
    double nx = s.x + s.vx * dt;
    double nz = s.z + s.vz * dt;
    const double ny = s.y + s.vy * dt;
    if (const auto it = H.find("avoid"); it != H.end() && it->is_array()) {
        for (const auto& c : *it) {
            if (ny >= c.at("h").get<double>()) {
                continue;
            }
            const double cx = c.at("x").get<double>();
            const double cz = c.at("z").get<double>();
            const double cr = c.at("r").get<double>();
            const double dx = nx - cx;
            const double dz = nz - cz;
            const double d = std::hypot(dx, dz);
            if (d < cr + 0.45) {
                const double denom = d > 0.0 ? d : 1.0;
                const double ux = dx / denom;
                const double uz = dz / denom;
                const double k = s.vx * ux + s.vz * uz;
                if (k < 0.0) {
                    s.vx -= 2.0 * k * ux;
                    s.vz -= 2.0 * k * uz;
                }
                nx = cx + ux * (cr + 0.45);
                nz = cz + uz * (cr + 0.45);
                s.hasPad = false;
            }
        }
    }
    if (const auto it = H.find("avoidRect"); it != H.end() && it->is_array()) {
        for (const auto& q : *it) {
            if (ny >= q.at("h").get<double>()) {
                continue;
            }
            const double x0 = q.at("x0").get<double>() - 0.45;
            const double x1 = q.at("x1").get<double>() + 0.45;
            const double z0 = q.at("z0").get<double>() - 0.45;
            const double z1 = q.at("z1").get<double>() + 0.45;
            if (nx > x0 && nx < x1 && nz > z0 && nz < z1) {
                const double ex = std::min(nx - x0, x1 - nx);
                const double ez = std::min(nz - z0, z1 - nz);
                if (ex < ez) {
                    s.vx = -s.vx;
                    nx = s.x;
                } else {
                    s.vz = -s.vz;
                    nz = s.z;
                }
                s.hasPad = false;
            }
        }
    }
    s.x = std::clamp(nx, -box, box);
    s.z = std::clamp(nz, -box, box);
    s.y = ny;
    if (s.y <= 0.0 && s.vy < 0.0) {
        s.y = 0.0;
        s.vy = 0.0;
    }
    bot.view.position.x = s.x;
    bot.view.position.z = s.z;
    bot.view.offset.y += s.y;
    bot.strafe.speed = std::hypot(s.vx, s.vz);
    const bool air = s.y > 0.02 || s.vy > 0.0;
    bot.jumpStart = air ? (bot.jumpStart >= 0.0 ? bot.jumpStart : frame.elapsed) : never;
}

void orbit_step(Bot& bot, const StrafeBehavior& strafe, const nlohmann::json& G, const Frame& frame)
{
    const double R = G.at("radius").get<double>();
    const double cx = G.at("center").at("x").get<double>();
    const double cz = G.at("center").at("z").get<double>();
    const SceneRange moveRng{G.at("move").at(0).get<double>(), G.at("move").at(1).get<double>()};
    const SceneRange stopRng{G.at("stop").at(0).get<double>(), G.at("stop").at(1).get<double>()};
    const double flip = G.value("flip", 0.5);

    const auto arc = [&] {
        const double a0 = std::atan2(bot.view.position.z - cz, bot.view.position.x - cx);
        const double L = strafe.speed.max * (moveRng.max + 0.6) / R;
        const int k = std::max(2, static_cast<int>(std::ceil(L / 0.12)));
        bot.orbitWaypoints.clear();
        bot.orbitWaypoints.reserve(static_cast<std::size_t>(k + 1));
        bot.orbitWaypoints.push_back({bot.view.position.x, bot.view.position.y, bot.view.position.z});
        for (int j = 1; j <= k; ++j) {
            const double a = a0 + bot.strafeDirection * L * static_cast<double>(j) / static_cast<double>(k);
            bot.orbitWaypoints.push_back({cx + R * std::cos(a), bot.view.position.y, cz + R * std::sin(a)});
        }
        bot.strafe.index = 1;
        bot.strafe.finished = false;
        bot.strafeCap = strafe.speed.max;
    };

    if (bot.stopGoPhase == Bot::StopGoPhase::none) {
        bot.stopGoPhase = Bot::StopGoPhase::move;
        if (bot.strafeDirection == 0.0) {
            bot.strafeDirection = 1.0;
        }
        bot.stopGoUntil = frame.elapsed + bot.rng.range(moveRng);
        arc();
    }
    if (bot.stopGoPhase == Bot::StopGoPhase::move && frame.elapsed >= bot.stopGoUntil) {
        bot.stopGoPhase = Bot::StopGoPhase::stop;
        bot.stopGoUntil = frame.elapsed + bot.rng.range(stopRng);
    } else if (bot.stopGoPhase == Bot::StopGoPhase::stop && frame.elapsed >= bot.stopGoUntil) {
        bot.stopGoPhase = Bot::StopGoPhase::move;
        bot.stopGoUntil = frame.elapsed + bot.rng.range(moveRng);
        if (bot.rng.next() < flip) {
            bot.strafeDirection = -bot.strafeDirection;
        }
        arc();
    }
    if (bot.stopGoPhase == Bot::StopGoPhase::move && bot.strafe.finished) {
        arc();
    }
    follow(bot, bot.strafe, bot.orbitWaypoints, bot.strafeCap, false,
           bot.orbitWaypoints.size(), false, false, false, frame,
           bot.stopGoPhase == Bot::StopGoPhase::stop);
}

void stop_go_step(Bot& bot, const StrafeBehavior& strafe, const nlohmann::json& G, const Frame& frame)
{
    const double h = strafe.travel.max / 2.0;
    const SceneRange moveRng{G.at("move").at(0).get<double>(), G.at("move").at(1).get<double>()};
    const SceneRange stopRng{G.at("stop").at(0).get<double>(), G.at("stop").at(1).get<double>()};
    const auto go = [&] {
        bot.strafePoint = bot.strafeDirection * h;
        bot.strafe.index = 1;
        bot.strafe.finished = false;
        bot.strafeCap = strafe.speed.max;
    };
    if (bot.stopGoPhase == Bot::StopGoPhase::none) {
        bot.stopGoPhase = Bot::StopGoPhase::move;
        bot.stopGoUntil = frame.elapsed + bot.rng.range(moveRng);
        go();
    }
    if (bot.stopGoPhase == Bot::StopGoPhase::move && frame.elapsed >= bot.stopGoUntil) {
        bot.stopGoPhase = Bot::StopGoPhase::stop;
        bot.stopGoUntil = frame.elapsed + bot.rng.range(stopRng);
    } else if (bot.stopGoPhase == Bot::StopGoPhase::stop && frame.elapsed >= bot.stopGoUntil) {
        bot.stopGoPhase = Bot::StopGoPhase::move;
        bot.stopGoUntil = frame.elapsed + bot.rng.range(moveRng);
        bot.strafeDirection = -bot.strafeDirection;
        go();
    }
    if (bot.stopGoPhase == Bot::StopGoPhase::move && bot.strafe.finished) {
        bot.strafeDirection = -bot.strafeDirection;
        go();
        bot.strafe.speed = 0.0;
    }
    const auto axis = strafe_axis(bot);
    const auto target = bot.view.home + axis * bot.strafePoint;
    const std::array<ScenePoint, 2> points{{
        {bot.view.home.x, bot.view.position.y, bot.view.home.z},
        {target.x, bot.view.position.y, target.z}
    }};
    if (bot.stopGoPhase == Bot::StopGoPhase::stop) {
        if (!bot.strafe.finished) {
            follow(bot, bot.strafe, points, bot.strafeCap, false, points.size(), false, false, false, frame, true);
        }
        return;
    }
    follow(bot, bot.strafe, points, bot.strafeCap, false, points.size(), true, false, false, frame);
}

void strafe_step(Bot& bot, const StrafeBehavior& strafe, const Frame& frame)
{
    if (!bot.view.alive) {
        bot.strafe.speed = 0;
        return;
    }
    if (strafe.counterStrafe) {
        if (const auto it = strafe.extras.find("airHop"); it != strafe.extras.end() && it->is_object()) {
            airhop_step(bot, *it, frame);
            return;
        }
        if (const auto it = strafe.extras.find("orbit"); it != strafe.extras.end() && it->is_object()) {
            orbit_step(bot, strafe, *it, frame);
            return;
        }
        if (const auto it = strafe.extras.find("stopGo"); it != strafe.extras.end() && it->is_object()) {
            stop_go_step(bot, strafe, *it, frame);
            return;
        }
    }
    const auto axis = strafe_axis(bot);
    if (!strafe.counterStrafe) {
        const double step = bot.strafeDirection * bot.rng.range(strafe.speed)
            * bot.speedScale * tick_seconds;
        const double next = glm::dot(bot.view.position - bot.view.home, axis) + step;
        bot.view.position += axis * step;
        if (bot.strafeDirection > 0 ? next >= bot.strafePoint : next <= bot.strafePoint) {
            bot.strafeDirection *= -1;
            strafe_plan(bot, strafe);
        }
        return;
    }
    if (bot.strafeWaiting) {
        if (frame.elapsed < bot.strafe.pauseUntil
            || (bot.actor->studioCrouch && bot.actor->studioCrouch->still && bot.view.crouch > 0)) {
            return;
        }
        bot.strafeDirection *= -1;
        strafe_plan(bot, strafe);
    }
    const auto target = bot.view.home + axis * bot.strafePoint;
    const std::array<ScenePoint, 2> points{{
        {bot.view.home.x, bot.view.position.y, bot.view.home.z},
        {target.x, bot.view.position.y, target.z}
    }};
    follow(bot, bot.strafe, points, bot.strafeCap, false, points.size(), true, false, false, frame);
    if (bot.strafe.finished) {
        bot.strafeWaiting = true;
        // ad-custom-v1: Custom A-D can have hold without burst; duel_pause handles both.
        const double pause = (strafe.burst && strafe.burst->size() >= 7) || strafe.hold
            ? duel_pause(bot, strafe)
            : bot.rng.range(strafe.dwell.value_or(SceneRange{}));
        bot.strafe.pauseUntil = frame.elapsed + pause;
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 48584-48638, 48680-48722) @f74986c
double replay_length(const ReplayBehavior& replay)
{
    return replay.hz > 0 ? std::max(0.0, (static_cast<double>(replay.frames.size() / 6) - 1)
                                       / replay.hz) : 0;
}

void place_replay(Bot& bot, const ReplayBehavior& replay)
{
    const auto count = replay.frames.size() / 6;
    if (!count) {
        return;
    }
    const double length = replay_length(replay);
    double time = std::max(0.0, bot.replayClock);
    if (length <= 0) {
        time = 0;
    } else if (replay.playback == "pingpong") {
        time = std::fmod(time, 2 * length);
        if (time > length) {
            time = 2 * length - time;
        }
    } else if (replay.playback == "once") {
        time = std::min(time, length);
    } else {
        time = std::fmod(time, length);
    }
    const double frame = time * replay.hz;
    const auto first = std::min(count - 1, static_cast<std::size_t>(frame));
    const auto next = std::min(count - 1, first + 1);
    const double weight = frame - static_cast<double>(first);
    const auto value = [&](std::size_t channel) {
        const double a = replay.frames[first * 6 + channel];
        return a + (replay.frames[next * 6 + channel] - a) * weight;
    };
    const auto flag = [&](std::size_t channel) {
        return replay.frames[first * 6 + channel] == 1 || replay.frames[next * 6 + channel] == 1;
    };
    const bool back = replay.playback == "pingpong" && length > 0
        && std::fmod(std::max(0.0, bot.replayClock), 2 * length) > length;
    // copycat-smooth-v1 (aimReplaySmooth): x and z follow a monotone Hermite curve through the samples.
    const auto smooth = [&](std::size_t i) {
        const auto& f = replay.frames;
        const double p0 = f[(first > 0 ? first - 1 : 0) * 6 + i], p1 = f[first * 6 + i];
        const double p2 = f[next * 6 + i], p3 = f[std::min(count - 1, next + 1) * 6 + i];
        const double d0 = p1 - p0, d1 = p2 - p1, d2 = p3 - p2;
        const double m1 = d0 * d1 > 0 ? 2 * d0 * d1 / (d0 + d1) : 0;
        const double m2 = d1 * d2 > 0 ? 2 * d1 * d2 / (d1 + d2) : 0;
        const double w = weight, w2 = w * w, w3 = w2 * w;
        return (2 * w3 - 3 * w2 + 1) * p1 + (w3 - 2 * w2 + w) * m1 + (-2 * w3 + 3 * w2) * p2 + (w3 - w2) * m2;
    };
    Vec3 at{smooth(0), value(1), smooth(2)};
    // copycat-record-ms-v1 (aimReplayMoves / aimReplayKink).
    if (bot.replayMovesOf != &replay) {
        bot.replayMovesOf = &replay;
        bot.replayMoves.clear();
        if (const auto it = replay.extras.find("moves"); it != replay.extras.end() && it->is_array()) {
            for (const auto& v : *it) bot.replayMoves.push_back(v.is_number() ? v.get<double>() : 0.0);
        }
    }
    const auto& M = bot.replayMoves;
    const bool mv = !M.empty() && M.size() == count * 4;
    bot.view.ccMs = 0;
    bot.view.ccMst = time;
    if (mv) {
        const double hz = replay.hz;
        const double ta = static_cast<double>(first) / hz, tb = static_cast<double>(next) / hz;
        // Slide (2), dash (3), satchel launch (6) start with a jump in speed: keep the old motion
        // up to the start tick, then go straight to the next sample.
        const int c = static_cast<int>(M[next * 4]);
        const double t0k = tb - M[next * 4 + 1] - 1.0 / 128;
        if (next > first && (c == 2 || c == 3 || c == 6) && t0k >= ta - 1e-4 && t0k < tb - 1e-4) {
            const auto& f = replay.frames;
            const std::size_t A = first * 6, B = next * 6, P = (first > 0 ? first - 1 : 0) * 6;
            const double u = t0k > ta ? t0k : ta;
            double k[3];
            for (int i = 0; i < 3; ++i) {
                const double va = first > 0 ? (f[A + i] - f[P + i]) * hz : 0;
                const double k0 = f[A + i] + va * (u - ta);
                k[i] = time < u ? f[A + i] + va * (time - ta) : k0 + (f[B + i] - k0) * (time - u) / (tb - u);
            }
            at = {k[0], k[1], k[2]};
        }
        std::size_t idx = first;
        double mst = M[first * 4 + 1] + (time - ta);
        const double t0 = tb - M[next * 4 + 1];
        if (next > first && t0 > ta + 1e-4 && time >= t0 - .002) {
            idx = next;
            mst = time - t0;
        }
        bot.view.ccMs = static_cast<int>(M[idx * 4]);
        bot.view.ccMst = mst > 0 ? mst : 0;
    }
    bot.view.position = at;
    bot.view.crouch = std::clamp(value(3), 0.0, 1.0);
    bot.replayFire = replay.fireWhen != "mine" || flag(4);
    bot.replayAir = flag(5);
    bot.replayVy = next > first
        ? (replay.frames[next * 6 + 1] - replay.frames[first * 6 + 1]) * replay.hz
            * (back ? -1.0 : 1.0)
        : 0.0;
}

// port: app/site/next/js/BiMsX6Xn.js aimMirrorInit/aimMirrorCollide/aimMirrorUpdate @91eb5be
void restart_mirror(Bot& bot, const ReplayBehavior& replay)
{
    bot.replayClock = 0;
    bot.replayPrevious = 0;
    bot.replayBorn = bot.view.bornTick;
    bot.replayAir = false;
    bot.replayFire = true;
    bot.mirrorAt = -1;
    bot.mirrorAx = 0;
    bot.mirrorAz = 0;
    bot.mirrorOx = 0;
    bot.mirrorOz = 0;
    bot.mirrorHasOrigin = false;
    bot.mirrorVy = 0;
    if (replay.frames.size() >= 3) {
        bot.view.position = {replay.frames[0], replay.frames[1], replay.frames[2]};
    }
    bot.crouchBorn = bot.view.bornTick;
    bot.view.crouch = 0;
    bot.crouchLow = false;
    bot.crouchNext = never;
    bot.crouchEnd = never;
}

void update_mirror(Bot& bot, const ReplayBehavior& replay, const Frame& frame)
{
    if (!frame.mirror) {
        return;
    }
    const std::int64_t tick = frame.tick;
    const auto& cur = frame.mirror->samples[static_cast<std::size_t>(tick) & (MirrorHistory::capacity - 1)];
    if (cur.tick != tick) {
        return;
    }
    if (bot.mirrorAt < 0) {
        bot.mirrorAt = tick;
        bot.mirrorAx = cur.x;
        bot.mirrorAz = cur.z;
        bot.mirrorOx = bot.view.position.x;
        bot.mirrorOz = bot.view.position.z;
        bot.mirrorHasOrigin = true;
    }
    const std::int64_t lag = std::clamp<std::int64_t>(
        std::llround(replay.lag.value_or(0.0) / tick_seconds), 0,
        static_cast<std::int64_t>(MirrorHistory::capacity - 2));
    std::int64_t k = std::max(bot.mirrorAt, tick - lag);
    const auto* sample = &frame.mirror->samples[static_cast<std::size_t>(k) & (MirrorHistory::capacity - 1)];
    if (sample->tick != k) {
        sample = &cur;
    }
    const double ox = bot.mirrorHasOrigin ? bot.mirrorOx
        : (replay.frames.size() >= 1 ? replay.frames[0] : bot.view.position.x);
    const double oy = replay.frames.size() >= 2 ? replay.frames[1] : bot.view.position.y;
    const double oz = bot.mirrorHasOrigin ? bot.mirrorOz
        : (replay.frames.size() >= 3 ? replay.frames[2] : bot.view.position.z);
    const double tx = replay.tx.value_or(0.0);
    const double tz = replay.tz.value_or(1.0);
    const double sx = -tz;
    const double sz = tx;
    const double dx = sample->x - bot.mirrorAx;
    const double dz = sample->z - bot.mirrorAz;
    const double dS = (dx * sx + dz * sz) * replay.side.value_or(1.0);
    const double dT = (dx * tx + dz * tz) * replay.depth.value_or(-1.0);
    const double reach = replay.reach.value_or(1.0);
    const double gx = ox + (sx * dS + tx * dT) * reach;
    const double gz = oz + (sz * dS + tz * dT) * reach;
    double mx = gx - bot.view.position.x;
    double mz = gz - bot.view.position.z;
    const double len = std::hypot(mx, mz);
    const double step = replay.maxSpeed.value_or(14.0) * tick_seconds * bot.speedScale;
    if (len > step && len > 0.0) {
        mx *= step / len;
        mz *= step / len;
    }
    double outX = 0;
    double outZ = 0;
    mirror_collide(replay, bot.view.position.x + mx, bot.view.position.z + mz, outX, outZ);
    const double upHeight = std::max(0.0, sample->y - sample->groundY);
    const double y = oy + upHeight;
    bot.mirrorVy = (y - bot.view.position.y) / tick_seconds;
    bot.view.position = {outX, y, outZ};
    bot.replayAir = sample->air && upHeight > 0.02;
    const double c = std::clamp(sample->crouch, 0.0, 1.0);
    bot.crouchBorn = bot.view.bornTick;
    bot.view.crouch = c;
    bot.crouchLow = c > 0.5;
    bot.crouchNext = never;
    bot.crouchEnd = never;
}

void restart_replay(Bot& bot, const ReplayBehavior& replay)
{
    if (replay.live == 1) {
        restart_mirror(bot, replay);
        return;
    }
    if (replay.live == 2) {
        restart_hunter(bot, replay);
        return;
    }
    if (replay.live == 3) { // iso-duel-bot-native-v1: aimMirrorInit + isoDuelInit
        restart_mirror(bot, replay);
        restart_iso_duel(bot);
        return;
    }
    const double length = replay_length(replay);
    const double start = replay.randomStart && length > 0 ? bot.rng.range({0, length}) : 0;
    bot.replayClock = start - std::max(0.0, replay.delay.value_or(0));
    bot.replayPrevious = bot.replayClock - 1e-6;
    bot.replayBorn = bot.view.bornTick;
    place_replay(bot, replay);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 48639-48678) @f74986c
void replay_smokes(Bot& bot, const ReplayBehavior& replay, const Frame& frame)
{
    if (replay.smokes.empty() || bot.replayPrevious >= bot.replayClock) {
        return;
    }
    const double length = replay_length(replay);
    const double period = replay.playback == "once" ? 0
        : replay.playback == "pingpong" ? 2 * length : length;
    const auto life = std::llround(frame.settings.smokeLife / tick_seconds);
    for (std::size_t i = 0; i + 3 < replay.smokes.size(); i += 4) {
        const double at = replay.smokes[i];
        const double repeat = period > 0 ? std::floor((bot.replayClock - at) / period) : 0;
        const double crossed = at + repeat * period;
        if (repeat < 0 || crossed <= bot.replayPrevious || crossed > bot.replayClock) {
            continue;
        }
        auto slot = std::ranges::find_if(bot.smokes, [&](const Bot::Smoke& smoke) {
            return smoke.tick < 0 || frame.tick - smoke.tick >= life;
        });
        if (slot == bot.smokes.end()) {
            slot = std::ranges::min_element(bot.smokes, {}, &Bot::Smoke::tick);
        }
        *slot = {{replay.smokes[i + 1], replay.smokes[i + 2], replay.smokes[i + 3]}, frame.tick};
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 48465-48524) @f74986c
void studio_crouch(Bot& bot, const Frame& frame, double dt)
{
    const auto& cfg = bot.actor->studioCrouch;
    if (!cfg || !bot.view.alive) {
        return;
    }
    if (bot.crouchBorn != bot.view.bornTick) {
        bot.crouchBorn = bot.view.bornTick;
        bot.view.crouch = 0;
        bot.crouchLow = false;
        bot.crouchNext = frame.elapsed + bot.rng.range(cfg->interval);
        bot.crouchEnd = never;
    }
    if (bot.path.airborne || bot.cross.airborne || bot.replayAir || bot.jumpStart >= 0) {
        return;
    }
    const bool jumpPending = bot.jumpAt >= 0 && frame.elapsed >= bot.jumpAt;
    const bool still = bot.strafeCap > 0 ? bot.strafeWaiting : !bot.moving;
    if (jumpPending) {
        bot.crouchLow = false;
        bot.crouchEnd = never;
    } else if (bot.crouchLow && bot.view.crouch >= 1) {
        if (bot.crouchEnd < 0) {
            bot.crouchEnd = frame.elapsed + bot.rng.range(cfg->duration);
        } else if (frame.elapsed >= bot.crouchEnd) {
            bot.crouchLow = false;
            bot.crouchEnd = bot.crouchNext = never;
        }
    } else if (!bot.crouchLow && bot.view.crouch <= 0) {
        if (bot.crouchNext < 0) {
            bot.crouchNext = frame.elapsed + bot.rng.range(cfg->interval);
        }
        if (frame.elapsed >= bot.crouchNext && (!cfg->still || still)) {
            bot.crouchLow = true;
            bot.crouchEnd = bot.crouchNext = never;
        }
    }
    const double step = dt / std::max(0.01, frame.settings.crouchTransition);
    bot.view.crouch = std::clamp(bot.view.crouch + (bot.crouchLow ? step : -step), 0.0, 1.0);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 44818-44861) @f74986c
void jump_step(Bot& bot, const JumpBehavior& jump, const Frame& frame)
{
    if (bot.jumpStart < 0 && bot.view.crouch <= 0 && frame.elapsed >= bot.jumpAt) {
        bot.jumpStart = frame.elapsed;
    }
    if (bot.jumpStart < 0) {
        return;
    }
    const double gravity = jump.playerGravity.value_or(false) ? frame.settings.gravity
                                                              : frame.settings.jumpGravity;
    const double launch = std::sqrt(2 * gravity * jump.height);
    const double elapsed = frame.elapsed - bot.jumpStart;
    if (elapsed <= 2 * launch / gravity) {
        bot.view.offset.y += std::max(0.0, launch * elapsed - gravity * elapsed * elapsed / 2);
    } else {
        bot.jumpStart = never;
        bot.jumpAt = frame.elapsed + bot.rng.range(jump.interval);
    }
}

// port: app/site/next/js/BiMsX6Xn.js DN, Qb (D_iGclxB.js ss) @91eb5be
void sway_step(Bot& bot, const SwayBehavior& sway, const Frame& frame)
{
    constexpr double golden = 1.6180339887498949; // (1 + sqrt(5)) / 2
    constexpr double legacySpeed = 1.8;
    const double freq = sway.unit == "hz" ? sway.frequency
                                          : sway.frequency * legacySpeed / (2.0 * std::numbers::pi);
    const double r = 2.0 * std::numbers::pi * freq * frame.elapsed;
    const Vec3 axis = strafe_axis(bot);
    const double a = std::sin(r + bot.swayPhase) * sway.amplitude.x;
    bot.view.offset.x += a * axis.x;
    bot.view.offset.z += a * axis.z;
    bot.view.offset.y += std::sin(r / golden + bot.swayPhase + std::numbers::pi / 2.0)
        * sway.amplitude.y;
}

// port: app/site/next/js/BiMsX6Xn.js sN, O0 @91eb5be
double decay_scale(const DecayBehavior& decay, double elapsed)
{
    constexpr double minStart = 0.08;
    if (elapsed <= 0.0) {
        return minStart;
    }
    if (elapsed >= decay.lifetime) {
        return 0.0;
    }
    if (decay.growTime > 0.0 && elapsed < decay.growTime) {
        return minStart + (1.0 - minStart) * (elapsed / decay.growTime);
    }
    const double span = std::max(1e-6, decay.lifetime - decay.growTime);
    const double frac = std::min(1.0, std::max(0.0, (elapsed - decay.growTime) / span));
    return 1.0 - (1.0 - decay.minScale) * frac;
}

void decay_step(Bot& bot, const DecayBehavior& decay, const Frame& frame)
{
    if (!bot.view.alive) {
        return;
    }
    const double age = static_cast<double>(
        static_cast<std::int64_t>(frame.tick) - static_cast<std::int64_t>(bot.view.bornTick))
        * tick_seconds;
    if (age >= decay.lifetime) {
        bot.view.alive = bot.view.visible = false;
        bot.view.scale = 0.0;
        bot.expiredTick = frame.tick;
        return;
    }
    bot.view.scale = decay_scale(decay, age);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 44931-44957) @f74986c
void respawn_step(Bot& bot, const RespawnBehavior& respawn, const Frame& frame)
{
    if (bot.dispatch || !respawn.respawns()) {
        return;
    }
    if (bot.view.alive) {
        bot.respawnAt = never;
    } else if (bot.respawnAt < 0) {
        bot.respawnAt = frame.elapsed + bot.rng.range(respawn.delay);
    } else if (frame.elapsed >= bot.respawnAt) {
        bot.view.alive = true;
        bot.view.health = bot.fullHealth;
        bot.view.bornTick = frame.tick;
        bot.relocate = respawn.mode == "reSpawner";
        bot.view.visible = !bot.relocate;
        bot.respawnAt = never;
    }
}

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47677-47681) @f74986c
std::optional<double> ground(const Frame& frame, Vec3 position, double above, double below)
{
    const auto origin = position + up * above;
    for (const auto& hit : frame.ground.crossings(origin, -up, above + below)) {
        if (hit.entering) {
            return origin.y - hit.distance;
        }
    }
    return {};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47324-47326) @f74986c
void initialize(Bot& bot, const Frame& frame)
{
    bot.crosshairSensor = {};
    bot.crosshairSensor.config = bot.actor->crosshairTrigger;
    bot.crosshairSensor.armedBorn = bot.view.bornTick;
    bot.crosshairSensor.owner = bot.view.spawnerId; // bait-before-spawn-v1
    for (const auto& behavior : bot.actor->behaviors) {
        if (const auto* cross = behavior.as<CrossBehavior>()) {
            restart_cross(bot, *cross, frame);
        } else if (const auto* replay = behavior.as<ReplayBehavior>()) {
            restart_replay(bot, *replay);
        } else if (const auto* strafe = behavior.as<StrafeBehavior>()) {
            bot.strafeDirection = bot.rng.next() < 0.5 ? -1 : 1;
            bot.duelBurst = 0;
            bot.duelTapLeg = false;
            strafe_plan(bot, *strafe);
        } else if (const auto* jump = behavior.as<JumpBehavior>()) {
            bot.jumpAt = frame.elapsed + bot.rng.range(jump->interval);
            bot.jumpStart = never;
        } else if (behavior.as<PathBehavior>()) {
            bot.path = {};
        } else if (behavior.as<SwayBehavior>()) {
            bot.swayPhase = bot.rng.next() * 2.0 * std::numbers::pi;
        } else if (const auto* decay = behavior.as<DecayBehavior>()) {
            bot.expiredTick = -1;
            const double age = std::max(0.0,
                static_cast<double>(static_cast<std::int64_t>(frame.tick)
                    - static_cast<std::int64_t>(bot.view.bornTick)) * tick_seconds);
            bot.view.scale = decay_scale(*decay, age);
        }
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 47327-47339) @f74986c
void update_bot(Bot& bot, const Frame& frame)
{
    const auto old = bot.view.position + bot.view.offset;
    studio_crouch(bot, frame, tick_seconds);
    bot.speedScale = tag_scale(bot, frame.settings);
    if (bot.actor->studioCrouch) {
        bot.speedScale *= 1 - (1 - frame.settings.crouchSpeedRatio) * bot.view.crouch;
    }
    const bool cypherHold = bot.cypherHoldTick == frame.tick; // cypher-trap-stun-v1
    const auto heldOffset = bot.view.offset;
    bot.view.offset = cypherHold ? heldOffset : Vec3{};
    bool crosshairHold = false;
    if (bot.crosshairSensor.config) {
        if (bot.view.bornTick != bot.crosshairSensor.armedBorn) {
            bot.crosshairSensor.armedBorn = bot.view.bornTick;
            if (bot.crosshairSensor.config->repeatable) {
                bot.crosshairSensor.dwellAccum = 0.0;
                bot.crosshairSensor.dwellTarget.reset();
                bot.crosshairSensor.readyAt.reset();
                bot.crosshairSensor.fired = false;
            }
        }
        if (bot.view.alive) {
            crosshairHold = !step_crosshair_sensor(
                bot.crosshairSensor, bot.rng, frame.actors, frame, false);
        }
    }
    for (const auto& behavior : bot.actor->behaviors) {
        if (const auto* respawn = behavior.as<RespawnBehavior>()) {
            respawn_step(bot, *respawn, frame);
        } else if (cypherHold) {
            if (const auto* shooter = behavior.as<ShooterBehavior>(); shooter && !bot.cypherDazed) {
                update_shooter(bot, *shooter, frame);
            }
        } else if (crosshairHold) {
            if (const auto* shooter = behavior.as<ShooterBehavior>();
                shooter && !bot.crosshairSensor.config->holdShooter) {
                update_shooter(bot, *shooter, frame);
            }
        } else if (const auto* cross = behavior.as<CrossBehavior>()) {
            cross_step(bot, *cross, frame);
        } else if (const auto* path = behavior.as<PathBehavior>()) {
            path_step(bot, *path, frame);
        } else if (const auto* strafe = behavior.as<StrafeBehavior>()) {
            strafe_step(bot, *strafe, frame);
        } else if (const auto* jump = behavior.as<JumpBehavior>()) {
            jump_step(bot, *jump, frame);
        } else if (const auto* sway = behavior.as<SwayBehavior>()) {
            sway_step(bot, *sway, frame);
        } else if (const auto* decay = behavior.as<DecayBehavior>()) {
            decay_step(bot, *decay, frame);
        } else if (const auto* shooter = behavior.as<ShooterBehavior>()) {
            update_shooter(bot, *shooter, frame);
        } else if (const auto* replay = behavior.as<ReplayBehavior>(); replay && bot.view.alive) {
            if (bot.replayBorn != bot.view.bornTick) {
                restart_replay(bot, *replay);
            }
            if (replay->live == 1) {
                update_mirror(bot, *replay, frame);
                continue;
            }
            if (replay->live == 2) {
                update_hunter(bot, *replay, frame);
                continue;
            }
            if (replay->live == 3) {
                update_iso_duel(bot, *replay, frame);
                continue;
            }
            place_replay(bot, *replay);
            replay_smokes(bot, *replay, frame);
            bot.replayPrevious = bot.replayClock;
            if (replay->hold != "stop" || !bot.combatHold) {
                bot.replayClock += tick_seconds * replay->speed.value_or(1) * bot.speedScale;
            }
        }
    }
    const bool airborne = bot.path.airborne || bot.cross.airborne || bot.replayAir || bot.jumpStart >= 0;
    if (bot.airBorn != bot.view.bornTick) {
        bot.airBorn = bot.view.bornTick;
        bot.view.airPhase = 0;
        bot.view.airTime = 0;
    }
    if (!bot.view.alive) {
        bot.view.airPhase = 0;
        bot.view.airTime = 0;
    } else if (airborne) {
        if (bot.view.airPhase == 1 || bot.view.airPhase == 2) {
            bot.view.airTime += tick_seconds;
            if (bot.view.airPhase == 1 && (bot.view.airTime >= 2.5
                || (bot.view.airTime >= 0.4 && bot.replayAir && bot.replayVy < -1.0))) {
                bot.view.airPhase = 2;
                bot.view.airTime = 0;
            }
        } else {
            const bool rising = bot.jumpStart >= 0
                || (bot.path.airborne && bot.path.vertical > 0.5)
                || (bot.cross.airborne && bot.cross.vertical > 0.5)
                || (bot.replayAir && bot.replayVy > 0.5);
            bot.view.airPhase = rising ? 1 : 2;
            bot.view.airTime = 0;
        }
    } else if (bot.view.airPhase == 1 || bot.view.airPhase == 2) {
        bot.view.airPhase = 3;
        bot.view.airTime = 0;
    } else if (bot.view.airPhase == 3) {
        bot.view.airTime += tick_seconds;
        if (bot.view.airTime >= (bot.moving ? 0.3 : 0.66)) {
            bot.view.airPhase = 0;
            bot.view.airTime = 0;
        }
    }

    const Vec3 walkPos = bot.view.position + bot.view.offset;
    if (bot.walkBorn != bot.view.bornTick) {
        bot.walkBorn = bot.view.bornTick;
        bot.walkLastX = walkPos.x;
        bot.walkLastZ = walkPos.z;
        bot.view.walkVelocity = {};
        bot.view.hasWalkVelocity = false;
        bot.view.walkTime = static_cast<double>(bot.view.id) * 0.37;
        bot.walkRate = 1.0;
    } else {
        const double k = std::min(1.0, tick_seconds * 14.0);
        const double vx = (walkPos.x - bot.walkLastX) / tick_seconds;
        const double vz = (walkPos.z - bot.walkLastZ) / tick_seconds;
        const double sp = std::hypot(vx, vz);
        const bool isReplay = std::ranges::any_of(bot.actor->behaviors, [](const auto& b) {
            return b.template as<ReplayBehavior>() != nullptr;
        });
        const double lim = isReplay ? 40.0 : 20.0;
        if (sp < lim) {
            bot.view.walkVelocity.x += (vx - bot.view.walkVelocity.x) * k;
            bot.view.walkVelocity.z += (vz - bot.view.walkVelocity.z) * k;
        } else {
            bot.view.walkVelocity = {};
        }
        bot.view.hasWalkVelocity = true;
        const double nat = bot.view.crouch >= 1.0 ? 1.62 : bot.view.poseRunning ? 5.4 : 2.97;
        const double want = bot.moving ? std::clamp(sp / nat, 0.1, 1.5) : 1.0;
        bot.walkRate += (want - bot.walkRate) * std::min(1.0, tick_seconds * 60.0);
        bot.view.walkTime += tick_seconds * bot.walkRate;
        bot.walkLastX = walkPos.x;
        bot.walkLastZ = walkPos.z;
    }

    if (bot.snap && bot.view.alive) {
        auto probe = bot.view.position + bot.view.offset;
        probe.y = bot.view.position.y;
        if (const auto floor = ground(frame, probe, frame.settings.groundFollow,
                                      frame.settings.groundFollow)) {
            bot.view.position.y = *floor;
        }
    }
    const auto moved = bot.view.position + bot.view.offset - old;
    const bool wasMoving = bot.moving;
    bot.moving = std::hypot(moved.x, moved.z) > frame.settings.movingThreshold * tick_seconds;
    bot.view.poseMoving = bot.moving;
    if (bot.tagType >= 0 && !bot.path.airborne && !bot.cross.airborne
        && !bot.replayAir && bot.jumpStart < 0) {
        bot.tagTime += tick_seconds;
    }
    if (bot.crouchBorn != bot.view.bornTick) {
        studio_crouch(bot, frame, 0);
    }
    const auto& body = bot.actor->body;
    bot.view.armed = bot.magazine >= 0;
    bot.view.airborne = airborne;
    bot.view.reloading = bot.reloadTick >= 0;
    if (body.shape == BodyShape::humanoid) {
        const double runThreshold = (bot.view.poseRunning ? 3.8 : 4.4) * tick_seconds;
        bot.view.poseRunning = std::hypot(moved.x, moved.z) >= runThreshold;
    } else {
        bot.view.poseRunning = false;
    }
    if (body.shape == BodyShape::humanoid && bot.moving) {
        const double len = std::hypot(moved.x, moved.z);
        if (len > 0.0) {
            const double sn = std::sin(bot.view.yaw);
            const double cs = std::cos(bot.view.yaw);
            const double fwd = (moved.x * sn + moved.z * cs) / len;
            const double right = (moved.z * sn - moved.x * cs) / len;
            const auto comp = [&](std::string_view d) {
                return d == "forward" ? fwd : d == "back" ? -fwd : d == "right" ? right : -right;
            };
            if (!wasMoving || comp(bot.view.moveDir) <= 0.573576436351046) {
                std::string_view best = "forward";
                for (std::string_view cand : {"right", "left", "back"}) {
                    if (comp(cand) > comp(best)) {
                        best = cand;
                    }
                }
                bot.view.moveDir = best;
            }
        }
    } else {
        bot.view.moveDir = "forward";
    }
    if (bot.view.armed) {
        const auto run = frame.weapons.weapon(body.weapon.value_or("vandal")).runSpeed;
        const auto walk = .6 * run;
        bot.view.running = !bot.view.airborne && bot.view.crouch <= .5 &&
            body.motion != "walk" && body.motion != "crouch" && body.motion != "crouchWalk" &&
            std::hypot(moved.x, moved.z) >= (walk + run) * .5 * tick_seconds;
    }
}

// port: app/site/next/js/CnrSARj_.js (1005-1022, 3300-3343) @91eb5be
void update_facing(Bot& bot, const Frame& frame)
{
    for (const auto& entry : bot.actor->behaviors) {
        const auto* path = entry.as<PathBehavior>();
        if (!path || !path->extras.contains("arc") || path->waypoints.empty()) continue;
        const auto& arc = path->extras.at("arc");
        if (arc.value("facing", "player") != "tangent") continue;
        const double start = arc.value("start", 0.0) * std::numbers::pi / 180;
        const double radius = arc.value("radius", 4.0);
        const double cx = path->waypoints.front().x - radius * std::cos(start);
        const double cz = path->waypoints.front().z - radius * std::sin(start);
        const double direction = arc.value("direction", 1.0)
            * (arc.value("degrees", 360.0) < 360 && bot.path.index > arc.value("steps", std::size_t{0}) ? -1 : 1);
        const auto position = bot.view.position + bot.view.offset;
        bot.view.yaw = std::atan2(-(position.z - cz) * direction, (position.x - cx) * direction);
        bot.view.pitch = 0;
        bot.hasPitch = bot.facing = true;
        bot.heldYaw.reset();
        return;
    }
    const bool liveFacing = std::ranges::any_of(bot.actor->behaviors, [](const Behavior& entry) {
        if (const auto* value = entry.as<StrafeBehavior>()) return value->extras.value("facePlayer", false);
        if (const auto* value = entry.as<PathBehavior>()) return value->extras.value("facePlayer", false);
        if (const auto* value = entry.as<CrossBehavior>()) return value->extras.value("facePlayer", false);
        return false;
    });
    if (frame.faceAlways || liveFacing) {
        // bot-face-v1: rules.trackNoFire bots look straight at you every tick.
        const auto position = bot.view.position + bot.view.offset;
        bot.view.yaw = std::atan2(frame.eye.x - position.x, frame.eye.z - position.z);
        bot.facing = true;
        bot.heldYaw.reset();
        const double dx = frame.eye.x - position.x;
        const double dz = frame.eye.z - position.z;
        const double dy = frame.eye.y - (position.y + (1.85 - 0.43 * bot.view.crouch) * bot.view.scale);
        bot.view.pitch = std::clamp(std::atan2(dy, std::hypot(dx, dz)), -1.0471975511965976, 1.0471975511965976);
        bot.hasPitch = true;
        return;
    }
    if (!bot.face) {
        return;
    }
    const Vec3 toward = frame.eye - bot.view.position;
    const double want = std::atan2(toward.x, toward.z);
    if (!bot.facing) {
        bot.view.yaw = want;
        bot.facing = true;
        return;
    }
    const bool engaged = bot.readyTick >= 0;
    if (bot.moving && !engaged && !bot.hunt) {
        bot.heldYaw = bot.heldYaw.value_or(bot.view.yaw);
    } else {
        bot.heldYaw.reset();
    }
    const double goal = bot.heldYaw.value_or(want);
    const double diff = goal - bot.view.yaw;
    const double angle = std::atan2(std::sin(diff), std::cos(diff));
    const auto& s = frame.settings;
    const double rate = bot.hunt ? 25.132741228718345 : (engaged ? s.engagedTurnRate : s.idleTurnRate);
    const double ease = (engaged || bot.hunt) ? s.engagedTurnEase : s.idleTurnEase;
    const double cap = std::min(rate * tick_seconds,
                                std::abs(angle) * (1 - std::exp(-ease * tick_seconds)));
    const auto position = bot.view.position + bot.view.offset;
    const auto moved = position - bot.lastFacingPosition.value_or(position);
    bot.lastFacingPosition = position;
    const bool jumped = std::hypot(moved.x, moved.z) > s.turnJump;
    if (std::abs(angle) < s.turnEpsilon || !bot.view.visible || jumped) {
        bot.view.yaw = goal;
    } else {
        const double turn = bot.view.yaw + std::copysign(cap, angle);
        bot.view.yaw = std::atan2(std::sin(turn), std::cos(turn));
    }

    constexpr double pitchMax = 1.0471975511965976; // pi / 3
    const double dx = frame.eye.x - position.x;
    const double dz = frame.eye.z - position.z;
    const double dy = frame.eye.y - (position.y + (1.85 - 0.43 * bot.view.crouch) * bot.view.scale);
    const double pitchGoal = std::clamp(std::atan2(dy, std::hypot(dx, dz)), -pitchMax, pitchMax);
    const bool holdPitch = bot.moving && !engaged;
    const bool snapPitch = !bot.view.visible || jumped;
    if (!bot.hasPitch || snapPitch) {
        bot.view.pitch = pitchGoal;
        bot.hasPitch = true;
    } else if (!holdPitch) {
        const double pitchDiff = pitchGoal - bot.view.pitch;
        if (std::abs(pitchDiff) < s.turnEpsilon) {
            bot.view.pitch = pitchGoal;
        } else {
            const double pitchCap = std::min(rate * tick_seconds,
                std::abs(pitchDiff) * (1 - std::exp(-ease * tick_seconds)));
            bot.view.pitch += std::copysign(pitchCap, pitchDiff);
        }
    }
}

}
