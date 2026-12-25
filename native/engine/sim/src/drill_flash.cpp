#include "av/sim/drill_round.hpp"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace av::sim {
namespace {

// port: app/site/next/js/BiMsX6Xn.js (beautified 245222-245262) @f74986c
// Upstream's curve sampler: a cubic segment blends v with the previous key's leave
// handle and the next key's arrive handle, both weighted by the span in seconds.
double sample(const std::vector<FlashCurveKey>& keys, double t)
{
    if (keys.empty()) {
        return 0;
    }
    if (t <= keys.front().t) {
        return keys.front().v;
    }
    if (t >= keys.back().t) {
        return keys.back().v;
    }
    for (std::size_t i = 0; i + 1 < keys.size(); ++i) {
        const auto& a = keys[i];
        const auto& b = keys[i + 1];
        if (t < a.t || t > b.t) {
            continue;
        }
        const double span = b.t - a.t;
        const double u = (t - a.t) / span;
        if (!a.cubic) {
            return a.v + (b.v - a.v) * u;
        }
        const double leave = a.leave * span;
        const double arrive = b.arrive * span;
        const double u2 = u * u;
        const double u3 = u2 * u;
        return (2 * u3 - 3 * u2 + 1) * a.v + (u3 - 2 * u2 + u) * leave
            + (-2 * u3 + 3 * u2) * b.v + (u3 - u2) * arrive;
    }
    return keys.back().v;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 245593-245610) @f74986c
template<std::size_t N>
double linear(const std::array<std::array<double, 2>, N>& keys, double t)
{
    if (t <= keys.front()[0]) {
        return keys.front()[1];
    }
    for (std::size_t i = 1; i < keys.size(); ++i) {
        if (t <= keys[i][0]) {
            const auto [x0, y0] = keys[i - 1];
            const auto [x1, y1] = keys[i];
            return x1 == x0 ? y1 : y0 + (y1 - y0) * (t - x0) / (x1 - x0);
        }
    }
    return keys.back()[1];
}

Vec3 angles_forward(double yaw, double pitch)
{
    const double cosine = std::cos(pitch);
    return {-std::sin(yaw) * cosine, std::sin(pitch), -std::cos(yaw) * cosine};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 249845-249900) @f74986c
// View-relative angles to the flash source plus the direct 3D angle.
struct FlashAngles {
    double yawDeg = 0, pitchDeg = 0, angleDeg = 0, distance = 0;
};

FlashAngles flash_angles(Vec3 eye, double yaw, double pitch, Vec3 source)
{
    const double dx = source.x - eye.x;
    const double dy = source.y - eye.y;
    const double dz = source.z - eye.z;
    const double flatSource = std::hypot(dx, dz);
    const auto forward = angles_forward(yaw, pitch);
    const double flatForward = std::hypot(forward.x, forward.z);
    const double sourceYaw = std::atan2(dx, dz);
    const double forwardYaw = flatForward > 1e-9 ? std::atan2(forward.x, forward.z) : sourceYaw;
    double delta = std::abs(sourceYaw - forwardYaw);
    delta = std::fmod(delta, std::numbers::pi * 2);
    if (delta > std::numbers::pi) {
        delta = std::numbers::pi * 2 - delta;
    }
    const double distance = std::hypot(dx, dy, dz);
    const double dot = distance > 1e-9
        ? (dx * forward.x + dy * forward.y + dz * forward.z) / distance : 1;
    const double angleDeg = std::acos(std::clamp(dot, -1.0, 1.0)) * 180 / std::numbers::pi;
    const double sourcePitch = std::atan2(dy, flatSource);
    const double forwardPitch = std::asin(std::clamp(forward.y, -1.0, 1.0));
    const double pitchDeg = std::abs(sourcePitch - forwardPitch) * 180 / std::numbers::pi;
    return {delta * 180 / std::numbers::pi, pitchDeg, angleDeg, distance};
}

} // namespace

