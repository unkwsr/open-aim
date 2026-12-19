#include "terrain_load.hpp"

#include "av/core/path_text.hpp"
#include "av/core/glb.hpp"
#include "av/core/json.hpp"
#include "collision_math.hpp"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <meshoptimizer.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

namespace av::sim {

namespace {

using nlohmann::json;
namespace fs = std::filesystem;
namespace fg = fastgltf;

using Bytes = fg::span<const std::byte>;

Bytes slice(Bytes bytes, std::size_t offset, std::size_t count)
{
    if (offset > bytes.size() || count > bytes.size() - offset) {
        throw std::runtime_error("buffer range is outside the GLB");
    }
    return bytes.subspan(offset, count);
}

Bytes buffer(const fg::Asset& asset, std::size_t index)
{
    return std::visit([](const auto& source) -> Bytes {
        if constexpr (requires { source.bytes; }) {
            return Bytes(source.bytes.data(), source.bytes.size());
        }
        throw std::runtime_error("expected an embedded GLB buffer");
    }, asset.buffers.at(index).data);
}

std::vector<std::byte> decompress(const fg::Asset& asset, const fg::BufferView& view)
{
    using Mode = fg::MeshoptCompressionMode;
    using Filter = fg::MeshoptCompressionFilter;
    const auto& info = *view.meshoptCompression;
    const auto stride = info.byteStride;
    if (stride == 0 || view.byteLength % stride != 0 ||
        view.byteLength / stride != info.count || info.count == 0) {
        throw std::runtime_error("invalid meshopt decoded size");
    }
    const auto input = slice(buffer(asset, info.bufferIndex), info.byteOffset, info.byteLength);
    const auto* bytes = reinterpret_cast<const unsigned char*>(input.data());
    std::vector<std::byte> result(view.byteLength);
    int status = -1;
    switch (info.mode) {
    case Mode::Attributes:
        if (stride <= 256 && stride % 4 == 0) {
            status = meshopt_decodeVertexBuffer(result.data(), info.count, stride,
                                                bytes, input.size());
        }
        break;
    case Mode::Triangles:
        if ((stride == 2 || stride == 4) && info.count % 3 == 0) {
            status = meshopt_decodeIndexBuffer(result.data(), info.count, stride,
                                               bytes, input.size());
        }
        break;
    case Mode::Indices:
        if (stride == 2 || stride == 4) {
            status = meshopt_decodeIndexSequence(result.data(), info.count, stride,
                                                 bytes, input.size());
        }
        break;
    }
    if (status != 0) {
        throw std::runtime_error("meshopt decode failed");
    }
    switch (info.filter) {
    case Filter::None:
        return result;
    case Filter::Octahedral:
        if (stride == 4 || stride == 8) {
            meshopt_decodeFilterOct(result.data(), info.count, stride);
            return result;
        }
        break;
    case Filter::Quaternion:
        if (stride == 8) {
            meshopt_decodeFilterQuat(result.data(), info.count, stride);
            return result;
        }
        break;
    case Filter::Exponential:
        if (stride % 4 == 0) {
            meshopt_decodeFilterExp(result.data(), info.count, stride);
            return result;
        }
        break;
    }
    throw std::runtime_error("invalid meshopt filter stride");
}

struct Views {
    explicit Views(std::size_t count) : decoded(count) {}

    Bytes operator()(const fg::Asset& asset, std::size_t index) const
    {
        const auto& view = asset.bufferViews.at(index);
        if (view.meshoptCompression) {
            auto& bytes = decoded.at(index);
            if (bytes.empty()) {
                bytes = decompress(asset, view);
            }
            return Bytes(bytes.data(), bytes.size());
        }
        return slice(buffer(asset, view.bufferIndex), view.byteOffset, view.byteLength);
    }

