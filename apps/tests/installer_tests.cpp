#include "installer.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace fs = std::filesystem;
using namespace av::installer;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<typename Function>
void rejects(Function operation, std::string_view reason = {}) {
    try {
        operation();
    } catch (const std::exception& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) return;
        throw;
    }
    throw std::runtime_error("Expected failure: " + std::string(reason));
}

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.good(), "Cannot open fixture");
    return {std::istreambuf_iterator<char>(file), {}};
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 2;
    try {
        if (std::wstring_view(argv[1]) == L"--verify-release") {
            const fs::path site(argv[2]);
            const auto index = read_channels(read(site / "channels.json"));
            for (const auto& [channel, version] : index) {
                const auto manifest = read_manifest(read(site / channel / "manifest.json"));
                require(manifest.version == version, "Channel version mismatch");
                for (const auto& file : manifest.files) {
                    verify_file(site / "blobs" / file.hash, file);
                }
                if (manifest.launcher) {
                    verify_file(site / "blobs" / manifest.launcher->hash, *manifest.launcher);
                }
                std::cout << channel << ' ' << version << ": " << manifest.files.size()
                          << " game files and " << manifest.content.size() << " upstream entries\n";
            }
            return 0;
        }
        const fs::path root(argv[1]);
        const auto key = read(root / "public");
        const auto envelope = read(root / "manifest");
        const auto manifest = read_manifest(envelope, key);
        require(manifest.version == "0.1.0" && manifest.files.size() == 1, "Invalid manifest");
        require(read_channels(read(root / "channels"), key).at("dev") == manifest.version,
            "Invalid channels");
        if (!public_key().empty() && public_key() == key) {
            require(read_manifest(envelope).version == manifest.version, "Invalid default key");
        }
        rejects([&] { read_manifest(envelope + "!", key); }, "signature rejected");
        rejects([&] { read_manifest(envelope, std::string(64, '0')); }, "signature rejected");
        for (const auto* name :
             {"traversal", "doubleDot", "absolute", "drive", "backslash", "reserved"}) {
            rejects([&] { read_manifest(read(root / name), key); }, "manifest path");
        }

        const auto partial = root / "payload.part";
        rejects([&] { download(argv[2], L"fixture-access-key", partial); });
        require(fs::file_size(partial) == 65536, "Interrupted download lost its prefix");
        download(argv[2], L"fixture-access-key", partial);
        verify_file(partial, manifest.files.front());
        const auto& content = manifest.content.front();
        verify_file(partial, content, true);
        auto wrong = manifest.files.front();
        wrong.hash.assign(64, '0');
        rejects([&] { verify_file(partial, wrong); }, "mismatch");

        const auto active = root / "active";
        const auto staging = root / "staged";
        fs::create_directory(active);
        fs::create_directory(staging);
        std::ofstream(active / "old") << "old";
        std::ofstream(staging / "new") << "new";
        rejects([&] { install_directory(staging, active); }, "Rename failed");
        require(read(active / "old") == "old" && read(staging / "new") == "new",
            "Failed version rename changed an existing version");
        install_directory(staging, root / "next");
        const auto pointer = root / "active.json";
        std::ofstream(pointer) << "active";
        rejects([&] { replace_file(staging, pointer); }, "Rename failed");
        require(read(pointer) == "active", "Failed pointer swap changed the old version");
        std::ofstream(staging) << "next";
        replace_file(staging, pointer);
        require(read(pointer) == "next" && read(root / "next" / "new") == "new",
            "Version activation failed");
        std::cout << "Installer signature, path, download, hash and swap checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
