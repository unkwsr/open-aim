#include "av/core/glb.hpp"

#include "av/core/path_text.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

namespace av {
namespace {

constexpr std::uint32_t glb_magic = 0x46546C67u;
constexpr std::uint32_t json_chunk = 0x4E4F534Au;

std::uint32_t read_u32(const std::byte* at)
{
    std::uint32_t value = 0;
    std::memcpy(&value, at, 4);
    return value;
}

void write_u32(std::vector<std::byte>& out, std::uint32_t value)
{
    const auto* raw = reinterpret_cast<const std::byte*>(&value);
    out.insert(out.end(), raw, raw + 4);
}

}

std::vector<std::byte> read_bytes(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw std::runtime_error("cannot read " + av::path_text(path));
    }
    const auto size = static_cast<std::size_t>(file.tellg());
    std::vector<std::byte> bytes(size);
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!file) {
        throw std::runtime_error("cannot read " + av::path_text(path));
    }
    return bytes;
}

std::optional<std::vector<std::byte>> glb_without_null_bounds(std::span<const std::byte> glb)
{
    if (glb.size() < 20 || read_u32(glb.data()) != glb_magic
        || read_u32(glb.data() + 16) != json_chunk) {
        return std::nullopt;
    }
    const std::size_t json_length = read_u32(glb.data() + 12);
    if (json_length > glb.size() - 20) {
        return std::nullopt;
    }
    const auto* text_begin = reinterpret_cast<const char*>(glb.data() + 20);
    auto doc = nlohmann::json::parse(text_begin, text_begin + json_length, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || !doc.contains("accessors")
        || !doc["accessors"].is_array()) {
        return std::nullopt;
    }
    bool changed = false;
    for (auto& accessor : doc["accessors"]) {
        if (!accessor.is_object()) {
            continue;
        }
        for (const char* key : {"min", "max"}) {
            const auto it = accessor.find(key);
            if (it != accessor.end() && it->is_array()
                && std::ranges::any_of(*it, [](const nlohmann::json& v) { return v.is_null(); })) {
                accessor.erase(it);
                changed = true;
            }
        }
    }
    if (!changed) {
        return std::nullopt;
    }
    auto text = doc.dump();
    text.append((4 - text.size() % 4) % 4, ' ');
    const auto rest = glb.subspan(20 + json_length);
    std::vector<std::byte> out;
    out.reserve(20 + text.size() + rest.size());
    write_u32(out, glb_magic);
    write_u32(out, 2);
    write_u32(out, static_cast<std::uint32_t>(20 + text.size() + rest.size()));
    write_u32(out, static_cast<std::uint32_t>(text.size()));
    write_u32(out, json_chunk);
    const auto* chars = reinterpret_cast<const std::byte*>(text.data());
    out.insert(out.end(), chars, chars + text.size());
    out.insert(out.end(), rest.begin(), rest.end());
    return out;
}

}
