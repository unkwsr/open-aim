#include "av/assets/pack.hpp"
#include "av/core/asset_trace.hpp"

#include "av/core/path_text.hpp"
#include "av_pack_ffi.h"
#include "squeeze.hpp"

#include <xxhash.h>
#include <zstd.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <exception>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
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

namespace {

// Compressed packs. The launcher reads the small index of blob names; the engine trusts only the checksummed AIMVALPK
// archive inside. Opened by content, so any pack can be plain or compressed.
//   AIMVALZ1  magic, u32 archive size, u32 index size, index, one Zstandard frame that holds the archive
//   AIMVALZ2  the same up to the index, then u8 length + file name of a base pack (0 = none), with a base also the u64
//             XXH3 of what its frame holds, then one Zstandard frame: the archive, in which squeezed pictures have no
//             bytes, then per RGBA8 mip a u64 size (0 = its bytes are in the archive) and the squeezed picture
//             (squeeze.cpp). The colors and levels of a skin share most of their pictures, meshes and clips; the
//             frame has the base's content as its prefix, so only what differs takes space. The base lies in the
//             same folder and has no base itself.
constexpr std::uint64_t pack_limit = 2048ull * 1024u * 1024u;

struct Bytes {
    std::unique_ptr<std::uint8_t[]> data;
    std::size_t size{};
    Bytes() = default;
    explicit Bytes(std::size_t n) : data(std::make_unique_for_overwrite<std::uint8_t[]>(n)), size(n) {}
};

struct Unpacked {
    Bytes bytes;
    std::size_t archive_size{};
    bool squeezed{}; // AIMVALZ2
};

std::runtime_error pack_error(const std::filesystem::path& path, const std::string& what)
{
    return std::runtime_error(av::path_text(path) + ": " + what);
}

std::uint64_t hash_of(const Bytes& bytes)
{
    return XXH3_64bits(bytes.data.get(), bytes.size);
}

// What the frame of a compressed pack holds, or nothing for a plain pack. limit bounds all sizes.
// ready: what the base pack holds, where the caller has it already.
std::optional<Unpacked> unpack_frame(const std::filesystem::path& path, std::uint64_t limit, bool is_base = false,
                                     const Unpacked* ready = nullptr)
{
    auto input = open_input(path);
    const auto length = start_input(input);
    char magic[8]{};
    if (length >= 16) input.read(magic, 8);
    Unpacked out;
    out.squeezed = std::memcmp(magic, "AIMVALZ2", 8) == 0;
    if (!out.squeezed && std::memcmp(magic, "AIMVALZ1", 8) != 0) return std::nullopt;
    std::uint32_t size{}, index{};
    input.read(reinterpret_cast<char*>(&size), 4);
    input.read(reinterpret_cast<char*>(&index), 4);
    if (!input || length > limit || size < 76 || size > limit || index < 2 || index > 65536 || length <= 16u + index)
        throw pack_error(path, "invalid compressed pack header");
    out.archive_size = size;
    input.seekg(16u + index);
    std::string base;
    std::uint64_t base_hash{};
    if (out.squeezed) {
        base.resize(static_cast<std::size_t>(std::max(0, input.get())));
        if (!base.empty()) {
            input.read(base.data(), static_cast<std::streamsize>(base.size()));
            input.read(reinterpret_cast<char*>(&base_hash), 8);
            if (!input || is_base || base.find_first_of("/\\:") != std::string::npos || !base.ends_with(".pack"))
                throw pack_error(path, "invalid base pack");
        }
    }
    const auto start = input ? static_cast<std::uint64_t>(input.tellg()) : length;
    if (start >= length) throw pack_error(path, "invalid compressed pack header");
    Bytes frame(static_cast<std::size_t>(length - start));
    copy_from(input, frame.data.get(), frame.size);
    input.close();
    const auto content = ZSTD_getFrameContentSize(frame.data.get(), frame.size);
    if (content == ZSTD_CONTENTSIZE_ERROR || content == ZSTD_CONTENTSIZE_UNKNOWN || content > limit ||
        (out.squeezed ? content < size : content != size) || ZSTD_findFrameCompressedSize(frame.data.get(), frame.size) != frame.size)
        throw pack_error(path, "invalid Zstandard frame");
    std::optional<Unpacked> read;
    const Unpacked* prefix = nullptr;
    if (!base.empty()) {
        const auto base_path = path.parent_path() / std::filesystem::path(std::u8string(base.begin(), base.end()));
        if (!std::filesystem::exists(base_path)) throw pack_error(path, "base pack missing: " + base);
        if (!ready) read = unpack_frame(base_path, limit, true);
        prefix = ready ? ready : read ? &*read : nullptr;
        if (!prefix || !prefix->squeezed || hash_of(prefix->bytes) != base_hash)
            throw pack_error(path, "base pack changed: " + base);
    }
    out.bytes = Bytes(static_cast<std::size_t>(content));
    const std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> context(ZSTD_createDCtx(), ZSTD_freeDCtx);
    if (!context || ZSTD_isError(ZSTD_DCtx_setParameter(context.get(), ZSTD_d_windowLogMax, 30)) ||
        (prefix && ZSTD_isError(ZSTD_DCtx_refPrefix(context.get(), prefix->bytes.data.get(), prefix->bytes.size))) ||
        ZSTD_decompressDCtx(context.get(), out.bytes.data.get(), out.bytes.size, frame.data.get(), frame.size) != out.bytes.size)
        throw pack_error(path, "decompression failed");
    return out;
}

std::vector<TextureMip*> rgba_mips(Pack& pack)
{
    std::vector<TextureMip*> out;
    const auto add = [&](Texture& texture) {
        if (texture.format == TextureFormat::rgba8) for (auto& mip : texture.mips) out.push_back(&mip);
    };
    for (auto& texture : pack.scene.textures) add(texture);
    for (auto& image : pack.images) add(image.texture);
    return out;
}

// work(0) .. work(count - 1) on a few threads; an exception comes back out.
template <class Work> void in_parallel(std::size_t count, Work work)
{
    std::atomic<std::size_t> next{0};
    std::exception_ptr error;
    std::mutex guard;
    const auto run = [&] {
        for (auto i = next++; i < count; i = next++) {
            try {
                work(i);
            } catch (...) {
                const std::scoped_lock lock(guard);
                error = std::current_exception();
            }
        }
    };
    {
        std::vector<std::jthread> threads;
        for (std::size_t i = 1; i < std::min<std::size_t>({count, 4, std::thread::hardware_concurrency()}); ++i)
            threads.emplace_back(run);
        run();
    }
    if (error) std::rethrow_exception(error);
}

void unsqueeze_pictures(Pack& pack, std::span<const std::uint8_t> bytes, std::uint64_t limit)
{
    struct Job { TextureMip* mip; std::span<const std::uint8_t> squeezed; };
    std::vector<Job> jobs;
    std::uint64_t total = 0;
    const auto take = [&](std::uint64_t n) {
        if (n > bytes.size()) throw std::runtime_error("truncated pictures");
        const auto out = bytes.first(static_cast<std::size_t>(n));
        bytes = bytes.subspan(static_cast<std::size_t>(n));
        return out;
    };
    for (auto* mip : rgba_mips(pack)) {
        std::uint64_t size;
        std::memcpy(&size, take(8).data(), 8);
        if (!size) continue;
        total += std::uint64_t{mip->width} * mip->height * 4;
        if (!mip->bytes.empty() || mip->width > 16384 || mip->height > 16384 || total > limit)
            throw std::runtime_error("invalid squeezed picture");
        jobs.push_back({mip, take(size)});
    }
    if (!bytes.empty()) throw std::runtime_error("unexpected bytes after the pictures");
    in_parallel(jobs.size(), [&](std::size_t i) {
        auto& mip = *jobs[i].mip;
        mip.bytes.resize(std::size_t{mip.width} * mip.height * 4);
        unsqueeze(jobs[i].squeezed, mip.width, mip.height, mip.bytes);
    });
}

Pack read_any_pack(const std::filesystem::path& path, std::uint64_t limit)
{
    const auto start = av::asset_trace::now();
    PackGuard guard;
    AvError err{};
    auto unpacked = unpack_frame(path, limit);
    if (!unpacked) {
        const auto path_u8 = utf8_path(path);
        if (!av_pack_read(path_u8.c_str(), &guard.pack, &err)) throw pack_error(path, take_error(err));
        if (av::asset_trace::enabled()) av::asset_trace::elapsed("pack.read-checksum-parse", start, av::path_text(path.filename()));
        av::asset_trace::Span copy{"pack.materialize"};
        return from_ffi_pack(guard.pack);
    }
    if (!av_pack_read_bytes(unpacked->bytes.data.get(), unpacked->archive_size, &guard.pack, &err))
        throw pack_error(path, take_error(err));
    if (!unpacked->squeezed) unpacked.reset();
    if (av::asset_trace::enabled()) av::asset_trace::elapsed("pack.read-checksum-parse", start, av::path_text(path.filename()));
    av::asset_trace::Span copy{"pack.materialize"};
    auto pack = from_ffi_pack(guard.pack);
    if (unpacked) {
        try {
            unsqueeze_pictures(pack, std::span(unpacked->bytes.data.get(), unpacked->bytes.size).subspan(unpacked->archive_size), limit);
        } catch (const std::exception& error) {
            throw pack_error(path, error.what());
        }
    }
    return pack;
}

} // namespace