    mutable std::vector<std::vector<std::byte>> decoded;
};

void validate_accessor(const fg::Asset& asset, const fg::Accessor& a, const Views& views)
{
    const auto size = fg::getElementByteSize(a.type, a.componentType);
    if (size == 0 || a.count == 0) {
        throw std::runtime_error("invalid GLB accessor");
    }
    const auto check_range = [&](std::size_t view, std::size_t offset, std::size_t count,
                                 std::size_t element, std::size_t stride) {
        const auto bytes = views(asset, view).size();
        if (!element || stride < element || offset > bytes || element > bytes - offset ||
            count - 1 > (bytes - offset - element) / stride) {
            throw std::runtime_error("accessor exceeds its GLB buffer view");
        }
    };
    if (a.bufferViewIndex) {
        const auto view = *a.bufferViewIndex;
        check_range(view, a.byteOffset, a.count, size,
                    asset.bufferViews.at(view).byteStride.value_or(size));
    }
    if (a.sparse) {
        const auto& s = *a.sparse;
        if (s.count == 0 || s.count > a.count) {
            throw std::runtime_error("invalid sparse accessor count");
        }
        const auto index_size = fg::getComponentByteSize(s.indexComponentType);
        check_range(s.indicesBufferView, s.indicesByteOffset, s.count, index_size, index_size);
        check_range(s.valuesBufferView, s.valuesByteOffset, s.count, size, size);
    }
}

struct Geometry {
    std::vector<fg::math::fvec3> vertices;
    std::vector<std::uint32_t> indices;
};

Geometry load_geometry(const fg::Asset& asset, const fg::Primitive& primitive,
                       const fg::Accessor& position, const Views& views)
{
    if (position.type != fg::AccessorType::Vec3) {
        throw std::runtime_error("Invalid collision position accessor");
    }
    validate_accessor(asset, position, views);
    Geometry result;
    result.vertices.reserve(position.count);
    fg::iterateAccessor<fg::math::fvec3>(asset, position, [&](const auto& point) {
        result.vertices.push_back(point);
    }, views);
    if (primitive.indicesAccessor) {
        const auto& a = asset.accessors.at(*primitive.indicesAccessor);
        using Type = fg::ComponentType;
        if (a.type != fg::AccessorType::Scalar || a.normalized ||
            (a.componentType != Type::UnsignedByte && a.componentType != Type::UnsignedShort
             && a.componentType != Type::UnsignedInt)) {
            throw std::runtime_error("Invalid collision index accessor");
        }
        validate_accessor(asset, a, views);
        result.indices.reserve(a.count);
        fg::iterateAccessor<std::uint32_t>(asset, a, [&](std::uint32_t index) {
            if (index >= result.vertices.size()) {
                throw std::runtime_error("Collision index exceeds vertex count");
            }
            result.indices.push_back(index);
        }, views);
    }
    return result;
}

struct ArtMesh {
    const Geometry* primitive;
    std::array<double, 16> matrix;
    Vec3 min;
    Vec3 max;
    std::string name;
    bool collision;
    double quantization;
};

using Matrix = std::array<double, 16>;

json glb_document(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    std::array<unsigned char, 20> header{};
    file.read(reinterpret_cast<char*>(header.data()), header.size());
    if (!file || std::string_view(reinterpret_cast<char*>(header.data()), 4) != "glTF"
        || std::string_view(reinterpret_cast<char*>(header.data() + 16), 4) != "JSON") {
        throw std::runtime_error("Invalid GLB JSON header");
    }
    std::uint32_t length = 0;
    for (int i = 0; i < 4; ++i) {
        length |= static_cast<std::uint32_t>(header[12 + i]) << (i * 8);
    }
    if (length > fs::file_size(path) - header.size()) {
        throw std::runtime_error("GLB JSON extends past end of file");
    }
    std::string bytes(length, '\0');
    file.read(bytes.data(), length);
    if (!file) {
        throw std::runtime_error("Could not read GLB JSON");
    }
    return json::parse(bytes);
}

Matrix multiply(const Matrix& a, const Matrix& b)
{
    Matrix product;
    for (std::size_t col = 0; col < 16; col += 4) {
        for (std::size_t row = 0; row < 4; ++row) {
            product[col + row] = a[row] * b[col] + a[4 + row] * b[col + 1]
                + a[8 + row] * b[col + 2] + a[12 + row] * b[col + 3];
        }
    }
    return product;
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 39378-39432) @f74986c
Matrix local_matrix(const json& node)
{
    if (node.contains("matrix")) {
        return node.at("matrix").get<Matrix>();
    }
    const auto [x, y, z, w] = node.value("rotation", std::array{0.0, 0.0, 0.0, 1.0});
    const auto [sx, sy, sz] = node.value("scale", std::array{1.0, 1.0, 1.0});
    const auto [tx, ty, tz] = node.value("translation", std::array{0.0, 0.0, 0.0});
    const double x2 = x + x;
    const double y2 = y + y;
    const double z2 = z + z;
    const double xx = x * x2;
    const double xy = x * y2;
    const double xz = x * z2;
    const double yy = y * y2;
    const double yz = y * z2;
    const double zz = z * z2;
    const double wx = w * x2;
    const double wy = w * y2;
    const double wz = w * z2;
    return {(1 - (yy + zz)) * sx, (xy + wz) * sx, (xz - wy) * sx, 0,
            (xy - wz) * sy, (1 - (xx + zz)) * sy, (yz + wx) * sy, 0,
            (xz + wy) * sz, (yz - wx) * sz, (1 - (xx + yy)) * sz, 0,
            tx, ty, tz, 1};
}

Vec3 transform(const std::array<double, 16>& m, Vec3 p)
{
    return {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
            m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
            m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
}

Vec3 vertex(const fg::math::fvec3& value, double quantization)
{
    const double x = value[0];
    const double y = value[1];
    const double z = value[2];
    if (quantization > 0) {
        return {std::round(x * quantization) / quantization,
                std::round(y * quantization) / quantization,
                std::round(z * quantization) / quantization};
    }
    return {x, y, z};
}

double quantization(const json& accessor)
{
    if (!accessor.value("normalized", false)) {
        return 0;
    }
    switch (accessor.at("componentType").get<int>()) {
    case 5120: return 127;
    case 5121: return 255;
    case 5122: return 32767;
    case 5123: return 65535;
    default: throw std::runtime_error("Unsupported normalization in terrain art accessor");
    }
}

void expand_bounds(Vec3& min, Vec3& max, Vec3 p)
{
    for (int axis = 0; axis < 3; ++axis) {
        min[axis] = std::min(min[axis], p[axis]);
        max[axis] = std::max(max[axis], p[axis]);
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 42029-42080) @f74986c
void lift_overlapping_surfaces(std::vector<ArtMesh>& meshes)
{
    std::map<double, std::vector<ArtMesh*>> groups;
    for (auto& mesh : meshes) {
        const double plane = std::floor(mesh.max.y / 0.001 + 0.5);
        groups[plane].push_back(&mesh);
    }
    const auto area = [](const ArtMesh& mesh) {
        return (mesh.max.x - mesh.min.x) * (mesh.max.z - mesh.min.z);
    };
    for (auto& [plane, group] : groups) {
        std::ranges::stable_sort(group, [&](const auto* a, const auto* b) {
            const double diff = area(*a) - area(*b);
            return diff != 0 ? diff > 0 : a->name < b->name;
        });
        std::vector<std::size_t> layers(group.size());
        std::vector<bool> used(group.size());
        for (std::size_t i = 1; i < group.size(); ++i) {
            std::fill_n(used.begin(), i + 1, false);
            const auto& a = *group[i];
            for (std::size_t j = 0; j < i; ++j) {
                const auto& b = *group[j];
                if (a.min.x <= b.max.x && a.max.x >= b.min.x
                    && a.min.z <= b.max.z && a.max.z >= b.min.z) {
                    used[layers[j]] = true;
                }
            }
            const auto layer = static_cast<std::size_t>(
                std::find(used.begin(), used.end(), false) - used.begin());
            layers[i] = layer;
            group[i]->matrix[13] += layer * 0.002;
        }
    }
}

// port: app/site/next/js/BiMsX6Xn.js (beautified 41443-41541) @f74986c
std::vector<Triangle> expand_art(const fg::Asset& scene, const json& source,
                                 const std::unordered_set<std::string>& excluded,
                                 const std::unordered_set<std::string>& cables,
                                 std::size_t& cableTriangles)
{
    constexpr double infinity = std::numeric_limits<double>::infinity();
    const Views views(scene.bufferViews.size());
    std::vector<std::vector<Geometry>> decoded(scene.meshes.size());
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        decoded[i].resize(scene.meshes[i].primitives.size());
    }
    std::vector<bool> active(scene.nodes.size());
    std::vector<ArtMesh> meshes;
    const auto visit = [&](auto&& self, std::size_t index, std::string_view parentName,
                           const Matrix& parentMatrix) -> void {
        if (active.at(index)) {
            throw std::runtime_error("Cycle in collision GLB nodes");
        }
        active[index] = true;
        const auto& node = scene.nodes.at(index);
        const auto matrix = multiply(parentMatrix, local_matrix(source.at("nodes").at(index)));
        const auto split = node.name.find('#');
        const auto collisionName = split == std::string::npos ? parentName
                                                             : std::string_view(node.name);
        const auto name = collisionName.empty() ? std::string_view(node.name) : collisionName;
        if (node.meshIndex) {
            const auto& mesh = scene.meshes.at(*node.meshIndex);
            for (std::size_t i = 0; i < mesh.primitives.size(); ++i) {
                const auto& input = mesh.primitives[i];
                const auto position = input.findAttribute("POSITION");
                if (input.type != fg::PrimitiveType::Triangles
                    || position == input.attributes.end()) {
                    continue;
                }
                auto& primitive = decoded[*node.meshIndex][i];
                if (primitive.vertices.empty()) {
                    primitive = load_geometry(scene, input,
                                              scene.accessors.at(position->accessorIndex), views);
                }
                const auto prefix = std::string(name.substr(0, name.find('#')));
                const auto separator = name.find('#');
                const bool eligible = !name.starts_with("VLayer_")
                    && (separator == std::string_view::npos || separator == 0
                        || !excluded.contains(prefix));
                const bool cable = eligible && separator != 0
                    && separator != std::string_view::npos && cables.contains(prefix);
                if (cable) {
                    const auto count = primitive.indices.empty() ? primitive.vertices.size()
                                                                 : primitive.indices.size();
                    cableTriangles += count / 3;
                }
                const auto& meshName = mesh.primitives.size() == 1 ? node.name : mesh.name;
                std::string primitiveName(meshName);
                if (i > 0) {
                    primitiveName += "_" + std::to_string(i);
                }
                const auto& attributes = source.at("meshes").at(*node.meshIndex).at("primitives").at(i)
                    .at("attributes");
                const auto accessorIndex = attributes.at("POSITION").get<std::size_t>();
                const auto& accessor = source.at("accessors").at(accessorIndex);
                // openVaim 1.5.0 aimrush1 has primitives whose positions are all NaN, written
                // with null bounds. They hold no usable triangle, so they add no collision.
                const auto null_bound = [&](const char* key) {
                    const auto it = accessor.find(key);
                    return it != accessor.end() && it->is_array()
                        && std::ranges::any_of(*it, [](const json& v) { return v.is_null(); });
                };
                if (null_bound("min") || null_bound("max")) {
                    continue;
                }
                const double denominator = quantization(accessor);
                ArtMesh item{&primitive, matrix, Vec3(infinity), Vec3(-infinity),
                             std::move(primitiveName), eligible && !cable, denominator};
                Vec3 localMin(infinity);
                Vec3 localMax(-infinity);
                if (accessor.contains("min") && accessor.contains("max")) {
                    const auto min = accessor.at("min").get<std::array<double, 3>>();
                    const auto max = accessor.at("max").get<std::array<double, 3>>();
                    const double scale = denominator > 0 ? 1 / denominator : 1;
                    localMin = Vec3(min[0], min[1], min[2]) * scale;
                    localMax = Vec3(max[0], max[1], max[2]) * scale;
                } else {
                    for (const auto& v : primitive.vertices) {
                        expand_bounds(localMin, localMax, vertex(v, denominator));
                    }
                }
                for (int corner = 0; corner < 8; ++corner) {
                    const Vec3 p(corner & 1 ? localMin.x : localMax.x,
                                 corner & 2 ? localMin.y : localMax.y,
                                 corner & 4 ? localMin.z : localMax.z);
                    const auto world = transform(item.matrix, p);
                    if (!collision_math::finite(world)) {
                        throw std::runtime_error("Nonfinite collision mesh bounds");
                    }
                    expand_bounds(item.min, item.max, world);
                }
                meshes.push_back(std::move(item));
            }
        }
        for (const auto child : node.children) {
            self(self, child, collisionName, matrix);
        }
        active[index] = false;
    };
    constexpr Matrix identity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    for (const auto root : scene.scenes.at(scene.defaultScene.value_or(0)).nodeIndices) {
        visit(visit, root, {}, identity);
    }
    lift_overlapping_surfaces(meshes);
    std::size_t triangleCount = 0;
    for (const auto& item : meshes) {
        if (item.collision) {
            const auto& g = *item.primitive;
            triangleCount += (g.indices.empty() ? g.vertices.size() : g.indices.size()) / 3;
        }
    }
    std::vector<Triangle> triangles;
    triangles.reserve(triangleCount);
    for (const auto& item : meshes) {
        if (!item.collision) {
            continue;
        }
        const auto& m = item.matrix;
        const double determinant = m[0] * (m[5] * m[10] - m[6] * m[9])
            - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]);
        const auto& primitive = *item.primitive;
        const auto& indices = primitive.indices;
        const auto count = indices.empty() ? primitive.vertices.size() : indices.size();
        for (std::size_t i = 0; i + 2 < count; i += 3) {
            Triangle triangle{};
            for (std::size_t corner = 0; corner < 3; ++corner) {
                const auto offset = i + (determinant < 0 && corner > 0 ? 3 - corner : corner);
                const auto index = indices.empty() ? offset : indices[offset];
                const auto world = transform(m, vertex(primitive.vertices.at(index),
                                                       item.quantization));
                constexpr double limit = std::numeric_limits<float>::max();
                if (!(std::abs(world.x) <= limit && std::abs(world.y) <= limit
                      && std::abs(world.z) <= limit)) {
                    throw std::runtime_error("Invalid transformed collision vertex");
                }
                triangle[corner] = glm::vec3(world);
            }
            triangles.push_back(triangle);
        }
    }
    return triangles;
}

// port: app/site/assets/C-Ox_Jol.js (beautified 221-306) @f74986c
std::vector<std::uint8_t> decode_surfaces(const json& table, std::size_t triangleCount)
{
    if (table.at("tris") != triangleCount) {
        throw std::runtime_error("Stale collision surface count");
    }
    const auto& encoded = table.at("runs").get_ref<const std::string&>();
    constexpr std::string_view alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<std::uint8_t> bytes;
    std::uint32_t value = 0;
    int bits = 0;
    const auto tail = encoded.find_last_not_of('=');
    for (const char ch : std::string_view(encoded).substr(0, tail + 1)) {
        const auto symbol = alphabet.find(ch);
        if (symbol >= alphabet.size()) {
            throw std::runtime_error("Invalid encoded surface table");
        }
        value = (value << 6) | static_cast<std::uint32_t>(symbol);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            bytes.push_back(static_cast<std::uint8_t>(value >> bits));
        }
    }
    std::vector<std::uint8_t> result;
    result.reserve(triangleCount);
    for (std::size_t i = 0; i < bytes.size();) {
        std::uint64_t count = 0;
        for (int shift = 0;; shift += 7) {
            if (i >= bytes.size() || shift > 35) {
                throw std::runtime_error("Malformed surface run length");
            }
            const auto byte = bytes[i++];
            count += static_cast<std::uint64_t>(byte & 127) << shift;
            if (byte < 128) {
                break;
            }
        }
        if (i >= bytes.size() || bytes[i] > 7 || count > triangleCount - result.size()) {
            throw std::runtime_error("Invalid surface run");
        }
        result.insert(result.end(), static_cast<std::size_t>(count), bytes[i++]);
    }
    if (result.size() != triangleCount) {
        throw std::runtime_error("Surface runs do not cover art mesh");
    }
    return result;
}

