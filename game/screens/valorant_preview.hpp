#pragma once

#include "player_settings.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace aimval {

struct ImportDiffEntry {
    std::string label;
    std::string before;
    std::string after;
};

struct ImportPreview {
    bool changed{};
    PlayerSettings next;
    std::vector<ImportDiffEntry> diffs;
    std::vector<std::filesystem::path> files;
};

struct ValorantAccountFiles {
    std::string account_id;
    std::vector<std::filesystem::path> files;
};

std::filesystem::path import_backup_path(const std::filesystem::path& settings_path);
bool has_import_backup(const std::filesystem::path& settings_path);

std::vector<ValorantAccountFiles> discover_valorant_accounts(
    const std::filesystem::path& config_root, bool check_running = true);

ImportPreview preview_valorant_import(const std::vector<std::filesystem::path>& files,
                                      const PlayerSettings& current, bool check_running = true);

void apply_valorant_import(const std::filesystem::path& settings_path,
                           const PlayerSettings& current, const PlayerSettings& next);

PlayerSettings undo_valorant_import(const std::filesystem::path& settings_path,
                                    const PlayerSettings& defaults);

std::string format_keybind_code(unsigned vk);

}
