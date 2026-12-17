#pragma once

#include <array>
#include <cmath>
#include <numbers>

namespace av::sim::movement_math {

inline constexpr double pi = std::numbers::pi;
inline constexpr double radians_per_degree = pi / 180.0;

// Use the same range reduction and polynomial on both targets. Quadrant reduction
// bounds the remaining angle to [-pi/4, pi/4], where the series is near double precision.
inline std::array<double, 2> sin_cos(double radians)
{
    constexpr double quarterTurn = pi / 2;
    constexpr double quarterTurnTail = 6.123233995736766e-17;
    const double bounded = std::remainder(radians, 2 * pi);
    const auto quadrant = static_cast<int>(std::floor(bounded / quarterTurn + 0.5));
    const double x = (bounded - quadrant * quarterTurn) - quadrant * quarterTurnTail;
    const double z = x * x;
    constexpr std::array sineCoefficients{
        -1.0 / 1307674368000, 1.0 / 6227020800, -1.0 / 39916800, 1.0 / 362880,
        -1.0 / 5040, 1.0 / 120, -1.0 / 6
    };
    constexpr std::array cosineCoefficients{
        1.0 / 20922789888000, -1.0 / 87178291200, 1.0 / 479001600, -1.0 / 3628800,
        1.0 / 40320, -1.0 / 720, 1.0 / 24, -1.0 / 2
    };
    const auto polynomial = [z](const auto& coefficients) {
        double value = 0;
        for (const double coefficient : coefficients) {
            value = coefficient + z * value;
        }
        return value;
    };
    const double sin = x + x * z * polynomial(sineCoefficients);
    const double cos = 1 + z * polynomial(cosineCoefficients);
    constexpr std::array<std::array<int, 2>, 5> signs{{
        {-1, -1}, {-1, 1}, {1, 1}, {1, -1}, {-1, -1}
    }};
    const auto [s, c] = signs[quadrant + 2];
    if (quadrant % 2 != 0) {
        return {s * cos, c * sin};
    }
    return {s * sin, c * cos};
}

inline double length(double x, double z)
{
    return std::sqrt(x * x + z * z);
}

inline double mix(double from, double to, double fraction)
{
    return from + (to - from) * fraction;
}

}
