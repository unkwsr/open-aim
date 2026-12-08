#pragma once

#include "av/ui/rml_context.hpp"
#include "av/sim/lobby_data.hpp"
#include "av/sim/playlist.hpp"
#include "av/sim/studio.hpp"
#include "collection_catalog.hpp"
#include "creator_map.hpp"
#include "i18n.hpp"
#include "lobby_art.hpp"
#include "menus.hpp"
#include "valorant_preview.hpp"

#include <RmlUi/Core/EventListener.h>

#include <optional>
#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>

namespace Rml { class ElementDocument; }

namespace aimval {

class CreatorDetailed;
void register_creator_detail_element();

bool has_imgui_preference(const std::filesystem::path& settings);

// S12 (Playlists) seam: disabled until S12 merges into sync/1.5.0.
struct LobbyPlaylistsHook {
    bool enabled = false;
    int count = 0;
};

class PlayerScreens final : private Rml::EventListener {
public:
    PlayerScreens(Menus&, const av::D3D11Renderer&);
    MenuAction draw(const av::D3D11Renderer&, Screen, bool escape, double fov,
                    bool reflex_available, float combat_report_opacity = 1);
    bool message(unsigned, std::uintptr_t, std::intptr_t);
    void draw_online_hud(const av::D3D11Renderer&, const std::string&);
    [[nodiscard]] std::string creator_place() const;
    void invalidate() { update_ = true; }
    void invalidate_duel_panel() { update_duel_panel_ = true; }
    void reload_locale();

    static std::string markup(std::string_view plain);
    static void set_text(Rml::ElementDocument* doc, const char* id, const std::string& rml);

private:
    void ProcessEvent(Rml::Event&) override;
    void handle_click(Rml::Element* element, Rml::Event* event = nullptr);
    void handle_keydown(Rml::Event& event);
    void handle_input_commit(Rml::Element* element, bool blur_only);

    void update_content();
    void lobby_load_state();
    void update_lobby();
    void update_playlists();
    bool handle_playlist_action(const std::string& action, Rml::Element* element);
    bool handle_playlist_input(Rml::Element* element, bool commit);
    void handle_playlist_drag(Rml::Event& event);
    void launch_playlist_round();
    void advance_playlist();
    void update_playlist_results();
    std::string playlist_drill_thumb(const av::sim::LobbyDrillEntry& entry);
    static void ensure_playlist_elements_registered();
    void sync_lobby_launch_config();
    bool handle_lobby_action(const std::string& action, Rml::Element* element);
    bool handle_lobby_input(Rml::Element* element, bool commit_or_enter);
    bool handle_lobby_keydown(Rml::Event& event);
    void handle_lobby_hover(Rml::Element* element);
    void initialize_duel_panel();
    void update_duel_panel();
    void change_duel_panel_control(Rml::Element&);
    std::string lobby_row(const nlohmann::json& entry) const;
    void update_online();
    void update_duel_lobby();
    void update_servers();
    void update_settings();
    void update_collection();
    void update_agent_picker();
    void update_creator();
    void update_duel_setups();
    void update_combat_report();
    void update_duel_summary();
    void update_buy_menu();
    void apply_translations();

    bool handle_settings_action(const std::string& action, Rml::Element* element);
    bool handle_collection_action(const std::string& action, Rml::Element* element);
    bool handle_agent_action(const std::string& action, Rml::Element* element);
    bool handle_creator_action(const std::string& action, Rml::Element* element);
    void handle_creator_map(Rml::Event& event);
    void handle_creator_hunter_drag(Rml::Event& event);
    bool handle_duel_setup_action(const std::string&, Rml::Element*, Rml::Event*);
    void load_duel_setups(std::string map);
    bool handle_creator_field(const std::string& field, const std::string& raw);

    void creator_new();
    void creator_load();
    void creator_save_draft();
    void creator_export();
    void creator_import();
    void creator_import_run();
    void creator_add_bot(std::string_view move);
    void creator_remember_top();
    void creator_ensure_wave();
    [[nodiscard]] std::string creator_view_markup();
    [[nodiscard]] std::string creator_items_markup();
    [[nodiscard]] std::string creator_props_markup();
    [[nodiscard]] std::array<double, 4> creator_world_bounds() const;
    void creator_project(double x, double z, double& left, double& top) const;
    void creator_unproject(double left, double top, double& x, double& z) const;
    bool creator_pointer(Rml::Event& event, double& x, double& z) const;
    void layout_creator_map();
    void draw_creator_detailed(const av::D3D11Renderer& renderer);
    bool handle_creator_detailed_event(Rml::Event& event);
    void position_creator_hunter_line();
    [[nodiscard]] double creator_x() const;
    [[nodiscard]] double creator_z() const;

    bool has_asset(std::string_view virtual_path) const;
    bool matches(const Drill&) const;
    void ensure_selection_matches();
    std::string cover(const std::string& id) const;
    std::string t(std::string_view text) const;
    std::string tr(std::string_view text) const;

