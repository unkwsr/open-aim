#pragma once

#include "player_settings.hpp"
#include "shot_error_graph.hpp"
#include "ability_screen_fx.hpp"
#include "angle_aids.hpp"

#include "av/core/file_layers.hpp"
#include "av/sim/abilities.hpp"
#include "av/sim/drill_round.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <d3d11.h>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>

struct ImGuiContext;
struct ImFont;
struct ImDrawList;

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

enum class HudPortraitKind : std::uint8_t { none, jett, neon, chamber, kayo, bot, reyna, iso, raze, cypher, smonk };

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
// raze-ult-hud-native-v1 (port: app/site/aim-audio/raze-intercept.mjs observe): the COUNTER RAZE ULT
// prompt or result, and the session score under it.
struct RazeInterceptHudText {
    std::string title, sub;
    bool win{};
};
[[nodiscard]] RazeInterceptHudText raze_intercept_hud_text(const av::sim::DrillRazeIntercept& raze);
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

// buy-menu-v1: the web BuyMenu (OkAdunfX.js sx, 1116x677 stage) with the esports shop look
// (original/app/theme-esports.css buy-menu-v1). Stage px = CSS px, scaled to fit the window.
struct BuyMenuHud {
    std::string weapon;        // Gun in use ("In use" chip).
    std::string armor;         // light / heavy / regen, empty for none ("Equipped" chip).
    std::string original_gun;  // The drill's own gun ("Default" chip).
    std::string original_armor;
    std::string hovered;       // Tile under the cursor; the details panel shows it.
    std::string key_label{"B"};
    std::string notice;        // Red footer line (a refused buy).
};

struct BuyMenuTile {
    std::string_view id;
    bool gear{};
    float x{}, y{}, w{}, h{}; // Stage px.
};

struct BuyMenuStage {
    float left{}, top{}, scale{1.f}; // Screen px of the stage's top-left corner and its scale.
};

[[nodiscard]] const std::vector<BuyMenuTile>& buy_menu_tiles();
[[nodiscard]] BuyMenuStage buy_menu_stage(unsigned width, unsigned height);
// Tile id under a client-area point, empty when none.
[[nodiscard]] std::string_view buy_menu_hit(unsigned width, unsigned height, float x, float y);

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
    std::optional<RazeInterceptHudText> raze_intercept; // Replaces the wave chip on that card.
    int left_score{};
    int right_score{};
    bool show_scores{};
    std::vector<HudPortrait> ally_portraits;
    std::vector<HudPortrait> enemy_portraits;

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
    float hush_ult_seconds{}; // Suspension stays in hand this long
    bool raze_satchel_active{};
    float cypher_cam_cooldown{};
    bool cypher_cam_possessed{};
    float cypher_dart_cooldown{};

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
};

// In-game HUD: top-left rotating minimap (from content/maps/<id>.pack), top-center
// timer and score wings, and bottom-center health, ability bar and ammo readout.
class IngameHud {
public:
    IngameHud(ID3D11Device*, const std::filesystem::path& root);
    ~IngameHud();
    IngameHud(const IngameHud&) = delete;
    IngameHud& operator=(const IngameHud&) = delete;

    void set_map(std::string_view map_id);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
              const IngameHudData&);

private:
    struct Sprite {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        unsigned width{}, height{};
    };
    struct SpriteConstants {
        std::array<float, 4> rect{};
        std::array<float, 4> tint{};
        std::array<float, 4> xform{}; // x = cos(angle), y = sin(angle)
    };
    struct MinimapConstants {
        std::array<float, 4> rect{};      // center x, center y, half w, half h (NDC)
        std::array<float, 4> player_uv{}; // u0, v0, cos(yaw), sin(yaw)
        std::array<float, 4> scale_uv{};  // radius_m * scaleU, radius_m * scaleV, 0, 0
    };

    void load_sprites();
    bool load_sprite(const std::filesystem::path& file, Sprite& out);
    void draw_sprite(ID3D11DeviceContext*, const Sprite&, std::array<float, 4> rect_px,
                     unsigned screen_w, unsigned screen_h, std::array<float, 4> tint,
                     float angle_rad = 0.f, bool flip_x = false);
    void draw_minimap(ID3D11DeviceContext*, unsigned width, unsigned height,
                      const IngameHudData&, float scale);
    // web-hud-v1: the web round's HUD layout (default). AIMVAL_HUD_STYLE=valorant keeps the old one.
    void draw_web(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
                  const IngameHudData&);
    void draw_web_minimap_image(ID3D11DeviceContext*, unsigned width, unsigned height,
                                const IngameHudData&, float left, float top, float size);

    ImFont* font_web_{};
    // buy-menu-v1
    struct BuyStats {
        std::string name;
        double rate{}, reload{}, run{};
        int magazine{}, pellets{1};
        std::vector<std::array<double, 5>> ranges; // start, end, head, body, legs
    };
    struct BuyArmor {
        double points{}, absorb{}, pool{};
    };
    void load_buy_data();
    void draw_buy_menu(ImDrawList*, float width, float height, const BuyMenuHud&);
    std::unordered_map<std::string, BuyStats> buy_stats_;
    std::unordered_map<std::string, BuyArmor> buy_armor_;

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    std::filesystem::path root_;
    av::FileLayers layers_;

    ImGuiContext* imgui_{};
    ImFont* font_big_{};
    ImFont* font_med_{};
    ImFont* font_small_{};

    Microsoft::WRL::ComPtr<ID3D11VertexShader> sprite_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> sprite_ps_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> minimap_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> minimap_ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> sprite_cb_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> minimap_cb_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> minimap_sampler_;

    Sprite ammo_icon_;
    Sprite player_arrow_;
    Sprite minimap_backing_;
    Sprite bottom_outline_;
    Sprite bottom_separator_;
    Sprite charge_ornament_;
    Sprite top_ornament_;
    Sprite top_endpoint_;
    Sprite score_backing_;
    Sprite timer_center_;
    Sprite armor_shield_outline_;
    Sprite armor_shield_fill_;
    Sprite healthbar_;
    Sprite armor_icon_;
    // Indexed by HudPortraitKind: 0=jett, 1=neon, 2=chamber, 3=kayo, 4=bot, 5=reyna, 6=iso, 7=raze, 8=cypher.
    std::array<Sprite, 10> portraits_;
    // web-hud-v1 minimap face (OkAdunfX.js aimFace()): 0=jett-head.png, 1..6 = faces/<agent>.png.
    std::array<Sprite, 8> minimap_faces_;
    Sprite weapon_ornament_;
    std::unordered_map<std::string, Sprite> weapon_icons_;
    // charge_segs_[count - 1][idx] for count in 1..4.
    std::array<std::array<Sprite, 4>, 4> charge_segs_;
    // Indexed by [agent: 0=jett, 1=neon, 2=chamber, 3=reyna, 4=iso, 5=raze, 6=cypher][slot: 0=C, 1=Q, 2=E, 3=X].
    std::array<std::array<Sprite, 4>, 8> ability_icons_;

    std::string loaded_map_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> map_srv_;
    double scale_u_{1.0}, offset_u_{0.0}, scale_v_{1.0}, offset_v_{0.0};
    bool has_map_{};
};

} // namespace aimval
