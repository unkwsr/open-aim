#include "collision_math.hpp"
#include "terrain_load.hpp"

#include <cstdint>
#include <future>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <thread>

namespace av::sim {

namespace {

using collision_math::cross;
using collision_math::square_length;
using Face = std::array<Vec3, 3>;

constexpr double cellSize = 0.5;
constexpr double degrees = std::numbers::pi / 180;
constexpr double flatFloorPadding = 0.1;
constexpr double rampFloorPadding = 0.2;

Face to_face(const Triangle& triangle)
{
    return {Vec3(triangle[0]), Vec3(triangle[1]), Vec3(triangle[2])};
}

struct Box {
    Vec3 min;
    Vec3 max;
};

Box bounds(const Face& face)
{
    const auto& [a, b, c] = face;
    return {{std::min({a.x, b.x, c.x}), std::min({a.y, b.y, c.y}), std::min({a.z, b.z, c.z})},
            {std::max({a.x, b.x, c.x}), std::max({a.y, b.y, c.y}), std::max({a.z, b.z, c.z})}};
}

Vec3 normal(const Face& face)
{
    const auto& [a, b, c] = face;
    const Vec3 n = cross(b - a, c - a);
    const double length = std::sqrt(square_length(n));
    return length > 0 ? n / (n.y < 0 ? -length : length) : Vec3(0);
}

struct Plane {
    Face face;
    Box box;
    Vec3 up;
    double padding;
};

struct Grid {
    Vec3 origin;
    int cols;
    int rows;
    std::vector<std::vector<std::size_t>> cells;

    explicit Grid(Box map) : origin(map.min)
    {
        const auto dimension = [](double reach) {
            const double size = std::floor(reach / cellSize) + 1;
            if (!(size >= 1 && size <= 8192)) {
                throw std::runtime_error("Terrain art exceeds collision filter grid bounds");
            }
            return static_cast<int>(size);
        };
        cols = dimension(map.max.x - map.min.x);
        rows = dimension(map.max.z - map.min.z);
        cells.resize(static_cast<std::size_t>(cols) * rows);
    }

    std::vector<std::size_t>& at(int x, int z)
    {
        return cells[static_cast<std::size_t>(x) * rows + z];
    }

    template<class Visit>
    bool visit(Box overlap, Visit&& visit) const
    {
        const auto cell = [](double point) {
            // Saturation bounds conversion of distant art coordinates to int.
            return static_cast<int>(std::clamp(std::floor(point / cellSize), -1.0, 8192.0));
        };
        const int minX = std::max(0, cell(overlap.min.x - origin.x));
        const int maxX = std::min(cols - 1, cell(overlap.max.x - origin.x));
        const int minZ = std::max(0, cell(overlap.min.z - origin.z));
        const int maxZ = std::min(rows - 1, cell(overlap.max.z - origin.z));
        for (int x = minX; x <= maxX; ++x) {
            for (int z = minZ; z <= maxZ; ++z) {
                if (visit(x, z, cells[static_cast<std::size_t>(x) * rows + z])) {
                    return true;
                }
            }
        }
        return false;
    }

