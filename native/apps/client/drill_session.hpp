#pragma once

#include "client.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/self_body.hpp"
#include "av/core/tour_de_force_presentation.hpp"
#include "av/core/hit_animation.hpp"
#include "drill_audio.hpp"
#include "av/core/reload_tail.hpp"
#include "av/core/skin_state.hpp"
#include "av/input/raw_input.hpp"
#include "loadout_rules.hpp"
#include "av/sim/drill_history.hpp"
#include "av/sim/lobby_data.hpp"
#include "av/sim/route_planner.hpp"
#include "combat_report.hpp"
#include "crosshair.hpp"
#include "ingame_hud.hpp"
#include "viewmodel/procedural.hpp"

#include <unordered_map>
#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <random>

namespace aimval {

[[nodiscard]] inline std::string_view player_look(av::sim::AgentId agent)
{
    return av::sim::agent_name(agent == av::sim::AgentId::none ? av::sim::AgentId::jett : agent);
}

struct AgentParts {
    std::string_view arms, kit;
};

[[nodiscard]] constexpr AgentParts agent_parts(av::sim::AgentId agent)
{
    using av::sim::AgentId;
    switch (agent) {
    case AgentId::jett: return {"jett-player-arms", "jett-kit"};
    case AgentId::neon: return {"neon-player-arms", "neon-kit"};
    case AgentId::chamber: return {"chamber-player-arms", ""};
    case AgentId::reyna: return {"reyna-player-arms", "reyna-kit"};
    case AgentId::iso: return {"iso-player-arms", "iso-kit"};
    case AgentId::raze: return {"raze-player-arms", "raze-kit"};
    case AgentId::cypher: return {"cypher-player-arms", "cypher-kit"};
    case AgentId::smonk: return {"smonk-player-arms", ""};
    case AgentId::hush: return {"hush-player-arms", "hush-kit"};
    default: return {"jett-player-arms", ""};
    }
}

// bot-render-pose-v1 (port of aimval ff76063): pose of a drill bot at render time between its last
// two ticks, like the camera. A jump over `teleport_m` is a respawn and keeps the current pose.
[[nodiscard]] av::sim::DrillBodies::Pose interpolate_bot_pose(
    const av::sim::DrillBodies::Pose& previous, const av::sim::DrillBodies::Pose& current,
    double alpha, double teleport_m = 1.5);

struct DrillSkin {
    std::filesystem::path pack;
    std::string id;
    int level{}; // skin-levels-v1: another level is another model
    bool operator==(const DrillSkin&) const = default;
};

[[nodiscard]] DrillSkin select_drill_skin(const std::filesystem::path& root,
    const std::wstring& weapon, const std::wstring& selected);

void set_viewmodel_fire(av::ViewmodelInput& view, const av::sim::WeaponState& previous,
                       const av::sim::WeaponState& current, double alpha,
                       const av::sim::WeaponDefinition& weapon);
void set_viewmodel_recoil(av::ViewmodelInput& view, const av::sim::WeaponState& previous,
                       const av::sim::WeaponState& current, double alpha,
                       const av::sim::WeaponDefinition& weapon);

enum class DrillWeaponSlot : int { primary = 0, secondary = 1, melee = 2 };

// port: app/site/local/weapon-loadout.mjs (weaponSlot) @f74986c
// port: app/site/next/js/Dc2Dm9E6.js:9 (equip keybinds and draw time descriptions) @f74986c

// port: app/site/local/weapon-loadout.mjs (weaponSlot, fromDrill, select) @f74986c
// The client loadout. Melee is an overlay slot that never replaces either gun.
class DrillLoadout {
public:
    struct Selection {
        int slot;
        std::string weapon;
        av::sim::WeaponState state;
        double readySeconds;
    };

    DrillLoadout(const av::sim::WeaponRules& weapons, const DrillLoadoutRules& rules,
                 const std::string& start, const std::string& secondary_override = {},
                 const std::string& primary_override = {});

    [[nodiscard]] int active() const { return active_; }
    [[nodiscard]] const std::string& active_weapon() const;
    [[nodiscard]] const std::string& weapon(int slot) const;
    // Collection key for the equipped skin family.
    [[nodiscard]] std::string skin_key() const;
    [[nodiscard]] std::string skin_key(int slot) const;
    // Pack id to fall back to when the Collection item has no exact pack.
    [[nodiscard]] std::string viewmodel_weapon() const;
    [[nodiscard]] std::string viewmodel_weapon(int slot) const;
    [[nodiscard]] double ready_seconds() const;
    // Store the live state in the active slot. An empty or current slot returns nothing.
    [[nodiscard]] std::optional<Selection> select(int slot, const av::sim::WeaponState& live);
    // buy-menu-v1 (port: app/site/local/weapon-loadout.mjs buy, CnrSARj_.js rB): the bought gun
    // takes its own slot (sidearm = 2, else 1) with a fresh magazine and becomes active.
    // Nothing for melee, an unknown gun, or the gun that slot already holds.
    [[nodiscard]] std::optional<Selection> buy(const std::string& weapon,
                                               const av::sim::WeaponState& live);

private:
    struct Slot {
        std::string weapon;
        av::sim::WeaponState state;
    };

