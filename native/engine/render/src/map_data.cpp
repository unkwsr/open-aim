#include "map_data.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <set>
#include <array>
#include <unordered_map>
#include <unordered_set>

namespace av {

std::array<float, 3> map_forward(float yaw, float pitch)
{
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch),
            -std::cos(yaw) * std::cos(pitch)};
}

namespace map_detail {
namespace {

using Float2 = std::array<float, 2>;
using Float3 = std::array<float, 3>;
using Float4 = std::array<float, 4>;

template<std::size_t N, typename Transform>
void transform_vector(std::array<float, N>& value, Transform transform)
{
    XMFLOAT3 result;
    XMStoreFloat3(&result, transform(XMVectorSet(value[0], value[1], value[2], 0)));
    std::copy_n(&result.x, 3, value.begin());
}

struct Placement {
    int atlas{-1};
    Float2 scale{1, 1};
    Float2 offset{};
};

// openVaim app/site/next/js/BiMsX6Xn.js:4178-4190,4213 (f74986c), XP, jP and iA.
Placement placement(const assets::Scene& scene, unsigned node, const json& metadata)
{
    if (metadata.is_null() || !metadata.contains("inst")) {
        return {};
    }
    const auto& table = metadata.at("inst");
    for (int depth = 0; node < scene.nodes.size() && depth < 8; ++depth) {
        const auto& source = scene.nodes[node];
        const auto hash = source.name.rfind('#');
        if (hash != std::string::npos && hash + 1 < source.name.size()) {
            const auto id = source.name.substr(hash + 1);
            if (id.find_first_not_of("0123456789") == std::string::npos) {
                const auto it = table.find(id);
                if (it != table.end()) {
                    return {it->at("a").get<int>(), it->at("cs").get<Float2>(),
                            it->at("cb").get<Float2>()};
                }
                break;
            }
        }
        node = source.parent;
    }
    return {};
}

std::string batch_name(const assets::Scene& scene, unsigned node)
{
    const auto& name = scene.nodes[node].name;
    while (node < scene.nodes.size()) {
        const auto& current = scene.nodes[node];
        if (current.name.find('#') != std::string::npos) {
            return current.name;
        }
        node = current.parent;
    }
    return name;
}

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return text;
}

// openVaim app/site/local/map-performance-detail.mjs:3-4,8-11 (f74986c), DECORATION, KEEP
// and isDisposableMapDetail. The default load removes small decoration meshes.
bool disposable_name(const std::string& name)
{
    constexpr std::array decoration{"grass_", "papers_", "trashground_", "clothes_", "clothing_",
        "vegetation_", "plant_", "plants_", "foliage_", "plushie_", "book_", "books_",
        "bottle_", "bottles_", "scrolls_"};
    constexpr std::array keep{"wall", "hedge", "trunk", "tree", "collision", "barrier", "cover",
        "platform", "groundchunk", "climb", "rope", "clothesrack", "coatrack", "shelf",
        "shelves", "planter", "pot_", "potted_", "container"};
    const auto text = lower(name);
    return std::ranges::any_of(decoration, [&](const char* prefix) {
               return text.starts_with(prefix);
           }) &&
           !std::ranges::any_of(keep, [&](const char* part) {
               return text.find(part) != std::string::npos;
           });
}

// Three.js Sphere.applyMatrix4 on a geometry bounding sphere: box centre, farthest vertex,
// scaled by the largest column length of the world matrix.
float world_sphere_radius(const assets::Primitive& primitive, const XMFLOAT4X4& world)
{
    Float3 low{1e30f, 1e30f, 1e30f};
    Float3 high{-1e30f, -1e30f, -1e30f};
    for (const auto& vertex : primitive.vertices) {
        for (unsigned axis = 0; axis < 3; ++axis) {
            low[axis] = std::min(low[axis], vertex.position[axis]);
            high[axis] = std::max(high[axis], vertex.position[axis]);
        }
    }
    const Float3 center{(low[0] + high[0]) / 2, (low[1] + high[1]) / 2, (low[2] + high[2]) / 2};
    float radius2 = 0;
    for (const auto& vertex : primitive.vertices) {
        float d2 = 0;
        for (unsigned axis = 0; axis < 3; ++axis) {
            const float d = vertex.position[axis] - center[axis];
            d2 += d * d;
        }
        radius2 = std::max(radius2, d2);
    }
    const float scale2 = std::max({
        world._11 * world._11 + world._12 * world._12 + world._13 * world._13,
        world._21 * world._21 + world._22 * world._22 + world._23 * world._23,
        world._31 * world._31 + world._32 * world._32 + world._33 * world._33});
    return std::sqrt(radius2 * scale2);
}

// The Three.js object name used by the detail filter: the nearest named lightmap instance
// (a name with #), else the node name for one primitive or the mesh name for several.
std::string detail_name(const assets::Scene& scene, const assets::Mesh& mesh, unsigned node,
                        bool several)
{
    for (auto id = node; id < scene.nodes.size(); id = scene.nodes[id].parent) {
        if (scene.nodes[id].name.find('#') != std::string::npos) {
            return scene.nodes[id].name;
        }
    }
    return several || scene.nodes[node].name.empty() ? mesh.name : scene.nodes[node].name;
}

struct Instance {
    const assets::Primitive* primitive;
    XMFLOAT4X4 world;
    Placement lightmap;
    std::string name;
    float determinant;
    // Depth first scene order of the node and primitive, like Three.js traversal.
    std::uint64_t order;
};

// Depth first order of every node, roots in listed order, children by node index.
std::vector<unsigned> scene_order(const assets::Scene& scene)
{
    std::vector<std::vector<unsigned>> kids(scene.nodes.size());
    std::vector<unsigned> roots = scene.roots;
    for (unsigned id = 0; id < scene.nodes.size(); ++id) {
        const auto parent = scene.nodes[id].parent;
        if (parent < kids.size()) {
            kids[parent].push_back(id);
        } else if (scene.roots.empty()) {
            roots.push_back(id);
        }
    }
    std::vector<unsigned> order(scene.nodes.size());
    unsigned next = 0;
    std::vector<unsigned> stack(roots.rbegin(), roots.rend());
    while (!stack.empty()) {
        const auto id = stack.back();
        stack.pop_back();
        if (id >= order.size()) {
            continue;
        }
        order[id] = next++;
        stack.insert(stack.end(), kids[id].rbegin(), kids[id].rend());
    }
    return order;
}

std::string batch_key(const std::string& name, const std::string& material,
                      std::size_t instances, std::size_t triangles)
{
    return (instances > 1 ? "al-batch:" : "") + name + '|' + material + '|' +
           std::to_string(instances) + '|' + std::to_string(triangles);
}

void append_geometry(Geometry& output, Batch& batch, const Instance& instance)
{
    const auto& primitive = *instance.primitive;
    const auto matrix = XMLoadFloat4x4(&instance.world);
    const auto normals = XMMatrixTranspose(XMMatrixInverse(nullptr, matrix));
    const bool mirrored = instance.determinant < 0;
    const auto base = static_cast<unsigned>(output.vertices.size());
    for (auto vertex : primitive.vertices) {
        transform_vector(vertex.position, [&](FXMVECTOR value) {
            return XMVector3TransformCoord(value, matrix);
        });
        transform_vector(vertex.normal, [&](FXMVECTOR value) {
            return XMVector3Normalize(XMVector3TransformNormal(value, normals));
        });
        transform_vector(vertex.tangent, [&](FXMVECTOR value) {
            return XMVector3Normalize(XMVector3TransformNormal(value, matrix));
        });
        if (mirrored) {
            vertex.tangent[3] = -vertex.tangent[3];
        }
        const auto& lm = instance.lightmap;
        output.vertices.push_back({vertex, {vertex.uv1[0] * lm.scale[0] + lm.offset[0],
                                            vertex.uv1[1] * lm.scale[1] + lm.offset[1]}});
    }
    const auto old_end = output.indices.size();
    for (const auto index : primitive.indices) {
        output.indices.push_back(base + index);
    }
    if (mirrored) {
        for (auto i = old_end; i + 2 < output.indices.size(); i += 3) {
            std::swap(output.indices[i + 1], output.indices[i + 2]);
        }
    }
    BoundingBox bounds;
    const auto& pos = output.vertices[base].surface.position;
    XMFLOAT3 first{pos[0], pos[1], pos[2]};
    auto low = XMLoadFloat3(&first);
    auto high = low;
    for (auto i = static_cast<std::size_t>(base) + 1; i < output.vertices.size(); ++i) {
        const auto& v = output.vertices[i].surface.position;
        const auto point = XMVectorSet(v[0], v[1], v[2], 0);
        low = XMVectorMin(low, point);
        high = XMVectorMax(high, point);
    }
    BoundingBox::CreateFromPoints(bounds, low, high);
    if (batch.count == 0) {
        batch.box = bounds;
    } else {
        BoundingBox::CreateMerged(batch.box, batch.box, bounds);
    }
    batch.count += static_cast<unsigned>(output.indices.size() - old_end);
}

Float3 color(const json& value)
{
    const auto rgb = value.get<Float3>();
    return {srgb_to_linear(rgb[0] / 255), srgb_to_linear(rgb[1] / 255),
            srgb_to_linear(rgb[2] / 255)};
}

}

