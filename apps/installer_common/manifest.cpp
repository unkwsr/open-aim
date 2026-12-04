#include "installer.hpp"
#include "public_key.hpp"

#include <monocypher-ed25519.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <set>
#include <stdexcept>

namespace av::installer {
namespace {
using Json = nlohmann::json;

bool hex(std::string_view value, std::size_t size) {
    return value.size() == size && value.find_first_not_of("0123456789abcdef") == value.npos;
}

template<std::size_t N>
std::array<std::uint8_t, N> decode(std::string_view value) {
    if (!hex(value, 2 * N)) throw std::runtime_error("Malformed signature or public key");
    constexpr std::string_view digits = "0123456789abcdef";
    std::array<std::uint8_t, N> bytes;
    for (std::size_t i = 0; i < N; ++i) {
        bytes[i] = static_cast<std::uint8_t>(
            16 * digits.find(value[2 * i]) + digits.find(value[2 * i + 1]));
    }
    return bytes;
}

Json checked_json(std::string_view envelope, std::string_view key) {
    if (envelope.size() <= 129 || envelope[128] != '\n') {
        throw std::runtime_error("Missing manifest signature");
    }
    const auto signature = decode<64>(envelope.substr(0, 128));
    const auto public_bytes = decode<32>(key);
    const auto body = envelope.substr(129);
    if (crypto_ed25519_check(signature.data(), public_bytes.data(),
            reinterpret_cast<const std::uint8_t*>(body.data()), body.size()) != 0) {
        throw std::runtime_error("Manifest signature rejected");
    }
    return Json::parse(body);
}

std::string safe_path(const Json& value, bool single_component = false) {
    auto path = value.get<std::string>();
    constexpr std::string_view allowed =
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-. @()+,[]!'/";
    if (path.find_first_not_of(allowed) != path.npos || path.find("..") != path.npos ||
        (single_component && path.find('/') != path.npos)) {
        throw std::runtime_error("Invalid manifest path");
    }
    std::string_view rest = path;
    for (;;) {
        const auto slash = rest.find('/');
        const auto part = rest.substr(0, slash);
        if (part.empty() || part.back() == '.' || part.back() == ' ') {
            throw std::runtime_error("Invalid manifest path component");
        }
        auto stem = part.substr(0, part.find('.'));
        stem = stem.substr(0, stem.find_last_not_of(' ') + 1);
        std::string base(stem);
        std::transform(base.begin(), base.end(), base.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (base == "con" || base == "prn" || base == "aux" || base == "nul" ||
            (base.size() == 4 && (base.starts_with("com") || base.starts_with("lpt")) &&
                base.back() >= '0' && base.back() <= '9')) {
            throw std::runtime_error("Reserved manifest path component");
        }
        if (slash == rest.npos) break;
        rest.remove_prefix(slash + 1);
    }
    return path;
}

File read_file(const Json& value, bool content) {
    const auto& size = value.at("size");
    auto hash = value.at(content ? "gitBlob" : "sha256").get<std::string>();
    if (!size.is_number_unsigned() || !hex(hash, content ? 40 : 64)) {
        throw std::runtime_error("Invalid manifest file metadata");
    }
    auto path = safe_path(value.at("path"));
    auto folded = path;
    std::ranges::transform(folded, folded.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto name = std::string_view(folded).substr(folded.find_last_of('/') + 1);
    if (folded.ends_with(".sys") || folded.starts_with("tools/") ||
        folded.find("/tools/") != folded.npos || name.starts_with("extract-") ||
        name == "extract.exe" || name == "extract.dll" || name.starts_with("cue4parse")) {
        throw std::runtime_error("Disallowed release file: " + path);
    }
    return {std::move(path), size.get<std::uint64_t>(), std::move(hash)};
}

std::vector<File> read_files(const Json& values, bool content) {
    if (!values.is_array()) throw std::runtime_error("Expected manifest file array");
    std::vector<File> files;
    std::set<std::string> paths;
    for (const auto& value : values) {
        auto file = read_file(value, content);
        auto folded = file.path;
        std::transform(folded.begin(), folded.end(), folded.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (!paths.insert(folded).second) throw std::runtime_error("Duplicate manifest path");
        files.push_back(std::move(file));
    }
    return files;
}
}

std::string_view public_key() {
#ifdef AIMVAL_TEST_PUBLIC_KEY
    return AIMVAL_TEST_PUBLIC_KEY;
#else
    return production_public_key;
#endif
}

Manifest read_manifest(std::string_view signed_bytes, std::string_view key) {
    const auto doc = checked_json(signed_bytes, key);
    const auto& content = doc.at("content");
    auto commit = content.at("upstreamCommit").get<std::string>();
    if (!hex(commit, 40)) throw std::runtime_error("Invalid upstream commit");
    Manifest result{
        safe_path(doc.at("version"), true),
        std::nullopt,
        read_files(doc.at("files"), false),
        std::move(commit),
        read_files(content.at("files"), true),
        doc.at("notes").get<std::string>(),
    };
    if (doc.contains("launcher") && !doc.at("launcher").is_null()) {
        result.launcher = read_file(doc.at("launcher"), false);
        if (result.launcher->path != "AimValLauncher.exe") {
            throw std::runtime_error("Invalid launcher path");
        }
    }
    return result;
}

std::map<std::string, std::string> read_channels(
    std::string_view signed_bytes, std::string_view key) {
    const auto doc = checked_json(signed_bytes, key);
    if (!doc.is_object()) throw std::runtime_error("Invalid channels document");
    std::map<std::string, std::string> channels;
    for (auto item = doc.begin(); item != doc.end(); ++item) {
        if (item.key() != "dev" && item.key() != "live") {
            throw std::runtime_error("Unknown release channel");
        }
        channels.emplace(item.key(), safe_path(item.value(), true));
    }
    return channels;
}
}