    const av::sim::WeaponRules* weapons_;
    DrillLoadoutRules rules_;
    std::array<Slot, 3> slots_;
    int active_ = 0;
};

// Instance id of the one remote player agent in an online match.
inline constexpr std::uint32_t remote_agent_id = 1;

// studio-surface-native-v1: Studio block look per triangle. scale 0 draws flat color; otherwise
// the web tile pattern (CnrSARj_.js alSurfacePattern) with seam joints every `scale` m.
// simple = surfaceStyle "squares" (thin joints, no per-tile shade).
// style 1 "industrial", 2 "industrial-grid" (web aimIndustrialSurface): concrete with bevelled
// block edges, which needs the block's center, half size and yaw.
// style 3 "crates", 4 "crates-floor", 5 "crates-wall" (web studio-crate-surface.mjs).
struct BlockSurface {
    av::sim::Vec3 color{.24, .32, .39};
    av::sim::Vec3 seam{.24, .32, .39};
    float scale = 0;
    bool simple = false;
    int style = 0;
    av::sim::Vec3 center{};
    av::sim::Vec3 half{};
    double yaw = 0;
};

// studio-crates-native-v1: one Studio box for crate contact shadow (studio-crate-occlusion.mjs):
// box = center xyz, half height; axis = half x, half z, cos yaw, -sin yaw.
struct CrateOccluder {
    std::array<float, 4> box{};
    std::array<float, 4> axis{};
};

// studio-light-native-v1: the web's Studio arena lights (BiMsX6Xn.js r0, drills without a map):
// hemisphere sky light (ground black), a sun that casts block shadows, two fill lights at the
// sun's back and side, and a bounce light from below. Colors are linear, times intensity.
// Directions point toward the light.
struct StudioLight {
    av::sim::Vec3 sun_direction{0, 1, 0};
    av::sim::Vec3 sun{};
    av::sim::Vec3 sky{};
    av::sim::Vec3 fill_back_direction{0, 1, 0};
    av::sim::Vec3 fill_back{};
    av::sim::Vec3 fill_side_direction{0, 1, 0};
    av::sim::Vec3 fill_side{};
    av::sim::Vec3 bounce{};
    // studio-sky-color-v1: environment.skyColor as display color, the background when Sky
    // background is Original (web: scene.background = new Color(skyColor)).
    std::optional<av::sim::Vec3> sky_color;
};

struct DrillTracer {
    std::uint64_t id{};
    av::sim::Vec3 start, end;
    double seconds;
    std::optional<TracerLook> look;
    // Agent whose third-person muzzle the tracer starts from, 0 for none.
    std::uint32_t shooter{};
    // jett-ult-v1: Blade Storm world trail metadata.
    bool bladestorm{false};
    bool blade_burst{false};
    int knife_index{0};
    // tourdeforce-vfx-v1: Chamber Tour de Force beam tracer.
    bool tourdeforce{false};
    // tracer1p-v1: VALORANT's first-person beam (Original tracers). beam_alpha < 0 = not a beam.
    float beam_alpha{-1};
    av::sim::Vec3 beam_from{15, 3, .3}; // HDR color at birth and at the end of its life
    av::sim::Vec3 beam_to{1, 1, 1};
    double beam_half_width{.02};
    float beam_forward{};
    // contrail-v1: Operator (1), Marshal (2) and Outlaw (3) contrails, 0 for none.
    std::uint8_t contrail{};
    bool contrail_hit{};
    // bot-tracer-3p-v1: web aim-tracers/bot-3p.mjs streak alpha, < 0 = not a bot streak.
    float bot_alpha{-1};
    // Optional player beam tint in display RGB. Zero keeps the native beam.
    std::uint32_t beam_rgb{};

};

struct DrillDecal {
    av::sim::WallImpact impact;
    double seconds;
    double size;
    std::optional<std::uint32_t> prediction;
    std::optional<av::sim::Vec3> tint;
    double duration = lifetime;
    // melee-hits-v1: -1 = bullet hole; 0/1/2 = knife slash A / slash B / stab mark
    // (aim-impact/knife/*.png, drawn untinted and turned to the horizontal).
    int knife = -1;

