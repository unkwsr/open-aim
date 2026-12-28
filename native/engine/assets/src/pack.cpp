#include "av/assets/pack.hpp"
#include "av/core/asset_trace.hpp"

#include "av/core/path_text.hpp"
#include "av_pack_ffi.h"

#include <xxhash.h>
#include <zstd.h>

#include <algorithm>
#include <bit>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace av::assets {
namespace {

static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(Vertex) == sizeof(AvVertex) && std::is_trivially_copyable_v<Vertex>);
static_assert(sizeof(TextureSlot) == sizeof(AvTextureSlot) &&
              std::is_trivially_copyable_v<TextureSlot>);

class Hash {
public:
    Hash() : state_(XXH3_createState(), XXH3_freeState)
    {
        if (!state_ || XXH3_64bits_reset(state_.get()) != XXH_OK) {
            throw std::runtime_error("cannot initialize pack hash");
        }
    }

    void update(const void* data, std::size_t size)
    {
        if (size && XXH3_64bits_update(state_.get(), data, size) != XXH_OK) {
            throw std::runtime_error("cannot update pack hash");
        }
    }

    std::uint64_t digest() const { return XXH3_64bits_digest(state_.get()); }

private:
    std::unique_ptr<XXH3_state_t, decltype(&XXH3_freeState)> state_;
};

std::ifstream open_input(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        throw std::runtime_error(av::path_text(path) + ": cannot open file");
    }
    return input;
}

std::uint64_t start_input(std::ifstream& input)
{
    const auto length = input.tellg();
    if (length < 0 || !input.seekg(0)) {
        throw std::runtime_error("cannot determine file length");
    }
    return static_cast<std::uint64_t>(length);
}

void copy_from(std::istream& stream, void* data, std::size_t bytes)
{
    if (bytes && !stream.read(static_cast<char*>(data), static_cast<std::streamsize>(bytes))) {
        throw std::runtime_error("truncated or unreadable file");
    }
}

void hash_bytes(Hash& hash, std::istream& input, std::uint64_t bytes)
{
    std::array<char, 128 * 1024> buffer;
    while (bytes) {
        const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(bytes, buffer.size()));
        copy_from(input, buffer.data(), count);
        hash.update(buffer.data(), count);
        bytes -= count;
    }
}

