#include "av/assets/pack.hpp"

#include <xxhash.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <fstream>
#include <memory>
#include <random>
#include <stdexcept>
#include <type_traits>

namespace av::assets {
namespace {

static_assert(std::endian::native == std::endian::little);
static_assert(sizeof(Vertex) == sizeof(float) * 18 && std::is_trivially_copyable_v<Vertex>);

constexpr std::array<char, 8> magic{'A', 'I', 'M', 'V', 'A', 'L', 'P', 'K'};
constexpr auto header_size = magic.size() + sizeof(pack_version) + 3 * sizeof(std::uint64_t);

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
        throw std::runtime_error(path.string() + ": cannot open file");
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

void copy_to(std::ostream& stream, const void* data, std::size_t bytes)
{
    if (bytes && !stream.write(static_cast<const char*>(data),
                               static_cast<std::streamsize>(bytes))) {
        throw std::runtime_error("pack write failed");
    }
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

struct Header {
    std::uint64_t source_key{};
    std::uint64_t size{};
    std::uint64_t checksum{};
};

void write_header(std::ostream& output, const Header& header)
{
    copy_to(output, magic.data(), magic.size());
    copy_to(output, &pack_version, sizeof(pack_version));
    copy_to(output, &header.source_key, sizeof(header.source_key));
    copy_to(output, &header.size, sizeof(header.size));
    copy_to(output, &header.checksum, sizeof(header.checksum));
}

Header read_header(std::istream& input, std::uint64_t length)
{
    if (length < header_size) {
        throw std::runtime_error("truncated pack header");
    }
    decltype(magic)::value_type signature[magic.size()];
    copy_from(input, signature, sizeof(signature));
    if (!std::equal(magic.begin(), magic.end(), signature)) {
        throw std::runtime_error("invalid pack signature");
    }
    std::uint32_t version;
    copy_from(input, &version, sizeof(version));
    if (version != pack_version) {
        throw std::runtime_error("unsupported pack version");
    }
    Header header;
    copy_from(input, &header.source_key, sizeof(header.source_key));
    copy_from(input, &header.size, sizeof(header.size));
    copy_from(input, &header.checksum, sizeof(header.checksum));
    if (header.size != length - header_size) {
        throw std::runtime_error("pack payload length mismatch");
    }
    return header;
}

bool checksum_matches(std::istream& input, const Header& header)
{
    Hash hash;
    hash.update(&header.source_key, sizeof(header.source_key));
    hash_bytes(hash, input, header.size);
    return hash.digest() == header.checksum;
}

template <typename T>
constexpr bool flat = (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) ||
                      std::is_enum_v<T> || std::is_same_v<T, Vertex>;

template <bool Writing>
class Archive {
public:
    using Stream = std::conditional_t<Writing, std::ostream, std::istream>;
    using Pointer = std::conditional_t<Writing, const void*, void*>;

    explicit Archive(Stream& stream, std::uint64_t remaining = 0)
        : stream_(stream), remaining_(remaining)
    {
    }

    std::uint64_t size() const { return size_; }
    std::uint64_t remaining() const { return remaining_; }
    std::uint64_t checksum() const { return hash_.digest(); }

    void hash_key(std::uint64_t key) { hash_.update(&key, sizeof(key)); }

    template <typename... T>
    void fields(T&... values)
    {
        (value(values), ...);
    }

private:
    void bytes(Pointer data, std::size_t count)
    {
        if constexpr (Writing) {
            copy_to(stream_, data, count);
            hash_.update(data, count);
            size_ += count;
        } else {
            if (count > remaining_) {
                throw std::runtime_error("field exceeds pack payload");
            }
            copy_from(stream_, data, count);
            remaining_ -= count;
        }
    }

    template <typename T>
    void value(T& item)
    {
        using Type = std::remove_const_t<T>;
        if constexpr (flat<Type>) {
            bytes(std::addressof(item), sizeof(item));
        } else if constexpr (std::is_same_v<Type, bool>) {
            std::uint8_t encoded{};
            if constexpr (Writing) {
                encoded = item ? 1 : 0;
            }
            value(encoded);
            if constexpr (!Writing) {
                if (encoded > 1) {
                    throw std::runtime_error("invalid pack boolean");
                }
                item = encoded != 0;
            }
        } else {
            visit(*this, item);
        }
    }

    template <typename T, std::size_t N>
    void value(std::array<T, N>& item)
    {
        bytes(item.data(), sizeof(T) * N);
    }

    template <typename T, std::size_t N>
    void value(const std::array<T, N>& item)
    {
        bytes(item.data(), sizeof(T) * N);
    }

    template <typename T>
    void sequence(T& item)
    {
        using Element = typename T::value_type;
        std::uint64_t count = item.size();
        value(count);
        if constexpr (!Writing) {
            const auto element_size = flat<Element> ? sizeof(Element) : sizeof(std::uint64_t);
            if (count > remaining_ / element_size || count > item.max_size()) {
                throw std::runtime_error("invalid pack container length");
            }
            item.resize(static_cast<std::size_t>(count));
        }
        if constexpr (flat<Element>) {
            bytes(item.data(), item.size() * sizeof(Element));
        } else {
            for (auto& element : item) {
                value(element);
            }
        }
    }

    template <typename T>
    void value(std::vector<T>& item) { sequence(item); }

    template <typename T>
    void value(const std::vector<T>& item) { sequence(item); }

    void value(std::string& item) { sequence(item); }
    void value(const std::string& item) { sequence(item); }

    Stream& stream_;
    std::uint64_t size_{};
    std::uint64_t remaining_{};
    Hash hash_;
};

template <typename A, typename T>
void visit(A& a, T& x)
{
    using Type = std::remove_const_t<T>;
    if constexpr (std::is_same_v<Type, Pack>) {
        a.fields(x.scene, x.blobs, x.images);
    } else if constexpr (std::is_same_v<Type, Scene>) {
        a.fields(x.meshes, x.nodes, x.materials, x.textures, x.roots);
    } else if constexpr (std::is_same_v<Type, PackedBlob>) {
        a.fields(x.name, x.bytes);
    } else if constexpr (std::is_same_v<Type, PackedImage>) {
        a.fields(x.name, x.texture);
    } else if constexpr (std::is_same_v<Type, Mesh>) {
        a.fields(x.name, x.primitives);
    } else if constexpr (std::is_same_v<Type, Primitive>) {
        a.fields(x.vertices, x.indices, x.material, x.mode);
    } else if constexpr (std::is_same_v<Type, Node>) {
        a.fields(x.name, x.mesh, x.parent, x.local, x.world, x.extras);
    } else if constexpr (std::is_same_v<Type, Material>) {
        a.fields(x.name, x.base_color, x.emissive, x.metallic, x.roughness, x.normal_scale,
                 x.occlusion_strength, x.alpha_cutoff, x.alpha_mode, x.double_sided,
                 x.base_color_texture, x.normal_texture, x.metallic_roughness_texture,
                 x.occlusion_texture, x.emissive_texture, x.extras);
    } else if constexpr (std::is_same_v<Type, Texture>) {
        a.fields(x.format, x.srgb, x.mips);
    } else if constexpr (std::is_same_v<Type, TextureMip>) {
        a.fields(x.width, x.height, x.bytes);
    } else if constexpr (std::is_same_v<Type, TextureSlot>) {
        a.fields(x.texture, x.uv_set, x.offset, x.scale, x.rotation,
                 x.wrap_s, x.wrap_t, x.min_filter, x.mag_filter);
    }
}

}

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
    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }
    const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
    auto temporary = path;
    temporary += ".tmp-" + std::to_string(ticks) + "-" + std::to_string(std::random_device{}());
    try {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        write_header(output, {});
        Archive<true> archive(output);
        archive.hash_key(pack.source_key);
        archive.fields(pack);
        if (!output.seekp(0)) {
            throw std::runtime_error("cannot seek pack header");
        }
        write_header(output, {pack.source_key, archive.size(), archive.checksum()});
        output.close();
        if (!output) {
            throw std::runtime_error("cannot close pack");
        }
        std::filesystem::rename(temporary, path);
    } catch (const std::exception& error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

Pack read_pack(const std::filesystem::path& path)
{
    try {
        auto input = open_input(path);
        const auto length = start_input(input);
        const auto header = read_header(input, length);
        if (!checksum_matches(input, header)) {
            throw std::runtime_error("pack checksum mismatch");
        }
        if (!input.seekg(header_size)) {
            throw std::runtime_error("cannot seek pack payload");
        }
        Pack pack;
        pack.source_key = header.source_key;
        Archive<false> archive(input, header.size);
        archive.fields(pack);
        if (archive.remaining() != 0) {
            throw std::runtime_error("unexpected extra pack data");
        }
        return pack;
    } catch (const std::exception& error) {
        throw std::runtime_error(path.string() + ": " + error.what());
    }
}

bool pack_is_current(const std::filesystem::path& path, std::uint64_t source_key)
{
    try {
        auto input = open_input(path);
        const auto length = start_input(input);
        const auto header = read_header(input, length);
        return header.source_key == source_key && checksum_matches(input, header);
    } catch (const std::exception&) {
        return false;
    }
}

}