json map_json(const assets::Pack& pack, const std::string& name)
{
    const auto it = std::ranges::find(pack.blobs, "aim-maps/" + name, &assets::PackedBlob::name);
    if (it == pack.blobs.end()) {
        throw std::runtime_error("Map pack is missing " + name);
    }
    const auto* bytes = reinterpret_cast<const char*>(it->bytes.data());
    return json::parse(bytes, bytes + it->bytes.size());
}

const assets::Texture* find_image(const assets::Pack& pack, const std::string& name)
{
    const auto it = std::ranges::find(pack.images, "aim-maps/" + name, &assets::PackedImage::name);
    return it == pack.images.end() ? nullptr : &it->texture;
}

// baked-map-ao-v1: the importer stores each atlas's AO bake beside its irradiance image.
std::string ao_image_name(const std::string& irr_name)
{
    const auto dot = irr_name.find_last_of('.');
    return dot == std::string::npos ? irr_name + ".ao.png" : irr_name.substr(0, dot) + ".ao.png";
}

std::vector<Atlas> read_atlases(const assets::Pack& pack, const json& metadata)
{
    if (metadata.is_null() || !metadata.contains("atlases")) {
        return {};
    }
    const auto& atlases = metadata.at("atlases");
    std::vector<Atlas> result(atlases.size());
    for (const auto& [id, atlas] : atlases.items()) {
        auto& dest = result.at(std::stoul(id));
        const auto irr_name = atlas.at("irr").get<std::string>();
        dest = {find_image(pack, irr_name),
                find_image(pack, atlas.at("sh").get<std::string>()),
                find_image(pack, ao_image_name(irr_name)),
                atlas.value("K", metadata.at("K").get<float>()),
                metadata.at("shRange").get<float>(), metadata.at("shL0").get<float>(),
                metadata.value("encoding", "") == "packed-exponent-alpha-v1"};
        if (!dest.irradiance || !dest.sh) {
            throw std::runtime_error("Incomplete lightmap atlas " + id);
        }
    }
    return result;
}