// Skins from outside the game: a smaller limit, for plain packs too.
Pack read_skin_pack(const std::filesystem::path& path)
{
    constexpr std::uint64_t limit = 512u * 1024u * 1024u;
    {
        auto input = open_input(path);
        const auto length = start_input(input);
        if (length < 16 || length > limit) throw std::runtime_error("invalid skin pack length");
    }
    return read_any_pack(path, limit);
}

Pack read_pack(const std::filesystem::path& path)
{
    return read_any_pack(path, pack_limit);
}

struct ShrinkCache::Data {
    struct Key {
        XXH128_hash_t hash;
        std::uint32_t width, height;
        bool operator==(const Key& other) const
        {
            return XXH128_isEqual(hash, other.hash) && width == other.width && height == other.height;
        }
    };
    struct Hasher {
        std::size_t operator()(const Key& key) const { return static_cast<std::size_t>(key.hash.low64 ^ key.width); }
    };
    std::mutex guard;
    std::unordered_map<Key, std::shared_ptr<const std::vector<std::uint8_t>>, Hasher> pictures;
    std::filesystem::path base;
    std::filesystem::file_time_type base_time;
    std::optional<Unpacked> prefix;
};

ShrinkCache::ShrinkCache() : data(std::make_unique<Data>()) {}
ShrinkCache::~ShrinkCache() = default;

