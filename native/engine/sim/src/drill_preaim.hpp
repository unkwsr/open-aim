#pragma once
// preaim-native-v1 (8 Dec 2026): port of the web Pre-aim tracker, OkAdunfX.js mv(e,t) and its
// helpers (original/app/site/next/js, minified). Fed once per sim tick by record::Recorder
// (drill_record.hpp); result() is the 4th onRoundComplete argument (preaimResult).
//   observe()  = mv().observe(snapshot, events)
//   result()   = mv().result()  {seconds, countedSeconds, ok, low, high, lowMeanM, highMeanM,
//                lowFloorShare, highSkyShare, encounters[], spans[], worst, route}
//   crosshair_height() = Vc(...) + Zf(...)  ok / low / high against wall, floor or sky
// Map rays: CollisionWorld::ray_hit = ls(e.pawn, ...), ProjectileWorld::first_sight_hit = Cr,
// ProjectileWorld::sight_clear = Fs.
// Differences from the web, not checked in a played round yet:
//   - Bot head and sight points use the animated hit shapes (as drill_record.hpp); the web uses
//     its simple sight pose (__aimSightPose). Xn (standing head height) is measured the same way.
//   - player.nearsight is not simulated natively (counts as not blind).

#include <av/sim/drill_round.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>

namespace av::sim::preaim {

constexpr double kTick = 1.0 / 128.0;                    // ve
constexpr double kDeg = 57.29577951308232;               // Ha
constexpr double kOkDeg = 3;                             // G0
constexpr double kOkMeters = 0.25;                       // jo
inline const std::int64_t kFightTicks = std::lround(0.3 / kTick);   // lv
inline const std::int64_t kShortTicks = std::lround(0.12 / kTick);  // gi
constexpr double kWorstSeconds = 1;                      // cv
constexpr std::int64_t kSightEvery = 2;                  // uv
constexpr std::int64_t kHeightEvery = 2;                 // dv
constexpr double kRouteStep = 0.5;                       // fv
constexpr double kRouteJump = 3;                         // pv
constexpr int kRoutePoints = 4000;                       // Va
inline const double kTanH = std::tan(103.0 / 2.0 / kDeg); // Nc
inline const double kTanV = kTanH * (9.0 / 16.0);         // Pf
inline const double kWalkable = std::cos(44.765 / kDeg);  // br

// Vc constants.
constexpr double kNear = 1.5, kRayLimit = 150, kBack = 0.3, kDown = 12, kStepUp = 0.05;
constexpr double kClose = 5, kSideMargin = 1.5, kQfMargin = 1.5, kQfFacing = 0.3, kReachPad = 0.5;
constexpr double kMinReach = 4, kSkyReach = 10, kLift = 0.02, kScanFrom = 3, kScanMax = 60;
constexpr double kTie = 0.02, kLevel = 0.5;
constexpr double kJfDeg[] = {2, 4, 6, 9, 12, 16, 20};
constexpr double kQfDeg[] = {1.5, 3, 4.5, 6};
constexpr double kScan[][2] = {{15, 1.5}, {30, 2.5}, {kScanMax, 5}};

inline double tt(double v) { return std::floor(v * 100 + 0.5) / 100; }
inline double wrap(double a) { return std::atan2(std::sin(a), std::cos(a)); }

struct Basis {
    Vec3 forward, right, up;
};

// Gc(yaw, pitch)
inline Basis basis(double yaw, double pitch)
{
    const double n = std::cos(yaw), s = std::sin(yaw), a = std::cos(pitch), o = std::sin(pitch);
    return {{-s * a, o, -n * a}, {n, 0, -s}, {s * o, a, n * o}};
}

// oa(yaw, pitch)
inline Vec3 direction(double yaw, double pitch)
{
    const double c = std::cos(pitch);
    return {-std::sin(yaw) * c, std::sin(pitch), -std::cos(yaw) * c};
}

inline double dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct Head {
    Vec3 center{};
    double radius = 0;
};

struct Tick {
    std::int64_t tick = 0;
    Vec3 eye{}, feet{};
    ViewAngles view{}; // Including camera recoil (kc).
    bool grounded = true, dead = false, blind = false;
    bool died = false;                          // playerDead event this tick.
    std::optional<std::uint32_t> killer;        // enemyShot that killed the player this tick.
    std::optional<std::uint32_t> hitActor;      // shot event with a hit actor this tick.
    std::span<const DrillBot> bots;
};

// Vc result, only what Zf/Wc and the tracker read.
struct Height {
    enum Surface { wall, sky, floor } surface = sky;
    double delta = 0;
    bool tooClose = false, guessed = false;
};

class Tracker {
public:
    std::function<Head(const DrillBot&)> head;
    const CollisionWorld* pawn = nullptr;
    const ProjectileWorld* sight = nullptr;

