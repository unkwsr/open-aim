#include "av/render/shader_cache.hpp"

#include <windows.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace av::render {
namespace {

using Microsoft::WRL::ComPtr;

// Two independent 64-bit FNV-1a sums: the file name and a check that the file holds this key.
struct Key {
    std::uint64_t a = 14695981039346656037ull;
    std::uint64_t b = 0x84222325cbf29ce4ull;

    void add(const void* data, std::size_t size)
    {
        const auto* bytes = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < size; ++i) {
            a = (a ^ bytes[i]) * 1099511628211ull;
            b = (b ^ static_cast<unsigned char>(bytes[i] + 0x9e)) * 0x100000001b3ull + 0x2545f491ull;
        }
        const std::uint64_t length = size;
        a = (a ^ length) * 1099511628211ull;
        b = (b ^ ~length) * 0x100000001b3ull;
    }
    void add(const char* text) { add(text ? text : "", text ? std::strlen(text) : 0); }
    bool operator==(const Key&) const = default;
};

struct KeyHash {
    std::size_t operator()(const Key& key) const { return static_cast<std::size_t>(key.a ^ (key.b << 1)); }
};

// The compiler DLL that is loaded: its path, size and write time.
std::string compiler_identity()
{
    std::string id = "d3dcompiler " + std::to_string(D3D_COMPILER_VERSION);
    HMODULE module{};
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&D3DCompile), &module)) {
        std::array<wchar_t, MAX_PATH> path{};
        const auto length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (length && length < path.size()) {
            std::error_code error;
            const std::filesystem::path file(path.data());
            const auto size = std::filesystem::file_size(file, error);
            const auto time = std::filesystem::last_write_time(file, error);
            id += " " + file.filename().string() + " " + std::to_string(size) + " " +
                std::to_string(time.time_since_epoch().count());
        }
    }
    return id;
}

std::filesystem::path cache_folder()
{
    if (const auto* own = _wgetenv(L"AIMVAL_SHADER_CACHE"); own && *own) return own;
    if (const auto* appdata = _wgetenv(L"APPDATA"); appdata && *appdata)
        return std::filesystem::path(appdata) / "AimVal" / "shader-cache";
    return {};
}

constexpr char file_magic[8] = {'A', 'V', 'S', 'H', 'D', 'R', '0', '1'};

std::filesystem::path file_for(const std::filesystem::path& folder, const Key& key)
{
    char name[40];
    std::snprintf(name, sizeof name, "%016llx.cso", static_cast<unsigned long long>(key.a));
    return folder / name;
}

ComPtr<ID3DBlob> read_file(const std::filesystem::path& folder, const Key& key)
{
    if (folder.empty()) return {};
    std::ifstream in(file_for(folder, key), std::ios::binary);
    if (!in) return {};
    char magic[8]{};
    Key stored;
    std::uint64_t size{};
    in.read(magic, 8);
    in.read(reinterpret_cast<char*>(&stored.a), 8);
    in.read(reinterpret_cast<char*>(&stored.b), 8);
    in.read(reinterpret_cast<char*>(&size), 8);
    if (!in || std::memcmp(magic, file_magic, 8) != 0 || !(stored == key) || !size || size > 64u * 1024u * 1024u)
        return {};
    ComPtr<ID3DBlob> blob;
    if (FAILED(D3DCreateBlob(static_cast<SIZE_T>(size), &blob))) return {};
    in.read(static_cast<char*>(blob->GetBufferPointer()), static_cast<std::streamsize>(size));
    if (!in || in.peek() != std::char_traits<char>::eof()) return {};
    return blob;
}

void write_file(const std::filesystem::path& folder, const Key& key, ID3DBlob* blob)
{
    if (folder.empty()) return;
    std::error_code error;
    std::filesystem::create_directories(folder, error);
    const auto target = file_for(folder, key);
    auto partial = target;
    partial += "." + std::to_string(GetCurrentProcessId()) + "." + std::to_string(GetCurrentThreadId()) + ".tmp";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        const std::uint64_t size = blob->GetBufferSize();
        out.write(file_magic, 8);
        out.write(reinterpret_cast<const char*>(&key.a), 8);
        out.write(reinterpret_cast<const char*>(&key.b), 8);
        out.write(reinterpret_cast<const char*>(&size), 8);
        out.write(static_cast<const char*>(blob->GetBufferPointer()), static_cast<std::streamsize>(size));
        if (!out.flush()) {
            out.close();
            std::filesystem::remove(partial, error);
            return;
        }
    }
    std::filesystem::rename(partial, target, error);
    if (error) std::filesystem::remove(partial, error);
}

struct Cache {
    std::mutex mutex;
    std::unordered_map<Key, ComPtr<ID3DBlob>, KeyHash> shaders;
    std::string compiler = compiler_identity();
};

Cache& cache()
{
    static Cache instance;
    return instance;
}

} // namespace

HRESULT cached_compile(const void* source, std::size_t size, const char* name, const D3D_SHADER_MACRO* defines,
                       ID3DInclude* include, const char* entry, const char* target, unsigned flags1,
                       unsigned flags2, ID3DBlob** code, ID3DBlob** errors)
{
    const auto started = std::chrono::steady_clock::now();
    struct Add {
        std::chrono::steady_clock::time_point start;
        ~Add() { shader_compile_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(); }
    } add{started};
    if (errors) *errors = nullptr;
    if (include || !code) {
        return D3DCompile(source, size, name, defines, include, entry, target, flags1, flags2, code, errors);
    }
    auto& shared = cache();
    Key key;
    key.add(shared.compiler.data(), shared.compiler.size());
    key.add(source, size);
    key.add(name);
    key.add(entry);
    key.add(target);
    const unsigned flags[2]{flags1, flags2};
    key.add(flags, sizeof flags);
    for (auto* define = defines; define && define->Name; ++define) {
        key.add(define->Name);
        key.add(define->Definition);
    }
    const auto hand_out = [&](const ComPtr<ID3DBlob>& blob) {
        *code = blob.Get();
        (*code)->AddRef();
        return S_OK;
    };
    {
        const std::lock_guard lock(shared.mutex);
        if (const auto found = shared.shaders.find(key); found != shared.shaders.end()) return hand_out(found->second);
    }
    const auto folder = cache_folder();
    auto blob = read_file(folder, key);
    if (!blob) {
        const auto status = D3DCompile(source, size, name, defines, nullptr, entry, target, flags1, flags2,
                                       blob.GetAddressOf(), errors);
        if (FAILED(status)) return status;
        write_file(folder, key, blob.Get());
    }
    const std::lock_guard lock(shared.mutex);
    const auto [it, added] = shared.shaders.emplace(key, blob);
    return hand_out(it->second);
}

} // namespace av::render
