#include "drill_personality.hpp"

#include "drill_runtime.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace av::sim::drill_detail {
namespace {

using Phase = StyleState::Phase;
using Act = StyleState::Act;

struct StyleRow {
    std::string_view name;
    double weight;
    Personality base;
};

const std::array<StyleRow, bot_style_count>& style_rows()
{
    static const std::array<StyleRow, bot_style_count> rows{{
        {"balanced", 1.2, {}},
        // Short nervous left-right steps, hardly ever crouches, fires in bursts.
        {"strafer", 1.1,
         {.strafe = .85, .stop = .7, .flip = .82, .step = 1.6, .wide = .3, .push = .2, .back = .15,
          .stay = .05, .combo = .55, .jiggle = .4, .crouch = .08, .crouchTime = .35,
          .spam = .05, .tap = .7, .burst = 1.6, .spray = .6, .pause = .85,
          .nerve = .45, .react = .8, .cover = .1}},
        // Drops low and sprays, often up and down again, strafes little.
        {"croucher", .9,
         {.strafe = .8, .stop = 1.35, .flip = .6, .step = .4, .wide = .25, .push = .3, .back = .1,
          .stay = 1.0, .combo = .08, .jiggle = .05, .crouch = .78, .crouchTime = .95,
          .spam = .35, .tap = .2, .burst = .7, .spray = 1.9, .pause = 1,
          .nerve = 1.1, .react = .5, .cover = .05}},
        // Wide clean strafes, one bullet at a time, stops only to shoot.
        {"tapper", 1.0,
         {.strafe = 1.2, .stop = .85, .flip = .62, .step = .5, .wide = .9, .push = .1, .back = .35,
          .stay = .2, .combo = .15, .jiggle = .25, .crouch = .15, .crouchTime = .4,
          .spam = .05, .tap = 2.4, .burst = .7, .spray = .1, .pause = 1,
          .nerve = .7, .react = .6, .cover = .25}},
        // Closes the distance with wide swings and long sprays.
        {"rusher", .9,
         {.strafe = 1.3, .stop = .75, .flip = .55, .step = .35, .wide = 1.0, .push = 1.5, .back = 0,
          .stay = .1, .combo = .2, .jiggle = .03, .crouch = .28, .crouchTime = .5,
          .spam = .12, .tap = .2, .burst = .9, .spray = 1.7, .pause = .75,
          .nerve = 1.0, .react = .45, .cover = 0}},
        // Patient: small moves, long stops, goes back behind cover after a fight.
        {"anchor", .8,
         {.strafe = .75, .stop = 1.5, .flip = .7, .step = .8, .wide = .2, .push = .02, .back = .6,
          .stay = .7, .combo = .1, .jiggle = .45, .crouch = .38, .crouchTime = .8,
          .spam = .08, .tap = 1.2, .burst = 1.3, .spray = .5, .pause = 1.2,
          .nerve = .9, .react = .7, .cover = 1.1}},
    }};
    return rows;
}

// Every number of a personality with the limits it must stay in.
struct Trait {
    double Personality::* value;
    double low, high;
};
constexpr std::array<Trait, 20> traits{{
    {&Personality::strafe, .55, 1.6},     {&Personality::stop, .55, 1.9},
    {&Personality::flip, .35, .92},       {&Personality::step, 0, 3},
    {&Personality::wide, 0, 3},           {&Personality::push, 0, 3},
    {&Personality::back, 0, 3},           {&Personality::stay, 0, 3},
    {&Personality::combo, 0, .75},
    {&Personality::jiggle, 0, .7},        {&Personality::crouch, 0, .92},
    {&Personality::crouchTime, .25, 1.5}, {&Personality::spam, 0, .6},
    {&Personality::tap, 0, 4},
    {&Personality::burst, 0, 4},          {&Personality::spray, 0, 4},
    {&Personality::pause, .55, 1.6},      {&Personality::nerve, .3, 1.6},
    {&Personality::react, .2, .95},       {&Personality::cover, 0, 2},
}};

std::int64_t after(std::int64_t tick, double seconds)
{
    return tick + std::max<std::int64_t>(1, std::llround(seconds / tick_seconds));
}

double between(Random& rng, double a, double b) { return a + rng.next() * (b - a); }

template <std::size_t N>
std::size_t weighted(Random& rng, const std::array<double, N>& weights)
{
    double sum = 0;
    for (const double w : weights) sum += w;
    double roll = rng.next() * sum;
    for (std::size_t k = 0; k < N; ++k) {
        if (weights[k] > 0 && (roll -= weights[k]) < 0) return k;
    }
    return 0;
}

} // namespace

