#pragma once

// varied-bots-v1: every fighting bot (Hunters, Aim Rush layouts, the Iso duel) draws its own habits
// at each spawn when the scene has rules.variedBots. It only changes how the bot plays; the enemy
// rank still sets its reaction and accuracy. Without the rule nothing here runs, so older recorded
// runs play back the same.

#include "drill_random.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>

namespace av::sim::drill_detail {

struct Bot;
struct Frame;

enum class BotStyle : std::uint8_t { balanced, strafer, croucher, tapper, rusher, anchor };
inline constexpr int bot_style_count = 6;
std::string_view bot_style_name(BotStyle style);

// Scales are 1 for an average bot, chances are 0 to 1, weights are relative to each other.
struct Personality {
    bool active = false;
    BotStyle style = BotStyle::balanced;
    // movement
    double strafe = 1;     // strafe length scale
    double stop = 1;       // stop time scale
    double flip = .7;      // chance to change side
    double step = .6;      // weight of short steps
    double wide = .4;      // weight of wide strafes
    double push = .3;      // weight of moves toward you
    double back = .2;      // weight of moves away from you
    double stay = .3;      // weight of staying on the spot
    double combo = .2;     // chance that a short step chains into more, with no stop
    double jiggle = .15;   // chance to jiggle peek before the fight
    // crouch
    double crouch = .3;    // chance to crouch on a stop
    double crouchTime = .6; // seconds
    double spam = .15;     // chance that a crouch repeats up and down
    // fire
    double tap = 1, burst = 1, spray = 1; // weights, then changed by the distance
    double pause = 1;      // pause scale between two volleys
    // temper
    double nerve = .8;     // seconds under your crosshair before it moves off
    double react = .6;     // chance to change its plan when hit
    double cover = .15;    // weight of going back to cover
};

struct StyleState {
    enum class Phase : std::uint8_t { idle, stop, move, cover, hide };
    enum class Act : std::uint8_t { none, step, strafe, wide, push, back, stay, cover };

    std::int64_t born = -1;
    std::int64_t lastTick = -1000;
    Random rng;
    Phase phase = Phase::idle;
    Act act = Act::none;
    std::int64_t phStart = 0, phEnd = 0;
    double fx = 0, fz = 0;
    int dir = 1;
    int flips = 0; // side changes in a row
    int combo = 0;
    bool crouch = false;
    std::int64_t crouchAt = -1; // next time it goes down or up
    int crouchTurns = 0;
    bool crouchSpam = false;
    std::int64_t standUntil = -1;
    double crouchAmount = 0;
    double hp = 0;
    bool shield = false;
    std::int64_t reactAt = -1;
    int aimedTicks = 0;
    double strafeMood = 1, crouchMood = 0; // habits shift when hit
    bool jiggle = false;
    double leaveRun = 0; // Iso: seconds after the drop until it leaves the recorded opening
    // volley
    int volleyLeft = 0;
    double volleyPause = 0;
};

// Draws the bot's habits for this life.
void roll_personality(Bot& bot, const Frame& frame);
// Turns the habits on or off for this bot and draws new ones after a spawn.
void sync_personality(Bot& bot, bool on, const Frame& frame);

struct StyleFight {
    double vx = 0, vz = 0;
    double speed = 0;
    double keep = 5; // no closer than this when it moves toward you
    std::function<bool(double, double)> clear; // may it walk straight to this point?
    std::optional<std::pair<double, double>> cover;
    bool canRetreat = false; // the caller has its own way back (Hunter v2)
};

struct StyleMove {
    double x = 0, z = 0, v = 0;
    bool retreat = false; // use the caller's own way back now
    bool repeek = false;  // done hiding: come out again
};

StyleMove style_fight(Bot& bot, const StyleFight& in, const Frame& frame);
[[nodiscard]] bool style_hidden(const Bot& bot); // on its way to cover or behind it
void style_crouch(Bot& bot, bool fighting, double speed);

// Call after each shot. Returns the extra pause in seconds before the next one.
double style_after_shot(Bot& bot, double distance);

} // namespace av::sim::drill_detail
