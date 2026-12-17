#include "player_data.hpp"

#include "av/core/json.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>

#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <system_error>

namespace aimval {
namespace fs = std::filesystem;
using nlohmann::json;
namespace {

constexpr std::uint64_t max_member_bytes = 64ull * 1024 * 1024;

std::string utf8_path(const fs::path& path)
{
    const auto text = path.generic_u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

std::string lower(std::string_view value)
{
    std::string result(value);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

std::vector<std::string_view> segments(std::string_view path)
{
    std::vector<std::string_view> result;
    while (!path.empty()) {
        const auto slash = path.find('/');
        result.push_back(path.substr(0, slash));
        if (slash == std::string_view::npos) break;
        path.remove_prefix(slash + 1);
    }
    return result;
}

bool safe_relative(std::string_view path)
{
    if (path.empty() || path.size() > 240) return false;
    if (path.find('\\') != std::string_view::npos ||
        path.find(':') != std::string_view::npos || path.front() == '/') {
        return false;
    }
    for (const auto segment : segments(path)) {
        if (segment.empty() || segment == "." || segment == "..") return false;
    }
    return true;
}

std::string hex(const unsigned char* bytes, std::size_t length)
{
    constexpr std::string_view digits = "0123456789abcdef";
    std::string result;
    result.reserve(length * 2);
    for (std::size_t i = 0; i < length; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}

void read_json_file(const fs::path& path, json& value)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open " + utf8_path(path));
    try {
        input >> value;
    } catch (const json::exception& error) {
        throw std::runtime_error("Invalid JSON in " + utf8_path(path) + ": " + error.what());
    }
    if (!input.eof() && input.fail()) {
        throw std::runtime_error("Cannot read " + utf8_path(path));
    }
}

void write_json_file(const fs::path& path, const json& value)
{
    fs::create_directories(path.parent_path());
    auto temp = path;
    temp += L".tmp";
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        output << value.dump(2) << '\n';
        output.close();
        if (!output) throw std::runtime_error("Cannot write " + utf8_path(path));
    }
    if (!MoveFileExW(temp.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ignored;
        fs::remove(temp, ignored);
        throw std::system_error(GetLastError(), std::system_category(),
                                "Cannot replace " + utf8_path(path));
    }
}

bool snapshot_sqlite(const fs::path& source, const fs::path& target)
{
    const auto source_text = utf8_path(source);
    const auto target_text = utf8_path(target);
    sqlite3* input = nullptr;
    sqlite3* output = nullptr;
    if (sqlite3_open_v2(source_text.c_str(), &input, SQLITE_OPEN_READONLY, nullptr) !=
        SQLITE_OK) {
        sqlite3_close(input);
        return false;
    }
    if (sqlite3_open_v2(target_text.c_str(), &output,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        sqlite3_close(output);
        sqlite3_close(input);
        return false;
    }
    bool ok = false;
    if (sqlite3_backup* backup = sqlite3_backup_init(output, "main", input, "main")) {
        const int result = sqlite3_backup_step(backup, -1);
        const int finish = sqlite3_backup_finish(backup);
        ok = result == SQLITE_DONE && finish == SQLITE_OK;
    }
    sqlite3_close(output);
    sqlite3_close(input);
    return ok;
}

void copy_player_file(const fs::path& source, const fs::path& target)
{
    fs::create_directories(target.parent_path());
    if (source.filename() == L"drills.sqlite3") {
        // A raw copy can miss a live WAL. Fail loudly instead of exporting incomplete history.
        if (!snapshot_sqlite(source, target)) {
            throw std::runtime_error("Cannot snapshot " + utf8_path(source) +
                                     ". The database may be corrupt or in use.");
        }
        return;
    }
    std::error_code error;
    fs::copy_file(source, target, fs::copy_options::overwrite_existing, error);
    if (error) {
        throw std::runtime_error("Cannot copy " + utf8_path(source) + ": " + error.message());
    }
}

bool integrity_ok(const fs::path& path)
{
    const auto text = utf8_path(path);
    sqlite3* database = nullptr;
    if (sqlite3_open_v2(text.c_str(), &database, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        sqlite3_close(database);
        return false;
    }
    bool ok = false;
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(database, "PRAGMA integrity_check", -1, &statement, nullptr) ==
        SQLITE_OK) {
        if (sqlite3_step(statement) == SQLITE_ROW) {
            const auto* result = sqlite3_column_text(statement, 0);
            ok = result && std::string_view(reinterpret_cast<const char*>(result)) == "ok";
        }
    }
    sqlite3_finalize(statement);
    sqlite3_close(database);
    return ok;
}

void move_file(const fs::path& source, const fs::path& target)
{
    fs::create_directories(target.parent_path());
    if (!MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        throw std::system_error(GetLastError(), std::system_category(),
                                "Cannot move " + utf8_path(source));
    }
}

std::string reason_of(std::string_view directory)
{
    const auto dash = directory.find('-');
    return std::string(directory.substr(0, dash));
}

// Reasons and stamps become one path segment under backups/, so they stay a bounded token.
bool name_token(std::string_view value)
{
    if (value.empty() || value.size() > 48 || value.front() == '.') return false;
    return std::ranges::all_of(value, [](unsigned char character) {
        return std::isalnum(character) || character == '-' || character == '_';
    });
}

void collect(const fs::path& root, const fs::path& relative, PlayerCategories selected,
             std::vector<PlayerFile>& files)
{
    const auto full = root / relative;
    std::error_code error;
    if (!fs::exists(full, error)) return;
    if (fs::is_regular_file(full, error)) {
        const auto key = utf8_path(relative);
        if (category_of_path(key) & selected) {
            files.push_back({key, fs::file_size(full), {}});
        }
        return;
    }
    if (!fs::is_directory(full, error)) return;
    for (fs::recursive_directory_iterator it(full, fs::directory_options::skip_permission_denied,
                                             error),
         end;
         !error && it != end; it.increment(error)) {
        const auto status = it->symlink_status(error);
        if (error) break;
        if (!fs::is_regular_file(status)) continue;
        if (it->path().extension() == L".tmp") continue;
        const auto key = utf8_path(it->path().lexically_relative(root));
        if ((category_of_path(key) & selected) == 0) continue;
        files.push_back({key, it->file_size(), {}});
    }
    if (error) {
        throw std::runtime_error("Cannot list " + utf8_path(full) + ": " + error.message());
    }
}

json manifest_json(std::string_view format, int version, const std::vector<PlayerFile>& files)
{
    json members = json::array();
    for (const auto& file : files) {
        members.push_back({{"path", file.path}, {"bytes", file.bytes}, {"sha256", file.sha256}});
    }
    return {{"format", std::string(format)}, {"formatVersion", version},
            {"files", std::move(members)}};
}

std::vector<std::string> skipped_members(const json& manifest)
{
    std::vector<std::string> result;
    const auto errors = manifest.find("errors");
    if (errors == manifest.end() || !errors->is_array()) return result;
    for (const auto& item : *errors) {
        if (!item.is_object()) continue;
        const auto path = item.value("path", std::string{});
        if (!path.empty()) result.push_back(path);
    }
    return result;
}

}  // namespace

std::filesystem::path player_data_root()
{
    const auto appdata = _wgetenv(L"APPDATA");
    if (!appdata || !*appdata) return fs::temp_directory_path() / "AimVal";
    return fs::path(appdata) / "AimVal";
}

std::string player_timestamp()
{
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm utc{};
    gmtime_s(&utc, &seconds);
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%04d%02d%02dT%02d%02d%02dZ", utc.tm_year + 1900,
                  utc.tm_mon + 1, utc.tm_mday, utc.tm_hour, utc.tm_min, utc.tm_sec);
    return text.data();
}

std::string sha256_file(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot hash " + utf8_path(path));
    BCRYPT_ALG_HANDLE algorithm{};
    BCRYPT_HASH_HANDLE hash{};
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
        BCryptCreateHash(algorithm, &hash, nullptr, 0, nullptr, 0, 0) < 0) {
        if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
        throw std::runtime_error("Windows hash provider is unavailable");
    }
    std::array<char, 65536> buffer;
    while (input.read(buffer.data(), buffer.size()) || input.gcount()) {
        BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()),
                       static_cast<ULONG>(input.gcount()), 0);
    }
    std::array<unsigned char, 32> bytes{};
    const auto status = BCryptFinishHash(hash, bytes.data(),
                                         static_cast<ULONG>(bytes.size()), 0);
    BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(algorithm, 0);
    if (status < 0) throw std::runtime_error("Cannot finish " + utf8_path(path));
    return hex(bytes.data(), bytes.size());
}