// sunset-blotch-v1 (16 Dec 2026): ported from xBambooz/aimval e5948cfd.
assets::Texture prefilter_lightmap_charts(const assets::Texture& source, const json& metadata,
                                          int atlas, bool srgb, int max_radius)
{
    assets::Texture result = source;
    if (result.format != assets::TextureFormat::rgba8 || result.mips.empty()) {
        return result;
    }
    auto& mip = result.mips.front();
    const int width = static_cast<int>(mip.width);
    const int height = static_cast<int>(mip.height);
    if (width < 2 || height < 2 ||
        mip.bytes.size() != static_cast<std::size_t>(width) * height * 4 ||
        !metadata.is_object() || !metadata.contains("inst") || !metadata.at("inst").is_object()) {
        return result;
    }
    std::set<std::tuple<int, int, int, int>> seen;
    for (const auto& [key, inst] : metadata.at("inst").items()) {
        (void)key;
        if (!inst.is_object() || inst.value("a", -1) != atlas ||
            !inst.contains("cs") || !inst.contains("cb")) {
            continue;
        }
        int x{}, y{}, w{}, h{};
        try {
            const auto cs = inst.at("cs").get<std::array<float, 2>>();
            const auto cb = inst.at("cb").get<std::array<float, 2>>();
            x = static_cast<int>(std::lround(cb[0] * width));
            y = static_cast<int>(std::lround(cb[1] * height));
            w = static_cast<int>(std::lround(cs[0] * width));
            h = static_cast<int>(std::lround(cs[1] * height));
        } catch (const json::exception&) {
            continue;
        }
        if (w < 2 || h < 2 || x < 0 || y < 0 || x + w > width || y + h > height ||
            !seen.emplace(x, y, w, h).second) {
            continue;
        }
        const int radius = std::clamp(std::min(w, h) / 4, 1, max_radius);
        const auto to_linear = [&](std::uint8_t value) {
            if (!srgb) {
                return static_cast<float>(value);
            }
            const float c = value / 255.0f;
            const float linear = c <= .04045f ? c / 12.92f : std::pow((c + .055f) / 1.055f, 2.4f);
            return linear * 255.0f;
        };
        const auto from_linear = [&](float value) {
            value = std::clamp(value, 0.0f, 255.0f);
            if (!srgb) {
                return static_cast<std::uint8_t>(std::lround(value));
            }
            const float c = value / 255.0f;
            const float encoded = c <= .0031308f ? c * 12.92f
                                                 : 1.055f * std::pow(c, 1.0f / 2.4f) - .055f;
            return static_cast<std::uint8_t>(std::clamp(
                static_cast<int>(std::lround(encoded * 255.0f)), 0, 255));
        };
        const auto sample = [&](int px, int py, int channel) {
            return to_linear(mip.bytes[(static_cast<std::size_t>(y + py) * width + x + px) * 4 +
                                       channel]);
        };
        // Keep alpha untouched: in packed atlases it stores the log2 K exponent, not color.
        std::vector<float> rows(static_cast<std::size_t>(w) * h * 3);
        for (int row = 0; row < h; ++row) {
            for (int channel = 0; channel < 3; ++channel) {
                int low = 0;
                int high = std::min(w - 1, radius);
                float sum = 0;
                for (int col = low; col <= high; ++col) {
                    sum += sample(col, row, channel);
                }
                for (int col = 0; col < w; ++col) {
                    rows[(static_cast<std::size_t>(row) * w + col) * 3 + channel] =
                        sum / static_cast<float>(high - low + 1);
                    const int remove = col - radius;
                    if (remove >= 0) {
                        sum -= sample(remove, row, channel);
                    }
                    const int add = col + radius + 1;
                    if (add < w) {
                        sum += sample(add, row, channel);
                    }
                    low = std::max(0, col + 1 - radius);
                    high = std::min(w - 1, col + 1 + radius);
                }
            }
        }
        for (int col = 0; col < w; ++col) {
            for (int channel = 0; channel < 3; ++channel) {
                int low = 0;
                int high = std::min(h - 1, radius);
                float sum = 0;
                for (int row = low; row <= high; ++row) {
                    sum += rows[(static_cast<std::size_t>(row) * w + col) * 3 + channel];
                }
                for (int row = 0; row < h; ++row) {
                    const auto value = from_linear(
                        sum / static_cast<float>(high - low + 1));
                    mip.bytes[(static_cast<std::size_t>(y + row) * width + x + col) * 4 +
                              channel] = value;
                    const int remove = row - radius;
                    if (remove >= 0) {
                        sum -= rows[(static_cast<std::size_t>(remove) * w + col) * 3 + channel];
                    }
                    const int add = row + radius + 1;
                    if (add < h) {
                        sum += rows[(static_cast<std::size_t>(add) * w + col) * 3 + channel];
                    }
                    low = std::max(0, row + 1 - radius);
                    high = std::min(h - 1, row + 1 + radius);
                }
            }
        }
    }
    return result;
}