std::string utf8_path(const std::filesystem::path& path)
{
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::string take_error(AvError& err)
{
    std::string msg = err.message ? err.message : "unknown pack error";
    av_error_free(&err);
    return msg;
}

struct PackGuard {
    AvPack pack{};
    ~PackGuard() { av_pack_free(&pack); }
};

std::string to_string(const std::uint8_t* ptr, std::size_t len)
{
    if (!ptr || len == 0) {
        return {};
    }
    return std::string(reinterpret_cast<const char*>(ptr), len);
}

AvTextureSlot to_ffi_slot(const TextureSlot& slot)
{
    AvTextureSlot out{};
    std::memcpy(&out, &slot, sizeof(AvTextureSlot));
    return out;
}

TextureSlot from_ffi_slot(const AvTextureSlot& slot)
{
    TextureSlot out{};
    std::memcpy(&out, &slot, sizeof(TextureSlot));
    return out;
}

Texture from_ffi_texture(const AvTexture& tex)
{
    Texture out;
    out.format = static_cast<TextureFormat>(tex.format);
    out.srgb = tex.srgb;
    out.mips.reserve(tex.mip_count);
    for (std::size_t i = 0; i < tex.mip_count; ++i) {
        const auto& m = tex.mips[i];
        TextureMip mip;
        mip.width = m.width;
        mip.height = m.height;
        if (m.bytes && m.byte_count > 0) {
            mip.bytes.assign(m.bytes, m.bytes + m.byte_count);
        }
        out.mips.push_back(std::move(mip));
    }
    return out;
}

Pack from_ffi_pack(const AvPack& ffi)
{
    Pack out;
    out.source_key = ffi.source_key;

    out.scene.meshes.reserve(ffi.scene.mesh_count);
    for (std::size_t i = 0; i < ffi.scene.mesh_count; ++i) {
        const auto& m = ffi.scene.meshes[i];
        Mesh mesh;
        mesh.name = to_string(m.name, m.name_len);
        mesh.primitives.reserve(m.primitive_count);
        for (std::size_t j = 0; j < m.primitive_count; ++j) {
            const auto& p = m.primitives[j];
            Primitive prim;
            if (p.vertices && p.vertex_count > 0) {
                prim.vertices.resize(p.vertex_count);
                std::memcpy(prim.vertices.data(), p.vertices, p.vertex_count * sizeof(Vertex));
            }
            if (p.indices && p.index_count > 0) {
                prim.indices.assign(p.indices, p.indices + p.index_count);
            }
            prim.material = p.material;
            prim.mode = p.mode;
            mesh.primitives.push_back(std::move(prim));
        }
        out.scene.meshes.push_back(std::move(mesh));
    }

    out.scene.nodes.reserve(ffi.scene.node_count);
    for (std::size_t i = 0; i < ffi.scene.node_count; ++i) {
        const auto& n = ffi.scene.nodes[i];
        Node node;
        node.name = to_string(n.name, n.name_len);
        node.mesh = n.mesh;
        node.parent = n.parent;
        std::memcpy(node.local.data(), n.local, sizeof(n.local));
        std::memcpy(node.world.data(), n.world, sizeof(n.world));
        node.extras = to_string(n.extras, n.extras_len);
        out.scene.nodes.push_back(std::move(node));
    }

    out.scene.materials.reserve(ffi.scene.material_count);
    for (std::size_t i = 0; i < ffi.scene.material_count; ++i) {
        const auto& m = ffi.scene.materials[i];
        Material mat;
        mat.name = to_string(m.name, m.name_len);
        std::memcpy(mat.base_color.data(), m.base_color, sizeof(m.base_color));
        std::memcpy(mat.emissive.data(), m.emissive, sizeof(m.emissive));
        mat.metallic = m.metallic;
        mat.roughness = m.roughness;
        mat.normal_scale = m.normal_scale;
        mat.occlusion_strength = m.occlusion_strength;
        mat.alpha_cutoff = m.alpha_cutoff;
        mat.alpha_mode = static_cast<AlphaMode>(m.alpha_mode);
        mat.double_sided = m.double_sided;
        mat.base_color_texture = from_ffi_slot(m.base_color_texture);
        mat.normal_texture = from_ffi_slot(m.normal_texture);
        mat.metallic_roughness_texture = from_ffi_slot(m.metallic_roughness_texture);
        mat.occlusion_texture = from_ffi_slot(m.occlusion_texture);
        mat.emissive_texture = from_ffi_slot(m.emissive_texture);
        mat.extras = to_string(m.extras, m.extras_len);
        out.scene.materials.push_back(std::move(mat));
    }

    out.scene.textures.reserve(ffi.scene.texture_count);
    for (std::size_t i = 0; i < ffi.scene.texture_count; ++i) {
        out.scene.textures.push_back(from_ffi_texture(ffi.scene.textures[i]));
    }

    if (ffi.scene.roots && ffi.scene.root_count > 0) {
        out.scene.roots.assign(ffi.scene.roots, ffi.scene.roots + ffi.scene.root_count);
    }

    out.blobs.reserve(ffi.blob_count);
    for (std::size_t i = 0; i < ffi.blob_count; ++i) {
        const auto& b = ffi.blobs[i];
        PackedBlob blob;
        blob.name = to_string(b.name, b.name_len);
        if (b.data && b.data_len > 0) {
            blob.bytes.resize(b.data_len);
            std::memcpy(blob.bytes.data(), b.data, b.data_len);
        }
        out.blobs.push_back(std::move(blob));
    }

    out.images.reserve(ffi.image_count);
    for (std::size_t i = 0; i < ffi.image_count; ++i) {
        const auto& img = ffi.images[i];
        PackedImage image;
        image.name = to_string(img.name, img.name_len);
        image.texture = from_ffi_texture(img.texture);
        out.images.push_back(std::move(image));
    }

    return out;
}

} // namespace

std::vector<std::byte> read_asset_bytes(const std::filesystem::path& path)
{
    auto input = open_input(path);
    const auto length = start_input(input);
    std::vector<std::byte> bytes(static_cast<std::size_t>(length));
    copy_from(input, bytes.data(), bytes.size());
    return bytes;
}

std::uint64_t hash_sources(std::span<const SourceFile> files)
{
    std::vector<const SourceFile*> sorted;
    sorted.reserve(files.size());
    for (const auto& file : files) {
        sorted.push_back(&file);
    }
    std::sort(sorted.begin(), sorted.end(), [](const auto* a, const auto* b) {
        return a->name < b->name;
    });

    Hash hash;
    hash.update(&pack_version, sizeof(pack_version));
    for (const auto* file : sorted) {
        auto input = open_input(file->path);
        const auto size = start_input(input);
        const auto name_size = static_cast<std::uint64_t>(file->name.size());
        hash.update(&name_size, sizeof(name_size));
        hash.update(file->name.data(), file->name.size());
        hash.update(&size, sizeof(size));
        hash_bytes(hash, input, size);
    }
    return hash.digest();
}

