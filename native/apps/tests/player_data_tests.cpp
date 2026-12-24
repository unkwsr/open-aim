#include "migration.hpp"
#include "player_data.hpp"
#include "updates.hpp"

#include "av/sim/drill_history.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using aimval::MigrationPreview;
using aimval::PlayerBundle;
using aimval::PlayerCategories;
using aimval::PlayerCategory;
using nlohmann::json;

namespace {

fs::path scratch(std::string_view name)
{
    auto path = fs::path(AV_TEST_SCRATCH) / ("m9-" + std::string(name) + "-" +
                                             std::to_string(GetCurrentProcessId()));
    std::error_code ignored;
    fs::remove_all(path, ignored);
    fs::create_directories(path);
    return path;
}

void write_text(const fs::path& path, std::string_view text)
{
    fs::create_directories(path.parent_path());
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output << text;
    if (!output) throw std::runtime_error("Cannot write fixture " + path.string());
}

std::string read_text(const fs::path& path)
{
    std::ifstream input(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(input), {}};
}

void append_varint(std::string& out, std::uint64_t value)
{
    while (value >= 0x80) {
        out += static_cast<char>((value & 0x7f) | 0x80);
        value >>= 7;
    }
    out += static_cast<char>(value);
}

std::string utf16(const std::string& text)
{
    std::string out;
    for (const auto character : text) {
        out += character;
        out += '\0';
    }
    return out;
}

void append_record(std::string& file, std::string_view payload, char type = 1)
{
    file.append(4, '\0');
    file += static_cast<char>(payload.size() & 0xff);
    file += static_cast<char>((payload.size() >> 8) & 0xff);
    file += type;
    file += payload;
}

void append_batch(std::string& file, std::uint64_t sequence,
                  const std::vector<std::pair<std::string, std::string>>& puts,
                  const std::vector<std::string>& deletes = {})
{
    std::string batch;
    for (int i = 0; i < 8; ++i) batch += static_cast<char>((sequence >> (8 * i)) & 0xff);
    const std::uint32_t count = static_cast<std::uint32_t>(puts.size() + deletes.size());
    for (int i = 0; i < 4; ++i) batch += static_cast<char>((count >> (8 * i)) & 0xff);
    for (const auto& [key, value] : puts) {
        batch += '\1';
        append_varint(batch, key.size());
        batch += key;
        append_varint(batch, value.size());
        batch += value;
    }
    for (const auto& key : deletes) {
        batch += '\0';
        append_varint(batch, key.size());
        batch += key;
    }
    append_record(file, batch);
}

std::string storage_key(std::string_view name)
{
    static const std::string prefix("_http://localhost:8000\0\x01", 24);
    return prefix + std::string(name);
}

std::string value(std::string_view text)
{
    return "\x01" + std::string(text);
}

std::string table_block(const std::vector<std::pair<std::string, std::string>>& entries)
{
    std::string block;
    for (const auto& [key, payload] : entries) {
        append_varint(block, 0);
        append_varint(block, key.size());
        append_varint(block, payload.size());
        block += key;
        block += payload;
    }
    const std::uint32_t restarts = 1;
    const std::uint32_t first = 0;
    for (int i = 0; i < 4; ++i) block += static_cast<char>((first >> (8 * i)) & 0xff);
    for (int i = 0; i < 4; ++i) block += static_cast<char>((restarts >> (8 * i)) & 0xff);
    return block;
}

std::string internal_key(std::string_view user, std::uint64_t sequence, char type)
{
    std::string key(user);
    const auto trailer = (sequence << 8) | static_cast<unsigned char>(type);
    for (int i = 0; i < 8; ++i) key += static_cast<char>((trailer >> (8 * i)) & 0xff);
    return key;
}

std::string table_fixture(const std::vector<std::pair<std::string, std::string>>& entries)
{
    std::string file = table_block(entries);
    file += '\0';
    file.append(4, '\0');
    std::string index_key = entries.empty() ? std::string{} : entries.back().first;
    std::string handle;
    append_varint(handle, 0);
    append_varint(handle, table_block(entries).size());
    const auto index = table_block({{index_key, handle}});
    const auto index_offset = file.size();
    file += index;
    file += '\0';
    file.append(4, '\0');
    std::string footer;
    append_varint(footer, 0);
    append_varint(footer, 0);
    append_varint(footer, index_offset);
    append_varint(footer, index.size());
    if (footer.size() > 40) throw std::runtime_error("Fixture footer overflow");
    footer.append(40 - footer.size(), '\0');
    file += footer;
    const char magic[8]{0x57, char(0xfb), char(0x80), char(0x8b), 0x24, 0x75, 0x47,
                        char(0xdb)};
    file.append(magic, 8);
    return file;
}

void seed_profile(const fs::path& root)
{
    write_text(root / "settings.json", R"({"sensitivity":1.25,"dpi":1600})");
    write_text(root / "settings.ui.json", R"({"language":"en","agent":"jett"})");
    write_text(root / "creator" / "draft.json", R"({"item":{},"drill":{}})");
    write_text(root / "creator" / "runs" / "take.json", R"({"name":"take","track":[]})");
    write_text(root / "duels" / "ascent.json", R"({"map":"ascent","setups":[]})");
    {
        av::sim::DrillHistory history(root);
        av::sim::DrillResult result;
        result.rank = "gold";
        result.score = 1234.5;
        result.time = 42;
        result.kills = 10;
        result.shots = 20;
        result.hits = 15;
        result.complete = true;
        history.append("m9-fixture", result);
    }
}

PlayerCategories all()
{
    return aimval::categories(PlayerCategory::all);
}

int count_launches(const fs::path& root, std::string_view reason)
{
    int count = 0;
    for (const auto& backup : aimval::list_player_backups(root)) {
        if (backup.reason == reason) ++count;
    }
    return count;
}

fs::path backup_path(const fs::path& root, std::string_view reason)
{
    for (const auto& backup : aimval::list_player_backups(root)) {
        if (backup.reason == reason) return backup.path;
    }
    return {};
}

}  // namespace

