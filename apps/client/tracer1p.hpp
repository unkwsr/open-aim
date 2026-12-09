#pragma once
// tracer1p-v1: VALORANT's first-person bullet tracer (Original tracers), ported from
// openVaim app/site/next/js/OkAdunfX.js: y1 (beam cross profile, an sRGB gray strip),
// v1.tracer1p (lifetime .6 s, color (15, 3, .3) to (1, 1, 1), half width .02 m),
// qc (200 m/s, .1 s after impact), L1 (beam shader) and Fr ueFilmic (the tone pass).

#include <glm/vec3.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace tracer1p {

inline constexpr std::array<std::uint8_t, 256> profile{
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 2, 5, 5, 8, 8,
    10, 10, 13, 15, 16, 18, 18, 21, 24, 24, 27, 30, 33, 33, 35, 36,
    41, 41, 43, 46, 49, 49, 51, 54, 57, 60, 60, 63, 66, 68, 71, 74,
    76, 78, 81, 82, 87, 87, 93, 93, 99, 99, 101, 104, 107, 109, 112, 115,
    116, 120, 121, 124, 128, 128, 134, 134, 140, 140, 142, 145, 148, 150, 153, 156,
    159, 162, 165, 165, 170, 170, 175, 175, 181, 181, 183, 186, 189, 192, 195, 197,
    198, 200, 203, 206, 206, 208, 211, 214, 216, 218, 219, 222, 225, 225, 228, 231,
    231, 233, 236, 236, 239, 239, 241, 244, 244, 247, 247, 247, 249, 252, 252, 255,
    255, 255, 252, 252, 249, 249, 247, 247, 244, 244, 241, 239, 239, 236, 236, 233,
    231, 231, 228, 225, 222, 222, 219, 218, 214, 214, 211, 208, 206, 206, 203, 200,
    198, 195, 195, 192, 189, 186, 183, 181, 179, 176, 173, 173, 168, 167, 162, 162,
    156, 156, 153, 150, 148, 145, 142, 140, 138, 134, 133, 130, 126, 126, 120, 120,
    115, 114, 112, 109, 107, 104, 101, 99, 96, 93, 90, 90, 84, 84, 79, 79,
    74, 74, 71, 68, 66, 63, 60, 58, 57, 54, 51, 49, 48, 46, 43, 41,
    38, 35, 35, 33, 30, 30, 27, 24, 24, 21, 18, 18, 16, 16, 13, 10,
    9, 8, 8, 7, 5, 2, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

inline constexpr double half_width = .02;
inline constexpr double lifetime = .6;
inline constexpr double post_impact_life = .1;
inline constexpr double speed = 200;

inline glm::dvec3 mul(const glm::dvec3& r0, const glm::dvec3& r1, const glm::dvec3& r2,
                      const glm::dvec3& v)
{
    return {glm::dot(r0, v), glm::dot(r1, v), glm::dot(r2, v)};
}

// Fr ueFilmic: Unreal's filmic tone curve on linear color, returns linear display color.
inline glm::dvec3 ue_filmic(glm::dvec3 lin)
{
    const glm::dvec3 Y{0.2722287, 0.6740818, 0.0536895};
    glm::dvec3 ap1 = mul({0.6131915, 0.3395121, 0.0473663}, {0.0702069, 0.9163358, 0.0134500},
                         {0.0206189, 0.1095673, 0.8696067}, glm::max(lin, glm::dvec3(0)));
    const double luma = glm::dot(ap1, Y);
    const glm::dvec3 chroma = ap1 / std::max(luma, 1e-6);
    const double cd = glm::dot(chroma - 1.0, chroma - 1.0);
    const double amt = (1 - std::exp2(-4 * cd)) * (1 - std::exp2(-4 * luma * luma));
    ap1 = glm::mix(ap1, mul({1.3704127, -0.3292913, -0.0636828}, {-0.0834342, 1.0970910, -0.0108616},
                            {-0.0257933, -0.0986256, 1.2036943}, ap1), amt);
    ap1 = glm::mix(ap1, mul({0.9386394, 0.0, 0.0613606}, {0.0, 0.8307941, 0.1692059},
                            {0.0, 0.0, 1.0}, ap1), 0.6);
    glm::dvec3 ap0 = mul({0.6954522, 0.1406787, 0.1638691}, {0.0447946, 0.8596711, 0.0955343},
                         {-0.0055259, 0.0040252, 1.0015007}, ap1);
    const double mn = std::min({ap0.x, ap0.y, ap0.z});
    const double mx = std::max({ap0.x, ap0.y, ap0.z});
    const double sat = (std::max(mx, 1e-10) - std::max(mn, 1e-10)) / std::max(mx, 1e-2);
    const double chr = std::sqrt(std::max(ap0.z * (ap0.z - ap0.y) + ap0.y * (ap0.y - ap0.x) +
                                          ap0.x * (ap0.x - ap0.z), 0.0));
    const double yc = (ap0.x + ap0.y + ap0.z + 1.75 * chr) / 3;
    const double sx = (sat - 0.4) / 0.2;
    const double tt = std::max(1 - std::abs(0.5 * sx), 0.0);
    const double sgn = sx > 0 ? 1.0 : sx < 0 ? -1.0 : 0.0;
    const double s = 0.5 * (1 + sgn * (1 - tt * tt));
    const double gain = 0.05 * s;
    const double glow = yc <= 0.0533333 ? gain : (yc >= 0.16 ? 0.0 : gain * (0.08 / yc - 0.5));
    ap0 *= 1 + glow;
    double hue = (ap0.x == ap0.y && ap0.y == ap0.z) ? 0.0
        : std::atan2(1.7320508 * (ap0.y - ap0.z), 2 * ap0.x - ap0.y - ap0.z) * 180 / 3.14159265358979;
    if (hue < 0) hue += 360;
    const double ch = hue > 180 ? hue - 360 : hue;
    double hw = std::clamp(1 - std::abs(2 * ch / 135), 0.0, 1.0);
    hw = hw * hw * (3 - 2 * hw);
    hw *= hw;
    ap0.x += hw * s * (0.03 - ap0.x) * (1 - 0.82);
    glm::dvec3 w = glm::max(mul({1.4514393, -0.2365107, -0.2149286}, {-0.0765538, 1.1762297, -0.0996759},
                                {0.0083161, -0.0060324, 0.9977163}, ap0), glm::dvec3(0));
    w = glm::mix(glm::dvec3(glm::dot(w, Y)), w, 0.96);
    constexpr double FS = 0.88, TS = 0.45, SS = 0.78, TM = -0.3902772, SM = 0.9016409,
                     HM = -0.6061863, WC = 0.04;
    glm::dvec3 tone;
    for (int i = 0; i < 3; ++i) {
        const double L = std::log2(std::max(w[i], 1e-10)) * 0.30103;
        const double st = FS * (L + SM);
        double toe = 2 * TS / (1 + std::exp((-2 * FS / TS) * (L - TM)));
        double sh = (1 + WC) - 2 * SS / (1 + std::exp((2 * FS / SS) * (L - HM)));
        toe = L < TM ? toe : st;
        sh = L > HM ? sh : st;
        double t = 1 - std::clamp((L - TM) / (HM - TM), 0.0, 1.0);
        t = (3 - 2 * t) * t * t;
        tone[i] = toe + (sh - toe) * t;
    }
    tone = glm::max(glm::mix(glm::dvec3(glm::dot(tone, Y)), tone, 0.93), glm::dvec3(0));
    ap1 = glm::mix(tone, mul({1.0653749, 0.0000014, -0.0653710}, {-0.0000003, 1.2036635, -0.2036677},
                             {0.0, 0.0, 0.9999996}, tone), 0.6);
    return glm::max(mul({1.7050515, -0.6217907, -0.0832584}, {-0.1302571, 1.1408029, -0.0105485},
                        {-0.0240033, -0.1289688, 1.1529717}, ap1), glm::dvec3(0));
}

inline double to_srgb(double c)
{
    return c < 0.0031308 ? c * 12.92 : 1.055 * std::pow(std::max(c, 0.0), 1 / 2.4) - 0.055;
}

inline double srgb_to_linear(double c)
{
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

// L1 sampled at (u along the beam from its tail, v across it): the beam's premultiplied
// HDR color and alpha before the tone pass.
inline double cross_profile(double v)
{
    const double x = std::clamp(v, 0.0, 1.0) * (profile.size() - 1);
    const auto i = static_cast<std::size_t>(x);
    const auto j = std::min(i + 1, profile.size() - 1);
    const double g = profile[i] + (profile[j] - profile[i]) * (x - i);
    return srgb_to_linear(g / 255);
}

} // namespace tracer1p
