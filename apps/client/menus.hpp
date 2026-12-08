#pragma once

#include "player_settings.hpp"
#include "ui_preferences.hpp"
#include "av/sim/drill_history.hpp"
#include "av/sim/lobby_data.hpp"
#include "combat_report.hpp"
#include "match_overlay.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct ImGuiContext;
namespace av { class D3D11Renderer; }

namespace aimval {

enum class Screen { drills, settings, collection, agent_picker, creator, pause, results,
                    playing, loading, connecting, online, online_hud, duel_setups, duel_lobby,
                    servers, combat_report, match_overlay, buy_menu, duel_summary };
enum class MenuAction { none, start, resume, finish, leave, quit, connect };
enum class MatchOverlayAction {
    none, resume, settings, leave, pause, unpause, change_map, back_to_lobby, end_session,
    skip, flag_stuck, flag_seen, flag_angle, flag_other
};

struct MatchOverlayRequest {
    MatchOverlayAction action{};
    std::string map;
};

struct MatchOverlayControls {
    bool host{}, paused{}, duel{};
    bool map_picker{}, allow_random_map{};
    std::string map, status;
    std::vector<std::string> available_maps;
    bool operator==(const MatchOverlayControls&) const = default;
};

struct RoomRequest {
    std::string code, map, mode, bot, weapon;
    nlohmann::json preview;
    std::string ticket;
    std::string opponent_name;
};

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

class PlayerScreens;

class Menus {
public:
    static void configure_duel_panel(std::wstring lobby, bool capture,
                                     std::optional<std::array<int, 2>> capture_size);
    static void configure_combat_report_fixture(bool enabled);
    static void configure_duel_summary_fixture(bool enabled);
    static void configure_lobby_capture(std::string view);
    static std::string_view lobby_capture_view();
    Menus(const av::D3D11Renderer&, void* window, std::filesystem::path file,
          PlayerSettings, Screen initial, int initial_tab, bool use_rml,
          std::optional<std::string> movement_ruleset = {});
    ~Menus();
    Menus(const Menus&) = delete;
    Menus& operator=(const Menus&) = delete;

    MenuAction draw(const av::D3D11Renderer&, double fov, bool reflex_available);
    void escape();
    void open_agent_picker();
    void set_screen(Screen next);

    void open_match_overlay();
    void close_match_overlay();
    void request_match_overlay(MatchOverlayAction action, std::string map = {});
    [[nodiscard]] MatchOverlayRequest poll_match_overlay();
    void set_match_controls(MatchOverlayControls value);
    [[nodiscard]] MatchOverlayControls match_controls();
    [[nodiscard]] bool match_overlay_open() const { return match_overlay_open_.load(); }
    [[nodiscard]] bool match_overlay_visible() const { return match_overlay_visible_.load(); }
    [[nodiscard]] bool match_settings() const { return match_settings_.load(); }
    void open_match_settings();
    void return_from_settings();
    void draw_match_overlay(const av::D3D11Renderer&, double fov, bool reflex_available);
    void open_buy_menu();
    void close_buy_menu();
    [[nodiscard]] bool buy_menu_open() const { return buy_menu_open_.load(); }
    [[nodiscard]] bool buy_menu_visible() const { return buy_menu_open_.load(); }
    void set_buy_weapon(std::string weapon);
    [[nodiscard]] std::string buy_weapon() const;
    void request_buy_weapon(std::string weapon);
    [[nodiscard]] std::string poll_buy_weapon();
    void draw_buy_menu(const av::D3D11Renderer&, double fov, bool reflex_available);
    [[nodiscard]] std::vector<std::pair<std::string, std::vector<std::string>>> duel_buy_groups() const;
    void set_language(std::string_view code);
    void results(DrillResult value);
    void select_drill(std::string_view file);
    // Re-reads the player's Creator drills beside the lobby catalog.
    void refresh_creator_drills();
    bool message(unsigned, std::uintptr_t, std::intptr_t);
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
    const CombatReport& combat_report() const { return combat_report_; }
    void set_combat_report(CombatReport value) { combat_report_ = std::move(value); }
    void duel_summary(av::sim::DuelSessionSummary value) { duel_summary_ = std::move(value); }
    void close_duel_summary(bool rematch = false);
    bool duel_rematch_pending{};
    Screen screen() const { return screen_; }
    bool open() const { return screen_ != Screen::playing; }
    [[nodiscard]] std::string creator_map() const;
    void draw_loading(av::D3D11Renderer&);
    void draw_connecting(av::D3D11Renderer&);
    void draw_online_hud(const av::D3D11Renderer&, const std::string& status);
    void draw_combat_report(const av::D3D11Renderer&, const CombatReport&, float opacity);
    RoomRequest room_request;
    nlohmann::json party_command, party_state, servers;
    std::string duel_name{"Player"};
    int duel_own_color{};
    int duel_opponent_color{1};
    void duel_lobby_action(std::string_view action, const std::string& value = {});
    void refresh_party();
    void copy_match_code(bool invite = false);
    bool connecting{};
    bool party_busy{};
    std::string connecting_map;
    bool using_rml() const { return use_rml_ && bool(player_screens_); }
    void error(std::string value) { error_ = std::move(value); }

private:
    friend class PlayerScreens;
    static bool button(const char* text, float width = 120, bool primary = false);
    void save();
    void save_ui_prefs();
    void save_menu_backend();
    MenuAction drill_list();
    void settings_page(double fov, bool reflex_available);
    void keybinds();
    const char* map_name(const std::string&) const;
    void poll_duel_panel();
    void refresh_duel_panel();
    MenuAction launch_panel_duel(bool solo);
    void duel_lobby_settings(nlohmann::json changes);
    void duel_lobby_timing(std::string_view freeze, std::string_view limit);
    void draw_duel_lobby_settings();
    void open_duel_history(std::size_t index);
    void publish_match_overlay();
    void clear_match_messages();
    struct OverlayMessage {
        unsigned message{};
        std::uintptr_t wp{};
        std::intptr_t lp{};
    };