// port: app/site/assets/C-Ox_Jol.js (beautified 282-310) @f74986c
std::vector<std::uint8_t> walk_surfaces(const fs::path& path, const json& doc,
                                         std::size_t triangleCount, std::size_t cableCount)
{
    const auto table = av::read_json(path);
    if (table.at("v") != 1 || table.at("map") != doc.at("map")) {
        return {};
    }
    const auto& projectile = table.at("projectile");
    const auto projectileCount = doc.at("sets").contains("projectile")
        ? doc.at("sets").at("projectile").at("count").get<std::size_t>() : 0;
    if (!projectile.is_array() || projectile.size() != projectileCount
        || std::ranges::any_of(projectile, [](const auto& code) {
            return !code.is_number_integer() || code < 0 || code > 7;
        })) {
        return {};
    }
    if (const auto cable = table.find("cable"); cable != table.end() && !cable->is_null()) {
        (void)decode_surfaces(*cable, cableCount);
    } else if (cableCount != 0) {
        return {};
    }
    return decode_surfaces(table.at("walk"), triangleCount);
}

// port: app/site/_assets/r20261021-1/next/js/map-collision-fixes.mjs (lines 59-82) @f74986c
void exclude_corrode_grass(std::unordered_set<std::string>& excluded)
{
    constexpr int grass01[] = {2208, 2209, 5813, 5814, 5815, 5816, 5817, 5818,
                               5819, 5820, 5895, 5900, 5902, 5907, 5909};
    constexpr int grass02[] = {2347, 5821, 5822, 5823, 5824, 5825, 5826, 5827, 5828,
                               5829, 5830, 5831, 5832, 5833, 5834, 5835, 5892, 5893,
                               5894, 5896, 5897, 5898, 5899, 5901, 5908, 5912};
    constexpr int grass03[] = {2348, 5836, 5837, 5838, 5839, 5840, 5841, 5842, 5843,
                               5844, 5890, 5903, 5904, 5905, 5906, 5910, 5911, 5913};
    const std::array<std::span<const int>, 3> copies{grass01, grass02, grass03};
    for (std::size_t i = 0; i < copies.size(); ++i) {
        const auto prefix = "Ground_GrassClump_0" + std::to_string(i + 1) + "__c";
        for (const int copy : copies[i]) {
            excluded.insert(prefix + std::to_string(copy));
        }
    }
}