BoundingBox instance_bounds(const Instance& instance)
{
    XMVECTOR low{}, high{};
    bool first = true;
    const auto world = XMLoadFloat4x4(&instance.world);
    for (const auto& vertex : instance.primitive->vertices) {
        const auto& position = vertex.position;
        const auto point = XMVector3TransformCoord(
            XMVectorSet(position[0], position[1], position[2], 1), world);
        if (first) {
            low = high = point;
            first = false;
        } else {
            low = XMVectorMin(low, point);
            high = XMVectorMax(high, point);
        }
    }
    BoundingBox box;
    BoundingBox::CreateFromPoints(box, low, high);
    return box;
}

// The pack carries legacy and current copies of some map meshes at the same bounds,
// with different baked lightmaps and tinted vertex colors. Drawing both makes them z-fight
// into a dotted pattern on flat walls, so a legacy copy is dropped when a current copy of
// the same material occupies the same bounds. See openVaim app/site/next/js/BiMsX6Xn.js:4221
// (f74986c), bF, which fans overlapping meshes apart instead.
struct DuplicateGroup {
    BoundingBox box;
    std::vector<std::size_t> members;
};

constexpr float duplicate_tolerance = .02f;

void drop_legacy_duplicates(const assets::Scene& scene,
                            std::vector<std::pair<std::tuple<unsigned, unsigned, int, bool>,
                                                  Instance>>& instances)
{
    std::map<std::string, std::vector<DuplicateGroup>> groups;
    for (std::size_t i = 0; i < instances.size(); ++i) {
        const auto& instance = instances[i].second;
        const auto box = instance_bounds(instance);
        const auto material = instance.primitive->material;
        const std::string name = material < scene.materials.size()
            ? scene.materials[material].name : std::string{};
        if (name.empty()) {
            continue;
        }
        auto& candidates = groups[name];
        const auto same_bounds = [&](const BoundingBox& other) {
            return std::abs(box.Center.x - other.Center.x) <= duplicate_tolerance &&
                   std::abs(box.Center.y - other.Center.y) <= duplicate_tolerance &&
                   std::abs(box.Center.z - other.Center.z) <= duplicate_tolerance &&
                   std::abs(box.Extents.x - other.Extents.x) <= duplicate_tolerance &&
                   std::abs(box.Extents.y - other.Extents.y) <= duplicate_tolerance &&
                   std::abs(box.Extents.z - other.Extents.z) <= duplicate_tolerance;
        };
        const auto found = std::ranges::find_if(candidates,
            [&](const DuplicateGroup& group) { return same_bounds(group.box); });
        if (found == candidates.end()) {
            candidates.push_back({box, {i}});
        } else {
            found->members.push_back(i);
        }
    }
    std::vector<bool> drop(instances.size(), false);
    for (const auto& family : groups | std::views::values) {
        for (const auto& group : family) {
            if (group.members.size() < 2) {
                continue;
            }
            const bool current = std::ranges::any_of(group.members, [&](std::size_t index) {
                return instances[index].second.name.find("__c") == std::string::npos;
            });
            if (!current) {
                continue;
            }
            for (const auto index : group.members) {
                if (instances[index].second.name.find("__c") != std::string::npos) {
                    drop[index] = true;
                }
            }
        }
    }
    std::vector<std::pair<std::tuple<unsigned, unsigned, int, bool>, Instance>> kept;
    kept.reserve(instances.size());
    for (std::size_t i = 0; i < instances.size(); ++i) {
        if (!drop[i]) {
            kept.push_back(std::move(instances[i]));
        }
    }
    instances = std::move(kept);
}

