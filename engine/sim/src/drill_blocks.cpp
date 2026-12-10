#include "drill_runtime.hpp"

#include <algorithm>
#include <cmath>

namespace av::sim {

// port: app/site/next/js/D_iGclxB.js (mt and its helpers) @f74986c
//
// The shipped corpus only needed boxes and planes. Creator drills add every
// Build tray shape (app/studio/drill.js gameBlock @f74986c). Upstream's mt()
// expands each shape into collision parts: rooms are six walls, openings and
// arches are cut boxes, pillars are 16-sided cylinders and stairs are steps.
std::vector<Triangle> drill_blocks(const SceneDoc& doc, bool projectiles)
{
    constexpr double pi = 3.14159265358979323846;
    std::vector<Triangle> triangles;
    for (const auto& block : doc.blocks) {
        if (!(projectiles ? block.stops_bullets() : block.collidable)) {
            continue;
        }
        // iso-duel-v3 (CnrSARj_.js SI): pawnCollidable false blocks stop bullets but not the player
        // (Kill Contract covers).
        if (!projectiles) {
            if (const auto it = block.extras.find("pawnCollidable");
                it != block.extras.end() && it->is_boolean() && !it->get<bool>()) {
                continue;
            }
        }
        const Vec3 position = drill_detail::point(block.position);
        const Vec3 half = drill_detail::point(block.size) / 2.0;
        const double sine = std::sin(block.rotationY);
        const double cosine = std::cos(block.rotationY);
        const auto vertex = [&](Vec3 p) -> glm::vec3 {
            return position + Vec3(p.x * cosine + p.z * sine, p.y, p.z * cosine - p.x * sine);
        };
        const auto face = [&](Vec3 first, Vec3 second, Vec3 third, Vec3 fourth) {
            triangles.push_back({vertex(first), vertex(second), vertex(third)});
            triangles.push_back({vertex(first), vertex(third), vertex(fourth)});
        };
        const auto box = [&](Vec3 center, Vec3 extent) {
            if (extent.x <= 0 || extent.y <= 0 || extent.z <= 0) {
                return;
            }
            const double a = center.x - extent.x, b = center.x + extent.x;
            const double c = center.y - extent.y, d = center.y + extent.y;
            const double e = center.z - extent.z, f = center.z + extent.z;
            face({b,c,e}, {b,d,e}, {b,d,f}, {b,c,f});
            face({a,c,e}, {a,c,f}, {a,d,f}, {a,d,e});
            face({a,d,e}, {a,d,f}, {b,d,f}, {b,d,e});
            face({a,c,e}, {b,c,e}, {b,c,f}, {a,c,f});
            face({a,c,f}, {b,c,f}, {b,d,f}, {a,d,f});
            face({a,c,e}, {a,d,e}, {b,d,e}, {b,c,e});
        };
        const auto part = [&](Vec3 center, Vec3 extent) {
            if (extent.x > 1e-9 && extent.y > 1e-9 && extent.z > 1e-9) {
                box(center, extent);
            }
        };
        // 16-sided prism, the collision of upstream's cylinder part. Radius is
        // min(size.x, size.z) / 2 (mt: e = Math.min(s.x, s.z)).
        const auto cylinder = [&](double radius, double half_height) {
            constexpr int segments = 16;
            for (int i = 0; i < segments; ++i) {
                const double a = 2.0 * pi * static_cast<double>(i) / segments;
                const double b = 2.0 * pi * static_cast<double>(i + 1) / segments;
                const Vec3 low_a{radius * std::cos(a), -half_height, radius * std::sin(a)};
                const Vec3 low_b{radius * std::cos(b), -half_height, radius * std::sin(b)};
                const Vec3 high_a{low_a.x, half_height, low_a.z};
                const Vec3 high_b{low_b.x, half_height, low_b.z};
                face(low_a, low_b, high_b, high_a);
                triangles.push_back({vertex({0, half_height, 0}), vertex(high_a), vertex(high_b)});
                triangles.push_back({vertex({0, -half_height, 0}), vertex(low_b), vertex(low_a)});
            }
        };
        switch (block.shape) {
        case BlockShape::box:
            box({0, 0, 0}, half);
            break;
        case BlockShape::cylinder:
            cylinder(std::min(half.x, half.z), half.y);
            break;
        case BlockShape::arch: {
            const BlockHole hole = block.hole.value_or(BlockHole{half.x, half.y, 0, 0});
            const double f = std::max(-half.x, hole.offsetX - hole.width / 2.0);
            const double p = std::min(half.x, hole.offsetX + hole.width / 2.0);
            const double low = std::max(-half.y, hole.offsetY - hole.height / 2.0);
            const double high = std::min(half.y, hole.offsetY + hole.height / 2.0);
            if (p <= f || high <= low) {
                box({0, 0, 0}, half);
                break;
            }
            part({(-half.x + f) / 2.0, 0, 0}, {(f + half.x) / 2.0, half.y, half.z});
            part({(p + half.x) / 2.0, 0, 0}, {(half.x - p) / 2.0, half.y, half.z});
            part({(f + p) / 2.0, (-half.y + low) / 2.0, 0},
                {(p - f) / 2.0, (low + half.y) / 2.0, half.z});
            part({(f + p) / 2.0, (high + half.y) / 2.0, 0},
                {(p - f) / 2.0, (half.y - high) / 2.0, half.z});
            // The rounded top of the doorway: stepped boxes from the spring line
            // to the crown (mt: ut / lt / ht). A missing arch rise is half the
            // hole width clipped to the block (mt: lt, Math.min(hole.width,
            // size.x) / 2).
            const double rise = std::max(0.0,
                std::min(block.archRise.value_or(
                             std::min(hole.width, half.x * 2.0) / 2.0),
                    high - low));
            const double spring = high - rise;
            const double radius = (p - f) / 2.0;
            const double middle = (f + p) / 2.0;
            const int steps = static_cast<int>(std::clamp<std::int64_t>(
                block.steps.value_or(12), 1, 64));
            for (int i = 0; i < steps; ++i) {
                const double a = pi * static_cast<double>(i) / steps;
                const double b = pi * static_cast<double>(i + 1) / steps;
                const double x0 = middle - radius * std::cos(a);
                const double x1 = middle - radius * std::cos(b);
                const double angle = std::abs(a - pi / 2.0) <= std::abs(b - pi / 2.0) ? a : b;
                part({(std::min(x0, x1) + std::max(x0, x1)) / 2.0,
                         (spring + rise * std::sin(angle) + high) / 2.0, 0},
                    {(std::max(x0, x1) - std::min(x0, x1)) / 2.0,
                        (high - (spring + rise * std::sin(angle))) / 2.0, half.z});
            }
            break;
        }
        case BlockShape::plane: {
            auto flat = half;
            flat.y = std::max(flat.y, 0.025);
            box({0, -flat.y, 0}, flat);
            break;
        }
        case BlockShape::opening: {
            // studio-window-default: a missing hole is half the block, not the
            // whole face (mt: R = size / 2).
            const BlockHole hole = block.hole.value_or(BlockHole{half.x, half.y, 0, 0});
            const double f = std::max(-half.x, hole.offsetX - hole.width / 2.0);
            const double p = std::min(half.x, hole.offsetX + hole.width / 2.0);
            const double low = std::max(-half.y, hole.offsetY - hole.height / 2.0);
            const double high = std::min(half.y, hole.offsetY + hole.height / 2.0);
            if (p <= f || high <= low) {
                box({0, 0, 0}, half);
                break;
            }
            part({(-half.x + f) / 2.0, 0, 0}, {(f + half.x) / 2.0, half.y, half.z});
            part({(p + half.x) / 2.0, 0, 0}, {(half.x - p) / 2.0, half.y, half.z});
            part({(f + p) / 2.0, (-half.y + low) / 2.0, 0},
                {(p - f) / 2.0, (low + half.y) / 2.0, half.z});
            part({(f + p) / 2.0, (high + half.y) / 2.0, 0},
                {(p - f) / 2.0, (half.y - high) / 2.0, half.z});
            break;
        }
        case BlockShape::hollow: {
            // dt: all six walls, thickness clamped to min(x, z) / 2.5.
            const double t = std::max(0.02,
                std::min(block.thickness.value_or(0.3), std::min(half.x * 2.0, half.z * 2.0) / 2.5));
            const auto open = [&](std::string_view face_name) {
                return std::find(block.openFaces.begin(), block.openFaces.end(), face_name)
                    != block.openFaces.end();
            };
            if (!open("nz")) {
                part({0, 0, -half.z + t / 2.0}, {half.x, half.y, t / 2.0});
            }
            if (!open("pz")) {
                part({0, 0, half.z - t / 2.0}, {half.x, half.y, t / 2.0});
            }
            if (!open("nx")) {
                part({-half.x + t / 2.0, 0, 0}, {t / 2.0, half.y, half.z - t});
            }
            if (!open("px")) {
                part({half.x - t / 2.0, 0, 0}, {t / 2.0, half.y, half.z - t});
            }
            if (!open("ny")) {
                part({0, -half.y + t / 2.0, 0}, {half.x - t, t / 2.0, half.z - t});
            }
            if (!open("py")) {
                part({0, half.y - t / 2.0, 0}, {half.x - t, t / 2.0, half.z - t});
            }
            break;
        }
        case BlockShape::stairs: {
            // mt: X(t) = max(1, min(64, round(steps ?? 8))).
            const int steps = static_cast<int>(
                std::clamp<std::int64_t>(block.steps.value_or(8), 1, 64));
            const double depth = half.z * 2.0 / steps;
            for (int i = 0; i < steps; ++i) {
                const double top = -half.y + (half.y * 2.0) * static_cast<double>(i + 1) / steps;
                const double z = -half.z + depth * (static_cast<double>(i) + 0.5);
                box({0, (-half.y + top) / 2.0, z}, {half.x, (top + half.y) / 2.0, depth / 2.0});
            }
            break;
        }
        case BlockShape::ramp: {
            const double a = -half.x, b = half.x;
            const double c = -half.y, d = half.y;
            const double e = -half.z, f = half.z;
            // Bottom, front and both sides, then the sloped top.
            face({a,c,e}, {a,c,f}, {b,c,f}, {b,c,e});
            face({a,c,f}, {b,c,f}, {b,d,f}, {a,d,f});
            triangles.push_back({vertex({a,c,e}), vertex({a,d,f}), vertex({a,c,f})});
            triangles.push_back({vertex({b,c,e}), vertex({b,c,f}), vertex({b,d,f})});
            face({a,c,e}, {b,c,e}, {b,d,f}, {a,d,f});
            break;
        }
        }
    }
    return triangles;
}

} // namespace av::sim