struct FileStamp {
    std::uint64_t size = 0;
    std::int64_t mtime = std::numeric_limits<std::int64_t>::min();
    bool ok = false;
};

FileStamp file_stamp(const fs::path& path)
{
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || ec) {
        return {};
    }
    const auto size = fs::file_size(path, ec);
    if (ec) {
        return {};
    }
    const auto time = fs::last_write_time(path, ec);
    if (ec) {
        return {};
    }
    return {size, static_cast<std::int64_t>(time.time_since_epoch().count()), true};
}

struct TerrainCacheHeader {
    std::uint32_t magic = 0x31545641u; // "AVT1"
    std::uint32_t version = 1;
    std::uint64_t docHash = 0;
    std::uint64_t colSize = 0;
    std::int64_t colTime = 0;
    std::uint64_t glbSize = 0;
    std::int64_t glbTime = 0;
    std::uint64_t ropesSize = 0;
    std::int64_t ropesTime = 0;
    std::uint64_t surfacesSize = 0;
    std::int64_t surfacesTime = 0;
    std::uint64_t triCount = 0;
    std::uint64_t surfCount = 0;
};

std::uint64_t hash_terrain_doc(const json& doc)
{
    std::uint64_t h = 14695981039346656037ull;
    const auto mix = [&](std::string_view sv) {
        for (unsigned char c : sv) {
            h ^= c;
            h *= 1099511628211ull;
        }
        h ^= 0xffu;
        h *= 1099511628211ull;
    };
    mix(doc.at("map").get_ref<const std::string&>());
    if (const auto it = doc.find("noCollision"); it != doc.end() && it->is_array()) {
        for (const auto& name : *it) {
            if (name.is_string()) {
                mix(name.get_ref<const std::string&>());
            }
        }
    }
    if (const auto sets = doc.find("sets"); sets != doc.end() && sets->is_object()) {
        if (const auto proj = sets->find("projectile"); proj != sets->end() && proj->is_object()) {
            const auto count = proj->value("count", std::size_t{0});
            mix(std::to_string(count));
        }
    }
    return h;
}

