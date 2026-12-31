#include "drill_hunter.hpp"

#include "av/sim/studio.hpp"
#include "drill_runtime.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace av::sim::drill_detail {

// port: app/site/next/js/BiMsX6Xn.js aimMirrorCollide, aimRushWalkGrid..aimRushNear, aimH2Path..aimH2AimedAt @1.5.0
void mirror_collide(const ReplayBehavior& replay, double x, double z, double& outX, double& outZ)
{
    constexpr double radius = 0.4;
    const auto& b = replay.solids;
    if (!b.empty()) {
        for (int pass = 0; pass < 3; ++pass) {
            bool moved = false;
            for (std::size_t q = 0; q + 5 < b.size(); q += 6) {
                const double c = b[q + 4];
                const double sn = b[q + 5];
                const double dx = x - b[q];
                const double dz = z - b[q + 1];
                const double lx = dx * c + dz * sn;
                const double lz = -dx * sn + dz * c;
                const double hx = b[q + 2];
                const double hz = b[q + 3];
                const double ex = lx - std::max(-hx, std::min(hx, lx));
                const double ez = lz - std::max(-hz, std::min(hz, lz));
                const double d = std::hypot(ex, ez);
                if (d >= radius) {
                    continue;
                }
                double nx = 0.0;
                double nz = 0.0;
                double push = 0.0;
                if (d > 1e-6) {
                    nx = ex / d;
                    nz = ez / d;
                    push = radius - d;
                } else {
                    const double fx = hx - std::abs(lx);
                    const double fz = hz - std::abs(lz);
                    if (fx < fz) {
                        nx = lx < 0 ? -1.0 : 1.0;
                        nz = 0.0;
                        push = fx + radius;
                    } else {
                        nx = 0.0;
                        nz = lz < 0 ? -1.0 : 1.0;
                        push = fz + radius;
                    }
                }
                x += (nx * c - nz * sn) * push;
                z += (nx * sn + nz * c) * push;
                moved = true;
            }
            if (!moved) {
                break;
            }
        }
    }
    if (replay.bounds.size() == 4) {
        x = std::max(replay.bounds[0] + radius, std::min(replay.bounds[1] - radius, x));
        z = std::max(replay.bounds[2] + radius, std::min(replay.bounds[3] - radius, z));
    }
    outX = x;
    outZ = z;
}

HunterNavGrid aim_rush_walk_grid(const ReplayBehavior& replay)
{
    HunterNavGrid grid;
    if (!replay.walk) {
        return grid;
    }
    DecodedWalkGrid decoded = unpack_walk(*replay.walk);
    grid.x0 = decoded.x0;
    grid.z0 = decoded.z0;
    grid.C = decoded.c;
    grid.w = decoded.w;
    grid.h = decoded.h;
    grid.hasWalk = true;
    grid.block = std::move(decoded.block);
    grid.hgt = std::move(decoded.hgt);

    constexpr double r_pad = 0.45;
    const auto& solids = replay.solids;
    const std::size_t n = grid.block.size();
    for (std::size_t k = 0; k < n; ++k) {
        if (grid.block[k]) {
            continue;
        }
        const double x = grid.x0 + (static_cast<double>(k % static_cast<std::size_t>(grid.w)) + 0.5) * grid.C;
        const double z = grid.z0 + (static_cast<double>(k / static_cast<std::size_t>(grid.w)) + 0.5) * grid.C;
        for (std::size_t q = 0; q + 5 < solids.size(); q += 6) {
            const double c = solids[q + 4];
            const double sn = solids[q + 5];
            const double dx = x - solids[q];
            const double dz = z - solids[q + 1];
            const double lx = dx * c + dz * sn;
            const double lz = -dx * sn + dz * c;
            if (std::abs(lx) < solids[q + 2] + r_pad && std::abs(lz) < solids[q + 3] + r_pad) {
                grid.block[k] = 1;
                break;
            }
        }
    }
    grid.base.dist.assign(n, std::numeric_limits<double>::infinity());
    grid.queue.assign(n, 0);
    return grid;
}

HunterNavGrid& aim_rush_grid(HunterSharedState& shared, const ReplayBehavior& replay)
{
    const std::string key = replay.gridKey.value_or("");
    const auto found = shared.grids.find(key);
    if (found != shared.grids.end()) {
        return found->second;
    }
    if (replay.walk && !replay.walk->runs.empty()) {
        return shared.grids.emplace(key, aim_rush_walk_grid(replay)).first->second;
    }
    const double bx0 = replay.bounds.size() == 4 ? replay.bounds[0] : -20.0;
    const double bx1 = replay.bounds.size() == 4 ? replay.bounds[1] : 20.0;
    const double bz0 = replay.bounds.size() == 4 ? replay.bounds[2] : -20.0;
    const double bz1 = replay.bounds.size() == 4 ? replay.bounds[3] : 20.0;
    constexpr double C = 0.5;
    constexpr double r_pad = 0.45;
    const int w = std::max(1, static_cast<int>(std::ceil((bx1 - bx0) / C)));
    const int h = std::max(1, static_cast<int>(std::ceil((bz1 - bz0) / C)));
    const std::size_t n = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);

    HunterNavGrid grid;
    grid.x0 = bx0;
    grid.z0 = bz0;
    grid.C = C;
    grid.w = w;
    grid.h = h;
    grid.hasWalk = false;
    grid.block.assign(n, 0);
    const auto& solids = replay.solids;
    for (int gz = 0; gz < h; ++gz) {
        for (int gx = 0; gx < w; ++gx) {
            const double x = bx0 + (static_cast<double>(gx) + 0.5) * C;
            const double z = bz0 + (static_cast<double>(gz) + 0.5) * C;
            const std::size_t idx = static_cast<std::size_t>(gz) * static_cast<std::size_t>(w)
                + static_cast<std::size_t>(gx);
            if (x < bx0 + r_pad || x > bx1 - r_pad || z < bz0 + r_pad || z > bz1 - r_pad) {
                grid.block[idx] = 1;
                continue;
            }
            for (std::size_t q = 0; q + 5 < solids.size(); q += 6) {
                const double c = solids[q + 4];
                const double sn = solids[q + 5];
                const double dx = x - solids[q];
                const double dz = z - solids[q + 1];
                const double lx = dx * c + dz * sn;
                const double lz = -dx * sn + dz * c;
                if (std::abs(lx) < solids[q + 2] + r_pad && std::abs(lz) < solids[q + 3] + r_pad) {
                    grid.block[idx] = 1;
                    break;
                }
            }
        }
    }
    grid.base.dist.assign(n, std::numeric_limits<double>::infinity());
    grid.queue.assign(n, 0);
    return shared.grids.emplace(key, std::move(grid)).first->second;
}

int aim_rush_cell(const HunterNavGrid& grid, double x, double z)
{
    if (grid.w <= 0 || grid.h <= 0 || grid.C <= 0.0) {
        return 0;
    }
    const int gx = std::max(0, std::min(grid.w - 1, static_cast<int>(std::floor((x - grid.x0) / grid.C))));
    const int gz = std::max(0, std::min(grid.h - 1, static_cast<int>(std::floor((z - grid.z0) / grid.C))));
    return gz * grid.w + gx;
}

bool aim_rush_step(const HunterNavGrid& grid, int a, int b)
{
    if (b < 0 || static_cast<std::size_t>(b) >= grid.block.size()) {
        return false;
    }
    if (grid.block[static_cast<std::size_t>(b)]) {
        return false;
    }
    if (!grid.hasWalk || a == b) {
        return true;
    }
    if (a < 0 || static_cast<std::size_t>(a) >= grid.hgt.size()) {
        return false;
    }
    const double ha = grid.hgt[static_cast<std::size_t>(a)];
    const double hb = grid.hgt[static_cast<std::size_t>(b)];
    return hb - ha <= 0.6 && ha - hb <= 2.5;
}

void aim_rush_walk_move(const HunterNavGrid& grid, glm::dvec3 pos, double& outX, double& outZ)
{
    if (!grid.hasWalk) {
        return;
    }
    const int a = aim_rush_cell(grid, pos.x, pos.z);
    if (grid.block[static_cast<std::size_t>(a)]) {
        return;
    }
    if (aim_rush_step(grid, a, aim_rush_cell(grid, outX, outZ))) {
        return;
    }
    if (aim_rush_step(grid, a, aim_rush_cell(grid, outX, pos.z))) {
        outZ = pos.z;
        return;
    }
    if (aim_rush_step(grid, a, aim_rush_cell(grid, pos.x, outZ))) {
        outX = pos.x;
        return;
    }
    outX = pos.x;
    outZ = pos.z;
}

double aim_rush_walk_y(const HunterNavGrid& grid, double x, double z, HunterBotState& st, double dt,
                       double fallback)
{
    if (!grid.hasWalk || grid.hgt.empty()) {
        return fallback;
    }
    const double C = grid.C;
    const auto cl = [](int v, int hi) { return std::max(0, std::min(hi, v)); };
    const int own = cl(static_cast<int>(std::floor((z - grid.z0) / C)), grid.h - 1) * grid.w
        + cl(static_cast<int>(std::floor((x - grid.x0) / C)), grid.w - 1);
    const double y0 = grid.hgt[static_cast<std::size_t>(own)];
    double y = 0.0;
    if (std::isnan(y0)) {
        y = st.hasGy ? st.gy : fallback;
    } else {
        const double fx = (x - grid.x0) / C - 0.5;
        const double fz = (z - grid.z0) / C - 0.5;
        const int ix = static_cast<int>(std::floor(fx));
        const int iz = static_cast<int>(std::floor(fz));
        const double tx = fx - ix;
        const double tz = fz - iz;
        auto at = [&](int a, int b) {
            const double v = grid.hgt[static_cast<std::size_t>(cl(b, grid.h - 1) * grid.w + cl(a, grid.w - 1))];
            return std::isnan(v) || std::abs(v - y0) > 0.6 ? y0 : v;
        };
        const double A = at(ix, iz) + (at(ix + 1, iz) - at(ix, iz)) * tx;
        const double B = at(ix, iz + 1) + (at(ix + 1, iz + 1) - at(ix, iz + 1)) * tx;
        y = A + (B - A) * tz;
    }
    if (!st.hasGy || y >= st.gy - 0.05) {
        st.gy = y;
        st.hasGy = true;
        st.gv = 0.0;
    } else {
        st.gv += 18.0 * dt;
        st.gy = std::max(y, st.gy - st.gv * dt);
    }
    return st.gy;
}