    void insert(Box box, std::size_t id)
    {
        visit(box, [&](int x, int z, const auto&) {
            at(x, z).push_back(id);
            return false;
        });
    }
};

Box plane_bounds(std::span<const Plane> planes)
{
    Box map = planes.front().box;
    for (const auto& p : planes) {
        map.min.x = std::min(map.min.x, p.box.min.x);
        map.min.z = std::min(map.min.z, p.box.min.z);
        map.max.x = std::max(map.max.x, p.box.max.x);
        map.max.z = std::max(map.max.z, p.box.max.z);
    }
    return map;
}

struct Barycentric {
    double a;
    double b;
    double c;
};

Barycentric plan_weights(const Face& face, Vec3 point)
{
    const auto& [a, b, c] = face;
    const double determinant = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
    if (determinant == 0) {
        return {-1, -1, -1};
    }
    const double u = ((b.z - c.z) * (point.x - c.x) + (c.x - b.x) * (point.z - c.z)) / determinant;
    const double v = ((c.z - a.z) * (point.x - c.x) + (a.x - c.x) * (point.z - c.z)) / determinant;
    return {u, v, 1 - u - v};
}

enum class Piece { keep, discard, mixed };

void append(std::vector<Triangle>& output, const Face& face)
{
    output.push_back({glm::vec3(face[0]), glm::vec3(face[1]), glm::vec3(face[2])});
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42506-42588) @f74986c
// port: app/site/local/ramp-art-filter.mjs (lines 92-117) @f74986c
template<class Contains>
Piece split(const Face& face, int depth, bool floorFilter, const Contains& contains,
            std::vector<Triangle>& output)
{
    const auto& [a, b, c] = face;
    const Vec3 mid = (a + b + c) / 3.0;
    const Vec3 ab = (a + b) / 2.0;
    const Vec3 bc = (b + c) / 2.0;
    const Vec3 ca = (c + a) / 2.0;
    const bool inside = contains(mid);
    int samples = inside ? 1 : 0;
    for (Vec3 point : {a, b, c, ab, bc, ca}) {
        if (floorFilter) {
            point += (mid - point) * 0.01;
        }
        samples += contains(point);
    }
    const double edge = std::sqrt(std::max({square_length(b - a), square_length(c - b),
                                             square_length(a - c)}));
    if ((!floorFilter || edge <= 1) && samples == 7) {
        return Piece::discard;
    }
    if (samples == 0 && edge <= (floorFilter ? 1 : cellSize)) {
        return Piece::keep;
    }
    if (edge <= (floorFilter ? 0.5 : 0.15) || depth >= (floorFilter ? 9 : 8)) {
        return inside ? Piece::discard : Piece::keep;
    }
    const std::array<Face, 4> children{{{a, ab, ca}, {ab, b, bc}, {ca, bc, c}, {ab, bc, ca}}};
    std::array<Piece, 4> parts;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        parts[i] = split(children[i], depth + 1, floorFilter, contains, output);
    }
    if (std::ranges::all_of(parts, [](Piece p) { return p == Piece::keep; })) {
        return Piece::keep;
    }
    if (std::ranges::all_of(parts, [](Piece p) { return p == Piece::discard; })) {
        return Piece::discard;
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i] == Piece::keep) {
            append(output, children[i]);
        }
    }
    return Piece::mixed;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42380-42610) @f74986c
