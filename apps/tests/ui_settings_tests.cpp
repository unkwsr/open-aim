#include "player_settings.hpp"
#include "valorant_import.hpp"

#include <doctest/doctest.h>
#include <fstream>

namespace fs = std::filesystem;
using namespace aimval;

TEST_CASE("Player settings persist independently of application defaults")
{
    const auto path = fs::path(AV_TEST_SCRATCH) / "menu-settings/settings.json";
    PlayerSettings settings;
    CHECK(settings.ads_toggle);
    settings.sensitivity = .32;
    settings.ads = .9;
    settings.scope = 1.2;
    settings.dpi = 1600;
    settings.monitor = 2;
    settings.cap = 480;
    settings.reflex = 2;
    settings.borderless = false;
    settings.threaded = false;
    settings.ads_toggle = false;
    settings.volume = 0;
    settings.rank = 8;
    settings.enemy_highlight = 1;
    settings.favorites = {"drill-one"};
    settings.crosshair["centerDot"] = true;
    settings.binds = {{"jump", {70, 0}}};
    save_player_settings(path, settings);
    PlayerSettings defaults;
    defaults.binds = {{"jump", {32}}, {"exit", {27}}};
    const auto loaded = load_player_settings(path, defaults);
    CHECK(loaded.sensitivity == .32);
    CHECK(loaded.ads == .9);
    CHECK(loaded.scope == 1.2);
    CHECK(loaded.dpi == 1600);
    CHECK(loaded.monitor == 2);
    CHECK(loaded.cap == 480);
    CHECK(loaded.reflex == 2);
    CHECK_FALSE(loaded.borderless);
    CHECK_FALSE(loaded.threaded);
    CHECK_FALSE(loaded.ads_toggle);
    CHECK(loaded.volume == 0);
    CHECK(loaded.rank == 8);
    CHECK(loaded.enemy_highlight == 1);
    CHECK(loaded.favorites == settings.favorites);
    CHECK(loaded.crosshair == settings.crosshair);
    CHECK(loaded.binds.at("jump") == settings.binds.at("jump"));
    CHECK(loaded.binds.at("exit") == defaults.binds.at("exit"));
    std::ofstream(path) << R"({"sensitivity":"bad","cap":-1,"enemy_highlight":5,"binds":{"jump":[-1]}})";
    const auto damaged = load_player_settings(path, defaults);
    CHECK(damaged.sensitivity == defaults.sensitivity);
    CHECK(damaged.cap == defaults.cap);
    CHECK(damaged.enemy_highlight == defaults.enemy_highlight);
    CHECK(damaged.binds == defaults.binds);
}

TEST_CASE("VALORANT import reads copies from a single fixture account")
{
    const auto account = fs::path(AV_TEST_SCRATCH) / "valorant-import/account";
    const auto riot = account / "Windows/RiotUserSettings.ini";
    const auto overrides = account / "WindowsClient/BackupKeybinds.json";
    fs::create_directories(riot.parent_path());
    fs::create_directories(overrides.parent_path());
    // Use a quoted JSON string, matching the config's double-encoded profile.
    const auto encoded = nlohmann::json(
        R"({"currentProfile":0,"profiles":[{"primary":{"bHasOutline":false,"innerLines":{"lineLength":4}}}]})"
    ).dump();
    const std::string source = "\xef\xbb\xbf[Settings]\n"
        "EAresFloatSettingName::MouseSensitivity=0.39\n"
        "EAresFloatSettingName::MouseSensitivityADS=0.921234\n"
        "EAresFloatSettingName::MouseSensitivityZoomed=NaN\n"
        "EAresStringSettingName::SavedCrosshairProfileData=" + encoded + "\n";
    std::ofstream(riot, std::ios::binary) << source;
    std::ofstream(overrides) << R"({"actionMappings":[
        {"name":"Jump","key":"MouseScrollUp","bindIndex":1},
        {"name":"Jump","key":"G","bindIndex":0,"ctrl":true},
        {"name":"Fire","key":"None","bindIndex":0}
    ]})";
    PlayerSettings settings;
    settings.binds = {{"jump", {32}}, {"fire", {1}}};
    REQUIRE(import_valorant({riot, overrides}, settings));
    CHECK(settings.sensitivity == .39);
    CHECK(settings.ads == .921);
    CHECK(settings.scope == 1);
    CHECK(settings.crosshair.at("outlines") == false);
    CHECK(settings.crosshair.at("innerLength") == 4);
    CHECK(settings.binds.at("jump") == nlohmann::json({32, 255}));
    CHECK(settings.binds.at("fire") == nlohmann::json::array({0}));
    std::ifstream stored(riot, std::ios::binary);
    CHECK(std::string(std::istreambuf_iterator<char>(stored), {}) == source);
    CHECK_THROWS(import_valorant({riot, riot}, settings));
    CHECK(settings.sensitivity == .39);
}