Geometry build_geometry(const assets::Scene& scene, const json& metadata, const json& pvs,
                        bool remove_details, const json* object_pvs)
{
    // openVaim app/site/next/js/BiMsX6Xn.js:4221 (f74986c), uF and pU.
    using SourceKey = std::tuple<unsigned, unsigned, int, bool>;
    std::vector<std::pair<SourceKey, Instance>> instances;
    std::map<SourceKey, std::vector<Instance>> source_batches;
    std::vector<unsigned> children(scene.nodes.size());
    for (const auto& node : scene.nodes) {
        if (node.parent < children.size()) {
            ++children[node.parent];
        }
    }
    const auto dfs = scene_order(scene);
    for (unsigned id = 0; id < scene.nodes.size(); ++id) {
        const auto& node = scene.nodes[id];
        if (node.mesh >= scene.meshes.size()) {
            continue;
        }
        const auto lm = placement(scene, id, metadata);
        XMFLOAT4X4 matrix(node.world.data());
        const float determinant = XMVectorGetX(XMMatrixDeterminant(XMLoadFloat4x4(&matrix)));
        if (determinant == 0) {
            continue;
        }
        const auto& mesh = scene.meshes[node.mesh];
        for (unsigned i = 0; i < mesh.primitives.size(); ++i) {
            const auto& primitive = mesh.primitives[i];
            if (primitive.mode != 4 || primitive.indices.empty() || primitive.vertices.empty()) {
                continue;
            }
            // openVaim 1.5.0 aimrush1 has primitives whose positions are NaN (their glTF
            // bounds were written as null). three.js draws nothing for them, so skip them.
            if (std::ranges::any_of(primitive.vertices, [](const auto& v) {
                    return !std::isfinite(v.position[0] + v.position[1] + v.position[2]);
                })) {
                continue;
            }
            if (remove_details && !(mesh.primitives.size() == 1 && children[id]) &&
                disposable_name(detail_name(scene, mesh, id, mesh.primitives.size() > 1)) &&
                world_sphere_radius(primitive, matrix) <= 2.5f) {
                continue;
            }
            instances.emplace_back(SourceKey{node.mesh, i, lm.atlas, determinant < 0},
                                   Instance{&primitive, matrix, lm, batch_name(scene, id),
                                            determinant,
                                            static_cast<std::uint64_t>(dfs[id]) * 4096 + i});
        }
    }
    drop_legacy_duplicates(scene, instances);
    for (auto& [key, instance] : instances) {
        source_batches[key].push_back(std::move(instance));
    }

    // openVaim app/site/next/js/BiMsX6Xn.js:4221 (f74986c), mU: a group takes every baked index
    // that shares its name, material, instance count and triangle count.
    // Maps without a bake (openVaim 1.5.0 aimrush1, aimrush2, fastreflex) ship null.
    std::unordered_map<std::string, std::vector<unsigned>> pvs_indices;
    if (!pvs.is_null()) {
        const auto& pvs_batches = pvs.at("batches");
        for (unsigned i = 0; i < pvs_batches.size(); ++i) {
            pvs_indices[pvs_batches[i].get<std::string>()].push_back(i);
        }
    }
    std::unordered_set<std::string> matched;

    // Keep material draws local enough that frustum culling can reject offscreen geometry.
    constexpr float batch_cell = 18;
    // The last element is the first baked index of the group, which identifies its index list.
    using DrawKey = std::tuple<unsigned, int, int, int, int, unsigned>;
    std::map<DrawKey, std::vector<const Instance*>> draws;
    constexpr unsigned untracked = assets::no_index;
    std::map<unsigned, const std::vector<unsigned>*> index_lists;

    // openVaim app/site/next/js/BiMsX6Xn.js:4221 (f74986c), fF and uF: groups are keyed by
    // geometry, material, mirroring and atlas in scene order. Two or more instances keep their
    // own name. Single instances that share a material and atlas merge under one name.
    struct Group {
        const std::vector<Instance>* instances;
        const Instance* first;
    };
    std::vector<Group> groups;
    for (const auto& entry : source_batches) {
        const auto& instances = entry.second;
        groups.push_back({&instances, &*std::ranges::min_element(instances, {},
                                                                 &Instance::order)});
    }
    std::ranges::sort(groups, {}, [](const Group& group) { return group.first->order; });
    const auto material_of = [&](const Group& group) {
        const auto index = group.first->primitive->material;
        return index < scene.materials.size() ? scene.materials[index] : assets::Material{};
    };
    std::map<const Group*, std::string> pvs_names;
    std::map<std::pair<unsigned, int>, std::vector<const Group*>> singles;
    for (const auto& group : groups) {
        const auto& primitive = *group.first->primitive;
        if (group.instances->size() > 1) {
            pvs_names[&group] = batch_key(group.first->name, material_of(group).name,
                                          group.instances->size(), primitive.indices.size() / 3);
        } else {
            singles[{primitive.material, group.first->lightmap.atlas}].push_back(&group);
        }
    }
    for (const auto& [bucket, members] : singles) {
        const auto& lead = *members.front();
        std::size_t triangles = 0;
        for (const auto* member : members) {
            triangles += member->first->primitive->indices.size() / 3;
        }
        const auto name = material_of(lead).name;
        const auto text = members.size() > 1
            ? "al-merged:" + lead.first->name + '|' + name + "|1|" + std::to_string(triangles)
            : lead.first->name + '|' + name + "|1|" + std::to_string(triangles);
        for (const auto* member : members) {
            pvs_names[member] = text;
        }
    }
    for (const auto& group : groups) {
        const auto& instances = *group.instances;
        const auto& primitive = *group.first->primitive;
        const auto material = primitive.material;
        const auto match = pvs_indices.find(pvs_names.at(&group));
        unsigned bit = untracked;
        if (match != pvs_indices.end()) {
            matched.insert(match->first);
            bit = match->second.front();
            index_lists[bit] = &match->second;
        }
        for (const auto& instance : instances) {
            const auto& world = instance.world;
            const auto cell = [](float value) { return static_cast<int>(std::floor(value /
                                                                                   batch_cell)); };
            const DrawKey draw{material, instance.lightmap.atlas, cell(world._41),
                               cell(world._42), cell(world._43), bit};
            draws[draw].push_back(&instance);
        }
    }

    // object-pvs-native-v1 (web app/site/local/map-object-pvs.mjs): the bake names each object by
    // its map node (the same name as Instance::name); parts of one node in several draw groups get
    // "~n". The web batching changed after the bake (al-cluster, al-texarray), so objects are
    // matched by node name, not batch: a piece is visible when any baked part of its node is.
    std::unordered_map<const Instance*, int> object_of;
    std::vector<std::vector<int>> object_sets;
    unsigned objects_total = 0, objects_matched = 0;
    if (object_pvs && object_pvs->is_object() && object_pvs->contains("objects")) {
        const auto& names = object_pvs->at("objects");
        std::unordered_map<std::string, int> set_of;
        for (int k = 0; k < static_cast<int>(names.size()); ++k) {
            auto name = names[k].get<std::string>();
            const auto tilde = name.rfind('~');
            if (tilde != std::string::npos && tilde + 1 < name.size() &&
                std::all_of(name.begin() + tilde + 1, name.end(),
                            [](char c) { return c >= '0' && c <= '9'; })) {
                name.resize(tilde);
            }
            const auto [it, added] = set_of.try_emplace(name, static_cast<int>(object_sets.size()));
            if (added) object_sets.emplace_back();
            object_sets[static_cast<std::size_t>(it->second)].push_back(k);
        }
        for (const auto& group : groups) {
            for (const auto& instance : *group.instances) {
                ++objects_total;
                const auto found = set_of.find(instance.name);
                if (found == set_of.end()) continue;
                object_of[&instance] = found->second;
                ++objects_matched;
            }
        }
    }

    Geometry result;
    result.objects_total = objects_total;
    result.objects_matched = objects_matched;
    result.object_sets = std::move(object_sets);
    for (const auto& [key, instances] : draws) {
        const auto [material, atlas, x, y, z, bits] = key;
        Batch batch;
        batch.material = material;
        batch.atlas = atlas;
        batch.start = static_cast<unsigned>(result.indices.size());
        if (bits != untracked) {
            batch.pvs_bits = *index_lists.at(bits);
        }
        {
            const auto& first = *instances.front();
            const auto id = first.primitive->material;
            batch.label = first.name + " | " +
                (id < scene.materials.size() ? scene.materials[id].name : std::string{"none"});
        }
        for (const auto* instance : instances) {
            const auto at = static_cast<unsigned>(result.indices.size());
            append_geometry(result, batch, *instance);
            if (!object_of.empty()) {
                const auto found = object_of.find(instance);
                batch.objects.push_back({at, static_cast<unsigned>(result.indices.size()) - at,
                                         found == object_of.end() ? -1 : found->second});
            }
        }
        result.batches.push_back(std::move(batch));
    }
    result.pvs_total = static_cast<unsigned>(pvs_indices.size());
    result.pvs_unmatched = result.pvs_total - static_cast<unsigned>(matched.size());
    return result;
}