std::vector<Triangle> remove_buried_art(std::span<const Triangle> pawn,
                                        std::span<const Triangle> art,
                                        std::span<const std::uint8_t> surfaces,
                                        double minNormal)
{
    const double flatNormal = std::cos(degrees);
    std::vector<Plane> planes;
    for (const auto& triangle : pawn) {
        const Face face = to_face(triangle);
        const auto up = normal(face);
        if (up.y >= minNormal) {
            planes.push_back({face, bounds(face), up,
                              up.y >= flatNormal ? flatFloorPadding : rampFloorPadding});
        }
    }
    if (planes.empty()) {
        std::vector<Triangle> kept;
        kept.reserve(pawn.size() + art.size());
        for (std::size_t i = 0; i < art.size(); ++i) {
            if (surfaces.empty() || surfaces[i] != 0) {
                kept.push_back(art[i]);
            }
        }
        return kept;
    }
    const auto& first = pawn.front()[0];
    Box map{Vec3(first), Vec3(first)};
    for (const auto& triangle : pawn) {
        const Box box = bounds(to_face(triangle));
        map.min.x = std::min(map.min.x, box.min.x);
        map.min.z = std::min(map.min.z, box.min.z);
        map.max.x = std::max(map.max.x, box.max.x);
        map.max.z = std::max(map.max.z, box.max.z);
    }
    Grid grid(map);
    for (std::size_t i = 0; i < planes.size(); ++i) {
        grid.insert(planes[i].box, i);
    }
    const auto broad = [&](Vec3 point) {
        return grid.visit({point, point}, [&](int, int, const auto& ids) {
            constexpr std::size_t bucketSize = 24;
            float lastMin = std::numeric_limits<float>::infinity();
            float lastMax = -lastMin;
            for (std::size_t i = 0; i < ids.size(); ++i) {
                const Box& box = planes[ids[i]].box;
                const float low = static_cast<float>(box.min.y);
                const float high = static_cast<float>(box.max.y);
                if (i >= bucketSize - 1) {
                    lastMin = std::min(lastMin, low);
                    lastMax = std::max(lastMax, high);
                } else if (point.y >= low - flatFloorPadding && point.y <= high + flatFloorPadding) {
                    return true;
                }
            }
            return point.y >= lastMin - flatFloorPadding && point.y <= lastMax + flatFloorPadding;
        });
    };
    const auto buried = [&](Vec3 point) {
        return grid.visit({point, point}, [&](int, int, const auto& ids) {
            for (const auto id : ids) {
                const auto& plane = planes[id];
                if (point.y < plane.box.min.y - flatFloorPadding - 1e-4
                    || point.y > plane.box.max.y + plane.padding + 1e-4) {
                    continue;
                }
                const auto [a, b, c] = plan_weights(plane.face, point);
                if (a < -1e-6 || b < -1e-6 || c < -1e-6) {
                    continue;
                }
                const auto& [v0, v1, v2] = plane.face;
                const double height = point.y - (a * v0.y + b * v1.y + c * v2.y);
                if (height >= -flatFloorPadding && height <= plane.padding) {
                    return true;
                }
            }
            return false;
        });
    };
    const auto workers = std::min<std::size_t>(
        8, std::max<std::size_t>(1, std::thread::hardware_concurrency()));
    if (workers <= 1 || art.size() < 8192) {
        std::vector<Triangle> output;
        output.reserve(pawn.size() + art.size());
        for (std::size_t i = 0; i < art.size(); ++i) {
            if (!surfaces.empty() && surfaces[i] == 0) {
                continue;
            }
            const Face face = to_face(art[i]);
            const auto& [a, b, c] = face;
            if (!broad((a + b + c) / 3.0)
                || (normal(face).y >= minNormal && split(face, 0, true, buried, output) == Piece::keep)) {
                output.push_back(art[i]);
            }
        }
        return output;
    }
    std::vector<std::future<std::vector<Triangle>>> futures;
    futures.reserve(workers);
    const std::size_t chunk = (art.size() + workers - 1) / workers;
    for (std::size_t w = 0; w < workers; ++w) {
        const std::size_t first = w * chunk;
        const std::size_t last = std::min(art.size(), first + chunk);
        if (first >= last) break;
        futures.push_back(std::async(std::launch::async, [&, first, last] {
            std::vector<Triangle> part;
            part.reserve(last - first);
            for (std::size_t i = first; i < last; ++i) {
                if (!surfaces.empty() && surfaces[i] == 0) {
                    continue;
                }
                const Face face = to_face(art[i]);
                const auto& [a, b, c] = face;
                if (!broad((a + b + c) / 3.0)
                    || (normal(face).y >= minNormal && split(face, 0, true, buried, part) == Piece::keep)) {
                    part.push_back(art[i]);
                }
            }
            return part;
        }));
    }
    std::size_t total = 0;
    std::vector<std::vector<Triangle>> parts;
    parts.reserve(futures.size());
    for (auto& f : futures) {
        parts.push_back(f.get());
        total += parts.back().size();
    }
    std::vector<Triangle> output;
    output.reserve(pawn.size() + total);
    for (const auto& part : parts) {
        output.insert(output.end(), part.begin(), part.end());
    }
    return output;
}

double plan_edge_distance(Vec3 point, Vec3 a, Vec3 b)
{
    const double dx = b.x - a.x;
    const double dz = b.z - a.z;
    const double squared = dx * dx + dz * dz;
    const double t = squared > 0
        ? std::clamp(((point.x - a.x) * dx + (point.z - a.z) * dz) / squared, 0.0, 1.0) : 0;
    const double x = a.x + dx * t - point.x;
    const double z = a.z + dz * t - point.z;
    return x * x + z * z;
}

