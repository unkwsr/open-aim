#pragma once

// d3dcompiler.h pulls in Windows.h before the other render headers.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <xxhash.h>
#include <array>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <format>
#include <string_view>

namespace av::vm::stock_cache {
using Microsoft::WRL::ComPtr;
// The caller compiles one fully expanded, embedded source with no defines or include handler.
inline std::filesystem::path path(std::string_view source, std::string_view entry, std::string_view target) noexcept
try {
    const auto* app = _wgetenv(L"LOCALAPPDATA");
    if (!app || !*app) return {};
    const auto hash = XXH3_128bits(source.data(), source.size());
    const auto key = std::format("v2-d3dcompiler47-{}-{:016x}{:016x}-{}-{}.dxbc",
        D3DCOMPILE_ENABLE_STRICTNESS, hash.high64, hash.low64, entry, target);
    return std::filesystem::path(app) / "openVaim" / "shader-cache" / key;
} catch (...) { return {}; }
inline std::uint64_t path_tag(const std::filesystem::path& p)
{
    const auto name = p.filename().native();
    return XXH3_64bits(name.data(), name.size() * sizeof(name[0]));
}
inline ComPtr<ID3DBlob> read(const std::filesystem::path& p) noexcept
try {
    ComPtr<ID3DBlob> code;
    if (p.empty()) return code;
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    const auto end = static_cast<std::streamoff>(in.tellg());
    if (end < 48 || end > 4 * 1024 * 1024) return code;
    in.seekg(0);
    std::uint64_t tag{}, checksum{};
    if (!in.read(reinterpret_cast<char*>(&tag), sizeof(tag)) || tag != path_tag(p)) return {};
    if (!in.read(reinterpret_cast<char*>(&checksum), sizeof(checksum))) return {};
    const auto n = static_cast<std::size_t>(end) - sizeof(tag) - sizeof(checksum);
    if (FAILED(D3DCreateBlob(n, &code)) ||
        !in.read(static_cast<char*>(code->GetBufferPointer()), static_cast<std::streamsize>(n)) ||
        std::memcmp(code->GetBufferPointer(), "DXBC", 4) ||
        XXH3_64bits(code->GetBufferPointer(), n) != checksum) return {};
    return code;
} catch (...) { return {}; }
inline void write(const std::filesystem::path& p, ID3DBlob* code) noexcept
{
    if (p.empty()) return;
    try {
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        if (ec) return;
        auto tmp = p;
        tmp += std::format(".{}.{}.tmp", GetCurrentProcessId(), GetCurrentThreadId());
        const auto n = code->GetBufferSize();
        const auto digest = XXH3_64bits(code->GetBufferPointer(), n);
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            const auto tag = path_tag(p);
            out.write(reinterpret_cast<const char*>(&tag), sizeof(tag));
            out.write(reinterpret_cast<const char*>(&digest), sizeof(digest));
            out.write(static_cast<const char*>(code->GetBufferPointer()), static_cast<std::streamsize>(n));
            out.close();
            if (!out) { std::filesystem::remove(tmp, ec); return; }
        }
        if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING))
            std::filesystem::remove(tmp, ec);
    } catch (...) { /* Disk cache is optional. */ }
}
}
