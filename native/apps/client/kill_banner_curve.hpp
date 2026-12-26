#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

// UMG (FRichCurve) keyframe curves as stored in data/ui/killbanner-umg.json and killbanner-wings:
// [time, value, "constant" | "linear" | "cubic", [arriveTangent, leaveTangent]], times in
// seconds and tangents in value per second. Pure math, no D3D, shared by the kill banner and
// its wings so the tests can run it.
namespace aimval::kill_banner_curve {

enum class Interp { constant, linear, cubic };

struct Key {
    double time{};
    float value{};
    Interp interp{Interp::cubic};
    float arrive{}; // tangent into this key, value per second
    float leave{};  // tangent out of this key, value per second
};
using Curve = std::vector<Key>;

// FRichCurve::Eval with constant extrapolation: the segment takes the interp mode of its first
// key; cubic segments are Hermite splines over the keys' tangents (zero tangents ease in and out).
[[nodiscard]] inline float evaluate(const Curve& curve, double time, float fallback)
{
    if (curve.empty()) {
        return fallback;
    }
    if (!std::isfinite(time) || time <= curve.front().time) {
        return curve.front().value;
    }
    if (time >= curve.back().time) {
        return curve.back().value;
    }
    const auto next = std::upper_bound(curve.begin(), curve.end(), time,
                                       [](double t, const Key& key) { return t < key.time; });
    const auto& b = *next;
    const auto& a = *(next - 1);
    const double span = b.time - a.time;
    if (span <= 0. || a.interp == Interp::constant) {
        return a.value;
    }
    const double t = (time - a.time) / span;
    if (a.interp == Interp::linear) {
        return static_cast<float>(a.value + (b.value - a.value) * t);
    }
    const double t2 = t * t, t3 = t2 * t;
    const double h00 = 2. * t3 - 3. * t2 + 1., h10 = t3 - 2. * t2 + t;
    const double h01 = -2. * t3 + 3. * t2, h11 = t3 - t2;
    return static_cast<float>(h00 * a.value + h10 * span * a.leave + h01 * b.value +
                              h11 * span * b.arrive);
}

// One channel ("FloatCurve", "Scale[1]", ...) of an exported track. Malformed keys are skipped;
// nullopt when nothing usable is left.
[[nodiscard]] inline std::optional<Curve> parse(const nlohmann::json& channels, const char* key)
{
    if (!channels.is_object()) {
        return std::nullopt;
    }
    const auto it = channels.find(key);
    if (it == channels.end() || !it->is_array()) {
        return std::nullopt;
    }
    Curve out;
    for (const auto& item : *it) {
        if (!item.is_array() || item.size() < 2 || !item[0].is_number() || !item[1].is_number()) {
            continue;
        }
        Key k{item[0].get<double>(), item[1].get<float>(), Interp::cubic};
        if (item.size() >= 3 && item[2].is_string()) {
            const auto mode = item[2].get<std::string>();
            k.interp = mode == "constant" ? Interp::constant
                : mode == "linear"        ? Interp::linear
                                          : Interp::cubic;
        }
        if (item.size() >= 4 && item[3].is_array() && item[3].size() >= 2 &&
            item[3][0].is_number() && item[3][1].is_number()) {
            k.arrive = item[3][0].get<float>();
            k.leave = item[3][1].get<float>();
        }
        if (std::isfinite(k.time) && std::isfinite(k.value) && std::isfinite(k.arrive) &&
            std::isfinite(k.leave)) {
            out.push_back(k);
        }
    }
    if (out.empty()) {
        return std::nullopt;
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const Key& a, const Key& b) { return a.time < b.time; });
    return out;
}

} // namespace aimval::kill_banner_curve
