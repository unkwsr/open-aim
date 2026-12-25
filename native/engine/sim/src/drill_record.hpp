#pragma once
// round-record-v1 (8 Dec 2026): fills DrillRecord once per tick, after DrillRound::State::step.
// Ports (OkAdunfX.js, minified line numbers of original/app/site/next/js):
//   cp()/lp() line 40  per-life records: seen tick, first/second shot hit, moving first shot, flick approach
//   Fv()/Dv() line 842 kill feed, killer, kill positions (layout)
//   av() line 842      path/jerk (smoothness) and tracking frames
//   local/round-timeline.mjs  replay samples every 13 ticks
// Differences from the web, on purpose or not checked yet:
//   - path/jerk use the per-tick view turn in degrees; the web sums raw mouse counts. The ratio
//     path/(path+jerk) is the same while the sensitivity does not change (ADS changes it).
//   - Sight points use the animated hit shapes; the web uses its simpler sight pose.
// aim-telemetry-v1 (21 Dec 2026): native-only per-life fields for external coaches (the bridge sends
// them as the window "aim-telemetry" event): spawnAngleDeg, reactionTick, firstHitTick, shots/hits, missErrDeg, and
// for tracking drills onTargetTicks/aliveTicks. All O(1) per bot per tick; misses allocate per shot only.
// aim-detail-v2 (21 Dec 2026): flick direction/peak speed, distance and movement when seen, time to on
// target and to settled, corrections, signed miss offset, head hits, rushed shots; round level tracking
// lag/reacquire (fixed histograms, no per-tick allocation) and accuracy by round half. Thresholds below.

#include <av/sim/drill_round.hpp>

#include "drill_preaim.hpp"

#include <cmath>
#include <functional>
#include <limits>
#include <unordered_map>

namespace av::sim::record {

constexpr double kRad = 57.29577951308232;
constexpr double kTick = 1.0 / 128.0;
constexpr double kAttributeDeg = 10;   // tp
constexpr double kMinAmplitude = 1.5;  // np
constexpr double kMinPeak = 40;        // sp
constexpr double kStopFraction = 0.2;  // op
constexpr double kMovingSeconds = 0.05; // ap
constexpr std::size_t kTrail = 256;    // Ul
constexpr int kSampleTicks = 13;
// aim-telemetry-v1: reaction = the first of kReactTicks consecutive ticks in which the view turns
// toward the target's head at kReactDegPerSec or more (component of the turn along the error vector),
// while the crosshair is still off the head. 30 deg/s is ~0.23 deg per tick: above hand jitter, far
// below any real flick start.
constexpr double kReactDegPerSec = 30;
constexpr int kReactTicks = 2;
// aim-detail-v2 thresholds. View speeds are averaged over the last 3 ticks (input lands on frame ticks).
// On target: crosshair inside the head sphere, or for humanoids inside the body box from the feet to
// the head center, kBodyHalfWidth * scale wide (angular test, same head the hits use).
constexpr double kBodyHalfWidth = 0.22;
constexpr double kSettleDps = 20;      // steady: crosshair speed relative to the target below this...
constexpr int kSettleTicks = 4;        // ...for this many ticks in a row while on target
constexpr double kJitterDps = 15;      // corrections: reversals only count above this speed per axis
constexpr double kRushedDps = 60;      // rushed shot: view speed above this when it fired
constexpr double kMovingMps = 0.5;     // moving when seen: head speed above this
constexpr double kTrackMinDps = 5;     // tracking: target angular speed below this counts as still
constexpr int kReacqHoldTicks = 16;    // reacquire: on the target within this many ticks before the turn
constexpr int kReacqWindow = 32;       // never lost within this many ticks after the turn = 0 ms
constexpr int kReacqMax = 256;         // not back within 2 s: dropped
constexpr double kLagMaxMs = 1000;     // lag samples clamp to +-1 s, 4 ms bins
constexpr double kLagBinMs = 4;
// 103 degree horizontal view, 16:9 (OkAdunfX.js Nc / Pf).
inline const double kTanH = std::tan(103.0 / 2.0 / kRad);
inline const double kTanV = kTanH * (9.0 / 16.0);

inline double wrap(double a) { return std::atan2(std::sin(a), std::cos(a)); }

struct Head {
    Vec3 center{};
    double radius = 0;
};

struct TrailPoint {
    std::int64_t tick;
    double yaw, pitch, ex, ey, radiusDeg;
};

struct Aim {
    double yaw, pitch, radius; // radians
};

inline Aim aim_at(Vec3 eye, const Head& head)
{
    const Vec3 d = head.center - eye;
    const double len = std::max(1e-6, std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z));
    return {std::atan2(-d.x / len, -d.z / len), std::asin(std::clamp(d.y / len, -1.0, 1.0)),
            std::atan2(head.radius, len)};
}

