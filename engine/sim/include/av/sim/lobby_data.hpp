#pragma once

#include "av/sim/drill_history.hpp"
#include "av/sim/scene_doc.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace av::sim {

// Port: app/match-lobby.js (hours-played-v1, match-lobby-v1) @ 91eb5be.
// Port: app/drill-tweaks.js, app/drill-plan.js, app/aim-rush-room.js, app/enemy-rank.js @ 91eb5be.

inline constexpr double max_hours_round_seconds = 1800.0;
inline constexpr std::array<int, 6> lobby_round_lengths{30, 60, 90, 120, 180, 300};
inline constexpr std::array<std::string_view, 10> lobby_rank_ids{
    "off", "iron", "bronze", "silver", "gold",
    "platinum", "diamond", "ascendant", "immortal", "radiant"
};
inline constexpr std::array<std::string_view, 10> lobby_rank_names{
    "Don't shoot", "Iron", "Bronze", "Silver", "Gold",
    "Platinum", "Diamond", "Ascendant", "Immortal", "Radiant"
};

struct HoursPlayed {
    double total = 0.0;
    std::map<std::string, double> days;
    std::map<std::string, double> codes;
    std::int64_t lastRunId = 0;
};

[[nodiscard]] double clamp_hours_round_seconds(double seconds);
void add_round_hours(HoursPlayed& hours, std::string_view code, double seconds,
                     std::string_view day = {}, bool complete = true, std::int64_t runId = 0);
[[nodiscard]] std::string format_hours_played(double seconds);
[[nodiscard]] HoursPlayed load_or_seed_hours_played(const std::filesystem::path& file,
                                                    const DrillHistory* history = nullptr);
void save_hours_played(const std::filesystem::path& file, const HoursPlayed& hours);

enum class TrackingKind { none, lane, ring, air };

struct DrillTweaks {
    int seconds = 0;
    bool heads = false;
    std::string trSpeed;
    std::string trDist;
    std::string trMove;
    std::string trBots;

    bool operator==(const DrillTweaks&) const = default;
};

using DrillTweaksMap = std::map<std::string, DrillTweaks>;

[[nodiscard]] bool valid_drill_code(std::string_view code);
[[nodiscard]] TrackingKind tracking_kind(const SceneDoc& doc);
[[nodiscard]] bool heads_allowed(const SceneDoc& doc, std::string_view drill_name);
[[nodiscard]] DrillTweaks clean_drill_tweaks(const DrillTweaks& input);
[[nodiscard]] DrillTweaksMap load_drill_tweaks(const std::filesystem::path& file);
void save_drill_tweaks(const std::filesystem::path& file, const DrillTweaksMap& map);
void smoke_to_round_end(SceneDoc& doc);
void apply_drill_tweaks(DrillFile& drill, const DrillTweaks& tweaks);

struct AimRushPick {
    int bots = 5;
    bool mirror = false;

    bool operator==(const AimRushPick&) const = default;
};

using AimRushMap = std::map<std::string, AimRushPick>;

[[nodiscard]] bool is_aim_rush_card(std::string_view code);
[[nodiscard]] AimRushPick clean_aim_rush_pick(AimRushPick pick);
[[nodiscard]] AimRushMap load_aim_rush_picks(const std::filesystem::path& file);
void save_aim_rush_picks(const std::filesystem::path& file, const AimRushMap& map);
void apply_aim_rush_picks(DrillFile& drill, const AimRushPick& pick);

struct DrillLoadoutPick {
    std::string gun;
    std::string other;
    std::string hold;

    bool operator==(const DrillLoadoutPick&) const = default;
};

struct StartGuns {
    std::optional<std::string> ownMain;
    std::string ownSide;
    std::optional<std::string> main;
    std::string side;
    std::string first;
};

using DrillLoadoutMap = std::map<std::string, DrillLoadoutPick>;

[[nodiscard]] bool is_pistol_weapon(std::string_view weapon);
[[nodiscard]] std::string lobby_weapon_name(std::string_view weapon);
[[nodiscard]] StartGuns resolve_start_guns(std::string_view drill_weapon,
                                           const DrillLoadoutPick& pick);
[[nodiscard]] DrillLoadoutPick toggle_start_gun(std::string_view drill_weapon,
                                                const DrillLoadoutPick& current,
                                                std::string_view picked_or_reset);
[[nodiscard]] DrillLoadoutMap load_drill_loadouts(const std::filesystem::path& file);
void save_drill_loadouts(const std::filesystem::path& file, const DrillLoadoutMap& map);

struct RankEligibility {
    bool eligible = false;
    std::string made;
    std::string rank;
    std::string healFrom;
};

using EnemyRankMap = std::map<std::string, std::string>;