    static constexpr double lifetime = 2.;
    [[nodiscard]] float opacity(double now) const;
};

// Upstream app/site/next/js/OkAdunfX.js:412-425 @ f74986c (headshot sprite).
struct DrillHitBurst {
    enum class Kind : std::uint8_t { hit, reyna_orb, reyna_beam, iso_orb, raze_satchel, raze_rocket, raze_boom, cloud_ball, cloud_zone, hold_dot, iso_shield };
    av::sim::Vec3 point;
    unsigned variant;
    double seconds;
    bool headshot = true;
    Kind kind = Kind::hit;
    float scale = 1.f;
};

struct DrillBloodImpact {
    std::uint64_t id{};
    av::sim::Vec3 point;
    std::optional<av::sim::Vec3> direction;
    av::sim::HitZone zone{av::sim::HitZone::head};
    double seconds{};
    // Actor the blood follows, 0 for a fixed impact.
    std::uint32_t actor{};
    // headshot-fx-v1: the 'flash' headshot look (VALORANT HeadShot without the dark mist).
    bool fx{};
};

enum class ImpactRoute {
    blood_headshot,
    blood_body,
    blood_leg,
    headshot_flipbook,
    native_burst,
};

// Upstream app/site/next/js/OkAdunfX.js:4681-4703 (valHeadshotRenderer spawn routing).
[[nodiscard]] inline constexpr ImpactRoute route_impact_effect(
    HeadshotEffect effect, av::sim::HitZone zone, bool human,
    bool blood_head_ready = true, bool blood_body_ready = true,
    bool blood_leg_ready = true, bool flipbook_ready = true) noexcept
{
    if (zone == av::sim::HitZone::head) {
        if (effect == HeadshotEffect::blood && blood_head_ready) {
            return ImpactRoute::blood_headshot;
        }
        if (flipbook_ready) {
            return ImpactRoute::headshot_flipbook;
        }
        return ImpactRoute::native_burst;
    }
    // Body and leg hits on a person always bleed, as in VALORANT; the setting only
    // picks the headshot effect.
    if (human) {
        if (zone == av::sim::HitZone::legs) {
            if (blood_leg_ready) {
                return ImpactRoute::blood_leg;
            }
        } else if (blood_body_ready) {
            return ImpactRoute::blood_body;
        }
    }
    return ImpactRoute::native_burst;
}

// One entry per kill the round recorded, for the bottom center kill banner.
// bot-ragdoll-v1: the killing hit of a bot, for its death clip (app/site/local/bot-ragdoll.mjs start).
struct DrillBotDeath {
    std::uint32_t id;
    std::string_view region; // Headshot, Legshot or Normal
    double damage;
    // skin-finishers-v1: the kill that cleared the drill (FinisherTrigger), which plays the skin's finisher.
    bool finisher{};
};

struct DrillKillEvent {
    double seconds;
    bool headshot;
    unsigned tier;
    std::string skin;
    unsigned ordinal{};
};

class DrillShotEffects {
public:
    DrillShotEffects();
    static constexpr double tracer_lifetime = .10;