// port: data/rulesets/upstream-drills.json flash block; numbers from
// app/site/next/js/BiMsX6Xn.js (beautified 249620-249660, 249890-249900) @f74986c
FlashRules FlashRules::load(const nlohmann::json& drillRules)
{
    const auto& flash = drillRules.at("flash");
    FlashRules rules;
    rules.pop = flash.at("popSeconds").get<double>();
    rules.maxBlind = flash.at("maxBlindSeconds").get<double>();
    rules.minFraction = flash.at("minFraction").get<double>();
    rules.minSeconds = flash.at("minSeconds").get<double>();
    rules.turnAwayDegrees = flash.at("turnAwayDegrees").get<double>();
    rules.throwHeight = flash.at("throwHeight").get<double>();
    rules.occlusionMargin = flash.at("occlusionMargin").get<double>();
    rules.blindedDegrees = flash.at("blindedDegrees").get<double>();
    rules.minAffectedSeconds = flash.at("minAffectedSeconds").get<double>();
    const auto curve = [](const nlohmann::json& list) {
        std::vector<FlashCurveKey> keys;
        for (const auto& key : list) {
            keys.push_back({key.at("t").get<double>(), key.at("v").get<double>(),
                            key.value("arrive", 0.0), key.value("leave", 0.0),
                            key.value("cubic", false)});
        }
        return keys;
    };
    rules.yawCurve = curve(flash.at("yawCurve"));
    rules.pitchCurve = curve(flash.at("pitchCurve"));
    rules.arcSpeed = flash.at("arc").at("speed").get<double>();
    rules.arcTimestep = flash.at("arc").at("timestep").get<double>();
    rules.arcBendTime = flash.at("arc").at("bendTime").get<double>();
    rules.arcUpDegrees = flash.at("arc").at("upDegrees").get<double>();
    rules.arcBend = flash.at("arc").at("bend").get<std::array<std::array<double, 2>, 2>>();
    rules.arcSpeedCurve = flash.at("arc").at("speedCurve")
        .get<std::array<std::array<double, 2>, 3>>();
    return rules;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 249890-249900) @f74986c
FlashBlind flash_blind(const FlashRules& rules, const FlashBlindInput& input)
{
    const auto angles = flash_angles(input.eye, input.yaw, input.pitch, input.source);
    const auto zero = [&](std::string_view blocked) {
        return FlashBlind{0, angles.yawDeg, angles.pitchDeg, angles.angleDeg,
                          rules.minFraction, blocked};
    };
    if (input.blocked) {
        return zero("occluded");
    }
    // The turn-away check: past 120 degrees from the flash, the screen stays clear.
    if (angles.angleDeg > rules.turnAwayDegrees) {
        return zero("turned-away");
    }
    const double pitchFactor = sample(rules.pitchCurve, angles.pitchDeg);
    const double yawFactor = sample(rules.yawCurve, angles.yawDeg);
    // Phoenix flashes do not attenuate with distance (the upstream distance factor is 1).
    const double fraction = std::max(1.0 * pitchFactor * yawFactor, rules.minFraction);
    if (fraction < rules.minSeconds) {
        return zero("below-threshold");
    }
    return {rules.maxBlind * fraction, angles.yawDeg, angles.pitchDeg, angles.angleDeg,
            fraction, {}};
}

double flash_blind_hush(const HushRules& rules, Vec3 eye, double yaw, double pitch, Vec3 source)
{
    const auto angles = flash_angles(eye, yaw, pitch, source);
    const double share = sample_curve(rules.flashDistanceCurve, glm::length(source - eye))
        * std::min(sample_curve(rules.flashYawCurve, angles.yawDeg),
                   sample_curve(rules.flashPitchCurve, angles.pitchDeg));
    return share < rules.flashMinShare ? 0 : rules.flashBlindSeconds * std::min(share, 1.0);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 249877) @f74986c, Z5 with the agent
