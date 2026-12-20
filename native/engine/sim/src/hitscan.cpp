#include "av/sim/hitscan.hpp"
#include "collision_math.hpp"
#include "weapon_model.hpp"

#include <algorithm>
#include <cmath>

namespace av::sim {
namespace {

using collision_math::dot;
constexpr double infinity = std::numeric_limits<double>::infinity();

// port: app/site/next/js/BiMsX6Xn.js (beautified 7086-7097) @f74986c
std::optional<double> ray_sphere(Vec3 origin, Vec3 direction, Vec3 center, double radius)
{
    const Vec3 relative = center - origin;
    const double along = dot(relative, direction);
    const double radial = dot(relative, relative) - along * along;
    if (const double squared = radius * radius - radial; squared >= 0) {
        const double offset = std::sqrt(squared);
        const double first = along - offset;
        const double last = along + offset;
        if (last >= 0) {
            return first >= 0 ? first : last;
        }
    }
    return {};
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 7098-7123) @f74986c
std::optional<double> ray_capsule(Vec3 origin, Vec3 direction, double radius, double halfLength)
{
    double nearest = infinity;
    const double a = direction.x * direction.x + direction.z * direction.z;
    if (a > 1e-18) {
        const double b = 2 * (origin.x * direction.x + origin.z * direction.z);
        const double c = origin.x * origin.x + origin.z * origin.z - radius * radius;
        const double determinant = b * b - 4 * a * c;
        if (determinant >= 0) {
            const double root = std::sqrt(determinant);
            for (const double t : {(-b - root) / (2 * a), (-b + root) / (2 * a)}) {
                const double y = origin.y + t * direction.y;
                if (t >= 0 && std::abs(y) <= halfLength) {
                    nearest = std::min(nearest, t);
                }
            }
        }
    }
    for (const int sign : {-1, 1}) {
        const auto hit = ray_sphere(origin, direction, {0, sign * halfLength, 0}, radius);
        if (hit && sign * (origin.y + *hit * direction.y) >= halfLength) {
            nearest = std::min(nearest, *hit);
        }
    }
    return nearest < infinity ? std::optional(nearest) : std::nullopt;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 7124-7142) @f74986c
std::optional<double> ray_box(Vec3 origin, Vec3 direction, Vec3 half)
{
    double enter = -infinity;
    double exit = infinity;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 1e-9) {
            if (origin[axis] < -half[axis] || origin[axis] > half[axis]) {
                return {};
            }
            continue;
        }
        const double inv = 1 / direction[axis];
        const double a = (-half[axis] - origin[axis]) * inv;
        const double b = (half[axis] - origin[axis]) * inv;
        enter = std::max(enter, std::min(a, b));
        exit = std::min(exit, std::max(a, b));
        if (enter > exit) {
            return {};
        }
    }
    if (exit < 0) {
        return {};
    }
    return enter >= 0 ? enter : exit;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8205-8217) @f74986c
Vec3 inverse_rotate(glm::dquat q, Vec3 v)
{
    const Vec3 inverse{-q.x, -q.y, -q.z};
    const Vec3 t = 2.0 * collision_math::cross(inverse, v);
    return (v + q.w * t) + collision_math::cross(inverse, t);
}

struct TargetCrossing {
    double distance;
    std::uint32_t id;
    HitZone zone;
    bool passThrough;
};

// port: app/site/next/js/BiMsX6Xn.js (beautified 8438-8478) @f74986c
std::vector<TargetCrossing> target_crossings(Vec3 origin, Vec3 direction, double range,
                                             std::span<const ShotTarget> targets,
                                             std::optional<std::uint32_t> ignore)
{
    std::vector<TargetCrossing> hits;
    for (const auto& target : targets) {
        if (target.id == ignore) {
            continue;
        }
        double distance = infinity;
        HitZone zone = HitZone::body;
        bool head = false;
        for (const auto& shape : target.shapes) {
            const auto hit = ray_hit_shape(origin, direction, shape);
            if (hit && *hit <= range) {
                head |= shape.zone == HitZone::head;
                if (*hit < distance) {
                    distance = *hit;
                    zone = shape.zone;
                }
            }
        }
        // Valorant scores a ray that crosses the head or neck volume as a headshot even when the
        // chest capsule in front is met first, which gives about 1/8 of a head height of margin
        // below the chin. The crossing distance stays the first contact for walls and pierce.
        if (head) {
            zone = HitZone::head;
        }
        if (distance < infinity) {
            hits.push_back({distance, target.id, zone, target.passThrough});
        }
    }
    std::ranges::stable_sort(hits, {}, &TargetCrossing::distance);
    return hits;
}