    // The headshot atlas settings come from data/render/hit-fx.json.
    void configure(const nlohmann::json& headshot);
    void set_headshot_effect(HeadshotEffect effect) { headshot_effect_ = effect; }
    void set_bullet_holes(std::string_view mode, std::string_view tint, float scale, float seconds);
    void set_hit_bursts(bool enabled) { hit_bursts_ = enabled; }
    void set_tracer_settings(const TracerSettings&);
    void set_ability_vfx(const av::sim::AbilityView& av, const av::sim::AbilityState& as,
                         const av::sim::CloudburstRules& cb, std::int64_t tick, double seconds,
                         std::optional<av::sim::DrillHoldDot> hold_dot = std::nullopt,
                         std::span<const av::sim::DrillBot> bots = {},
                         std::span<const av::sim::Vec3> cc_rockets = {},
                         std::span<const std::pair<av::sim::Vec3, std::int64_t>> cc_booms = {},
                         std::span<const av::sim::Vec3> intercept_satchels = {});
    [[nodiscard]] HeadshotEffect headshot_effect() const { return headshot_effect_; }
    void clear();
    void expire(double seconds);
    void add(std::span<const av::sim::PelletResult>, av::sim::ViewAngles, double seconds,
             bool predicted = false, std::span<const av::sim::DrillBot> bots = {},
             std::string_view weapon = {}, std::string_view skin = {},
             std::uint32_t shot_id = 0, bool blade_burst = false, int blade_throw_index = 1);
    void add_remote(const av::sim::PelletResult&, double seconds, std::uint32_t shooter = 0);
    void confirm_hit(av::sim::Vec3 point, bool headshot, double seconds);
    void confirm_hit(av::sim::Vec3 point, av::sim::HitZone zone,
                     std::optional<av::sim::Vec3> direction, bool human, double seconds,
                     std::uint32_t actor = 0);
    void note_hurt(std::uint32_t actor, av::sim::HitZone zone, av::sim::Vec3 travel, double seconds);
    [[nodiscard]] av::anim::HitCue recent_hurt(std::uint32_t actor, double seconds) const;
    void damage_from(av::sim::Vec3 origin, double seconds);
    // melee-hits-v1: OkAdunfX.js spawnKnife (melee-wall-v1): light swings alternate slash A/B.
    void add_knife_mark(av::sim::Vec3 point, av::sim::Vec3 normal, bool heavy, double seconds);
    [[nodiscard]] std::optional<float> damage_angle(const av::MapCamera&, double seconds) const;
    [[nodiscard]] std::span<const DrillTracer> tracers() const { return tracers_; }
    [[nodiscard]] std::span<const DrillDecal> decals() const { return decals_; }
    [[nodiscard]] std::span<const DrillHitBurst> bursts() const { return combined_bursts_; }
    [[nodiscard]] std::span<const DrillBloodImpact> blood_impacts() const { return blood_impacts_; }
    [[nodiscard]] std::uint64_t clear_epoch() const { return clear_epoch_; }

private:
    void sync_bursts();
    bool tracer_selected(bool enemy, std::string key, std::optional<std::uint32_t> seed = {});
    void add_tracer(DrillTracer);
    void add_decal(const av::sim::WallImpact&, const av::sim::Vec3& origin, double seconds,
                   std::optional<std::uint32_t> prediction = {});
    TracerSettings tracer_settings_;
    std::unordered_map<std::string, std::uint32_t> tracer_counts_;
    std::unordered_map<std::uint32_t, std::uint32_t> bot_shot_counts_;
    // tracer1p-v1: rounds left to skip per gun, and the spray shot index for the intensity cycle.
    std::unordered_map<std::string, int> original_skips_;
    double last_shot_seconds_{-1e9};
    int spray_shot_{};
    std::vector<DrillTracer> tracers_;
    std::vector<DrillDecal> decals_;
    bool knife_slash_b_ = false;
    std::vector<DrillHitBurst> bursts_;
    std::vector<DrillHitBurst> ability_bursts_;
    std::vector<DrillHitBurst> combined_bursts_;
    std::vector<DrillBloodImpact> blood_impacts_;
    std::uint64_t next_tracer_id_{1};
    std::uint64_t next_blood_impact_id_{1};
    struct Hurt { std::uint32_t actor{}; double time{}; av::anim::HitCue cue; };
    std::array<Hurt, 64> hurt_{};
    std::uint64_t hurt_serial_{};
    std::uint64_t clear_epoch_{};
    HeadshotEffect headshot_effect_{HeadshotEffect::flash};
    std::string bullet_holes_{"game"};
    std::optional<av::sim::Vec3> bullet_hole_tint_;
    float bullet_hole_scale_{1.f};
    double bullet_hole_seconds_{0.0};
    bool hit_bursts_{true};
    std::mt19937 burst_random_{1};
    unsigned burst_variants_{1}, max_bursts_{24};
    double burst_life_{.18};
    int previous_burst_{-1};
    std::optional<std::pair<av::sim::Vec3, double>> damage_;
};

struct SessionPresentation {
    struct Result {
        std::string_view id;
        const av::sim::DrillResult& stats;
    };

    SessionPresentation(const av::sim::WeaponDefinition&, const av::sim::WeaponState&, int slot);

    IngameHudData hud;
    av::CrosshairInput crosshair;
    int slot;
    const DrillShotEffects* effects{};
    std::span<const DrillKillEvent> kills;
    std::optional<Result> result;
    std::optional<float> damage_angle;
    std::optional<CombatReport> combat_report;
    std::optional<double> death_age;
    double fade{};
    bool win_coast{}; // win-coast-v1: round cleared, player still moving before results
    std::uint32_t killer_id{};
};

struct DrillLaunchOptions {
    std::string start_weapon;
    std::string secondary_weapon;
    std::string primary_weapon;
    std::optional<std::string> rank_id;
    std::optional<av::sim::DrillTweaks> tweaks;
    std::optional<av::sim::AimRushPick> aim_rush;
    // Play the scene's own enemy rank (host rounds: the host already applied it).
    bool scene_rank = false;
    // replay-rules-v1: a watched run plays under the rules it was recorded with.
    int rules_version = av::sim::round_rules_version;
};

class DrillSession {
public:
    DrillSession(const std::filesystem::path& root, const Drill& drill, int rank,
                 std::string agent = "jett", std::string movement_ruleset = "valorant",
                 DrillLaunchOptions launch = {});
    DrillSession(const std::filesystem::path& root, av::sim::DrillFile drill, int rank,
                 av::sim::CollisionWorld collision, av::sim::ProjectileWorld projectiles,
                 av::sim::ProjectileWorld ground, std::string agent = "jett",
                 std::string movement_ruleset = "valorant",
                 DrillLaunchOptions launch = {});

