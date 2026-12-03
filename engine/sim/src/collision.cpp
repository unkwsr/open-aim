#include "av/sim/collision.hpp"
#include "collision_math.hpp"

#include <limits>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace av::sim {

namespace {

using collision_math::cross;
using collision_math::dot;
using collision_math::square_length;

constexpr Vec3 up{0, 1, 0};
constexpr double separation = 1e-4;
constexpr double supportPadding = 0.01;
constexpr double stepProbeAhead = 0.05;
constexpr double stepProbeBelow = 0.02;
constexpr double stepWallNormal = 0.05;
constexpr double maxSlopeContactRadius = 0.75;
constexpr int depenetrationAttempts = 4;
constexpr int snapAttempts = 10;

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3570-3654) @f74986c
CollisionWorld::Tree::Tree(std::vector<Triangle> source) : triangles(std::move(source))
{
    if (triangles.empty()) {
        return;
    }
    if (triangles.size() > std::numeric_limits<std::uint32_t>::max() / 2) {
        throw std::invalid_argument("Collision BVH exceeds 32-bit index capacity");
    }
    order.resize(triangles.size());
    std::iota(order.begin(), order.end(), std::uint32_t{0});
    nodes.reserve(triangles.size() / 2 + 1);
    std::vector<Vec3> centroids;
    centroids.reserve(triangles.size());
    for (const auto& tri : triangles) {
        for (Vec3 point : tri) {
            if (!collision_math::finite(point)) {
                throw std::invalid_argument("Nonfinite collision triangle");
            }
        }
        centroids.push_back((Vec3(tri[0]) + Vec3(tri[1]) + Vec3(tri[2])) / 3.0);
    }
    build(0, triangles.size(), centroids);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3579-3634) @f74986c
std::size_t CollisionWorld::Tree::build(std::size_t first, std::size_t end,
                                        std::span<const Vec3> centroids)
{
    const auto& vertex = triangles[order[first]][0];
    Bounds bounds{vertex, vertex};
    for (auto i = first; i < end; ++i) {
        for (const auto& point : triangles[order[i]]) {
            for (int axis = 0; axis < 3; ++axis) {
                bounds.min[axis] = std::min(bounds.min[axis], point[axis]);
                bounds.max[axis] = std::max(bounds.max[axis], point[axis]);
            }
        }
    }
    const std::size_t index = nodes.size();
    nodes.push_back({bounds, static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(end)});
    constexpr std::size_t leafLimit = 4;
    if (end - first > leafLimit) {
        const Vec3 width = Vec3(bounds.max) - Vec3(bounds.min);
        const int axis = width.x > width.y ? (width.x > width.z ? 0 : 2)
                                          : (width.y > width.z ? 1 : 2);
        const double midpoint = (static_cast<double>(bounds.min[axis]) + bounds.max[axis]) / 2;
        auto split = first;
        auto right = end;
        while (split < right) {
            if (centroids[order[split]][axis] < midpoint) {
                ++split;
            } else {
                --right;
                std::swap(order[split], order[right]);
            }
        }
        if (split == first || split == end) {
            split = first + (end - first) / 2;
        }
        build(first, split, centroids);
        const auto rightChild = build(split, end, centroids);
        nodes[index].right = static_cast<std::uint32_t>(rightChild);
    }
    return index;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3698-3790, 4410-4479) @f74986c
template<class Visit>
bool CollisionWorld::Tree::traverse(const Visit& overlaps, auto&& visit) const
{
    if (nodes.empty()) {
        return false;
    }
    std::array<std::size_t, 128> stack;
    std::size_t size = 0;
    stack[size++] = 0;
    while (size > 0) {
        const auto i = stack[--size];
        const Node& node = nodes[i];
        if (!overlaps(node.bounds)) {
            continue;
        }
        if (node.right != 0) {
            if (size + 2 > stack.size()) {
                throw std::runtime_error("Collision BVH traversal stack overflow");
            }
            stack[size++] = i + 1;
            stack[size++] = node.right;
            continue;
        }
        for (auto j = node.first; j < node.end; ++j) {
            if (visit(triangles[order[j]])) {
                return true;
            }
        }
    }
    return false;
}