struct WallResult {
    std::optional<SurfaceCrossing> stop;
    bool pierced = false;
    double used = 0;
    std::vector<SurfaceCrossing> holes;
};

// port: app/site/next/js/BiMsX6Xn.js (beautified 7309-7371) @f74986c
WallResult check_walls(const WeaponRules& rules, Penetration profile,
                       std::span<const SurfaceCrossing> all, double limit,
                       std::span<const double> priorTargets)
{
    std::vector<SurfaceCrossing> crossings;
    for (const auto& hit : all) {
        if (hit.distance >= limit) {
            break;
        }
        if (!crossings.empty() && hit.distance - crossings.back().distance
                < rules.surface_merge_meters() && hit.entering == crossings.back().entering) {
            crossings.back().surface = std::max(crossings.back().surface, hit.surface);
        } else {
            crossings.push_back(hit);
        }
    }
    WallResult result;
    const double budget = rules.penetration_budget(profile);
    double lastSolid = -1;
    ShotSurface lastMaterial = ShotSurface::ignored;
    SurfaceCrossing entered{};
    ShotSurface material = ShotSurface::ignored;
    int depth = 0;
    std::size_t prior = 0;
    const auto spend = [&](double end) {
        const bool solid = material >= ShotSurface::glass;
        const double gap = solid && lastSolid >= 0
            ? rules.penetration_cost(static_cast<unsigned>(lastMaterial),
                                     std::max(0.0, entered.distance - lastSolid))
            : 0;
        const double thickness = solid
            ? rules.penetration_cost(static_cast<unsigned>(material), end - entered.distance) : 0;
        const double cost = gap + thickness;
        if (!(result.used + cost < budget)) {
            result.stop = entered;
            return false;
        }
        result.used += cost;
        result.pierced = true;
        result.holes.push_back(entered);
        if (solid) {
            lastSolid = end;
            lastMaterial = material;
        }
        return true;
    };
    for (std::size_t i = 0; i < crossings.size(); ++i) {
        const auto& hit = crossings[i];
        while (prior < priorTargets.size() && priorTargets[prior] < hit.distance) {
            result.pierced |= depth == 0;
            ++prior;
        }
        if (hit.surface == ShotSurface::impenetrable) {
            result.stop = depth > 0 ? entered : hit;
            return result;
        }
        if (hit.entering) {
            if (depth++ == 0) {
                entered = hit;
                material = hit.surface;
            } else {
                material = std::max(material, hit.surface);
            }
        } else if (depth > 0) {
            material = std::max(material, hit.surface);
            --depth;
            if (depth > 0 && (i + 1 < crossings.size() ? crossings[i + 1].entering
                                                       : limit < infinity)) {
                depth = 0;
            }
            if (depth == 0) {
                if (!spend(hit.distance)) {
                    return result;
                }
                result.holes.push_back(hit);
            }
        }
    }
    if (depth > 0) {
        spend(limit);
    } else if (prior < priorTargets.size() && priorTargets[prior] < limit) {
        result.pierced = true;
    }
    return result;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8353-8427),