    void* window_;
    ImGuiContext* context_{};
    std::filesystem::path path_;
    std::filesystem::path ui_prefs_path_;
    PlayerSettings settings_;
    PlayerSettings default_settings_;
    PlayerSettings startup_settings_;
    std::optional<std::string> session_movement_ruleset_;
    UiPreferences ui_prefs_;
    Screen screen_;
    Screen return_to_{Screen::drills};
    std::vector<Drill> drills_;
    std::vector<std::string> maps_;
    std::vector<std::string> map_names_;
    std::size_t selected_{};
    std::size_t catalog_size_{};
    int map_{}, type_{};
    int settings_tab_{};
    bool select_tab_{true};
    bool only_favorites_{};
    std::string binding_;
    unsigned bind_slot_{};
    bool changed_binding_{};
    bool escape_{};
    std::array<char, 32> room_code_{};
    std::array<char, 16> party_freeze_{}, party_limit_{};
    std::string party_timing_key_;
    std::array<char, 97> duel_name_input_{};
    int room_rank_{};
    struct DuelPanelUpdate {
        nlohmann::json list;
        std::optional<std::array<av::sim::DuelStats, 2>> stats;
        std::vector<av::sim::DuelSceneRecord> history;
    };
    std::future<DuelPanelUpdate> duel_list_request_;
    std::chrono::steady_clock::time_point duel_list_at_{};
    nlohmann::json duel_list_;
    std::array<av::sim::DuelStats, 2> duel_stats_{};
    std::vector<av::sim::DuelSceneRecord> duel_history_;
    std::vector<std::pair<std::string, std::vector<std::string>>> duel_weapon_tiers_;
    bool duel_list_failed_{}, duel_refresh_pending_{}, duel_return_to_drills_{};
    std::string duel_panel_code_;
    std::string error_;
    DrillResult result_;
    CombatReport combat_report_;
    MatchOverlayState match_overlay_;
    std::atomic_bool match_overlay_open_{};
    std::atomic_bool match_overlay_visible_{};
    std::atomic_bool match_settings_{};
    std::mutex match_message_mutex_;
    MatchOverlayRequest match_request_;
    MatchOverlayControls match_controls_;
    std::string match_map_selection_{"random"};
    std::vector<OverlayMessage> match_messages_;
    std::atomic_bool buy_menu_open_{};
    mutable std::mutex buy_mutex_;
    std::string buy_weapon_request_;
    std::string current_buy_weapon_{"vandal"};
    std::optional<av::sim::DuelSessionSummary> duel_summary_;
    DrillLaunchConfig launch_config_;
    std::unique_ptr<PlayerScreens> player_screens_;
    bool lobby_selection_dirty_{};
    bool use_rml_{};
};

}