// threshold lI (Phoenix 0.07425 s, the others 0.1 s); a Reyna eye always counts.
bool flash_counts_as_blind(const FlashRules& rules, const DrillFlash& flash)
{
    const bool phoenix = flash.agent.empty() || flash.agent == "phoenix";
    const double threshold = phoenix ? rules.minAffectedSeconds : .1;
    if (flash.blocked == "destroyed" || !(flash.seconds > threshold)) {
        return false;
    }
    if (flash.agent == "reyna") {
        return true;
    }
    constexpr double radians = std::numbers::pi / 180;
    return std::cos(flash.yawDeg * radians) * std::cos(flash.pitchDeg * radians)
        > std::cos(rules.blindedDegrees * radians);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 245773-245800) @f74986c
Vec3 flash_arc_point(const FlashRules& rules, Vec3 origin, double yaw, bool right,
                     double scale, double seconds)
{
    const double sign = right ? 1 : -1;
    const double up = rules.arcUpDegrees * std::numbers::pi / 180;
    const double pop = std::max(1e-6, rules.pop);
    double x = origin.x, y = origin.y, z = origin.z;
    double t = 0;
    for (int step = 0; step < 256 && t < seconds; ++step) {
        const double h = std::min(rules.arcTimestep, seconds - t);
        const double bend = sign * linear(rules.arcBend, std::min(t, rules.arcBendTime))
            * std::numbers::pi / 180;
        const double heading = yaw + bend;
        const double speed = rules.arcSpeed * scale * linear(rules.arcSpeedCurve, t / pop);
        const double forward = std::cos(up) * speed * h;
        x += std::cos(heading) * forward;
        z += std::sin(heading) * forward;
        y += std::sin(up) * speed * h;
        t += h;
    }
    return {x, y, z};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 249655-249662) @f74986c
void flash_throw_curve(const FlashRules& rules, Vec3 origin, Vec3 target, bool right,
                       double& yaw, double& scale)
{
    const double dx = target.x - origin.x;
    const double dz = target.z - origin.z;
    const double heading = std::atan2(dz, dx);
    const double distance = std::hypot(dx, dz);
    const auto arc = flash_arc_point(rules, origin, 0, right, 1, rules.pop);
    const double arcHeading = std::atan2(arc.z - origin.z, arc.x - origin.x);
    const double arcDistance = std::hypot(arc.x - origin.x, arc.z - origin.z);
    yaw = heading - arcHeading;
    scale = arcDistance > 1e-6 ? distance / arcDistance : 1;
}