// port: OkAdunfX.js:40 lp()
inline std::optional<DrillLife::Approach> approach_of(const std::vector<TrailPoint>& e)
{
    const auto t = e.size();
    if (t < 4) return std::nullopt;
    const auto& n = e[0];
    const double s = std::hypot(n.ex, n.ey);
    if (s < std::max(kMinAmplitude, 2 * n.radiusDeg)) return std::nullopt;
    const double a = -n.ex / s, o = -n.ey / s;
    std::vector<double> r{0};
    double u = 0;
    for (std::size_t i = 1; i < t; ++i) {
        const auto& prev = e[i - 1];
        const auto& cur = e[i];
        const double step = std::hypot(wrap(cur.yaw - prev.yaw) * std::cos(cur.pitch) * kRad,
                                       (cur.pitch - prev.pitch) * kRad);
        u += step;
        r.push_back(step / (static_cast<double>(std::max<std::int64_t>(1, cur.tick - prev.tick)) * kTick));
    }
    std::vector<double> c(t);
    for (std::size_t i = 0; i < t; ++i) {
        const double before = i > 0 ? r[i - 1] : r[i];
        const double after = i + 1 < t ? r[i + 1] : r[i];
        c[i] = (before + r[i] + after) / 3;
    }
    double peak = 0;
    std::size_t at = 0;
    for (std::size_t i = 1; i < t; ++i) {
        if (c[i] > peak) { peak = c[i]; at = i; }
    }
    if (peak < kMinPeak) return std::nullopt;
    std::size_t h = t - 1;
    for (std::size_t i = at + 1; i < t; ++i) {
        if (c[i] <= kStopFraction * peak) { h = i; break; }
    }
    const auto& d = e[h];
    const double along = d.ex * a + d.ey * o;
    const double v = d.radiusDeg;
    const auto& m = e[t - 1];
    const double straight = std::hypot(wrap(m.yaw - n.yaw) * std::cos((m.pitch + n.pitch) / 2) * kRad,
                                       (m.pitch - n.pitch) * kRad);
    return DrillLife::Approach{s, v, along, along > v ? "over" : along < -v ? "under" : "on",
                               u > 1e-9 ? std::min(1.0, straight / u) : 1.0};
}

// aim-detail-v2: crosshair minus head center on screen (deg), x right, y up.
inline void screen_offset(const ViewAngles& view, const Aim& aim, double& sx, double& sy)
{
    sx = wrap(aim.yaw - view.yaw) * std::cos(aim.pitch) * kRad;
    sy = (view.pitch - aim.pitch) * kRad;
}

// aim-detail-v2: median of a histogram, nullopt when empty.
template <std::size_t N>
std::optional<std::size_t> hist_median(const std::array<std::uint32_t, N>& h)
{
    std::uint64_t n = 0;
    for (const auto c : h) n += c;
    if (n == 0) return std::nullopt;
    const std::uint64_t want = (n + 1) / 2;
    std::uint64_t seen = 0;
    for (std::size_t i = 0; i < N; ++i) {
        seen += h[i];
        if (seen >= want) return i;
    }
    return N - 1;
}

struct Tick {
    std::int64_t tick = 0;
    ViewAngles view{};
    Vec3 eye{}, feet{};
    bool blind = false, dead = false;
    std::span<const DrillBot> bots;
    bool shot = false;
    std::optional<std::uint32_t> hitActor;
    std::span<const std::uint32_t> kills;
    std::optional<std::uint32_t> onActor; // aim-telemetry-v1: tracking drills, bot under the crosshair with fire held
    bool hitHead = false; // aim-detail-v2: the shot's first actor impact was a head zone
    bool fire = false;    // aim-detail-v2: fire held this tick
};

class Recorder {
public:
    std::function<Head(const DrillBot&)> head;
    std::function<bool(Vec3, Vec3)> sightClear;
    bool trackingDrill = false;
    // preaim-native-v1: set once by DrillRound (record_tick); the pre-aim tracker runs when all are set.
    const CollisionWorld* pawn = nullptr;
    const ProjectileWorld* sight = nullptr;
    const PlayerState* player = nullptr;
    const WeaponState* gun = nullptr;
    const std::vector<DrillEnemyShot>* enemyShots = nullptr;

    DrillRecord out;

