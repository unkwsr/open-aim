#pragma once

// What one frame of the in-game HUD shows, without any D3D, so the drawing headers (round_hud.hpp)
// and tests can use it anywhere. Moved out of ingame_hud.hpp unchanged.

#include "player_settings.hpp"
#include "shot_error_graph.hpp"
#include "ability_screen_fx.hpp"
#include "angle_aids.hpp"
#include "buy_menu.hpp"
#include "kill_feed.hpp"

#include "av/sim/abilities.hpp"
#include "av/sim/drill_round.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

struct MinimapMarker {
    float x{};
    float z{};
    bool enemy{true};
    int order{}; // 1-based kill order from RouteSession; 0 when unset.
};

struct MinimapPulse {
    float x{};
    float z{};
    float radius_meters{0.f};
    float age_seconds{0.f};
    bool enemy{false};
};

struct AbilitySlotHud {
    int charges{};
    int max_charges{1};
    bool available{};
    bool active{};
    bool primed{};
    std::string key{"C"};
    // web-hud-v1: ring fill, 0..1 (web .al-jett-ring / .nh-ring --p: the Tailwind / High Gear
    // equip progress). < 0 draws no ring; nothing fills it yet (see TEAM.md Requests).
    float progress{-1.f};
    bool progress_warn{}; // ring drawn #ffb35c instead of #d6ecff (Tailwind's last 3 s)
    bool locked{}; // iso-duel-no-abilities-v1: cannot be cast now; drawn dimmed, no lit pips
};

enum class HudPortraitKind : std::uint8_t { none, jett, neon, chamber, kayo, bot, reyna, iso, raze, cypher, hush, smonk };

struct HudPortrait {
    HudPortraitKind kind{HudPortraitKind::none};
    bool alive{true};
};

[[nodiscard]] constexpr HudPortraitKind portrait_for_agent(av::sim::AgentId agent) noexcept
{
    switch (agent) {
    case av::sim::AgentId::jett: return HudPortraitKind::jett;
    case av::sim::AgentId::neon: return HudPortraitKind::neon;
    case av::sim::AgentId::chamber: return HudPortraitKind::chamber;
    case av::sim::AgentId::reyna: return HudPortraitKind::reyna;
    case av::sim::AgentId::iso: return HudPortraitKind::iso;
    case av::sim::AgentId::raze: return HudPortraitKind::raze;
    case av::sim::AgentId::cypher: return HudPortraitKind::cypher;
    case av::sim::AgentId::hush: return HudPortraitKind::hush;
    case av::sim::AgentId::smonk: return HudPortraitKind::smonk;
    case av::sim::AgentId::none: return HudPortraitKind::none;
    }
    return HudPortraitKind::none;
}

[[nodiscard]] constexpr int drill_enemy_portrait_count(
    int alive_bots, bool has_bots, bool unlimited_spawns, bool any_target_remains) noexcept
{
    if (!any_target_remains) {
        return 0;
    }
    if (!has_bots || unlimited_spawns) {
        return 5;
    }
    return std::clamp(alive_bots, 0, 5);
}

// alive-strip-v1 (21 Dec 2026): who is still standing, under the timer. No enemy health: VALORANT hides it too.
struct SideFace {
    std::string agent; // face picture; empty = plain bot
    bool alive{true};
};
struct SideFaces {
    std::vector<SideFace> shown;
    int more{}; // standing, but without a place in the strip
};
inline constexpr std::size_t side_faces_max = 5;
// Up to five keep their places when one falls. With more, the standing ones take the places.
[[nodiscard]] inline SideFaces pick_side_faces(std::vector<SideFace> all)
{
    SideFaces out;
    if (all.size() > side_faces_max) std::ranges::stable_partition(all, &SideFace::alive);
    const auto standing = std::ranges::count_if(all, &SideFace::alive);
    out.more = std::max(0, static_cast<int>(standing) - static_cast<int>(side_faces_max));
    if (all.size() > side_faces_max) all.resize(side_faces_max);
    out.shown = std::move(all);
    return out;
}

struct WeaponSlotHud {
    std::string weapon_id;
    std::string display_name;
    std::string skin_name;
    std::string keybind;
    bool equipped{};
};

struct WaveHudText {
    std::string label, value, sub;
};
[[nodiscard]] WaveHudText wave_hud_text(const av::sim::DrillWaves& waves);
struct AbilityBarLayout {
    float row_left;
    float pitch;
    float slot;
    float icon_size;
    float charge_width;
    float charge_height;
    float icon_cy;
    float charge_top;
    float key_cy;
    float pip_cy;

