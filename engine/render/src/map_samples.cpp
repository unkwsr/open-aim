#include "av/render/static_map.hpp"

#include "map_data.hpp"
#include "map_pvs.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <set>

namespace av {
namespace {

using namespace map_detail;
using Float3 = std::array<float, 3>;

constexpr float bin_size = 4;
constexpr float eye_height = 1.6f;
constexpr float headroom = 1.7f;
constexpr float floor_slope = .7f;

struct Triangle {
    Float3 a;
    Float3 b;
    Float3 c;
};

struct Hit {
    float y{};
    bool floor{};
};

class FloorGrid {
public:
    explicit FloorGrid(const Geometry& geometry)
    {
        lo_ = {1e30f, 1e30f};
        std::array<float, 2> hi{-1e30f, -1e30f};
        for (const auto& vertex : geometry.vertices) {
            lo_[0] = std::min(lo_[0], vertex.surface.position[0]);
            lo_[1] = std::min(lo_[1], vertex.surface.position[2]);
            hi[0] = std::max(hi[0], vertex.surface.position[0]);
            hi[1] = std::max(hi[1], vertex.surface.position[2]);
        }
        width_ = static_cast<int>((hi[0] - lo_[0]) / bin_size) + 1;
        depth_ = static_cast<int>((hi[1] - lo_[1]) / bin_size) + 1;
        bins_.resize(static_cast<std::size_t>(width_) * depth_);
        for (std::size_t i = 0; i + 2 < geometry.indices.size(); i += 3) {
            const auto position = [&](std::size_t k) {
                return geometry.vertices[geometry.indices[i + k]].surface.position;
            };
            const Triangle triangle{position(0), position(1), position(2)};
            const auto index = static_cast<unsigned>(triangles_.size());
            triangles_.push_back(triangle);
            const auto low = [&](unsigned axis) {
                return std::min({triangle.a[axis], triangle.b[axis], triangle.c[axis]});
            };
            const auto high = [&](unsigned axis) {
                return std::max({triangle.a[axis], triangle.b[axis], triangle.c[axis]});
            };
            for (int z = cell(low(2), lo_[1], depth_); z <= cell(high(2), lo_[1], depth_); ++z) {
                for (int x = cell(low(0), lo_[0], width_); x <= cell(high(0), lo_[0], width_);
                     ++x) {
                    bins_[static_cast<std::size_t>(z) * width_ + x].push_back(index);
                }
            }
        }
    }

    // Every surface crossing the vertical line through (x, z), floors flagged by slope.
    [[nodiscard]] std::vector<Hit> cast(float x, float z) const
    {
        std::vector<Hit> hits;
        const int bx = cell(x, lo_[0], width_);
        const int bz = cell(z, lo_[1], depth_);
        for (const auto index : bins_[static_cast<std::size_t>(bz) * width_ + bx]) {
            const auto& t = triangles_[index];
            const float d = (t.b[2] - t.c[2]) * (t.a[0] - t.c[0]) +
                            (t.c[0] - t.b[0]) * (t.a[2] - t.c[2]);
            if (std::abs(d) < 1e-9f) {
                continue;
            }
            const float u = ((t.b[2] - t.c[2]) * (x - t.c[0]) +
                             (t.c[0] - t.b[0]) * (z - t.c[2])) / d;
            const float v = ((t.c[2] - t.a[2]) * (x - t.c[0]) +
                             (t.a[0] - t.c[0]) * (z - t.c[2])) / d;
            if (u < 0 || v < 0 || u + v > 1) {
                continue;
            }
            const std::array e1{t.b[0] - t.a[0], t.b[1] - t.a[1], t.b[2] - t.a[2]};
            const std::array e2{t.c[0] - t.a[0], t.c[1] - t.a[1], t.c[2] - t.a[2]};
            const std::array n{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
                               e1[0] * e2[1] - e1[1] * e2[0]};
            const float length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            hits.push_back({u * t.a[1] + v * t.b[1] + (1 - u - v) * t.c[1],
                            length > 0 && std::abs(n[1]) / length > floor_slope});
        }
        return hits;
    }

    [[nodiscard]] bool contains(float x, float z) const
    {
        return x >= lo_[0] && z >= lo_[1] && x < lo_[0] + width_ * bin_size &&
               z < lo_[1] + depth_ * bin_size;
    }

private:
    static int cell(float value, float origin, int count)
    {
        return std::clamp(static_cast<int>(std::floor((value - origin) / bin_size)), 0, count - 1);
    }

    std::array<float, 2> lo_{};
    int width_{};
    int depth_{};
    std::vector<Triangle> triangles_;
    std::vector<std::vector<unsigned>> bins_;
};

}

std::vector<std::array<float, 3>> sample_pvs_eyes(const std::filesystem::path& path,
                                                   unsigned count)
{
    const auto id = path.stem().string();
    const auto pack = assets::read_pack(path);
    const auto lightmap = map_json(pack, id + ".lightmaps.json");
    const auto pvs_data = map_json(pack, id + ".pvs.json");
    const auto geometry = build_geometry(pack.scene, lightmap, pvs_data);
    const Pvs pvs(pvs_data);
    // Only interior cells: the eight horizontal neighbours are baked too, so the sample is
    // not decided by the one cell dilation at the edge of the baked region.
    const auto all_keys = pvs.keys();
    const std::set<std::array<int, 3>> baked(all_keys.begin(), all_keys.end());
    std::vector<std::array<int, 3>> keys;
    for (const auto& key : all_keys) {
        bool interior = true;
        for (int x = -1; x <= 1 && interior; ++x) {
            for (int z = -1; z <= 1 && interior; ++z) {
                interior = baked.contains({key[0] + x, key[1], key[2] + z});
            }
        }
        if (interior) {
            keys.push_back(key);
        }
    }
    const FloorGrid grid(geometry);
    std::mt19937 random(0x5eed);
    std::vector<Float3> result;
    for (unsigned attempt = 0; attempt < count * 400 && result.size() < count; ++attempt) {
        if (keys.empty()) {
            break;
        }
        const auto& key = keys[random() % keys.size()];
        const auto unit = [&] { return static_cast<float>(random() % 10000) / 10000; };
        const float x = (static_cast<float>(key[0]) + unit()) * pvs.cell();
        const float z = (static_cast<float>(key[2]) + unit()) * pvs.cell();
        if (!grid.contains(x, z)) {
            continue;
        }
        const float low = static_cast<float>(key[1]) * pvs.layer() + pvs.eye_offset();
        const float high = low + pvs.layer();
        const auto hits = grid.cast(x, z);
        float best = -1e30f;
        for (const auto& hit : hits) {
            const float eye = hit.y + eye_height;
            if (!hit.floor || eye < low || eye >= high || hit.y <= best) {
                continue;
            }
            const bool blocked = std::ranges::any_of(hits, [&](const Hit& other) {
                return other.y > hit.y + .1f && other.y < hit.y + headroom;
            });
            if (!blocked) {
                best = hit.y;
            }
        }
        if (best > -1e29f) {
            result.push_back({x, best + eye_height, z});
        }
    }
    return result;
}

}