TEST_CASE("Player data backup keeps the inventory and hashes")
{
    const auto root = scratch("backup");
    seed_profile(root);
    const auto before = aimval::sha256_file(root / "settings.json");
    const auto backup = aimval::create_player_backup(root, "launch", "20260101T010203Z");
    REQUIRE(fs::is_directory(backup));
    CHECK(fs::path(backup.filename()) == "launch-20260101T010203Z");
    const auto manifest = json::parse(read_text(backup / "backup.json"));
    CHECK(manifest.at("format") == "aimval-backup");
    CHECK(manifest.at("reason") == "launch");
    CHECK(manifest.at("files").size() == 6);
    for (const auto& file : manifest.at("files")) {
        const auto relative = fs::path(file.at("path").get<std::string>());
        CHECK(fs::file_size(backup / relative) == file.at("bytes").get<std::uint64_t>());
        CHECK(aimval::sha256_file(backup / relative) ==
              file.at("sha256").get<std::string>());
    }
    CHECK(aimval::sha256_file(root / "settings.json") == before);
    CHECK(fs::file_size(backup / "drills.sqlite3") > 0);
}

TEST_CASE("Player data launch retention keeps ten and spares other reasons")
{
    const auto root = scratch("retention");
    seed_profile(root);
    for (int index = 0; index < 12; ++index) {
        char stamp[32]{};
        std::snprintf(stamp, sizeof stamp, "20260101T0000%02dZ", index);
        REQUIRE(fs::is_directory(aimval::create_player_backup(root, "launch", stamp)));
    }
    REQUIRE(fs::is_directory(aimval::create_player_backup(root, "manual", "20260102T000000Z")));
    REQUIRE(fs::is_directory(
        aimval::create_player_backup(root, "pre-restore", "20260103T000000Z")));
    CHECK(count_launches(root, "launch") == 10);
    CHECK(count_launches(root, "manual") == 1);
    CHECK(count_launches(root, "pre-restore") == 1);
    CHECK(fs::exists(root / "backups" / "launch-20260101T000011Z"));
    CHECK(!fs::exists(root / "backups" / "launch-20260101T000001Z"));
    CHECK(aimval::prune_launch_backups(root, 10) == 0);
}

