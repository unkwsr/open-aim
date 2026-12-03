#include "installer.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <array>
#include <fstream>
#include <stdexcept>

namespace av::installer {
namespace {
void check(BOOL ok, const char* operation) {
    if (!ok) throw std::system_error(GetLastError(), std::system_category(), operation);
}
struct Handle {
    HINTERNET value;
    explicit Handle(HINTERNET handle, const char* operation) : value(handle) {
        check(handle != nullptr, operation);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { WinHttpCloseHandle(value); }
};

std::wstring query(HINTERNET request, DWORD field) {
    std::array<wchar_t, 256> text{};
    DWORD size = sizeof(text);
    if (!WinHttpQueryHeaders(request, field, nullptr, text.data(), &size, nullptr)) {
        if (GetLastError() == ERROR_WINHTTP_HEADER_NOT_FOUND) return {};
        check(false, "Read HTTP header");
    }
    return text.data();
}

std::uint64_t number(std::wstring_view text) {
    if (text.empty() || text.find_first_not_of(L"0123456789") != text.npos) {
        throw std::runtime_error("Invalid HTTP length");
    }
    return std::stoull(std::wstring(text));
}
}

void download(std::wstring_view url, std::wstring_view access_key,
              const std::filesystem::path& partial,
              const std::function<void(std::uint64_t)>& progress) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
    check(WinHttpCrackUrl(url.data(), static_cast<DWORD>(url.size()), 0, &parts), "Parse URL");
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    if (!secure && (parts.nScheme != INTERNET_SCHEME_HTTP || host != L"127.0.0.1")) {
        throw std::runtime_error("Download requires HTTPS or loopback HTTP");
    }
    if (access_key.find_first_of(L"\r\n") != access_key.npos ||
        access_key.find(L'\0') != access_key.npos) {
        throw std::runtime_error("Invalid access key");
    }

    std::wstring resource(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength) resource.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    auto offset = std::filesystem::exists(partial) ? std::filesystem::file_size(partial) : 0;
    Handle session(WinHttpOpen(L"AimVal Installer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), "Open HTTP session");
    check(WinHttpSetTimeouts(session.value, 15000, 15000, 15000, 30000), "Set HTTP timeouts");
    Handle connection(WinHttpConnect(session.value, host.c_str(), parts.nPort, 0), "Connect");
    Handle request(WinHttpOpenRequest(connection.value, L"GET", resource.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0),
        "Open download request");
    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    check(WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY,
        &redirect, sizeof(redirect)), "Disable HTTP redirects");

    std::wstring headers = L"Accept-Encoding: identity\r\n";
    if (!access_key.empty()) headers += L"X-AimVal-Key: " + std::wstring(access_key) + L"\r\n";
    if (offset) headers += L"Range: bytes=" + std::to_wstring(offset) + L"-\r\n";
    check(WinHttpSendRequest(request.value, headers.c_str(), static_cast<DWORD>(headers.size()),
        nullptr, 0, 0, 0), "Send download request");
    check(WinHttpReceiveResponse(request.value, nullptr), "Receive download response");

    const auto status = number(query(request.value, WINHTTP_QUERY_STATUS_CODE));
    const auto range = query(request.value, WINHTTP_QUERY_CONTENT_RANGE);
    const auto length = query(request.value, WINHTTP_QUERY_CONTENT_LENGTH);
    if (status == 416 && offset && range == L"bytes */" + std::to_wstring(offset)) return;

    std::optional<std::uint64_t> expected;
    if (!length.empty()) expected = number(length);
    if (status == 206 && offset) {
        const auto prefix = L"bytes " + std::to_wstring(offset) + L"-";
        const auto slash = range.find('/');
        if (!range.starts_with(prefix) || slash == range.npos || slash <= prefix.size()) {
            throw std::runtime_error("Unexpected HTTP resume range");
        }
        const auto last = number(std::wstring_view(range).substr(prefix.size(), slash - prefix.size()));
        const auto total = number(std::wstring_view(range).substr(slash + 1));
        if (total <= offset || last != total - 1 || (expected && *expected != total - offset)) {
            throw std::runtime_error("Inconsistent HTTP resume range");
        }
        expected = total - offset;
    } else if (status == 200) {
        offset = 0;
    } else if (status == 401 || status == 403) {
        throw std::runtime_error("Access denied. Enter a valid access key in AimVal Setup.");
    } else {
        throw std::runtime_error("Download HTTP status " + std::to_string(status));
    }

    std::ofstream output(partial, std::ios::binary | (offset ? std::ios::app : std::ios::trunc));
    if (!output) throw std::runtime_error("Cannot open partial download");
    std::array<char, 65536> buffer;
    std::uint64_t received = 0;
    for (;;) {
        DWORD count = 0;
        check(WinHttpReadData(request.value, buffer.data(), buffer.size(), &count), "Read download");
        if (!count) break;
        received += count;
        if (expected && received > *expected) throw std::runtime_error("Oversized download");
        output.write(buffer.data(), count);
        if (!output) throw std::runtime_error("Write failed for partial download");
        if (progress) progress(offset + received);
    }
    output.close();
    if (!output || (expected && received != *expected)) {
        throw std::runtime_error("Incomplete download");
    }
}
}