[[nodiscard]] bool is_lobby_rank(std::string_view id);
[[nodiscard]] std::string lobby_rank_name(std::string_view id);
[[nodiscard]] std::string default_lobby_rank(const SceneDoc& doc);
[[nodiscard]] RankEligibility drill_rank_info(const SceneDoc& doc, std::string_view type,
                                              std::string_view name, std::string_view picked_rank);
[[nodiscard]] EnemyRankMap load_enemy_ranks(const std::filesystem::path& file);
void save_enemy_ranks(const std::filesystem::path& file, const EnemyRankMap& map);

struct LobbyDrillEntry {
    std::string code;
    std::string name;
    std::string fullName;
    std::string file;
    std::string mapId;
    std::string mapKey;
    std::string mapLabel;
    std::string type;
    std::string typeLabel;
    std::string weapon;
    std::int64_t playCount = 0;
    std::int64_t sortOrder = 0;
    std::string description;
    bool buyMenu = true;
    double duration = 0.0;
    bool trackNoFire = false;
    bool isCreator = false;
    bool isNew = false;
    bool fav = false;
    bool timeBased = false;
    std::optional<double> bestScore;
    std::optional<double> bestTime;
    std::string bestDisplay;
    std::int64_t lastRunId = 0;
    int difficultyLevel = 0; // 1 = Easy, 3 = Hard
    std::string difficultyLabel;
};

struct LobbyDrillGroup {
    std::string key;
    std::string name;
    std::string code;
    struct Version {
        std::string label;
        std::string code;
    };
    std::vector<Version> versions;
    bool explore = false;
    bool fav = false;
    bool played = false;
    std::int64_t totalPlays = 0;
    std::int64_t lastRunId = 0;
    std::size_t order = 0;
};

struct LobbyMapItem {
    std::string id;
    std::string label;
    int count = 0;
    bool isPlaylists = false;
    bool isCreate = false;
};

struct LobbyPicks {
    std::string sel;
    std::string map;
    std::string type;
    std::string sort = "rec";
    std::string only;
    std::map<std::string, std::string> ver;
    std::map<std::string, std::string> at;
};

[[nodiscard]] std::string normalize_lobby_title(std::string_view raw);
[[nodiscard]] std::string lobby_type_label(std::string_view type);
[[nodiscard]] std::string lobby_map_label(std::string_view map_id, std::string_view full_name,
                                          std::string_view code, bool is_creator,
                                          const std::map<std::string, std::string>& map_names);
[[nodiscard]] std::string lobby_map_key(std::string_view map_label, std::string_view map_id);
[[nodiscard]] std::vector<LobbyDrillGroup> build_lobby_groups(
    const std::vector<LobbyDrillEntry>& entries,
    const std::map<std::string, std::string>& version_picks,
    const std::map<std::string, std::string>& opened_picks = {});
[[nodiscard]] std::vector<std::string> lobby_tabs_for_map(
    const std::vector<LobbyDrillGroup>& groups,
    const std::map<std::string, LobbyDrillEntry>& by_code,
    std::string_view selected_map);
[[nodiscard]] std::vector<const LobbyDrillGroup*> filter_and_sort_groups(
    const std::vector<LobbyDrillGroup>& groups,
    const std::map<std::string, LobbyDrillEntry>& by_code,
    std::string_view selected_map,
    std::string_view selected_type,
    std::string_view only_filter,
    std::string_view sort_mode,
    std::string_view search_query);
[[nodiscard]] std::vector<LobbyMapItem> build_lobby_map_picker(
    const std::vector<LobbyDrillGroup>& groups,
    const std::map<std::string, LobbyDrillEntry>& by_code,
    bool playlists_available = false,
    int playlists_count = 0);
[[nodiscard]] LobbyPicks load_lobby_picks(const std::filesystem::path& file);
[[nodiscard]] bool lobby_launch_picker(bool first_load, std::string_view capture_view);
void save_lobby_picks(const std::filesystem::path& file, const LobbyPicks& picks);

struct DrillPlan {
    std::optional<std::string> map;
    std::vector<std::vector<std::array<double, 2>>> bots;
    struct Start {
        double x = 0.0;
        double z = 0.0;
        double yaw = 0.0;
    };
    std::vector<Start> starts;
    struct Box {
        double x = 0.0;
        double z = 0.0;
        double w = 0.0;
        double d = 0.0;
        double yaw = 0.0;
    };
    std::vector<Box> boxes;
    std::vector<std::array<double, 2>> floor;
    std::vector<std::array<double, 4>> holes;
    bool people = false;
    int count = 0;
    int spots = 0;
    bool moving = false;
    std::optional<double> seconds;
    std::string weapon;
    bool buy = false;
};

[[nodiscard]] DrillPlan build_drill_plan(const SceneDoc& doc);

} // namespace av::sim