const std::vector<double>& aim_rush_field(HunterNavGrid& grid, double px, double pz,
                                          std::int64_t tick, const std::string& laneKey)
{
    const std::size_t n = grid.block.size();
    HunterFieldCache* F = &grid.base;
    if (!laneKey.empty()) {
        auto [it, inserted] = grid.lanes.emplace(laneKey, HunterFieldCache{});
        if (inserted) {
            it->second.dist.assign(n, std::numeric_limits<double>::infinity());
        }
        F = &it->second;
    }
    if (F->dist.size() != n) {
        F->dist.assign(n, std::numeric_limits<double>::infinity());
    }
    int cell = aim_rush_cell(grid, px, pz);
    if (n > 0 && grid.block[static_cast<std::size_t>(cell)]) {
        const int cx = cell % grid.w;
        const int cz = cell / grid.w;
        int best = -1;
        int bd = 1000000000;
        for (int oz = -6; oz <= 6; ++oz) {
            for (int ox = -6; ox <= 6; ++ox) {
                const int nx = cx + ox;
                const int nz = cz + oz;
                if (nx < 0 || nz < 0 || nx >= grid.w || nz >= grid.h) {
                    continue;
                }
                const int k = nz * grid.w + nx;
                if (grid.block[static_cast<std::size_t>(k)]) {
                    continue;
                }
                const int d = ox * ox + oz * oz;
                if (d < bd) {
                    bd = d;
                    best = k;
                }
            }
        }
        if (best >= 0) {
            cell = best;
        }
    }
    if (cell == F->cell || (tick - F->tick < 8 && tick >= F->tick)) {
        return F->dist;
    }
    F->cell = cell;
    F->tick = tick;
    auto& dist = F->dist;
    std::fill(dist.begin(), dist.end(), std::numeric_limits<double>::infinity());
    if (n == 0) {
        return dist;
    }
    std::size_t head = 0;
    std::size_t tail = 0;
    dist[static_cast<std::size_t>(cell)] = 0.0;
    grid.queue[tail++] = cell;
    const int w = grid.w;
    const int h = grid.h;
    while (head < tail) {
        const int c = grid.queue[head++];
        const int cx = c % w;
        const int cz = c / w;
        const double d = dist[static_cast<std::size_t>(c)];
        for (int oz = -1; oz <= 1; ++oz) {
            for (int ox = -1; ox <= 1; ++ox) {
                if (ox == 0 && oz == 0) {
                    continue;
                }
                const int nx = cx + ox;
                const int nz = cz + oz;
                if (nx < 0 || nz < 0 || nx >= w || nz >= h) {
                    continue;
                }
                const int k = nz * w + nx;
                const std::size_t ku = static_cast<std::size_t>(k);
                if (grid.block[ku] || !std::isinf(dist[ku])) {
                    continue;
                }
                if (ox != 0 && oz != 0
                    && (grid.block[static_cast<std::size_t>(cz * w + nx)]
                        || grid.block[static_cast<std::size_t>(nz * w + cx)])) {
                    continue;
                }
                if (grid.hasWalk) {
                    const double hc = grid.hgt[static_cast<std::size_t>(c)];
                    const double hk = grid.hgt[ku];
                    if (hc - hk > 0.6 || hk - hc > 2.5) {
                        continue;
                    }
                }
                dist[ku] = d + 1.0;
                grid.queue[tail++] = k;
            }
        }
    }
    return dist;
}

bool aim_rush_clear(const HunterNavGrid& grid, double ax, double az, double bx, double bz)
{
    if (grid.block.empty() || grid.C <= 0.0) {
        return false;
    }
    const double len = std::hypot(bx - ax, bz - az);
    const int n = static_cast<int>(std::ceil(len / (grid.C * 0.5)));
    if (grid.hasWalk) {
        int a = aim_rush_cell(grid, ax, az);
        for (int k = 1; k <= n; ++k) {
            const double u = static_cast<double>(k) / static_cast<double>(n);
            const int b = aim_rush_cell(grid, ax + (bx - ax) * u, az + (bz - az) * u);
            if (!aim_rush_step(grid, a, b)) {
                return false;
            }
            a = b;
        }
        return true;
    }
    for (int k = 1; k <= n; ++k) {
        const double u = static_cast<double>(k) / static_cast<double>(n);
        const int c = aim_rush_cell(grid, ax + (bx - ax) * u, az + (bz - az) * u);
        if (grid.block[static_cast<std::size_t>(c)]) {
            return false;
        }
    }
    return true;
}

int aim_rush_lane(const Bot& bot)
{
    static constexpr std::array<int, 5> lanes{0, -1, 1, -2, 2};
    int k = 0;
    if (bot.actor) {
        const std::string& id = bot.actor->id;
        const auto pos = id.find("actor-");
        if (pos != std::string::npos) {
            int num = 0;
            bool any = false;
            for (std::size_t i = pos + 6; i < id.size() && id[i] >= '0' && id[i] <= '9'; ++i) {
                any = true;
                num = num * 10 + (id[i] - '0');
            }
            if (any) {
                k = num - 1;
            }
        }
    }
    return lanes[static_cast<std::size_t>(((k % 5) + 5) % 5)];
}

// varied-bots-v1: a bot brushing a crate stands on a blocked cell, where every straight line fails.
// It may take a short step to a free cell; the real walls still stop it.
bool style_clear(const HunterNavGrid& grid, double ax, double az, double bx, double bz)
{
    if (!grid.block.empty() && grid.block[static_cast<std::size_t>(aim_rush_cell(grid, ax, az))]) {
        return std::hypot(bx - ax, bz - az) <= 1.0
            && !grid.block[static_cast<std::size_t>(aim_rush_cell(grid, bx, bz))];
    }
    return aim_rush_clear(grid, ax, az, bx, bz);
}

bool aim_rush_near(const HunterSharedState& shared, std::uint32_t self, const std::string& gridKey,
                   double x, double z, std::int64_t tick, double radius)
{
    for (const auto& [other, pos] : shared.positions) {
        if (other == self || pos.gridKey != gridKey || pos.tick > tick || tick - pos.tick > 2) {
            continue;
        }
        if (std::hypot(x - pos.x, z - pos.z) < radius) {
            return true;
        }
    }
    return false;
}

std::string aim_h2_key(double x, double z)
{
    return "h2:" + std::to_string(static_cast<long long>(std::floor(x * 100.0 + 0.5))) + ","
        + std::to_string(static_cast<long long>(std::floor(z * 100.0 + 0.5)));
}

double aim_h2_path(HunterNavGrid& grid, HunterH2State& h, std::int64_t tick, double tx, double tz,
                   glm::dvec3 pos, const std::string& key)
{
    const auto& D = aim_rush_field(grid, tx, tz, tick, key);
    const int here = aim_rush_cell(grid, pos.x, pos.z);
    if (D.empty()) {
        h.wx = tx;
        h.wz = tz;
        h.wt = tick;
        h.wk = key;
        return std::numeric_limits<double>::infinity();
    }
    const bool stale = std::isnan(h.wx) || h.wk != key || std::hypot(h.wx - pos.x, h.wz - pos.z) < 0.35
        || tick - h.wt >= 8;
    if (stale) {
        int c = here;
        int best = -1;
        int first = -1;
        auto ctr = [&](int k) {
            return std::pair<double, double>{
                grid.x0 + (static_cast<double>(k % grid.w) + 0.5) * grid.C,
                grid.z0 + (static_cast<double>(k / grid.w) + 0.5) * grid.C};
        };
        for (int step = 0; step < 16; ++step) {
            const int cx = c % grid.w;
            const int cz = c / grid.w;
            int nxt = -1;
            double nd = D[static_cast<std::size_t>(c)];
            for (int oz = -1; oz <= 1; ++oz) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const int nx = cx + ox;
                    const int nz = cz + oz;
                    if (nx < 0 || nz < 0 || nx >= grid.w || nz >= grid.h) {
                        continue;
                    }
                    const int k = nz * grid.w + nx;
                    if (D[static_cast<std::size_t>(k)] < nd) {
                        nd = D[static_cast<std::size_t>(k)];
                        nxt = k;
                    }
                }
            }
            if (nxt < 0) {
                break;
            }
            c = nxt;
            if (first < 0) {
                first = c;
            }
            const auto [wx, wz] = ctr(c);
            if (aim_rush_clear(grid, pos.x, pos.z, wx, wz)) {
                best = c;
            } else if (best >= 0) {
                break;
            }
        }
        const int pk = best >= 0 ? best : first;
        if (pk >= 0) {
            const auto [wx, wz] = ctr(pk);
            h.wx = wx;
            h.wz = wz;
        } else {
            h.wx = tx;
            h.wz = tz;
        }
        if (D[static_cast<std::size_t>(here)] <= 1.0
            || (pk < 0 && D[static_cast<std::size_t>(here)] == 0.0)) {
            h.wx = tx;
            h.wz = tz;
        }
        h.wt = tick;
        h.wk = key;
    }
    return D[static_cast<std::size_t>(here)];
}

bool aim_h2_stuck(HunterH2State& h, double dist, std::int64_t tick, double dt)
{
    if (!h.hasBd || dist < h.bd) {
        h.bd = dist;
        h.hasBd = true;
        h.bt = tick;
        return false;
    }
    return static_cast<double>(tick - h.bt) * dt > 1.0;
}

bool aim_h2_aimed_at(glm::dvec3 eye, double yaw, double x, double z)
{
    const double dx = x - eye.x;
    const double dz = z - eye.z;
    const double L = std::hypot(dx, dz);
    if (L < 1.0) {
        return false;
    }
    const double fx = -std::sin(yaw);
    const double fz = -std::cos(yaw);
    return (fx * dx + fz * dz) / L > std::cos(7.0 * std::numbers::pi / 180.0);
}

void restart_hunter(Bot& bot, const ReplayBehavior& replay)
{
    bot.hunter = {};
    bot.hunter.seeAt = -1;
    bot.hunter.phEnd = -1;
    bot.hunter.lane = aim_rush_lane(bot);
    bot.hunter.hasLane = true;
    bot.hunter2 = {};
    bot.replayBorn = bot.view.bornTick;
    bot.replayFire = replay.hv != 2;
    bot.replayAir = false;
    bot.hunt = true;
    bot.mirrorVy = 0.0;
    if (replay.frames.size() >= 3) {
        bot.view.position = {replay.frames[0], replay.frames[1], replay.frames[2]};
    }
    bot.crouchBorn = bot.view.bornTick;
    bot.view.crouch = 0.0;
    bot.crouchLow = false;
    bot.crouchNext = -1.0;
    bot.crouchEnd = -1.0;
}

