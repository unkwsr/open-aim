// Player data maintenance without a window: backups, export, import and the openVaim migration.
#include "migration.hpp"
#include "player_data.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

struct Options {
    fs::path root = aimval::player_data_root();
    fs::path profile = aimval::upstream_profile_root();
    fs::path target;
    std::string reason = "manual";
    std::string version = "0.1.0";
    unsigned categories = aimval::categories(aimval::PlayerCategory::all);
    bool force{};
};

unsigned parse_categories(std::string_view text)
{
    if (text == "all") return aimval::categories(aimval::PlayerCategory::all);
    unsigned result = 0;
    while (!text.empty()) {
        const auto comma = text.find(',');
        const auto name = std::string(text.substr(0, comma));
        if (name == "settings") result |= aimval::categories(aimval::PlayerCategory::settings);
        else if (name == "history") result |= aimval::categories(aimval::PlayerCategory::history);
        else if (name == "creator") result |= aimval::categories(aimval::PlayerCategory::creator);
        else if (name == "duels") result |= aimval::categories(aimval::PlayerCategory::duels);
        else throw std::runtime_error("Unknown category: " + name);
        if (comma == std::string_view::npos) break;
        text.remove_prefix(comma + 1);
    }
    return result;
}

Options parse(int argc, char** argv)
{
    Options options;
    for (int i = 2; i < argc; ++i) {
        const std::string_view flag = argv[i];
        const auto next = [&]() -> std::string {
            if (++i >= argc) throw std::runtime_error("Missing value for " + std::string(flag));
            return argv[i];
        };
        if (flag == "--root") options.root = fs::path(next());
        else if (flag == "--profile") options.profile = fs::path(next());
        else if (flag == "--reason") {
            options.reason = next();
            const auto valid = !options.reason.empty() && options.reason.size() <= 48 &&
                options.reason.front() != '.' &&
                options.reason.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ==
                    std::string::npos;
            if (!valid) {
                throw std::runtime_error(
                    "--reason must use letters, digits, hyphen or underscore");
            }
        } else if (flag == "--version") options.version = next();
        else if (flag == "--categories") options.categories = parse_categories(next());
        else if (flag == "--force") options.force = true;
        else if (options.target.empty()) options.target = fs::path(std::string(flag));
        else throw std::runtime_error("Unknown option: " + std::string(flag));
    }
    return options;
}

json describe(const aimval::PlayerFile& file)
{
    return {{"path", file.path}, {"bytes", file.bytes}, {"sha256", file.sha256}};
}

int run(std::string_view command, const Options& options)
{
    if (command == "backup") {
        const auto path = aimval::create_player_backup(options.root, options.reason);
        std::cout << json{{"backup", path.string()}}.dump(2) << '\n';
        return 0;
    }
    if (command == "backups") {
        json list = json::array();
        for (const auto& backup : aimval::list_player_backups(options.root)) {
            list.push_back({{"path", backup.path.string()},
                            {"reason", backup.reason},
                            {"createdUtc", backup.created_utc},
                            {"valid", backup.valid},
                            {"skipped", backup.skipped},
                            {"error", backup.error}});
        }
        std::cout << list.dump(2) << '\n';
        return 0;
    }
    if (command == "export") {
        if (options.target.empty()) throw std::runtime_error("export needs a destination folder");
        const auto manifest = aimval::export_player_bundle(options.root, options.target,
                                                           options.categories, options.version);
        std::cout << json{{"manifest", manifest.string()}}.dump(2) << '\n';
        return 0;
    }
    if (command == "import") {
        if (options.target.empty()) {
            throw std::runtime_error("import needs an export or backup folder");
        }
        const auto bundle = aimval::validate_player_bundle(options.target);
        json files = json::array();
        for (const auto& file : bundle.files) files.push_back(describe(file));
        aimval::restore_player_bundle(options.root, bundle, options.categories);
        std::cout << json{{"restored", bundle.directory.string()},
                          {"files", std::move(files)}}.dump(2) << '\n';
        return 0;
    }
    if (command == "migrate-preview") {
        const auto preview = aimval::preview_upstream_profile(options.profile, options.root);
        std::cout << json{{"source", preview.source.string()},
                          {"found", preview.found},
                          {"applied", preview.applied},
                          {"totalKeys", preview.total_keys},
                          {"recognized", preview.recognized},
                          {"skipped", preview.skipped},
                          {"indexedDatabases", preview.indexed_databases},
                          {"settings", preview.settings},
                          {"ui", preview.ui},
                          {"conflicts", preview.conflicts},
                          {"warnings", preview.warnings}}.dump(2) << '\n';
        return 0;
    }
    if (command == "migrate-apply") {
        const auto preview = aimval::preview_upstream_profile(options.profile, options.root);
        const auto result = aimval::apply_migration(options.root, preview, options.force);
        std::cout << json{{"imported", result.imported},
                          {"settingsWritten", result.settings_written},
                          {"uiWritten", result.ui_written},
                          {"marker", result.marker.string()}}.dump(2) << '\n';
        return 0;
    }
    throw std::runtime_error(
        "Use backup, backups, export, import, migrate-preview or migrate-apply.");
}

}  // namespace

int main(int argc, char** argv)
{
    try {
        if (argc < 2) {
            std::cerr << "aimval_data_tool backup|backups|export|import|migrate-preview|"
                         "migrate-apply [options]\n";
            return 2;
        }
        return run(argv[1], parse(argc, argv));
    } catch (const std::exception& error) {
        std::cerr << "aimval_data_tool: " << error.what() << '\n';
        return 1;
    }
}