std::string_view bot_style_name(BotStyle style)
{
    return style_rows()[static_cast<std::size_t>(style)].name;
}

void roll_personality(Bot& bot, const Frame& frame)
{
    auto& s = bot.style;
    s = {};
    s.born = static_cast<std::int64_t>(bot.view.bornTick);
    // Its own stream: the bot's main one, and so everything outside this file, draws as before.
    s.rng = bot.rng.fork(0x5bd1e995u ^ static_cast<std::uint32_t>(bot.view.bornTick) * 0x9e3779b1u
                         ^ bot.view.id * 0x85ebca6bu);
    auto& rng = s.rng;
    const auto& rows = style_rows();
    std::array<double, bot_style_count> weights{};
    for (std::size_t k = 0; k < weights.size(); ++k) weights[k] = rows[k].weight;
    // Not the style of the last two bots, so opponents in a row feel different.
    if (frame.hunter) {
        for (const int recent : frame.hunter->recentStyles) {
            if (recent >= 0) weights[static_cast<std::size_t>(recent)] = 0;
        }
    }
    const auto main = weighted(rng, weights);
    if (frame.hunter) {
        auto& recent = frame.hunter->recentStyles;
        recent = {static_cast<int>(main), recent[0]};
    }
    bot.personality = rows[main].base;
    bot.personality.style = static_cast<BotStyle>(main);
    bot.personality.active = true;
    // Some bots lean toward a second style, and every number moves a little.
    const auto second = rng.index(rows.size());
    const double lean = rng.next() < .35 ? between(rng, .15, .4) : 0;
    for (const auto& trait : traits) {
        auto& value = bot.personality.*trait.value;
        value += (rows[second].base.*trait.value - value) * lean;
        value = std::clamp(value * between(rng, .75, 1.25), trait.low, trait.high);
    }
    s.dir = rng.next() < .5 ? -1 : 1;
    s.jiggle = rng.next() < bot.personality.jiggle;
    s.leaveRun = between(rng, .08, .4); // it reacts to seeing you, it does not finish a swing
    s.hp = bot.view.health;
    s.shield = bot.view.isoShield;
}

void sync_personality(Bot& bot, bool on, const Frame& frame)
{
    if (!on) {
        bot.personality.active = false;
    } else if (!bot.personality.active
               || bot.style.born != static_cast<std::int64_t>(bot.view.bornTick)) {
        roll_personality(bot, frame);
    }
}

bool style_hidden(const Bot& bot)
{
    return bot.personality.active
        && (bot.style.phase == Phase::cover || bot.style.phase == Phase::hide);
}

