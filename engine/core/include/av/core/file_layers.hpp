#pragma once

#include <filesystem>
#include <optional>
#include <vector>

namespace av {

[[nodiscard]] std::filesystem::path pack_root(const std::filesystem::path& data_root);

class FileLayers {
public:
    explicit FileLayers(std::vector<std::filesystem::path> roots);

    // Uses .upstream/open-aim under repo_root when AIMVAL_UPSTREAM is unset.
    [[nodiscard]] static FileLayers from_content(const std::filesystem::path& repo_root);

    // Union of from_content for repo_root and every ancestor. A client launched from build/
    // still finds the repo's assets-local, content overrides and .upstream layers.
    [[nodiscard]] static FileLayers upward(const std::filesystem::path& repo_root);

    [[nodiscard]] std::optional<std::filesystem::path> resolve(
        const std::filesystem::path& relative_path) const;

private:
    std::vector<std::filesystem::path> roots_;
};

}
