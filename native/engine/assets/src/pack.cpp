#include "av/assets/pack.hpp"
#include "av/core/asset_trace.hpp"
#include "av/core/path_text.hpp"

#include <xxhash.h>
#include <zstd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace av::assets {
namespace {

static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(Vertex) == 18 * 4 && std::is_trivially_copyable_v<Vertex>);
static_assert(sizeof(TextureSlot) == 11 * 4 && std::is_trivially_copyable_v<TextureSlot>);

constexpr std::array<char, 8> pack_magic{'A', 'I', 'M', 'V', 'A', 'L', 'P', 'K'};
constexpr std::size_t header_size = 36;
constexpr std::uint64_t max_pack_bytes = 512u * 1024u * 1024u;

std::atomic<std::uint64_t> tmp_counter{0};

struct Header {
    std::uint64_t source_key{};
    std::uint64_t size{};
    std::uint64_t checksum{};
};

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

bool is_valid_utf8(std::string_view s)
{
    for (std::size_t i = 0; i < s.size();) {
        const auto b0 = static_cast<std::uint8_t>(s[i]);
        if (b0 < 0x80) { ++i; continue; }
        const std::size_t len = (b0 & 0xE0) == 0xC0 ? 2 : (b0 & 0xF0) == 0xE0 ? 3 : (b0 & 0xF8) == 0xF0 ? 4 : 0;
        if (len == 0 || i + len > s.size()) return false;
        const auto b1 = static_cast<std::uint8_t>(s[i + 1]);
        if ((b1 & 0xC0) != 0x80) return false;
        if (len == 2 && b0 < 0xC2) return false;
        if (len == 3 && (((static_cast<std::uint8_t>(s[i + 2]) & 0xC0) != 0x80) ||
                         (b0 == 0xE0 && b1 < 0xA0) || (b0 == 0xED && b1 >= 0xA0))) return false;
        if (len == 4 && (((static_cast<std::uint8_t>(s[i + 2]) & 0xC0) != 0x80) ||
                         ((static_cast<std::uint8_t>(s[i + 3]) & 0xC0) != 0x80) ||
                         (b0 == 0xF0 && b1 < 0x90) || b0 > 0xF4 || (b0 == 0xF4 && b1 >= 0x90))) return false;
        i += len;
    }
    return true;
}

Header parse_header(const std::uint8_t* buf, std::uint64_t total_len)
{
    if (total_len < header_size) throw std::runtime_error("truncated pack header");
    if (std::memcmp(buf, pack_magic.data(), pack_magic.size()) != 0)
        throw std::runtime_error("invalid pack signature");
    std::uint32_t version{};
    std::memcpy(&version, buf + 8, 4);
    if (version != pack_version) throw std::runtime_error("unsupported pack version");
    Header h{};
    std::memcpy(&h.source_key, buf + 12, 8);
    std::memcpy(&h.size, buf + 20, 8);
    std::memcpy(&h.checksum, buf + 28, 8);
    if (h.size != total_len - header_size) throw std::runtime_error("pack payload length mismatch");
    return h;
}