TEST_CASE("Player data export and import round trip")
{
    const auto root = scratch("roundtrip");
    seed_profile(root);
    const auto bundle = scratch("bundle") / "export";
    const auto manifest_path =
        aimval::export_player_bundle(root, bundle, all(), "0.1.0-test");
    REQUIRE(fs::exists(manifest_path));
    const auto manifest = json::parse(read_text(manifest_path));
    CHECK(manifest.at("format") == "aimval-player-data");
    CHECK(manifest.at("formatVersion") == 1);
    CHECK(manifest.at("appVersion") == "0.1.0-test");
    CHECK(manifest.at("files").size() == 6);
    const auto text = read_text(manifest_path);
    CHECK(text.find("launcher") == std::string::npos);
    CHECK(text.find("\"key\"") == std::string::npos);

    const auto target = scratch("restored");
    write_text(target / "notes.txt", "keep me");
    const auto checked = aimval::validate_player_bundle(bundle);
    aimval::restore_player_bundle(target, checked, all());
    CHECK(read_text(target / "settings.json") == read_text(root / "settings.json"));
    CHECK(read_text(target / "settings.ui.json") == read_text(root / "settings.ui.json"));
    CHECK(read_text(target / "creator" / "draft.json") ==
          read_text(root / "creator" / "draft.json"));
    CHECK(read_text(target / "notes.txt") == "keep me");
    av::sim::DrillHistory history(target);
    const auto record = history.record("m9-fixture", "gold");
    REQUIRE(record.has_value());
    CHECK(record->score == doctest::Approx(1234.5));
    CHECK(record->time == doctest::Approx(42));
}

TEST_CASE("A timestamped backup folder restores like an export")
{
    const auto root = scratch("backup-restore");
    seed_profile(root);
    const auto settings_before = read_text(root / "settings.json");
    const auto ui_before = read_text(root / "settings.ui.json");
    const auto backup = aimval::create_player_backup(root, "pre-restore", "20260102T030405Z");
    REQUIRE(fs::is_directory(backup));

    write_text(root / "settings.json", R"({"sensitivity":9.5,"dpi":400})");
    write_text(root / "settings.ui.json", R"({"language":"ko","agent":"neon"})");
    write_text(root / "creator" / "draft.json", R"({"item":{"changed":true},"drill":{}})");

    const auto checked = aimval::validate_player_bundle(backup);
    CHECK(checked.files.size() == 6);
    aimval::restore_player_bundle(root, checked, all());
    CHECK(read_text(root / "settings.json") == settings_before);
    CHECK(read_text(root / "settings.ui.json") == ui_before);
    CHECK(read_text(root / "creator" / "draft.json") ==
          R"({"item":{},"drill":{}})");
    CHECK(!fs::exists(root / "restore-staging"));
}

TEST_CASE("A corrupt live drill database does not stop the launch backup")
{
    const auto root = scratch("corrupt-live-backup");
    seed_profile(root);
    write_text(root / "drills.sqlite3", "not a database");
    const auto backup =
        aimval::create_player_backup(root, "launch", "20260102T030405Z");
    REQUIRE(fs::is_directory(backup));
    const auto manifest = json::parse(read_text(backup / "backup.json"));
    bool has_settings = false;
    for (const auto& file : manifest.at("files")) {
        if (file.at("path") == "settings.json") has_settings = true;
        CHECK(file.at("path") != "drills.sqlite3");
    }
    CHECK(has_settings);
    REQUIRE(manifest.contains("errors"));
    CHECK(manifest.at("errors").at(0).at("path") == "drills.sqlite3");
    CHECK(read_text(backup / "settings.json") == read_text(root / "settings.json"));
    // The skip is visible outside backup.json: in the listing and for the startup log.
    const auto listed = aimval::list_player_backups(root);
    REQUIRE(listed.size() == 1);
    REQUIRE(listed.front().skipped.size() == 1);
    CHECK(listed.front().skipped.front() == "drills.sqlite3");
    CHECK(aimval::player_backup_skipped(backup).front() == "drills.sqlite3");
    CHECK(aimval::player_backup_skipped({}).empty());
}