    void apply_input(const av::InputSample&, const PlayerSettings&, const Settings&);
    // run-replay-v1 (16 Dec 2026): Watch. Plays a recorded run (save_run's file) instead of the
    // player's input; the camera follows the recorded aim. False if the file does not fit.
    bool set_playback(const nlohmann::json& run);
    [[nodiscard]] bool playback() const { return playback_; }
    // buy-release-v2: keys the round thinks are held (virtual-key codes; 255/256 = wheel).
    [[nodiscard]] const std::bitset<257>& held_keys() const { return held_; }
    [[nodiscard]] std::size_t playback_pos() const { return playback_pos_; }
    [[nodiscard]] std::size_t playback_size() const { return playback_inputs_.size(); }
    // The recorded result when watching (null otherwise).
    [[nodiscard]] const nlohmann::json& playback_result() const { return playback_result_; }
    // replay-controls-v1 (16 Dec 2026): ticks (playback positions) at which the watched player got a
    // kill so far; a rebuild for a seek starts a fresh list, so callers keep their own union.
    [[nodiscard]] const std::vector<std::size_t>& playback_kill_ticks() const { return playback_kill_ticks_; }
    // How this session was built, so a replay seek can build the same round again from memory.
    [[nodiscard]] int build_rank() const { return build_rank_; }
    [[nodiscard]] const std::string& build_agent() const { return agent_; }
    [[nodiscard]] const std::string& build_ruleset() const { return build_ruleset_; }
    [[nodiscard]] const DrillLaunchOptions& build_launch() const { return build_launch_; }
    [[nodiscard]] const av::sim::ProjectileWorld& ground_world() const noexcept { return ground_; }
    [[nodiscard]] std::size_t projectile_block_count() const noexcept { return projectile_blocks_.size(); }
    // Writes this round's input recording once (AIMVAL_RECORD_DIR, else %TEMP%/aimval-runs);
    // returns its path, empty when watching or not finished.
    std::string save_run();
    void set_headshot_effect(HeadshotEffect effect) { shot_effects_.set_headshot_effect(effect); }
    void set_tracer_skins(std::array<std::string, 3> skins) { tracer_skins_ = std::move(skins); }
    void advance(double elapsed, DrillAudio* audio);
    void resume();
    [[nodiscard]] double alpha() const;
    [[nodiscard]] av::MapCamera camera(double fov) const;
    [[nodiscard]] av::MapCamera camera(double fov, double alpha) const;
    [[nodiscard]] av::ViewmodelInput weapon_view() const;
    [[nodiscard]] av::ViewmodelInput weapon_view(double alpha) const;
    [[nodiscard]] bool tourdeforce_initial_equip() const {
        return tour_presentation_.initial(round_.weapon().id, round_.equip_count());
    }
    void jett_neon_hands(av::ViewmodelInput& model, double seconds, double speed, bool grounded) const;
    [[nodiscard]] av::CrosshairInput crosshair(unsigned height) const;
    [[nodiscard]] SessionPresentation presentation() const;
    [[nodiscard]] bool fired() const { return result().shots != previous_shots_; }
    [[nodiscard]] bool hit_feedback() const { return hit_feedback_ > 0; }
    [[nodiscard]] bool track_enemy_outline() const { return round_.track_enemy_outline(); }
    // bot-tracking-v1: no-gun tracking drill (rules.trackNoFire): no viewmodel, no ADS, and the
    // enemy outline is off unless rules.trackEnemyOutline.
    [[nodiscard]] bool track_no_fire() const { return track_no_fire_; }
    // bot-tracking-glow-v1: the part glow on the bot you track (alpha 1, fades .035 s after .1 s off).
    struct TrackGlow {
        std::uint32_t id = 0;
        bool head = false;
        float alpha = 0;
    };
    [[nodiscard]] std::optional<TrackGlow> track_glow() const
    {
        if (!track_no_fire_ || track_last_tick_ < 0 || static_cast<double>(round_.tick()) < track_last_tick_) return std::nullopt;
        const double g = (static_cast<double>(round_.tick()) - track_last_tick_) * av::sim::tick_seconds;
        const double a = g <= .1 ? 1.0 : std::max(0.0, 1 - (g - .1) / .035);
        if (a <= 0) return std::nullopt;
        return TrackGlow{track_last_.id, track_last_.head, static_cast<float>(a)};
    }
    // studio-take-native-v1: copycat recording rows since the last call (Studio "Record my movement").
    [[nodiscard]] std::optional<nlohmann::json> take_drain() { return round_.take_drain(); }
    [[nodiscard]] const av::sim::DrillResult& result() const { return round_.result(); }
    [[nodiscard]] const av::sim::MovementRules& movement() const { return movement_; }
    [[nodiscard]] const std::string& id() const { return drill_.item.shareCode; }
    [[nodiscard]] const av::sim::DrillFile& drill_file() const { return drill_; }
    [[nodiscard]] const av::sim::DrillRound& round() const { return round_; }
    void set_timer_paused(bool on); // pause-timer-native-v1
    void advance_angle_aids(const PlayerSettings&, bool running = false);
    void set_easy_aids(std::optional<bool> easy) { easy_aids_ = easy; }
    void apply_angle_aids(IngameHudData&, const av::MapCamera&, float aspect);
    [[nodiscard]] const AngleAidSettings& angle_aids() const noexcept { return angle_aids_; }
    // port: app/site/next/js/OkAdunfX.js:948 (next-bot-xray-v1) @91eb5be
    [[nodiscard]] std::optional<std::uint32_t> next_bot_xray_id(
        const BotOrderHud& order) const noexcept
    {
        if (!angle_aids_.next_bot_xray || result().complete || result().playerDied) {
            return std::nullopt;
        }
        return order.next_id;
    }
    [[nodiscard]] av::sim::RouteSession* route_session() noexcept
    {
        return route_session_ ? &*route_session_ : nullptr;
    }
    [[nodiscard]] const av::sim::RouteSession* route_session() const noexcept
    {
        return route_session_ ? &*route_session_ : nullptr;
    }
    [[nodiscard]] const av::sim::CollisionWorld& collision() const noexcept { return collision_; }
    [[nodiscard]] std::shared_ptr<const std::vector<HeadWallLine>> head_wall_lines();
    [[nodiscard]] bool used_unranked_aids() const { return used_unranked_aids_; }
    [[nodiscard]] const av::sim::WeaponDefinition& weapon() const { return round_.weapon(); }
    [[nodiscard]] const av::sim::DrillBodies& bodies() const { return bodies_; }
    [[nodiscard]] std::span<const av::sim::DrillBot> bots() const { return round_.bots(); }
    // bot-render-pose-v1: session time and bot pose at render `alpha`, matching the camera.
    [[nodiscard]] double render_seconds(double alpha) const
    {
        return previous_time_ + std::clamp(alpha, 0.0, 1.0) * (fx_time() - previous_time_);
    }
    // hold-dot-fx-v1: effects clock. The Studio hold dot stops result().time (the drill clock)
    // while the dot is red; tracers, bursts, deaths and gun animations keep running on ticks.
    [[nodiscard]] double fx_time() const
    {
        return static_cast<double>(round_.tick()) * av::sim::tick_seconds;
    }
    [[nodiscard]] av::sim::DrillBodies::Pose bot_draw_pose(const av::sim::DrillBot& bot,
                                                           double alpha) const;
    [[nodiscard]] std::span<const av::sim::DrillFlashThrow> flash_throws() const
    {
        return round_.flash_throws();
    }
    [[nodiscard]] const av::sim::DrillBlind& blind() const { return round_.blind(); }
    [[nodiscard]] bool nearsight() const { return round_.nearsight(); }
    [[nodiscard]] const av::sim::FlashRules& flash_rules() const { return round_.flash_rules(); }
    [[nodiscard]] std::span<const av::sim::Triangle> blocks() const
    {
        return hidden_blocks_.empty() ? blocks_ : visible_blocks_;
    }
    [[nodiscard]] std::span<const CrateOccluder> crate_occluders() const { return crate_occluders_; }
    // Set only for drills without a map (Studio arenas).
    [[nodiscard]] const StudioLight* studio_light() const
    {
        return studio_light_ ? &*studio_light_ : nullptr;
    }
    [[nodiscard]] std::span<const std::optional<BlockSurface>> block_colors() const
    {
        return hidden_blocks_.empty() ? block_colors_ : visible_block_colors_;
    }
    [[nodiscard]] const av::sim::ProjectileWorld* camera_world() const { return &projectiles_; }
    [[nodiscard]] av::sim::Vec3 body_feet(double alpha) const
    {
        return movement_.interpolate(previous_, round_.player(), std::clamp(alpha, 0., 1.)).feet;
    }
    [[nodiscard]] av::self_body::AirClock::Sample body_air() const
    {
        return body_air_.sample(round_.player().grounded, fx_time());
    }
    [[nodiscard]] std::array<float, 3> local_feet() const
    {
        const auto& pos = round_.player().position;
        return {static_cast<float>(pos.x), static_cast<float>(pos.y), static_cast<float>(pos.z)};
    }
    [[nodiscard]] const DrillShotEffects& shot_effects() const { return shot_effects_; }
    [[nodiscard]] std::span<const DrillKillEvent> kill_events() const { return kill_events_; }
    // skin-finishers-v1: the results wait until the finisher has played (a click or jump skips it).
    void hold_win(double seconds) { win_hold_ = std::clamp(seconds, win_coast_seconds, 4.0); }
    [[nodiscard]] std::span<const DrillBotDeath> bot_deaths() const { return bot_deaths_; }
    [[nodiscard]] std::optional<double> floor_below(double x, double y, double z) const
    {
        const double start_y = y + 0.25;
        if (const auto hit = ground_.raycast_solid({x, start_y, z}, {0.0, -1.0, 0.0}, 50.0)) {
            return start_y - hit->distance;
        }
        return std::nullopt;
    }
    // player-death-cam-v2: the hit that killed the player, for their own body's death clip.
    struct PlayerDeath {
        std::string_view region = "Normal"; // Headshot, Legshot or Normal
        double damage = 999;
        std::optional<std::array<float, 3>> from; // shooter position, for the clip's side
    };
    [[nodiscard]] const PlayerDeath& player_death() const { return player_death_; }
    [[nodiscard]] av::InputSample scripted_input(const PlayerSettings&, const Settings&);
    [[nodiscard]] bool script_seeing_target() const { return script_target_since_.has_value(); }