    void observe(const Tick& t)
    {
        sample_replay(t);
        smoothness(t);
        heads_.clear();
        kinematics(t);
        if (trackingDrill) { // cp() skips tracking drills; aim-telemetry-v1 keeps only time on target.
            track(t);
            return;
        }
        observe_preaim(t);
        mouse_speed(t);
        if (t.shot) on_shot(t);
        for (const auto id : t.kills) on_kill(id, t.tick);
        for (const auto& bot : t.bots) {
            if (bot.alive) life_of(bot);
        }
        if (!t.blind && !t.dead && t.tick % 2 == 0) see(t);
        for (const auto& bot : t.bots) {
            if (!bot.alive) continue;
            const auto it = lives_.find(bot.id);
            if (it == lives_.end() || !it->second.trailing) continue;
            const auto aim = aim_at(t.eye, head_of(bot));
            auto& trail = it->second.trail;
            trail.push_back({t.tick, t.view.yaw, t.view.pitch,
                             wrap(t.view.yaw - aim.yaw) * std::cos(aim.pitch) * kRad,
                             (t.view.pitch - aim.pitch) * kRad, aim.radius * kRad});
            if (trail.size() > kTrail * 2) trail.erase(trail.begin(), trail.end() - kTrail);
            auto& live = it->second;
            if (!live.record.spawnAngleDeg) {
                live.record.spawnAngleDeg = std::hypot(trail.back().ex, trail.back().ey);
            } else if (!live.record.reactionTick && trail.size() >= 2) {
                react(live, trail[trail.size() - 2], trail.back());
            }
        }
        for (const auto& bot : t.bots) {
            if (bot.alive) detail(t, bot);
        }
    }

    // Call once when the round ends: closes open lives and the replay.
    void finish(const Tick& t)
    {
        if (!out.sampleTick.empty() && out.sampleTick.back() != static_cast<std::uint32_t>(t.tick)) {
            sample(t);
        }
        out.lastTick = t.tick;
        halves();
        if (trackingDrill) {
            if (lagTicks_ > 0 && lagSamples_ * 2 >= lagTicks_) {
                if (const auto i = hist_median(lagHist_)) out.trackingLagMs = static_cast<double>(*i) * kLagBinMs - kLagMaxMs;
            }
            if (const auto i = hist_median(reacqHist_)) out.trackingReacquireMs = static_cast<double>(*i) * kTick * 1000;
        }
        if (preaimOn_) out.preaim = preaim_.result();
        for (auto& [id, live] : lives_) done_.push_back(closed(live));
        lives_.clear();
        out.lives.clear();
        for (const auto& life : done_) {
            if (life.seenTick || life.firstHit || life.killTick || life.aliveTicks) out.lives.push_back(life);
        }
    }

private:
    struct Live {
        DrillLife record;
        int shots = 0;
        bool trailing = false;
        std::vector<TrailPoint> trail;
        int reactRun = 0;              // aim-telemetry-v1: consecutive ticks turning toward the target
        std::int64_t reactFrom = 0;    // first tick of that run
        std::vector<float> misses;     // crosshair to head angle (deg) of each attributed miss
        // aim-detail-v2 per-life state (see detail() and track()).
        bool have = false, seenDone = false;
        std::int64_t lastTick = 0;
        double aimYaw = 0, aimPitch = 0; // last head aim (rad)
        Vec3 headAt{};
        double wx = 0, wy = 0;           // head screen velocity (deg/s), last tick
        int flick = 0;                   // 0 not started, 1 flicking, 2 stopped
        int flickTicks = 0;
        double flickX = 0, flickY = 0, peak = 0, ux = 1, uy = 0;
        int signAlong = 0, signPerp = 0;
        int steadyRun = 0;
        std::int64_t steadyFrom = 0;
        double missX = 0, missY = 0;
        std::uint32_t missN = 0;
        double refX = 0, refY = 0;       // tracking: last moving head velocity
        std::int64_t lastOn = std::numeric_limits<std::int64_t>::min() / 2, changeTick = -1;
        bool lost = false;
    };

    // aim-detail-v2: close the first flick (stop, kill or round end).
    static void end_flick(Live& live)
    {
        if (live.flick != 1) return;
        live.flick = 2;
        auto& r = live.record;
        double dir = std::atan2(live.flickY, live.flickX) * kRad;
        if (dir < 0) dir += 360;
        const double len = std::hypot(live.flickX, live.flickY);
        if (len > 1e-6) {
            r.flickDirDeg = dir;
            live.ux = live.flickX / len;
            live.uy = live.flickY / len;
        }
        r.peakSpeedDps = live.peak;
        r.corrections = 0;
        live.signAlong = 1;
        live.signPerp = 0;
    }

