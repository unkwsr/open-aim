#include "weapon_model.hpp"
#include "collision_math.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace av::sim {
namespace {

constexpr double radians = std::numbers::pi / 180;

// port: app/site/next/js/BiMsX6Xn.js (beautified 6017-6041) @f74986c
double fraction(const WeaponInterpolation& value)
{
    return value.duration > 0 ? 1 - value.remaining / value.duration : 1;
}

void interpolate_to(WeaponInterpolation& value, double target, double seconds, WeaponEase ease)
{
    value = {weapon_interpolation(value), target, seconds, seconds, ease};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6087-6098) @f74986c
void spray_target(SprayState& state, const FireModel& model, double target, double duration)
{
    const bool increasing = target > weapon_interpolation(state.progress);
    if (increasing) {
        target += state.bank;
    }
    const auto ease = increasing ? model.increase : model.recover;
    interpolate_to(state.progress, target, duration, ease);
    interpolate_to(state.spread, sample_weapon_curve(model.spread.curve, target), duration, ease);
    interpolate_to(state.pitch, sample_weapon_curve(model.pitch.curve, target), duration, ease);
    interpolate_to(state.yaw, sample_weapon_curve(model.yaw.curve, target), duration, ease);
}

double advance_interpolations(SprayState& state, double seconds)
{
    const double used = std::min(seconds, state.progress.remaining);
    state.progress.remaining -= used;
    for (auto* value : {&state.spread, &state.pitch, &state.yaw, &state.switchChance}) {
        value->remaining = std::max(0.0, value->remaining - used);
    }
    return used;
}

double recoil_scale(const SprayChannel& channel, unsigned stance, bool ads)
{
    return channel.state[stance] * (ads ? channel.adsMult[stance] : 1)
        + (ads ? channel.adsAdd[stance] : 0);
}

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 46813-46835),
// CnrSARj_.js (beautified 1949-1960) @f74986c
ShotRandom::ShotRandom(std::uint32_t roundSeed)
    : state_(((roundSeed ^ 48879u) * 2654435761u) ^ (48879u << 16))
{
}

double ShotRandom::next()
{
    state_ += 1831565813u;
    auto value = state_;
    value = (value ^ (value >> 15)) * (value | 1u);
    value ^= value + (value ^ (value >> 7)) * (value | 61u);
    return static_cast<double>(value ^ (value >> 14)) / 4294967296.0;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 5983-6009) @f74986c
double sample_weapon_curve(const WeaponCurve& curve, double time)
{
    if (curve.empty()) {
        return 0;
    }
    if (time <= curve.front().time) {
        return curve.front().value;
    }
    if (time >= curve.back().time) {
        return curve.back().value;
    }
    const auto next = std::upper_bound(curve.begin(), curve.end(), time,
        [](double t, const WeaponKey& key) { return t < key.time; });
    const auto& first = *(next - 1);
    const auto& last = *next;
    const double width = last.time - first.time;
    const double t = width > 0 ? (time - first.time) / width : 0;
    if (first.mode == CurveInterpolation::linear) {
        return first.value + (last.value - first.value) * t;
    }
    if (first.mode == CurveInterpolation::cubic) {
        const double a = first.value + first.leave * width / 3;
        const double b = last.value - last.arrive * width / 3;
        const double s = 1 - t;
        return s * s * s * first.value + 3 * s * s * t * a
            + 3 * s * t * t * b + t * t * t * last.value;
    }
    return first.value;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6017-6035) @f74986c
double weapon_interpolation(const WeaponInterpolation& value)
{
    const double t = fraction(value);
    const double delta = value.target - value.start;
    switch (value.ease) {
    case WeaponEase::linear:
        return value.start + delta * t;
    case WeaponEase::quadraticIn:
        return value.start + delta * t * t;
    case WeaponEase::quadraticOut:
        return value.start + delta * (1 - (1 - t) * (1 - t));
    case WeaponEase::quadraticInOut: {
        const double twice = t + t;
        const double weight = t < 0.5 ? twice * twice * 0.5
            : (2 - (2 - twice) * (2 - twice)) * 0.5;
        return value.start + delta * weight;
    }
    case WeaponEase::immediate:
        return value.target;
    }
    return value.target;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6053-6066) @f74986c
SprayState initial_spray(const FireModel& model)
{
    SprayState state;
    const auto set = [](double v) { return WeaponInterpolation{v, v}; };
    state.spread = set(sample_weapon_curve(model.spread.curve, 0));
    state.pitch = set(sample_weapon_curve(model.pitch.curve, 0));
    state.yaw = set(sample_weapon_curve(model.yaw.curve, 0));
    state.yawSign = set(1);
    state.pitchScale.value = recoil_scale(model.pitch, 0, false);
    state.yawScale.value = recoil_scale(model.yaw, 0, false);
    return state;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6067-6086, 6340-6353) @f74986c
void decay_weapon_value(WeaponDecay& state, const DecayModel& model, double target,
                        double progress, double now)
{
    const double elapsed = std::max(0.0, now - state.time);
    state.time = now;
    if (target < state.value) {
        const double rate = sample_weapon_curve(model.curve, progress) * state.value + model.add;
        const double ratio = state.value > 0 ? elapsed * rate / state.value : 1;
        const double decayed = ratio >= 1 ? 0
            : ratio > 0 ? state.value - ratio * state.value : state.value;
        if (decayed > target) {
            state.value = decayed;
            return;
        }
    }
    state.value = std::min(state.value + elapsed * model.increase, target);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6099-6127) @f74986c