TEST_CASE("Player data restore keeps the old file when both moves fail")
{
    const auto root = scratch("double-failure-source");
    seed_profile(root);
    const auto bundle = scratch("double-failure-bundle") / "export";
    aimval::export_player_bundle(root, bundle, all(), "test");
    const auto target = scratch("double-failure-target");
    seed_profile(target);
    const auto old_settings = read_text(target / "settings.json");

    const auto checked = aimval::validate_player_bundle(bundle);
    aimval::RestorePolicy policy;
    policy.block_live_path = "settings.json";
    CHECK_THROWS_WITH_AS(aimval::restore_player_bundle(target, checked, all(), policy),
                         doctest::Contains("Recovery files remain"), std::runtime_error);

    fs::path staging;
    std::error_code error;
    for (fs::directory_iterator it(target / "restore-staging", error), end;
         !error && it != end; it.increment(error)) {
        if (it->is_directory()) staging = it->path();
    }
    REQUIRE(!staging.empty());
    CHECK(fs::is_directory(staging));
    CHECK(fs::exists(staging / ".old" / "settings.json"));
    CHECK(read_text(staging / ".old" / "settings.json") == old_settings);
}

TEST_CASE("Backup reasons and stamps stay inside the backups folder")
{
    const auto root = scratch("reason");
    seed_profile(root);
    CHECK_THROWS_WITH_AS(aimval::create_player_backup(root, "../escape"),
                         doctest::Contains("Invalid backup reason"), std::runtime_error);
    CHECK_THROWS_WITH_AS(
        aimval::create_player_backup(root, "manual", "../../escape"),
        doctest::Contains("Invalid backup timestamp"), std::runtime_error);
    CHECK(!fs::exists(root.parent_path().parent_path() / "escape"));
    CHECK(aimval::create_player_backup(root, "manual-ok", "20260102T030405Z").filename() ==
          "manual-ok-20260102T030405Z");
}

TEST_CASE("Player data rejects corrupt bundles before touching live files")
{
    const auto root = scratch("corrupt");
    seed_profile(root);
    const auto bundle = scratch("corrupt-bundle") / "export";
    aimval::export_player_bundle(root, bundle, all(), "test");
    const auto target = scratch("corrupt-target");
    write_text(target / "settings.json", R"({"sensitivity":0.5})");
    const auto before = aimval::sha256_file(target / "settings.json");
    const auto manifest_path = bundle / "manifest.json";
    const auto original = read_text(manifest_path);

    auto expect = [&](const std::string& text, const char* reason) {
        write_text(manifest_path, text);
        CHECK_THROWS_WITH_AS(aimval::validate_player_bundle(bundle), doctest::Contains(reason),
                             std::runtime_error);
        aimval::PlayerBundle corrupted;
        corrupted.directory = bundle;
        CHECK_THROWS(aimval::restore_player_bundle(target, corrupted, all()));
        CHECK(aimval::sha256_file(target / "settings.json") == before);
    };

    auto bad_hash = json::parse(original);
    bad_hash["files"][0]["sha256"] = std::string(64, '0');
    expect(bad_hash.dump(), "hash mismatch");

    auto traversal = json::parse(original);
    traversal["files"][0]["path"] = "../escape.json";
    expect(traversal.dump(), "Unsafe");

    auto duplicate = json::parse(original);
    duplicate["files"][1]["path"] = duplicate["files"][0]["path"];
    expect(duplicate.dump(), "Duplicate");

    auto case_duplicate = json::parse(original);
    auto upper = case_duplicate["files"][0]["path"].get<std::string>();
    std::ranges::transform(upper, upper.begin(), [](unsigned char character) {
        return static_cast<char>(std::toupper(character));
    });
    case_duplicate["files"][1]["path"] = upper;
    expect(case_duplicate.dump(), "Duplicate");

    auto empty_member = json::parse(original);
    empty_member["files"][0]["bytes"] = 0;
    expect(empty_member.dump(), "Invalid export entry");

    auto future = json::parse(original);
    future["formatVersion"] = 99;
    expect(future.dump(), "Unsupported");

    write_text(manifest_path, original);
    write_text(bundle / "drills.sqlite3", "not a database");
    auto broken = json::parse(original);
    for (auto& file : broken["files"]) {
        if (file.at("path") == "drills.sqlite3") {
            file["bytes"] = fs::file_size(bundle / "drills.sqlite3");
            file["sha256"] = aimval::sha256_file(bundle / "drills.sqlite3");
        }
    }
    write_text(manifest_path, broken.dump());
    CHECK_THROWS_WITH_AS(aimval::validate_player_bundle(bundle),
                         doctest::Contains("integrity"), std::runtime_error);
    CHECK(aimval::sha256_file(target / "settings.json") == before);
}