CollisionWorld::CollisionWorld(std::span<const Triangle> blocks)
    : blocks_(std::vector<Triangle>(blocks.begin(), blocks.end())),
      terrain_(std::vector<Triangle>{})
{
}

std::size_t CollisionWorld::triangle_count() const
{
    return blocks_.triangles.size() + terrain_.triangles.size();
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4306-4481) @f74986c
bool CollisionWorld::query_capsule(Vec3 center, double radius, double halfSegment,
                                    Contacts* contacts, std::size_t& count) const
{
    const Vec3 bottom = center - up * halfSegment;
    const Vec3 top = center + up * halfSegment;
    const Vec3 min = bottom - Vec3(radius);
    const Vec3 max = top + Vec3(radius);
    const auto overlaps = [&](const Bounds& b) {
        return b.min.x <= max.x && b.max.x >= min.x && b.min.y <= max.y
            && b.max.y >= min.y && b.min.z <= max.z && b.max.z >= min.z;
    };
    const auto visit = [&](const Triangle& tri) {
        const Vec3 a(tri[0]);
        const Vec3 face = cross(Vec3(tri[1]) - a, Vec3(tri[2]) - a);
        if (collision_math::outside_plane(bottom, top, radius, a, face)) {
            return false;
        }
        const auto closest = collision_math::closest_segment_triangle(bottom, top, tri);
        if (closest.squared >= radius * radius) {
            return false;
        }
        if (!contacts) {
            return true;
        }

        const double distance = std::sqrt(closest.squared);
        const double faceLength = std::sqrt(square_length(face));
        const Vec3 faceNormal = face / (faceLength != 0 ? faceLength : 1);
        const Vec3 normal = distance > 1e-9
            ? (closest.segmentPoint - closest.trianglePoint) / distance : faceNormal;
        const Vec3 delta = closest.trianglePoint - center;
        (*contacts)[count++] = {
            normal, radius - (distance > 1e-9 ? distance : 0), std::abs(faceNormal.y),
            std::sqrt(delta.x * delta.x + delta.z * delta.z),
            closest.segmentPoint.y - bottom.y <= 1e-6
        };
        return count == contacts->size();
    };
    return blocks_.traverse(overlaps, visit) || terrain_.traverse(overlaps, visit);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 3660-3790) @f74986c
double CollisionWorld::floor_hit(Vec3 origin, double reach, double minNormal) const
{
    const auto overlaps = [&](const Bounds& b) {
        return b.min.x < origin.x && origin.x < b.max.x && b.min.z < origin.z
            && origin.z < b.max.z && b.min.y <= origin.y && origin.y - b.max.y < reach;
    };
    const auto visit = [&](const Triangle& tri) {
        const double t = collision_math::ray_triangle(origin, -up, tri, 1e-12);
        if (t > 1e-7 && t < reach) {
            const Vec3 a(tri[0]);
            const Vec3 face = cross(Vec3(tri[1]) - a, Vec3(tri[2]) - a);
            const double length = std::sqrt(square_length(face));
            if (length >= 1e-18 && std::abs(face.y) / length >= minNormal) {
                reach = t;
            }
        }
        return false;
    };
    blocks_.traverse(overlaps, visit);
    terrain_.traverse(overlaps, visit);
    return reach;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4523-4569) @f74986c
