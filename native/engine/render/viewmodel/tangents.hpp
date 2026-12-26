#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

// Vertex tangents for meshes that come without them, so a normal map shades as smoothly as in the game that baked it.
// The shader's own fallback takes one frame per triangle. xyz points along +u; cross(normal, xyz) * w points against +v,
// as in glTF. Zero where the uvs say nothing (no area, or both hands of a mirrored seam in one vertex).
namespace av::render::tangents {

struct Builder {
    std::span<const glm::vec3> positions, normals;
    std::span<const glm::vec2> uv;
    std::vector<glm::vec3> along, down;

    Builder(std::span<const glm::vec3> p, std::span<const glm::vec3> n, std::span<const glm::vec2> t)
        : positions(p), normals(n), uv(t), along(p.size()), down(p.size()) {}

    // Every corner counts by its angle, so how a face is cut into triangles makes no difference.
    void add(std::span<const std::uint16_t> indices)
    {
        for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
            const std::uint16_t v[3]{indices[i], indices[i + 1], indices[i + 2]};
            const auto e1 = positions[v[1]] - positions[v[0]], e2 = positions[v[2]] - positions[v[0]];
            const auto u1 = uv[v[1]] - uv[v[0]], u2 = uv[v[2]] - uv[v[0]];
            const float area = u1.x * u2.y - u2.x * u1.y;
            if (std::abs(area) < 1e-14f) continue;
            const float side = area < 0 ? -1.f : 1.f;
            const auto t = unit((e1 * u2.y - e2 * u1.y) * side), b = unit((e2 * u1.x - e1 * u2.x) * side);
            for (int k = 0; k < 3; ++k) {
                const auto& at = positions[v[k]];
                const auto p = unit(positions[v[(k + 1) % 3]] - at), q = unit(positions[v[(k + 2) % 3]] - at);
                const float angle = std::acos(std::clamp(glm::dot(p, q), -1.f, 1.f));
                along[v[k]] += t * angle;
                down[v[k]] += b * angle;
            }
        }
    }

    [[nodiscard]] glm::vec4 at(std::size_t i) const
    {
        const auto n = unit(normals[i]);
        const auto t = along[i] - n * glm::dot(n, along[i]);
        if (glm::dot(t, t) < 1e-4f) return glm::vec4{0};
        const auto x = unit(t);
        return {x, glm::dot(glm::cross(n, x), down[i]) > 0 ? -1.f : 1.f};
    }

private:
    static glm::vec3 unit(glm::vec3 v)
    {
        const float length = glm::length(v);
        return length > 1e-12f ? v / length : glm::vec3{0};
    }
};

} // namespace av::render::tangents
