#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace aimval {

// One decoded Chromium localStorage entry. Origin is the storage origin and value is UTF-8
// text after the Chromium value prefix is removed.
struct StorageEntry {
    std::string origin;
    std::string key;
    std::string value;
};

// Reads a Chromium LevelDB localStorage directory without writing to it. Supports the
// write-ahead .log records and .ldb tables (including snappy block compression). The newest
// sequence number for each key wins, so compacted and uncompacted files can be mixed.
std::vector<StorageEntry> read_chromium_local_storage(const std::filesystem::path& directory);

// snappy raw block decompression, exposed for the fixture tests.
std::string snappy_decompress(std::string_view input, std::size_t expected_size = 0);

// True when a process with this executable file name is running. Used to warn before reading
// openVaim's live store; names compare without case.
bool process_running(std::string_view executable_name);

struct MigrationPreview {
    std::filesystem::path source;
    bool found{};
    bool applied{};
    std::uint64_t source_hash{};
    int total_keys{};
    int recognized{};
    int skipped{};
    int indexed_databases{};
    nlohmann::json settings = nlohmann::json::object();
    nlohmann::json ui = nlohmann::json::object();
    // AimVal values that an import would replace, one {field, current, incoming} per field.
    nlohmann::json conflicts = nlohmann::json::array();
    std::vector<std::string> warnings;
};

// %APPDATA%/AimTrainer unless another profile root is given. aimval_root selects the
// migration marker location and defaults to player_data_root().
std::filesystem::path upstream_profile_root();
MigrationPreview preview_upstream_profile(const std::filesystem::path& profile,
                                          const std::filesystem::path& aimval_root = {});

struct MigrationResult {
    bool imported{};
    int settings_written{};
    int ui_written{};
    std::filesystem::path marker;
};

// Writes a pre-import backup, merges the previewed values into settings.json and
// settings.ui.json, and writes migration.json last. A completed marker for the same source
// hash makes a rerun a no-op unless force is set.
MigrationResult apply_migration(const std::filesystem::path& aimval_root,
                                const MigrationPreview& preview, bool force = false);

std::filesystem::path migration_marker_path(const std::filesystem::path& aimval_root);

}  // namespace aimval