TEST_CASE("Player data restore rolls back completed moves")
{
    const auto root = scratch("rollback-source");
    seed_profile(root);
    const auto bundle = scratch("rollback-bundle") / "export";
    aimval::export_player_bundle(root, bundle, all(), "test");
    const auto target = scratch("rollback-target");
    seed_profile(target);
    write_text(target / "creator" / "draft.json", R"({"item":{"old":true},"drill":{}})");
    const auto old_draft = read_text(target / "creator" / "draft.json");
    const auto old_settings = read_text(target / "settings.json");

    const auto checked = aimval::validate_player_bundle(bundle);
    aimval::RestorePolicy policy;
    policy.fail_after_moves = 3;
    CHECK_THROWS_WITH_AS(aimval::restore_player_bundle(target, checked, all(), policy),
                         doctest::Contains("Injected"), std::runtime_error);
    CHECK(read_text(target / "creator" / "draft.json") == old_draft);
    CHECK(read_text(target / "settings.json") == old_settings);
}

TEST_CASE("Player data snapshot stays consistent while history is open")
{
    const auto root = scratch("snapshot");
    av::sim::DrillHistory history(root);
    av::sim::DrillResult result;
    result.rank = "silver";
    result.score = 10;
    result.time = 5;
    result.complete = true;
    history.append("snapshot-fixture", result);
    const auto backup = aimval::create_player_backup(root, "launch", "20260101T000000Z");
    REQUIRE(fs::is_directory(backup));
    const auto bundle = scratch("snapshot-bundle") / "export";
    aimval::export_player_bundle(root, bundle, all(), "test");
    CHECK_NOTHROW(aimval::validate_player_bundle(bundle));
    const auto target = scratch("snapshot-target");
    const auto checked = aimval::validate_player_bundle(bundle);
    aimval::restore_player_bundle(target, checked, all());
    av::sim::DrillHistory restored(target);
    CHECK(restored.record("snapshot-fixture", "silver").has_value());
}

TEST_CASE("Snappy blocks decompress literals and copies")
{
    const std::string block{"\x11\x14hello \x2a\x06\x00", 11};
    CHECK(aimval::snappy_decompress(block) == "hello hello hello");
    CHECK(aimval::snappy_decompress(block, 17) == "hello hello hello");
    CHECK_THROWS(aimval::snappy_decompress(""));
    CHECK_THROWS(aimval::snappy_decompress(block, 4));
    CHECK_THROWS(aimval::snappy_decompress("\x05\x1c", 5));
}

TEST_CASE("Language migration accepts Russian and Brazilian Portuguese but not unknown codes")
{
    const auto profile = scratch("migration-language");
    const auto db = profile / "Local Storage/leveldb";
    std::filesystem::create_directories(db);
    const auto root = scratch("migration-language-target");
    for (auto code : {"ru", "pt-BR", "unknown"}) {
        std::string log;
        append_batch(log, 1, {{storage_key("aim-ui-lang"), value(code)}});
        write_text(db / "000001.log", log);
        const auto preview = aimval::preview_upstream_profile(profile, root);
        if (std::string_view(code) == "unknown") {
            CHECK_FALSE(preview.ui.contains("language"));
        } else {
            CHECK(preview.ui.at("language") == code);
        }
    }
}

