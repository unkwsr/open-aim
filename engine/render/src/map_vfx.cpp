#include "map_vfx.hpp"

#include "map_data.hpp"

#include <algorithm>
#include <functional>
#include <numeric>
#include <unordered_map>

namespace av::map_detail {

MapVfxSystem::MapVfxSystem(const assets::Pack& pack, const std::string& map)
{
    const auto name = map + ".visual.json";
    if (std::ranges::find(pack.blobs, "aim-maps/" + name, &assets::PackedBlob::name) ==
            pack.blobs.end()) {
        return;
    }
    auto effects = assets::read_map_emitters(map_json(pack, name));
    vertices = {{{-0.5f, -0.5f, 0}, {0, 1}}, {{0.5f, -0.5f, 0}, {1, 1}},
                {{0.5f, 0.5f, 0}, {1, 0}}, {{-0.5f, 0.5f, 0}, {0, 0}}};
    indices = {0, 1, 2, 0, 2, 3};
    std::unordered_map<std::string, std::pair<unsigned, unsigned>> ranges;
    for (auto& data : effects) {
        if (data.mesh.empty()) {
            emitters.push_back({std::move(data), 0, 6});
            continue;
        }
        const auto [range, added] = ranges.try_emplace(data.mesh);
        if (added) {
            const auto mesh = std::ranges::find(pack.scene.meshes, data.mesh, &assets::Mesh::name);
            if (mesh == pack.scene.meshes.end()) {
                throw std::runtime_error("Map VFX mesh is missing: " + data.mesh);
            }
            const auto start = static_cast<unsigned>(indices.size());
            for (const auto& primitive : mesh->primitives) {
                if (primitive.mode != 4) {
                    continue;
                }
                const auto base = static_cast<unsigned>(vertices.size());
                for (const auto& vertex : primitive.vertices) {
                    vertices.push_back({vertex.position, vertex.uv0});
                }
                for (const auto index : primitive.indices) {
                    if (index >= primitive.vertices.size()) {
                        throw std::runtime_error("Map VFX mesh contains an invalid index");
                    }
                    indices.push_back(base + index);
                }
            }
            const auto count = static_cast<unsigned>(indices.size()) - start;
            if (!count || count % 3 != 0) {
                throw std::runtime_error("Map VFX mesh must contain triangles");
            }
            range->second = {start, count};
        }
        emitters.push_back({std::move(data), range->second.first, range->second.second});
    }
}

void MapVfxSystem::update(float seconds, float density, const std::array<float, 3>& eye,
                          const std::array<float, 3>& forward)
{
    draws.clear();
    if (!(density > 0)) {
        return;
    }
    for (unsigned i = 0; i < emitters.size(); ++i) {
        const auto& data = emitters[i].data;
        const auto append = [&](float age) {
            Draw draw{data.position, age, 0, i};
            for (std::size_t axis = 0; axis < draw.position.size(); ++axis) {
                draw.position[axis] += data.velocity[axis] * age;
                draw.depth += (draw.position[axis] - eye[axis]) * forward[axis];
            }
            draws.push_back(draw);
        };
        if (data.mesh.empty()) {
            append(0);
        } else {
            const float period = 1 / (data.rate * std::min(density, 1.0f));
            const float first_age = std::fmod(seconds, period);
            for (float age = first_age; age < data.lifetime; age += period) {
                append(age);
            }
        }
    }
    std::stable_sort(draws.begin(), draws.end(), [](const Draw& a, const Draw& b) {
        return a.depth > b.depth;
    });
}

}
