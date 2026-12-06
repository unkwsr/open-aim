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

bool aim_rush_near(const HunterSharedState& shared, const Bot* self, const std::string& gridKey,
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

void update_hunter(Bot& /*bot*/, const ReplayBehavior& /*replay*/, const Frame& /*frame*/)
{
    // Behavior implemented in Stage 3.
}

} // namespace av::sim::drill_detail
