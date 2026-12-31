#pragma once

#include "av/sim/scene_doc.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/vec3.hpp>

namespace av::sim::drill_detail {

struct Bot;
struct Frame;

struct HunterFieldCache {
    std::vector<double> dist;
    int cell = -1;
    std::int64_t tick = -99;
};

struct HunterNavGrid {
    double x0 = 0.0;
    double z0 = 0.0;
    double C = 0.5;
    int w = 0;
    int h = 0;
    bool hasWalk = false;
    std::vector<std::uint8_t> block;
    std::vector<double> hgt;
    HunterFieldCache base;
    std::unordered_map<std::string, HunterFieldCache> lanes;
    std::vector<int> queue;
};

struct HunterBotPos {
    double x = 0.0;
    double z = 0.0;
    std::int64_t tick = -1;
    std::string gridKey;
};

struct HunterH2Mem {
    std::string combo;
};

struct HunterSharedState {
    // iso-duel-bot-native-v1: the player's state the web keeps on `me` (me.isoDuelLast, me.isoRunRecent).
    std::string isoDuelLast;
    std::vector<int> isoRunRecent;
    std::unordered_map<std::string, HunterNavGrid> grids;
    // Keyed by bot id, not address: the bots move in memory when the actor list grows.
    // Ordered, so the separation push adds up in the same order on every run and build.
    std::map<std::uint32_t, HunterBotPos> positions;
    std::unordered_map<std::string, HunterH2Mem> h2Mem;
    std::int64_t playerShotTick = -1;
    std::array<int, 2> recentStyles{-1, -1}; // varied-bots-v1: BotStyle of the last two bots
};

struct HunterBotState {
    double vx = 0.0;
    double vz = 0.0;
    int see = 0;
    std::int64_t seeAt = -1000000000LL;
    int close = 0;
    int hold = 0;
    int fire = 0;
    double hx = 0.0;
    double hz = 0.0;
    int sa = 0;
    int l0 = -1;
    double pa = 0.0;
    bool hasPa = false;
    std::int64_t rxAt = -1;
    int pk = 0;
    int jgd = 0;
    int jph = 0;
    int jl = 0;
    int jsd = 1;
    int wide = 0;
    double jx = 0.0;
    double jz = 0.0;
    double fx = 0.0;
    double fz = 0.0;
    std::int64_t phEnd = 0;
    int dir = 1;
    int ph = 0;
    int lane = 0;
    bool hasLane = false;
    double baseAngle = std::numeric_limits<double>::quiet_NaN();
    int ln = 0;
    std::int64_t wt = -99;
    double wx = std::numeric_limits<double>::quiet_NaN();
    double wz = std::numeric_limits<double>::quiet_NaN();
    double gy = 0.0;
    bool hasGy = false;
    double gv = 0.0;
    bool air = false;
    double vy = 0.0;
    int pf = 0;
    std::string pp;
    std::int64_t jt = -1;
    bool hasJt = false;
    std::int64_t jn = 0;
    double cr = 0.0;
    bool hasCover = false; // varied-bots-v1: the last place out of your sight
    double coverX = 0.0;
    double coverZ = 0.0;
};

// iso-duel-bot-native-v1 (port: app/site/local/iso-duel-bot.mjs): Kill Contract duel bot (replay live 3).
struct IsoDuelBotState {
    std::string ph = "init";
    std::string plan;
    std::string next;
    int see = 0;
    std::int64_t seeAt = -1;
    double vx = 0.0;
    double vz = 0.0;
    double vy = 0.0;
    int dk = -1;
    std::int64_t phEnd = -1;
    int dir = 1;
    double fx = std::numeric_limits<double>::quiet_NaN();
    double fz = std::numeric_limits<double>::quiet_NaN();
    double hp = 0.0;
    int sh = 0;
    int jig = 0;
    double at = -1.0;
    int cr = 0;
    double ca = 0.0;
    std::int64_t upAt = -1;
    double po = 0.0;
    int open = 0;
    int run = -1;
    double mir = 1.0;
    bool air = false;
};

struct HunterH2State {
    struct Waypoint {
        double x = 0.0;
        double z = 0.0;
        bool via = false;
        bool dot = false;
        bool you = false;
    };
    struct TrailPt {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
    };

    bool initialized = false;
    double hp = 0.0;
    std::int64_t shot = -1;
    double cr = 0.0;
    int lastDot = -1;
    std::string lastMove;
    double speed = 0.0;
    std::int64_t wt = -99;
    double wx = std::numeric_limits<double>::quiet_NaN();
    double wz = std::numeric_limits<double>::quiet_NaN();
    std::string wk;
    double bd = 0.0;
    bool hasBd = false;
    std::int64_t bt = 0;
    std::string ph;
    std::string mv;
    std::string af;
    std::string fs;
    int di = -1;
    std::size_t ri = 0;
    std::int64_t t0 = 0;
    bool early = false;
    std::vector<Waypoint> route;
    std::vector<TrailPt> trail;
    double seen = 0.0;
    double blind = 0.0;
    double fdur = 0.0;
    std::int64_t ft = 0;
    std::int64_t at = 0;
    int ad = 0;
    int adSide = 1;
    std::int64_t adEnd = 0;
    std::int64_t jn = 0;
    int jl = 0;
    int jph = 0;
    int jsd = 1;
    double jx = 0.0;
    double jz = 0.0;
    double fx = 0.0;
    double fz = 0.0;
    std::int64_t jend = 0;
    std::int64_t until = 0;
    double cx = 0.0;
    double cz = 0.0;
    std::int64_t jt = -1;
    bool hasJt = false;
    bool pushHandedOff = false;
};

void mirror_collide(const ReplayBehavior& replay, double x, double z, double& outX, double& outZ);

// Hunter navigation helpers (ported from BiMsX6Xn.js @1.5.0).
HunterNavGrid aim_rush_walk_grid(const ReplayBehavior& replay);
HunterNavGrid& aim_rush_grid(HunterSharedState& shared, const ReplayBehavior& replay);
int aim_rush_cell(const HunterNavGrid& grid, double x, double z);
bool aim_rush_step(const HunterNavGrid& grid, int a, int b);
void aim_rush_walk_move(const HunterNavGrid& grid, glm::dvec3 pos, double& outX, double& outZ);
double aim_rush_walk_y(const HunterNavGrid& grid, double x, double z, HunterBotState& st, double dt,
                       double fallback);
const std::vector<double>& aim_rush_field(HunterNavGrid& grid, double px, double pz,
                                          std::int64_t tick, const std::string& laneKey);
bool aim_rush_clear(const HunterNavGrid& grid, double ax, double az, double bx, double bz);
int aim_rush_lane(const Bot& bot);
bool aim_rush_near(const HunterSharedState& shared, std::uint32_t self, const std::string& gridKey,
                   double x, double z, std::int64_t tick, double radius);
std::string aim_h2_key(double x, double z);
double aim_h2_path(HunterNavGrid& grid, HunterH2State& h, std::int64_t tick, double tx, double tz,
                   glm::dvec3 pos, const std::string& key);
bool aim_h2_stuck(HunterH2State& h, double dist, std::int64_t tick, double dt);
bool aim_h2_aimed_at(glm::dvec3 eye, double yaw, double x, double z);

void restart_hunter(Bot& bot, const ReplayBehavior& replay);
void restart_iso_duel(Bot& bot);
void update_iso_duel(Bot& bot, const ReplayBehavior& replay, const Frame& frame);
void update_hunter(Bot& bot, const ReplayBehavior& replay, const Frame& frame);

} // namespace av::sim::drill_detail