// agent-flash-v1: port of app/site/next/js/BiMsX6Xn.js (the agent flash module around
// cI / J5 / $5 / e8): Yi kayo, ui reyna, Ea breach, tn skye, zt yoru constants and paths.
namespace {

struct KayoTuning { double fuse = 1.3, fuseUnder = .7, telegraph = .3, maxDuration = 2.25, zeroThreshold = .015,
                    gravity = 9.8 * .7, speed = 18, gravityReal = 9.8 * .3, afterBounce = .5; };
struct ReynaTuning { double speed = 22.5, deploy = .4, activate = .4, life = 1.6, maxYawDeg = 52, maxPitchDeg = 36,
                     range = 400, health = 60, radius = .6, fadeIn = .1, fadeOut = .3; };
struct BreachTuning { double speed = 48, charge = .5, maxDuration = 2.25, zeroThreshold = .015; };
struct SkyeTuning { double speed = 18, maxFlight = 2, charge = .3, fullAt = .75, minDuration = 1, maxDuration = 2.25,
                    zeroThreshold = .015, maxYawDeg = 52, maxPitchDeg = 36, radius = 50, swingTan = 1; };
struct YoruTuning { double speed = 29, gravity = 9.8 * .45, floatUp = .98, keepNormal = .3, keepTangent = .3,
                    windup = .6, fizzle = 2, maxDuration = 1.5, zeroThreshold = .015; };
constexpr KayoTuning Yi{};
constexpr ReynaTuning Ui{};
constexpr BreachTuning Ea{};
constexpr SkyeTuning Tn{};
constexpr YoruTuning Zt{};
constexpr double PhoenixPop = .6, PhoenixTele = .3, PhoenixMax = 1.1;

double wa(const std::vector<FlashCurveKey>& keys, double t) { return sample(keys, t); }

const std::vector<FlashCurveKey>& VS()
{
    static const std::vector<FlashCurveKey> k{{0, 1, 0, 0, true}, {.5, .5, -2.9503632, 0, false}};
    return k;
}
const std::vector<FlashCurveKey>& qS()
{
    static const std::vector<FlashCurveKey> k{{34, 1, -.06585309, -.06585309, true}, {75, .02, 0, 0, false}};
    return k;
}
const std::vector<FlashCurveKey>& YS()
{
    static const std::vector<FlashCurveKey> k{{50, 1, -.08532224, -.08532224, true}, {80, .02, 0, 0, false}};
    return k;
}
double Ef_WS(double e)
{
    // WS = [[0, 1.3], [60, .1]]
    if (e <= 0) return 1.3;
    if (e <= 60) return 1.3 + (.1 - 1.3) * e / 60;
    return .1;
}

Vec3 Ya(Vec3 n, Vec3 e, double t) { return n + e * t; }
double Ka(Vec3 n) { return std::hypot(n.x, n.y, n.z); }

// Reyna deploy distance table ai (va = 0.001 s steps).
constexpr double va = .001;
const std::vector<double>& ai()
{
    static const std::vector<double> table = [] {
        const int n = int(std::round(Ui.deploy / va));
        std::vector<double> e{0};
        double t = 0;
        for (int i = 0; i < n; ++i) {
            t += Ui.speed * wa(VS(), i * va) * va;
            e.push_back(t);
        }
        return e;
    }();
    return table;
}
double Dc() { return ai().back(); }
double eI(double n)
{
    if (n <= 0) return 0;
    const auto& a = ai();
    const double e = n / va;
    const auto t = std::size_t(std::floor(e));
    return t >= a.size() - 1 ? Dc() : a[t] + (a[t + 1] - a[t]) * (e - double(t));
}
struct ReynaStop { double spawn; Vec3 stop; };
ReynaStop tI(Vec3 n, Vec3 e)
{
    const Vec3 t = e - n;
    const double i = Ka(t);
    if (i < 1e-6) return {0, n};
    if (i >= Dc()) return {Ui.deploy, Ya(n, t, Dc() / i)};
    const auto& a = ai();
    std::size_t r = 1;
    while (r < a.size() && a[r] < i) ++r;
    const double s = a[r - 1], b = a[r];
    return {(double(r - 1) + (b > s ? (i - s) / (b - s) : 0)) * va, e};
}
Vec3 nI(Vec3 n, Vec3 e, double t)
{
    const Vec3 i = e - n;
    const double r = Ka(i);
    if (r < 1e-6) return n;
    const double s = std::min({eI(t), r, Dc()});
    return Ya(n, i, s / r);
}
Vec3 iI(Vec3 n, Vec3 e, double t)
{
    const Vec3 i = e - n;
    const double r = Ka(i);
    return r < 1e-6 ? n : Ya(n, i, std::min(Ea.speed * std::max(0.0, t), r) / r);
}
Vec3 kayo_arc(Vec3 n, Vec3 e, double t)
{
    const double i = Yi.fuse, r = Yi.gravity, s = std::min(std::max(t, 0.0), i);
    const double a = (e.x - n.x) / i, o = (e.y - n.y + .5 * r * i * i) / i, c = (e.z - n.z) / i;
    return {n.x + a * s, n.y + o * s - .5 * r * s * s, n.z + c * s};
}
// Skye: quadratic bezier with arc-length table (vf = 48).
constexpr int vf = 48;
Vec3 rI(Vec3 n, Vec3 e, double t)
{
    const Vec3 i = (n + e) * .5;
    if (t == 0) return i;
    const double r = e.x - n.x, s = e.z - n.z;
    if (std::hypot(r, s) < 1e-6) return i;
    const double o = Tn.swingTan * .5 * t;
    return {i.x - s * o, i.y, i.z + r * o};
}
Vec3 vm(Vec3 n, Vec3 e, Vec3 t, double i)
{
    const double r = 1 - i, s = r * r, a = 2 * r * i, o = i * i;
    return n * s + e * a + t * o;
}
struct Bez { Vec3 c; std::vector<double> cum; };
Bez bm(Vec3 n, Vec3 e, double t)
{
    Bez b{rI(n, e, t), {0}};
    Vec3 s = n;
    for (int a = 1; a <= vf; ++a) {
        const Vec3 o = vm(n, b.c, e, double(a) / vf);
        b.cum.push_back(b.cum[std::size_t(a - 1)] + Ka(o - s));
        s = o;
    }
    return b;
}
double sI(const std::vector<double>& n, double e)
{
    const double t = n.back();
    if (t < 1e-9 || e <= 0) return 0;
    if (e >= t) return 1;
    std::size_t i = 1;
    while (i < n.size() && n[i] < e) ++i;
    const double r = n[i - 1], s = n[i];
    return (double(i - 1) + (s > r ? (e - r) / (s - r) : 0)) / vf;
}
double aI(Vec3 n, Vec3 e, double t)
{
    const auto b = bm(n, e, t);
    return std::min(b.cum.back() / Tn.speed, Tn.maxFlight);
}
Vec3 Cm(Vec3 n, Vec3 e, double t, double i)
{
    const auto b = bm(n, e, t);
    const double a = std::min(b.cum.back() / Tn.speed, Tn.maxFlight);
    const double o = Tn.speed * std::min(std::max(i, 0.0), a);
    return vm(n, b.c, e, sI(b.cum, o));
}
double oI(double n) { return Tn.minDuration + (Tn.maxDuration - Tn.minDuration) * std::min(1.0, std::max(0.0, n) / Tn.fullAt); }
// Yoru: ballistic throw, bounce, float.
struct YoruFlight { Vec3 v0; double bounceAt; Vec3 impact, v1; };
YoruFlight ym(Vec3 n, Vec3 e, Vec3 t, const Vec3* i)
{
    const double r = Zt.speed, s = Zt.gravity, a = e.x - n.x, o = e.z - n.z, c = std::hypot(a, o), l = e.y - n.y;
    Vec3 u;
    double f;
    const double A = r * r, h = A * A - s * (s * c * c + 2 * l * A);
    if (c > 1e-6 && h >= 0) {
        const double C = (A - std::sqrt(h)) / (s * c), v = 1 / std::sqrt(1 + C * C), y = C * v;
        u = {a / c * r * v, r * y, o / c * r * v};
        f = c / (r * v);
    } else {
        const double C = std::hypot(a, l, o);
        f = C / r;
        u = C > 1e-6 ? Vec3{a / C * r, l / C * r + .5 * s * f, o / C * r} : Vec3{0, 0, 0};
    }
    const Vec3 d{u.x, u.y - s * f, u.z};
    if (i) {
        const double C = Zt.windup;
        const Vec3 v{(i->x - e.x) / C, (i->y - e.y) / C - .5 * Zt.floatUp * C, (i->z - e.z) / C};
        return {u, f, d, v};
    }
    const double m = glm::dot(d, t), g = Zt.keepTangent, p = Zt.keepNormal;
    const Vec3 E = (d - t * m) * g - t * (m * p);
    return {u, f, d, E};
}
Vec3 bf(Vec3 n, Vec3 e, Vec3 t, double i, const Vec3* r)
{
    const auto s = ym(n, e, t, r);
    const double a = std::max(0.0, i);
    if (a <= s.bounceAt) {
        const double c = Zt.gravity;
        return {n.x + s.v0.x * a, n.y + s.v0.y * a - .5 * c * a * a, n.z + s.v0.z * a};
    }
    const double o = std::min(a - s.bounceAt, Zt.windup);
    return {e.x + s.v1.x * o, e.y + s.v1.y * o + .5 * Zt.floatUp * o * o, e.z + s.v1.z * o};
}

} // namespace

