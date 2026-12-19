#include "av/assets/scene.hpp"

#include "av/core/path_text.hpp"
#include "av/assets/image.hpp"
#include "av/core/glb.hpp"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <meshoptimizer.h>
#include <simdjson.h>

#include <algorithm>
#include <filesystem>
#include <map>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace av::assets {
namespace {

namespace fg = fastgltf;

struct Extras {
    std::vector<std::string> nodes;
    std::vector<std::string> materials;
};

void read_extras(simdjson::dom::object* object, std::size_t index, fg::Category category,
                 void* context)
{
    auto& extras = *static_cast<Extras*>(context);
    if (category == fg::Category::Nodes || category == fg::Category::Materials) {
        auto& values = category == fg::Category::Nodes ? extras.nodes : extras.materials;
        if (index >= values.size()) {
            values.resize(index + 1);
        }
        values[index] = simdjson::minify(*object);
    }
}

void check(fg::Error error)
{
    if (error != fg::Error::None) {
        throw std::runtime_error(std::string(fg::getErrorMessage(error)));
    }
}

fg::Parser make_parser(Extras* extras)
{
    fg::Parser parser(fg::Extensions::EXT_meshopt_compression |
                      fg::Extensions::KHR_mesh_quantization |
                      fg::Extensions::KHR_texture_basisu |
                      fg::Extensions::EXT_texture_webp |
                      fg::Extensions::KHR_texture_transform);
    if (extras) {
        parser.setUserPointer(extras);
        parser.setExtrasParseCallback(read_extras);
    }
    return parser;
}

fg::Asset parse(const std::filesystem::path& path, Extras* extras = nullptr)
{
    auto input = fg::GltfDataBuffer::FromPath(path);
    check(input.error());
    auto parser = make_parser(extras);
    auto parsed = parser.loadGltfBinary(input.get(), path.parent_path());
    if (parsed.error() == fg::Error::None) {
        return std::move(parsed.get());
    }
    const auto first_error = parsed.error();
    // A 1.5.0 map with null accessor bounds; see av/core/glb.hpp.
    auto repaired = av::glb_without_null_bounds(av::read_bytes(path));
    if (!repaired) {
        check(first_error);
    }
    if (extras) {
        *extras = {};
    }
    auto retry_input = fg::GltfDataBuffer::FromBytes(repaired->data(), repaired->size());
    check(retry_input.error());
    auto retry_parser = make_parser(extras);
    auto retried = retry_parser.loadGltfBinary(retry_input.get(), path.parent_path());
    check(retried.error());
    return std::move(retried.get());
}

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
    explicit Views(const fg::Asset& asset) : decoded(asset.bufferViews.size())
    {
        for (std::size_t i = 0; i < decoded.size(); ++i) {
            const auto& view = asset.bufferViews[i];
            if (view.meshoptCompression) {
                decoded[i] = decompress(asset, view);
            }
        }
    }

    Bytes operator()(const fg::Asset& asset, std::size_t index) const
    {
        const auto& view = asset.bufferViews.at(index);
        if (view.meshoptCompression) {
            const auto& bytes = decoded[index];
            return Bytes(bytes.data(), bytes.size());
        }
        return slice(buffer(asset, view.bufferIndex), view.byteOffset, view.byteLength);
    }

    std::vector<std::vector<std::byte>> decoded;
};

template <std::size_t N, typename V>
std::array<float, N> to_array(const V& source)
{
    std::array<float, N> result;
    for (std::size_t i = 0; i < N; ++i) {
        result[i] = static_cast<float>(source[i]);
    }
    return result;
}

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

template <std::size_t N, typename V = fg::math::vec<float, N>>
void attribute(const fg::Asset& asset, const fg::Accessor& a, const Views& views,
               std::vector<Vertex>& vertices, std::array<float, N> Vertex::*field)
{
    if (a.count != vertices.size() || a.type != fg::ElementTraits<V>::type) {
        throw std::runtime_error("unexpected GLB vertex attribute shape");
    }
    validate_accessor(asset, a, views);
    fg::iterateAccessorWithIndex<V>(asset, a, [&](const V& v, std::size_t i) {
        vertices[i].*field = to_array<N>(v);
    }, views);
}

