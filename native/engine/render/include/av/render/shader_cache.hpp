#pragma once

// Cache only fully expanded, trusted HLSL compiled with no macros or include handler.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <xxhash.h>
#include "av/core/asset_trace.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace av::render::shader_cache {
using Microsoft::WRL::ComPtr;

struct Request {
    std::string_view source;
    const char* label;
    const char* entry;
    const char* target;
    UINT flags1;
    UINT flags2 = 0;
};

inline constexpr std::array<char, 8> file_magic{'A', 'V', 'D', 'X', 'B', 'C', '3', '\0'};
inline constexpr std::size_t max_bytecode = 4 * 1024 * 1024;

inline std::string hex(XXH128_hash_t hash)
{
    return std::format("{:016x}{:016x}", hash.high64, hash.low64);
}

// A source identity includes the diagnostic name too: compiler options that embed debug info
// may make that name part of the output. Length framing avoids ambiguous string boundaries.
inline std::string key(const Request& request, std::string_view compiler)
{
    const auto source = XXH3_128bits(request.source.data(), request.source.size());
    const std::string_view label = request.label ? request.label : "";
    const std::string_view entry = request.entry ? request.entry : "";
    const std::string_view target = request.target ? request.target : "";
    const auto spec = std::format("v3:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}",
        compiler.size(), compiler, request.source.size(), hex(source), label.size(), label,
        entry.size(), entry, target.size(), target, request.flags1, request.flags2);
    return hex(XXH3_128bits(spec.data(), spec.size()));
}

// The actual loaded compiler DLL's file identity, not merely the nominal DLL name.
// This also invalidates the cache across serviced versions of D3DCompiler_47.
inline const std::string& compiler_identity() noexcept
{
    static const std::string fingerprint = []() -> std::string {
        try {
            HMODULE module{};
            (void)GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                    reinterpret_cast<LPCWSTR>(&D3DCompile), &module);
            // Some toolchains expose an import thunk as the function address. Use the actual
            // loaded D3DCompiler_47 module in that case, not the calling executable.
            const auto imported = GetModuleHandleW(L"d3dcompiler_47.dll");
            if (!imported || !GetProcAddress(imported, "D3DCompile")) return {};
            if (module != imported) module = imported;
            std::array<wchar_t, 32768> name{};
            const auto length = GetModuleFileNameW(module, name.data(), static_cast<DWORD>(name.size()));
            if (!length || length >= name.size()) return {};
            std::ifstream input(std::filesystem::path(name.data()), std::ios::binary);
            if (!input) return {};
            std::unique_ptr<XXH3_state_t, decltype(&XXH3_freeState)> state(XXH3_createState(), &XXH3_freeState);
            if (!state || XXH3_128bits_reset(state.get()) != XXH_OK) return {};
            std::array<char, 64 * 1024> bytes{};
            std::uint64_t total = 0;
            while (input) {
                input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                const auto n = input.gcount();
                if (n > 0) {
                    total += static_cast<std::uint64_t>(n);
                    if (XXH3_128bits_update(state.get(), bytes.data(), static_cast<std::size_t>(n)) != XXH_OK)
                        return {};
                }
            }
            if (!input.eof() || input.bad() || !total) return {};
            return hex(XXH3_128bits_digest(state.get()));
        } catch (...) { return {}; }
    }();
    return fingerprint;
}

inline std::filesystem::path file_in(const Request& request, const std::filesystem::path& root) noexcept
try {
    const auto& compiler = compiler_identity();
    if (compiler.empty() || !root.is_absolute()) return {};
    return root / ("v3-" + key(request, compiler) + ".dxbc");
} catch (...) { return {}; }