    // Xn: head height of a standing, scale-1 humanoid. Measured from the first humanoid bot.
    double standHead = 1.6;
    bool standHeadKnown = false;

    void observe(const Tick& t)
    {
        const std::int64_t g = t.tick;
        last_ = std::max(last_, g);
        const double seconds = static_cast<double>(g) * kTick;
        const bool x = t.dead, z = t.blind;
        const Vec3 eye = t.eye;
        const Basis view = basis(t.view.yaw, t.view.pitch);
        if (!standHeadKnown) measure_stand_head(t.bots);
        if (!x) route(t.feet.x, t.feet.z);
        const bool sightTick = g % kSightEvery == 0;
        bool k = !x && !z && !sightTick && seen_;
        if (!x && sightTick) {
            std::optional<std::size_t> known;
            std::vector<std::pair<const DrillBot*, Vec3>> fresh;
            for (const auto& bot : t.bots) {
                if (!bot.alive || !bot.visible) continue;
                const auto it = met_.find(bot.id);
                const bool same = it != met_.end() && it->second.bornTick == bot.bornTick;
                if (same && (z || known)) continue;
                if (out_of_view(eye, view, bot)
                    || (bot.id + static_cast<std::uint64_t>(g >> 1)) % 2 != 0) continue;
                const Head h = head(bot);
                if (sees(eye, view, bot, h)) {
                    if (same) known = it->second.encounter;
                    else fresh.emplace_back(&bot, h.center);
                }
            }
            k = !z && (known || !fresh.empty());
            if (!fresh.empty()) {
                const std::optional<std::size_t> busy = known ? known : (fighting_ ? busyWith_ : std::nullopt);
                const auto first = encounter(fresh, g, seconds, eye, t.view, view.forward, t, z, busy);
                if (!z && !known) busyWith_ = first;
            }
            if (known) busyWith_ = known;
        }
        if (t.hitActor) {
            if (const auto it = met_.find(*t.hitActor); it != met_.end() && alive_born(t.bots, *t.hitActor, it->second.bornTick)) {
                auto& e = encounters_[it->second.encounter];
                if (!e.hitMs) e.hitMs = std::llround(static_cast<double>(g - e.tick) * kTick * 1e3);
            }
        }
        if (t.died && t.killer) {
            const auto it = met_.find(*t.killer);
            const auto bot = std::ranges::find(t.bots, *t.killer, &DrillBot::id);
            if (it != met_.end() && bot != t.bots.end() && bot->bornTick == it->second.bornTick) {
                encounters_[it->second.encounter].killer = true;
            }
        }
        seen_ = k;
        if (k) lastSeen_ = g;
        fighting_ = g - lastSeen_ <= kFightTicks;
        if (x || z || fighting_ || !t.grounded) {
            span(g, State::off, std::nullopt, false);
            height_.reset();
            return;
        }
        if (!height_ || g % kHeightEvery == 0) {
            const auto h = crosshair_height(eye, view.forward, t.feet.y);
            const auto s = classify(h);
            if (!s) height_ = Cached{State::off, std::nullopt, false};
            else height_ = Cached{*s, *s != State::ok && h.surface == Height::wall
                                          ? std::optional<double>(std::abs(h.delta)) : std::nullopt,
                                  h.surface == Height::floor || h.surface == Height::sky};
        }
        span(g, height_->state, height_->wall, height_->surface);
    }

