#include "av/sim/movement.hpp"
#include "av/core/json.hpp"
#include "movement_math.hpp"

#include <algorithm>
#include <stdexcept>

namespace av::sim {

MovementRules MovementRules::load(const std::filesystem::path& upstream,
                                  const std::filesystem::path& overrides)
{
    auto doc = read_json(upstream);
    if (!overrides.empty()) {
        const auto patch = read_json(overrides);
        if (!patch.is_object()) {
            throw std::runtime_error("Movement ruleset override must be an object");
        }
        doc.update(patch, true);
    }
    return from_json(doc);
}

MovementRules MovementRules::load_ruleset(const std::filesystem::path& rulesets,
                                          std::string_view name)
{
    if (name == "upstream") {
        return load(rulesets / "upstream.json");
    }
    if (name == "valorant") {
        return load(rulesets / "upstream.json", rulesets / "valorant.json");
    }
    throw std::invalid_argument("Unknown movement ruleset " + std::string(name));
}

MovementRules MovementRules::from_json(const nlohmann::json& doc)
{
    const auto number = [](const nlohmann::json& value, std::string_view key) {
        const double numeric = value.at(key).get<double>();
        if (!std::isfinite(numeric)) {
            throw std::runtime_error("Nonfinite movement rule " + std::string(key));
        }
        return numeric;
    };
    const auto mode = [&](const nlohmann::json& value) -> Mode {
        return {number(value, "accel"), number(value, "friction"),
                number(value, "frictionMin"), number(value, "braking"),
                number(value, "maxSpeed")};
    };
    const auto keys = [](const nlohmann::json& value) {
        std::vector<Key> result;
        for (const auto& row : value) {
            const auto type = row.at(2).get<std::string>();
            Key key{row.at(0).get<double>(), row.at(1).get<double>(), type == "Cubic",
                    row.at(3).get<double>(), row.at(4).get<double>()};
            if ((type != "Cubic" && type != "Linear") || !std::isfinite(key.time)
                || !std::isfinite(key.value) || !std::isfinite(key.arrive)
                || !std::isfinite(key.leave) || (!result.empty() && result.back().time >= key.time)) {
                throw std::runtime_error("Invalid movement curve key");
            }
            result.push_back(key);
        }
        if (result.empty()) {
            throw std::runtime_error("Empty movement curve");
        }
        return result;
    };
    const auto cosine = [](double degrees) {
        return movement_math::sin_cos(degrees * movement_math::radians_per_degree)[1];
    };

    MovementRules rules;
    rules.document_ = std::make_shared<const nlohmann::json>(doc);
    rules.base_ = mode(doc.at("base"));
    const auto& modes = doc.at("modes");
    rules.walk_ = mode(modes.at("walk"));
    rules.run_ = mode(modes.at("run"));
    rules.air_ = mode(modes.at("air"));
    rules.crouch_ = mode(modes.at("crouch"));
    rules.minFrictionWhileMoving_ = doc.value("minFrictionWhileMoving", true);
    rules.aboveMaxDecay_ = number(doc, "aboveMaxDecay");
    const auto& speeds = doc.at("weaponRunSpeeds");
    for (const auto& [id, value] : speeds.items()) {
        rules.weaponSpeeds_.emplace(id, number(speeds, id));
    }

    const auto& jump = doc.at("jump");
    const double rise = number(jump, "height");
    const double apexTime = number(jump, "duration") / 2;
    rules.launch_ = (2 * rise) / apexTime;
    rules.gravity_ = (2 * rise) / (apexTime * apexTime);
    rules.crouchHop_ = number(jump, "crouchHop");
    rules.airSpeedLimit_ = number(jump, "speedLimit");
    rules.diagonalAngleCos_ = cosine(number(jump, "angleThresholdDeg"));
    rules.counterSteerCos_ = cosine(number(jump, "counterSteerStartDeg"));
    rules.counterSteerMult_ = number(jump, "counterSteerMult");
    rules.airControl_ = number(jump, "airControl");
    rules.boostMultiplier_ = number(jump, "airBoostMult");
    rules.boostThreshold_ = number(jump, "airBoostThreshold");
    rules.diagonalAxisMin_ = number(jump, "diagonalAxisMin");
    rules.minFallForSlow_ = number(jump, "minFallForSlow");
    rules.landSlowDuration_ = number(jump, "landSlowDuration");
    rules.landIntensity_ = keys(jump.at("landSlowIntensity"));
    rules.landCurve_ = keys(jump.at("landSlowCurve"));

    if (const auto slow = doc.find("hitSlow"); slow != doc.end()) {
        for (const auto& row : *slow) {
            rules.hitSlow_.push_back({number(row, "duration"), number(row, "airDrag"),
                                      number(row, "brake"), keys(row.at("curve"))});
            if (rules.hitSlow_.back().duration <= 0) {
                throw std::runtime_error("Invalid hit slow duration");
            }
        }
    }

    const auto& crouch = doc.at("crouch");
    rules.crouchTransition_ = std::max(number(crouch, "minTransitionSeconds"),
                                       number(crouch, "transitionSeconds"));
    const auto& eye = doc.at("eye");
    rules.eyeStand_ = number(eye, "stand");
    rules.eyeCrouch_ = number(eye, "crouch");
    const auto& capsule = doc.at("capsule");
    rules.capsule_ = {number(capsule, "radius"), number(capsule, "halfHeight"),
                      number(capsule, "stepHeight"), cosine(number(capsule, "walkableSlopeDeg"))};
    const auto& look = doc.at("look");
    rules.degreesPerCount_ = number(look, "degreesPerCount");
    rules.pitchLimit_ = number(look, "pitchLimitDeg") * movement_math::radians_per_degree;

    if (rules.base_.maxSpeed <= 0 || apexTime <= 0 || rules.crouchTransition_ <= 0
        || rules.landSlowDuration_ <= 0 || rules.capsule_.radius <= 0
        || rules.capsule_.halfHeight < rules.capsule_.radius
        || rules.capsule_.stepHeight < 0 || rules.pitchLimit_ < 0) {
        throw std::runtime_error("Invalid movement ruleset dimensions or timing");
    }
    return rules;
}

double MovementRules::weapon_run_speed(std::string_view id) const
{
    const auto weapon = weaponSpeeds_.find(id);
    if (weapon == weaponSpeeds_.end()) {
        throw std::invalid_argument("Unknown weapon movement speed for " + std::string(id));
    }
    return weapon->second;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 5982-6011) @f74986c
double MovementRules::curve(std::span<const Key> keys, double time)
{
    if (time <= keys.front().time) {
        return keys.front().value;
    }
    if (time >= keys.back().time) {
        return keys.back().value;
    }
    const auto right = std::upper_bound(keys.begin(), keys.end(), time,
                                        [](double t, const Key& key) { return t < key.time; });
    const auto& b = *right;
    const auto& a = *(right - 1);
    const double span = b.time - a.time;
    const double t = (time - a.time) / span;
    if (!a.cubic) {
        return movement_math::mix(a.value, b.value, t);
    }
    const double controlA = a.value + a.leave * span / 3;
    const double controlB = b.value - b.arrive * span / 3;
    const double inverse = 1 - t;
    return inverse * inverse * inverse * a.value + 3 * inverse * inverse * t * controlA
        + 3 * inverse * t * t * controlB + t * t * t * b.value;
}

}
