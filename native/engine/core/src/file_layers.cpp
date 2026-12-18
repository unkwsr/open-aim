#include "av/core/file_layers.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

#ifdef _WIN32
#include <memory>
#endif

namespace av {
namespace {

std::filesystem::path env_path(const char* name)
{
#ifdef _WIN32
    // Environment keys here are ASCII. Keep path values in their native Windows encoding.
    const std::wstring wide_name(name, name + std::char_traits<char>::length(name));
    wchar_t* value = nullptr;
    std::size_t size = 0;
    if (_wdupenv_s(&value, &size, wide_name.c_str()) != 0 || !value) {
        return {};
    }
    const std::unique_ptr<wchar_t, decltype(&std::free)> owned(value, &std::free);
    return owned.get();
#else
    if (const auto* value = std::getenv(name)) {
        return value;
    }
    return {};
#endif
}

}

std::filesystem::path pack_root(const std::filesystem::path& data_root)
{
    auto root = env_path("AIMVAL_PACK_ROOT");
    return root.empty() ? data_root / "content" : root;
}

FileLayers::FileLayers(std::vector<std::filesystem::path> roots)
{
    // layers-existing-v1 (18 Dec 2026): keep only folders that exist, once each. Callers build layers for
    // every parent folder up to the drive root (about 70 roots in an install), almost all missing, and
    // resolve() tried each one per lookup: the sound bank's thousands of lookups took 30-70 s of engine start.
    roots_.reserve(roots.size());
    for (auto& root : roots) {
        if (root.empty()) continue;
        std::error_code error;
        if (!std::filesystem::is_directory(root, error)) continue;
        if (std::find(roots_.begin(), roots_.end(), root) != roots_.end()) continue;
        roots_.push_back(std::move(root));
    }
}

FileLayers FileLayers::from_content(const std::filesystem::path& repo_root)
{
    auto upstream = env_path("AIMVAL_UPSTREAM");
    if (upstream.empty()) {
        upstream = repo_root / ".upstream" / "open-aim";
    }
    // A client started without the launcher still finds the repo's local asset layer.
    auto assets = env_path("AIMVAL_ASSETS");
    std::error_code error;
    if (assets.empty() && std::filesystem::is_directory(repo_root / "assets-local", error)) {
        assets = repo_root / "assets-local";
    }
    return FileLayers({repo_root / "data" / "overrides", assets,
                       upstream / "app" / "site", upstream / "site", upstream / "base",
                       upstream / "app"});
}

FileLayers FileLayers::upward(const std::filesystem::path& repo_root)
{
    std::vector<std::filesystem::path> roots;
    for (auto dir = repo_root; !dir.empty(); dir = dir.parent_path()) {
        auto layers = from_content(dir);
        roots.insert(roots.end(), layers.roots_.begin(), layers.roots_.end());
        if (dir == dir.root_path()) {
            break;
        }
    }
    return FileLayers(std::move(roots));
}

std::optional<std::filesystem::path> FileLayers::resolve(
    const std::filesystem::path& relative_path) const
{
    if (relative_path.empty() || relative_path.has_root_path()) {
        return std::nullopt;
    }
    const auto normalized = relative_path.lexically_normal();
    if (*normalized.begin() == "..") {
        return std::nullopt;
    }
    for (const auto& root : roots_) {
        if (root.empty()) {
            continue;
        }
        auto candidate = root / normalized;
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error)) {
            return candidate;
        }
    }
    return std::nullopt;
}

}
