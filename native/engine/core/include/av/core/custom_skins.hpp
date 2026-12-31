#pragma once
#include <cstdlib>
#include <atomic>
#include <memory>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace av::custom_skins {
// The desktop scanner sends only accepted IDs and supported capabilities.
// The catalog is immutable once the client has started its worker threads.
// Per-ID timing published by the model loader. Never re-read the pack on input.
struct Playback {
    std::atomic<unsigned> attacks{0};
    std::atomic<unsigned> loop_ms{0}, end_ms{0};
};
struct Skin {
    std::filesystem::path folder;
    std::string weapon;
    bool audio{};
    bool vfx{};
    std::string flags;
    bool has(char c) const { return flags.find(c) != flags.npos; }
    std::string base_id;
    std::filesystem::path overlay;
    std::shared_ptr<Playback> playback{std::make_shared<Playback>()};
    std::filesystem::path asset(const std::filesystem::path& relative) const {
        if (!overlay.empty() && std::filesystem::is_regular_file(overlay / relative))
            return overlay / relative;
        return folder / relative;
    }
};
inline std::map<std::string, Skin, std::less<>> catalog;
inline bool managed{};
inline void mount()
{
    const auto* root = _wgetenv(L"AIMVAL_SKIN_ROOT");
    // skin-limit-v1: a long list comes in several values (custom-skins.js, listEnv). A colour always follows its skin.
    std::string list;
    for (int part = 1;; ++part) {
        const auto* more = std::getenv(part == 1 ? "AIMVAL_SKIN_LIST" : ("AIMVAL_SKIN_LIST_" + std::to_string(part)).c_str());
        if (!more) break;
        if (part > 1) list += ';';
        list += more;
    }
    managed = root && *root && std::filesystem::path(root).is_absolute();
    if (!managed || list.empty()) return;
    const std::filesystem::path base(root);
    std::string_view rows(list);
    while (!rows.empty()) {
        auto end = rows.find(';');
        auto row = rows.substr(0, end);
        rows.remove_prefix(end == rows.npos ? rows.size() : end + 1);
        auto split = row.find(':');
        if (!split || split == row.npos || split > 64) continue;
        auto id = row.substr(0, split);
        row.remove_prefix(split + 1);
        split = row.find(':');
        if (!split || split == row.npos) continue;
        auto weapon = row.substr(0, split);
        auto flags = row.substr(split + 1);
        if (id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != id.npos ||
            weapon.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != weapon.npos) continue;
        Skin skin{base / id, std::string(weapon), flags.find('a') != flags.npos,
                  flags.find('v') != flags.npos, std::string(flags), std::string(id), {}};
        if (skin.has('D')) {
            const auto sep = id.rfind("--");
            if (sep == id.npos || !sep || sep + 2 >= id.size()) continue;
            skin.base_id = id.substr(0, sep);
            const auto parent = catalog.find(skin.base_id);
            if (parent == catalog.end() || parent->second.has('D') || parent->second.weapon != weapon) continue;
            skin.folder = parent->second.folder;
            skin.overlay = skin.folder / "variants" / id.substr(sep + 2);
        }
        catalog.emplace(std::string(id), std::move(skin));
    }
}
inline const Skin* find(std::string_view id)
{
    const auto it = catalog.find(id);
    return it == catalog.end() ? nullptr : &it->second;
}
}