PlayerCategories category_of_path(std::string_view relative)
{
    const auto key = lower(relative);
    if (key == "settings.json" || key == "settings.ui.json" ||
        key == "settings.import-backup.json") {
        return categories(PlayerCategory::settings);
    }
    if (key == "drills.sqlite3") return categories(PlayerCategory::history);
    if (key.starts_with("creator/") && key.ends_with(".json")) {
        return categories(PlayerCategory::creator);
    }
    if (key.starts_with("duels/") && key.ends_with(".json")) {
        return categories(PlayerCategory::duels);
    }
    return 0;
}

std::vector<PlayerFile> player_inventory(const std::filesystem::path& root,
                                         PlayerCategories selected)
{
    std::vector<PlayerFile> files;
    collect(root, L"settings.json", selected, files);
    collect(root, L"settings.ui.json", selected, files);
    collect(root, L"settings.import-backup.json", selected, files);
    collect(root, L"drills.sqlite3", selected, files);
    collect(root, L"creator", selected, files);
    collect(root, L"duels", selected, files);
    std::ranges::sort(files, {}, &PlayerFile::path);
    return files;
}

std::filesystem::path create_player_backup(const std::filesystem::path& root,
                                           std::string_view reason, std::string_view stamp)
{
    if (!name_token(reason)) {
        throw std::runtime_error("Invalid backup reason: " + std::string(reason));
    }
    const std::string stamp_value =
        stamp.empty() ? player_timestamp() : std::string(stamp);
    if (!name_token(stamp_value)) {
        throw std::runtime_error("Invalid backup timestamp: " + stamp_value);
    }
    const auto files = player_inventory(root, categories(PlayerCategory::all));
    if (files.empty()) return {};
    const auto backups = root / "backups";
    fs::create_directories(backups);
    const auto stage = backups / (".stage-" + std::to_string(GetCurrentProcessId()));
    std::error_code ignored;
    fs::remove_all(stage, ignored);
    try {
        // One unreadable member must not stop the launch backup of everything else. The
        // manifest records what was skipped so settings still have a restore point.
        std::vector<PlayerFile> copied;
        json errors = json::array();
        for (const auto& file : files) {
            try {
                copy_player_file(root / fs::path(file.path), stage / fs::path(file.path));
                copied.push_back({file.path, fs::file_size(stage / fs::path(file.path)),
                                  sha256_file(stage / fs::path(file.path))});
            } catch (const std::exception& problem) {
                std::error_code remove_error;
                fs::remove(stage / fs::path(file.path), remove_error);
                errors.push_back({{"path", file.path}, {"error", problem.what()}});
            }
        }
        if (copied.empty()) {
            throw std::runtime_error("Cannot back up any player data: " +
                                     errors.front().value("error", std::string{}));
        }
        auto manifest = manifest_json(player_backup_format, player_bundle_version, copied);
        manifest["reason"] = reason;
        manifest["createdUtc"] = player_timestamp();
        if (!errors.empty()) manifest["errors"] = std::move(errors);
        write_json_file(stage / "backup.json", manifest);
        auto name = std::string(reason) + "-" + stamp_value;
        auto target = backups / name;
        for (int suffix = 2; fs::exists(target); ++suffix) {
            target = backups / (name + "-" + std::to_string(suffix));
        }
        if (!MoveFileExW(stage.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
            throw std::system_error(GetLastError(), std::system_category(),
                                    "Cannot finalize backup");
        }
        if (reason == "launch") prune_launch_backups(root, 10);
        return target;
    } catch (...) {
        fs::remove_all(stage, ignored);
        throw;
    }
}

std::vector<PlayerBackup> list_player_backups(const std::filesystem::path& root)
{
    std::vector<PlayerBackup> result;
    std::error_code error;
    const auto backups = root / "backups";
    if (!fs::is_directory(backups, error)) return result;
    for (fs::directory_iterator it(backups, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_directory()) continue;
        const auto name = utf8_path(it->path().filename());
        if (name.starts_with('.')) continue;
        PlayerBackup entry{it->path(), reason_of(name), {}, false, {}};
        try {
            json manifest;
            read_json_file(it->path() / "backup.json", manifest);
            if (manifest.value("format", std::string{}) != player_backup_format) {
                throw std::runtime_error("Unknown backup format");
            }
            entry.reason = manifest.at("reason").get<std::string>();
            entry.created_utc = manifest.at("createdUtc").get<std::string>();
            entry.skipped = skipped_members(manifest);
            entry.valid = true;
        } catch (const std::exception& problem) {
            entry.error = problem.what();
        }
        result.push_back(std::move(entry));
    }
    std::ranges::sort(result, [](const PlayerBackup& left, const PlayerBackup& right) {
        return left.path.filename() > right.path.filename();
    });
    return result;
}

std::vector<std::string> player_backup_skipped(const std::filesystem::path& backup)
{
    if (backup.empty()) return {};
    try {
        json manifest;
        read_json_file(backup / "backup.json", manifest);
        return skipped_members(manifest);
    } catch (const std::exception&) {
        return {};
    }
}

std::size_t prune_launch_backups(const std::filesystem::path& root, std::size_t keep)
{
    std::vector<fs::path> launches;
    std::error_code error;
    const auto backups = root / "backups";
    if (!fs::is_directory(backups, error)) return 0;
    for (fs::directory_iterator it(backups, error), end; !error && it != end; it.increment(error)) {
        if (!it->is_directory()) continue;
        const auto name = utf8_path(it->path().filename());
        if (reason_of(name) == "launch") launches.push_back(it->path());
    }
    std::ranges::sort(launches, [](const fs::path& left, const fs::path& right) {
        return left.filename() > right.filename();
    });
    std::size_t removed = 0;
    for (std::size_t i = keep; i < launches.size(); ++i) {
        std::error_code ignored;
        fs::remove_all(launches[i], ignored);
        if (!ignored) ++removed;
    }
    return removed;
}

std::filesystem::path export_player_bundle(const std::filesystem::path& root,
                                           const std::filesystem::path& destination,
                                           PlayerCategories selected,
                                           std::string_view app_version)
{
    const auto files = player_inventory(root, selected);
    if (files.empty()) throw std::runtime_error("There is no player data to export.");
    std::error_code error;
    if (fs::exists(destination, error)) {
        throw std::runtime_error("The export folder already exists: " + utf8_path(destination));
    }
    fs::create_directories(destination);
    try {
        auto copied = files;
        for (auto& file : copied) {
            copy_player_file(root / fs::path(file.path),
                             destination / fs::path(file.path));
            file.bytes = fs::file_size(destination / fs::path(file.path));
            file.sha256 = sha256_file(destination / fs::path(file.path));
        }
        auto manifest = manifest_json(player_bundle_format, player_bundle_version, copied);
        manifest["createdUtc"] = player_timestamp();
        manifest["appVersion"] = app_version;
        write_json_file(destination / "manifest.json", manifest);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(destination, ignored);
        throw;
    }
    return destination / "manifest.json";
}

PlayerBundle validate_player_bundle(const std::filesystem::path& directory)
{
    PlayerBundle bundle{directory, 0, {}, {}, {}};
    json manifest;
    const auto manifest_path = directory / "manifest.json";
    const auto backup_path = directory / "backup.json";
    if (fs::exists(manifest_path)) {
        read_json_file(manifest_path, manifest);
    } else if (fs::exists(backup_path)) {
        read_json_file(backup_path, manifest);
    } else {
        throw std::runtime_error(
            "This folder has no manifest.json or backup.json.");
    }
    const auto format = manifest.is_object()
        ? manifest.value("format", std::string{}) : std::string{};
    if (!manifest.is_object() ||
        (format != player_bundle_format && format != player_backup_format)) {
        throw std::runtime_error("This folder is not an AimVal player data export or backup.");
    }
    bundle.format_version = manifest.value("formatVersion", 0);
    if (bundle.format_version != player_bundle_version) {
        throw std::runtime_error("Unsupported player data version " +
                                 std::to_string(bundle.format_version));
    }
    bundle.created_utc = manifest.value("createdUtc", std::string{});
    bundle.app_version = manifest.value("appVersion", std::string{});
    const auto members = manifest.find("files");
    if (members == manifest.end() || !members->is_array() || members->empty()) {
        throw std::runtime_error("The export has no files.");
    }
    std::vector<std::string> seen;
    for (const auto& member : *members) {
        if (!member.is_object()) throw std::runtime_error("Invalid export entry.");
        const auto path = member.value("path", std::string{});
        if (!safe_relative(path) || category_of_path(path) == 0) {
            throw std::runtime_error("Unsafe export path: " + path);
        }
        // NTFS compares names without case, so Foo.json and foo.json are one live file.
        const auto key = lower(path);
        if (std::ranges::find(seen, key) != seen.end()) {
            throw std::runtime_error("Duplicate export path: " + path);
        }
        seen.push_back(key);
        const auto bytes = member.value("bytes", std::uint64_t{0});
        const auto hash = lower(member.value("sha256", std::string{}));
        // Empty members carry no restorable state, so they are rejected.
        if (bytes == 0 || bytes > max_member_bytes || hash.size() != 64) {
            throw std::runtime_error("Invalid export entry: " + path);
        }
        const auto file = directory / fs::path(path);
        std::error_code error;
        if (!fs::is_regular_file(file, error) || fs::file_size(file, error) != bytes) {
            throw std::runtime_error("Export file is missing or truncated: " + path);
        }
        if (sha256_file(file) != hash) {
            throw std::runtime_error("Export file hash mismatch: " + path);
        }
        if (file.extension() == L".json") {
            json ignored;
            read_json_file(file, ignored);
        }
        if (file.filename() == L"drills.sqlite3" && !integrity_ok(file)) {
            throw std::runtime_error("Export drill history failed its integrity check.");
        }
        bundle.files.push_back({path, bytes, hash});
    }
    return bundle;
}

void restore_player_bundle(const std::filesystem::path& root, const PlayerBundle& bundle,
                           PlayerCategories selected, const RestorePolicy& policy)
{
    const auto checked = validate_player_bundle(bundle.directory);
    std::vector<PlayerFile> chosen;
    for (const auto& file : checked.files) {
        if (category_of_path(file.path) & selected) chosen.push_back(file);
    }
    if (chosen.empty()) return;
    const auto stage = root / "restore-staging" /
                       ("restore-" + player_timestamp() + "-" +
                        std::to_string(GetCurrentProcessId()));
    std::error_code ignored;
    fs::remove_all(stage, ignored);
    fs::create_directories(stage);
    bool preserve_stage = false;
    std::vector<fs::path> staged;
    try {
        for (const auto& file : chosen) {
            copy_player_file(checked.directory / fs::path(file.path), stage / fs::path(file.path));
            staged.push_back(fs::path(file.path));
        }
        create_player_backup(root, "pre-restore");

        struct Move {
            fs::path live;
            fs::path old;
        };
        std::vector<Move> completed;
        try {
            for (const auto& relative : staged) {
                const auto live = root / relative;
                fs::path old;
                if (fs::exists(live)) {
                    old = stage / ".old" / relative;
                    move_file(live, old);
                }
                try {
                    if (!policy.block_live_path.empty() &&
                        relative.generic_string() == policy.block_live_path) {
                        // Test hook: a directory at the live path makes both moves below fail.
                        fs::create_directories(live);
                    }
                    move_file(stage / relative, live);
                } catch (...) {
                    if (!old.empty()) {
                        try {
                            move_file(old, live);
                        } catch (const std::exception&) {
                            // The old file is still under stage/.old. Keep the whole staging
                            // folder instead of deleting the only copy on rollback.
                            preserve_stage = true;
                            throw std::runtime_error(
                                "Restore failed and the previous file could not be moved "
                                "back. Recovery files remain in " + utf8_path(stage));
                        }
                    }
                    throw;
                }
                completed.push_back({live, old});
                if (policy.fail_after_moves > 0 &&
                    completed.size() == static_cast<std::size_t>(policy.fail_after_moves) &&
                    completed.size() < staged.size()) {
                    throw std::runtime_error("Injected restore failure");
                }
            }
        } catch (...) {
            bool rollback_failed = false;
            for (auto it = completed.rbegin(); it != completed.rend(); ++it) {
                std::error_code move_error;
                fs::remove(it->live, move_error);
                if (move_error) rollback_failed = true;
                if (!it->old.empty()) {
                    std::error_code restore_error;
                    fs::rename(it->old, it->live, restore_error);
                    if (restore_error) rollback_failed = true;
                }
            }
            if (rollback_failed) {
                preserve_stage = true;
                throw std::runtime_error(
                    "Restore failed and rollback was incomplete. Recovery files remain in " +
                    utf8_path(stage));
            }
            throw;
        }
        fs::remove_all(stage, ignored);
        std::error_code parent_error;
        fs::remove(stage.parent_path(), parent_error);
    } catch (...) {
        if (!preserve_stage) {
            fs::remove_all(stage, ignored);
            std::error_code parent_error;
            fs::remove(stage.parent_path(), parent_error);
        }
        throw;
    }
}

}  // namespace aimval