std::uint64_t shrink_pack(const std::filesystem::path& from, const std::filesystem::path& to,
                          const std::filesystem::path& base, int level, ShrinkCache* cache)
{
    ShrinkCache own;
    auto& known = *(cache ? cache : &own)->data;
    // The plain archive is only passed through: the computer's temporary folder is often on a faster drive.
    static std::atomic<unsigned> number{0};
    std::error_code ignored;
    auto scratch = std::filesystem::temp_directory_path(ignored);
    if (ignored || std::filesystem::space(scratch, ignored).available < (4ull << 30) || ignored) scratch = to.parent_path();
    scratch /= "aimval-shrink-" + std::to_string(std::random_device{}()) + "-" + std::to_string(number++) + ".tmp";
    auto part = to;
    part += ".new";
    struct Remove {
        std::filesystem::path path;
        ~Remove() { std::error_code none; std::filesystem::remove(path, none); }
    } const remove_scratch{scratch}, remove_part{part};

    // AIMVAL_SHRINK_TIMES=1 tells what a pack costs.
    const bool tell = std::getenv("AIMVAL_SHRINK_TIMES") != nullptr;
    auto then = std::chrono::steady_clock::now();
    const auto lap = [&](const char* what) {
        const auto now = std::chrono::steady_clock::now();
        if (tell) std::fprintf(stderr, "  %s %.2f s\n", what, std::chrono::duration<double>(now - then).count());
        then = now;
    };
    auto pack = read_pack(from);
    lap("read");
    std::string index = "[";
    for (const auto& blob : pack.blobs) {
        if (blob.name.find_first_of("\"\\") != std::string::npos) throw pack_error(from, "unsupported blob name");
        index += (index.size() > 1 ? ",\"" : "\"") + blob.name + "\"";
    }
    index += "]";
    if (index.size() > 65536) index = "[]"; // only skins from outside the game need it

    // Every picture is squeezed once, however many colors and levels share it, and proven to come back as it was.
    const auto mips = rgba_mips(pack);
    std::vector<std::shared_ptr<const std::vector<std::uint8_t>>> small(mips.size());
    in_parallel(mips.size(), [&](std::size_t i) {
        const auto& mip = *mips[i];
        const ShrinkCache::Data::Key key{XXH3_128bits(mip.bytes.data(), mip.bytes.size()), mip.width, mip.height};
        {
            const std::scoped_lock lock(known.guard);
            if (const auto found = known.pictures.find(key); found != known.pictures.end()) {
                small[i] = found->second;
                return;
            }
        }
        auto made = squeeze(mip.bytes, mip.width, mip.height);
        if (!made.empty()) {
            std::vector<std::uint8_t> back(mip.bytes.size());
            unsqueeze(made, mip.width, mip.height, back);
            if (std::memcmp(back.data(), mip.bytes.data(), back.size()) != 0) throw pack_error(from, "a picture changed");
        }
        small[i] = std::make_shared<const std::vector<std::uint8_t>>(std::move(made));
        const std::scoped_lock lock(known.guard);
        known.pictures.emplace(key, small[i]);
    });
    lap("squeeze");
    std::size_t total = 0;
    for (std::size_t i = 0; i < mips.size(); ++i) {
        total += 8 + small[i]->size();
        if (!small[i]->empty()) mips[i]->bytes = {};
    }
    write_pack(scratch, pack);
    auto archive = open_input(scratch);
    const auto archive_size = static_cast<std::uint32_t>(start_input(archive));
    Bytes content(archive_size + total);
    copy_from(archive, content.data.get(), archive_size);
    archive.close();
    auto* end = content.data.get() + archive_size;
    for (const auto& picture : small) {
        const std::uint64_t size = picture->size();
        std::memcpy(end, &size, sizeof size);
        if (size) std::memcpy(end + sizeof size, picture->data(), picture->size());
        end += sizeof size + picture->size();
    }

    lap("archive");
    const Unpacked* prefix = nullptr;
    if (!base.empty()) {
        if (base.parent_path() != to.parent_path()) throw pack_error(base, "cannot be a base pack");
        const auto time = std::filesystem::last_write_time(base);
        if (!known.prefix || known.base != base || known.base_time != time) {
            known.prefix = unpack_frame(base, pack_limit, true);
            known.base = base;
            known.base_time = time;
        }
        if (!known.prefix || !known.prefix->squeezed) throw pack_error(base, "cannot be a base pack");
        prefix = &*known.prefix;
    }
    lap("base");
    const std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> context(ZSTD_createCCtx(), ZSTD_freeCCtx);
    // The window spans the base and this pack, so that every shared part is found.
    const auto window = std::clamp(static_cast<int>(std::bit_width(content.size + (prefix ? prefix->bytes.size : 0))), 20, 30);
    for (const auto& [name, value] : {std::pair{ZSTD_c_compressionLevel, level}, std::pair{ZSTD_c_windowLog, window},
                                      std::pair{ZSTD_c_enableLongDistanceMatching, 1}, std::pair{ZSTD_c_checksumFlag, 1}})
        if (!context || ZSTD_isError(ZSTD_CCtx_setParameter(context.get(), name, value)))
            throw std::runtime_error("cannot set up pack compression");
    if (prefix && ZSTD_isError(ZSTD_CCtx_refPrefix(context.get(), prefix->bytes.data.get(), prefix->bytes.size)))
        throw pack_error(base, "cannot be a base pack");
    Bytes frame(ZSTD_compressBound(content.size));
    frame.size = ZSTD_compress2(context.get(), frame.data.get(), frame.size, content.data.get(), content.size);
    if (ZSTD_isError(frame.size)) throw pack_error(from, "compression failed");
    lap("compress");
    const auto base_name = base.empty() ? std::string{} : utf8_path(base.filename());
    if (base_name.size() > 255) throw pack_error(base, "name too long");

    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        const std::uint32_t sizes[2]{archive_size, static_cast<std::uint32_t>(index.size())};
        out.write("AIMVALZ2", 8).write(reinterpret_cast<const char*>(sizes), sizeof sizes);
        out << index << static_cast<char>(base_name.size()) << base_name;
        if (prefix) {
            const auto hash = hash_of(prefix->bytes);
            out.write(reinterpret_cast<const char*>(&hash), sizeof hash);
        }
        out.write(reinterpret_cast<const char*>(frame.data.get()), static_cast<std::streamsize>(frame.size));
        if (!out.flush()) throw pack_error(part, "cannot write file");
    }
    // Never keep a pack that doesn't give back every byte: the file is read again, its pictures were compared above.
    const auto size = std::filesystem::file_size(part);
    {
        const auto back = unpack_frame(part, pack_limit, false, prefix);
        PackGuard guard;
        AvError err{};
        if (!back || !back->squeezed || back->archive_size != archive_size || back->bytes.size != content.size ||
            std::memcmp(back->bytes.data.get(), content.data.get(), content.size) != 0)
            throw pack_error(part, "unpacked bytes differ");
        if (!av_pack_read_bytes(back->bytes.data.get(), back->archive_size, &guard.pack, &err)) throw pack_error(part, take_error(err));
    }
    std::filesystem::rename(part, to);
    lap("write and check");
    return size;
}

bool pack_is_current(const std::filesystem::path& path, std::uint64_t source_key)
{
    const auto path_u8 = utf8_path(path);
    return av_pack_is_current(path_u8.c_str(), source_key);
}

} // namespace av::assets