TEST_CASE("LevelDB log and table storage decode into entries")
{
    const auto directory = scratch("leveldb");
    std::string log;
    append_batch(log, 1,
                 {{storage_key("al-sensitivity-v1"), value("0.25")},
                  {storage_key("es-mouse-dpi"), value("1600")},
                  {storage_key("aim-ui-lang"), value("ko")},
                  {storage_key("aim-agent"), value("chamber")},
                  {storage_key("es-vandal-skin"),
                   std::string(1, '\0') + utf16("gaia-vandal-blue")},
                  {storage_key("al-crosshair-v1"), value("0;P;")},
                  {"META:http://localhost:8000", value("meta")}});
    append_batch(log, 10, {{storage_key("unused-key"), value("gone")}});
    append_batch(log, 11, {}, {storage_key("unused-key")});
    write_text(directory / "000001.log", log);

    std::vector<std::pair<std::string, std::string>> entries{
        {internal_key(storage_key("aim-refresh-default-v1"), 2, 1), value("1")},
        {internal_key(storage_key("es-melee-skin"), 3, 1),
         "\x01" + std::string("kuronami")},
    };
    write_text(directory / "000002.ldb", table_fixture(entries));

    const auto values = aimval::read_chromium_local_storage(directory);
    auto find = [&](std::string_view name) -> std::string {
        for (const auto& entry : values) {
            if (entry.key == name) return entry.value;
        }
        return "<missing>";
    };
    CHECK(find("al-sensitivity-v1") == "0.25");
    CHECK(find("es-mouse-dpi") == "1600");
    CHECK(find("aim-ui-lang") == "ko");
    CHECK(find("aim-agent") == "chamber");
    CHECK(find("es-vandal-skin") == "gaia-vandal-blue");
    CHECK(find("al-crosshair-v1") == "0;P;");
    CHECK(find("aim-refresh-default-v1") == "1");
    CHECK(find("es-melee-skin") == "kuronami");
    CHECK(find("unused-key") == "<missing>");
    CHECK(find("META:http://localhost:8000") == "<missing>");
    CHECK(find("__xe_t") == "<missing>");
}

TEST_CASE("Migration preview maps recognized openVaim values")
{
    const auto profile = scratch("migration-profile");
    const auto storage = profile / "Local Storage" / "leveldb";
    std::string log;
    append_batch(log, 1,
                 {{storage_key("al-sensitivity-v1"), value("0.3")},
                  {storage_key("es-mouse-dpi"), value("1600")},
                  {storage_key("aim-ui-lang"), value("ja")},
                  {storage_key("aim-agent"), value("neon")},
                  {storage_key("es-phantom-skin"), value("recon-phantom")},
                  {storage_key("al-crosshair-v1"), value("0;P;")},
                  {storage_key("al-keybinds-v1"), value("{}")},
                  {storage_key("vea:ui:theme"), value("light")}});
    write_text(storage / "000001.log", log);
    const auto root = scratch("migration-root");
    const auto preview = aimval::preview_upstream_profile(profile, root);
    CHECK(preview.found);
    CHECK(!preview.applied);
    CHECK(preview.total_keys == 8);
    CHECK(preview.recognized == 5);
    CHECK(preview.settings.at("sensitivity").get<double>() == doctest::Approx(0.3));
    CHECK(preview.settings.at("dpi") == 1600);
    CHECK(preview.ui.at("language") == "ja");
    CHECK(preview.ui.at("agent") == "neon");
    CHECK(preview.ui.at("skins").at("phantom") == "recon-phantom");
    bool crosshair_warning = false;
    for (const auto& warning : preview.warnings) {
        crosshair_warning |= warning.find("crosshair") != std::string::npos;
    }
    CHECK(crosshair_warning);
}