StyleMove style_fight(Bot& bot, const StyleFight& in, const Frame& frame)
{
    auto& s = bot.style;
    const auto& who = bot.personality;
    auto& rng = s.rng;
    const auto tick = frame.tick;
    const auto p = bot.view.position;
    const auto R = [&](double a, double b) { return between(rng, a, b); };
    const auto T = [&](double seconds) { return after(tick, seconds); };
    const double dx = frame.eye.x - p.x, dz = frame.eye.z - p.z;
    const double far = std::max(1e-6, std::hypot(dx, dz));
    const double ux = dx / far, uz = dz / far, px = -uz, pz = ux; // toward you, across your view

    if (tick - s.lastTick > 32) { // a new fight, or it lost you for a while
        s.phase = Phase::idle;
        if (s.reactAt < tick) s.reactAt = -1;
        s.aimedTicks = 0;
        s.hp = bot.view.health;
        s.shield = bot.view.isoShield;
    }
    s.lastTick = tick;

    // What you do to it: a hit shifts its habits, a crosshair kept on it makes it move off.
    if (bot.view.health < s.hp - .01 || (s.shield && !bot.view.isoShield)) {
        if (rng.next() < who.react) {
            s.reactAt = T(R(.08, .22));
            s.strafeMood = std::clamp(s.strafeMood * R(.65, 1.55), .6, 1.7);
            s.crouchMood = std::clamp(s.crouchMood + R(-.35, .35), -.4, .4);
        }
    }
    s.hp = bot.view.health;
    s.shield = bot.view.isoShield;
    s.aimedTicks = aim_h2_aimed_at(frame.eye, frame.playerYaw, p.x, p.z)
        ? s.aimedTicks + 1 : std::max(0, s.aimedTicks - 2);

    StyleMove out{p.x, p.z, 0};
    const auto start_stop = [&](double scale) {
        s.phase = Phase::stop;
        s.phStart = tick;
        s.phEnd = T(std::max(.24, R(.3, .75) * who.stop * scale));
        s.crouchSpam = false;
        s.crouchAt = -1;
        s.crouchTurns = 0;
        const bool low = tick >= s.standUntil
            && rng.next() < std::clamp(who.crouch + s.crouchMood, 0.0, .95);
        if (!low) {
            s.crouch = false;
            return;
        }
        s.crouchSpam = rng.next() < who.spam;
        s.crouchTurns = s.crouchSpam ? 2 + 2 * static_cast<int>(rng.index(2)) : 1 + static_cast<int>(rng.index(2));
        if (s.crouch) --s.crouchTurns; // still low from the last stop
        else s.crouchAt = T(rng.next() < .5 ? .01 : R(.08, .3)); // at once, or once it is shooting
        s.phEnd = std::max(s.phEnd, T(who.crouchTime * R(.7, 1.2)));
    };
    const auto go_to = [&](double x, double z, Phase phase, double speed) {
        s.phase = phase;
        s.phStart = tick;
        s.fx = x;
        s.fz = z;
        s.phEnd = T(std::hypot(x - p.x, z - p.z) / std::max(.5, speed) + .5);
        s.crouchAt = -1;
        s.volleyLeft = 0; // the next stop starts a new volley
    };
    // A strafe of len m on side s.dir, or on the other side when that way is blocked.
    const auto strafe = [&](double len, double forward) {
        for (int side = 0; side < 2; ++side) {
            for (const double part : {1.0, .7, .45}) {
                const double x = p.x + (px * s.dir * len + ux * forward) * part;
                const double z = p.z + (pz * s.dir * len + uz * forward) * part;
                if (std::hypot(x - p.x, z - p.z) >= .35 && in.clear(x, z)) {
                    s.crouch = false; // always on its feet
                    go_to(x, z, Phase::move, in.speed);
                    return true;
                }
            }
            s.dir = -s.dir;
        }
        return false;
    };
    // Between crates or other bots: any short way out.
    const auto squeeze = [&] {
        const double turn = R(0, 6.2831853);
        for (int k = 0; k < 8; ++k) {
            const double a = turn + k * .78539816;
            const double x = p.x + std::cos(a) * .9, z = p.z + std::sin(a) * .9;
            if (!in.clear(x, z)) continue;
            s.crouch = false;
            go_to(x, z, Phase::move, in.speed);
            return true;
        }
        return false;
    };
    const auto step_length = [&] { return std::max(.4, R(.45, 1.0) * who.strafe); };
    const auto next_act = [&](bool forced) {
        std::array<double, 7> w{who.step, 1, who.wide, 0, who.back * (far < 6 ? 2 : 1), who.stay, 0};
        if (far > in.keep + .6) w[3] = who.push;
        if (forced) w[5] = 0;
        if (s.act == Act::none) w[2] = 0; // never opens a fight with a wide strafe
        const bool coverNear = in.cover
            && std::hypot(in.cover->first - p.x, in.cover->second - p.z) > .8
            && std::hypot(in.cover->first - p.x, in.cover->second - p.z) < 6
            && in.clear(in.cover->first, in.cover->second);
        if (coverNear || in.canRetreat) w[6] = who.cover * (forced ? 1.2 : .35);
        if (s.act != Act::none) w[static_cast<std::size_t>(s.act) - 1] *= .3; // not the same move again
        if (s.act == Act::stay) w[5] = 0;
        s.act = static_cast<Act>(weighted(rng, w) + 1);

        if (forced) {
            // Off your line: away from the side your crosshair is on.
            const double lx = -std::sin(frame.playerYaw), lz = -std::cos(frame.playerYaw);
            const double across = lx * px + lz * pz;
            if (std::abs(across) > .01) s.dir = across > 0 ? -1 : 1;
            else s.dir = -s.dir;
            s.flips = 0;
        } else if (rng.next() < (s.flips >= 3 ? .35 : who.flip)) {
            s.dir = -s.dir;
            ++s.flips;
        } else {
            s.flips = 0;
        }
        const double scale = who.strafe * s.strafeMood;
        bool moved = false;
        s.combo = 0;
        switch (s.act) {
        case Act::step:
            if (rng.next() < who.combo) s.combo = 1 + static_cast<int>(rng.index(3));
            moved = strafe(step_length(), 0);
            break;
        case Act::strafe: moved = strafe(std::clamp(R(1.1, 2.3) * scale, .7, 3.2), 0); break;
        case Act::wide: moved = strafe(std::clamp(R(2.3, 3.6) * scale, 1.8, 4.6), 0); break;
        case Act::push:
            moved = strafe(R(.6, 1.6) * scale, std::min(R(1.2, 2.6), far - in.keep));
            break;
        case Act::back: moved = strafe(R(.5, 1.5) * scale, -R(.8, 1.8)); break;
        case Act::cover:
            if (in.canRetreat) {
                out.retreat = true;
                s.phase = Phase::idle;
                s.crouch = false;
                return;
            }
            s.crouch = false;
            go_to(in.cover->first, in.cover->second, Phase::cover, in.speed);
            moved = true;
            break;
        default: break; // stay
        }
        if (!moved && s.act != Act::stay) moved = squeeze();
        if (!moved) start_stop(1);
    };

    if (s.phase == Phase::idle) {
        s.act = Act::none;
        start_stop(.9);
    }
    const bool react = s.reactAt >= 0 && tick >= s.reactAt;
    const double speed = std::hypot(in.vx, in.vz);
    switch (s.phase) {
    case Phase::stop: {
        if (s.crouchAt >= 0 && tick >= s.crouchAt) {
            s.crouch = !s.crouch;
            s.crouchAt = --s.crouchTurns > 0
                ? T(s.crouchSpam ? R(.17, .34) : who.crouchTime * R(.6, 1.3)) : -1;
        }
        // A short pause still leaves the bot time to get a shot off.
        const bool settled = tick - s.phStart > std::llround(.28 / tick_seconds);
        const bool nervous = settled && s.aimedTicks * tick_seconds > who.nerve;
        if (react || nervous || tick >= s.phEnd) {
            if (nervous) s.aimedTicks = 0;
            if (react) s.reactAt = -1;
            next_act(react || nervous);
        }
        break;
    }
    case Phase::move: {
        const bool there = std::hypot(s.fx - p.x, s.fz - p.z) < .12 && speed < .8;
        if (react) {
            s.reactAt = -1;
            next_act(true);
        } else if (there || tick >= s.phEnd) {
            if (s.combo > 0) {
                const int left = s.combo - 1;
                s.dir = -s.dir;
                if (!strafe(step_length(), 0)) start_stop(.7);
                s.combo = left;
            } else {
                start_stop(s.act == Act::step ? .75 : 1);
            }
        }
        break;
    }
    case Phase::cover:
        if (std::hypot(s.fx - p.x, s.fz - p.z) < .2 || tick >= s.phEnd) {
            s.phase = Phase::hide;
            s.phEnd = T(R(.35, 1.1));
            s.reactAt = -1;
        }
        break;
    case Phase::hide:
        if (react || tick >= s.phEnd) {
            s.reactAt = -1;
            s.phase = Phase::idle;
            out.repeek = true;
        }
        break;
    case Phase::idle: break;
    }

    if (s.phase == Phase::move || s.phase == Phase::cover) {
        out.x = s.fx;
        out.z = s.fz;
        out.v = in.speed;
    }
    // Low behind a box it could not see you: stand back up.
    if (s.crouch && (tick + s.born) % 8 == 0
        && !sight_clear(frame, p + Vec3{0, frame.settings.eyeCrouch, 0})
        && sight_clear(frame, p + Vec3{0, frame.settings.eyeStand, 0})) {
        s.crouch = false;
        s.crouchAt = -1;
        s.standUntil = T(1.2);
    }
    return out;
}

