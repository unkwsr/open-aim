#pragma once

#include "av/render/static_map.hpp"
#include "naru_kami_fx.hpp"
#include "../vfx/descriptor.hpp"
#include "av/core/skin_state.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <string_view>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace av {

struct ViewmodelInput {
    unsigned anisotropy{1};
    bool valorant_lighting{false};
    ViewmodelLighting map_lighting{};
    float seconds{};
    float moving{};
    float ads{};
    float fire_seconds{-1};
    unsigned melee_combo{};
    bool melee_heavy{};
    bool melee_kunai{};
    bool holoflare_alien{};       // visual grip at the interpolated frame
    bool holoflare_event_alien{}; // grip at the start of the active montage
    bool melee_transform{};
    bool melee_from_kunai{};
    bool melee_form_now{}; // knife-forms-v1: the knife is in its other shape (melee_kunai: the shape the move began in)
    float fire_burst_span{}; // Time between the first and latest shot in the burst.
    float fire_interval_seconds{};
    unsigned fire_burst_index{};
    bool fire_heavy{};
    float reload_seconds{-1};
    bool reload_done{}; // reload-tail-v1: the gun is ready again, only the rest of the clip still plays
    float equip_seconds{-1};
    bool tourdeforce_initial_equip{}; // actual new acquisition; never ordinary slot reselect
    float inspect_seconds{-1};
    unsigned eliminations{};
    float elimination_seconds{-1};
    // Skin state inputs (av/core/skin_state.hpp, docs/SKINS_VFX.md "Skin state and finishers").
    std::uint64_t total_kills{};
    int ammo{-1};
    int magazine_size{-1};
    std::uint32_t round_seed{};
    // Seconds since this round's kill finisher started (-1: none) and a count that changes when a
    // new finisher starts (frame_loop plays the finisher sound once per change).
    float finisher_seconds{-1};
    unsigned finisher_event{};
    bool left_handed{};
    float fov_horizontal{70};
    float aim_yaw{};
    float aim_pitch{};
    // Secondary aim spring (softer than the primary in upstream's tuning table).
    float aim_yaw2{};
    float aim_pitch2{};
    float forward_speed{};
    float right_speed{};
    float vertical_speed{};
    // Absolute camera yaw / pitch in radians (OkAdunfX.js cameraYaw / cameraPitch = player.yaw /
    // pitch), read by the Holo Meridian strap (vandal-runtime.mjs createVandalStrap).
    float camera_yaw{};
    float camera_pitch{};
    bool grounded{true};
    float crouch_alpha{};
    float land_speed{};
    float recoil_yaw{};
    float recoil_pitch{};
    float firing_error{};
    // ads-recoil-v1 (graph-runtime.mjs advance): camera recoil (deg, yaw sign as recoil_yaw), view
    // pitch (deg), tan(worldFov/2)/tan(defaultFov/2) and the shot's recovery seconds.
    float cam_recoil_yaw{};
    float cam_recoil_pitch{};
    float view_pitch{};
    float world_fov_ratio{1};
    float fire_recovery_seconds{};
    float run_speed{5.4f};
    bool zoomable{true};
    bool is_melee{};
    bool native_graph_frame{}; // Live controller input is available if the model has a graph.
    std::int64_t fire_tick{-1};
    std::int64_t melee_inspect_tick{-1}; // Identifies a new inspect even between interpolated frames.
    // Capture aid: advances the locomotion state before the first frame so a screenshot shows the
    // settled walk, run or jump pose instead of a transition at weight zero.
    float warmup_seconds{};
    // -1 = untinted arms, 0..7 = Glitched (Vulcan) 1P team tint index.
    int team_tint{-1};
    // A/B switch for 1P arms team tinting.
    bool tint_enabled{true};
    // A/B switch for KAY/O 1P arms model in Duels.
    bool kayo_arms_enabled{true};
    // Weapon glow (glow.hpp): -1 leaves the frame as before this setting existed (no extra bloom,
    // a skin's own vfx.json bloom as authored), 0 off, 1 low, 2 medium, 3 high.
    int glow_level{-1};
    // agent-kits-v1: hide gun while Reyna/Iso/Raze ability hands are busy.
    bool hidden{false};
    bool streaming_arms{}; // Neutral hands while a different gun is still being prepared.
    // agent-kits-v1: 1P ability arm clips (reyna-kit, iso-kit, raze-kit).
    std::string ability_kit;
    std::string ability_clip;
    float ability_clip_time{0.f};
    float ability_clip_weight{0.f};
    // Hush: the hands are casting, so the gun is away even when her kit is not on this PC.
    bool hidden_without_kit{false};
    // Effects at her hands while a kit clip plays: content/finishers/<name>.pack, seconds since it began.
    struct AbilityEffect {
        std::string name;
        float seconds{};
    };
    std::vector<AbilityEffect> ability_effects;
    // agent-arms-v1: 1P arms of the round's agent ("jett-player-arms", "reyna-player-arms", ...).
    // Empty = the weapon pack's own arms.
    std::string player_arms;
    // Gun buddy (charm) id on the Gun_Buddy socket ("radiant", "immortal"); empty or "none" = no
    // buddy. Loaded from content/buddies/<id>.pack. port: aim-viewmodel/gun-buddy.mjs @ead0996
    std::string gun_buddy;
    // muzzle-port-v1 (aimval 43c1487): openVaim muzzle particles.
    float muzzle_spread{};
    float muzzle_firing_error{};
    std::optional<bool> muzzle_zoomed;
    MapCamera world_camera{};
    // The light where the player stands, for parts with their game's own shader: hue (brightness 1) and how bright the
    // place is. Below 0: the light all guns get. A test, AIMVAL_GUN_PLACE=1 with --shot fills it.
    bool without_effects{}; // checks: the gun alone, to tell its effects from it
    std::array<float, 4> spot_light{1, 1, 1, -1};
    bool fixed_fire_pose{false};
    // jett-ult-v1: Blade Storm throw state from AbilityView.
    int bladestorm_knives{5};
    int bladestorm_throw_index{1};
    bool bladestorm_burst{false};
    bool bladestorm_quick{};
    float bladestorm_return{-1.f};
    // Vertical projection scale used for the HUD this frame. Zero keeps mesh-only alignment.
    float ads_hud_projection{};
    // collection-large-v1: Collection stills (--studio). Draws the gun only, no arms or muzzle
    // flash. Its own axes are squared to the camera (barrel to -x, top to +y), then `studio_view`
    // and `studio_projection` (column-major, view space in metres) place and project it.
    bool studio{};
    std::array<float, 16> studio_view{};
    std::array<float, 16> studio_projection{};
    bool empty_reload{};
    bool reload_per_round{};
    float reload_duration_seconds{-1.f};
};