    [[nodiscard]] nlohmann::json result() const
    {
        using json = nlohmann::json;
        std::uint64_t ok = 0, low = 0, high = 0, lowWallN = 0, highWallN = 0, lowSurf = 0, highSurf = 0;
        double lowWall = 0, highWall = 0;
        for (const auto& s : spans_) {
            if (s.state == State::ok) ok += s.n;
            else if (s.state == State::low) { low += s.n; lowWall += s.wallSum; lowWallN += s.wallN; lowSurf += s.surfaceN; }
            else if (s.state == State::high) { high += s.n; highWall += s.wallSum; highWallN += s.wallN; highSurf += s.surfaceN; }
        }
        const auto counted = ok + low + high;
        const auto share = [&](std::uint64_t v) { return counted ? static_cast<double>(v) / static_cast<double>(counted) : 0.0; };
        const auto merged = merge(spans_);
        json encounters = json::array();
        for (const auto& e : encounters_) {
            json row{{"at", e.at}, {"totalDeg", e.totalDeg}, {"verticalDeg", e.verticalDeg},
                     {"horizontalDeg", e.horizontalDeg}, {"ok", e.ok},
                     {"hitMs", e.hitMs ? json(*e.hitMs) : json(nullptr)}, {"actorId", e.actorId},
                     {"bornTick", e.bornTick}, {"enemy", {{"x", e.enemy.x}, {"y", e.enemy.y}, {"z", e.enemy.z}}},
                     {"from", {{"x", e.from.x}, {"y", e.from.y}, {"z", e.from.z}}}};
            if (e.skip) {
                row["skip"] = {{"kind", e.skip}};
                if (e.with) row["skip"]["with"] = *e.with;
            }
            if (e.killer) row["killer"] = true;
            encounters.push_back(std::move(row));
        }
        json spans = json::array();
        for (const auto& s : merged) {
            json row{{"from", tt(static_cast<double>(s.from) * kTick)}, {"to", tt(static_cast<double>(s.to) * kTick)},
                     {"state", name(s.state)}};
            if (s.n > 0 && static_cast<double>(s.surfaceN) / static_cast<double>(s.n) >= 0.5) row["surface"] = true;
            spans.push_back(std::move(row));
        }
        json route = json::array();
        for (std::size_t i = 0; i < route_.size(); ++i) {
            json seg = json::array();
            for (const auto& p : route_[i]) seg.push_back({{"x", tt(p.x)}, {"z", tt(p.z)}});
            if (i + 1 == route_.size() && std::isfinite(routeX_)) {
                const double fx = tt(routeX_), fz = tt(routeZ_);
                const auto& lastPoint = seg.back();
                if (lastPoint["x"].get<double>() != fx || lastPoint["z"].get<double>() != fz) {
                    seg.push_back({{"x", fx}, {"z", fz}});
                }
            }
            route.push_back(std::move(seg));
        }
        return {{"seconds", tt(static_cast<double>(last_) * kTick)},
                {"countedSeconds", tt(static_cast<double>(counted) * kTick)},
                {"ok", share(ok)}, {"low", share(low)}, {"high", share(high)},
                {"lowMeanM", lowWallN ? json(lowWall / static_cast<double>(lowWallN)) : json(nullptr)},
                {"highMeanM", highWallN ? json(highWall / static_cast<double>(highWallN)) : json(nullptr)},
                {"lowFloorShare", low ? static_cast<double>(lowSurf) / static_cast<double>(low) : 0.0},
                {"highSkyShare", high ? static_cast<double>(highSurf) / static_cast<double>(high) : 0.0},
                {"encounters", std::move(encounters)}, {"spans", std::move(spans)},
                {"worst", worst(merged)}, {"route", std::move(route)}};
    }

    // Vc(e, eye, forward, feetY): where a standing enemy's head would be along the crosshair.
    [[nodiscard]] Height crosshair_height(Vec3 t, Vec3 n, double s) const
    {
        const double a = std::asin(std::clamp(n.y, -1.0, 1.0));
        const double o = std::atan2(-n.x, -n.z);
        const double r = std::cos(a), u = std::tan(a);
        const auto delta = [&](double reach, double standY) { return t.y + u * reach - (standY + standHead); };
        const auto l = cr(t, n);
        const double i = l ? l->distance : std::numeric_limits<double>::infinity();
        const bool h = i < kNear;
        const double p = l ? i * r : kScanMax;
        const auto v = l ? yf(*l, t, n, o, r) : std::nullopt;
        const bool f = v && v->floor;
        const Height::Surface surf = l ? Height::wall : Height::sky;
        const auto m = [&](double standY, double reach) {
            return Height{surf, delta(std::max(reach, kMinReach), standY), h, false};
        };
        if (l && !f && i < kClose) {
            if (const auto c = jf(t, o, a, i)) return m(c->standY, c->reach);
        }
        if (!f && (!l || i >= kClose)) {
            if (const auto c = qf(t, o, a, i)) {
                if (const auto e = hc(t, o, u, *c + kReachPad)) return m(*e, *c + kReachPad);
            }
        }
        std::vector<Stand> scan;
        sweep(t, o, u, kScanFrom, l ? p - kBack : kScanMax, scan);
        const auto b = pick(t, o, u, scan, v, s);
        if (!b) return Height{surf, delta(l ? p : kSkyReach, s), h, true};
        if (b->fromHit && f && l) return Height{Height::floor, -standHead, h, false};
        return Height{surf, delta(b->stand.reach, b->stand.standY), h, false};
    }

private:
    enum class State : std::uint8_t { off, ok, low, high };
    static const char* name(State s)
    {
        switch (s) {
        case State::ok: return "ok";
        case State::low: return "low";
        case State::high: return "high";
        default: return "off";
        }
    }