    [[nodiscard]] constexpr float slot_cx(int index) const noexcept
    {
        return row_left + (static_cast<float>(index) + .5f) * pitch;
    }
};

[[nodiscard]] constexpr AbilityBarLayout ability_bar_layout(
    unsigned width, unsigned height, bool legacy = false) noexcept
{
    const float bottom = static_cast<float>(height);
    const float scale = bottom / 1080.f;
    const float pitch = (legacy ? 108.f : 113.f) * scale;
    return {static_cast<float>(width) * .5f - 2.f * pitch,
            pitch, (legacy ? 108.f : 93.f) * scale, 45.f * scale, 96.f * scale, 20.f * scale,
            bottom - (legacy ? 111.f : 62.f) * scale,
            bottom - (legacy ? 86.f : 38.f) * scale,
            bottom - (legacy ? 49.f : 14.f) * scale,
            bottom - (legacy ? 64.f : 28.f) * scale};
}

// replay-controls-v1 (16 Dec 2026): Watch bar (banner, timeline, kill marks, key hints).
struct ReplayHud {
    std::string name;
    float seconds{};
    float duration{};
    float speed{1.f};
    bool paused{};
    std::vector<float> kills; // seconds
    // Cursor control: what the cursor is over (ReplayBarLayout part) and, while dragging on the
    // timeline, the time it points at.
    int hover{-1};
    std::optional<float> scrub;
};

// replay-controls-v1: the Watch bar's layout in HUD pixels, shared by the drawing and the click test.
struct ReplayBarLayout {
    static constexpr std::array<float, 5> speeds{.25f, .5f, 1.f, 2.f, 4.f};
    enum Part : int { none = -1, play = 0, speed0 = 1, timeline = 6 };
    float panel[4]{};       // x0, y0, x1, y1
    float play_box[4]{};
    float speed_box[5][4]{};
    float line_x0{}, line_x1{}, line_y{};
    float top_y{}, keys_y{};
    [[nodiscard]] static ReplayBarLayout at(float W, float H)
    {
        ReplayBarLayout l;
        const float w = std::min(760.f, W - 160.f), x = std::floor((W - w) * .5f), y = std::floor(H - 170.f);
        l.panel[0] = x - 16.f; l.panel[1] = y - 46.f; l.panel[2] = x + w + 16.f; l.panel[3] = y + 40.f;
        l.top_y = y - 38.f;
        l.keys_y = y + 20.f;
        l.play_box[0] = x; l.play_box[1] = y - 12.f; l.play_box[2] = x + 30.f; l.play_box[3] = y + 12.f;
        for (int i = 0; i < 5; ++i) {
            const float cx = x + w - (5 - i) * 46.f + 4.f;
            l.speed_box[i][0] = cx; l.speed_box[i][1] = l.top_y - 2.f; l.speed_box[i][2] = cx + 42.f; l.speed_box[i][3] = l.top_y + 20.f;
        }
        l.line_x0 = x + 44.f; l.line_x1 = x + w - 110.f; l.line_y = y;
        return l;
    }
    [[nodiscard]] int hit(float px, float py) const
    {
        const auto in = [&](const float* b) { return px >= b[0] && px <= b[2] && py >= b[1] && py <= b[3]; };
        if (in(play_box)) return play;
        for (int i = 0; i < 5; ++i) if (in(speed_box[i])) return speed0 + i;
        if (px >= line_x0 - 6.f && px <= line_x1 + 6.f && std::abs(py - line_y) <= 12.f) return timeline;
        return none;
    }
    [[nodiscard]] float time_at(float px, float duration) const
    {
        return duration * std::clamp((px - line_x0) / std::max(1.f, line_x1 - line_x0), 0.f, 1.f);
    }
};

struct IngameHudData {
    bool active{};
    bool dead{};
    ShotGraphMode shot_graph_mode{};
    ShotErrorGraph shot_errors;
    BotOrderHud bot_order;
    unsigned order_total{}, order_done{};
    std::optional<HeightTick> height_tick;
    std::optional<std::array<float, 2>> guide_ndc;
    float guide_alpha{};
    std::string map_id;
    float player_x{};
    float player_z{};
    float player_yaw{};
    std::vector<MinimapMarker> markers;
    std::vector<MinimapPulse> pulses;