inline std::filesystem::path path(const Request& request) noexcept
try {
    const auto* enabled = _wgetenv(L"AIMVAL_SHADER_CACHE");
    if (enabled && std::wstring_view(enabled) == L"0") return {};
    std::filesystem::path root;
    if (const auto* override_dir = _wgetenv(L"AIMVAL_SHADER_CACHE_DIR"); override_dir && *override_dir) {
        root = override_dir;
    } else {
        const auto* app = _wgetenv(L"LOCALAPPDATA");
        if (!app || !*app) return {};
        root = std::filesystem::path(app) / "openVaim" / "shader-cache";
    }
    return file_in(request, root);
} catch (...) { return {}; }

inline std::uint64_t path_tag(const std::filesystem::path& path)
{
    const auto name = path.filename().native();
    return XXH3_64bits(name.data(), name.size() * sizeof(name[0]));
}

inline std::uint32_t u32(const unsigned char* bytes)
{
    std::uint32_t out{};
    std::memcpy(&out, bytes, sizeof(out));
    return out;
}

// DXBC container: fixed header, chunk offset table, then individually sized chunks.
// Validate the declared size and ranges before passing cached bytes back to D3D.
inline bool valid(const void* data, std::size_t n)
{
    if (!data || n < 36 || n > max_bytecode) return false;
    const auto* b = static_cast<const unsigned char*>(data);
    if (std::memcmp(b, "DXBC", 4) || u32(b + 24) != n) return false;
    const auto count = u32(b + 28);
    if (!count || count > 1024 || count > (n - 32) / 4) return false;
    const std::size_t table_end = 32 + std::size_t{count} * 4;
    std::vector<std::pair<std::size_t, std::size_t>> ranges;
    ranges.reserve(count);
    bool shader = false;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::size_t start = u32(b + 32 + i * 4);
        if (start < table_end || start > n - 8 || start % 4) return false;
        const std::size_t size = u32(b + start + 4);
        if (size > n - start - 8) return false;
        if (size && (!std::memcmp(b + start, "SHDR", 4) || !std::memcmp(b + start, "SHEX", 4))) shader = true;
        ranges.emplace_back(start, start + 8 + size);
    }
    std::sort(ranges.begin(), ranges.end());
    for (std::size_t i = 1; i < ranges.size(); ++i)
        if (ranges[i - 1].second > ranges[i].first) return false;
    return shader;
}

inline ComPtr<ID3DBlob> read(const std::filesystem::path& path) noexcept
try {
    if (path.empty()) return {};
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    const auto end = static_cast<std::streamoff>(in.tellg());
    constexpr std::size_t header = file_magic.size() + 3 * sizeof(std::uint64_t);
    if (end < static_cast<std::streamoff>(header + 36) ||
        end > static_cast<std::streamoff>(header + max_bytecode)) return {};
    in.seekg(0);
    std::array<char, file_magic.size()> magic{};
    std::uint64_t tag{}, n{}, checksum{};
    if (!in.read(magic.data(), magic.size()) || magic != file_magic ||
        !in.read(reinterpret_cast<char*>(&tag), sizeof(tag)) || tag != path_tag(path) ||
        !in.read(reinterpret_cast<char*>(&n), sizeof(n)) || n != static_cast<std::uint64_t>(end) - header ||
        !in.read(reinterpret_cast<char*>(&checksum), sizeof(checksum))) return {};
    ComPtr<ID3DBlob> code;
    if (FAILED(D3DCreateBlob(static_cast<SIZE_T>(n), &code)) ||
        !in.read(static_cast<char*>(code->GetBufferPointer()), static_cast<std::streamsize>(n)) ||
        XXH3_64bits(code->GetBufferPointer(), static_cast<std::size_t>(n)) != checksum ||
        !valid(code->GetBufferPointer(), static_cast<std::size_t>(n))) return {};
    return code;
} catch (...) { return {}; }

