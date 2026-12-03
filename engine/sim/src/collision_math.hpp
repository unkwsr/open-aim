#pragma once

#include "av/sim/collision.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace av::sim::collision_math {

inline double dot(Vec3 a, Vec3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline Vec3 cross(Vec3 a, Vec3 b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline double square_length(Vec3 v)
{
    return dot(v, v);
}

inline bool finite(Vec3 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4104-4172) @f74986c
inline Vec3 closest_on_triangle(Vec3 point, Vec3 a, Vec3 b, Vec3 c)
{
    const Vec3 ab = b - a;
    const Vec3 ac = c - a;
    const Vec3 ap = point - a;
    const double d1 = dot(ab, ap);
    const double d2 = dot(ac, ap);
    if (d1 <= 0 && d2 <= 0) {
        return a;
    }
    const Vec3 bp = point - b;
    const double d3 = dot(ab, bp);
    const double d4 = dot(ac, bp);
    if (d3 >= 0 && d4 <= d3) {
        return b;
    }
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0 && d1 >= 0 && d3 <= 0) {
        return a + ab * (d1 / (d1 - d3));
    }
    const Vec3 cp = point - c;
    const double d5 = dot(ab, cp);
    const double d6 = dot(ac, cp);
    if (d6 >= 0 && d5 <= d6) {
        return c;
    }
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0 && d2 >= 0 && d6 <= 0) {
        return a + ac * (d2 / (d2 - d6));
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) {
        return b + (c - b) * ((d4 - d3) / (d4 - d3 + (d5 - d6)));
    }
    const double inverse = 1.0 / (va + vb + vc);
    return a + ab * (vb * inverse) + ac * (vc * inverse);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4173-4207) @f74986c
inline std::array<double, 2> closest_segment_parameters(Vec3 a, Vec3 ab, Vec3 c, Vec3 cd)
{
    const Vec3 ac = a - c;
    const double ab2 = dot(ab, ab);
    const double cd2 = dot(cd, cd);
    const double acrossCd = dot(cd, ac);
    constexpr double tinySegment = 1e-12;
    const auto unit = [](double value) { return std::clamp(value, 0.0, 1.0); };
    if (ab2 <= tinySegment) {
        return {0, cd2 <= tinySegment ? 0 : unit(acrossCd / cd2)};
    }
    const double acrossAb = dot(ab, ac);
    if (cd2 <= tinySegment) {
        return {unit(-acrossAb / ab2), 0};
    }
    const double along = dot(ab, cd);
    const double determinant = ab2 * cd2 - along * along;
    const double t = determinant != 0
        ? unit((along * acrossCd - acrossAb * cd2) / determinant) : 0;
    const double u = (along * t + acrossCd) / cd2;
    if (u < 0) {
        return {unit(-acrossAb / ab2), 0};
    }
    if (u > 1) {
        return {unit((along - acrossAb) / ab2), 1};
    }
    return {t, u};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3736-3766, 42225-42260) @f74986c
inline double ray_triangle(Vec3 origin, Vec3 direction, const Triangle& tri, double epsilon)
{
    const Vec3 a(tri[0]);
    const Vec3 ab = Vec3(tri[1]) - a;
    const Vec3 ac = Vec3(tri[2]) - a;
    const Vec3 p = cross(direction, ac);
    const double determinant = dot(ab, p);
    if (determinant > -epsilon && determinant < epsilon) {
        return -1;
    }
    const double inverse = 1 / determinant;
    const Vec3 offset = origin - a;
    const double u = dot(offset, p) * inverse;
    if (u < 0 || u > 1) {
        return -1;
    }
    const Vec3 q = cross(offset, ab);
    const double v = dot(direction, q) * inverse;
    if (v < 0 || u + v > 1) {
        return -1;
    }
    return dot(ac, q) * inverse;
}

struct Separation {
    Vec3 trianglePoint{};
    Vec3 segmentPoint{};
    double squared = std::numeric_limits<double>::infinity();
};

// port: app/site/next/js/BiMsX6Xn.js (beautified 4208-4305) @f74986c
inline Separation closest_segment_triangle(Vec3 bottom, Vec3 top, const Triangle& tri)
{
    const Vec3 segment = top - bottom;
    const double distance = ray_triangle(bottom, segment, tri, 1e-14);
    if (distance >= 0 && distance <= 1) {
        const Vec3 point = bottom + segment * distance;
        return {point, point, 0};
    }
    const Vec3 a(tri[0]);
    const Vec3 b(tri[1]);
    const Vec3 c(tri[2]);
    Separation closest;
    const auto consider = [&](Vec3 surface, Vec3 capsule) {
        const double squared = square_length(capsule - surface);
        if (squared < closest.squared) {
            closest = {surface, capsule, squared};
        }
    };
    consider(closest_on_triangle(bottom, a, b, c), bottom);
    consider(closest_on_triangle(top, a, b, c), top);
    for (std::size_t edge = 0; edge < 3; ++edge) {
        const Vec3 first(tri[edge]);
        const Vec3 line = Vec3(tri[(edge + 1) % 3]) - first;
        const auto [s, t] = closest_segment_parameters(bottom, segment, first, line);
        consider(first + line * t, bottom + segment * s);
    }
    return closest;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4320-4346) @f74986c
inline bool outside_plane(Vec3 bottom, Vec3 top, double radius, Vec3 a, Vec3 normal)
{
    const double normalSquared = square_length(normal);
    if (!(normalSquared > 1e-24)) {
        return false;
    }
    const double b = dot(normal, bottom - a);
    const double t = dot(normal, top - a);
    if (b > 0 ? !(t > 0) : !(b < 0 && t < 0)) {
        return false;
    }
    const double reach = radius + 1e-6;
    const double bound = reach * reach * normalSquared;
    return b * b > bound && t * t > bound;
}

}