    // port: app/site/local/weapon-loadout.mjs (select, held) @f74986c
    [[nodiscard]] int active_slot() const { return loadout_.active(); }
    [[nodiscard]] const std::string& active_weapon() const { return loadout_.active_weapon(); }
    [[nodiscard]] const std::string& slot_weapon(int slot) const { return loadout_.weapon(slot); }
    // buy-menu-v1: a gun id (into its slot, equipped) or an armor kind (light, heavy, regen).
    // Applied at once; the caller only buys while the round is frozen by the buy menu.
    bool buy(const std::string& id);
    [[nodiscard]] std::string_view armor_kind() const { return round_.armor_kind(); }
    [[nodiscard]] std::string skin_key() const { return loadout_.skin_key(); }
    [[nodiscard]] std::string skin_key(int slot) const { return loadout_.skin_key(slot); }
    [[nodiscard]] std::string viewmodel_weapon() const { return loadout_.viewmodel_weapon(); }
    [[nodiscard]] std::string viewmodel_weapon(int slot) const
    {
        return loadout_.viewmodel_weapon(slot);
    }
    [[nodiscard]] double weapon_ready_seconds() const { return loadout_.ready_seconds(); }
    [[nodiscard]] double equip_seconds() const;
    [[nodiscard]] double equip_ready_at() const { return equip_ready_; }
    [[nodiscard]] int magazine() const { return round_.weapon_state().magazine; }

private:
    struct InitState;
    static InitState make_client_init_state(
        const std::filesystem::path& root, const Drill& drill,
        const std::string& movement_ruleset, const DrillLaunchOptions& launch);
    static InitState make_synthetic_init_state(
        const std::filesystem::path& root, av::sim::DrillFile drill,
        av::sim::CollisionWorld collision, av::sim::ProjectileWorld projectiles,
        av::sim::ProjectileWorld ground, const std::string& movement_ruleset,
        const DrillLaunchOptions& launch);
    DrillSession(InitState, const std::filesystem::path& root, int rank,
                 std::string agent, const DrillLaunchOptions& launch);
    std::filesystem::path rules_;
    av::sim::DrillFile drill_;
    av::sim::DrillBodies bodies_;
    av::sim::MovementRules movement_;
    av::sim::WeaponRules weapons_;
    std::filesystem::path collision_path_;
    std::vector<av::sim::Triangle> blocks_, projectile_blocks_, visible_blocks_;
    std::vector<std::optional<BlockSurface>> block_colors_, visible_block_colors_;
    std::vector<CrateOccluder> crate_occluders_;
    std::optional<StudioLight> studio_light_;
    std::vector<std::pair<std::size_t, std::size_t>> hidden_blocks_, hidden_proj_blocks_;
    av::sim::CollisionWorld collision_;
    av::sim::ProjectileWorld projectiles_, ground_;
    AngleAidSettings active_angle_aids(const PlayerSettings&) const;
    bool easy_aids() const;
    std::optional<bool> easy_aids_;
    bool advance_route_session(bool running);
    AngleAidSettings angle_aids_;
    bool minimap_bots_gated_ = false;
    bool used_unranked_aids_{};
    std::optional<av::sim::RouteSession> route_session_;
    bool route_session_attempted_{};
    std::shared_ptr<const std::vector<HeadWallLine>> head_wall_lines_;
    std::array<double, 3> wall_lines_view_{};
    void write_minimap_markers(std::vector<MinimapMarker>& markers, bool with_order) const;
    std::string agent_;
    int build_rank_{};
    std::string build_ruleset_;
    DrillLaunchOptions build_launch_;
    std::vector<std::size_t> playback_kill_ticks_;
    // run-replay-v1 (16 Dec 2026, test): with AIMVAL_RECORD_DIR set, every tick's input is kept and the
    // run is written there when the round ends, so apps/tests/sim_replay_tests.cpp can replay it.
    nlohmann::json run_record_;
    bool run_record_saved_ = false;
    std::string run_file_;
    bool playback_ = false;
    std::vector<av::sim::DrillInput> playback_inputs_;
    nlohmann::json playback_events_, playback_result_;
    std::size_t playback_pos_ = 0, playback_event_ = 0;
    void record_run_event(std::string_view kind, nlohmann::json detail);
    av::sim::DrillRound round_;
    // bot-tracking-v1 (OkAdunfX.js av __tnf): tracking scoring + rules.trackNoFire.
    bool track_no_fire_ = drill_.doc.rules.scoring == "tracking" && drill_.doc.rules.extras.value("trackNoFire", false);
    // track-moves-v1: rules.trackMoves keeps the abilities that only move the player.
    bool track_moves_ = track_no_fire_ && drill_.doc.rules.extras.value("trackMoves", false);
    bool blip_was_ = false;
    double blip_next_ = 0;
    double track_last_tick_ = -1;
    av::sim::DrillRound::TrackOn track_last_{};
    DrillLoadout loadout_;
    std::optional<int> pending_slot_;
    bool auto_strongest_{}, auto_skip_melee_{}, gun_taken_{}; // auto-equip-v1
    int held_slot_{-1}, last_slot_{-1}; // equip-last-v1: the slot held now and the one before it
    [[nodiscard]] int auto_equip_slot(int from) const; // auto-equip-v1 rule for a returning gun
    double equip_start_{}, equip_ready_{};
    std::optional<double> inspect_start_;
    std::optional<std::uint32_t> queued_inspect_; // bound to this equip generation
    std::uint32_t seen_equip_count_{}; // ability-equip-v1
    av::TourDeForcePresentation tour_presentation_;
    // jett-neon-hands-v1: OkAdunfX.js dash/smoke records (web keeps them between frames too).
    struct JettHands {
        double blade_equip = -1;
        double dashAt = -1;
        char dashDir = 'N';
        double smokeAt = -1;
        double smokeReleased = -1;
    };
    mutable JettHands jett_hands_;
    mutable av::vm::ReloadTail reload_tail_; // reload-tail-v1
    std::array<std::string, 3> slot_keys_{"1", "2", "3"};
    // ability-key-labels-v1: the keys bound to C / Q / E / X (the ability bar showed the default letters).
    std::array<std::string, 4> ability_keys_{"C", "Q", "E", "X"};
    DrillShotEffects shot_effects_;
    std::array<std::string, 3> tracer_skins_;
    av::melee::HoloflarePose holoflare_, previous_holoflare_;
    float viewmodel_fov_{70};
    bool viewmodel_visible_{true};
    std::map<std::uint32_t, CombatParticipantReport> combat_participants_;
    CombatReport combat_report_;
    std::uint32_t killer_id_{};
    std::optional<double> death_age_;
    bool skip_death_cam_{}; // skip-death-anim-v1
    std::optional<double> skip_fade_age_; // skip-death-fade-v1
    static constexpr double skip_fade_seconds = .2;
    std::optional<double> win_age_; // win-coast-v1
    static constexpr double win_coast_seconds = .7;
    double win_hold_{win_coast_seconds};
    bool win_released_{}; // skin-finishers-v1: the last shot's button was let go
    PlayerDeath player_death_;
    std::vector<DrillKillEvent> kill_events_;
    // kill-feed-v1: kills of the last seconds; Entry::age holds the kill's fx_time() until presentation().
    std::vector<kill_feed::Entry> kill_feed_;
    void add_to_kill_feed(const CombatParticipantReport& bot, bool by_player, bool headshot);
    std::vector<DrillBotDeath> bot_deaths_;
    double last_kill_time_{-1e9};
    // Skin state (av/core/skin_state.hpp): one random seed per round and the kill finisher trigger.
    std::uint32_t round_seed_{std::random_device{}()};
    av::skin_state::FinisherTrigger finisher_;
    av::ViewAngles view_;
    // iso-duel-hud-native-v1: this session's Kill Contract record (iso-duel-hud.mjs session).
    struct IsoDuelSession {
        int w{}, l{}, t{}, streak{}, best{};
        std::vector<double> kills;
        std::uint32_t seen_duel{};
        std::string seen_result;
    } iso_session_;
    av::sim::DrillInput intent_;
    std::bitset<257> held_;
    double tick_budget_{}, hit_feedback_{}, previous_time_{};
    av::sim::PlayerState previous_;
    std::unordered_map<std::uint32_t, av::sim::DrillBodies::Pose> previous_bot_poses_;
    av::sim::WeaponState previous_weapon_;
    av::vm::AimSway aim_spring_;
    av::vm::LandingCameraShake land_shake_;
    av::self_body::AirClock body_air_;
    std::optional<double> last_spring_yaw_, last_spring_pitch_;
    bool jump_{}, reload_{}, alternate_{}, inspect_{}, click_{}, release_fire_{}, ads_held_{}, zoom2_held_{};
    // ads-after-draw-v3: ADS held through a draw comes on when the new gun is ready; a toggle press during it waits.
    bool ads_toggle_mode_{}, ads_after_draw_{};
    double scope_opened_at_{-1e9};
    bool crouch_last_pressed_{}, crouch_toggled_{};
    std::array<bool, 5> ability_edge_{}; // C, Q, E, X, weapon select.
    bool use_edge_{}; // player-ropes-v1
    std::uint64_t previous_shots_{};
    bool script_fire_{}, script_walk_{};
    std::optional<double> script_target_since_;
};

DrillResult save_drill_result(std::string_view id, const av::sim::DrillResult&,
                              const std::filesystem::path& history_dir);

}