    struct Encounter {
        std::int64_t tick = 0;
        double at = 0, totalDeg = 0, verticalDeg = 0, horizontalDeg = 0;
        bool ok = false;
        std::optional<std::int64_t> hitMs;
        std::uint32_t actorId = 0;
        std::uint64_t bornTick = 0;
        Vec3 enemy{}, from{};
        const char* skip = nullptr;
        std::optional<std::size_t> with;
        bool killer = false;
    };
    struct Met {
        std::uint64_t bornTick;
        std::size_t encounter;
    };
    struct Span {
        std::int64_t from, to;
        State state;
        std::uint64_t n = 0;
        double wallSum = 0;
        std::uint64_t wallN = 0, surfaceN = 0;
    };
    struct Cached {
        State state;
        std::optional<double> wall;
        bool surface;
    };
    struct Point {
        double x, z;
    };
    struct Stand {
        double reach, standY, e, maxReach = 0;
        bool floor = false;
    };
    struct Picked {
        Stand stand;
        bool fromHit;
    };

    // Zf + Wc
    static std::optional<State> classify(const Height& e)
    {
        if (e.tooClose || (e.guessed && e.surface != Height::sky)) return std::nullopt;
        if (e.surface == Height::sky) return State::high;
        if (e.surface == Height::floor) return State::low;
        return std::abs(e.delta) <= kOkMeters ? State::ok : e.delta < 0 ? State::low : State::high;
    }

    void measure_stand_head(std::span<const DrillBot> bots)
    {
        for (const auto& bot : bots) {
            if (!bot.body || bot.body->shape != BodyShape::humanoid) continue;
            standBody_ = *bot.body;
            standBody_.headSize = 1;
            DrillBot copy = bot;
            copy.body = &standBody_;
            copy.position = copy.offset = Vec3{};
            copy.scale = 1;
            copy.crouch = copy.pitch = copy.walkTime = copy.airTime = 0;
            copy.poseMoving = copy.poseRunning = copy.hasWalkVelocity = false;
            copy.airPhase = 0;
            copy.moveDir = "forward";
            standHead = head(copy).center.y;
            standHeadKnown = true;
            return;
        }
    }

    // __aimOutOfView: whole-body box against the view frustum.
    static bool out_of_view(Vec3 eye, const Basis& g, const DrillBot& a)
    {
        const double head = a.body && a.body->headSize > 0 ? a.body->headSize : 1;
        const double s = (a.scale > 0 ? a.scale : 1) * head;
        const double hy = 1.6 * s + 0.5, hx = 0.3, hz = 0.3;
        const Vec3 d{a.position.x + a.offset.x - eye.x, a.position.y + a.offset.y + 0.8 * s - eye.y,
                     a.position.z + a.offset.z - eye.z};
        const auto ext = [&](Vec3 v) { return std::abs(v.x) * hx + std::abs(v.y) * hy + std::abs(v.z) * hz; };
        const double r = dot3(d, g.forward), rm = r + ext(g.forward);
        if (rm <= 0.05) return true;
        return std::abs(dot3(d, g.right)) - ext(g.right) > rm * kTanH
            || std::abs(dot3(d, g.up)) - ext(g.up) > rm * kTanV;
    }

