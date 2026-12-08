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

struct Tick {
    std::int64_t tick = 0;
    ViewAngles view{};
    Vec3 eye{}, feet{};
    bool blind = false, dead = false;
    std::span<const DrillBot> bots;
    bool shot = false;
    std::optional<std::uint32_t> hitActor;
    std::span<const std::uint32_t> kills;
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
        if (trackingDrill) return; // cp() skips tracking drills.
        observe_preaim(t);
        heads_.clear();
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
        }
    }

    // Call once when the round ends: closes open lives and the replay.
    void finish(const Tick& t)
    {
        if (!out.sampleTick.empty() && out.sampleTick.back() != static_cast<std::uint32_t>(t.tick)) {
            sample(t);
        }
        out.lastTick = t.tick;
        if (preaimOn_) out.preaim = preaim_.result();
        for (auto& [id, live] : lives_) done_.push_back(live.record);
        lives_.clear();
        out.lives.clear();
        for (const auto& life : done_) {
            if (life.seenTick || life.firstHit || life.killTick) out.lives.push_back(life);
        }
    }

private:
    struct Live {
        DrillLife record;
        int shots = 0;
        bool trailing = false;
        std::vector<TrailPoint> trail;
    };
    std::unordered_map<std::uint32_t, Live> lives_;
    std::vector<DrillLife> done_;
    std::unordered_map<std::uint32_t, Head> heads_;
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

    const Head& head_of(const DrillBot& bot)
    {
        const auto it = heads_.find(bot.id);
        if (it != heads_.end()) return it->second;
        return heads_[bot.id] = head(bot);
    }

    Live& life_of(const DrillBot& bot)
    {
        auto it = lives_.find(bot.id);
        if (it != lives_.end() && it->second.record.bornTick == bot.bornTick) return it->second;
        if (it != lives_.end()) {
            done_.push_back(it->second.record);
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
    Live* nearest(const Tick& t)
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
            if (deg <= bestDeg) { bestDeg = deg; best = &it->second; }
        }
        return best;
    }

    // port: cp() A()
    void on_shot(const Tick& t)
    {
        Live* live = nullptr;
        const DrillBot* hitBot = nullptr;
        if (t.hitActor) {
            for (const auto& bot : t.bots) if (bot.id == *t.hitActor) hitBot = &bot;
            const auto it = lives_.find(*t.hitActor);
            if (it != lives_.end()) live = &it->second;
            else if (hitBot) live = &life_of(*hitBot);
            if (live && !live->record.seenTick) live->record.seenTick = t.tick;
        } else {
            live = nearest(t);
        }
        const auto previous = lastShot_;
        lastShot_ = t.tick;
        if (!live) return;
        live->shots += 1;
        const bool hit = t.hitActor.has_value();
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