float srgb_to_linear(float value)
{
    return value < 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

// openVaim app/site/next/js/BiMsX6Xn.js:4164,4221 (f74986c), dL, HF, zF and VF.
Lighting read_lighting(const json& metadata)
{
    constexpr float radians = std::numbers::pi_v<float> / 180;
    Lighting result;
    result.sun.direction = {0.25f, 0.8660254f, 0.4330127f};
    result.sun.color = color({255, 227, 198});
    result.sun.intensity = 2.24f;
    result.sky.color = color({249, 252, 255});
    result.sky.intensity = .93f;
    float sun_source_intensity = 0;
    bool found_sky = false;
    for (const auto& src : metadata.at("lights")) {
        if (!src.at("affectsWorld").get<bool>() || !src.at("visible").get<bool>()) {
            continue;
        }
        const auto kind = src.at("kind").get<std::string>();
        const auto loc = src.at("loc").get<Float3>();
        const auto rot = src.at("rot").get<Float3>();
        const float pitch = rot[0] * radians;
        const float yaw = rot[1] * radians;
        Light light;
        light.position = {loc[1] * .01f, loc[2] * .01f, -loc[0] * .01f};
        light.direction = {-std::cos(pitch) * std::sin(yaw), -std::sin(pitch),
                           std::cos(pitch) * std::cos(yaw)};
        light.color = color(src.at("color"));
        light.intensity = src.at("intensity").get<float>();
        // Some maps keep a dim editor directional beside the real sun (Ascent: intensity 1
        // pointing up, listed before the intensity 7 sun), so the brightest one wins
        // (xBambooz/aimval 376c06dc).
        if (kind == "directional" && light.intensity > sun_source_intensity) {
            sun_source_intensity = light.intensity;
            light.intensity *= .45f;
            result.sun = light;
            result.sun_static = src.value("mobility", std::string{"EComponentMobility::Static"}) ==
                "EComponentMobility::Static";
            result.bake_sun_shadows = !result.sun_static && src.value("castShadows", true);
        } else if (kind == "sky" && !found_sky) {
            light.intensity *= .5f * .45f;
            result.sky = light;
            found_sky = true;
        } else if ((kind == "point" || kind == "spot" || kind == "rect") && light.intensity > 0) {
            light.radius = src.at("radius").get<float>() * .01f;
            if (light.radius <= 0) {
                light.radius = 20;
            }
            light.spot = kind == "spot";
            if (light.spot) {
                const float cone = std::clamp(src.at("outerCone").get<float>() * radians, .05f,
                                              std::numbers::pi_v<float> / 2 - .01f);
                light.outer = std::cos(cone);
                light.inner = std::cos(std::clamp(src.at("innerCone").get<float>() * radians,
                                                  0.0f, cone));
            }
            result.locals.push_back(light);
        }
    }
    const auto& fogs = metadata.at("fogs");
    if (!fogs.empty()) {
        const auto& fog = fogs.front();
        result.fog_color = fog.at("color").get<Float3>();
        result.fog_density = fog.at("density").get<float>();
        result.fog_start = fog.at("startDistance").get<float>() * .01f;
        result.fog_opacity = fog.at("maxOpacity").get<float>();
    }
    return result;
}

}
}
