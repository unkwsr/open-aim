#pragma once

#include "av/sim/weapons.hpp"

namespace av::sim {

enum class CurveInterpolation { constant, linear, cubic };

struct WeaponKey {
    double time;
    double value;
    CurveInterpolation mode;
    double arrive;
    double leave;
};

using WeaponCurve = std::vector<WeaponKey>;
using StanceValues = std::array<double, 7>;

struct SprayChannel {
    WeaponCurve curve;
    StanceValues state, adsMult, adsAdd;
};

struct DecayModel {
    WeaponCurve curve;
    double add, increase;
};

struct FireModel {
    SprayChannel spread, pitch, yaw;
    WeaponCurve adsSpread, recovery;
    StanceValues spreadPower, yawChanceScale;
    DecayModel pitchDecay, yawDecay;
    WeaponEase increase, recover, switchIncrease, switchRecover, switchFlip;
    bool recoveryEnabled;
    double switchChance, switchTime, protectedShots, gunRecovery, tapEfficiency, tapDeduct;
    WeaponCurve pitchPop, yawPop;
    double pitchFollow, yawFollow;
    std::optional<double> adsPitchFollow, adsYawFollow;
    double pitchMinPop, pitchMaxPop, yawMinPop, yawMaxPop;
};

struct MovementErrorModel {
    std::array<WeaponCurve, 7> move, tag;
    WeaponCurve land;
    DecayModel decay;
    double tagMin;
};

struct WeaponDefinition::Model {
    FireModel hip;
    std::optional<FireModel> zoom;
    MovementErrorModel move;
    std::optional<MovementErrorModel> zoomMove;
    StanceValues speedCaps;
    double walkSpeedEpsilon, walkDelay, runTrigger;
    int pellets, retries;
    int burstShots;
    double burstRate, burstRecovery;
    double altSpread, altRange, altWallOffset;
    bool classicBurst = false;
    int altPellets;
    std::array<double, 3> altDamage;
    bool knifeBurst;
};

[[nodiscard]] double sample_weapon_curve(const WeaponCurve& curve, double time);
[[nodiscard]] double weapon_interpolation(const WeaponInterpolation& value);
[[nodiscard]] SprayState initial_spray(const FireModel& model);
void decay_weapon_value(WeaponDecay& state, const DecayModel& model, double target,
                        double progress, double now);
void advance_spray(SprayState& state, const FireModel& model, unsigned stance, bool ads);
void begin_spray_shot(SprayState& state, const FireModel& model, unsigned stance,
                      double seconds, ShotRandom& random);
[[nodiscard]] double firing_error(const SprayState& state, const FireModel& model,
                                  unsigned stance, bool ads);
[[nodiscard]] ViewAngles spray_recoil(const SprayState& state);
[[nodiscard]] ViewAngles camera_recoil(const SprayState& state, const FireModel& model,
                                       bool ads = false);
[[nodiscard]] Vec3 powered_cone(Vec3 aim, double degrees, double power,
                               double angleSample, double radiusSample);

}
