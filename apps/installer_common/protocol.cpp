#include "protocol.hpp"

#include <cwctype>

namespace av::installer {
namespace {

constexpr std::wstring_view scheme = L"aimval://";

std::wstring lower(std::wstring_view value)
{
    std::wstring result(value);
    for (auto& character : result) character = std::towlower(character);
    return result;
}

bool invite_code(std::string_view code)
{
    if (code.size() != 6) return false;
    for (const auto character : code) {
        if (!((character >= 'A' && character <= 'Z') ||
              (character >= '0' && character <= '9'))) {
            return false;
        }
    }
    return true;
}

std::string narrow(std::wstring_view value)
{
    std::string result;
    result.reserve(value.size());
    for (const auto character : value) {
        if (character > 0x7f) return {};
        result += static_cast<char>(character);
    }
    return result;
}

}  // namespace

bool valid_version_token(std::string_view value)
{
    if (value.empty() || value.size() > 64 || value == "." || value == "..") return false;
    bool alphanumeric = false;
    for (const auto character : value) {
        const auto byte = static_cast<unsigned char>(character);
        if ((byte >= '0' && byte <= '9') || (byte >= 'a' && byte <= 'z') ||
            (byte >= 'A' && byte <= 'Z')) {
            alphanumeric = true;
            continue;
        }
        if (character != '.' && character != '_' && character != '+' && character != '-') {
            return false;
        }
    }
    return alphanumeric;
}

ProtocolRequest parse_aimval_uri(std::wstring_view uri)
{
    if (uri.size() <= scheme.size() ||
        lower(uri.substr(0, scheme.size())) != scheme) {
        return {};
    }
    const auto rest = uri.substr(scheme.size());
    if (rest.find(L'?') != std::wstring_view::npos ||
        rest.find(L'#') != std::wstring_view::npos) {
        return {};
    }
    const auto slash = rest.find(L'/');
    const auto head = lower(rest.substr(0, slash));
    if (head == L"join") {
        if (slash == std::wstring_view::npos) return {};
        const auto code = narrow(rest.substr(slash + 1));
        if (!invite_code(code)) return {};
        return {ProtocolRequest::Kind::join, code};
    }
    if (head == L"updates") {
        if (slash == std::wstring_view::npos) {
            return {ProtocolRequest::Kind::updates, {}};
        }
        const auto version = narrow(rest.substr(slash + 1));
        if (!valid_version_token(version)) return {};
        return {ProtocolRequest::Kind::updates, version};
    }
    return {};
}

}  // namespace av::installer