TEST_CASE("Migration apply is one time and keeps the source unchanged")
{
    const auto profile = scratch("migration-apply-profile");
    const auto storage = profile / "Local Storage" / "leveldb";
    std::string log;
    append_batch(log, 1,
                 {{storage_key("al-sensitivity-v1"), value("0.3")},
                  {storage_key("es-mouse-dpi"), value("1600")},
                  {storage_key("aim-ui-lang"), value("ko")}});
    write_text(storage / "000001.log", log);
    const auto root = scratch("migration-apply-root");
    write_text(root / "settings.json", R"({"sensitivity":0.7,"volume":0.5})");
    const auto source_before = aimval::sha256_file(storage / "000001.log");

    const auto preview = aimval::preview_upstream_profile(profile, root);
    const auto result = aimval::apply_migration(root, preview);
    CHECK(result.imported);
    CHECK(result.settings_written == 2);
    CHECK(result.ui_written == 1);
    const auto settings = json::parse(read_text(root / "settings.json"));
    CHECK(settings.at("sensitivity").get<double>() == doctest::Approx(0.3));
    CHECK(settings.at("dpi") == 1600);
    CHECK(settings.at("volume").get<double>() == doctest::Approx(0.5));
    CHECK(json::parse(read_text(root / "settings.ui.json")).at("language") == "ko");
    CHECK(fs::exists(result.marker));
    CHECK(count_launches(root, "pre-import") == 1);

    const auto rerun = aimval::preview_upstream_profile(profile, root);
    CHECK(rerun.applied);
    CHECK(!aimval::apply_migration(root, rerun).imported);
    CHECK(aimval::apply_migration(root, rerun, true).imported);
    CHECK(aimval::sha256_file(storage / "000001.log") == source_before);
}

TEST_CASE("Migration preview reports conflicts and unsupported shell settings")
{
    const auto profile = scratch("migration-conflict-profile");
    const auto storage = profile / "Local Storage" / "leveldb";
    std::string log;
    append_batch(log, 1,
                 {{storage_key("al-sensitivity-v1"), value("0.3")},
                  {storage_key("es-mouse-dpi"), value("1600")}});
    write_text(storage / "000001.log", log);
    write_text(profile / "shell-settings.json", R"({"vsync":true})");
    const auto root = scratch("migration-conflict-root");
    write_text(root / "settings.json", R"({"sensitivity":0.7,"dpi":1600})");

    const auto preview = aimval::preview_upstream_profile(profile, root);
    REQUIRE(preview.conflicts.size() == 1);
    CHECK(preview.conflicts.at(0).at("field") == "sensitivity");
    CHECK(preview.conflicts.at(0).at("current").get<double>() == doctest::Approx(0.7));
    CHECK(preview.conflicts.at(0).at("incoming").get<double>() == doctest::Approx(0.3));
    bool shell_warning = false;
    bool conflict_warning = false;
    for (const auto& warning : preview.warnings) {
        shell_warning |= warning.find("shell-settings.json") != std::string::npos;
        conflict_warning |= warning.find("different sensitivity") != std::string::npos;
    }
    CHECK(shell_warning);
    CHECK(conflict_warning);

    write_text(root / "settings.json", R"({"sensitivity":0.3,"dpi":1600})");
    const auto matched = aimval::preview_upstream_profile(profile, root);
    CHECK(matched.conflicts.empty());
}

TEST_CASE("Migration restores the pre-import settings when the UI write fails")
{
    const auto profile = scratch("migration-failure-profile");
    const auto storage = profile / "Local Storage" / "leveldb";
    std::string log;
    append_batch(log, 1,
                 {{storage_key("al-sensitivity-v1"), value("0.3")},
                  {storage_key("aim-ui-lang"), value("ko")}});
    write_text(storage / "000001.log", log);
    const auto root = scratch("migration-failure-root");
    write_text(root / "settings.json", R"({"sensitivity":0.7,"volume":0.5})");
    const auto ui_path = root / "settings.ui.json";
    write_text(ui_path, R"({"language":"en"})");
    REQUIRE(SetFileAttributesW(ui_path.c_str(), FILE_ATTRIBUTE_READONLY));

    const auto preview = aimval::preview_upstream_profile(profile, root);
    CHECK_THROWS(aimval::apply_migration(root, preview));
    SetFileAttributesW(ui_path.c_str(), FILE_ATTRIBUTE_NORMAL);

    const auto settings = json::parse(read_text(root / "settings.json"));
    CHECK(settings.at("sensitivity").get<double>() == doctest::Approx(0.7));
    CHECK(settings.at("volume").get<double>() == doctest::Approx(0.5));
    CHECK(json::parse(read_text(ui_path)).at("language") == "en");
    CHECK(!fs::exists(aimval::migration_marker_path(root)));
}