    enum class ArmorType { none, light, heavy };

    std::optional<int> health;
    std::optional<int> armor;
    ArmorType armor_type{ArmorType::none};
    int magazine{};
    int reserve{};
    bool is_melee{};
    // hud-parity-v1 (web AmmoReadout / VitalsReadout).
    int magazine_size{};          // 0 = unknown; low-ammo colour then falls back to <= 5.
    float reload_progress{-1.f};  // 0..1 while reloading, < 0 otherwise.
    std::optional<float> damage_arc_yaw; // Radians, 0 = ahead, + = right; frozen at the hit.
    float damage_arc_opacity{};

    // web-hud-v1: the web round's HUD (team/web-hud-css.txt). Filled in frame_loop.cpp.
    struct WebMinimap {
        int size{190};       // al-display-settings-v1 minimapSize (140..320 CSS px)
        double zoom{1.5};    // minimapZoom (1..5)
        bool rotates{false}; // minimapRotates
        bool centered{true}; // minimapCentered
        bool vision_cones{true}; // minimapVisionCones
        bool region_names{true}; // minimapRegionNames
    };
    struct WebChips {        // HudScoreboard: Score / Time / Hit rate, or tracking chips.
        bool tracking{};
        long long score{};
        std::uint64_t hits{}, shots{};
        int coverage{}, smoothness{};
    };
    WebMinimap web_minimap;
    std::optional<WebChips> web_chips; // Drills only.
    bool threat{true};   // Web shows health/armour only when a bot can shoot (Bs).
    bool hit_flash{};    // HP turns red for 0.18 s after a hit (is-hit).
    bool blinded{};      // Flashed: the web hides the minimap (OkAdunfX.js blinded prop).

    double timer_seconds{};
    std::optional<av::sim::DrillWaves> waves;
    // iso-duel-hud-native-v1 (port: app/site/local/iso-duel-hud.mjs): the Kill Contract duel's
    // countdown, session score and result banner; replaces the wave chip on that card.
    struct IsoDuelHud {
        std::string label;   // "COVERS DROP", "DUEL" or "" once the duel has a result
        std::string clock;
        std::string score;
        std::string banner;  // "", "win", "loss" or "timeout"
        std::string title;
        std::string sub;
    };
    std::optional<IsoDuelHud> iso_duel;
    int left_score{};
    int right_score{};
    bool show_scores{};
    std::vector<HudPortrait> ally_portraits;
    std::vector<HudPortrait> enemy_portraits;
    SideFaces my_side, their_side; // alive-strip-v1: empty when the drill has no fixed set of bots

    av::sim::AgentId agent{av::sim::AgentId::none};
    bool abilities_enabled{};
    std::array<AbilitySlotHud, 4> abilities;
    // agent-kits-v1: Reyna HUD state (reyna-hud.mjs).
    int reyna_orbs{};
    float reyna_soonest_orb{};
    float reyna_dismiss_seconds{};
    double reyna_overheal{};
    // agent-kits-v1: Iso Double Tap HUD state (iso-hud.mjs).
    float iso_focus_seconds{};
    float iso_focus_total{12.f};
    bool iso_shield{};
    int iso_orbs{};
    // agent-kits-v1: Raze Blast Pack / Showstopper HUD state.
    float raze_ult_seconds{};
    bool raze_satchel_active{};
    float cypher_cam_cooldown{};
    bool cypher_cam_possessed{};
    float cypher_dart_cooldown{};
    float hush_ult_seconds{}; // hush-kit-v1: Suspension stays in hand this long

    // screen-fx-v1 (brief 7): 2D ability screen effects, drawn under the HUD.
    AbilityScreenFxInput screen_fx;

    // Top to bottom: melee, secondary, primary (empty slots omitted).
    std::vector<WeaponSlotHud> weapons;
    double hud_time_seconds{};
    double last_slot_change_seconds{-10.0};

    std::optional<BuyMenuHud> buy_menu; // buy-menu-v1: drawn over everything when set.

    // web-hud-v1: the arena hint under the minimap, ".al-arena-tag" (theme): e.g.
    // "N change agent · B buy menu". Empty draws nothing.
    std::string arena_tag;
    // player-ropes-v1: web RopeHint ("Press F to grab the rope"). Empty draws nothing.
    std::string rope_hint;
    std::optional<ReplayHud> replay;
    std::vector<kill_feed::Entry> kill_feed; // kill-feed-v1: oldest first
};

} // namespace aimval