    // aim-telemetry-v1: the record with missErrDeg (median of the attributed misses) filled in.
    static DrillLife closed(Live& live)
    {
        end_flick(live);
        DrillLife r = live.record;
        if (live.missN > 0) {
            r.missYawDeg = live.missX / live.missN;
            r.missPitchDeg = live.missY / live.missN;
        }
        auto& m = live.misses;
        if (!m.empty()) {
            const auto mid = m.begin() + static_cast<std::ptrdiff_t>(m.size() / 2);
            std::nth_element(m.begin(), mid, m.end());
            double v = *mid;
            if (m.size() % 2 == 0) v = (v + *std::max_element(m.begin(), mid)) / 2;
            r.missErrDeg = v;
        }
        return r;
    }

    // aim-telemetry-v1: q, p are consecutive trail points (error = view minus target, deg).
    static void react(Live& live, const TrailPoint& q, const TrailPoint& p)
    {
        const double err = std::hypot(q.ex, q.ey);
        if (err <= q.radiusDeg) { live.reactRun = 0; return; } // already on the head: nothing to react to
        const double dyaw = wrap(p.yaw - q.yaw) * std::cos(p.pitch) * kRad;
        const double dpitch = (p.pitch - q.pitch) * kRad;
        const double toward = -(dyaw * q.ex + dpitch * q.ey) / err;
        const double dt = static_cast<double>(std::max<std::int64_t>(1, p.tick - q.tick)) * kTick;
        if (toward / dt < kReactDegPerSec) { live.reactRun = 0; return; }
        if (live.reactRun++ == 0) live.reactFrom = p.tick;
        if (live.reactRun >= kReactTicks) live.record.reactionTick = live.reactFrom;
    }

    // aim-telemetry-v1: tracking drills, per life: ticks alive and visible while the player is alive,
    // and of those the ticks the crosshair held it with fire down (DrillRound trackOn).
    // aim-detail-v2: also the lag sample (fire held, bot nearest the crosshair within 10 deg) and the
    // reacquire time after each head direction change (velocity turns > 90 deg, both above kTrackMinDps).
    void track(const Tick& t)
    {
        const DrillBot* nearBot = nullptr;
        Live* nearLive = nullptr;
        double nearDeg = kAttributeDeg, nearX = 0, nearY = 0;
        for (const auto& bot : t.bots) {
            if (!bot.alive) continue;
            auto& live = life_of(bot);
            auto& r = live.record;
            if (t.dead || !bot.visible) { live.have = false; continue; }
            ++r.aliveTicks;
            const bool held = t.onActor && *t.onActor == bot.id;
            if (held) ++r.onTargetTicks;
            double sx = 0, sy = 0;
            const bool on = held || follow(t, bot, live, sx, sy);
            if (!live.have) { live.have = true; continue; }
            const double w = std::hypot(live.wx, live.wy);
            if (w >= kTrackMinDps) {
                const double ref = std::hypot(live.refX, live.refY);
                if (ref >= kTrackMinDps && live.refX * live.wx + live.refY * live.wy < 0
                    && t.tick - live.lastOn <= kReacqHoldTicks && live.changeTick < 0) {
                    live.changeTick = t.tick;
                    live.lost = false;
                }
                live.refX = live.wx;
                live.refY = live.wy;
            }
            if (live.changeTick >= 0) {
                const auto since = t.tick - live.changeTick;
                if (!on) live.lost = true;
                if (on && live.lost) {
                    ++reacqHist_[static_cast<std::size_t>(std::min<std::int64_t>(since, kReacqMax))];
                    live.changeTick = -1;
                } else if (!live.lost && since >= kReacqWindow) {
                    ++reacqHist_[0];
                    live.changeTick = -1;
                } else if (since > kReacqMax) {
                    live.changeTick = -1;
                }
            }
            if (on) live.lastOn = t.tick;
            const double deg = std::hypot(sx, sy);
            if (t.fire && deg <= nearDeg) { nearDeg = deg; nearBot = &bot; nearLive = &live; nearX = sx; nearY = sy; }
        }
        if (!t.fire || t.dead) return;
        ++lagTicks_;
        if (!nearBot) return;
        const double w = std::hypot(nearLive->wx, nearLive->wy);
        if (w < kTrackMinDps) return;
        ++lagSamples_;
        const double along = (nearX * nearLive->wx + nearY * nearLive->wy) / w;
        const double lag = std::clamp(-along / w * 1000, -kLagMaxMs, kLagMaxMs);
        ++lagHist_[static_cast<std::size_t>(std::lround((lag + kLagMaxMs) / kLagBinMs))];
    }