// port: app/site/local/ramp-art-filter.mjs (lines 20-126) @f74986c
std::vector<Triangle> remove_ramp_art(std::span<const Triangle> pawn,
                                      std::vector<Triangle> art, double clearance,
                                      double margin, double minNormal)
{
    const double flat = std::cos(3 * degrees);
    const double marginSquared = margin * margin;
    std::vector<Plane> ramps;
    for (const auto& triangle : pawn) {
        const Face face = to_face(triangle);
        const auto up = normal(face);
        if (up.y >= minNormal && up.y <= flat) {
            Box box = bounds(face);
            box.min -= Vec3(margin, 0, margin);
            box.max += Vec3(margin, 0, margin);
            ramps.push_back({face, box, up, clearance});
        }
    }
    if (ramps.empty()) {
        art.insert(art.begin(), pawn.begin(), pawn.end());
        return art;
    }
    Grid grid(plane_bounds(ramps));
    for (std::size_t i = 0; i < ramps.size(); ++i) {
        grid.insert(ramps[i].box, i);
    }
    const auto inSkin = [&](Vec3 point) {
        return grid.visit({point, point}, [&](int, int, const auto& ids) {
            for (const auto id : ids) {
                const auto& [face, box, up, padding] = ramps[id];
                if (point.x < box.min.x || point.x > box.max.x
                    || point.z < box.min.z || point.z > box.max.z) {
                    continue;
                }
                const auto& [v0, v1, v2] = face;
                const double extrapolated = v0.y - (up.x * (point.x - v0.x)
                                                     + up.z * (point.z - v0.z)) / up.y;
                const double height = point.y - std::clamp(extrapolated, box.min.y, box.max.y);
                if (height < -0.25 || height > padding) {
                    continue;
                }
                const auto [a, b, c] = plan_weights(face, point);
                if ((a >= 0 && b >= 0 && a + b <= 1)
                    || (margin > 0 && (plan_edge_distance(point, v0, v1) <= marginSquared
                        || plan_edge_distance(point, v1, v2) <= marginSquared
                        || plan_edge_distance(point, v2, v0) <= marginSquared))) {
                    return true;
                }
            }
            return false;
        });
    };
    const auto workers = std::min<std::size_t>(
        8, std::max<std::size_t>(1, std::thread::hardware_concurrency()));
    if (workers <= 1 || art.size() < 8192) {
        std::vector<Triangle> output;
        output.reserve(pawn.size() + art.size());
        output.insert(output.end(), pawn.begin(), pawn.end());
        for (const auto& triangle : art) {
            const Face face = to_face(triangle);
            const bool nearRamp = grid.visit(bounds(face), [](int, int, const auto& ids) {
                return !ids.empty();
            });
            if (!nearRamp || split(face, 0, false, inSkin, output) == Piece::keep) {
                output.push_back(triangle);
            }
        }
        return output;
    }
    std::vector<std::future<std::vector<Triangle>>> futures;
    futures.reserve(workers);
    const std::size_t chunk = (art.size() + workers - 1) / workers;
    for (std::size_t w = 0; w < workers; ++w) {
        const std::size_t first = w * chunk;
        const std::size_t last = std::min(art.size(), first + chunk);
        if (first >= last) break;
        futures.push_back(std::async(std::launch::async, [&, first, last] {
            std::vector<Triangle> part;
            part.reserve(last - first);
            for (std::size_t i = first; i < last; ++i) {
                const auto& triangle = art[i];
                const Face face = to_face(triangle);
                const bool nearRamp = grid.visit(bounds(face), [](int, int, const auto& ids) {
                    return !ids.empty();
                });
                if (!nearRamp || split(face, 0, false, inSkin, part) == Piece::keep) {
                    part.push_back(triangle);
                }
            }
            return part;
        }));
    }
    std::size_t total = pawn.size();
    std::vector<std::vector<Triangle>> parts;
    parts.reserve(futures.size());
    for (auto& f : futures) {
        parts.push_back(f.get());
        total += parts.back().size();
    }
    std::vector<Triangle> output;
    output.reserve(total);
    output.insert(output.end(), pawn.begin(), pawn.end());
    for (const auto& part : parts) {
        output.insert(output.end(), part.begin(), part.end());
    }
    return output;
}

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42340-42361) @f74986c
std::vector<Triangle> filter_terrain_art(std::span<const Triangle> pawn,
                                         std::vector<Triangle> art,
                                         std::span<const std::uint8_t> surfaces,
                                         double clearance, double margin)
{
    if (pawn.empty()) {
        return art;
    }
    const double minNormal = std::cos(44.765 * std::numbers::pi / 180);
    auto filtered = remove_buried_art(pawn, art, surfaces, minNormal);
    art = std::vector<Triangle>{};
    return remove_ramp_art(pawn, std::move(filtered), clearance, margin, minNormal);
}

}