// The skin state inputs one viewmodel frame carries.
[[nodiscard]] inline skin_state::Inputs skin_state_inputs(const ViewmodelInput& input) noexcept
{
    skin_state::Inputs in;
    in.round_kills = input.eliminations;
    in.total_kills = input.total_kills;
    in.ammo = input.ammo;
    in.magazine_size = input.magazine_size;
    in.ads = input.ads;
    in.fire_seconds = input.fire_seconds;
    in.reload_seconds = input.reload_seconds;
    in.equip_seconds = input.equip_seconds;
    in.inspect_seconds = input.inspect_seconds;
    in.since_kill = input.eliminations ? input.elimination_seconds : -1.f;
    in.seed = input.round_seed;
    in.time = input.seconds;
    in.finisher_seconds = input.finisher_seconds;
    return in;
}

class Viewmodel {
public:
    Viewmodel(ID3D11Device* device, const std::filesystem::path& pack,
              const std::filesystem::path& root, std::string_view id);
    ~Viewmodel();
    [[nodiscard]] std::uint64_t estimated_cache_bytes() const noexcept;
    [[nodiscard]] bool shows_player_arms(std::string_view expected) const noexcept;
    void prepare(ID3D11RenderTargetView* target, unsigned width, unsigned height);

    void prepare(const ViewmodelInput& input);
    // first-use-warm-v1: load the agent arms and ability hand kit at round start, not at the
    // first frame that shows them (melee switch, first ability).
    void preload_agent(std::string_view player_arms, std::string_view ability_kit);
    [[nodiscard]] std::optional<std::array<float, 3>> muzzle_view_position() const;
    // The routed Collection sight, if this skin has one (av/core/sight.hpp).
    struct SightInfo {
        std::string device;
        std::string socket;
        unsigned vertices{};
        bool open{};
        bool visible{};
    };
    [[nodiscard]] std::optional<SightInfo> sight_info() const;
    // ads-crosshair-follow-v1: adsReticleQ forward direction in view space (-z ahead).
    [[nodiscard]] std::optional<std::array<float, 3>> ads_reticle_direction() const;
    [[nodiscard]] std::optional<std::array<float, 3>> knife_marker_view_position(unsigned index) const;
    [[nodiscard]] std::optional<std::array<float, 3>> arm_bone_in_gun_space(std::string_view name) const;
    [[nodiscard]] const NaruKamiSnapshot* naru_fx_snapshot() const;
    // The skin's own bullet tracer (docs/SKINS_VFX.md), when it has one.
    [[nodiscard]] const std::optional<vfx::TracerColor>& tracer_color() const;
    // The skin's state rules (null without any) and kill finisher (null without one, or when the
    // chosen skin level does not have the finisher yet).
    [[nodiscard]] std::shared_ptr<const skin_state::Program> skin_state_program() const;
    // How often the skin's charge broke at a shot (skin_state::Meter::Crack).
    [[nodiscard]] unsigned skin_cracks() const;
    [[nodiscard]] const skin_state::Finisher* finisher() const;
    // reload-tail-v1: whether the reload clip still has something to show at this age once the gun is ready.
    [[nodiscard]] bool reload_tail(float seconds) const;
    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              unsigned width, unsigned height, const ViewmodelInput& input);

private:
    struct Impl;
    // knife-forms-v1: the pack that shows this frame, and whether the inspect in the input belongs to it.
    [[nodiscard]] std::pair<Impl*, bool> form(const ViewmodelInput& input) const;
    std::unique_ptr<Impl> impl_;
    std::unique_ptr<Impl> other_; // the knife's other shape
    Impl* shown_{};
};

}
