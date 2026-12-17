#pragma once

#include "player_settings.hpp"
#include "ui_preferences.hpp"
#include "av/sim/drill_history.hpp"
#include "av/sim/lobby_data.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace aimval {

// native-ui-removed-v1 (16 Dec 2026, user): the AimTrainer Electron UI hosts every round, so the
// engine's own menu screens (lobby, settings, collection, creator, pause, results, match overlay)
// are gone. Menus is now only the session state the round code reads: settings, UI preferences,
// the drill catalog and the picked drill. Nothing here draws.
enum class Screen { drills, pause, results, playing };
enum class MenuAction { none, start, resume, finish, leave, quit };

struct Drill {
    std::string id, name, map, type, weapon, file;
    std::int64_t play_count{};
    std::int64_t sort_order{};
    std::string description;
    bool buy_menu{true};
    double duration{};
    bool track_no_fire{false};
    bool is_creator{false};
};

struct DrillLaunchConfig {
    std::string start_weapon;
    std::string secondary_weapon;
    std::string primary_weapon;
    std::string rank_id;
    std::optional<av::sim::DrillTweaks> tweaks;
    std::optional<av::sim::AimRushPick> aim_rush;
};

inline constexpr std::array<std::string_view, 9> rank_ids{
    "iron", "bronze", "silver", "gold", "platinum", "diamond", "ascendant", "immortal", "radiant"
};

struct DrillResult {
    double seconds{};
    std::optional<double> score;
    std::optional<double> hit_rate;
    std::array<std::optional<double>, rank_ids.size()> best_scores{};
    std::optional<std::uint64_t> kills;
    std::optional<std::uint64_t> shots;
    std::optional<std::uint64_t> hits;
    std::optional<std::uint64_t> headshots;
    std::string end_reason;
    int rank{-1};
};

class Menus {
public:
    Menus(std::filesystem::path file, PlayerSettings, std::optional<std::string> movement_ruleset = {});

    // Standalone sessions (play tests) have no menus: leaving or pausing a round ends the session.
    MenuAction draw();
    void escape();
    void set_screen(Screen next) { screen_ = next; }
    void set_language(std::string_view code);
    void results(DrillResult value);
    void select_drill(std::string_view file);
    // Re-reads the player's Creator drills beside the lobby catalog.
    void refresh_creator_drills();
    const Drill& selected() const { return drills_.at(selected_); }
    const DrillLaunchConfig& drill_launch_config() const { return launch_config_; }
    const PlayerSettings& settings() const { return settings_; }
    // The launch flag applies to this session only; it is never saved.
    [[nodiscard]] std::string movement_ruleset() const
    {
        return movement_ruleset_for_session(settings_, session_movement_ruleset_);
    }
    const UiPreferences& ui_prefs() const { return ui_prefs_; }
    // Round-only mode: the host app's settings for this session. Never saved.
    void use_host_settings(PlayerSettings settings, UiPreferences prefs)
    {
        settings_ = std::move(settings);
        ui_prefs_ = std::move(prefs);
    }
    Screen screen() const { return screen_; }
    bool open() const { return screen_ != Screen::playing; }
    void error(std::string value) { error_ = std::move(value); }
    [[nodiscard]] const std::string& last_error() const { return error_; }

private:
    std::filesystem::path path_;
    PlayerSettings settings_;
    std::optional<std::string> session_movement_ruleset_;
    UiPreferences ui_prefs_;
    Screen screen_{Screen::drills};
    std::vector<Drill> drills_;
    std::size_t selected_{};
    std::size_t catalog_size_{};
    std::string error_;
    DrillResult result_;
    DrillLaunchConfig launch_config_;
};

}