namespace {

void hunter_separation(const HunterSharedState& shared, const Bot& self, const std::string& gridKey,
                       glm::dvec3 pos, std::int64_t tick, double& sx, double& sz)
{
    sx = 0.0;
    sz = 0.0;
    for (const auto& [other, q] : shared.positions) {
        if (other == self.view.id || q.gridKey != gridKey || q.tick > tick || tick - q.tick > 2) {
            continue;
        }
        const double ax = pos.x - q.x;
        const double az = pos.z - q.z;
        const double d = std::hypot(ax, az);
        if (d >= 1.4) {
            continue;
        }
        if (d < 1e-3) {
            sx += (self.view.bornTick % 2) != 0 ? 1.0 : -1.0;
            continue;
        }
        const double f = (1.4 - d) / 1.4;
        sx += ax / d * f;
        sz += az / d * f;
    }
}

void update_hunter_sight(Bot& bot, HunterBotState& s, glm::dvec3 pos, std::int64_t tick, double dt,
                         const Frame& frame)
{
    if ((tick + static_cast<std::int64_t>(bot.view.bornTick)) % 6 == 0) {
        const bool see = sight_clear(frame, {pos.x, pos.y + 1.5, pos.z});
        if (see) {
            s.see = 1;
            s.seeAt = tick;
        } else if (tick - s.seeAt > static_cast<std::int64_t>(std::floor(0.5 / dt + 0.5))) {
            s.see = 0;
        }
    }
}

// The player's own VALORANT acceleration and braking (iso-duel-move-v1), in m/s2.
double player_accel(double cur, double along, double want)
{
    if (want > 0 && along >= cur - 1e-6) return std::max(4.0, 24 - 3.2 * cur);
    return (30 + 3 * cur) * (want > 0 && along < 0 ? 1.25 : 1);
}

double player_brake_distance(double speed)
{
    double dist = 0, w = speed;
    while (w > .05) {
        const double dv = std::min(w, (30 + 3 * w) * .005);
        dist += (w - dv / 2) * .005;
        w -= dv;
    }
    return dist;
}

void steer_and_collide(Bot& bot, const ReplayBehavior& replay, HunterNavGrid& g,
                       HunterBotState& s, double gx, double gz, double v, double speed,
                       double accel, bool arrive, bool allowCrowd, double sx, double sz,
                       double dt, double& outX, double& outZ, double& outY)
{
    const auto p = bot.view.position;
    const bool styled = bot.personality.active; // varied-bots-v1: moves like a player
    if (styled && bot.style.crouchAmount > .05) v = 0; // stands up before it moves
    const double wx = gx - p.x;
    const double wz = gz - p.z;
    const double L = std::hypot(wx, wz);
    const double cur = std::hypot(s.vx, s.vz);
    const double brake = styled ? player_brake_distance(cur) + .03 : cur * cur / (2.0 * accel) + 0.04;
    const double want = (v <= 0.0 || L < 0.03) ? 0.0 : (arrive && L <= brake ? 0.0 : v);
    double tvx = L > 1e-6 ? wx / L * want : 0.0;
    double tvz = L > 1e-6 ? wz / L * want : 0.0;
    if (allowCrowd && want > 0.0) {
        const double push = speed * 1.2;
        tvx += sx * push;
        tvz += sz * push;
        const double m = std::hypot(tvx, tvz);
        if (m > speed && m > 1e-9) {
            tvx *= speed / m;
            tvz *= speed / m;
        }
    }
    double ddx = tvx - s.vx;
    double ddz = tvz - s.vz;
    const double dl = std::hypot(ddx, ddz);
    if (styled) {
        accel = player_accel(cur, cur > 1e-6 ? (s.vx * tvx + s.vz * tvz) / cur : 0, want);
    }
    const double acc = accel * dt;
    if (dl > acc && dl > 1e-9) {
        ddx *= acc / dl;
        ddz *= acc / dl;
    }
    double vx = s.vx + ddx;
    double vz = s.vz + ddz;
    if (want == 0.0 && std::hypot(vx, vz) < (styled ? .3 : 0.8)) {
        vx = 0.0;
        vz = 0.0;
    }
    outX = 0.0;
    outZ = 0.0;
    mirror_collide(replay, p.x + vx * dt, p.z + vz * dt, outX, outZ);
    if (g.hasWalk) {
        aim_rush_walk_move(g, p, outX, outZ);
    }
    s.vx = (outX - p.x) / dt;
    s.vz = (outZ - p.z) / dt;
    const double baseY = replay.frames.size() >= 2 ? replay.frames[1] : p.y;
    outY = g.hasWalk ? aim_rush_walk_y(g, outX, outZ, s, dt, baseY) : baseY;
}

// port: app/site/next/js/BiMsX6Xn.js aimRushUpdate (4502-4629) @1.5.0
void aim_rush_update(Bot& bot, const ReplayBehavior& replay, const Frame& frame, double dt)
{
    if (!frame.hunter || !(dt > 0.0)) {
        return;
    }
    const std::int64_t tick = frame.tick;
    auto& s = bot.hunter;
    auto p = bot.view.position;
    const auto P = frame.eye;
    auto& g = aim_rush_grid(*frame.hunter, replay);
    update_hunter_sight(bot, s, p, tick, dt, frame);
    const bool styled = bot.personality.active; // varied-bots-v1

    const double dx = P.x - p.x;
    const double dz = P.z - p.z;
    const double far = std::max(1e-6, std::hypot(dx, dz));
    const double speed = replay.runSpeed.value_or(5.4) * bot.speedScale;
    const double close = replay.closeRange.value_or(2.5);
    const double A = replay.accel.value_or(70.0);
    const std::string gridKey = replay.gridKey.value_or("");

    if (s.close == 1) {
        if (far > close + 0.7) {
            s.close = 0;
        }
    } else if (far < close) {
        s.close = 1;
    }

    const int fightVal = replay.fight.value_or(0);
    if (fightVal == 3) {
        const bool leaked = replay.leakBox
            ? (std::abs(p.x - replay.leakBox->x) < replay.leakBox->h
               && std::abs(p.z - replay.leakBox->z) < replay.leakBox->h)
            : (far < replay.leakRange.value_or(1.3));
        if (leaked && bot.leaveAt < 0.0) {
            bot.leaveAt = frame.elapsed;
        }
    }

    double sx = 0.0;
    double sz = 0.0;
    hunter_separation(*frame.hunter, bot, gridKey, p, tick, sx, sz);
    const bool crowded = std::hypot(sx, sz) > 0.05;

    double gx = p.x;
    double gz = p.z;
    double v = speed;
    bool fight = false;
    auto ticks_from_sec = [&](double sec) {
        return static_cast<std::int64_t>(std::floor(sec / dt + 0.5));
    };

    // varied-bots-v1: the fight follows this bot's own habits.
    const auto styled_fight = [&](double keep) {
        StyleFight in{.vx = s.vx, .vz = s.vz, .speed = speed, .keep = keep};
        in.clear = [&](double x, double z) {
            return style_clear(g, p.x, p.z, x, z)
                && !aim_rush_near(*frame.hunter, bot.view.id, gridKey, x, z, tick, 1.4);
        };
        if (s.hasCover) in.cover = std::pair{s.coverX, s.coverZ};
        const auto move = style_fight(bot, in, frame);
        gx = move.x;
        gz = move.z;
        v = move.v;
        if (move.repeek) { // out of cover again
            s.pk = 0;
            s.wide = 1;
        }
    };

    bool stopGo = false;
    if (replay.stopAt && s.sa < 1) {
        const double ds = std::hypot(replay.stopAt->x - p.x, replay.stopAt->z - p.z);
        if (ds < 0.15 || (ds < 0.6 && std::hypot(s.vx, s.vz) < 0.3)) {
            s.sa = 2;
        } else {
            stopGo = true;
        }
    }

    bool peekMode = false;
    if (fightVal == 2 && replay.peekFrom && replay.peekDir && far > 0.5 && !stopGo) {
        const double ahead = (p.x - replay.peekFrom->x) * replay.peekDir->x
            + (p.z - replay.peekFrom->z) * replay.peekDir->z;
        const double pd = replay.peekDist.value_or(5.0);
        if (s.l0 < 0) {
            s.l0 = ahead >= pd ? 1 : 0;
        }
        bool crossed = false;
        if (replay.peekA && replay.peekB) {
            const double qx = replay.peekB->x - replay.peekA->x;
            const double qz = replay.peekB->z - replay.peekA->z;
            const double QL = std::hypot(qx, qz) > 0.0 ? std::hypot(qx, qz) : 1.0;
            const double al = ((p.x - replay.peekA->x) * qx + (p.z - replay.peekA->z) * qz) / QL;
            crossed = (s.hasPa && s.pa >= pd && ahead < pd && al >= -0.5 && al <= QL + 0.5)
                || (s.l0 == 0 && s.see == 1 && far < pd + 1.0);
            s.pa = ahead;
            s.hasPa = true;
        } else {
            crossed = (s.l0 == 1 && ahead < pd) || (s.see == 1 && far < pd + 1.0);
        }
        if (replay.stopAt) {
            crossed = s.sa == 2;
            if (s.sa == 2) {
                s.sa = 1;
            }
        }
        if (styled && s.pk == 0 && s.see != 1) { // the last place out of your sight, to hide in again
            s.coverX = p.x;
            s.coverZ = p.z;
            s.hasCover = true;
        }
        if (s.pk == 0 && !crossed && s.see == 1) {
            if (s.rxAt < 0) {
                const double r = bot.rng.next();
                const double delay = r < 0.4 ? bot.rng.range({0.0, 0.15})
                    : r < 0.75              ? bot.rng.range({0.3, 0.8})
                                            : bot.rng.range({0.8, 1.6});
                s.rxAt = tick + ticks_from_sec(styled ? delay * .25 : delay);
            }
            if (tick >= s.rxAt) {
                s.pk = 2;
                s.rxAt = -1;
            }
        } else if (s.pk == 0 && s.see != 1) {
            s.rxAt = -1;
        }

        const double px = -dz / far;
        const double pz = dx / far;
        const double ux = dx / far;
        const double uz = dz / far;
        auto pick = [&](double len, double fwd) {
            for (int tries = 0; tries < 2; ++tries) {
                double tx = p.x + px * s.dir * len + ux * fwd;
                double tz = p.z + pz * s.dir * len + uz * fwd;
                for (int k = 0; k < 5 && !aim_rush_clear(g, p.x, p.z, tx, tz); ++k) {
                    tx = p.x + (tx - p.x) * 0.6;
                    tz = p.z + (tz - p.z) * 0.6;
                }
                if (aim_rush_clear(g, p.x, p.z, tx, tz) && std::hypot(tx - p.x, tz - p.z) > 0.6
                    && !aim_rush_near(*frame.hunter, bot.view.id, gridKey, tx, tz, tick, 1.4)) {
                    s.fx = tx;
                    s.fz = tz;
                    return true;
                }
                s.dir = -s.dir;
            }
            return false;
        };

        const bool sceneJiggle = replay.jigglePeek && !replay.jigglePeek->empty();
        if (s.pk == 0 && crossed && (sceneJiggle || (styled && bot.style.jiggle))
            && s.jgd == 0) {
            s.jgd = 1;
            const int cnt = (sceneJiggle && *replay.jigglePeek == "random" && bot.rng.next() < 0.5)
                ? 0
                : (bot.rng.next() < 0.5 ? 1 : 2);
            if (cnt > 0) {
                const int L0 = s.lane;
                int sd = L0 < 0 ? -1 : L0 > 0 ? 1 : (bot.rng.next() < 0.5 ? -1 : 1);
                auto ok = [&](int k) {
                    return aim_rush_clear(g, p.x, p.z, p.x + px * k * 0.6, p.z + pz * k * 0.6);
                };
                if (!ok(sd)) {
                    sd = -sd;
                }
                if (ok(sd)) {
                    s.pk = 4;
                    s.jx = p.x;
                    s.jz = p.z;
                    s.jsd = sd;
                    s.jl = cnt;
                    s.jph = 1;
                    s.fx = p.x + px * sd * 0.6;
                    s.fz = p.z + pz * sd * 0.6;
                    s.phEnd = tick + ticks_from_sec(0.45);
                }
            }
        }
        if (styled && s.pk == 0 && (crossed || s.wide == 1)) {
            s.wide = 0;
            s.pk = 2; // no wide swing: it fights from here
        }
        if (s.pk == 0 && (crossed || s.wide == 1)) {
            s.wide = 0;
            const int L0 = s.lane;
            const int pref = L0 < 0 ? -1 : L0 > 0 ? 1 : (bot.rng.next() < 0.5 ? -1 : 1);
            const double len = bot.rng.range({2.5, 3.5});
            auto reach = [&](int side) {
                static constexpr std::array<double, 5> fracs{1.0, 0.8, 0.6, 0.45, 0.3};
                for (const double f : fracs) {
                    const double tx = p.x + px * side * len * f + ux * 0.8;
                    const double tz = p.z + pz * side * len * f + uz * 0.8;
                    if (aim_rush_clear(g, p.x, p.z, tx, tz)
                        && !aim_rush_near(*frame.hunter, bot.view.id, gridKey, tx, tz, tick, 1.4)) {
                        return len * f;
                    }
                }
                return 0.0;
            };
            const double r1 = reach(pref);
            const double r2 = reach(-pref);
            s.dir = r2 > r1 + 0.3 ? -pref : pref;
            const double got = std::max(r1, r2);
            if (got >= 1.0) {
                s.fx = p.x + px * s.dir * got + ux * 0.8;
                s.fz = p.z + pz * s.dir * got + uz * 0.8;
                s.pk = 1;
            } else {
                double tx = p.x + ux * 1.5;
                double tz = p.z + uz * 1.5;
                for (int k = 0; k < 4 && !aim_rush_clear(g, p.x, p.z, tx, tz); ++k) {
                    tx = p.x + (tx - p.x) * 0.6;
                    tz = p.z + (tz - p.z) * 0.6;
                }
                s.fx = tx;
                s.fz = tz;
                s.pk = 1;
            }
            s.phEnd = tick + ticks_from_sec(1.0);
        }
        if (s.pk == 2 && s.see == 1 && crowded && !bot.combatHold && !style_hidden(bot)) {
            s.dir = (sx * px + sz * pz) >= 0.0 ? 1 : -1;
            if (pick(1.6, 0.0)) {
                s.pk = 3;
                bot.style.crouch = false; // varied-bots-v1: it stands up to make room
                bot.style.crouchAt = -1;
                s.phEnd = tick + ticks_from_sec(0.6);
            }
        }
        if (s.pk == 4) {
            peekMode = true;
            s.hold = 1;
            const double sp = std::hypot(s.vx, s.vz);
            const bool there = std::hypot(s.fx - p.x, s.fz - p.z) < 0.12 && sp < 0.8;
            if (s.jph == 3) {
                gx = p.x;
                gz = p.z;
                v = 0.0;
                if (tick >= s.phEnd) {
                    if (s.jl > 0) {
                        s.jph = 1;
                        s.fx = s.jx + px * s.jsd * 0.6;
                        s.fz = s.jz + pz * s.jsd * 0.6;
                        s.phEnd = tick + ticks_from_sec(0.45);
                    } else {
                        s.pk = 0;
                        s.wide = 1;
                    }
                }
            } else {
                gx = s.fx;
                gz = s.fz;
                v = speed;
                if (there || tick >= s.phEnd) {
                    if (s.jph == 1) {
                        s.jph = 2;
                        s.fx = s.jx;
                        s.fz = s.jz;
                        s.phEnd = tick + ticks_from_sec(0.45);
                    } else {
                        --s.jl;
                        s.jph = 3;
                        s.phEnd = tick + ticks_from_sec(bot.rng.range({0.15, 0.35}));
                    }
                }
            }
        } else if (s.pk == 1 || s.pk == 3) {
            peekMode = true;
            s.hold = 1;
            gx = s.fx;
            gz = s.fz;
            v = speed;
            const double sp = std::hypot(s.vx, s.vz);
            if ((std::hypot(s.fx - p.x, s.fz - p.z) < 0.12 && sp < 0.8) || tick >= s.phEnd) {
                s.pk = 2;
                gx = p.x;
                gz = p.z;
                v = 0.0;
            }
        } else if (s.pk == 2 && (s.see == 1 || style_hidden(bot))) {
            peekMode = true;
            s.hold = 1;
            v = 0.0;
            if (styled) styled_fight(5.0);
        }
    }

    if (peekMode) {
        fight = true;
    } else if (styled && fightVal == 1 && s.see == 1 && far < replay.holdRange.value_or(40.0)
               && far > 0.5 && !stopGo) {
        fight = true;
        s.hold = 1;
        styled_fight(replay.stopAt ? 1e9 : replay.keep.value_or(7.0));
    } else if (fightVal == 1 && s.see == 1 && far < replay.holdRange.value_or(40.0) && far > 0.5
               && !stopGo) {
        fight = true;
        const double px = -dz / far;
        const double pz = dx / far;
        const double ux = dx / far;
        const double uz = dz / far;
        const double keep = replay.keep.value_or(7.0);
        auto fwdOf = [&](double m) {
            if (replay.stopAt) {
                return 0.0;
            }
            if (far > keep) {
                return std::min(m, far - keep);
            }
            return far < keep - 3.0 ? -0.8 : 0.0;
        };
        auto pick = [&](double len, double fwd) {
            for (int tries = 0; tries < 2; ++tries) {
                double tx = p.x + px * s.dir * len + ux * fwd;
                double tz = p.z + pz * s.dir * len + uz * fwd;
                for (int k = 0; k < 5 && !aim_rush_clear(g, p.x, p.z, tx, tz); ++k) {
                    tx = p.x + (tx - p.x) * 0.6;
                    tz = p.z + (tz - p.z) * 0.6;
                }
                if (aim_rush_clear(g, p.x, p.z, tx, tz) && std::hypot(tx - p.x, tz - p.z) > 0.6
                    && !aim_rush_near(*frame.hunter, bot.view.id, gridKey, tx, tz, tick, 1.4)) {
                    s.fx = tx;
                    s.fz = tz;
                    return;
                }
                s.dir = -s.dir;
            }
            s.fx = p.x;
            s.fz = p.z;
        };
        if (s.hold != 1) {
            s.hold = 1;
            const int L0 = s.lane;
            s.dir = L0 < 0 ? -1 : L0 > 0 ? 1 : (bot.rng.next() < 0.5 ? -1 : 1);
            pick(bot.rng.range({2.2, 3.5}), fwdOf(1.5));
            s.ph = 0;
            s.phEnd = tick + ticks_from_sec(1.0);
        }
        if (s.ph == 1 && crowded) {
            s.dir = (sx * px + sz * pz) >= 0.0 ? 1 : -1;
            pick(1.8, 0.0);
            s.ph = 0;
            s.phEnd = tick + ticks_from_sec(0.6);
        }
        if (s.ph == 0) {
            gx = s.fx;
            gz = s.fz;
            const double sp = std::hypot(s.vx, s.vz);
            if ((std::hypot(s.fx - p.x, s.fz - p.z) < 0.12 && sp < 0.8) || tick >= s.phEnd) {
                s.ph = 1;
                s.phEnd = tick + ticks_from_sec(bot.rng.range({0.35, 0.7}));
            }
        } else {
            v = 0.0;
            if (tick >= s.phEnd) {
                s.dir = bot.rng.next() < 0.7 ? -s.dir : s.dir;
                pick(bot.rng.range({1.2, 2.4}), fwdOf(1.0));
                s.ph = 0;
                s.phEnd = tick + ticks_from_sec(0.8);
                gx = s.fx;
                gz = s.fz;
                v = speed;
            }
        }
    } else if (bot.combatHold && replay.hold != "move" && fightVal == 0 && !stopGo) {
        v = 0.0;
    } else if (fightVal == 0 && s.see == 1 && far < replay.holdRange.value_or(40.0) && !stopGo) {
        if (s.hold != 1) {
            const double sp = std::hypot(s.vx, s.vz);
            const double k = sp / (2.0 * A);
            s.hx = p.x + s.vx * k;
            s.hz = p.z + s.vz * k;
            s.hold = 1;
        }
        if (crowded && !bot.combatHold) {
            s.hx += sx * speed * 1.2 * dt;
            s.hz += sz * speed * 1.2 * dt;
        }
        const double J = replay.jiggle.value_or(0.0);
        if (J > 0.0 && far > 0.5) {
            const std::int64_t per = std::max<std::int64_t>(
                16, ticks_from_sec(0.45 + static_cast<double>(bot.view.bornTick % 5) * 0.06));
            const int side = ((tick + static_cast<std::int64_t>(bot.view.bornTick) * 7) / per) % 2
                ? 1
                : -1;
            gx = s.hx + (-dz / far) * side * J * 0.5;
            gz = s.hz + (dx / far) * side * J * 0.5;
            v = speed * 0.9;
        } else {
            gx = s.hx;
            gz = s.hz;
        }
    } else if (replay.stopAt && !stopGo) {
        s.hold = 0;
        v = 0.0;
        if (s.sa == 2) {
            s.sa = 1;
        }
    } else if (s.close == 1 && !stopGo && !(styled && s.see != 1 && far > 1.2)) {
        // varied-bots-v1: a bot next to you behind a crate walks round it instead of waiting there.
        s.hold = 0;
        v = 0.0;
    } else {
        s.hold = 0;
        const int lane = (stopGo || replay.leakBox || far <= 10.0) ? 0 : s.lane;
        double tx = stopGo ? replay.stopAt->x : replay.leakBox ? replay.leakBox->x : P.x;
        double tz = stopGo ? replay.stopAt->z : replay.leakBox ? replay.leakBox->z : P.z;
        if (lane != 0) {
            if (std::isnan(s.baseAngle)) {
                s.baseAngle = std::atan2(p.z - P.z, p.x - P.x);
            }
            const double a = s.baseAngle + static_cast<double>(lane) * 0.6;
            tx = P.x + std::cos(a) * 6.0;
            tz = P.z + std::sin(a) * 6.0;
        }
        if (lane != s.ln) {
            s.ln = lane;
            s.wt = -99;
            s.wx = std::numeric_limits<double>::quiet_NaN();
        }
        const std::string laneKey = stopGo
            ? ("stop" + std::to_string(tx) + "," + std::to_string(tz))
            : (lane != 0 ? std::to_string(lane) : std::string{});
        const auto& D = aim_rush_field(g, tx, tz, tick, laneKey);
        if (stopGo && !g.block.empty() && g.block[static_cast<std::size_t>(aim_rush_cell(g, tx, tz))]
            && D[static_cast<std::size_t>(aim_rush_cell(g, p.x, p.z))] <= 1.0) {
            s.sa = 2;
        }
        const bool reached = std::isnan(s.wx) || std::hypot(s.wx - p.x, s.wz - p.z) < 0.35;
        if ((reached || tick - s.wt >= 8) && !D.empty()) {
            int c = aim_rush_cell(g, p.x, p.z);
            int best = -1;
            int first = -1;
            auto ctr = [&](int k) {
                return std::pair<double, double>{
                    g.x0 + (static_cast<double>(k % g.w) + 0.5) * g.C,
                    g.z0 + (static_cast<double>(k / g.w) + 0.5) * g.C};
            };
            for (int step = 0; step < 16; ++step) {
                const int cx = c % g.w;
                const int cz = c / g.w;
                int nxt = -1;
                double nd = D[static_cast<std::size_t>(c)];
                for (int oz = -1; oz <= 1; ++oz) {
                    for (int ox = -1; ox <= 1; ++ox) {
                        const int nx = cx + ox;
                        const int nz = cz + oz;
                        if (nx < 0 || nz < 0 || nx >= g.w || nz >= g.h) {
                            continue;
                        }
                        const int k = nz * g.w + nx;
                        if (D[static_cast<std::size_t>(k)] < nd) {
                            nd = D[static_cast<std::size_t>(k)];
                            nxt = k;
                        }
                    }
                }
                if (nxt < 0) {
                    break;
                }
                c = nxt;
                if (first < 0) {
                    first = c;
                }
                const auto [wx, wz] = ctr(c);
                if (aim_rush_clear(g, p.x, p.z, wx, wz)) {
                    best = c;
                } else if (best >= 0) {
                    break;
                }
            }
            const int pick = best >= 0 ? best : first;
            if (pick >= 0) {
                const auto [wx, wz] = ctr(pick);
                s.wx = wx;
                s.wz = wz;
            } else if (stopGo) {
                s.wx = tx;
                s.wz = tz;
            } else {
                s.wx = P.x;
                s.wz = P.z;
            }
            s.wt = tick;
        }
        gx = s.wx;
        gz = s.wz;
    }

    const bool arrive = fight || s.hold == 1;
    double outX = 0.0;
    double outZ = 0.0;
    double outY = 0.0;
    steer_and_collide(
        bot, replay, g, s, gx, gz, v, speed, A, arrive, crowded && !arrive, sx, sz, dt,
        outX, outZ, outY);
    p = {outX, outY, outZ};
    s.air = false;
    s.vy = 0.0;
    if (replay.pose && !replay.pose->empty()) {
        const bool fighting = (fight || (s.hold == 1 && s.see == 1)) && s.pk != 4;
        const double G = frame.settings.gravity;
        const double jv = std::sqrt(2.0 * G * replay.jumpHeight.value_or(1.15));
        const double jt = 2.0 * jv / G;
        const double el = s.hasJt ? static_cast<double>(tick - s.jt) * dt : 1e9;
        const bool inAir = s.pp == "jump" && el < jt;
        if (fighting && s.pf == 0) {
            s.pf = 1;
            s.pp = *replay.pose == "random" ? (bot.rng.next() < 0.5 ? "crouch" : "jump")
                                            : *replay.pose;
            if (s.pp == "jump") {
                s.jt = tick;
                s.hasJt = true;
                s.jn = tick + ticks_from_sec(jt + bot.rng.range({0.6, 1.6}));
            }
        } else if (!fighting && !inAir) {
            s.pf = 0;
        }
        if (s.pf != 0 && fighting && s.pp == "jump" && !inAir && tick >= s.jn) {
            s.jt = tick;
            s.hasJt = true;
            s.jn = tick + ticks_from_sec(jt + bot.rng.range({0.6, 1.6}));
        }
        const double E = s.hasJt ? static_cast<double>(tick - s.jt) * dt : 1e9;
        if (s.pp == "jump" && E < jt) {
            p.y += std::max(0.0, jv * E - 0.5 * G * E * E);
            s.vy = jv - G * E;
            s.air = true;
        }
        const bool still = std::hypot(s.vx, s.vz) < 0.8;
        const double wantCrouch = (s.pf != 0 && fighting && s.pp == "crouch" && still) ? 1.0 : 0.0;
        s.cr += std::max(-dt / 0.15, std::min(dt / 0.15, wantCrouch - s.cr));
        bot.view.crouch = s.cr;
        bot.crouchLow = s.cr > 0.5;
    } else if (styled) {
        style_crouch(bot, fight && s.pk != 4, std::hypot(s.vx, s.vz));
        bot.view.crouch = bot.style.crouchAmount;
        bot.crouchLow = bot.view.crouch > 0.5;
    }
    bot.view.position = p;
    bot.replayAir = s.air;
    bot.mirrorVy = s.vy;
    (*frame.hunter).positions[bot.view.id] = {p.x, p.z, tick, gridKey};
}

// port: app/site/next/js/BiMsX6Xn.js aimH2Plan (4672-4704) @1.5.0
void aim_h2_plan(const ReplayBehavior& replay, Bot& bot, const Frame& frame, HunterNavGrid& g,
                 HunterH2State& h, glm::dvec3 p)
{
    auto& rng = bot.rng;
    const auto P = frame.eye;
    const double chaos = replay.chaos.value_or(0.5);
    const std::string memKey = replay.hid.value_or("");
    const std::string prevCombo = (*frame.hunter).h2Mem[memKey].combo;
    const auto& dots = replay.dots;
    const auto& vias = replay.vias;
    const std::vector<std::string> fallbackMoves{"wide"};
    const std::vector<std::string> fallbackAfter{"hold"};
    const auto& moves = !replay.moves.empty() ? replay.moves : fallbackMoves;
    const auto& after = !replay.after.empty() ? replay.after : fallbackAfter;

    auto pickStr = [&](const std::vector<std::string>& a) {
        return a[std::min(a.size() - 1,
            static_cast<std::size_t>(std::floor(rng.next() * static_cast<double>(a.size()))))];
    };

    int bestDi = -1;
    int bestVi = -1;
    std::string bestMv;
    std::string bestAf;
    std::string bestCombo;
    for (int tries = 0; tries < 10; ++tries) {
        int di = -1;
        if (!dots.empty()) {
            std::vector<int> c;
            for (int k = 0; k < static_cast<int>(dots.size()); ++k) {
                if (k != h.lastDot) {
                    c.push_back(k);
                }
            }
            if (c.empty()) {
                for (int k = 0; k < static_cast<int>(dots.size()); ++k) {
                    c.push_back(k);
                }
            }
            std::vector<int> notAimed;
            for (const int k : c) {
                const std::size_t idx = static_cast<std::size_t>(k);
                if (!aim_h2_aimed_at(frame.eye, frame.playerYaw, dots[idx].x, dots[idx].z)) {
                    notAimed.push_back(k);
                }
            }
            if (!notAimed.empty() && rng.next() < 0.5 + 0.5 * chaos) {
                c = std::move(notAimed);
            }
            di = c[std::min(c.size() - 1,
                static_cast<std::size_t>(std::floor(rng.next() * static_cast<double>(c.size()))))];
        }
        const int vi = !vias.empty()
            ? static_cast<int>(std::floor(rng.next() * static_cast<double>(vias.size())))
            : -1;
        std::string mv = pickStr(moves);
        if (moves.size() > 1 && mv == h.lastMove) {
            std::vector<std::string> other;
            for (const auto& m : moves) {
                if (m != h.lastMove) {
                    other.push_back(m);
                }
            }
            if (!other.empty()) {
                mv = pickStr(other);
            }
        }
        const std::string af = pickStr(after);
        const std::string combo =
            std::to_string(di) + "|" + std::to_string(vi) + "|" + mv + "|" + af;
        bestDi = di;
        bestVi = vi;
        bestMv = mv;
        bestAf = af;
        bestCombo = combo;
        if (combo != prevCombo) {
            break;
        }
    }
    h.di = bestDi;
    h.mv = bestMv;
    h.af = bestAf;
    h.lastDot = bestDi;
    h.lastMove = bestMv;
    (*frame.hunter).h2Mem[memKey].combo = bestCombo;

    HunterH2State::Waypoint end;
    if (bestDi >= 0) {
        const auto& pt = dots[static_cast<std::size_t>(bestDi)];
        end = {pt.x, pt.z, false, true, false};
    } else {
        end = {0.0, 0.0, false, false, true};
    }

    h.route.clear();
    if (bestVi >= 0
        && std::hypot(vias[static_cast<std::size_t>(bestVi)].x - p.x,
               vias[static_cast<std::size_t>(bestVi)].z - p.z)
            > 1.5) {
        const auto& vp = vias[static_cast<std::size_t>(bestVi)];
        h.route.push_back({vp.x, vp.z, true, false, false});
    } else if (vias.empty() && chaos > 0.0) {
        const double tx = end.you ? P.x : end.x;
        const double tz = end.you ? P.z : end.z;
        const double L = std::hypot(tx - p.x, tz - p.z);
        if (L > 6.0) {
            const double f = rng.range({0.35, 0.65});
            const double o = (rng.next() * 2.0 - 1.0) * (1.0 + 3.0 * chaos);
            const double qx = (tz - p.z) / L;
            const double qz = -(tx - p.x) / L;
            const double vx = p.x + (tx - p.x) * f + qx * o;
            const double vz = p.z + (tz - p.z) * f + qz * o;
            const int k = aim_rush_cell(g, vx, vz);
            if (!g.block.empty() && !g.block[static_cast<std::size_t>(k)]) {
                const auto& dist = aim_rush_field(
                    g, tx, tz, frame.tick, end.you ? std::string{} : aim_h2_key(tx, tz));
                if (static_cast<std::size_t>(k) < dist.size() && dist[static_cast<std::size_t>(k)] < 1e9) {
                    h.route.push_back({vx, vz, true, false, false});
                }
            }
        }
    }
    h.route.push_back(end);
    h.ri = 0;
    h.ph = "in";
    h.hasBd = false;
    h.t0 = frame.tick;
    h.trail.clear();
    h.early = rng.next() < 0.25 * chaos;
}

// port: app/site/next/js/BiMsX6Xn.js aimHunter2Update (4705-4798) @1.5.0
void aim_hunter2_update(Bot& bot, const ReplayBehavior& replay, const Frame& frame, double dt)
{
    if (!frame.hunter || !(dt > 0.0)) {
        return;
    }
    const std::int64_t tick = frame.tick;
    auto p = bot.view.position;
    const auto P = frame.eye;
    auto& g = aim_rush_grid(*frame.hunter, replay);
    auto& s = bot.hunter;
    auto& h = bot.hunter2;
    auto& rng = bot.rng;
    const double chaos = replay.chaos.value_or(0.5);
    const double A = replay.accel.value_or(70.0);
    const std::string gridKey = replay.gridKey.value_or("");

    update_hunter_sight(bot, s, p, tick, dt, frame);

    if (!h.initialized) {
        h.initialized = true;
        h.hp = bot.view.health;
        h.shot = frame.hunter->playerShotTick;
        h.cr = 0.0;
        h.lastDot = -1;
        h.wt = -99;
        h.speed = replay.runSpeed.value_or(5.4) * (1.0 + (rng.next() - 0.5) * 0.24 * chaos);
        if (bot.personality.active) h.speed = std::min(h.speed, replay.runSpeed.value_or(5.4));
        aim_h2_plan(replay, bot, frame, g, h, p);
    }
    if (h.ph == "push") {
        bot.replayFire = true;
        ReplayBehavior pushReplay = replay;
        pushReplay.fight = 1;
        pushReplay.hv = 0;
        pushReplay.pose.reset();
        aim_rush_update(bot, pushReplay, frame, dt);
        return;
    }

    const double dx = P.x - p.x;
    const double dz = P.z - p.z;
    const double far = std::max(1e-6, std::hypot(dx, dz));
    const double ux = dx / far;
    const double uz = dz / far;
    const double px = -uz;
    const double pz = ux;
    const double speed = h.speed * bot.speedScale;

    const bool shot = frame.hunter->playerShotTick != h.shot;
    if (shot) {
        h.shot = frame.hunter->playerShotTick;
    }
    const bool hit = bot.view.health < h.hp;
    h.hp = bot.view.health;

    const double sp = std::hypot(s.vx, s.vz);
    auto R = [&](double a, double b) { return a + rng.next() * (b - a); };
    auto T = [&](double sec) { return tick + static_cast<std::int64_t>(std::floor(sec / dt + 0.5)); };

    double gx = p.x;
    double gz = p.z;
    double v = speed;
    int fire = 0;
    bool fight = false;
    bool run = false;

    auto startFight = [&]() {
        h.ph = "fight";
        h.ft = tick;
        h.seen = 0.0;
        h.blind = 0.0;
        h.fdur = h.af == "push" ? R(1.0, 2.5) : R(0.8, 2.2) * (1.0 + 0.5 * chaos * (rng.next() - 0.5));
        const std::vector<std::string> fallbackFights{"stand"};
        const auto& fs = !replay.fights.empty() ? replay.fights : fallbackFights;
        if (h.mv == "crouch") {
            h.fs = "crouch";
        } else if (h.mv == "jump") {
            h.fs = "jump";
        } else {
            h.fs = fs[std::min(fs.size() - 1,
                static_cast<std::size_t>(std::floor(rng.next() * static_cast<double>(fs.size()))))];
        }
        h.ad = 0;
        h.adEnd = T(R(0.35, 0.7));
        h.jn = tick;
    };

    auto startPeek = [&]() {
        // varied-bots-v1: it already sees you, so no swing.
        if (h.mv == "hold" || (bot.personality.active && h.mv != "jump" && s.see == 1)) {
            startFight();
            return;
        }
        const double len = h.mv == "crouch" ? R(1.5, 2.5) : R(2.5, 3.5) + chaos * R(-0.6, 0.8);
        auto reach = [&](int side) {
            static constexpr std::array<double, 5> fracs{1.0, 0.8, 0.6, 0.45, 0.3};
            for (const double f : fracs) {
                const double tx = p.x + px * side * len * f + ux * 0.8;
                const double tz = p.z + pz * side * len * f + uz * 0.8;
                if (aim_rush_clear(g, p.x, p.z, tx, tz)
                    && !aim_rush_near(*frame.hunter, bot.view.id, gridKey, tx, tz, tick, 1.4)) {
                    return len * f;
                }
            }
            return 0.0;
        };
        int side = rng.next() < 0.5 ? -1 : 1;
        const double r1 = reach(side);
        const double r2 = reach(-side);
        if (r2 > r1 + 0.3 || (r1 < 1.0 && r2 >= 1.0)) {
            side = -side;
        }
        const double got = std::max(r1, r2);
        if (got >= 1.0) {
            h.fx = p.x + px * side * got + ux * 0.8;
            h.fz = p.z + pz * side * got + uz * 0.8;
        } else {
            double tx = p.x + ux * 1.5;
            double tz = p.z + uz * 1.5;
            for (int k = 0; k < 4 && !aim_rush_clear(g, p.x, p.z, tx, tz); ++k) {
                tx = p.x + (tx - p.x) * 0.6;
                tz = p.z + (tz - p.z) * 0.6;
            }
            h.fx = tx;
            h.fz = tz;
        }
        h.ph = "swing";
        h.until = T(1.0);
        if (h.mv == "jump") {
            h.jt = tick;
            h.hasJt = true;
        }
    };

    auto arrive = [&]() {
        h.ph = "pre";
        h.at = tick;
        h.jl = 0;
        const bool aimed = aim_h2_aimed_at(frame.eye, frame.playerYaw, p.x, p.z)
            && rng.next() < 0.4 + 0.6 * chaos;
        if (h.mv == "delay" || aimed) {
            h.until = T(h.mv == "delay" ? R(0.3, 0.3 + 1.7 * (0.3 + 0.7 * chaos)) : R(0.3, 1.0));
        } else {
            h.until = tick;
        }
        if (h.mv == "jiggle") {
            h.jl = rng.next() < 0.5 ? 1 : 2;
            h.jph = 1;
            h.jx = p.x;
            h.jz = p.z;
            h.jsd = rng.next() < 0.5 ? -1 : 1;
            if (!aim_rush_clear(g, p.x, p.z, p.x + px * h.jsd * 0.6, p.z + pz * h.jsd * 0.6)) {
                h.jsd = -h.jsd;
            }
            h.fx = p.x + px * h.jsd * 0.6;
            h.fz = p.z + pz * h.jsd * 0.6;
            h.jend = T(0.45);
        }
    };

    auto goBack = [&]() {
        const HunterH2State::TrailPt* cover = nullptr;
        for (int k = static_cast<int>(h.trail.size()) - 1; k >= 0; --k) {
            const auto& q = h.trail[static_cast<std::size_t>(k)];
            if (std::hypot(q.x - p.x, q.z - p.z) < 2.0) {
                continue;
            }
            if (!cover) {
                cover = &q;
            }
            if (!sight_clear(frame, {q.x, q.y + 1.5, q.z})) {
                cover = &q;
                break;
            }
        }
        if (!cover) {
            h.ph = "wait";
            h.until = T(R(0.3, 0.8));
            return;
        }
        h.ph = "back";
        h.cx = cover->x;
        h.cz = cover->z;
        h.until = T(3.0);
    };

    if (h.ph == "in" && h.ri < h.route.size()) {
        run = true;
        const auto tg = h.route[h.ri];
        if (h.trail.empty()
            || std::hypot(h.trail.back().x - p.x, h.trail.back().z - p.z) > 0.5) {
            h.trail.push_back({p.x, p.y, p.z});
            if (h.trail.size() > 24) {
                h.trail.erase(h.trail.begin());
            }
        }
        if (tg.you) {
            aim_h2_path(g, h, tick, P.x, P.z, p, "");
            gx = h.wx;
            gz = h.wz;
            if ((s.see == 1 && far < replay.holdRange.value_or(40.0)) || far < 2.5) {
                arrive();
            }
        } else {
            const std::string key = aim_h2_key(tg.x, tg.z);
            const double d = aim_h2_path(g, h, tick, tg.x, tg.z, p, key);
            gx = h.wx;
            gz = h.wz;
            const double ds = std::hypot(tg.x - p.x, tg.z - p.z);
            const bool inWall =
                !g.block.empty() && g.block[static_cast<std::size_t>(aim_rush_cell(g, tg.x, tg.z))] != 0;
            if (tg.via) {
                if (ds < 1.0 || !(d < 1e9) || (inWall && d <= 1.0)
                    || aim_h2_stuck(h, d, tick, dt)) {
                    ++h.ri;
                    h.hasBd = false;
                }
            } else if (ds < 0.15 || (ds < 0.6 && sp < 0.3 && tick - h.t0 > 10) || !(d < 1e9)
                       || (inWall && d <= 1.0) || aim_h2_stuck(h, d, tick, dt)) {
                h.hasBd = false;
                arrive();
            }
            if (h.ph == "in" && h.early && s.see == 1 && far < 25.0
                && tick - h.t0 > static_cast<std::int64_t>(std::floor(0.5 / dt + 0.5))) {
                arrive();
            }
        }
    }
    if (h.ph == "pre") {
        v = 0.0;
        run = false;
        if (h.jl > 0) {
            if (h.jph == 3) {
                if (tick >= h.jend) {
                    h.jph = 1;
                    h.fx = h.jx + px * h.jsd * 0.6;
                    h.fz = h.jz + pz * h.jsd * 0.6;
                    h.jend = T(0.45);
                }
            } else {
                gx = h.fx;
                gz = h.fz;
                v = speed;
                if ((std::hypot(h.fx - p.x, h.fz - p.z) < 0.12 && sp < 0.8) || tick >= h.jend) {
                    if (h.jph == 1) {
                        h.jph = 2;
                        h.fx = h.jx;
                        h.fz = h.jz;
                        h.jend = T(0.45);
                    } else {
                        --h.jl;
                        h.jph = 3;
                        h.jend = T(R(0.15, 0.35));
                        if (h.jl == 0) {
                            startPeek();
                        }
                    }
                }
            }
        } else if (tick >= h.until) {
            startPeek();
        }
    }
    if (h.ph == "swing") {
        gx = h.fx;
        gz = h.fz;
        v = speed;
        if ((std::hypot(h.fx - p.x, h.fz - p.z) < 0.12 && sp < 0.8) || tick >= h.until
            || (bot.personality.active && h.mv != "jump" && s.see == 1)) {
            startFight();
            gx = p.x;
            gz = p.z;
            v = 0.0;
        }
    }
    if (h.ph == "fight") {
        fight = true;
        fire = 1;
        v = 0.0;
        gx = p.x;
        gz = p.z;
        if (s.see == 1) {
            h.seen += dt;
            h.blind = 0.0;
        } else {
            h.blind += dt;
        }
        bool retreat = false;
        const bool styled = bot.personality.active && h.fs != "jump"; // varied-bots-v1
        if (styled) {
            if (s.see == 1) {
                StyleFight in{.vx = s.vx, .vz = s.vz, .speed = speed, .keep = 5.0};
                in.clear = [&](double x, double z) {
                    return style_clear(g, p.x, p.z, x, z)
                        && !aim_rush_near(*frame.hunter, bot.view.id, gridKey, x, z, tick, 1.4);
                };
                in.canRetreat = h.trail.size() > 4;
                const auto move = style_fight(bot, in, frame);
                gx = move.x;
                gz = move.z;
                v = move.v;
                retreat = move.retreat;
            }
        } else if (h.fs == "ad") {
            if (h.ad == 1) {
                gx = h.fx;
                gz = h.fz;
                v = speed;
                if ((std::hypot(h.fx - p.x, h.fz - p.z) < 0.12 && sp < 0.8) || tick >= h.adEnd) {
                    h.ad = 0;
                    h.adEnd = T(R(0.35, 0.7));
                }
            } else if (tick >= h.adEnd && s.see == 1) {
                const int sd = rng.next() < 0.7 ? -h.adSide : h.adSide;
                const double L = R(1.2, 2.4);
                double tx = p.x + px * sd * L;
                double tz = p.z + pz * sd * L;
                for (int k = 0; k < 4 && !aim_rush_clear(g, p.x, p.z, tx, tz); ++k) {
                    tx = p.x + (tx - p.x) * 0.6;
                    tz = p.z + (tz - p.z) * 0.6;
                }
                h.adSide = sd;
                if (std::hypot(tx - p.x, tz - p.z) > 0.6) {
                    h.fx = tx;
                    h.fz = tz;
                    h.ad = 1;
                    h.adEnd = T(0.8);
                } else {
                    h.adEnd = T(0.3);
                }
            }
        }
        const bool shotAt = (shot || hit) && s.see == 1;
        if (h.af == "push" && h.seen > h.fdur) {
            h.ph = "push";
        } else if (h.af == "repeek"
                   && (h.seen > h.fdur || (shotAt && rng.next() < 0.5 + 0.5 * chaos))) {
            goBack();
        } else if (h.blind > 4.0 || retreat) {
            goBack();
        }
    }
    if (h.ph == "back") {
        run = true;
        aim_h2_path(g, h, tick, h.cx, h.cz, p, aim_h2_key(h.cx, h.cz));
        gx = h.wx;
        gz = h.wz;
        if (std::hypot(h.cx - p.x, h.cz - p.z) < 0.4 || tick >= h.until) {
            h.ph = "wait";
            h.until = T(R(0.3, 0.3 + 1.2 * chaos));
        }
    }
    if (h.ph == "wait") {
        v = 0.0;
        gx = p.x;
        gz = p.z;
        run = false;
        if (tick >= h.until) {
            aim_h2_plan(replay, bot, frame, g, h, p);
        }
    }
    if (h.ph == "push") {
        bot.replayFire = true;
        return;
    }

    double sx = 0.0;
    double sz = 0.0;
    hunter_separation(*frame.hunter, bot, gridKey, p, tick, sx, sz);
    const bool crowded = std::hypot(sx, sz) > 0.05;
    double outX = 0.0;
    double outZ = 0.0;
    double outY = 0.0;
    steer_and_collide(
        bot, replay, g, s, gx, gz, v, speed, A, !run, run && crowded, sx, sz, dt,
        outX, outZ, outY);
    p = {outX, outY, outZ};
    s.air = false;
    s.vy = 0.0;
    bot.replayFire = fire == 1;

    const double G = frame.settings.gravity;
    const double jv = std::sqrt(2.0 * G * replay.jumpHeight.value_or(1.15));
    const double jt = 2.0 * jv / G;
    const double jumpEl = h.hasJt ? static_cast<double>(tick - h.jt) * dt : 1e9;
    if (fight && h.fs == "jump" && (!h.hasJt || jumpEl >= jt) && tick >= h.jn) {
        h.jt = tick;
        h.hasJt = true;
        h.jn = tick + T(jt + R(0.6, 1.6));
    }
    const double E = h.hasJt ? static_cast<double>(tick - h.jt) * dt : 1e9;
    if (E < jt) {
        p.y += std::max(0.0, jv * E - 0.5 * G * E * E);
        s.vy = jv - G * E;
        s.air = true;
    }
    const bool still = std::hypot(s.vx, s.vz) < 0.8;
    const double cw = (fight && h.fs == "crouch" && still) ? 1.0 : 0.0;
    h.cr += std::max(-dt / 0.15, std::min(dt / 0.15, cw - h.cr));
    if (bot.personality.active) {
        style_crouch(bot, fight && h.fs != "jump", std::hypot(s.vx, s.vz));
        h.cr = bot.style.crouchAmount;
    }
    bot.view.crouch = h.cr;
    bot.crouchLow = h.cr > 0.5;
    bot.view.position = p;
    bot.replayAir = s.air;
    bot.mirrorVy = s.vy;
    (*frame.hunter).positions[bot.view.id] = {p.x, p.z, tick, gridKey};
}

} // namespace