    // $c
    static bool in_view(Vec3 eye, const Basis& b, Vec3 p)
    {
        const Vec3 d = p - eye;
        const double r = dot3(d, b.forward);
        if (r <= 0.05) return false;
        return std::abs(dot3(d, b.right)) <= r * kTanH && std::abs(dot3(d, b.up)) <= r * kTanV;
    }

    // Kc + da: head and five body points, in view and not behind a wall.
    bool sees(Vec3 eye, const Basis& b, const DrillBot& bot, const Head& h) const
    {
        std::array<Vec3, 6> points{h.center};
        std::size_t count = 1;
        if (bot.body && bot.body->shape == BodyShape::humanoid) {
            const Vec3 feet = bot.position + bot.offset;
            const double dy = h.center.y - feet.y;
            const double chest = feet.y + dy * 0.72;
            const double ux = h.center.x - eye.x, uz = h.center.z - eye.z;
            const double len = std::hypot(ux, uz);
            const double sx = len > 1e-6 ? -uz / len : 1, sz = len > 1e-6 ? ux / len : 0;
            points[1] = {feet.x, chest, feet.z};
            points[2] = {feet.x, feet.y + dy * 0.5, feet.z};
            points[3] = {feet.x, feet.y + dy * 0.2, feet.z};
            points[4] = {feet.x + sx * 0.22, chest, feet.z + sz * 0.22};
            points[5] = {feet.x - sx * 0.22, chest, feet.z - sz * 0.22};
            count = 6;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (in_view(eye, b, points[i]) && sight->sight_clear(eye, points[i])) return true;
        }
        return false;
    }

    // The web forgets an encounter on the bot's spawn event; a respawned bot has a new bornTick.
    static bool alive_born(std::span<const DrillBot> bots, std::uint32_t id, std::uint64_t born)
    {
        const auto bot = std::ranges::find(bots, id, &DrillBot::id);
        return bot == bots.end() || bot->bornTick == born;
    }

    // b(...): one encounter per newly seen bot, nearest to the crosshair first.
    std::size_t encounter(std::vector<std::pair<const DrillBot*, Vec3>>& fresh, std::int64_t g, double seconds,
                          Vec3 eye, ViewAngles angles, Vec3 forward, const Tick& t, bool blind,
                          std::optional<std::size_t> busy)
    {
        struct Row { const DrillBot* bot; double total, vertical, horizontal; };
        std::vector<Row> rows;
        for (const auto& [bot, head] : fresh) {
            const Vec3 o = head - eye;
            double len = std::sqrt(dot3(o, o));
            if (len == 0) len = 1;
            const double cosA = dot3(o, forward) / len;
            const double total = std::acos(std::clamp(cosA, -1.0, 1.0)) * kDeg;
            const double yaw = std::atan2(-o.x, -o.z);
            const double pitch = std::asin(std::clamp(o.y / len, -1.0, 1.0));
            rows.push_back({bot, total, (angles.pitch - pitch) * kDeg, wrap(yaw - angles.yaw) * kDeg});
        }
        std::ranges::stable_sort(rows, {}, &Row::total);
        const std::size_t first = encounters_.size();
        for (std::size_t w = 0; w < rows.size(); ++w) {
            const auto& m = rows[w];
            Encounter e;
            if (blind) e.skip = "blind";
            else if (busy) { e.skip = "busy"; e.with = busy; }
            else if (t.grounded) { if (w > 0) { e.skip = "together"; e.with = first; } }
            else e.skip = "air";
            e.tick = g;
            e.at = tt(seconds);
            e.totalDeg = tt(m.total);
            e.verticalDeg = tt(m.vertical);
            e.horizontalDeg = tt(m.horizontal);
            e.ok = m.total <= kOkDeg;
            e.actorId = m.bot->id;
            e.bornTick = m.bot->bornTick;
            e.enemy = {tt(m.bot->position.x + m.bot->offset.x), tt(m.bot->position.y),
                       tt(m.bot->position.z + m.bot->offset.z)};
            e.from = {tt(t.feet.x), tt(t.feet.y), tt(t.feet.z)};
            encounters_.push_back(e);
            met_[m.bot->id] = {m.bot->bornTick, encounters_.size() - 1};
        }
        return first;
    }

    // C(...)
    void span(std::int64_t g, State state, std::optional<double> wall, bool surface)
    {
        if (spans_.empty() || spans_.back().state != state || spans_.back().to != g - 1) {
            spans_.push_back({g - 1, g - 1, state});
        }
        auto& p = spans_.back();
        p.to = g;
        ++p.n;
        if (wall) { p.wallSum += *wall; ++p.wallN; }
        if (surface) ++p.surfaceN;
    }