    Menus& menus_;
    av::RmlContext ui_;
    Rml::ElementDocument* document_{};
    Screen screen_{Screen::playing};
    MenuAction action_{MenuAction::none};
    bool update_{true};
    bool update_duel_panel_{true};
    std::array<std::string, 4> duel_panel_markup_;
    int drill_columns_{4};
    std::string error_;
    std::string room_status_;
    std::filesystem::path data_;

    // S13 Training lobby state
    LobbyPlaylistsHook lobby_playlists_;
    std::vector<av::sim::Playlist> playlists_;
    std::vector<av::sim::DrillHistory::RunSummary> playlist_drill_runs_;
    nlohmann::json playlist_runs_ = nlohmann::json::array();
    std::string playlist_selected_;
    std::string playlist_run_id_;
    std::string playlist_pick_map_;
    bool playlist_editing_{};
    bool playlist_picking_{};
    bool playlist_delete_pending_{};
    int playlist_drag_index_{-1};
    bool playlist_running_{};
    bool playlist_paused_{};
    bool playlist_recorded_{};
    bool playlist_summary_{};
    bool playlist_auto_{};
    bool playlist_card_hidden_{};
    std::optional<double> playlist_prior_best_;
    std::vector<av::sim::PlaylistItem> playlist_queue_;
    std::vector<std::vector<std::optional<double>>> playlist_scores_;
    std::size_t playlist_index_{};
    int playlist_round_{};
    std::chrono::steady_clock::time_point playlist_started_;
    std::chrono::steady_clock::time_point playlist_deadline_;
    av::sim::LobbyPicks lobby_picks_;
    av::sim::HoursPlayed lobby_hours_;
    av::sim::DrillTweaksMap lobby_tweaks_;
    av::sim::AimRushMap lobby_aim_rush_;
    av::sim::DrillLoadoutMap lobby_loadouts_;
    av::sim::EnemyRankMap lobby_ranks_;
    std::string lobby_menu_;        // "", "map", "sort", "gun"
    std::string lobby_search_;
    std::string lobby_hovered_map_;
    bool lobby_full_map_{};
    bool lobby_stats_open_{};
    bool lobby_duels_open_{};
    bool lobby_renaming_{};
    bool lobby_state_loaded_{};
    bool lobby_picker_on_show_{};
    bool lobby_update_runs_cache_{true};
    std::vector<av::sim::LobbyDrillEntry> lobby_entries_;
    std::map<std::string, av::sim::LobbyDrillEntry> lobby_by_code_;
    std::vector<av::sim::LobbyDrillGroup> lobby_groups_;
    std::unordered_map<std::string, av::sim::DrillFile> lobby_scene_cache_;
    std::vector<av::sim::DrillHistory::RunSummary> lobby_capture_runs_;

    I18nCatalog i18n_;
    CollectionCatalog catalog_;
    double fov_{103.0};
    bool reflex_available_{true};

    // Sensitivity tools & numeric inline-edit state
    std::string num_edit_field_;
    bool tracer_controls_open_{};
    bool suppress_blur_commit_{};
    double sens_other_value_{1.2};
    std::string sens_other_game_{"cs2"};
    std::string sens_status_;
    std::string sens_edit_target_;

    // Crosshair editor state
    std::string xh_scope_{"primary"};
    int xh_bg_{};
    bool xh_err_preview_{};

    // VALORANT import preview/backup/undo state
    std::optional<ImportPreview> import_preview_;
    std::vector<ValorantAccountFiles> detected_accounts_;
    bool accounts_scanned_{};
    std::string import_status_;
    bool import_status_bad_{};

    // Collection & Agent Picker state
    std::string collection_tab_{"vandal"};
    std::string collection_preview_id_;
    int agent_focus_{};

    // Creator state. The draft is the upstream drill object (schema from
    // app/studio/drill.js); the map is the packed minimap for game maps.
    av::sim::StudioDrill creator_;
    CreatorMap creator_map_;
    std::string creator_status_;
    bool creator_loaded_{};
    bool creator_export_ok_{};
    bool creator_detailed_{};
    std::shared_ptr<CreatorDetailed> creator_detail_scene_;
    av::sim::StudioLevels creator_detail_levels_;
    std::string creator_detail_place_;
    std::array<double, 3> creator_orbit_target_{};
    double creator_orbit_yaw_{}, creator_orbit_pitch_{0.6981317008}, creator_orbit_distance_{26};
    double creator_drag_x_{}, creator_drag_y_{};
    double creator_camera_travel_{};
    int creator_camera_drag_{-1};
    unsigned creator_fly_keys_{};
    std::chrono::steady_clock::time_point creator_fly_last_{};
    std::string creator_place_loaded_;
    int creator_selected_{-1};
    bool creator_hunter_dragging_{};
    av::sim::ScenePoint2 creator_hunter_drag_from_{};
    std::array<av::sim::ScenePoint, 2> creator_hunter_drag_line_{};
    double creator_cursor_x_{0.0}, creator_cursor_y_{0.0};
    bool creator_cursor_top_{};
    double creator_cursor_z_{-2.0};
    CreatorMap duel_map_;
    nlohmann::json duel_drafts_, duel_approved_;
    std::string duel_map_id_;
    std::size_t duel_selected_{};
    bool duel_defender_{};
    std::string buy_menu_weapon_;
};

}