TEST_CASE("Migration removes a half import when the backup has no settings files")
{
    const auto profile = scratch("migration-half-profile");
    const auto storage = profile / "Local Storage" / "leveldb";
    std::string log;
    append_batch(log, 1,
                 {{storage_key("al-sensitivity-v1"), value("0.15")},
                  {storage_key("es-mouse-dpi"), value("1600")},
                  {storage_key("aim-ui-lang"), value("ko")}});
    write_text(storage / "000001.log", log);
    const auto root = scratch("migration-half-root");
    // No settings.json before the import and one file in another backup category, so the
    // pre-import backup is written but has an empty settings category. A directory at the UI
    // preferences path makes the second write fail.
    write_text(root / "creator" / "a.json", R"({"item":{},"drill":{}})");
    REQUIRE(fs::create_directories(root / "settings.ui.json"));

    const auto preview = aimval::preview_upstream_profile(profile, root);
    REQUIRE(preview.settings.at("dpi") == 1600);
    REQUIRE(preview.settings.at("sensitivity").get<double>() == doctest::Approx(0.15));
    CHECK_THROWS(aimval::apply_migration(root, preview));

    CHECK(!fs::exists(root / "settings.json"));
    CHECK(fs::is_directory(root / "settings.ui.json"));
    CHECK(!fs::exists(aimval::migration_marker_path(root)));
    const auto backup = backup_path(root, "pre-import");
    REQUIRE(!backup.empty());
    CHECK(fs::exists(backup / "creator" / "a.json"));
    CHECK(!fs::exists(backup / "settings.json"));
}

TEST_CASE("Process detection matches a running executable without case")
{
    CHECK(aimval::process_running("aimval_tests.exe"));
    CHECK(aimval::process_running("AIMVAL_TESTS.EXE"));
    CHECK(!aimval::process_running("definitely-not-running.exe"));
}

TEST_CASE("Migration preview reports a missing profile without failing")
{
    const auto preview = aimval::preview_upstream_profile(scratch("missing-profile"),
                                                          scratch("missing-root"));
    CHECK(!preview.found);
    CHECK(preview.total_keys == 0);
    CHECK_THROWS(aimval::apply_migration(scratch("missing-root-2"), preview));
}

TEST_CASE("Updates link opens the launcher notes for this build")
{
    CHECK(aimval::updates_uri("") == L"aimval://updates");
    CHECK(aimval::updates_uri("0.1.0-dev.abc123") ==
          L"aimval://updates/0.1.0-dev.abc123");
    CHECK(aimval::updates_uri("bad version").empty());
    CHECK(aimval::updates_uri("../escape").empty());
    CHECK(aimval::updates_uri("0.1.0/extra").empty());

    const auto root = scratch("updates-root");
    write_text(root / "current.json",
               R"({"version":"0.1.0+abc123","slot":"0.1.0+abc123"})");
    fs::create_directories(root / "versions" / "0.1.0+abc123");
    const auto slot = root / "versions" / "0.1.0+abc123";
    // The buttons pass av::executable_folder(), which is this slot folder.
    CHECK(aimval::running_build_version(slot) == "0.1.0+abc123");
    CHECK(aimval::updates_uri(aimval::running_build_version(slot)) ==
          L"aimval://updates/0.1.0+abc123");
    CHECK(aimval::running_build_version(root / "checkout").empty());
    // An executable path is not the folder, so it must not resolve.
    CHECK(aimval::running_build_version(slot / "aimval-engine.exe").empty());
    write_text(root / "current.json", R"({"version":"0.1.0+abc123","slot":"other"})");
    CHECK(aimval::running_build_version(slot).empty());
    write_text(slot / "version.json", R"({"version":"0.1.0+abc123"})");
    CHECK(aimval::running_build_version(slot) == "0.1.0+abc123");
}