bool read_terrain_cache(const fs::path& cachePath, const TerrainCacheHeader& expected,
                        TerrainArt& out)
{
    std::ifstream in(cachePath, std::ios::binary);
    if (!in) {
        return false;
    }
    TerrainCacheHeader hdr{};
    in.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (!in || hdr.magic != expected.magic || hdr.version != expected.version
        || hdr.docHash != expected.docHash
        || hdr.colSize != expected.colSize || hdr.colTime != expected.colTime
        || hdr.glbSize != expected.glbSize || hdr.glbTime != expected.glbTime
        || hdr.ropesSize != expected.ropesSize || hdr.ropesTime != expected.ropesTime
        || hdr.surfacesSize != expected.surfacesSize || hdr.surfacesTime != expected.surfacesTime
        || hdr.triCount > 20'000'000ull
        || (hdr.surfCount != 0 && hdr.surfCount != hdr.triCount)) {
        return false;
    }
    out.triangles.resize(static_cast<std::size_t>(hdr.triCount));
    out.surfaces.resize(static_cast<std::size_t>(hdr.surfCount));
    if (!out.triangles.empty()) {
        in.read(reinterpret_cast<char*>(out.triangles.data()),
                static_cast<std::streamsize>(out.triangles.size() * sizeof(Triangle)));
    }
    if (!out.surfaces.empty()) {
        in.read(reinterpret_cast<char*>(out.surfaces.data()),
                static_cast<std::streamsize>(out.surfaces.size()));
    }
    return static_cast<bool>(in);
}