Primitive load_primitive(const fg::Asset& asset, const fg::Primitive& source, const Views& views)
{
    const auto position = source.findAttribute("POSITION");
    if (position == source.attributes.end()) {
        throw std::runtime_error("primitive has no POSITION");
    }
    const auto& positions = asset.accessors.at(position->accessorIndex);
    validate_accessor(asset, positions, views);
    Primitive result;
    result.vertices.resize(positions.count);
    result.mode = static_cast<std::uint32_t>(source.type);
    if (source.materialIndex) {
        (void)asset.materials.at(*source.materialIndex);
        result.material = static_cast<std::uint32_t>(*source.materialIndex);
    }
    attribute(asset, positions, views, result.vertices, &Vertex::position);

    for (const auto& entry : source.attributes) {
        const auto& a = asset.accessors.at(entry.accessorIndex);
        if (entry.name == "NORMAL") {
            attribute(asset, a, views, result.vertices, &Vertex::normal);
        } else if (entry.name == "TANGENT") {
            attribute(asset, a, views, result.vertices, &Vertex::tangent);
        } else if (entry.name == "TEXCOORD_0") {
            attribute(asset, a, views, result.vertices, &Vertex::uv0);
        } else if (entry.name == "TEXCOORD_1") {
            attribute(asset, a, views, result.vertices, &Vertex::uv1);
        } else if (entry.name == "COLOR_0") {
            if (a.type == fg::AccessorType::Vec3 && a.count == result.vertices.size()) {
                validate_accessor(asset, a, views);
                fg::iterateAccessorWithIndex<fg::math::fvec3>(
                    asset, a, [&](const auto& v, std::size_t i) {
                        result.vertices[i].color = {v[0], v[1], v[2], 1};
                    }, views);
            } else {
                attribute(asset, a, views, result.vertices, &Vertex::color);
            }
        }
    }

    if (source.indicesAccessor) {
        const auto& a = asset.accessors.at(*source.indicesAccessor);
        if (a.type != fg::AccessorType::Scalar || a.normalized ||
            (a.componentType != fg::ComponentType::UnsignedByte &&
             a.componentType != fg::ComponentType::UnsignedShort &&
             a.componentType != fg::ComponentType::UnsignedInt)) {
            throw std::runtime_error("invalid GLB index accessor");
        }
        validate_accessor(asset, a, views);
        result.indices.reserve(a.count);
        fg::iterateAccessor<std::uint32_t>(asset, a, [&](std::uint32_t index) {
            if (index >= result.vertices.size()) {
                throw std::runtime_error("primitive index exceeds vertex count");
            }
            result.indices.push_back(index);
        }, views);
    } else {
        result.indices.resize(positions.count);
        std::iota(result.indices.begin(), result.indices.end(), 0u);
    }
    return result;
}

std::array<float, 16> matrix(const fg::math::fmat4x4& value)
{
    std::array<float, 16> result;
    for (std::size_t col = 0; col < 4; ++col) {
        for (std::size_t row = 0; row < 4; ++row) {
            result[col * 4 + row] = value[col][row];
        }
    }
    return result;
}