FlashAgentLaunch flash_agent_launch(std::string_view agent, Vec3 e, Vec3 t, Vec3 normal, double swing,
                                    const Vec3* rebound)
{
    if (agent == "kayo") return {Yi.fuse - Yi.telegraph, Yi.fuse, Yi.fuse, t, Yi.maxDuration, false};
    if (agent == "reyna") {
        const auto i = tI(e, t);
        const double r = i.spawn + Ui.activate;
        return {i.spawn, r, r + Ui.life, i.stop, Ui.life, false};
    }
    if (agent == "breach") {
        const double i = Ka(t - e) / Ea.speed, r = i + Ea.charge;
        return {i, r, r, t, Ea.maxDuration, false};
    }
    if (agent == "skye") {
        const double i = aI(e, t, swing), r = i + Tn.charge;
        return {i, r, r, Cm(e, t, swing, i), oI(i), false};
    }
    if (agent == "yoru") {
        const auto i = ym(e, t, normal, rebound);
        const double r = i.bounceAt + Zt.windup;
        if (i.bounceAt > Zt.fizzle)
            return {Zt.fizzle, Zt.fizzle, Zt.fizzle, bf(e, t, normal, Zt.fizzle, rebound), 0, true};
        return {i.bounceAt, r, r, bf(e, t, normal, r, rebound), Zt.maxDuration, false};
    }
    return {PhoenixPop - PhoenixTele, PhoenixPop, PhoenixPop, t, PhoenixMax, false};
}