    // A(...): walked route, split where the player jumps more than 3 m in a tick.
    void route(double x, double z)
    {
        if (route_.empty() || !(std::hypot(x - routeX_, z - routeZ_) <= kRouteJump)) {
            if (!route_.empty()) {
                const auto& last = route_.back().back();
                if ((last.x != routeX_ || last.z != routeZ_) && routePoints_ < kRoutePoints) {
                    route_.back().push_back({routeX_, routeZ_});
                    ++routePoints_;
                }
            }
            if (routePoints_ < kRoutePoints) {
                route_.push_back({{x, z}});
                ++routePoints_;
            }
        } else {
            const auto& last = route_.back().back();
            if (routePoints_ < kRoutePoints && std::hypot(x - last.x, z - last.z) >= kRouteStep) {
                route_.back().push_back({x, z});
                ++routePoints_;
            }
        }
        routeX_ = x;
        routeZ_ = z;
    }

    // yv(...)
    static std::vector<Span> merge(const std::vector<Span>& e)
    {
        std::vector<Span> t;
        for (const auto& n : e) {
            if (!t.empty() && t.back().state == n.state) {
                auto& s = t.back();
                s.to = n.to; s.n += n.n; s.wallSum += n.wallSum; s.wallN += n.wallN; s.surfaceN += n.surfaceN;
                continue;
            }
            if (!t.empty() && n.to - n.from < kShortTicks) {
                t.back().to = n.to;
                continue;
            }
            t.push_back(n);
        }
        if (t.size() >= 2 && t[0].to - t[0].from < kShortTicks) {
            t[1].from = t[0].from;
            t.erase(t.begin());
        }
        return t;
    }

    // gv(...)
    static nlohmann::json worst(const std::vector<Span>& e)
    {
        const Span* t = nullptr;
        for (const auto& n : e) {
            if (n.state != State::low && n.state != State::high) continue;
            if (static_cast<double>(n.to - n.from) * kTick < kWorstSeconds) continue;
            if (!t || n.to - n.from > t->to - t->from) t = &n;
        }
        if (!t) return nullptr;
        return {{"from", tt(static_cast<double>(t->from) * kTick)}, {"to", tt(static_cast<double>(t->to) * kTick)},
                {"state", name(t->state)},
                {"meanM", t->wallN ? nlohmann::json(t->wallSum / static_cast<double>(t->wallN)) : nlohmann::json(nullptr)},
                {"surfaceShare", t->n ? static_cast<double>(t->surfaceN) / static_cast<double>(t->n) : 0.0}};
    }

    // ---- Vc helpers -------------------------------------------------------------------------

    std::optional<SurfaceCrossing> cr(Vec3 from, Vec3 dir) const
    {
        return sight->first_sight_hit(from, dir, kRayLimit);
    }

    // ua: floor height under (x, y, z) within reach, walkable faces only.
    std::optional<double> ua(double x, double y, double z, double reach) const
    {
        const auto t = pawn->ray_hit({x, y, z}, {0, -1, 0}, reach, kWalkable);
        if (!t) return std::nullopt;
        return y - *t;
    }

    // Hc
    std::optional<double> hc(Vec3 t, double yaw, double tanP, double reach) const
    {
        const double o = t.y + tanP * reach;
        return ua(t.x - std::sin(yaw) * reach, o + kLift, t.z - std::cos(yaw) * reach,
                  kDown + std::max(0.0, o - t.y));
    }

    // Yf: where the crosshair ray hits; a floor, or the ground just in front of a wall.
    std::optional<Stand> yf(const SurfaceCrossing& l, Vec3 t, Vec3 n, double yaw, double cosP) const
    {
        const Vec3 r = t + n * l.distance;
        const double u = l.distance * cosP;
        if (std::abs(l.normal.y) >= kWalkable && n.y < 0) return Stand{u, r.y, -standHead, u, true};
        const auto c = ua(r.x + std::sin(yaw) * kBack, r.y + kStepUp, r.z + std::cos(yaw) * kBack, kDown);
        if (!c) return std::nullopt;
        return Stand{u, *c, r.y - (*c + standHead), u, false};
    }

    struct Reach {
        double standY, reach;
    };