void load_nodes(Scene& scene, const fg::Asset& asset, Extras& extras)
{
    scene.nodes.resize(asset.nodes.size());
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
        const auto& source = asset.nodes[i];
        auto& node = scene.nodes[i];
        node.name = source.name;
        if (source.meshIndex) {
            (void)asset.meshes.at(*source.meshIndex);
            node.mesh = static_cast<std::uint32_t>(*source.meshIndex);
        }
        if (i < extras.nodes.size()) {
            node.extras = std::move(extras.nodes[i]);
        }
        node.local = matrix(fg::getTransformMatrix(source));
        for (const auto child : source.children) {
            auto& target = scene.nodes.at(child);
            if (target.parent != no_index) {
                throw std::runtime_error("node has multiple parents");
            }
            target.parent = static_cast<std::uint32_t>(i);
        }
    }

    std::vector<std::pair<std::size_t, fg::math::fmat4x4>> pending;
    for (std::size_t i = 0; i < scene.nodes.size(); ++i) {
        if (scene.nodes[i].parent == no_index) {
            pending.emplace_back(i, fg::math::fmat4x4());
        }
    }
    if (asset.scenes.empty()) {
        for (const auto& [index, unused] : pending) {
            scene.roots.push_back(static_cast<std::uint32_t>(index));
        }
    } else {
        for (const auto index : asset.scenes.at(asset.defaultScene.value_or(0)).nodeIndices) {
            (void)scene.nodes.at(index);
            scene.roots.push_back(static_cast<std::uint32_t>(index));
        }
    }

    std::size_t visited = 0;
    while (!pending.empty()) {
        const auto [index, parent] = pending.back();
        pending.pop_back();
        const auto& source = asset.nodes[index];
        const auto world = fg::getTransformMatrix(source, parent);
        scene.nodes[index].world = matrix(world);
        ++visited;
        for (const auto child : source.children) {
            pending.emplace_back(child, world);
        }
    }
    if (visited != scene.nodes.size()) {
        throw std::runtime_error("cycle in GLB nodes");
    }
}

class Images {
public:
    Images(Scene& scene, const fg::Asset& asset, const Views& views)
        : scene_(scene), asset_(asset), views_(views)
    {
    }

    TextureSlot slot(const fg::TextureInfo& info, ImageUsage usage)
    {
        const auto& source = asset_.textures.at(info.textureIndex);
        const auto image = source.basisuImageIndex ? source.basisuImageIndex
                         : source.webpImageIndex ? source.webpImageIndex : source.imageIndex;
        if (!image) {
            throw std::runtime_error("GLB texture has no supported image");
        }
        const auto [entry, inserted] = indices_.try_emplace(
            std::pair{*image, usage}, static_cast<std::uint32_t>(scene_.textures.size()));
        if (inserted) {
            try {
                scene_.textures.push_back(load(*image, usage));
            } catch (const std::exception& error) {
                throw std::runtime_error("image " + std::to_string(*image) + ": " + error.what());
            }
        }

        TextureSlot result;
        result.texture = entry->second;
        result.uv_set = static_cast<std::uint32_t>(info.texCoordIndex);
        if (const auto& transform = info.transform) {
            result.uv_set = static_cast<std::uint32_t>(
                transform->texCoordIndex.value_or(info.texCoordIndex));
            result.offset = to_array<2>(transform->uvOffset);
            result.scale = to_array<2>(transform->uvScale);
            result.rotation = transform->rotation;
        }
        if (source.samplerIndex) {
            const auto& sampler = asset_.samplers.at(*source.samplerIndex);
            result.wrap_s = static_cast<std::uint32_t>(sampler.wrapS);
            result.wrap_t = static_cast<std::uint32_t>(sampler.wrapT);
            result.min_filter = sampler.minFilter
                ? static_cast<std::uint32_t>(*sampler.minFilter) : 0;
            result.mag_filter = sampler.magFilter
                ? static_cast<std::uint32_t>(*sampler.magFilter) : 0;
        }
        return result;
    }

private:
    Texture load(std::size_t index, ImageUsage usage) const
    {
        const auto& image = asset_.images.at(index);
        return std::visit([&](const auto& source) -> Texture {
            using T = std::remove_cvref_t<decltype(source)>;
            Bytes bytes;
            fg::MimeType mime;
            if constexpr (std::is_same_v<T, fg::sources::BufferView>) {
                bytes = views_(asset_, source.bufferViewIndex);
                mime = source.mimeType;
            } else if constexpr (requires { source.bytes; }) {
                bytes = Bytes(source.bytes.data(), source.bytes.size());
                mime = source.mimeType;
            } else {
                throw std::runtime_error("expected an embedded GLB image");
            }
            const std::span data(bytes.data(), bytes.size());
            switch (mime) {
            case fg::MimeType::KTX2:
                return decode_ktx2(data, usage);
            case fg::MimeType::PNG:
                return decode_image(data, "image/png", usage);
            case fg::MimeType::JPEG:
                return decode_image(data, "image/jpeg", usage);
            case fg::MimeType::WEBP:
                return decode_image(data, "image/webp", usage);
            default:
                return decode_image(data, "embedded image", usage);
            }
        }, image.data);
    }