CollisionResult CollisionWorld::depenetrate(Vec3 center, const Capsule& capsule) const
{
    CollisionResult result{center};
    Contacts contacts;
    for (int i = 0; i < depenetrationAttempts; ++i) {
        std::size_t count = 0;
        query_capsule(result.center, capsule.radius, capsule.halfHeight - capsule.radius,
                      &contacts, count);
        const Contact* deepest = nullptr;
        for (const auto& c : std::span(contacts).first(count)) {
            result.grounded |= c.faceY >= capsule.walkableNormal && c.atFoot && c.normal.y > 0;
            if (c.normal.y < capsule.walkableNormal) {
                result.hitWall = true;
                result.wallNormal += c.normal * c.depth;
            }
            if (c.depth > (deepest ? deepest->depth : 0)) {
                deepest = &c;
            }
        }
        if (!deepest) {
            break;
        }
        const double push = deepest->depth + separation;
        const Vec3 normal = deepest->normal;
        if (normal.y >= capsule.walkableNormal && deepest->atFoot
            && deepest->faceDistance <= capsule.radius * maxSlopeContactRadius) {
            result.center.y += push / normal.y;
        } else {
            result.center += Vec3(normal.x, std::min(normal.y, 0.0), normal.z) * push;
        }
    }
    const double length = std::sqrt(square_length(result.wallNormal));
    result.wallNormal = length > 1e-9 ? result.wallNormal / length : Vec3(0);
    return result;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4570-4584) @f74986c
CollisionResult CollisionWorld::snap_down(Vec3 center, const Capsule& capsule, double reach) const
{
    const auto overlaps = [&](double drop) {
        std::size_t unused = 0;
        return query_capsule(center - up * drop, capsule.radius,
                             capsule.halfHeight - capsule.radius, nullptr, unused);
    };
    double bottom = reach;
    if (overlaps(bottom)) {
        double top = 0;
        for (int i = 0; i < snapAttempts; ++i) {
            const double middle = (top + bottom) / 2;
            if (overlaps(middle)) {
                bottom = middle;
            } else {
                top = middle;
            }
        }
    }
    return depenetrate(center - up * bottom, capsule);
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 4607-4691) @f74986c
CollisionResult CollisionWorld::move(Vec3 center, Vec3 displacement, const Capsule& capsule,
                                     bool snapToGround) const
{
    auto result = depenetrate(center + displacement, capsule);
    const auto initial = result;
    const bool rising = displacement.y > 0;
    const Vec3 horizontal(displacement.x, 0, displacement.z);
    const double distance = std::sqrt(square_length(horizontal));
    const auto floor_ahead = [&] {
        if (distance < 1e-12) {
            return false;
        }
        const double feet = center.y - (capsule.halfHeight - capsule.radius) - capsule.radius;
        Vec3 origin = center + (horizontal / distance) * (capsule.radius + stepProbeAhead);
        origin.y = feet + capsule.stepHeight;
        const double reach = capsule.stepHeight + stepProbeBelow;
        const double hit = floor_hit(origin, reach, capsule.walkableNormal);
        return hit < reach && origin.y - hit > feet + separation;
    };
    bool stepped = false;
    if (!rising && result.hitWall && distance > 0
        && (floor_ahead() || result.wallNormal.y > stepWallNormal)) {
        const auto lifted = depenetrate(center + up * capsule.stepHeight, capsule);
        if (!lifted.hitWall) {
            const auto advanced = depenetrate(lifted.center + horizontal, capsule);
            const auto landed = snap_down(advanced.center, capsule,
                                           capsule.stepHeight + std::max(0.0, -displacement.y));
            if (landed.grounded && dot(landed.center - center, horizontal)
                    > dot(result.center - center, horizontal)) {
                result = landed;
                stepped = true;
            }
        }
    }
    if (!result.grounded && snapToGround && !rising) {
        const auto snapped = snap_down(result.center, capsule, capsule.stepHeight);
        if (snapped.grounded) {
            result = snapped;
        }
    }
    if (rising) {
        result.grounded = false;
    } else if (!result.grounded) {
        Contacts contacts;
        std::size_t count = 0;
        query_capsule(result.center, capsule.radius + supportPadding,
                      capsule.halfHeight - capsule.radius, &contacts, count);
        for (const auto& c : std::span(contacts).first(count)) {
            result.grounded |= c.faceY >= capsule.walkableNormal && c.atFoot && c.normal.y > 0;
        }
    }
    if (stepped) {
        result.hitWall = false;
        result.wallNormal = Vec3(0);
    } else if (!result.hitWall) {
        result.hitWall = initial.hitWall;
        result.wallNormal = initial.wallNormal;
    }
    return result;
}

}