    // aim-detail-v2: one tick of head kinematics for a live: screen offset (sx, sy), head screen
    // velocity (wx, wy) and whether the crosshair is on the target. Updates the live's last values.
    bool follow(const Tick& t, const DrillBot& bot, Live& live, double& sx, double& sy)
    {
        const auto& h = head_of(bot);
        const auto aim = aim_at(t.eye, h);
        screen_offset(t.view, aim, sx, sy);
        if (live.have && t.tick > live.lastTick) {
            const double dt = static_cast<double>(t.tick - live.lastTick) * kTick;
            live.wx = -wrap(aim.yaw - live.aimYaw) * std::cos(aim.pitch) * kRad / dt;
            live.wy = (aim.pitch - live.aimPitch) * kRad / dt;
        }
        live.aimYaw = aim.yaw;
        live.aimPitch = aim.pitch;
        live.lastTick = t.tick;
        bool on = std::hypot(sx, sy) <= aim.radius * kRad;
        if (!on && bot.body && bot.body->shape == BodyShape::humanoid) {
            const Vec3 feet = bot.position + bot.offset;
            const Vec3 d = h.center - t.eye;
            const double flat = std::hypot(d.x, d.z);
            if (flat > 1e-6) {
                const double feetPitch = std::atan2(feet.y - t.eye.y, flat);
                const double halfDeg = std::atan2(kBodyHalfWidth * bot.scale, flat) * kRad;
                on = std::abs(sx) <= halfDeg && sy <= 0 && sy >= (feetPitch - aim.pitch) * kRad;
            }
        }
        return on;
    }

    // aim-detail-v2: non-tracking drills, every alive bot every tick after the sight pass.
    void detail(const Tick& t, const DrillBot& bot)
    {
        const auto it = lives_.find(bot.id);
        if (it == lives_.end() || it->second.record.bornTick != bot.bornTick) return;
        auto& live = it->second;
        auto& r = live.record;
        const Vec3 lastHead = live.headAt;
        const auto lastTick = live.lastTick;
        const bool had = live.have;
        double sx = 0, sy = 0;
        const bool on = follow(t, bot, live, sx, sy);
        const auto& h = head_of(bot);
        live.headAt = h.center;
        live.have = true;
        if (!r.seenTick || t.dead) return;
        if (!live.seenDone) {
            live.seenDone = true;
            const Vec3 d = h.center - t.eye;
            r.distanceM = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (had && t.tick > lastTick) {
                const Vec3 m = h.center - lastHead;
                const double mps = std::sqrt(m.x * m.x + m.y * m.y + m.z * m.z)
                                   / (static_cast<double>(t.tick - lastTick) * kTick);
                r.movingWhenSeen = mps > kMovingMps;
            }
        }
        if (on && !r.onTargetTick) r.onTargetTick = t.tick;
        const double rel = std::hypot(vx_ - live.wx, vy_ - live.wy);
        if (on && rel < kSettleDps) {
            if (live.steadyRun++ == 0) live.steadyFrom = t.tick;
            if (live.steadyRun >= kSettleTicks && !r.settleTick) r.settleTick = live.steadyFrom;
        } else {
            live.steadyRun = 0;
        }
        if (live.flick == 0 && r.reactionTick) {
            live.flick = 1;
            live.flickX = stepX_;
            live.flickY = stepY_;
            live.peak = speed_;
            live.flickTicks = 1;
        } else if (live.flick == 1) {
            live.flickX += stepX_;
            live.flickY += stepY_;
            live.peak = std::max(live.peak, speed_);
            if (++live.flickTicks >= 3 && speed_ <= kStopFraction * live.peak) end_flick(live);
        } else if (live.flick == 2 && std::hypot(sx, sy) <= kAttributeDeg) {
            const double along = vx_ * live.ux + vy_ * live.uy;
            const double perp = -vx_ * live.uy + vy_ * live.ux;
            const auto flip = [&](double v, int& sign) {
                if (std::abs(v) <= kJitterDps) return;
                const int s = v > 0 ? 1 : -1;
                if (sign != 0 && s != sign) ++*r.corrections;
                sign = s;
            };
            flip(along, live.signAlong);
            flip(perp, live.signPerp);
        }
    }

    // aim-detail-v2: view motion this tick on screen (deg, x right, y up) and its 3-tick mean velocity.
    void kinematics(const Tick& t)
    {
        stepX_ = stepY_ = 0;
        if (kinFrom_ && t.tick > kinTick_) {
            stepX_ = -wrap(t.view.yaw - kinFrom_->yaw) * std::cos(t.view.pitch) * kRad;
            stepY_ = (t.view.pitch - kinFrom_->pitch) * kRad;
            const double dt = static_cast<double>(t.tick - kinTick_) * kTick;
            kinRing_[kinAt_] = {stepX_, stepY_, dt};
            kinAt_ = (kinAt_ + 1) % kinRing_.size();
            double x = 0, y = 0, d = 0;
            for (const auto& k : kinRing_) { x += k[0]; y += k[1]; d += k[2]; }
            vx_ = d > 0 ? x / d : 0;
            vy_ = d > 0 ? y / d : 0;
            speed_ = std::hypot(vx_, vy_);
        }
        kinFrom_ = t.view;
        kinTick_ = t.tick;
    }