void write_header(std::ostream& out, const Header& h)
{
    std::array<std::uint8_t, header_size> buf{};
    std::memcpy(buf.data(), pack_magic.data(), pack_magic.size());
    std::memcpy(buf.data() + 8, &pack_version, 4);
    std::memcpy(buf.data() + 12, &h.source_key, 8);
    std::memcpy(buf.data() + 20, &h.size, 8);
    std::memcpy(buf.data() + 28, &h.checksum, 8);
    if (!out.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()))) {
        throw std::runtime_error("pack write failed");
    }
}

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> payload) : data_(payload) {}

    void read_bytes(void* dst, std::size_t len)
    {
        if (len > remaining()) throw std::runtime_error("field exceeds pack payload");
        if (len) {
            std::memcpy(dst, data_.data() + pos_, len);
            pos_ += len;
        }
    }

    template <typename T>
    T read()
    {
        static_assert(std::is_trivially_copyable_v<T>);
        T v{};
        read_bytes(&v, sizeof(T));
        return v;
    }

    bool read_bool()
    {
        const auto v = read<std::uint8_t>();
        if (v > 1) throw std::runtime_error("invalid pack boolean");
        return v != 0;
    }

    std::size_t read_count(std::size_t elem_size)
    {
        const auto count = read<std::uint64_t>();
        if (count > remaining() / elem_size || count > std::numeric_limits<std::size_t>::max()) {
            throw std::runtime_error("invalid pack container length");
        }
        return static_cast<std::size_t>(count);
    }

    template <typename T>
    std::vector<T> read_vec()
    {
        static_assert(std::is_trivially_copyable_v<T>);
        std::vector<T> out(read_count(sizeof(T)));
        read_bytes(out.data(), out.size() * sizeof(T));
        return out;
    }

    std::string read_string()
    {
        std::string out(read_count(1), '\0');
        read_bytes(out.data(), out.size());
        if (!is_valid_utf8(out)) throw std::runtime_error("invalid utf-8 string in pack");
        return out;
    }

    Texture read_texture()
    {
        const auto fmt = read<std::uint8_t>();
        if (fmt > static_cast<std::uint8_t>(TextureFormat::bc3))
            throw std::runtime_error("truncated or unreadable file");
        Texture tex;
        tex.format = static_cast<TextureFormat>(fmt);
        tex.srgb = read_bool();
        const auto count = read_count(8);
        tex.mips.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            TextureMip mip;
            mip.width = read<std::uint32_t>();
            mip.height = read<std::uint32_t>();
            mip.bytes = read_vec<std::uint8_t>();
            tex.mips.push_back(std::move(mip));
        }
        return tex;
    }

    Pack read_pack(std::uint64_t source_key)
    {
        Pack pack;
        pack.source_key = source_key;
        auto& s = pack.scene;

        const auto mesh_count = read_count(8);
        s.meshes.reserve(mesh_count);
        for (std::size_t i = 0; i < mesh_count; ++i) {
            Mesh mesh;
            mesh.name = read_string();
            const auto prim_count = read_count(8);
            mesh.primitives.reserve(prim_count);
            for (std::size_t j = 0; j < prim_count; ++j) {
                Primitive p;
                p.vertices = read_vec<Vertex>();
                p.indices = read_vec<std::uint32_t>();
                p.material = read<std::uint32_t>();
                p.mode = read<std::uint32_t>();
                mesh.primitives.push_back(std::move(p));
            }
            s.meshes.push_back(std::move(mesh));
        }

        const auto node_count = read_count(8);
        s.nodes.reserve(node_count);
        for (std::size_t i = 0; i < node_count; ++i) {
            Node n;
            n.name = read_string();
            n.mesh = read<std::uint32_t>();
            n.parent = read<std::uint32_t>();
            n.local = read<std::array<float, 16>>();
            n.world = read<std::array<float, 16>>();
            n.extras = read_string();
            s.nodes.push_back(std::move(n));
        }

        const auto mat_count = read_count(8);
        s.materials.reserve(mat_count);
        for (std::size_t i = 0; i < mat_count; ++i) {
            Material m;
            m.name = read_string();
            m.base_color = read<std::array<float, 4>>();
            m.emissive = read<std::array<float, 3>>();
            m.metallic = read<float>();
            m.roughness = read<float>();
            m.normal_scale = read<float>();
            m.occlusion_strength = read<float>();
            m.alpha_cutoff = read<float>();
            const auto alpha = read<std::uint8_t>();
            if (alpha > static_cast<std::uint8_t>(AlphaMode::blend))
                throw std::runtime_error("truncated or unreadable file");
            m.alpha_mode = static_cast<AlphaMode>(alpha);
            m.double_sided = read_bool();
            m.base_color_texture = read<TextureSlot>();
            m.normal_texture = read<TextureSlot>();
            m.metallic_roughness_texture = read<TextureSlot>();
            m.occlusion_texture = read<TextureSlot>();
            m.emissive_texture = read<TextureSlot>();
            m.extras = read_string();
            s.materials.push_back(std::move(m));
        }

        const auto tex_count = read_count(8);
        s.textures.reserve(tex_count);
        for (std::size_t i = 0; i < tex_count; ++i) {
            s.textures.push_back(read_texture());
        }
        s.roots = read_vec<std::uint32_t>();

        const auto blob_count = read_count(8);
        pack.blobs.reserve(blob_count);
        for (std::size_t i = 0; i < blob_count; ++i) {
            PackedBlob b;
            b.name = read_string();
            b.bytes = read_vec<std::byte>();
            pack.blobs.push_back(std::move(b));
        }

        const auto image_count = read_count(8);
        pack.images.reserve(image_count);
        for (std::size_t i = 0; i < image_count; ++i) {
            PackedImage img;
            img.name = read_string();
            img.texture = read_texture();
            pack.images.push_back(std::move(img));
        }

        if (remaining() != 0) throw std::runtime_error("unexpected extra pack data");
        return pack;
    }