    // jf: a close wall; look a little to the sides for the floor past it.
    std::optional<Reach> jf(Vec3 t, double yaw, double pitch, double a) const
    {
        const double r = std::tan(pitch);
        const double u = a * std::cos(pitch) + kReachPad;
        for (const double c : kJfDeg) {
            for (const double side : {1.0, -1.0}) {
                const double i = yaw + side * c / kDeg;
                const auto h = cr(t, direction(i, pitch));
                if (h && h->distance < a + kSideMargin) continue;
                if (const auto d = hc(t, i, r, u)) return Reach{*d, u};
            }
        }
        return std::nullopt;
    }

    // qf: a far hit; a wall facing the player just beside the crosshair.
    std::optional<double> qf(Vec3 t, double yaw, double pitch, double a) const
    {
        const double o = std::cos(pitch);
        for (const double r : kQfDeg) {
            for (const double side : {1.0, -1.0}) {
                const Vec3 c = direction(yaw + side * r / kDeg, pitch);
                const auto l = cr(t, c);
                if (!l || l->distance > a - kQfMargin || l->distance < kNear
                    || std::abs(dot3(l->normal, c)) < kQfFacing) continue;
                return l->distance * o;
            }
        }
        return std::nullopt;
    }

    // $f: floor heights along the crosshair line on the ground.
    void sweep(Vec3 t, double yaw, double tanP, double from, double limit, std::vector<Stand>& out) const
    {
        const double u = -std::sin(yaw), c = -std::cos(yaw);
        double l = from;
        for (const auto& [until, step] : kScan) {
            for (; l <= std::min(until, limit) + 1e-9; l += step) {
                const double d = t.y + tanP * l;
                if (const auto p = ua(t.x + u * l, d + kLift, t.z + c * l, kDown + std::max(0.0, d - t.y))) {
                    out.push_back({l, *p, d - (*p + standHead)});
                }
            }
        }
    }

    // Nl: the farthest of the stands closest to head height.
    static std::optional<std::size_t> nl(const std::vector<Stand>& e)
    {
        double t = std::numeric_limits<double>::infinity();
        for (const auto& s : e) t = std::min(t, std::abs(s.e));
        std::optional<std::size_t> n;
        for (std::size_t i = 0; i < e.size(); ++i) {
            if (std::abs(e[i].e) > t + kTie) continue;
            if (!n || e[i].reach > e[*n].reach) n = i;
        }
        return n;
    }

    // Kf
    std::optional<Picked> pick(Vec3 t, double yaw, double tanP, const std::vector<Stand>& a,
                               const std::optional<Stand>& v, double feetY) const
    {
        if (!v) {
            const auto i = nl(a);
            if (!i) return std::nullopt;
            return Picked{a[*i], false};
        }
        std::vector<Stand> u{*v};
        for (const auto& c : a) {
            if (std::abs(c.standY - v->standY) >= kLevel) u.push_back(c);
        }
        if (std::abs(v->standY - feetY) >= kLevel && std::abs(tanP) > 1e-4) {
            const double c = (v->standY + standHead - t.y) / tanP;
            if (c >= kScanFrom && c <= v->maxReach) {
                const double l = t.y + tanP * c;
                const auto i = ua(t.x - std::sin(yaw) * c, l + kLift, t.z - std::cos(yaw) * c,
                                  kDown + std::max(0.0, l - t.y));
                if (i && std::abs(*i - v->standY) < kLevel) u.push_back({c, *i, l - (*i + standHead)});
            }
        }
        const auto i = nl(u);
        if (!i) return std::nullopt;
        return Picked{u[*i], *i == 0};
    }

    std::vector<Encounter> encounters_;
    std::unordered_map<std::uint32_t, Met> met_;
    std::vector<Span> spans_;
    std::vector<std::vector<Point>> route_;
    int routePoints_ = 0;
    double routeX_ = std::numeric_limits<double>::quiet_NaN();
    double routeZ_ = std::numeric_limits<double>::quiet_NaN();
    std::int64_t last_ = 0;
    std::int64_t lastSeen_ = std::numeric_limits<std::int64_t>::min() / 2;
    bool seen_ = false, fighting_ = false;
    std::optional<std::size_t> busyWith_;
    std::optional<Cached> height_;
    ActorBody standBody_;
};

} // namespace av::sim::preaim