void write_pack(const std::filesystem::path& path, const Pack& pack)
{
    std::vector<std::vector<AvTextureMip>> tex_mips;
    tex_mips.reserve(pack.scene.textures.size() + pack.images.size());

    auto build_tex = [&](const Texture& tex) -> AvTexture {
        auto& mips = tex_mips.emplace_back();
        mips.reserve(tex.mips.size());
        for (const auto& m : tex.mips) {
            mips.push_back(AvTextureMip{
                m.width,
                m.height,
                m.bytes.data(),
                m.bytes.size(),
            });
        }
        return AvTexture{
            static_cast<std::uint8_t>(tex.format),
            tex.srgb,
            mips.data(),
            mips.size(),
        };
    };

    std::vector<std::vector<AvPrimitive>> mesh_prims;
    mesh_prims.reserve(pack.scene.meshes.size());
    std::vector<AvMesh> meshes;
    meshes.reserve(pack.scene.meshes.size());
    for (const auto& m : pack.scene.meshes) {
        auto& prims = mesh_prims.emplace_back();
        prims.reserve(m.primitives.size());
        for (const auto& p : m.primitives) {
            prims.push_back(AvPrimitive{
                reinterpret_cast<const AvVertex*>(p.vertices.data()),
                p.vertices.size(),
                p.indices.data(),
                p.indices.size(),
                p.material,
                p.mode,
            });
        }
        meshes.push_back(AvMesh{
            reinterpret_cast<const std::uint8_t*>(m.name.data()),
            m.name.size(),
            prims.data(),
            prims.size(),
        });
    }

    std::vector<AvNode> nodes;
    nodes.reserve(pack.scene.nodes.size());
    for (const auto& n : pack.scene.nodes) {
        AvNode node{};
        node.name = reinterpret_cast<const std::uint8_t*>(n.name.data());
        node.name_len = n.name.size();
        node.mesh = n.mesh;
        node.parent = n.parent;
        std::memcpy(node.local, n.local.data(), sizeof(node.local));
        std::memcpy(node.world, n.world.data(), sizeof(node.world));
        node.extras = reinterpret_cast<const std::uint8_t*>(n.extras.data());
        node.extras_len = n.extras.size();
        nodes.push_back(node);
    }

    std::vector<AvMaterial> materials;
    materials.reserve(pack.scene.materials.size());
    for (const auto& m : pack.scene.materials) {
        AvMaterial mat{};
        mat.name = reinterpret_cast<const std::uint8_t*>(m.name.data());
        mat.name_len = m.name.size();
        std::memcpy(mat.base_color, m.base_color.data(), sizeof(mat.base_color));
        std::memcpy(mat.emissive, m.emissive.data(), sizeof(mat.emissive));
        mat.metallic = m.metallic;
        mat.roughness = m.roughness;
        mat.normal_scale = m.normal_scale;
        mat.occlusion_strength = m.occlusion_strength;
        mat.alpha_cutoff = m.alpha_cutoff;
        mat.alpha_mode = static_cast<std::uint8_t>(m.alpha_mode);
        mat.double_sided = m.double_sided;
        mat.base_color_texture = to_ffi_slot(m.base_color_texture);
        mat.normal_texture = to_ffi_slot(m.normal_texture);
        mat.metallic_roughness_texture = to_ffi_slot(m.metallic_roughness_texture);
        mat.occlusion_texture = to_ffi_slot(m.occlusion_texture);
        mat.emissive_texture = to_ffi_slot(m.emissive_texture);
        mat.extras = reinterpret_cast<const std::uint8_t*>(m.extras.data());
        mat.extras_len = m.extras.size();
        materials.push_back(mat);
    }

    std::vector<AvTexture> textures;
    textures.reserve(pack.scene.textures.size());
    for (const auto& t : pack.scene.textures) {
        textures.push_back(build_tex(t));
    }

    std::vector<AvBlob> blobs;
    blobs.reserve(pack.blobs.size());
    for (const auto& b : pack.blobs) {
        blobs.push_back(AvBlob{
            reinterpret_cast<const std::uint8_t*>(b.name.data()),
            b.name.size(),
            reinterpret_cast<const std::uint8_t*>(b.bytes.data()),
            b.bytes.size(),
        });
    }

    std::vector<AvImage> images;
    images.reserve(pack.images.size());
    for (const auto& img : pack.images) {
        images.push_back(AvImage{
            reinterpret_cast<const std::uint8_t*>(img.name.data()),
            img.name.size(),
            build_tex(img.texture),
        });
    }

    AvPack ffi_pack{};
    ffi_pack.source_key = pack.source_key;
    ffi_pack.scene = AvScene{
        meshes.data(),
        meshes.size(),
        nodes.data(),
        nodes.size(),
        materials.data(),
        materials.size(),
        textures.data(),
        textures.size(),
        pack.scene.roots.data(),
        pack.scene.roots.size(),
    };
    ffi_pack.blobs = blobs.data();
    ffi_pack.blob_count = blobs.size();
    ffi_pack.images = images.data();
    ffi_pack.image_count = images.size();

    AvError err{};
    const auto path_u8 = utf8_path(path);
    if (!av_pack_write(path_u8.c_str(), &ffi_pack, &err)) {
        throw std::runtime_error(av::path_text(path) + ": " + take_error(err));
    }
}