    // aim-detail-v2: hits / shots in each half of the round's ticks.
    void halves()
    {
        if (out.firstTick < 0) return;
        const double mid = (static_cast<double>(out.firstTick) + static_cast<double>(out.lastTick)) / 2;
        std::array<std::uint32_t, 2> shots{}, hits{};
        for (const auto s : out.shots) ++shots[s < mid ? 0 : 1];
        for (const auto s : hitTicks_) ++hits[s < mid ? 0 : 1];
        for (std::size_t i = 0; i < 2; ++i) {
            out.accuracyHalves[i] = shots[i] ? std::optional(std::min(1.0, static_cast<double>(hits[i]) / shots[i])) : std::nullopt;
        }
    }

    std::optional<ViewAngles> kinFrom_;
    std::int64_t kinTick_ = 0;
    std::array<std::array<double, 3>, 3> kinRing_{};
    std::size_t kinAt_ = 0;
    double stepX_ = 0, stepY_ = 0, vx_ = 0, vy_ = 0, speed_ = 0;
    std::vector<std::uint32_t> hitTicks_;
    std::array<std::uint32_t, 501> lagHist_{};
    std::array<std::uint32_t, kReacqMax + 1> reacqHist_{};
    std::uint64_t lagTicks_ = 0, lagSamples_ = 0;
    std::unordered_map<std::uint32_t, Live> lives_;
    std::vector<DrillLife> done_;
    std::vector<std::pair<std::uint32_t, Head>> heads_; // this tick's heads; keeps its capacity (aim-detail-v2)
    std::vector<double> speeds_;
    std::optional<TrailPoint> lastView_;
    std::optional<std::int64_t> lastShot_, lastKill_;
    std::optional<ViewAngles> turnFrom_;
    double lastTurn_ = 0;
    int countdown_ = 0;

    preaim::Tracker preaim_;
    bool preaimOn_ = false, wasDead_ = false;

    // preaim-native-v1: one pre-aim tracker tick (drill_preaim.hpp).
    void observe_preaim(const Tick& t)
    {
        if (!pawn || !sight || !player || !gun || !enemyShots || !head) return;
        if (!preaimOn_) {
            preaimOn_ = true;
            preaim_.pawn = pawn;
            preaim_.sight = sight;
            preaim_.head = [this](const DrillBot& bot) {
                const auto h = head(bot);
                return preaim::Head{h.center, h.radius};
            };
        }
        preaim::Tick p;
        p.tick = t.tick;
        p.eye = t.eye;
        p.feet = t.feet;
        p.view = {t.view.yaw + gun->cameraRecoil.yaw, t.view.pitch + gun->cameraRecoil.pitch};
        p.grounded = player->grounded;
        p.dead = t.dead;
        p.blind = t.blind;
        p.died = t.dead && !wasDead_;
        wasDead_ = t.dead;
        if (p.died) {
            for (const auto& s : *enemyShots) {
                if (s.damage > 0 && s.healthAfter <= 0) p.killer = s.id;
            }
        }
        if (t.shot) p.hitActor = t.hitActor;
        p.bots = t.bots;
        preaim_.observe(p);
    }

    Head head_of(const DrillBot& bot) // by value: heads_ may grow
    {
        for (const auto& [id, h] : heads_) {
            if (id == bot.id) return h;
        }
        heads_.emplace_back(bot.id, head(bot));
        return heads_.back().second;
    }

    Live& life_of(const DrillBot& bot)
    {
        auto it = lives_.find(bot.id);
        if (it != lives_.end() && it->second.record.bornTick == bot.bornTick) return it->second;
        if (it != lives_.end()) {
            done_.push_back(closed(it->second));
            lives_.erase(it);
        }
        Live live;
        live.record.actorId = bot.id;
        live.record.bornTick = bot.bornTick;
        return lives_[bot.id] = std::move(live);
    }