private:
    std::size_t remaining() const { return data_.size() - pos_; }
    std::span<const std::uint8_t> data_;
    std::size_t pos_{0};
};

class Writer {
public:
    Writer(std::ostream& out, std::uint64_t source_key) : out_(out)
    {
        hash_.update(&source_key, sizeof(source_key));
    }

    std::uint64_t size() const { return size_; }
    std::uint64_t digest() const { return hash_.digest(); }

    void write_bytes(const void* data, std::size_t len)
    {
        if (!len) return;
        if (!out_.write(static_cast<const char*>(data), static_cast<std::streamsize>(len))) {
            throw std::runtime_error("pack write failed");
        }
        hash_.update(data, len);
        size_ += len;
    }

    template <typename T>
    void write(const T& v)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        write_bytes(&v, sizeof(T));
    }

    void write_bool(bool v) { write<std::uint8_t>(v ? 1u : 0u); }

    void write_str(std::string_view s)
    {
        write<std::uint64_t>(s.size());
        write_bytes(s.data(), s.size());
    }

    template <typename T>
    void write_vec(std::span<const T> items)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        write<std::uint64_t>(items.size());
        write_bytes(items.data(), items.size() * sizeof(T));
    }

    void write_texture(const Texture& tex)
    {
        write<std::uint8_t>(static_cast<std::uint8_t>(tex.format));
        write_bool(tex.srgb);
        write<std::uint64_t>(tex.mips.size());
        for (const auto& mip : tex.mips) {
            write(mip.width);
            write(mip.height);
            write_vec<std::uint8_t>(mip.bytes);
        }
    }

    void write_pack(const Pack& pack)
    {
        const auto& s = pack.scene;
        write<std::uint64_t>(s.meshes.size());
        for (const auto& mesh : s.meshes) {
            write_str(mesh.name);
            write<std::uint64_t>(mesh.primitives.size());
            for (const auto& p : mesh.primitives) {
                write_vec<Vertex>(p.vertices);
                write_vec<std::uint32_t>(p.indices);
                write(p.material);
                write(p.mode);
            }
        }
        write<std::uint64_t>(s.nodes.size());
        for (const auto& n : s.nodes) {
            write_str(n.name);
            write(n.mesh);
            write(n.parent);
            write(n.local);
            write(n.world);
            write_str(n.extras);
        }
        write<std::uint64_t>(s.materials.size());
        for (const auto& m : s.materials) {
            write_str(m.name);
            write(m.base_color);
            write(m.emissive);
            write(m.metallic);
            write(m.roughness);
            write(m.normal_scale);
            write(m.occlusion_strength);
            write(m.alpha_cutoff);
            write<std::uint8_t>(static_cast<std::uint8_t>(m.alpha_mode));
            write_bool(m.double_sided);
            write(m.base_color_texture);
            write(m.normal_texture);
            write(m.metallic_roughness_texture);
            write(m.occlusion_texture);
            write(m.emissive_texture);
            write_str(m.extras);
        }
        write<std::uint64_t>(s.textures.size());
        for (const auto& t : s.textures) write_texture(t);
        write_vec<std::uint32_t>(s.roots);

        write<std::uint64_t>(pack.blobs.size());
        for (const auto& b : pack.blobs) {
            write_str(b.name);
            write_vec<std::byte>(b.bytes);
        }
        write<std::uint64_t>(pack.images.size());
        for (const auto& img : pack.images) {
            write_str(img.name);
            write_texture(img.texture);
        }
    }

private:
    std::ostream& out_;
    Hash hash_;
    std::uint64_t size_{0};
};

