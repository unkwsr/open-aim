#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

// Portable player data bundle. The format is a directory so SQLite stays a database file
// and no compression dependency is needed.
inline constexpr std::string_view player_bundle_format = "aimval-player-data";
inline constexpr int player_bundle_version = 1;
inline constexpr std::string_view player_backup_format = "aimval-backup";

// Categories are a bitmask so export, restore and the data tool share one inventory.
enum class PlayerCategory : unsigned {
    settings = 1,
    history = 2,
    creator = 4,
    duels = 8,
    all = 15,
};
using PlayerCategories = unsigned;

constexpr PlayerCategories categories(PlayerCategory category)
{
    return static_cast<PlayerCategories>(category);
}

struct PlayerFile {
    std::string path;
    std::uint64_t bytes{};
    std::string sha256;
};

struct PlayerBackup {
    std::filesystem::path path;
    std::string reason;
    std::string created_utc;
    bool valid{};
    std::string error;
    // Members the manifest records as unreadable or uncopied, so a partial backup is visible
    // outside backup.json.
    std::vector<std::string> skipped;
};

struct PlayerBundle {
    std::filesystem::path directory;
    int format_version{};
    std::string created_utc;
    std::string app_version;
    std::vector<PlayerFile> files;
};

// %APPDATA%/AimVal, or a temporary fallback when APPDATA is unavailable.
std::filesystem::path player_data_root();
// UTC timestamp in the launch-YYYYMMDDTHHMMSSZ form.
std::string player_timestamp();

std::string sha256_file(const std::filesystem::path& path);

// Copies the mutable profile into root/backups/<reason>-<stamp>/ with backup.json written
// last. reason is one of launch, manual, pre-restore, pre-import. The newest launch backups
// are pruned after a successful copy; other reasons are never pruned.
std::filesystem::path create_player_backup(const std::filesystem::path& root,
                                           std::string_view reason,
                                           std::string_view stamp = {});
// Relative paths this backup recorded as skipped. Empty for a complete or missing backup.
std::vector<std::string> player_backup_skipped(const std::filesystem::path& backup);
std::vector<PlayerBackup> list_player_backups(const std::filesystem::path& root);
std::size_t prune_launch_backups(const std::filesystem::path& root, std::size_t keep = 10);

PlayerCategories category_of_path(std::string_view relative);
std::vector<PlayerFile> player_inventory(const std::filesystem::path& root,
                                         PlayerCategories selected);

// Copies the selected categories into destination (which must not exist yet) and writes
// manifest.json last. Returns the manifest path.
std::filesystem::path export_player_bundle(const std::filesystem::path& root,
                                           const std::filesystem::path& destination,
                                           PlayerCategories selected,
                                           std::string_view app_version);

// Validates the whole manifest, paths, hashes, JSON files and the staged SQLite database.
// Accepts a versioned export (manifest.json) or a timestamped backup (backup.json).
// Throws before any live file is touched.
PlayerBundle validate_player_bundle(const std::filesystem::path& directory);

// Replaces the selected categories from a validated export or backup folder. A pre-restore
// backup is taken first, live files are moved aside, and every completed move is reversed on
// failure. The drill history must be closed by the caller.
struct RestorePolicy {
    // Test hook: after this many completed file moves, fail so rollback can be exercised.
    // Zero injects no failure.
    int fail_after_moves{};
    // Test hook: a relative path whose live location becomes a directory just before the
    // staged file is moved in, so the staged move and the old-file return both fail.
    std::string block_live_path;
};

void restore_player_bundle(const std::filesystem::path& root, const PlayerBundle& bundle,
                           PlayerCategories selected, const RestorePolicy& policy = {});

}  // namespace aimval