void update_hunter(Bot& bot, const ReplayBehavior& replay, const Frame& frame)
{
    // Fast Reflex Rush (fight 3) bots only run at you and never fight.
    sync_personality(bot, frame.variedBots && replay.fight.value_or(0) != 3, frame);
    if (replay.hv == 2) {
        aim_hunter2_update(bot, replay, frame, tick_seconds);
    } else {
        aim_rush_update(bot, replay, frame, tick_seconds);
    }
}


// ---- iso-duel-bot-native-v1 ------------------------------------------------------------------------------------
// port: app/site/local/iso-duel-bot.mjs (iso-duel-v1, iso-duel-bot-v2, iso-record-v1, iso-duel-move-v1), called
// for replay live 3 like BiMsX6Xn.js aimReplayUpdate. Your recorded runs (duel.runs) play first; the duel brain
// takes over at the bot's first hit or when the run ends. Collision only when the replay has solids (as the web).

namespace {

constexpr std::array<const char*, 9> iso_plans{"hold", "swing", "jiggle", "crouch", "delay", "swap",
                                               "center", "early", "push"};
constexpr double iso_hold_react = .55;

double iso_base(std::string_view p)
{
    if (p == "hold") return 1;
    if (p == "swing") return 1.1;
    if (p == "jiggle") return .9;
    if (p == "crouch") return .8;
    if (p == "delay") return .8;
    if (p == "swap") return .8;
    if (p == "center") return .6;
    if (p == "early") return .9;
    return .8; // push
}

bool iso_smart(std::string_view p)
{
    return p == "swing" || p == "delay" || p == "swap" || p == "early" || p == "push";
}

// 0 (Iron) .. 1 (Radiant) from the rank's shooter reaction.
double iso_skill(const Bot& bot)
{
    for (const auto& b : bot.actor->behaviors) {
        if (const auto* sh = b.as<ShooterBehavior>()) {
            return std::clamp((1 - (sh->reaction.min + sh->reaction.max) / 2) / .8, 0.0, 1.0);
        }
    }
    return .5;
}

// The recorded run (6 numbers a frame, the last one = in the air) has the bot off the ground at frame k.
bool iso_run_air(const nlohmann::json& f, int frames, double k)
{
    const int a = std::clamp(static_cast<int>(std::floor(k)), 0, std::max(0, frames - 2));
    const auto air = [&](int j) { return f[static_cast<std::size_t>(j * 6 + 5)].get<double>() != 0; };
    return frames >= 2 && (air(a) || air(a + 1));
}

struct IsoPoint {
    double x = 0;
    double z = 0;
};

} // namespace