void advance_spray(SprayState& state, const FireModel& model, unsigned stance, bool ads)
{
    state.time += tick_seconds;
    const double used = advance_interpolations(state, tick_seconds);
    if (state.progress.remaining <= 0 && model.recoveryEnabled) {
        if (state.progress.target != 0) {
            const double recovery = sample_weapon_curve(
                model.recovery, weapon_interpolation(state.progress));
            spray_target(state, model, 0, recovery);
            interpolate_to(state.switchChance, 0, recovery, model.switchRecover);
            advance_interpolations(state, tick_seconds - used);
        } else if (used > 0) {
            interpolate_to(state.yawSign, 1, 0, model.switchFlip);
        }
    }
    state.yawSign.remaining = std::max(0.0, state.yawSign.remaining - tick_seconds);
    if (state.recovery > 0) {
        state.recovery = std::max(0.0, state.recovery - tick_seconds);
        if (state.recovery == 0) {
            state.bank = 0;
        }
    }
    const double progress = weapon_interpolation(state.progress);
    decay_weapon_value(state.pitchScale, model.pitchDecay,
                       recoil_scale(model.pitch, stance, ads), progress, state.time);
    decay_weapon_value(state.yawScale, model.yawDecay,
                       recoil_scale(model.yaw, stance, ads), progress, state.time);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6170-6203) @f74986c
void begin_spray_shot(SprayState& state, const FireModel& model, unsigned stance,
                      double seconds, ShotRandom& random)
{
    if (state.recovery > 0) {
        const double t = fraction(state.progress);
        if (state.progress.target == 0 && t != 0) {
            state.bank += t * t / model.tapEfficiency;
        } else {
            state.bank = std::max(0.0, state.bank - model.tapDeduct);
        }
    }
    state.recovery = model.gunRecovery;
    const double progress = weapon_interpolation(state.progress);
    if (state.yawSign.remaining <= 0) {
        const double chance = weapon_interpolation(state.switchChance);
        if (random.next() > chance) {
            const double increment = progress >= model.protectedShots ? model.switchChance : 0;
            interpolate_to(state.switchChance, chance + increment * model.yawChanceScale[stance],
                           seconds, model.switchIncrease);
        } else {
            interpolate_to(state.yawSign, -state.yawSign.target, model.switchTime, model.switchFlip);
            interpolate_to(state.switchChance, 0, 0, model.switchRecover);
        }
    }
    spray_target(state, model, progress + 1, seconds);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 6128-6143) @f74986c
double firing_error(const SprayState& state, const FireModel& model, unsigned stance, bool ads)
{
    const double spread = ads && !model.adsSpread.empty()
        ? sample_weapon_curve(model.adsSpread, weapon_interpolation(state.progress))
        : weapon_interpolation(state.spread);
    return std::max(0.0, (spread * (ads ? model.spread.adsMult[stance] : 1)
        + (ads ? model.spread.adsAdd[stance] : 0)) * model.spread.state[stance]);
}

ViewAngles spray_recoil(const SprayState& state)
{
    // openVaim 1.5.0 recoil-mirror-v1: yaw is negated.
    return {-weapon_interpolation(state.yaw) * weapon_interpolation(state.yawSign)
                * state.yawScale.value * radians,
            weapon_interpolation(state.pitch) * state.pitchScale.value * radians};
}

// port: app/site/next/js/BiMsX6Xn.js:48 (l5) @91eb5be
ViewAngles camera_recoil(const SprayState& state, const FireModel& model, bool ads)
{
    const auto recoil = spray_recoil(state);
    double pitch = 0;
    double yaw = 0;
    if (state.progress.target != 0) {
        const double t = fraction(state.progress);
        const double p = state.pitch.target * state.pitchScale.value;
        // openVaim 1.5.0 recoil-mirror-v1: yaw is negated.
        const double y = -state.yaw.target * weapon_interpolation(state.yawSign)
            * state.yawScale.value;
        // Some profiles specify a minimum greater than the maximum (Sheriff is 8 and 6).
        pitch = (p >= 0 ? 1 : -1)
            * std::max(std::min(std::abs(p), model.pitchMaxPop), model.pitchMinPop)
            * sample_weapon_curve(model.pitchPop, t);
        yaw = (y >= 0 ? 1 : -1)
            * std::max(std::min(std::abs(y), model.yawMaxPop), model.yawMinPop)
            * sample_weapon_curve(model.yawPop, t);
    }
    const double yawFollow = ads && model.adsYawFollow ? *model.adsYawFollow : model.yawFollow;
    const double pitchFollow = ads && model.adsPitchFollow ? *model.adsPitchFollow : model.pitchFollow;
    return {recoil.yaw * yawFollow + yaw * radians,
            recoil.pitch * pitchFollow + pitch * radians};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8300-8316) @f74986c
Vec3 powered_cone(Vec3 aim, double degrees, double power, double angleSample, double radiusSample)
{
    if (degrees <= 0) {
        return aim;
    }
    using collision_math::cross;
    using collision_math::square_length;
    const double angle = angleSample * std::numbers::pi * 2;
    const double radius = std::pow(radiusSample, power) * degrees * radians;
    const Vec3 up = std::abs(aim.y) < 0.99 ? Vec3{0, 1, 0} : Vec3{1, 0, 0};
    const Vec3 sideways = cross(aim, up);
    const Vec3 right = sideways * (1 / std::sqrt(square_length(sideways)));
    const Vec3 normal = cross(aim, right);
    const double offset = std::tan(radius);
    const Vec3 aimWithError = aim + (right * (std::cos(angle) * offset)
        + normal * (std::sin(angle) * offset));
    return aimWithError * (1 / std::sqrt(square_length(aimWithError)));
}

}