    Scene& scene_;
    const fg::Asset& asset_;
    const Views& views_;
    std::map<std::pair<std::size_t, ImageUsage>, std::uint32_t> indices_;
};

Material load_material(const fg::Material& source, Images& images)
{
    Material material;
    material.name = source.name;
    material.base_color = to_array<4>(source.pbrData.baseColorFactor);
    material.emissive = to_array<3>(source.emissiveFactor);
    material.metallic = source.pbrData.metallicFactor;
    material.roughness = source.pbrData.roughnessFactor;
    material.alpha_cutoff = source.alphaCutoff;
    material.alpha_mode = static_cast<AlphaMode>(source.alphaMode);
    material.double_sided = source.doubleSided;
    if (const auto& tex = source.pbrData.baseColorTexture) {
        material.base_color_texture = images.slot(*tex, ImageUsage::color);
    }
    if (const auto& tex = source.normalTexture) {
        material.normal_texture = images.slot(*tex, ImageUsage::normal);
        material.normal_scale = tex->scale;
    }
    if (const auto& tex = source.pbrData.metallicRoughnessTexture) {
        material.metallic_roughness_texture = images.slot(*tex, ImageUsage::linear);
    }
    if (const auto& tex = source.occlusionTexture) {
        material.occlusion_texture = images.slot(*tex, ImageUsage::red);
        material.occlusion_strength = tex->strength;
    }
    if (const auto& tex = source.emissiveTexture) {
        material.emissive_texture = images.slot(*tex, ImageUsage::color);
    }
    return material;
}

}

SceneCounts read_glb_counts(const std::filesystem::path& path)
{
    try {
        const auto asset = parse(path);
        SceneCounts result{asset.meshes.size(), asset.nodes.size(), 0, asset.materials.size()};
        for (const auto& mesh : asset.meshes) {
            result.primitives += mesh.primitives.size();
        }
        return result;
    } catch (const std::exception& error) {
        throw std::runtime_error(av::path_text(path) + ": " + error.what());
    }
}

Scene load_glb(const std::filesystem::path& path)
{
    try {
        Extras extras;
        const auto asset = parse(path, &extras);
        const Views views(asset);
        Scene scene;
        load_nodes(scene, asset, extras);
        scene.meshes.reserve(asset.meshes.size());
        for (const auto& source : asset.meshes) {
            Mesh mesh;
            mesh.name = source.name;
            mesh.primitives.reserve(source.primitives.size());
            for (const auto& primitive : source.primitives) {
                mesh.primitives.push_back(load_primitive(asset, primitive, views));
            }
            scene.meshes.push_back(std::move(mesh));
        }
        Images images(scene, asset, views);
        scene.materials.reserve(asset.materials.size());
        for (std::size_t i = 0; i < asset.materials.size(); ++i) {
            auto material = load_material(asset.materials[i], images);
            if (i < extras.materials.size()) {
                material.extras = std::move(extras.materials[i]);
            }
            scene.materials.push_back(std::move(material));
        }
        return scene;
    } catch (const std::exception& error) {
        throw std::runtime_error(av::path_text(path) + ": " + error.what());
    }
}

}