void restart_iso_duel(Bot& bot)
{
    bot.isoDuel = {};
    bot.isoDuel.hp = bot.view.health;
    bot.isoDuel.sh = bot.view.isoShield ? 1 : 0;
    bot.hunt = true;
    bot.reactScale = 1;
}

void update_iso_duel(Bot& bot, const ReplayBehavior& replay, const Frame& frame)
{
    const double i = tick_seconds;
    const auto it = replay.extras.find("duel");
    if (it == replay.extras.end() || !it->is_object()) return;
    const auto& d = *it;
    auto& s = bot.isoDuel;
    auto& rng = bot.rng;
    const std::int64_t tick = frame.tick;
    const auto born = static_cast<std::int64_t>(bot.view.bornTick);
    auto p = bot.view.position;
    const auto P = frame.eye;
    const double el = static_cast<double>(tick - born) * i;
    const auto R = [&](double a, double b) { return a + rng.next() * (b - a); };
    const auto T = [&](double sec) { return tick + static_cast<std::int64_t>(std::llround(sec / i)); };
    const double dropAt = d.value("dropAt", 4.3);
    std::vector<IsoPoint> covers;
    if (const auto c = d.find("covers"); c != d.end() && c->is_array()) {
        for (const auto& q : *c) covers.push_back({q.value("x", 0.0), q.value("z", 0.0)});
    }
    IsoPoint center{};
    if (const auto c = d.find("center"); c != d.end() && c->is_object()) {
        center = {c->value("x", 0.0), c->value("z", 0.0)};
    }
    const double radius = d.value("radius", 14.2);
    const nlohmann::json* runs = nullptr;
    if (const auto r = d.find("runs"); r != d.end() && r->is_array() && !r->empty()) runs = &*r;
    const std::string forcePlan = d.value("forcePlan", std::string{});
    const bool forced = std::ranges::find(iso_plans, forcePlan) != iso_plans.end();
    auto* shared = frame.hunter;
    sync_personality(bot, frame.variedBots, frame);
    const bool styled = bot.personality.active; // varied-bots-v1

    if (s.ph == "init") {
        // pick this duel's play (rank-weighted, not the last one) and its cover
        const double skill = iso_skill(bot);
        std::array<double, iso_plans.size()> w{};
        for (std::size_t k = 0; k < iso_plans.size(); ++k) {
            w[k] = iso_base(iso_plans[k]) * (iso_smart(iso_plans[k]) ? .6 + .8 * skill : 1.4 - .8 * skill);
        }
        if (covers.size() < 2) { w[5] = 0; w[6] = 0; } // the pulled player's side has one cover
        const std::string last = shared ? shared->isoDuelLast : std::string{};
        double sum = 0;
        for (std::size_t k = 0; k < iso_plans.size(); ++k) if (iso_plans[k] != last) sum += w[k];
        double r = rng.next() * sum;
        s.plan = "hold";
        for (std::size_t k = 0; k < iso_plans.size(); ++k) {
            if (iso_plans[k] == last) continue;
            if ((r -= w[k]) < 0) { s.plan = iso_plans[k]; break; }
        }
        if (forced) s.plan = forcePlan;
        if (runs && !forced) {
            // one of your recorded runs, not one of the last few
            const int count = static_cast<int>(runs->size());
            std::vector<int> recent = shared ? shared->isoRunRecent : std::vector<int>{};
            const std::size_t keep = static_cast<std::size_t>(std::min(8, count / 2));
            std::vector<int> free;
            for (int k = 0; k < count; ++k) if (std::ranges::find(recent, k) == recent.end()) free.push_back(k);
            const int pick = !free.empty() ? free[static_cast<std::size_t>(std::floor(rng.next() * free.size()))]
                                           : static_cast<int>(std::floor(rng.next() * count));
            recent.insert(recent.begin(), pick);
            if (recent.size() > keep) recent.resize(keep);
            if (shared) shared->isoRunRecent = std::move(recent);
            s.run = pick;
            s.mir = rng.next() < .5 ? -1 : 1;
            s.plan = "run";
            s.ph = "run";
        }
        if (shared) shared->isoDuelLast = s.plan;
        s.dk = !covers.empty() ? static_cast<int>(std::floor(rng.next() * covers.size())) : -1;
        s.dir = rng.next() < .5 ? -1 : 1;
        s.at = s.plan == "early" ? R(1.2, 2.6) : s.plan == "push" ? R(.5, 1.4) : s.plan == "swap" ? dropAt - R(1.5, 1.9)
             : s.plan == "crouch" ? dropAt - R(.2, .6) : s.plan == "swing" ? dropAt - R(.05, .2) : -1;
        s.po = (rng.next() < .5 ? -1 : 1) * R(.5, 1.8);
        if (s.ph != "run") s.ph = "pre";
    }
    if ((tick + born) % 4 == 0) {
        const bool see = sight_clear(frame, {p.x, p.y + 1.5, p.z});
        if (see) { s.see = 1; s.seeAt = tick; }
        else if (tick - s.seeAt > std::llround(.3 / i)) s.see = 0;
    }
    const double runSpeed = replay.runSpeed.value_or(5.4) * bot.speedScale;
    const double A = replay.accel.value_or(70);
    const double crouchRatio = frame.settings.crouchSpeedRatio > 0 ? frame.settings.crouchSpeedRatio : .5;
    const double dx = P.x - p.x, dz = P.z - p.z;
    double far = std::hypot(dx, dz);
    if (far == 0) far = 1;
    const double ux = dx / far, uz = dz / far, px = -uz, pz = ux; // toward you, and across your view
    double gx = p.x, gz = p.z, v = 0;

    // Hit (health went down or the shield broke): move now, the other way from the last move.
    const double hp = bot.view.health;
    const int sh = bot.view.isoShield ? 1 : 0;
    const bool hit = hp < s.hp - .01 || sh < s.sh;
    s.hp = hp;
    s.sh = sh;

    const auto apply_crouch = [&] {
        bot.crouchBorn = bot.view.bornTick;
        bot.view.crouch = s.ca;
        bot.crouchLow = s.ca > .5;
        bot.crouchNext = -1;
        bot.crouchEnd = -1;
    };

    if (s.ph == "run") {
        const nlohmann::json* run = runs && s.run >= 0 && s.run < static_cast<int>(runs->size()) ? &(*runs)[s.run] : nullptr;
        const nlohmann::json* f = run && run->contains("f") && (*run)["f"].is_array() ? &(*run)["f"] : nullptr;
        const double hz = run ? run->value("hz", 30.0) : 30.0;
        const int N = f ? static_cast<int>(f->size() / 6) : 0;
        const double k = el * hz;
        // varied-bots-v1: the recorded run is the opening; the bot then leaves it to fight its own way.
        const bool leave = styled && s.see == 1 && el >= dropAt + bot.style.leaveRun
            && !(f && iso_run_air(*f, N, k));
        if (!f || N < 2 || k >= N - 1 || hit || leave) {
            // hand over to the duel brain: carry on from where the run left the bot
            s.ph = "stop"; s.plan = "hold"; s.open = 1; s.phEnd = tick; s.cr = s.ca > .5 ? 1 : 0; s.upAt = -1;
            s.dir = rng.next() < .5 ? -1 : 1;
            if (hit) { s.dir = -s.dir; s.next.clear(); }
            if (hit && styled) bot.style.reactAt = T(.08 + bot.style.rng.next() * .14);
        } else {
            const int a = static_cast<int>(std::floor(k));
            const double w = k - a;
            const auto F = [&](int j, int c) { return (*f)[static_cast<std::size_t>(j * 6 + c)].get<double>(); };
            const auto at = [&](int c) { // monotone cubic (Fritsch-Carlson) through the samples of column c
                const auto y = [&](int j) { return F(std::clamp(j, 0, N - 1), c); };
                const double y0 = y(a - 1), y1 = y(a), y2 = y(a + 1), y3 = y(a + 2);
                const double d0 = y1 - y0, d1 = y2 - y1, d2 = y3 - y2;
                const double m1 = d0 * d1 <= 0 ? 0 : (d0 + d1) / 2, m2 = d1 * d2 <= 0 ? 0 : (d1 + d2) / 2;
                const double t2 = w * w, t3 = t2 * w;
                return (2 * t3 - 3 * t2 + 1) * y1 + (t3 - 2 * t2 + w) * m1 + (-2 * t3 + 3 * t2) * y2 + (t3 - t2) * m2;
            };
            double nx = at(0) * s.mir, nz = at(2);
            if (styled) { // varied-bots-v1: jitter in a recording never takes it past the top speed
                const double top = runSpeed * (s.air ? 1.1 : 1) * i, step = std::hypot(nx - p.x, nz - p.z);
                if (step > top && step < 3) { // it catches up again on the slower parts
                    nx = p.x + (nx - p.x) * top / step;
                    nz = p.z + (nz - p.z) * top / step;
                }
            }
            const double ny = F(a, 1) + (F(a + 1, 1) - F(a, 1)) * w;
            s.vx = (nx - p.x) / i; s.vz = (nz - p.z) / i; s.vy = (ny - p.y) / i;
            bot.view.position = {nx, ny, nz};
            const double low = std::clamp(F(a, 3) + (F(a + 1, 3) - F(a, 3)) * w, 0.0, 1.0);
            if (styled) { // never low on the move
                const double to = std::hypot(s.vx, s.vz) < .6 ? low : 0;
                s.ca += std::clamp(to - s.ca, -i / .12, i / .12);
            } else {
                s.ca = low;
            }
            s.cr = s.ca > .5 ? 1 : 0;
            s.air = F(a, 5) != 0 || F(a + 1, 5) != 0;
            apply_crouch();
            bot.replayAir = s.air;
            bot.mirrorVy = s.vy;
            bot.reactScale = std::hypot(s.vx, s.vz) < .3 ? iso_hold_react : 1;
            return;
        }
    }

    const auto inArena = [&](double x, double z, double m) {
        const double cx = x - center.x, cz = z - center.z, cr = std::hypot(cx, cz), lim = radius - m;
        return cr > lim ? IsoPoint{center.x + cx / cr * lim, center.z + cz / cr * lim} : IsoPoint{x, z};
    };
    const auto goTo = [&](double x, double z) { const auto q = inArena(x, z, 1); s.fx = q.x; s.fz = q.z; };
    const auto toSide = [&](double len) {
        // a point len m across your view on side s.dir, kept inside the arena
        double tx = p.x + px * s.dir * len, tz = p.z + pz * s.dir * len;
        const double cx = tx - center.x, cz = tz - center.z, cr = std::hypot(cx, cz), lim = radius - .6;
        if (cr > lim) { s.dir = -s.dir; tx = p.x + px * s.dir * len; tz = p.z + pz * s.dir * len; }
        s.fx = tx; s.fz = tz;
    };
    // Which side of the bot your crosshair is on. Facing 0 looks along -z; yaw turns toward -x.
    const auto aimSide = [&]() -> int {
        const double yaw = frame.playerYaw, lx = -std::sin(yaw), lz = -std::cos(yaw);
        if (lx * -ux + lz * -uz < .7) return 0; // not looking toward the bot at all
        const double across = lx * px + lz * pz;
        return std::abs(across) < .01 ? 0 : (across > 0 ? 1 : -1);
    };
    const auto awayFromAim = [&] { const int a = aimSide(); if (a != 0) s.dir = -a; };
    const auto stop = [&](double a, double b, double crouchChance) {
        s.ph = "stop"; s.phEnd = T(R(a, b)); s.upAt = -1;
        if (rng.next() < crouchChance) { s.cr = 1; if (rng.next() < .3) s.upAt = T(R(.15, .35)); } else s.cr = 0;
    };
    const auto move = [&](double lenA, double lenB) {
        const bool crouchWalk = rng.next() < .18 + .12 * (s.plan == "crouch" ? 1 : 0) && !styled;
        s.cr = crouchWalk ? 1 : 0; s.upAt = -1;
        toSide(crouchWalk ? R(.5, 1.1) : R(lenA, lenB)); s.ph = "move"; s.phEnd = T(crouchWalk ? 1 : .7);
    };
    const double crouchStop = s.plan == "crouch" ? .55 : .3;
    const bool atDrop = el >= dropAt;
    const IsoPoint pocket = s.dk >= 0 && s.dk < static_cast<int>(covers.size()) ? covers[s.dk] : IsoPoint{p.x, p.z};
    const auto atDropOpen = [&] {
        if (s.open) return;
        s.open = 1;
        const auto plan = s.plan;
        if (styled && (plan == "swing" || plan == "delay")) { s.cr = 0; s.ph = "stop"; s.phEnd = tick; s.upAt = -1; } // no wide swing
        else if (plan == "swing") { awayFromAim(); s.cr = 0; toSide(R(2.2, 3.2)); s.ph = "move"; s.phEnd = T(1); }
        else if (plan == "jiggle") { s.cr = 0; s.jig = 2 + static_cast<int>(std::floor(rng.next() * 3)); toSide(R(.5, .9)); s.ph = "jig"; s.phEnd = T(.35); }
        else if (plan == "delay") { s.cr = 0; s.ph = "stop"; s.phEnd = T(R(.4, .9)); s.upAt = -1; s.next = "swing"; }
        else if (plan == "crouch") { s.cr = 1; s.ph = "stop"; s.phEnd = T(R(.7, 1.5)); s.upAt = -1; }
        else if (plan == "swap" && s.ph == "go") { s.ph = "move"; s.phEnd = T(1.2); }
        else if (plan == "push" && s.ph == "go") { s.ph = "stop"; s.phEnd = T(R(.35, .7)); s.cr = rng.next() < .4 ? 1 : 0; s.upAt = -1; }
        else { const int keep = s.cr; s.ph = "stop"; s.phEnd = T(R(.6, 1.4)); s.upAt = -1; s.cr = keep || (rng.next() < .2) ? 1 : 0; }
        if (s.ph == "move" || s.ph == "jig") { gx = s.fx; gz = s.fz; v = runSpeed; } else v = 0;
    };

    // ---- before the drop ----
    if (s.ph == "pre" || s.ph == "go" || s.ph == "wait") {
        if (s.ph == "pre") {
            gx = pocket.x; gz = pocket.z; v = runSpeed;
            if (s.plan == "crouch" && el >= s.at) s.cr = 1;
            if (s.plan == "center" && covers.size() > 1) { s.ph = "go"; goTo((covers[0].x + covers[1].x) / 2, (covers[0].z + covers[1].z) / 2); }
            else if (s.plan == "early" && el >= s.at) {
                // somewhere open in its half: off to a side and a bit toward you
                const IsoPoint c = covers.size() > 1 ? IsoPoint{(covers[0].x + covers[1].x) / 2, (covers[0].z + covers[1].z) / 2} : pocket;
                double gx0 = c.x, gz0 = c.z;
                for (int k = 0; k < 12; ++k) {
                    const double fwd = R(0, 2.5), side = (rng.next() < .5 ? -1 : 1) * R(1, 5.5);
                    gx0 = c.x + ux * fwd + px * side; gz0 = c.z + uz * fwd + pz * side;
                    if (std::ranges::all_of(covers, [&](const IsoPoint& q) { return std::hypot(q.x - gx0, q.z - gz0) >= 1.5; })) break;
                }
                s.ph = "go"; goTo(gx0, gz0);
            } else if (s.plan == "swap" && el >= s.at && covers.size() > 1) { s.dk = 1 - s.dk; s.ph = "go"; goTo(covers[s.dk].x, covers[s.dk].z); }
            else if (s.plan == "push" && el >= s.at) s.ph = "go";
        }
        if (s.ph == "go" || s.ph == "wait") {
            if (s.plan == "push") {
                // through the walls toward you, stopping ~3 m short, a little off your line
                goTo(P.x - ux * 3 + px * s.po, P.z - uz * 3 + pz * s.po);
                if (far <= 3.4 || (s.see && far <= 6)) { s.ph = "wait"; s.fx = p.x; s.fz = p.z; }
                else s.ph = "go";
            }
            gx = s.fx; gz = s.fz; v = s.ph == "wait" ? 0 : runSpeed;
            if (s.ph == "go" && std::hypot(gx - p.x, gz - p.z) < .12) {
                s.ph = "wait";
                if (s.plan == "early" || s.plan == "center") s.cr = rng.next() < .4 ? 1 : 0;
            }
        }
        if (s.plan == "swing" && el >= s.at) atDropOpen(); // the swing starts a little before the drop
        else if (atDrop) atDropOpen();
        // pushed through to your side: it can see you before the drop, so it fights right away
        else if (s.plan == "push" && s.ph == "wait" && s.see) { s.open = 1; stop(.35, .7, .4); }
    } else if (styled && s.next.empty() && (s.ph == "stop" || s.ph == "style")) {
        // varied-bots-v1: once the opening move is over, the fight follows this bot's own habits.
        s.ph = "style";
        const StyleFight in{.vx = s.vx, .vz = s.vz, .speed = runSpeed, .keep = 5.0,
                            .clear = [&](double x, double z) {
                                if (std::hypot(x - center.x, z - center.z) > radius - .6) return false;
                                if (replay.solids.empty()) return true;
                                double ox = x, oz = z;
                                mirror_collide(replay, x, z, ox, oz);
                                return std::hypot(ox - x, oz - z) < .05;
                            }};
        const auto act = style_fight(bot, in, frame);
        gx = act.x; gz = act.z; v = act.v;
        s.cr = bot.style.crouch ? 1 : 0;
        bot.style.crouchAmount = 0; // the crouch ramp and speed are this duel's own, below
    } else if (s.ph == "jig" || s.ph == "move") {
        gx = std::isnan(s.fx) ? p.x : s.fx; gz = std::isnan(s.fz) ? p.z : s.fz; v = runSpeed;
        const bool arrived = std::hypot(gx - p.x, gz - p.z) < .12 && std::hypot(s.vx, s.vz) < .8;
        if (arrived || tick >= s.phEnd) {
            if (s.ph == "jig" && s.jig > 0) { s.jig--; s.dir = -s.dir; toSide(R(.6, 1.1)); s.phEnd = T(R(.18, .32)); }
            else stop(.35, .7, s.cr ? .6 : crouchStop);
        }
    } else if (s.ph == "stop") {
        v = 0;
        if (s.upAt >= 0 && tick >= s.upAt) { s.cr = 0; s.upAt = -1; } // stands back up mid-fight
        if (tick >= s.phEnd || hit) {
            if (s.next == "swing") { s.next.clear(); awayFromAim(); toSide(R(2, 3)); s.cr = 0; s.ph = "move"; s.phEnd = T(1); }
            else { s.dir = hit || rng.next() < .7 ? -s.dir : s.dir; move(.8, 1.8); }
            gx = s.fx; gz = s.fz; v = runSpeed;
        }
    }
    if (s.ph == "style") {
        // style_fight has seen the hit already
    } else if (hit && (s.ph == "stop" || s.ph == "wait" || s.ph == "pre") && s.next != "swing") {
        s.open = 1; s.dir = -s.dir; move(1, 1.8); gx = s.fx; gz = s.fz; v = runSpeed;
    } else if (hit && s.next == "swing") {
        s.next.clear(); s.open = 1; awayFromAim(); toSide(R(1.5, 2.5)); s.cr = 0; s.ph = "move"; s.phEnd = T(.8);
        gx = s.fx; gz = s.fz; v = runSpeed;
    }

    // crouch: ramp the pose (~0.12 s), crouch-walk speed
    const bool low = s.cr && !(styled && s.ca < .3 && std::hypot(s.vx, s.vz) > .6); // varied: stops first
    s.ca = s.ca + std::clamp((low ? 1.0 : 0.0) - s.ca, -i / .12, i / .12);
    apply_crouch();
    if (styled && s.ca > .05) v = 0; // stands up before it moves
    else if (s.ca > 0) v *= 1 - (1 - crouchRatio) * s.ca;

    // Steering (iso-duel-move-v1): the player's own VALORANT acceleration and braking.
    const double wx = gx - p.x, wz = gz - p.z, L = std::hypot(wx, wz), cur = std::hypot(s.vx, s.vz);
    const auto brakeAt = [](double v0) {
        double dist = 0, w = v0;
        while (w > .05) { const double dv = std::min(w, (30 + 3 * w) * .005); dist += (w - dv / 2) * .005; w -= dv; }
        return dist;
    };
    const double want = v <= 0 || L < .03 ? 0 : L <= brakeAt(cur) + .03 ? 0 : v;
    const double tvx = L > 1e-6 ? wx / L * want : 0, tvz = L > 1e-6 ? wz / L * want : 0;
    double vx = s.vx, vz = s.vz;
    {
        const double along = cur > 1e-6 ? (vx * tvx + vz * tvz) / cur : 0;
        const bool speedingUp = want > 0 && along >= cur - 1e-6;
        const double rate = speedingUp ? std::max(4.0, 24 - 3.2 * cur) * (A / 70)
                                       : (30 + 3 * cur) * (want > 0 && along < 0 ? 1.25 : 1) * (A / 70);
        double ddx = tvx - vx, ddz = tvz - vz;
        const double dl = std::hypot(ddx, ddz), acc = rate * i;
        if (dl > acc) { ddx *= acc / dl; ddz *= acc / dl; }
        vx += ddx; vz += ddz;
    }
    if (want == 0 && std::hypot(vx, vz) < .3) { vx = 0; vz = 0; }
    double nx = p.x + vx * i, nz = p.z + vz * i;
    // arena: a circle (Kill Contract floor, radius from the game's invisible wall)
    {
        const double cx = nx - center.x, cz = nz - center.z, cr = std::hypot(cx, cz), lim = radius - .45;
        if (cr > lim) { nx = center.x + cx / cr * lim; nz = center.z + cz / cr * lim; }
    }
    if (!replay.solids.empty()) {
        double ox = nx, oz = nz;
        mirror_collide(replay, nx, nz, ox, oz);
        nx = ox; nz = oz;
    }
    s.vx = (nx - p.x) / i; s.vz = (nz - p.z) / i;
    const double baseY = replay.frames.size() >= 2 ? replay.frames[1] : p.y;
    bot.view.position = {nx, baseY, nz};
    s.air = false; s.vy = 0;
    bot.replayAir = false;
    bot.mirrorVy = 0;
    // holding an angle (standing still, not mid-move): faster reaction when you show up
    bot.reactScale = std::hypot(s.vx, s.vz) < .3 && (s.ph == "stop" || s.ph == "wait" || s.ph == "pre" || s.ph == "style") ? iso_hold_react : 1;
}

} // namespace av::sim::drill_detail
