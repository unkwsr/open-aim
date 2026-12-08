#include "installer.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

#include <array>
#include <fstream>
#include <stdexcept>
#include <tuple>

namespace av::installer {
namespace {
void check(BOOL ok, const char* operation) {
    if (!ok) throw std::system_error(GetLastError(), std::system_category(), operation);
}
struct BackgroundThread {
    BackgroundThread() {
        check(SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN),
              "Set download background mode");
    }
    ~BackgroundThread() { SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END); }
};

struct Handle {
    HINTERNET value{};
    Handle() = default;
    explicit Handle(HINTERNET handle, const char* operation) : value(handle) {
        check(handle != nullptr, operation);
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    Handle(Handle&& other) noexcept : value(other.value) { other.value = nullptr; }
    Handle& operator=(Handle&& other) noexcept {
        if (this != &other) {
            if (value) WinHttpCloseHandle(value);
            value = other.value;
            other.value = nullptr;
        }
        return *this;
    }
    ~Handle() {
        if (value) WinHttpCloseHandle(value);
    }
};

struct ConnectionKey {
    std::wstring host;
    INTERNET_PORT port{};
    bool secure{};
    bool operator<(const ConnectionKey& other) const {
        return std::tie(host, port, secure) < std::tie(other.host, other.port, other.secure);
    }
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

struct DownloadSession::Impl {
    Handle session;
    std::map<ConnectionKey, Handle> connections;

    Impl()
        : session(WinHttpOpen(L"AimVal Installer", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0),
                  "Open HTTP session") {
        check(WinHttpSetTimeouts(session.value, 15000, 15000, 15000, 30000), "Set HTTP timeouts");
#ifdef WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL
        DWORD http2 = WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(session.value, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2, sizeof(http2));
#endif
    }

    HINTERNET connect(const std::wstring& host, INTERNET_PORT port, bool secure, bool& reused) {
        const ConnectionKey key{host, port, secure};
        if (const auto it = connections.find(key); it != connections.end()) {
            reused = true;
            return it->second.value;
        }
        reused = false;
        Handle conn(WinHttpConnect(session.value, host.c_str(), port, 0), "Connect");
        const auto raw = conn.value;
        connections.emplace(key, std::move(conn));
        return raw;
    }

    void drop(const std::wstring& host, INTERNET_PORT port, bool secure) {
        connections.erase(ConnectionKey{host, port, secure});
    }
};

DownloadSession::DownloadSession() : impl_(std::make_unique<Impl>()) {}
DownloadSession::~DownloadSession() = default;

void DownloadSession::download(std::wstring_view url, std::wstring_view access_key,
                               const std::filesystem::path& partial,
                               const std::function<void(std::uint64_t, std::uint64_t)>& progress,
                               const std::atomic<bool>* cancel, const UpdatePause& pause,
                               std::wstring_view dev_access) {
    const BackgroundThread background;
    const auto check_cancel = [&] {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            throw std::runtime_error("Download cancelled");
        }
    };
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
    if (dev_access.find_first_of(L"\r\n") != dev_access.npos ||
        dev_access.find(L'\0') != dev_access.npos) {
        throw std::runtime_error("Invalid dev access code");
    }

    std::wstring resource(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength) resource.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    bool retried = false;
    int throttled = 0;
    for (;;) {
        while (pause && pause()) {
            check_cancel();
            Sleep(250);
        }
        check_cancel();
        auto offset = std::filesystem::exists(partial) ? std::filesystem::file_size(partial) : 0;
        bool reused = false;
        const auto conn = impl_->connect(host, parts.nPort, secure, reused);
        Handle request(WinHttpOpenRequest(conn, L"GET", resource.c_str(), nullptr,
            WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0),
            "Open download request");
        DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        check(WinHttpSetOption(request.value, WINHTTP_OPTION_REDIRECT_POLICY,
            &redirect, sizeof(redirect)), "Disable HTTP redirects");

        std::wstring headers = L"Accept-Encoding: identity\r\n";
        if (!access_key.empty()) headers += L"X-AimVal-Key: " + std::wstring(access_key) + L"\r\n";
        if (!dev_access.empty()) headers += L"X-AimVal-Access: " + std::wstring(dev_access) + L"\r\n";
        if (offset) headers += L"Range: bytes=" + std::to_wstring(offset) + L"-\r\n";

        if (!WinHttpSendRequest(request.value, headers.c_str(), static_cast<DWORD>(headers.size()),
                nullptr, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.value, nullptr)) {
            const DWORD err = GetLastError();
            impl_->drop(host, parts.nPort, secure);
            if (reused && !retried) {
                retried = true;
                continue;
            }
            throw std::system_error(err, std::system_category(), "Receive download response");
        }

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
        } else if ((status == 429 || status == 503) && throttled < 8) {
            // Server rate limit: wait (Retry-After when given, else backoff) and try again.
            DWORD wait = 1000u << (throttled < 5 ? throttled : 5);
            const auto after = query(request.value, WINHTTP_QUERY_RETRY_AFTER);
            if (!after.empty() && after.size() < 4 &&
                after.find_first_not_of(L"0123456789") == after.npos) {
                wait = static_cast<DWORD>(std::stoul(after)) * 1000u;
            }
            if (wait > 60000) wait = 60000;
            ++throttled;
            for (DWORD waited = 0; waited < wait; waited += 250) {
                check_cancel();
                Sleep(250);
            }
            continue;
        } else if (status == 401 || status == 403) {
            throw HttpAccessDenied(static_cast<int>(status),
                "Access denied. Enter a valid access key in AimVal Setup.");
        } else {
            throw std::runtime_error("Download HTTP status " + std::to_string(status));
        }

        std::ofstream output(partial, std::ios::binary | (offset ? std::ios::app : std::ios::trunc));
        if (!output) throw std::runtime_error("Cannot open partial download");
        std::array<char, 65536> buffer;
        std::uint64_t received = 0;
        bool paused = false;
        for (;;) {
            check_cancel();
            if (pause && pause()) {
                paused = true;
                break;
            }
            DWORD count = 0;
            check(WinHttpReadData(request.value, buffer.data(), buffer.size(), &count), "Read download");
            if (!count) break;
            received += count;
            if (expected && received > *expected) throw std::runtime_error("Oversized download");
            output.write(buffer.data(), count);
            if (!output) throw std::runtime_error("Write failed for partial download");
            if (progress) progress(offset + received, count);
        }
        output.close();
        if (!output) throw std::runtime_error("Could not close partial download");
        if (paused) {
            retried = false;
            continue; // Close the HTTP response and resume from the saved byte offset.
        }
        if (expected && received != *expected) throw std::runtime_error("Incomplete download");
        return;
    }
}

void download(std::wstring_view url, std::wstring_view access_key,
              const std::filesystem::path& partial,
              const std::function<void(std::uint64_t)>& progress,
              std::wstring_view dev_access) {
    DownloadSession session;
    session.download(url, access_key, partial,
                     progress ? [&, progress](std::uint64_t total, std::uint64_t) { progress(total); }
                              : std::function<void(std::uint64_t, std::uint64_t)>{},
                     nullptr, {}, dev_access);
}
}