Vec3 flash_agent_point(std::string_view agent, Vec3 origin, Vec3 target, Vec3 normal, double swing,
                       const Vec3* rebound, double t)
{
    if (agent == "kayo") return kayo_arc(origin, target, t);
    if (agent == "reyna") return nI(origin, target, t);
    if (agent == "breach") return iI(origin, target, t);
    if (agent == "skye") return Cm(origin, target, swing, t);
    if (agent == "yoru") return bf(origin, target, normal, t, rebound);
    return target;
}

Vec3 flash_agent_point(const DrillFlashThrow& n, double t)
{
    return flash_agent_point(n.agent, n.origin, n.target, n.normal, n.swing, n.hasRebound ? &n.rebound : nullptr, t);
}

FlashViewAngles flash_view_angles(Vec3 eye, double yaw, double pitch, Vec3 source)
{
    const auto a = flash_angles(eye, yaw, pitch, source);
    return {a.yawDeg, a.pitchDeg, a.angleDeg, a.distance};
}

// $5
FlashBlindAgent flash_blind_agent(std::string_view n, Vec3 eye, double yaw, double pitch, Vec3 source, bool blocked,
                                  double maxBlind)
{
    const auto a = flash_angles(eye, yaw, pitch, source);
    const double f = Ef_WS(a.distance), A = wa(qS(), a.pitchDeg), h = wa(YS(), a.yawDeg), d = f * A * h;
    const auto m = [&](std::string_view g) { return FlashBlindAgent{0, a.yawDeg, a.pitchDeg, a.angleDeg, d, g}; };
    if (blocked) return m("occluded");
    if (n == "skye") {
        if (a.yawDeg > Tn.maxYawDeg || a.pitchDeg > Tn.maxPitchDeg || a.distance > Tn.radius) return m("turned-away");
    } else if (a.angleDeg > 120) {
        return m("turned-away");
    }
    double zero = -1; // XS[n]: undefined for Reyna and Phoenix, so never below it
    if (n == "kayo") zero = Yi.zeroThreshold;
    else if (n == "breach") zero = Ea.zeroThreshold;
    else if (n == "skye") zero = Tn.zeroThreshold;
    else if (n == "yoru") zero = Zt.zeroThreshold;
    else if (n == "vyse") zero = .05;
    if (zero >= 0 && d < zero) return m("below-threshold");
    return {maxBlind * d, a.yawDeg, a.pitchDeg, a.angleDeg, d, {}};
}

// e8
bool reyna_in_view(Vec3 eye, double yaw, double pitch, Vec3 source)
{
    const auto a = flash_angles(eye, yaw, pitch, source);
    return a.yawDeg <= Ui.maxYawDeg && a.pitchDeg <= Ui.maxPitchDeg && a.distance <= Ui.range;
}

} // namespace av::sim