    void sample(const Tick& t)
    {
        out.sampleTick.push_back(static_cast<std::uint32_t>(t.tick));
        out.player.insert(out.player.end(), {static_cast<float>(t.feet.x), static_cast<float>(t.feet.z),
                                              static_cast<float>(t.view.yaw)});
        out.enemyStart.push_back(static_cast<std::uint32_t>(out.enemies.size() / 3));
        for (const auto& bot : t.bots) {
            if (!bot.alive || !bot.visible) continue;
            out.enemies.insert(out.enemies.end(), {static_cast<float>(bot.id), static_cast<float>(bot.position.x),
                                                    static_cast<float>(bot.position.z)});
        }
    }

    // port: local/round-timeline.mjs tick()
    void sample_replay(const Tick& t)
    {
        if (out.firstTick < 0) out.firstTick = t.tick;
        out.lastTick = t.tick;
        if (t.shot) out.shots.push_back(static_cast<std::uint32_t>(t.tick));
        if (t.shot && t.hitActor) hitTicks_.push_back(static_cast<std::uint32_t>(t.tick)); // aim-detail-v2
        if (countdown_ <= 0) {
            sample(t);
            countdown_ = kSampleTicks;
        }
        --countdown_;
    }

    // port: OkAdunfX.js:842 av() m(): path += |turn|, jerk += |turn - previous turn|
    void smoothness(const Tick& t)
    {
        if (turnFrom_) {
            const double turn = std::hypot(wrap(t.view.yaw - turnFrom_->yaw), t.view.pitch - turnFrom_->pitch) * kRad;
            out.path += turn;
            out.jerk += std::abs(turn - lastTurn_);
            lastTurn_ = turn;
        }
        turnFrom_ = t.view;
    }

    // port: cp() C(): mean angular speed over the last 3 ticks (deg/s)
    void mouse_speed(const Tick& t)
    {
        if (lastView_ && lastView_->tick < t.tick) {
            const double d = std::hypot(wrap(t.view.yaw - lastView_->yaw) * std::cos(t.view.pitch) * kRad,
                                        (t.view.pitch - lastView_->pitch) * kRad);
            speeds_.push_back(d / (static_cast<double>(t.tick - lastView_->tick) * kTick));
            if (speeds_.size() > 3) speeds_.erase(speeds_.begin());
        }
        lastView_ = TrailPoint{t.tick, t.view.yaw, t.view.pitch, 0, 0, 0};
    }

    // port: cp() f(): a miss counts for the seen bot nearest the crosshair, within 10 degrees.
    Live* nearest(const Tick& t, double& atDeg, const DrillBot** atBot = nullptr)
    {
        const double cp = std::cos(t.view.pitch);
        const Vec3 dir{-std::sin(t.view.yaw) * cp, std::sin(t.view.pitch), -std::cos(t.view.yaw) * cp};
        Live* best = nullptr;
        double bestDeg = kAttributeDeg;
        for (const auto& bot : t.bots) {
            if (!bot.alive) continue;
            const auto it = lives_.find(bot.id);
            if (it == lives_.end() || it->second.record.bornTick != bot.bornTick || !it->second.record.seenTick) continue;
            const Vec3 d = head_of(bot).center - t.eye;
            const double len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
            if (len < 1e-6) continue;
            const double dot = std::clamp((d.x * dir.x + d.y * dir.y + d.z * dir.z) / len, -1.0, 1.0);
            const double deg = std::acos(dot) * kRad;
            if (deg <= bestDeg) {
                bestDeg = deg;
                best = &it->second;
                if (atBot) *atBot = &bot;
            }
        }
        atDeg = bestDeg;
        return best;
    }