void style_crouch(Bot& bot, bool fighting, double speed)
{
    auto& s = bot.style;
    if (!fighting) s.crouch = false;
    const double step = tick_seconds / .15;
    const bool low = s.crouch && (s.crouchAmount > .3 || speed < .6); // comes to a stop first
    s.crouchAmount += std::clamp((low ? 1.0 : 0.0) - s.crouchAmount, -step, step);
}

double style_after_shot(Bot& bot, double distance)
{
    auto& s = bot.style;
    if (!bot.personality.active) return 0;
    const auto& who = bot.personality;
    auto& rng = s.rng;
    if (s.volleyLeft <= 0) {
        // Close up everyone sprays more, far away everyone taps more.
        const double t = std::clamp((distance - 6) / 16, 0.0, 1.0);
        const std::array<double, 3> w{who.tap * (.25 + 1.6 * t), who.burst,
                                      who.spray * (1.7 - 1.45 * t)};
        switch (weighted(rng, w)) {
        case 0:
            s.volleyLeft = rng.next() < .25 ? 2 : 1;
            s.volleyPause = between(rng, .14, .32) * who.pause;
            break;
        case 1:
            s.volleyLeft = 2 + static_cast<int>(rng.index(3));
            s.volleyPause = between(rng, .18, .4) * who.pause;
            break;
        default:
            s.volleyLeft = 8 + static_cast<int>(rng.index(13));
            s.volleyPause = between(rng, .3, .65) * who.pause;
        }
    }
    return --s.volleyLeft == 0 ? s.volleyPause : 0;
}

} // namespace av::sim::drill_detail