// CnrSARj_.js (beautified 2653-2678) @f74986c
PelletResult cast(const ProjectileWorld& world, const WeaponRules& rules,
                  const WeaponDefinition& weapon, Penetration profile, Vec3 origin, Vec3 direction,
                  std::span<const ShotTarget> targets, double range = infinity,
                  std::optional<std::uint32_t> ignore = {}, bool passThrough = true)
{
    PelletResult result;
    result.origin = origin;
    result.direction = direction;
    result.range = range;
    const auto actors = target_crossings(origin, direction, range, targets, ignore);
    const auto geometry = world.crossings(origin, direction, range);
    std::vector<double> previous;
    const auto set_holes = [&](const WallResult& wall) {
        result.holes.clear();
        result.firstWallSurface = !wall.holes.empty() ? wall.holes.front().surface
            : wall.stop ? wall.stop->surface : ShotSurface::ignored;
        for (const auto& hit : wall.holes) {
            result.holes.push_back({origin + direction * hit.distance, hit.normal, hit.surface});
        }
        if (wall.stop) {
            const auto& hit = *wall.stop;
            result.holes.push_back({origin + direction * hit.distance,
                                    hit.entering ? hit.normal : -hit.normal, hit.surface});
        }
    };
    for (const auto& actor : actors) {
        const auto wall = check_walls(rules, profile, geometry, actor.distance, previous);
        if (wall.stop) {
            if (!result.first) {
                const double t = wall.stop->distance;
                result.first = ShotImpact{origin + direction * t, t};
            }
            set_holes(wall);
            return result;
        }
        const double multiplier = wall.pierced ? rules.penetration_damage(profile, wall.used) : 1;
        const ShotImpact hit{origin + direction * actor.distance, actor.distance,
            actor.id, actor.zone, weapon_damage(weapon, actor.zone, actor.distance) * multiplier,
            multiplier};
        if (!result.first) {
            result.first = hit;
        } else {
            result.additional.push_back(hit);
        }
        set_holes(wall);
        if (!actor.passThrough || !passThrough) {
            return result;
        }
        previous.push_back(actor.distance);
    }
    const auto wall = check_walls(rules, profile, geometry, range, previous);
    set_holes(wall);
    if (!result.first && wall.stop) {
        const double t = wall.stop->distance;
        result.first = ShotImpact{origin + direction * t, t};
    }
    return result;
}

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 8266-8274) @f74986c
std::optional<double> ray_hit_shape(Vec3 origin, Vec3 direction, const HitShape& shape)
{
    if (shape.kind == HitShapeKind::sphere) {
        return ray_sphere(origin, direction, shape.center, shape.radius);
    }
    const Vec3 localOrigin = inverse_rotate(shape.orientation, origin - shape.center);
    const Vec3 localDirection = inverse_rotate(shape.orientation, direction);
    if (shape.kind == HitShapeKind::capsule) {
        return ray_capsule(localOrigin, localDirection, shape.radius, shape.halfLength);
    }
    return ray_box(localOrigin, localDirection, shape.halfExtents);
}

PelletResult hitscan(const ProjectileWorld& world, const WeaponRules& rules,
                      const WeaponDefinition& weapon, Vec3 origin, Vec3 direction,
                      std::span<const ShotTarget> targets)
{
    return cast(world, rules, weapon, weapon.penetration, origin, direction, targets);
}

// port: app/site/next/js/CnrSARj_.js (beautified 2450-2525, 2600-2640) @f74986c
ResolvedShot resolve_weapon_shot(const ProjectileWorld& world, const WeaponRules& rules,
                                  const WeaponDefinition& weapon, const WeaponShot& shot,
                                  std::span<const ShotTarget> targets)
{
    ResolvedShot result;
    result.pellets.reserve(shot.pelletCount);
    Vec3 origin = shot.origin;
    std::optional<std::uint32_t> ignore;
    for (std::size_t i = 0; i < shot.pelletCount; ++i) {
        const bool lead = shot.buckyAlternate && i == 0;
        const auto profile = lead || (weapon.model && weapon.model->knifeBurst)
            ? Penetration{} : weapon.penetration;
        const auto direction = shot.pellets[i].direction;
        const double range = lead ? weapon.model->altRange : infinity;
        auto pellet = cast(world, rules, weapon, profile, origin, direction, targets,
                           range, ignore, !lead);
        if (lead) {
            double offset = range;
            if (auto& impact = pellet.first) {
                ignore = impact->actor;
                offset = impact->distance;
                if (impact->zone) {
                    impact->damage = weapon.model->altDamage[static_cast<std::size_t>(*impact->zone)];
                } else {
                    offset = std::max(0.0, offset - weapon.model->altWallOffset);
                }
            }
            origin += direction * offset;
        }
        if (i > 0 && pellet.first) {
            const auto& primary = result.pellets[result.primary].first;
            if (!primary || (!primary->actor && pellet.first->actor)) {
                result.primary = i;
            }
        }
        result.pellets.push_back(std::move(pellet));
    }
    return result;
}

}