Pack decode_payload(const Header& header, std::span<const std::uint8_t> payload)
{
    Hash hash;
    hash.update(&header.source_key, sizeof(header.source_key));
    hash.update(payload.data(), payload.size());
    if (hash.digest() != header.checksum) {
        throw std::runtime_error("pack checksum mismatch");
    }
    return Reader(payload).read_pack(header.source_key);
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
    for (const auto& file : files) sorted.push_back(&file);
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
    if (const auto parent = path.parent_path(); !parent.empty()) {
        std::filesystem::create_directories(parent);
    }

    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto seq = tmp_counter.fetch_add(1, std::memory_order_relaxed);
    const auto base = path.filename().empty() ? std::string("pack") : av::path_text(path.filename());
    const auto tmp = path.parent_path() / (base + ".tmp-" + std::to_string(ticks) + "-" + std::to_string(seq));

    try {
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            if (!out) throw std::runtime_error("pack write failed");
            write_header(out, Header{});
            Writer writer(out, pack.source_key);
            writer.write_pack(pack);
            out.flush();
            if (!out || !out.seekp(0)) throw std::runtime_error("pack write failed");
            write_header(out, Header{pack.source_key, writer.size(), writer.digest()});
            out.flush();
            if (!out) throw std::runtime_error("pack write failed");
        }
        std::filesystem::rename(tmp, path);
    } catch (const std::exception& e) {
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        throw std::runtime_error(av::path_text(path) + ": " + e.what());
    }
}

// Custom viewmodels only. The launcher reads the small discovery index, while
// native rendering trusts only the checksummed inner AIMVALPK archive.
Pack read_skin_pack(const std::filesystem::path& path)
{
    auto input = open_input(path);
    const auto length = start_input(input);
    if (length < 16 || length > max_pack_bytes) throw std::runtime_error("invalid skin pack length");
    char magic[8];
    input.read(magic, 8);
    if (std::memcmp(magic, "AIMVALZ1", 8) != 0) {
        input.close();
        return read_pack(path);
    }
    std::uint32_t size{}, index{};
    input.read(reinterpret_cast<char*>(&size), 4);
    input.read(reinterpret_cast<char*>(&index), 4);
    if (!input || size < 76 || size > max_pack_bytes || index < 2 || index > 65536 || length <= 16u + index)
        throw std::runtime_error("invalid compressed skin header");
    input.seekg(16u + index);
    std::vector<char> frame(static_cast<std::size_t>(length) - 16u - index);
    if (!input.read(frame.data(), static_cast<std::streamsize>(frame.size())) ||
        ZSTD_getFrameContentSize(frame.data(), frame.size()) != size ||
        ZSTD_findFrameCompressedSize(frame.data(), frame.size()) != frame.size())
        throw std::runtime_error("invalid skin Zstandard frame");
    auto bytes = std::make_unique_for_overwrite<std::uint8_t[]>(size);
    if (ZSTD_decompress(bytes.get(), size, frame.data(), frame.size()) != size)
        throw std::runtime_error("skin decompression failed");
    try {
        const auto header = parse_header(bytes.get(), size);
        return decode_payload(header, std::span<const std::uint8_t>(bytes.get() + header_size, size - header_size));
    } catch (const std::exception& e) {
        throw std::runtime_error(av::path_text(path) + ": " + e.what());
    }
}

Pack read_pack(const std::filesystem::path& path)
{
    const auto start = av::asset_trace::now();
    try {
        auto input = open_input(path);
        const auto length = start_input(input);
        std::array<std::uint8_t, header_size> hdr_buf{};
        if (length < header_size) throw std::runtime_error("truncated pack header");
        copy_from(input, hdr_buf.data(), hdr_buf.size());
        const auto header = parse_header(hdr_buf.data(), length);
        std::vector<std::uint8_t> payload(static_cast<std::size_t>(header.size));
        copy_from(input, payload.data(), payload.size());
        auto pack = decode_payload(header, payload);
        if (av::asset_trace::enabled()) {
            av::asset_trace::elapsed("pack.read-checksum-parse", start, av::path_text(path.filename()));
        }
        return pack;
    } catch (const std::exception& e) {
        throw std::runtime_error(av::path_text(path) + ": " + e.what());
    }
}

bool pack_is_current(const std::filesystem::path& path, std::uint64_t source_key)
{
    try {
        auto input = open_input(path);
        const auto length = start_input(input);
        if (length < header_size) return false;
        std::array<std::uint8_t, header_size> hdr_buf{};
        copy_from(input, hdr_buf.data(), hdr_buf.size());
        const auto header = parse_header(hdr_buf.data(), length);
        if (header.source_key != source_key) return false;
        Hash hash;
        hash.update(&header.source_key, sizeof(header.source_key));
        hash_bytes(hash, input, header.size);
        return hash.digest() == header.checksum;
    } catch (...) {
        return false;
    }
}

} // namespace av::assets
