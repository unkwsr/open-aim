#include "migration.hpp"

#include "av/core/path_text.hpp"

#include "player_data.hpp"
#include "player_settings.hpp"

#include "av/core/json.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "av/platform/valorant_running.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <fstream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <system_error>
#include <unordered_map>
#include <utility>

namespace aimval {
namespace fs = std::filesystem;
using nlohmann::json;
namespace {

constexpr std::size_t max_storage_file = 256ull * 1024 * 1024;
constexpr std::size_t max_entries = 200000;
constexpr std::size_t log_block = 32768;
constexpr std::array<unsigned char, 8> table_magic{0x57, 0xfb, 0x80, 0x8b,
                                                   0x24, 0x75, 0x47, 0xdb};

struct Timed {
    std::uint64_t sequence{};
    bool deleted{};
    std::string value;
};

std::string read_bytes(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open " + av::path_text(path));
    input.seekg(0, std::ios::end);
    const auto size = input.tellg();
    if (size < 0 || static_cast<std::uint64_t>(size) > max_storage_file) {
        throw std::runtime_error("Storage file is too large: " + path.filename().string());
    }
    std::string data(static_cast<std::size_t>(size), '\0');
    input.seekg(0, std::ios::beg);
    input.read(data.data(), static_cast<std::streamsize>(data.size()));
    if (!input && !data.empty()) throw std::runtime_error("Cannot read " + av::path_text(path));
    return data;
}

std::uint32_t varint32(std::string_view data, std::size_t& offset)
{
    std::uint32_t result = 0;
    for (int shift = 0; shift <= 28; shift += 7) {
        if (offset >= data.size()) throw std::runtime_error("Truncated varint");
        const auto byte = static_cast<unsigned char>(data[offset++]);
        result |= static_cast<std::uint32_t>(byte & 0x7f) << shift;
        if ((byte & 0x80) == 0) return result;
    }
    throw std::runtime_error("Invalid varint");
}

std::uint64_t varint64(std::string_view data, std::size_t& offset)
{
    std::uint64_t result = 0;
    for (int shift = 0; shift <= 63; shift += 7) {
        if (offset >= data.size()) throw std::runtime_error("Truncated varint");
        const auto byte = static_cast<unsigned char>(data[offset++]);
        result |= static_cast<std::uint64_t>(byte & 0x7f) << shift;
        if ((byte & 0x80) == 0) return result;
    }
    throw std::runtime_error("Invalid varint");
}

std::string_view span(std::string_view data, std::size_t offset, std::size_t length)
{
    if (offset > data.size() || length > data.size() - offset) {
        throw std::runtime_error("Truncated storage record");
    }
    return data.substr(offset, length);
}

void append_utf8(std::string& out, std::uint32_t code)
{
    if (code <= 0x7f) {
        out += static_cast<char>(code);
    } else if (code <= 0x7ff) {
        out += static_cast<char>(0xc0 | (code >> 6));
        out += static_cast<char>(0x80 | (code & 0x3f));
    } else if (code <= 0xffff) {
        out += static_cast<char>(0xe0 | (code >> 12));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
        out += static_cast<char>(0x80 | (code & 0x3f));
    } else {
        out += static_cast<char>(0xf0 | (code >> 18));
        out += static_cast<char>(0x80 | ((code >> 12) & 0x3f));
        out += static_cast<char>(0x80 | ((code >> 6) & 0x3f));
        out += static_cast<char>(0x80 | (code & 0x3f));
    }
}

std::string utf16_to_utf8(std::string_view bytes)
{
    std::string result;
    result.reserve(bytes.size());
    for (std::size_t i = 0; i + 1 < bytes.size(); i += 2) {
        const auto unit = static_cast<std::uint32_t>(
            static_cast<unsigned char>(bytes[i]) |
            (static_cast<unsigned char>(bytes[i + 1]) << 8));
        if (unit >= 0xd800 && unit <= 0xdbff && i + 3 < bytes.size()) {
            const auto low = static_cast<std::uint32_t>(
                static_cast<unsigned char>(bytes[i + 2]) |
                (static_cast<unsigned char>(bytes[i + 3]) << 8));
            if (low >= 0xdc00 && low <= 0xdfff) {
                append_utf8(result, 0x10000 + ((unit - 0xd800) << 10) + (low - 0xdc00));
                i += 2;
                continue;
            }
        }
        append_utf8(result, unit);
    }
    return result;
}

// Chromium stores strings with a one byte type prefix: 0 is UTF-16LE, 1 is Latin-1.
std::string decode_value(std::string_view raw)
{
    if (raw.empty()) return {};
    const auto type = static_cast<unsigned char>(raw.front());
    const auto body = raw.substr(1);
    if (type == 0) return utf16_to_utf8(body);
    if (type == 1) return std::string(body);
    return std::string(raw);
}

struct StorageKey {
    std::string origin;
    std::string key;
};

std::optional<StorageKey> split_key(std::string_view raw)
{
    if (raw.size() < 3 || raw.front() != '_') return std::nullopt;
    const auto separator = raw.find('\x00', 1);
    if (separator == std::string_view::npos || separator <= 1) return std::nullopt;
    std::size_t key_start = separator + 1;
    if (key_start < raw.size() && raw[key_start] == '\x01') ++key_start;
    if (key_start >= raw.size()) return std::nullopt;
    return StorageKey{std::string(raw.substr(1, separator - 1)),
                      std::string(raw.substr(key_start))};
}

bool better(const Timed& next, const Timed& current, bool seen)
{
    return !seen || next.sequence >= current.sequence;
}

void apply_put(std::unordered_map<std::string, Timed>& entries, std::string_view raw,
               std::uint64_t sequence, std::string_view payload)
{
    if (entries.size() >= max_entries) throw std::runtime_error("Too many storage entries");
    auto& entry = entries[std::string(raw)];
    if (better(Timed{sequence, false, std::string(payload)}, entry, true)) {
        entry = Timed{sequence, false, std::string(payload)};
    }
}

void apply_delete(std::unordered_map<std::string, Timed>& entries, std::string_view raw,
                  std::uint64_t sequence)
{
    auto& entry = entries[std::string(raw)];
    if (better(Timed{sequence, true, {}}, entry, true)) entry = Timed{sequence, true, {}};
}

void parse_write_batch(std::string_view batch,
                       std::unordered_map<std::string, Timed>& entries)
{
    if (batch.size() < 12) throw std::runtime_error("Truncated write batch");
    std::uint64_t sequence = 0;
    for (int i = 0; i < 8; ++i) {
        sequence |= static_cast<std::uint64_t>(static_cast<unsigned char>(batch[i]))
                    << (8 * i);
    }
    std::uint32_t count = 0;
    for (int i = 0; i < 4; ++i) {
        count |= static_cast<std::uint32_t>(
                     static_cast<unsigned char>(batch[8 + i]))
                 << (8 * i);
    }
    std::size_t offset = 12;
    for (std::uint32_t index = 0; index < count; ++index) {
        if (offset >= batch.size()) throw std::runtime_error("Truncated write batch");
        const auto tag = static_cast<unsigned char>(batch[offset++]);
        const auto key_length = varint32(batch, offset);
        const auto key = span(batch, offset, key_length);
        offset += key_length;
        if (tag == 1) {
            const auto value_length = varint32(batch, offset);
            const auto value = span(batch, offset, value_length);
            offset += value_length;
            apply_put(entries, key, sequence + index, value);
        } else if (tag == 0) {
            apply_delete(entries, key, sequence + index);
        } else {
            throw std::runtime_error("Unknown write batch entry");
        }
    }
}

void parse_log(const fs::path& path, std::unordered_map<std::string, Timed>& entries)
{
    const auto data = read_bytes(path);
    std::string assembled;
    bool pending = false;
    for (std::size_t block = 0; block < data.size(); block += log_block) {
        const auto chunk = std::string_view(data).substr(block, log_block);
        std::size_t offset = 0;
        while (offset + 7 <= chunk.size()) {
            const auto length =
                static_cast<std::size_t>(static_cast<unsigned char>(chunk[offset + 4])) |
                (static_cast<std::size_t>(static_cast<unsigned char>(chunk[offset + 5])) << 8);
            const auto type = static_cast<unsigned char>(chunk[offset + 6]);
            offset += 7;
            if (type == 0 && length == 0) break;
            if (offset + length > chunk.size()) return;
            const auto payload = chunk.substr(offset, length);
            offset += length;
            if (type == 1) {
                if (pending) assembled.clear();
                parse_write_batch(payload, entries);
                pending = false;
            } else if (type == 2) {
                assembled.assign(payload);
                pending = true;
            } else if (type == 3 && pending) {
                assembled += payload;
            } else if (type == 4 && pending) {
                assembled += payload;
                parse_write_batch(assembled, entries);
                assembled.clear();
                pending = false;
            } else if (type == 3 || type == 4) {
                return;
            }
        }
    }
}

std::vector<std::pair<std::string, std::string>> block_entries(std::string_view block)
{
    if (block.size() < 4) throw std::runtime_error("Truncated block");
    std::size_t offset = 0;
    std::uint32_t restarts = 0;
    for (int i = 0; i < 4; ++i) {
        restarts |= static_cast<std::uint32_t>(
                        static_cast<unsigned char>(block[block.size() - 4 + i]))
                    << (8 * i);
    }
    const std::size_t footer = 4 + static_cast<std::size_t>(restarts) * 4;
    if (footer > block.size()) throw std::runtime_error("Invalid block restarts");
    const auto end = block.size() - footer;
    std::vector<std::pair<std::string, std::string>> result;
    std::string key;
    offset = 0;
    while (offset < end) {
        const auto shared = varint32(block, offset);
        const auto not_shared = varint32(block, offset);
        const auto value_length = varint32(block, offset);
        if (shared > key.size() || offset + not_shared > end) {
            throw std::runtime_error("Invalid block entry");
        }
        key.resize(shared);
        key.append(block.substr(offset, not_shared));
        offset += not_shared;
        if (offset + value_length > end) throw std::runtime_error("Invalid block value");
        result.emplace_back(key, std::string(block.substr(offset, value_length)));
        offset += value_length;
    }
    return result;
}

struct Handle {
    std::size_t offset{};
    std::size_t size{};
};

Handle read_handle(std::string_view data, std::size_t& offset)
{
    const auto block_offset = varint64(data, offset);
    const auto block_size = varint64(data, offset);
    return Handle{static_cast<std::size_t>(block_offset), static_cast<std::size_t>(block_size)};
}

std::string read_block(std::string_view file, Handle handle)
{
    if (handle.offset > file.size() || handle.size > file.size() - handle.offset) {
        throw std::runtime_error("Storage block out of range");
    }
    auto block = file.substr(handle.offset, handle.size);
    if (handle.offset + handle.size >= file.size()) {
        throw std::runtime_error("Storage block has no trailer");
    }
    const auto compression =
        static_cast<unsigned char>(file[handle.offset + handle.size]);
    if (compression == 0) return std::string(block);
    if (compression == 1) return snappy_decompress(block);
    throw std::runtime_error("Unsupported storage compression");
}

void parse_table(const fs::path& path, std::unordered_map<std::string, Timed>& entries)
{
    const auto data = read_bytes(path);
    if (data.size() < 48 ||
        std::memcmp(data.data() + data.size() - 8, table_magic.data(), table_magic.size()) !=
            0) {
        throw std::runtime_error("Not a LevelDB table: " + path.filename().string());
    }
    const auto footer = std::string_view(data).substr(data.size() - 48);
    std::size_t offset = 0;
    read_handle(footer, offset);
    const auto index = read_handle(footer, offset);
    for (const auto& [internal, encoded] : block_entries(read_block(data, index))) {
        if (internal.size() < 8) continue;
        std::size_t handle_offset = 0;
        const auto handle = read_handle(encoded, handle_offset);
        for (const auto& [key, value] : block_entries(read_block(data, handle))) {
            if (key.size() < 8) continue;
            const auto trailer = static_cast<unsigned char>(key[key.size() - 8]);
            std::uint64_t sequence = 0;
            for (int i = 7; i >= 0; --i) {
                sequence = (sequence << 8) | static_cast<unsigned char>(key[key.size() - 8 + i]);
            }
            sequence >>= 8;
            const auto user = std::string_view(key).substr(0, key.size() - 8);
            if (trailer == 1) apply_put(entries, user, sequence, value);
            else if (trailer == 0) apply_delete(entries, user, sequence);
        }
    }
}

bool compare_name(const fs::path& left, const fs::path& right)
{
    return left.filename().string() < right.filename().string();
}

std::uint64_t fnv1a(std::string_view text)
{
    std::uint64_t hash = 1469598103934665603ull;
    for (const auto byte : text) {
        hash ^= static_cast<unsigned char>(byte);
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string hex64(std::uint64_t value)
{
    constexpr std::string_view digits = "0123456789abcdef";
    std::string text(16, '0');
    for (int i = 15; i >= 0; --i) {
        text[static_cast<std::size_t>(i)] = digits[value & 15];
        value >>= 4;
    }
    return text;
}

bool numeric(std::string_view text, double low, double high, double& result)
{
    if (text.empty()) return false;
    std::string copy(text);
    char* end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);
    if (end != copy.c_str() + copy.size() || !std::isfinite(value) || value < low ||
        value > high) {
        return false;
    }
    result = value;
    return true;
}

bool integer(std::string_view text, int low, int high, int& result)
{
    double value = 0;
    if (!numeric(text, low, high, value) || value != std::floor(value)) return false;
    result = static_cast<int>(value);
    return true;
}

const std::map<std::string, std::string, std::less<>>& skin_keys()
{
    static const std::map<std::string, std::string, std::less<>> keys{
        {"es-classic-skin", "classic"}, {"es-shorty-skin", "shorty"},
        {"es-frenzy-skin", "frenzy"}, {"es-ghost-skin", "ghost"},
        {"es-bandit-skin", "bandit"}, {"es-sheriff-skin", "sheriff"},
        {"es-stinger-skin", "stinger"}, {"es-spectre-skin", "spectre"},
        {"es-bucky-skin", "bucky"}, {"es-judge-skin", "judge"},
        {"es-bulldog-skin", "bulldog"}, {"es-guardian-skin", "guardian"},
        {"es-warden-skin", "warden"}, {"es-phantom-skin", "phantom"},
        {"es-vandal-skin", "vandal"}, {"es-marshal-skin", "marshal"},
        {"es-outlaw-skin", "outlaw"}, {"es-operator-skin", "operator"},
        {"es-ares-skin", "ares"}, {"es-odin-skin", "odin"},
        {"es-melee-skin", "melee"},
    };
    return keys;
}

}  // namespace

std::string snappy_decompress(std::string_view input, std::size_t expected_size)
{
    std::size_t offset = 0;
    const auto length = varint64(input, offset);
    if (length > (1ull << 30) || (expected_size && length != expected_size)) {
        throw std::runtime_error("Invalid snappy length");
    }
    std::string output;
    output.reserve(static_cast<std::size_t>(length));
    while (offset < input.size() && output.size() < length) {
        const auto tag = static_cast<unsigned char>(input[offset++]);
        const auto type = tag & 3;
        if (type == 0) {
            auto literal = static_cast<std::size_t>(tag >> 2);
            if (literal < 60) {
                ++literal;
            } else {
                const auto extra = literal - 59;
                if (extra > 4 || offset + extra > input.size()) {
                    throw std::runtime_error("Invalid snappy literal");
                }
                std::size_t value = 0;
                for (std::size_t i = 0; i < extra; ++i) {
                    value |= static_cast<std::size_t>(
                                 static_cast<unsigned char>(input[offset + i]))
                             << (8 * i);
                }
                offset += extra;
                literal = value + 1;
            }
            if (offset + literal > input.size() || output.size() + literal > length) {
                throw std::runtime_error("Truncated snappy literal");
            }
            output.append(input.substr(offset, literal));
            offset += literal;
            continue;
        }
        std::size_t copy_length = 0;
        std::size_t copy_offset = 0;
        if (type == 1) {
            copy_length = ((tag >> 2) & 7) + 4;
            if (offset >= input.size()) throw std::runtime_error("Truncated snappy copy");
            copy_offset = (static_cast<std::size_t>(tag & 0xe0) << 3) |
                          static_cast<unsigned char>(input[offset++]);
        } else if (type == 2) {
            copy_length = (tag >> 2) + 1;
            if (offset + 2 > input.size()) throw std::runtime_error("Truncated snappy copy");
            copy_offset = static_cast<unsigned char>(input[offset]) |
                          (static_cast<std::size_t>(
                               static_cast<unsigned char>(input[offset + 1]))
                           << 8);
            offset += 2;
        } else {
            copy_length = (tag >> 2) + 1;
            if (offset + 4 > input.size()) throw std::runtime_error("Truncated snappy copy");
            for (int i = 0; i < 4; ++i) {
                copy_offset |= static_cast<std::size_t>(
                                   static_cast<unsigned char>(input[offset + i]))
                               << (8 * i);
            }
            offset += 4;
        }
        if (copy_offset == 0 || copy_offset > output.size() ||
            output.size() + copy_length > length) {
            throw std::runtime_error("Invalid snappy copy");
        }
        for (std::size_t i = 0; i < copy_length; ++i) {
            output += output[output.size() - copy_offset];
        }
    }
    if (output.size() != length) throw std::runtime_error("Truncated snappy block");
    return output;
}

std::vector<StorageEntry> read_chromium_local_storage(const std::filesystem::path& directory)
{
    std::error_code error;
    if (!fs::is_directory(directory, error)) {
        throw std::runtime_error("No Local Storage folder at " + av::path_text(directory));
    }
    std::vector<fs::path> logs;
    std::vector<fs::path> tables;
    for (fs::directory_iterator it(directory, error), end; !error && it != end;
         it.increment(error)) {
        if (!it->is_regular_file()) continue;
        const auto extension = it->path().extension();
        if (extension == L".log") logs.push_back(it->path());
        else if (extension == L".ldb") tables.push_back(it->path());
    }
    if (error) throw std::runtime_error("Cannot list " + av::path_text(directory));
    std::ranges::sort(logs, compare_name);
    std::ranges::sort(tables, compare_name);

    std::unordered_map<std::string, Timed> entries;
    for (const auto& table : tables) parse_table(table, entries);
    for (const auto& log : logs) parse_log(log, entries);

    std::vector<StorageEntry> result;
    for (const auto& [raw, timed] : entries) {
        if (timed.deleted) continue;
        const auto key = split_key(raw);
        if (!key) continue;
        StorageEntry entry{key->origin, key->key, decode_value(timed.value)};
        if (entry.key.empty() || entry.value.empty()) continue;
        result.push_back(std::move(entry));
    }
    std::ranges::sort(result, [](const StorageEntry& left, const StorageEntry& right) {
        if (left.key != right.key) return left.key < right.key;
        return left.origin < right.origin;
    });
    return result;
}

std::filesystem::path upstream_profile_root()
{
    const auto appdata = _wgetenv(L"APPDATA");
    if (!appdata || !*appdata) return {};
    return fs::path(appdata) / L"AimTrainer";
}

bool process_running(std::string_view executable_name)
{
    if (executable_name.empty()) return false;
    const std::wstring target(executable_name.begin(), executable_name.end());
    try {
        return av::running_executable(target.c_str());
    } catch (const std::runtime_error&) {
        return false;
    }
}

std::filesystem::path migration_marker_path(const std::filesystem::path& aimval_root)
{
    return aimval_root / L"migration.json";
}

MigrationPreview preview_upstream_profile(const std::filesystem::path& profile,
                                          const std::filesystem::path& aimval_root)
{
    MigrationPreview preview;
    preview.source = profile;
    std::error_code error;
    if (!fs::is_directory(profile, error)) {
        preview.warnings.push_back("The openVaim profile was not found.");
        return preview;
    }
    const auto storage = profile / L"Local Storage" / L"leveldb";
    if (!fs::is_directory(storage, error)) {
        preview.warnings.push_back("The openVaim Local Storage folder was not found.");
        return preview;
    }
    preview.found = true;
    if (process_running("openVaim.exe") || process_running("AimTrainer.exe")) {
        preview.warnings.push_back(
            "openVaim appears to be running. Close it so recent changes are saved to disk "
            "before importing.");
    }
    if (fs::exists(profile / L"shell-settings.json", error)) {
        preview.warnings.push_back(
            "openVaim shell-settings.json (vsync and shell settings) is not imported.");
    }
    if (fs::is_directory(profile / L"IndexedDB", error)) {
        for (fs::directory_iterator it(profile / L"IndexedDB", error), end;
             !error && it != end; it.increment(error)) {
            if (it->is_directory()) preview.indexed_databases++;
        }
        if (preview.indexed_databases) {
            preview.warnings.push_back(
                "IndexedDB databases were found but are not imported because openVaim does "
                "not use them.");
        }
    }

    const auto entries = read_chromium_local_storage(storage);
    std::string hash_input;
    for (const auto& entry : entries) {
        ++preview.total_keys;
        hash_input += entry.origin;
        hash_input += '\0';
        hash_input += entry.key;
        hash_input += '\0';
        hash_input += entry.value;
        hash_input += '\0';
    }
    preview.source_hash = fnv1a(hash_input);

    const auto marker_path = migration_marker_path(
        aimval_root.empty() ? player_data_root() : aimval_root);
    try {
        if (fs::exists(marker_path)) {
            const auto marker = av::read_json(marker_path);
            preview.applied = marker.value("format", std::string{}) == "aimval-migration" &&
                              marker.value("formatVersion", 0) == 1 &&
                              marker.value("sourceHash", std::string{}) ==
                                  hex64(preview.source_hash);
        }
    } catch (const std::exception&) {
        preview.applied = false;
    }

    nlohmann::json skins = json::object();
    for (const auto& entry : entries) {
        const auto& key = entry.key;
        if (key == "al-sensitivity-v1") {
            double value = 0;
            if (numeric(entry.value, .001, 10., value)) {
                preview.settings["sensitivity"] = value;
                ++preview.recognized;
            } else {
                preview.warnings.push_back("The openVaim sensitivity value was invalid.");
            }
            continue;
        }
        if (key == "es-mouse-dpi") {
            int value = 0;
            if (integer(entry.value, 1, 100000, value)) {
                preview.settings["dpi"] = value;
                ++preview.recognized;
            } else {
                preview.warnings.push_back("The openVaim DPI value was invalid.");
            }
            continue;
        }
        if (key == "aim-ui-lang") {
            if (entry.value == "en" || entry.value == "ko" || entry.value == "ja" ||
                entry.value == "zh") {
                preview.ui["language"] = entry.value;
                ++preview.recognized;
            } else {
                preview.warnings.push_back("The openVaim language value was invalid.");
            }
            continue;
        }
        if (key == "aim-agent") {
            if (entry.value == "jett" || entry.value == "neon" || entry.value == "chamber") {
                preview.ui["agent"] = entry.value;
                ++preview.recognized;
            } else {
                preview.warnings.push_back("The openVaim agent value was invalid.");
            }
            continue;
        }
        if (const auto skin = skin_keys().find(key); skin != skin_keys().end()) {
            if (entry.value.size() <= 64) {
                skins[skin->second] = entry.value;
                ++preview.recognized;
            }
            continue;
        }
        if (key == "al-crosshair-v1") {
            preview.warnings.push_back(
                "The openVaim crosshair is stored as a code string, so AimVal keeps the "
                "current crosshair.");
        } else if (key == "al-keybinds-v1") {
            preview.warnings.push_back(
                "openVaim keybind action names do not map to AimVal binds, so keybinds were "
                "not imported.");
        } else if (key == "al-workshop-runs-v1") {
            preview.warnings.push_back(
                "openVaim run history uses Workshop drill ids that AimVal does not record.");
        }
        ++preview.skipped;
    }
    if (!skins.empty()) {
        preview.ui["skins"] = std::move(skins);
    }
    // Report conflicts instead of choosing a policy. The preview still shows incoming values,
    // and the caller decides whether to keep AimVal's value or take openVaim's.
    const auto settings_path =
        (aimval_root.empty() ? player_data_root() : aimval_root) / L"settings.json";
    try {
        if (fs::exists(settings_path)) {
            const auto current = av::read_json(settings_path);
            if (current.is_object()) {
                for (const auto* field : {"sensitivity", "dpi"}) {
                    const std::string key(field);
                    if (!preview.settings.contains(key) || !current.contains(key)) continue;
                    const auto incoming = preview.settings.at(key);
                    const auto existing = current.at(key);
                    bool same = existing == incoming;
                    if (existing.is_number() && incoming.is_number()) {
                        same = std::abs(existing.get<double>() - incoming.get<double>()) <
                            1e-9;
                    }
                    if (same) continue;
                    preview.conflicts.push_back({{"field", key},
                                                 {"current", existing},
                                                 {"incoming", incoming}});
                    preview.warnings.push_back(
                        "AimVal already has a different " + key +
                        " value; importing would replace it.");
                }
            }
        }
    } catch (const std::exception&) {
        preview.warnings.push_back(
            "The AimVal settings file could not be read for conflict checks.");
    }
    if (preview.total_keys == 0) {
        preview.warnings.push_back("The openVaim Local Storage folder has no saved values.");
    }
    return preview;
}

MigrationResult apply_migration(const std::filesystem::path& aimval_root,
                                const MigrationPreview& preview, bool force)
{
    if (!preview.found) throw std::runtime_error("There is no openVaim profile to import.");
    if (preview.applied && !force) return {false, 0, 0, migration_marker_path(aimval_root)};
    if (preview.settings.empty() && preview.ui.empty()) {
        throw std::runtime_error("The openVaim profile has no supported values to import.");
    }
    const auto backup = create_player_backup(aimval_root, "pre-import");

    MigrationResult result;
    result.marker = migration_marker_path(aimval_root);
    const auto settings_path = aimval_root / L"settings.json";
    const auto ui_path = aimval_root / L"settings.ui.json";
    const bool settings_existed = fs::exists(settings_path);
    const bool ui_existed = fs::exists(ui_path);

    try {
        if (!preview.settings.empty()) {
            json document = json::object();
            if (fs::exists(settings_path)) {
                const auto existing = av::read_json(settings_path);
                if (!existing.is_object()) {
                    throw std::runtime_error("The AimVal settings file is not an object.");
                }
                document = existing;
            }
            for (const auto& [key, value] : preview.settings.items()) {
                document[key] = value;
                ++result.settings_written;
            }
            save_player_json(settings_path, document);
        }
        if (!preview.ui.empty()) {
            json document = json::object();
            if (fs::exists(ui_path)) {
                const auto existing = av::read_json(ui_path);
                if (!existing.is_object()) {
                    throw std::runtime_error(
                        "The AimVal UI preferences file is not an object.");
                }
                document = existing;
            }
            for (const auto& [key, value] : preview.ui.items()) {
                if (key == "skins") {
                    auto merged = document.value("skins", json::object());
                    if (!merged.is_object()) merged = json::object();
                    for (const auto& [weapon, skin] : value.items()) merged[weapon] = skin;
                    document["skins"] = std::move(merged);
                } else {
                    document[key] = value;
                }
                ++result.ui_written;
            }
            save_player_json(ui_path, document);
        }

        json marker{
            {"format", "aimval-migration"},
            {"formatVersion", 1},
            {"source", av::path_text(preview.source)},
            {"sourceHash", hex64(preview.source_hash)},
            {"sections", json::array()},
            {"skipped", preview.skipped},
            {"appliedUtc", player_timestamp()},
        };
        if (!preview.settings.empty()) marker["sections"].push_back("settings");
        if (!preview.ui.empty()) marker["sections"].push_back("ui");
        save_player_json(result.marker, marker);
    } catch (const std::exception& problem) {
        // A marker is written only after both files, so a failed second write would leave a
        // half import. Restore the pre-import settings instead of accepting that state.
        if (!backup.empty() && fs::exists(backup / L"backup.json")) {
            try {
                const auto bundle = validate_player_bundle(backup);
                restore_player_bundle(aimval_root, bundle,
                                      categories(PlayerCategory::settings));
            } catch (const std::exception& restore_problem) {
                throw std::runtime_error(
                    std::string(problem.what()) +
                    "; restoring the pre-import backup also failed: " +
                    restore_problem.what());
            }
        }
        // A settings file that did not exist before the import must not survive it. The
        // pre-import backup can hold other categories and no settings at all, in which case
        // restore_player_bundle returns without touching the file the import created.
        std::error_code ignored;
        if (!settings_existed) fs::remove(settings_path, ignored);
        if (!ui_existed) fs::remove(ui_path, ignored);
        throw;
    }
    result.imported = true;
    return result;
}

}  // namespace aimval
