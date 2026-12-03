#include "updates.hpp"

#include "av/core/json.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace aimval {
namespace fs = std::filesystem;
namespace {

constexpr std::size_t max_version = 64;

bool version_token(std::string_view value)
{
    if (value.empty() || value.size() > max_version || value == "." || value == "..") {
        return false;
    }
    bool alphanumeric = false;
    for (const auto character : value) {
        const auto byte = static_cast<unsigned char>(character);
        if (std::isalnum(byte)) {
            alphanumeric = true;
            continue;
        }
        if (character != '.' && character != '_' && character != '+' && character != '-') {
            return false;
        }
    }
    return alphanumeric;
}

std::wstring widen(std::string_view value)
{
    std::wstring result;
    result.reserve(value.size());
    for (const auto character : value) result += static_cast<wchar_t>(character);
    return result;
}

}  // namespace

std::string running_build_version(const std::filesystem::path& executable)
{
    const auto slot = executable.parent_path();
    const auto versions = slot.parent_path();
    if (versions.filename() != L"versions" || slot.filename().empty()) return {};
    std::error_code error;
    // A slot keeps its own version after current.json moves on to a newer install.
    const auto marker = slot / L"version.json";
    if (fs::exists(marker, error)) {
        try {
            const auto version = av::read_json(marker).value("version", std::string{});
            if (version_token(version)) return version;
        } catch (const std::exception&) {
            // Fall back to current.json for an unreadable slot marker.
        }
    }
    const auto current = versions.parent_path() / L"current.json";
    if (!fs::exists(current, error)) return {};
    try {
        const auto document = av::read_json(current);
        if (document.value("slot", std::string{}) != slot.filename().string()) return {};
        const auto version = document.value("version", std::string{});
        return version_token(version) ? version : std::string{};
    } catch (const std::exception&) {
        return {};
    }
}

std::wstring updates_uri(std::string_view version)
{
    if (version.empty()) return L"aimval://updates";
    if (!version_token(version)) return {};
    return L"aimval://updates/" + widen(version);
}

bool open_updates_notes(std::string_view version)
{
    const auto uri = updates_uri(version);
    if (uri.empty()) return false;
    const auto result = ShellExecuteW(nullptr, L"open", uri.c_str(), nullptr, nullptr,
                                      SW_SHOWNORMAL);
    return reinterpret_cast<std::intptr_t>(result) > 32;
}

}  // namespace aimval