// Custom viewmodels only. The launcher reads the small discovery index, while
// native rendering trusts only the checksummed inner AIMVALPK archive.
Pack read_skin_pack(const std::filesystem::path& path)
{
    static_assert(std::endian::native == std::endian::little);
    auto input = open_input(path);
    const auto length = start_input(input);
    constexpr std::size_t limit = 512u * 1024u * 1024u;
    if (length < 16 || length > limit) throw std::runtime_error("invalid skin pack length");
    char magic[8];
    input.read(magic, 8);
    if (std::memcmp(magic, "AIMVALZ1", 8) != 0) {
        input.close();
        return read_pack(path);
    }
    std::uint32_t size{}, index{};
    input.read(reinterpret_cast<char*>(&size), 4);
    input.read(reinterpret_cast<char*>(&index), 4);
    if (!input || size < 76 || size > limit || index < 2 || index > 65536 || length <= 16u + index)
        throw std::runtime_error("invalid compressed skin header");
    input.seekg(16u + index);
    std::vector<char> frame(static_cast<std::size_t>(length) - 16u - index);
    if (!input.read(frame.data(), static_cast<std::streamsize>(frame.size())) ||
        ZSTD_getFrameContentSize(frame.data(), frame.size()) != size ||
        ZSTD_findFrameCompressedSize(frame.data(), frame.size()) != frame.size())
        throw std::runtime_error("invalid skin Zstandard frame");
    PackGuard guard;
    AvError err{};
    {
        auto bytes = std::make_unique_for_overwrite<std::uint8_t[]>(size);
        if (ZSTD_decompress(bytes.get(), size, frame.data(), frame.size()) != size)
            throw std::runtime_error("skin decompression failed");
        if (!av_pack_read_bytes(bytes.get(), size, &guard.pack, &err))
            throw std::runtime_error(av::path_text(path) + ": " + take_error(err));
    }
    return from_ffi_pack(guard.pack);
}

Pack read_pack(const std::filesystem::path& path)
{
    const auto start = av::asset_trace::now();
    PackGuard guard;
    AvError err{};
    const auto path_u8 = utf8_path(path);
    if (!av_pack_read(path_u8.c_str(), &guard.pack, &err)) {
        throw std::runtime_error(av::path_text(path) + ": " + take_error(err));
    }
    if (av::asset_trace::enabled()) av::asset_trace::elapsed("pack.read-checksum-parse", start, av::path_text(path.filename()));
    av::asset_trace::Span copy{"pack.materialize"};
    return from_ffi_pack(guard.pack);
}

Pack read_pack_checked(const std::filesystem::path& path, std::uint64_t source_key,
                       std::uint64_t checksum)
{
    const auto start = av::asset_trace::now();
    PackGuard guard;
    AvError err{};
    const auto path_u8 = utf8_path(path);
    if (!av_pack_read_checked(path_u8.c_str(), source_key, checksum, &guard.pack, &err)) {
        throw std::runtime_error(av::path_text(path) + ": " + take_error(err));
    }
    if (av::asset_trace::enabled()) av::asset_trace::elapsed("pack.read-checksum-parse", start, av::path_text(path.filename()));
    av::asset_trace::Span copy{"pack.materialize"};
    return from_ffi_pack(guard.pack);
}

bool pack_is_current(const std::filesystem::path& path, std::uint64_t source_key)
{
    const auto path_u8 = utf8_path(path);
    return av_pack_is_current(path_u8.c_str(), source_key);
}

} // namespace av::assets
