#include "installer.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>

#include <array>
#include <fstream>
#include <stdexcept>

namespace av::installer {
namespace {
void check(NTSTATUS status) {
    if (status < 0) {
        throw std::runtime_error("Windows hash operation failed: " + std::to_string(status));
    }
}
struct Hash {
    BCRYPT_ALG_HANDLE algorithm{};
    BCRYPT_HASH_HANDLE handle{};
    ~Hash() {
        if (handle) BCryptDestroyHash(handle);
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    }
    void update(const char* data, ULONG count) const {
        check(BCryptHashData(handle, reinterpret_cast<PUCHAR>(const_cast<char*>(data)), count, 0));
    }
};

std::string digest(const std::filesystem::path& path, bool git_blob) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open file for hashing: " + path.string());

    Hash hash;
    check(BCryptOpenAlgorithmProvider(&hash.algorithm,
        git_blob ? BCRYPT_SHA1_ALGORITHM : BCRYPT_SHA256_ALGORITHM, nullptr, 0));
    check(BCryptCreateHash(hash.algorithm, &hash.handle, nullptr, 0, nullptr, 0, 0));
    const auto size = std::filesystem::file_size(path);
    if (git_blob) {
        const auto header = "blob " + std::to_string(size);
        hash.update(header.c_str(), static_cast<ULONG>(header.size() + 1));
    }
    std::array<char, 65536> buffer;
    std::uint64_t bytes_read = 0;
    while (file.read(buffer.data(), buffer.size()) || file.gcount()) {
        hash.update(buffer.data(), static_cast<ULONG>(file.gcount()));
        bytes_read += file.gcount();
    }
    if (!file.eof() || file.bad() || bytes_read != size) {
        throw std::runtime_error("Cannot read file for hashing: " + path.string());
    }
    const ULONG length = git_blob ? 20 : 32;
    std::array<unsigned char, 32> bytes;
    check(BCryptFinishHash(hash.handle, bytes.data(), length, 0));
    std::string result;
    constexpr std::string_view digits = "0123456789abcdef";
    for (ULONG i = 0; i < length; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}

void move(const std::filesystem::path& staged, const std::filesystem::path& target, DWORD flags) {
    if (!MoveFileExW(staged.c_str(), target.c_str(), flags | MOVEFILE_WRITE_THROUGH)) {
        throw std::system_error(GetLastError(), std::system_category(), "Rename failed");
    }
}
}

std::string sha256(const std::filesystem::path& path) { return digest(path, false); }
std::string git_blob_sha1(const std::filesystem::path& path) { return digest(path, true); }

void verify_file(const std::filesystem::path& path, const File& file, bool git_blob) {
    if (std::filesystem::file_size(path) != file.size || digest(path, git_blob) != file.hash) {
        throw std::runtime_error("File hash or size mismatch: " + file.path);
    }
}

void replace_file(const std::filesystem::path& staged, const std::filesystem::path& target) {
    move(staged, target, MOVEFILE_REPLACE_EXISTING);
}

void install_directory(const std::filesystem::path& staged,
                       const std::filesystem::path& target) {
    // Rename into an unused version directory. Switch active versions with replace_file().
    if (!std::filesystem::is_directory(staged)) {
        throw std::runtime_error("Staged version directory is missing");
    }
    move(staged, target, 0);
}
}
