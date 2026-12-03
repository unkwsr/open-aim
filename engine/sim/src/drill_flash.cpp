#include "av/sim/drill_round.hpp"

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

// port: app/site/next/js/BiMsX6Xn.js (beautified 249877) @f74986c
bool flash_counts_as_blind(const FlashRules& rules, const DrillFlash& flash)
{
    if (flash.blocked == "destroyed" || flash.seconds <= rules.minAffectedSeconds) {
        return false;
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

} // namespace av::sim
