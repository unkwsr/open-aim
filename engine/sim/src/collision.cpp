#include "av/sim/collision.hpp"
#include "av/sim/studio.hpp"
#include "collision_math.hpp"

#include <glm/vec2.hpp>

#include <future>
#include <limits>
#include <memory>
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
    auto build_into = [&](auto&& self, std::vector<Node>& out, std::size_t first, std::size_t end,
                          int depth) -> std::size_t {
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
        const std::size_t index = out.size();
        out.push_back({bounds, static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(end)});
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
            if (depth < 3 && end - first >= 65536) {
                std::vector<Node> leftNodes;
                std::vector<Node> rightNodes;
                leftNodes.reserve((split - first) / 2 + 1);
                rightNodes.reserve((end - split) / 2 + 1);
                auto fut = std::async(std::launch::async, [&] {
                    self(self, rightNodes, split, end, depth + 1);
                });
                self(self, leftNodes, first, split, depth + 1);
                fut.get();
                const auto leftBase = static_cast<std::uint32_t>(out.size());
                for (auto& n : leftNodes) {
                    if (n.right != 0) n.right += leftBase;
                }
                out.insert(out.end(), leftNodes.begin(), leftNodes.end());
                const auto rightBase = static_cast<std::uint32_t>(out.size());
                out[index].right = rightBase;
                for (auto& n : rightNodes) {
                    if (n.right != 0) n.right += rightBase;
                }
                out.insert(out.end(), rightNodes.begin(), rightNodes.end());
            } else {
                self(self, out, first, split, depth + 1);
                const auto rightChild = self(self, out, split, end, depth + 1);
                out[index].right = static_cast<std::uint32_t>(rightChild);
            }
        }
        return index;
    };
    build_into(build_into, nodes, 0, triangles.size(), 0);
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
            const auto triIndex = order[j];
            if (!disabled.empty() && disabled[triIndex]) {
                continue;
            }
            if (visit(triangles[triIndex])) {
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

void CollisionWorld::set_block_range_enabled(std::size_t first, std::size_t end, bool enabled)
{
    end = std::min(end, blocks_.triangles.size());
    if (first >= end) {
        return;
    }
    if (!enabled && blocks_.disabled.empty()) {
        blocks_.disabled.assign(blocks_.triangles.size(), 0);
    }
    if (!blocks_.disabled.empty()) {
        std::fill(blocks_.disabled.begin() + static_cast<std::ptrdiff_t>(first),
                  blocks_.disabled.begin() + static_cast<std::ptrdiff_t>(end),
                  static_cast<std::uint8_t>(enabled ? 0 : 1));
    }
}

// Port: app/studio/map-data.js:54-70, 90-104, 396-439, 518-548, 574-576 @91eb5be.
StudioLevels CollisionWorld::studio_levels(std::vector<Triangle> walls,
    std::vector<Triangle> solids, std::vector<Triangle> volumes, std::vector<Triangle> nav)
{
    constexpr double navLift = 0.07;
    const auto isFloor = [](const Triangle& tri) {
        const Vec3 face = cross(Vec3(tri[1]) - Vec3(tri[0]), Vec3(tri[2]) - Vec3(tri[0]));
        return face.y > 0.55 * std::sqrt(square_length(face));
    };
    const auto tooLarge = [](const Triangle& t) {
        const auto cells = [](float a, float b, float c) {
            return std::floor(std::max({a, b, c}) / 2.0)
                - std::floor(std::min({a, b, c}) / 2.0) + 1.0;
        };
        return cells(t[0].x, t[1].x, t[2].x) * cells(t[0].z, t[1].z, t[2].z) > 4000;
    };
    const auto surfaces = [isFloor](const Tree& tree, double x, double z) {
        std::vector<std::pair<double, bool>> hits;
        tree.traverse([&](const Bounds& b) {
            return b.min.x <= x && x <= b.max.x && b.min.z <= z && z <= b.max.z;
        }, [&](const Triangle& tri) {
            const Vec3 a(tri[0]), b(tri[1]), c(tri[2]);
            const Vec3 normal = cross(b - a, c - a);
            if (std::abs(normal.y) >= 1e-9) {
                const Vec3 fromC{x - c.x, 0, z - c.z};
                const double u = cross(fromC, b - c).y / normal.y;
                const double v = cross(a - c, fromC).y / normal.y;
                const double w = 1 - u - v;
                if (std::min({u, v, w}) >= -1e-6) {
                    hits.emplace_back(u * a.y + v * b.y + w * c.y, isFloor(tri));
                }
            }
            return false;
        });
        std::ranges::sort(hits);
        return hits;
    };

    std::erase_if(nav, tooLarge);
    auto navTree = std::make_shared<Tree>(std::move(nav));
    static constexpr std::array nearRing{
        glm::dvec2{0, 0}, glm::dvec2{1.5, 0}, glm::dvec2{-1.5, 0},
        glm::dvec2{0, 1.5}, glm::dvec2{0, -1.5}, glm::dvec2{3, 0}, glm::dvec2{-3, 0},
        glm::dvec2{0, 3}, glm::dvec2{0, -3}, glm::dvec2{2.1, 2.1},
        glm::dvec2{-2.1, 2.1}, glm::dvec2{2.1, -2.1}, glm::dvec2{-2.1, -2.1}};
    for (auto& t : volumes) {
        if (isFloor(t)) {
            const Vec3 a(t[0]), b(t[1]), c(t[2]), center = (a + b + c) / 3.0;
            const double highest = std::max({a.y, b.y, c.y});
            const double span = std::max({std::abs(a.x - b.x), std::abs(a.x - c.x),
                                          std::abs(a.z - b.z), std::abs(a.z - c.z)});
            const bool nearNav = span < 60 && std::ranges::any_of(nearRing, [&](const auto& off) {
                return std::ranges::any_of(surfaces(*navTree, center.x + off.x, center.z + off.y),
                    [&](const auto& hit) {
                        const double diff = highest - (hit.first - navLift);
                        return diff > -0.5 && diff <= 6.0;
                    });
            });
            if (!nearNav) {
                // Still a ceiling for the headroom test.
                std::swap(t[1], t[2]);
            }
        }
        solids.push_back(t);
    }
    std::erase_if(solids, tooLarge);
    std::erase_if(walls, [&](const Triangle& tri) { return isFloor(tri) || tooLarge(tri); });
    auto solidTree = std::make_shared<Tree>(std::move(solids));
    auto wallTree = std::make_shared<Tree>(std::move(walls));
    return {
        [surfaces, navTree, solidTree](double x, double z) {
            std::vector<double> levels;
            for (const auto& [y, floor] : surfaces(*navTree, x, z)) {
                levels.push_back(y - navLift);
            }
            const auto hits = surfaces(*solidTree, x, z);
            for (const auto& [y, floor] : hits) {
                if (!floor) {
                    continue;
                }
                const auto above = std::ranges::upper_bound(hits, y + 0.05, {},
                    &std::pair<double, bool>::first);
                if (above == hits.end() || above->first - y >= 1.9) {
                    levels.push_back(y);
                }
            }
            std::ranges::sort(levels);
            std::vector<double> merged;
            for (const double y : levels) {
                const double rounded = std::floor(y * 100 + 0.5) / 100;
                if (merged.empty() || rounded - merged.back() > 0.4) {
                    merged.push_back(rounded);
                } else {
                    merged.back() = rounded;
                }
            }
            return merged;
        },
        [wallTree](double ax, double ay, double az, double bx, double by, double bz) {
            const Vec3 a{ax, ay, az}, b{bx, by, bz};
            return wallTree->traverse([&](const Bounds& bound) {
                return bound.min.x <= std::max(ax, bx) && bound.max.x >= std::min(ax, bx)
                    && bound.min.y <= std::max(ay, by) && bound.max.y >= std::min(ay, by)
                    && bound.min.z <= std::max(az, bz) && bound.max.z >= std::min(az, bz);
            }, [&](const Triangle& tri) {
                const double t = collision_math::ray_triangle(a, b - a, tri, 1e-12);
                return t >= 0 && t <= 1;
            });
        }};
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

// port: app/site/next/js/BiMsX6Xn.js:48 (Al / ls raycast) @91eb5be
std::optional<double> CollisionWorld::ray_hit(Vec3 origin, Vec3 direction, double maxDistance,
                                              double minAbsNy) const
{
    const bool vertical = direction.x == 0.0 && direction.z == 0.0;
    double bestT = maxDistance;
    bool hit = false;
    const auto overlaps = [&](const Bounds& b) {
        if (vertical) {
            if (!(b.min.x < origin.x && origin.x < b.max.x
                  && b.min.z < origin.z && origin.z < b.max.z)) {
                return false;
            }
            if (direction.y == 0.0) {
                return false;
            }
            const double invY = 1.0 / direction.y;
            const double g0 = (b.min.y - origin.y) * invY;
            const double g1 = (b.max.y - origin.y) * invY;
            const double enter = std::min(g0, g1);
            const double exit = std::max(g0, g1);
            return exit >= std::max(enter, 0.0) && enter < bestT;
        }
        double enter = 0.0;
        double exit = bestT;
        for (int axis = 0; axis < 3; ++axis) {
            if (direction[axis] == 0.0) {
                if (origin[axis] < b.min[axis] || origin[axis] > b.max[axis]) {
                    return false;
                }
                continue;
            }
            const double inv = 1.0 / direction[axis];
            const double t0 = (b.min[axis] - origin[axis]) * inv;
            const double t1 = (b.max[axis] - origin[axis]) * inv;
            enter = std::max(enter, std::min(t0, t1));
            exit = std::min(exit, std::max(t0, t1));
            if (exit < enter) {
                return false;
            }
        }
        return exit >= std::max(enter, 0.0) && enter < bestT;
    };
    const auto visit = [&](const Triangle& tri) {
        const double t = collision_math::ray_triangle(origin, direction, tri, 1e-12);
        if (t <= 1e-7 || t >= bestT) {
            return false;
        }
        if (minAbsNy > -std::numeric_limits<double>::infinity()) {
            const Vec3 a(tri[0]);
            const Vec3 face = cross(Vec3(tri[1]) - a, Vec3(tri[2]) - a);
            const double length = std::sqrt(square_length(face));
            if (length < 1e-18 || std::abs(face.y) / length < minAbsNy) {
                return false;
            }
        }
        bestT = t;
        hit = true;
        return false;
    };
    blocks_.traverse(overlaps, visit);
    terrain_.traverse(overlaps, visit);
    return hit ? std::optional(bestT) : std::nullopt;
}

// port: app/site/next/js/BiMsX6Xn.js:48 (Al early-out wall check) @91eb5be
bool CollisionWorld::ray_blocked(Vec3 origin, Vec3 direction, double maxDistance) const
{
    const auto overlaps = [&](const Bounds& b) {
        double enter = 0.0;
        double exit = maxDistance;
        for (int axis = 0; axis < 3; ++axis) {
            if (direction[axis] == 0.0) {
                if (origin[axis] < b.min[axis] || origin[axis] > b.max[axis]) {
                    return false;
                }
                continue;
            }
            const double inv = 1.0 / direction[axis];
            const double t0 = (b.min[axis] - origin[axis]) * inv;
            const double t1 = (b.max[axis] - origin[axis]) * inv;
            enter = std::max(enter, std::min(t0, t1));
            exit = std::min(exit, std::max(t0, t1));
            if (exit < enter) {
                return false;
            }
        }
        return exit >= std::max(enter, 0.0) && enter < maxDistance;
    };
    const auto visit = [&](const Triangle& tri) {
        const double t = collision_math::ray_triangle(origin, direction, tri, 1e-12);
        return t > 1e-7 && t < maxDistance;
    };
    return blocks_.traverse(overlaps, visit) || terrain_.traverse(overlaps, visit);
}

bool CollisionWorld::overlaps_capsule(Vec3 center, double radius, double halfSegment) const
{
    std::size_t unused = 0;
    return query_capsule(center, radius, halfSegment, nullptr, unused);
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