    // port: cp() A()
    void on_shot(const Tick& t)
    {
        Live* live = nullptr;
        const DrillBot* hitBot = nullptr;
        double missDeg = 0;
        if (t.hitActor) {
            for (const auto& bot : t.bots) if (bot.id == *t.hitActor) hitBot = &bot;
            const auto it = lives_.find(*t.hitActor);
            if (it != lives_.end()) live = &it->second;
            else if (hitBot) live = &life_of(*hitBot);
            if (live && !live->record.seenTick) live->record.seenTick = t.tick;
        } else {
            live = nearest(t, missDeg, &hitBot);
        }
        const auto previous = lastShot_;
        lastShot_ = t.tick;
        if (!live) return;
        live->shots += 1;
        const bool hit = t.hitActor.has_value();
        live->record.shots += 1;
        if (speed_ > kRushedDps) live->record.rushedShots += 1; // aim-detail-v2
        if (hit) {
            live->record.hits += 1;
            if (t.hitHead) live->record.headHits += 1;
            if (!live->record.firstHitTick) live->record.firstHitTick = t.tick;
        } else {
            live->misses.push_back(static_cast<float>(missDeg));
            if (hitBot) { // aim-detail-v2: signed offset from the head center
                double sx = 0, sy = 0;
                screen_offset(t.view, aim_at(t.eye, head_of(*hitBot)), sx, sy);
                live->missX += sx;
                live->missY += sy;
                live->missN += 1;
            }
        }
        if (live->shots == 1) {
            live->record.firstHit = hit;
            std::optional<double> radiusDeg;
            for (const auto& bot : t.bots) {
                if (bot.id == live->record.actorId) radiusDeg = aim_at(t.eye, head_of(bot)).radius * kRad;
            }
            if (!radiusDeg && !live->trail.empty()) radiusDeg = live->trail.back().radiusDeg;
            double mean = 0;
            for (const double s : speeds_) mean += s;
            mean = speeds_.empty() ? 0 : mean / static_cast<double>(speeds_.size());
            live->record.firstMoving = radiusDeg ? std::optional(mean > *radiusDeg / kMovingSeconds) : std::nullopt;
            const auto from = std::max(live->record.seenTick.value_or(static_cast<std::int64_t>(live->record.bornTick)),
                                       previous.value_or(std::numeric_limits<std::int64_t>::min()));
            if (!live->trail.empty() && live->trail.front().tick <= from) {
                std::vector<TrailPoint> part;
                for (const auto& p : live->trail) if (p.tick >= from) part.push_back(p);
                live->record.approach = approach_of(part);
            }
            live->trail.clear();
            live->trailing = false;
        } else if (live->shots == 2) {
            live->record.secondHit = hit;
        }
    }

    // port: cp() b()
    void on_kill(std::uint32_t id, std::int64_t tick)
    {
        const auto it = lives_.find(id);
        if (it != lives_.end()) {
            auto& r = it->second.record;
            const auto from = std::max(r.seenTick.value_or(static_cast<std::int64_t>(r.bornTick)),
                                       lastKill_.value_or(std::numeric_limits<std::int64_t>::min()));
            r.killTick = tick;
            r.killFromTick = std::min(from, tick);
            end_flick(it->second); // aim-detail-v2
        }
        lastKill_ = tick;
    }

    // port: cp() observe() sight pass, every 2 ticks, each bot every other pass (aim-sight-budget).
    void see(const Tick& t)
    {
        const double cp = std::cos(t.view.pitch), sp = std::sin(t.view.pitch);
        const double cy = std::cos(t.view.yaw), sy = std::sin(t.view.yaw);
        const Vec3 forward{-sy * cp, sp, -cy * cp}, right{cy, 0, -sy}, up{sy * sp, cp, cy * sp};
        const auto inView = [&](Vec3 p) {
            const Vec3 d = p - t.eye;
            const double z = d.x * forward.x + d.y * forward.y + d.z * forward.z;
            if (z <= 0.05) return false;
            const double x = d.x * right.x + d.y * right.y + d.z * right.z;
            const double y = d.x * up.x + d.y * up.y + d.z * up.z;
            return std::abs(x) <= z * kTanH && std::abs(y) <= z * kTanV;
        };
        for (const auto& bot : t.bots) {
            if (!bot.alive || !bot.visible) continue;
            const auto it = lives_.find(bot.id);
            if (it == lives_.end() || it->second.record.seenTick) continue;
            if ((bot.id + static_cast<std::uint32_t>(t.tick >> 1)) % 2 != 0) continue;
            const auto& h = head_of(bot);
            const Vec3 feet = bot.position + bot.offset;
            std::array<Vec3, 6> points{h.center};
            std::size_t count = 1;
            if (bot.body && bot.body->shape == BodyShape::humanoid) {
                const double dy = h.center.y - feet.y;
                const double chest = feet.y + dy * 0.72;
                const double ux = h.center.x - t.eye.x, uz = h.center.z - t.eye.z;
                const double l = std::hypot(ux, uz);
                const double sx = l > 1e-6 ? -uz / l : 1, sz = l > 1e-6 ? ux / l : 0;
                points[1] = {feet.x, chest, feet.z};
                points[2] = {feet.x, feet.y + dy * 0.5, feet.z};
                points[3] = {feet.x, feet.y + dy * 0.2, feet.z};
                points[4] = {feet.x + sx * 0.22, chest, feet.z + sz * 0.22};
                points[5] = {feet.x - sx * 0.22, chest, feet.z - sz * 0.22};
                count = 6;
            }
            for (std::size_t i = 0; i < count; ++i) {
                if (inView(points[i]) && sightClear(t.eye, points[i])) {
                    it->second.record.seenTick = t.tick;
                    it->second.trailing = true;
                    it->second.trail.clear();
                    break;
                }
            }
        }
    }
};

} // namespace av::sim::record