void write_terrain_cache(const fs::path& cachePath, TerrainCacheHeader hdr,
                         const TerrainArt& art)
{
    hdr.triCount = art.triangles.size();
    hdr.surfCount = art.surfaces.size();
    auto tmpPath = cachePath;
    tmpPath += ".tmp";
    std::error_code ec;
    {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            return;
        }
        out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
        if (!art.triangles.empty()) {
            out.write(reinterpret_cast<const char*>(art.triangles.data()),
                      static_cast<std::streamsize>(art.triangles.size() * sizeof(Triangle)));
        }
        if (!art.surfaces.empty()) {
            out.write(reinterpret_cast<const char*>(art.surfaces.data()),
                      static_cast<std::streamsize>(art.surfaces.size()));
        }
        out.flush();
        if (!out) {
            out.close();
            fs::remove(tmpPath, ec);
            return;
        }
    }
    fs::rename(tmpPath, cachePath, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
    }
}

}

// port: app/site/next/js/BiMsX6Xn.js (beautified 41533-41542, 43016-43046) @f74986c
TerrainArt load_terrain_art(const fs::path& file, const json& doc)
{
    constexpr std::string_view suffix = ".collision.json";
    const auto filename = file.filename().string();
    if (!filename.ends_with(suffix)) {
        throw std::invalid_argument("Expected a .collision.json sidecar");
    }
    const auto stem = file.parent_path() / filename.substr(0, filename.size() - suffix.size());
    auto glb = stem;
    glb += ".glb";
    auto ropes = stem;
    ropes += ".ropes.json";
    auto surfaces = stem;
    surfaces += ".surfaces.json";
    auto cachePath = stem;
    cachePath += ".terrain.bin";
    const auto colStamp = file_stamp(file);
    const auto glbStamp = file_stamp(glb);
    const auto ropesStamp = file_stamp(ropes);
    const auto surfacesStamp = file_stamp(surfaces);
    TerrainCacheHeader expectedHeader{};
    const bool canCache = colStamp.ok && glbStamp.ok;
    if (canCache) {
        expectedHeader.docHash = hash_terrain_doc(doc);
        expectedHeader.colSize = colStamp.size;
        expectedHeader.colTime = colStamp.mtime;
        expectedHeader.glbSize = glbStamp.size;
        expectedHeader.glbTime = glbStamp.mtime;
        expectedHeader.ropesSize = ropesStamp.ok ? ropesStamp.size : 0;
        expectedHeader.ropesTime = ropesStamp.mtime;
        expectedHeader.surfacesSize = surfacesStamp.ok ? surfacesStamp.size : 0;
        expectedHeader.surfacesTime = surfacesStamp.mtime;
        TerrainArt cached;
        if (read_terrain_cache(cachePath, expectedHeader, cached)) {
            return cached;
        }
    }
    const auto names = doc.value("noCollision", std::vector<std::string>{});
    std::unordered_set<std::string> excluded(names.begin(), names.end());
    if (doc.at("map") == "rook") {
        exclude_corrode_grass(excluded);
    }
    std::unordered_set<std::string> cables;
    if (fs::exists(ropes)) {
        const auto ropeDoc = av::read_json(ropes);
        for (const auto& rope : ropeDoc.at("ropes")) {
            if (auto cable = rope.value("cable", std::string{}); !cable.empty()) {
                cables.insert(std::move(cable));
            }
        }
    }
    fg::GltfFileStream input(glb);
    if (!input.isOpen()) {
        throw std::runtime_error("Cannot open collision GLB " + av::path_text(glb));
    }
    const auto check = [&](fg::Error error) {
        if (error != fg::Error::None) {
            throw std::runtime_error(av::path_text(glb) + ": " + std::string(fg::getErrorMessage(error)));
        }
    };
    fg::Parser parser(fg::Extensions::EXT_meshopt_compression |
                      fg::Extensions::KHR_mesh_quantization |
                      fg::Extensions::KHR_texture_basisu |
                      fg::Extensions::EXT_texture_webp |
                      fg::Extensions::KHR_texture_transform);
    using Category = fg::Category;
    constexpr auto categories = Category::Buffers | Category::BufferViews | Category::Accessors
        | Category::Meshes | Category::Nodes | Category::Scenes | Category::Asset;
    auto parsed = parser.loadGltfBinary(input, glb.parent_path(), fg::Options::None,
                                        categories);
    if (parsed.error() != fg::Error::None) {
        // A 1.5.0 map with null accessor bounds; see av/core/glb.hpp.
        const auto first_error = parsed.error();
        const auto repaired = av::glb_without_null_bounds(av::read_bytes(glb));
        if (!repaired) {
            check(first_error);
        }
        auto retry = fg::GltfDataBuffer::FromBytes(repaired->data(), repaired->size());
        check(retry.error());
        parsed = parser.loadGltfBinary(retry.get(), glb.parent_path(), fg::Options::None,
                                       categories);
    }
    check(parsed.error());
    TerrainArt result;
    std::size_t cableTriangles = 0;
    result.triangles = expand_art(parsed.get(), glb_document(glb), excluded, cables,
                                  cableTriangles);
    if (fs::exists(surfaces)) {
        // Upstream falls back to unlabelled art when the surface bake cannot be used.
        try {
            result.surfaces = walk_surfaces(surfaces, doc, result.triangles.size(),
                                            cableTriangles);
        } catch (const json::exception&) {
        } catch (const std::runtime_error&) {
        }
    }
    if (canCache) {
        write_terrain_cache(cachePath, expectedHeader, result);
    }
    return result;
}

}