inline void write(const std::filesystem::path& path, ID3DBlob* code) noexcept
{
    if (path.empty() || !code) return;
    std::filesystem::path tmp;
    try {
        const auto n = code->GetBufferSize();
        if (!valid(code->GetBufferPointer(), n)) return;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return;
        static std::atomic<unsigned long long> serial{};
        tmp = path;
        tmp += std::format(".{}.{}.{}.tmp", GetCurrentProcessId(), GetCurrentThreadId(), serial++);
        const std::uint64_t size = n;
        const auto tag = path_tag(path);
        const auto digest = XXH3_64bits(code->GetBufferPointer(), n);
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(file_magic.data(), file_magic.size());
        out.write(reinterpret_cast<const char*>(&tag), sizeof(tag));
        out.write(reinterpret_cast<const char*>(&size), sizeof(size));
        out.write(reinterpret_cast<const char*>(&digest), sizeof(digest));
        out.write(static_cast<const char*>(code->GetBufferPointer()), static_cast<std::streamsize>(n));
        out.close();
        if (out && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return;
    } catch (...) { /* Disk cache is optional. */ }
    if (!tmp.empty()) {
        std::error_code ignored;
        std::filesystem::remove(tmp, ignored);
    }
}

inline void trace(std::string_view event, const Request& request,
                   asset_trace::Clock::time_point started,
                   asset_trace::Clock::time_point ended = {}) noexcept
{
    if (!asset_trace::enabled()) return;
    try {
        asset_trace::elapsed(event, started, std::format("{} {} {}", request.label, request.entry, request.target), ended);
    } catch (...) {}
}

// This interface deliberately cannot accept macro definitions or include handlers. Callers with
// those inputs must expand them before using this cache, or use ordinary D3DCompile directly.
namespace detail {
template <typename Create>
inline HRESULT compile_at(const Request& request, const std::filesystem::path& file,
                          ID3DBlob** code, ID3DBlob** errors, Create&& create,
                          HRESULT& creation)
{
    creation = E_FAIL;
    const auto started = asset_trace::now();
    if (code && !file.empty()) {
        if (auto held = read(file)) {
            const auto read_finished = asset_trace::now();
            creation = create(held.Get());
            if (SUCCEEDED(creation)) {
                *code = held.Detach();
                if (errors) *errors = nullptr;
                trace("shader.cache-hit", request, started, read_finished);
                return S_OK;
            }
            trace("shader.cache-rejected", request, started);
        }
    }
    const auto compiling = asset_trace::now();
    const auto hr = D3DCompile(request.source.data(), request.source.size(), request.label,
        nullptr, nullptr, request.entry, request.target, request.flags1, request.flags2, code, errors);
    trace("shader.compile", request, compiling);
    if (SUCCEEDED(hr) && code && *code) {
        creation = create(*code);
        if (SUCCEEDED(creation) && !file.empty()) write(file, *code);
    }
    return hr;
}
} // namespace detail

// Keep compiler and device HRESULTs distinct. A rejected cache hit retries exactly once
// with the original compiler contract. The caller must allow the callback to replace its
// output objects on retry (ReleaseAndGetAddressOf) and handle final creation failure.
template <typename Create>
inline HRESULT compile_checked(const Request& request, ID3DBlob** code, ID3DBlob** errors,
                               bool persist, Create&& create, HRESULT& creation)
{
    return detail::compile_at(request, persist ? path(request) : std::filesystem::path{},
                              code, errors, create, creation);
}

template <typename Create>
inline HRESULT compile_checked_in(const Request& request, const std::filesystem::path& root,
                                  ID3DBlob** code, ID3DBlob** errors, Create&& create,
                                  HRESULT& creation)
{
    return detail::compile_at(request, file_in(request, root), code, errors, create, creation);
}

// An explicit cache directory allows isolated diagnostics without changing the user cache.
inline HRESULT compile_in(const Request& request, const std::filesystem::path& root,
                          ID3DBlob** code, ID3DBlob** errors)
{
    HRESULT creation{};
    return compile_checked_in(request, root, code, errors, [](ID3DBlob*) { return S_OK; }, creation);
}

inline HRESULT compile(const Request& request, ID3DBlob** code, ID3DBlob** errors,
                       bool persist = true)
{
    HRESULT creation{};
    return compile_checked(request, code, errors, persist, [](ID3DBlob*) { return S_OK; }, creation);
}
}
