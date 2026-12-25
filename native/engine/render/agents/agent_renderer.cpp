#include "agent_renderer.hpp"
#include "bandit_reload_exit.hpp"
#include "ability_equipment.hpp"
#include "skin_visual.hpp"

#include "av/core/path_text.hpp"
#include "av/core/asset_trace.hpp"
#include "av/core/reload_timing.hpp"
#include "av/core/stock_guns.hpp"
#include "av/render/scene_target.hpp"
#include "agent_data.hpp"
#include "agent_motion.hpp"
#include "planted_turn.hpp"
#include "kayo_face.hpp"
#include "kayo_tints.hpp"
#include "src/map_data.hpp"

#include "av/assets/image.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"

#include <DirectXCollision.h>
#include <d3dcompiler.h>
#include "av/render/shader_cache.hpp"
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstddef>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace av::agents {
namespace {

using namespace DirectX;
using Microsoft::WRL::ComPtr;
namespace fs = std::filesystem;

constexpr char shader[] =
#include "agent_shader.inc"
;

map_detail::Lighting default_lighting()
{
    const auto empty = nlohmann::json::array();
    return map_detail::read_lighting({{"lights", empty}, {"fogs", empty}});
}

struct SceneConstants {
    XMFLOAT4X4 view_projection;
    XMFLOAT4 eye, direction, sun, sky, ground, environment_sky, environment_sun;
};

struct alignas(16) ActorConstants {
    glm::mat4 model;
    std::array<glm::mat4, max_bones> bones{};
    glm::vec4 options;
    glm::vec4 outline_rgb;
    glm::vec4 team_tint;
    glm::vec4 contact;
    glm::vec4 outline_params;
    HeadMask head_mask{};
    glm::vec4 body_projection{};
    glm::vec4 burn;
};
static_assert(sizeof(SceneConstants) == 176 && offsetof(SceneConstants, eye) == 64);
static_assert(sizeof(glm::mat4) == 64 && sizeof(HeadMask) == 32);
static_assert(offsetof(ActorConstants, options) == 64 * (1 + max_bones));
static_assert(offsetof(ActorConstants, head_mask) == 64 * (1 + max_bones) + 80);
static_assert(offsetof(ActorConstants, body_projection) == 16560);
static_assert(sizeof(ActorConstants) == 16592 && sizeof(ActorConstants) <= 65536);

struct Model {
    ComPtr<ID3D11Buffer> vertex, index;
    ComPtr<ID3D11ShaderResourceView> albedo, orm, mask, normal;
    unsigned blended_indices{};
    std::shared_ptr<Rig> rig;
    std::vector<glm::mat4> inverse_bind;
    std::optional<glm::mat4> head_effect;
    unsigned index_count{}, self_count{};
    bool waist_profile{};
    float alpha_cutoff{};
    bool double_sided{};
};

// copycat-anim-native-v1: the web's copycat clips, registered in the rig on first use.
struct CopycatClips {
    bool tried{};
    std::unordered_map<std::string, double> length; // clip name -> track length (s)
};

// This pose filter owns only the knife upper layer, never the player's feet, aim or actions.
struct MeleeNavigation {
    std::string grip, idle, crouch_idle, jump, crouch_jump;
    std::array<std::array<std::string, 8>, 4> moves;
    struct Bone { unsigned index; Joint shown; };
    std::vector<Bone> bones;
    double last{-1.}, fallback_phase{};

    void bind(const Rig& rig, std::string_view style) {
        grip = style;
        idle = rig.melee_body_clip(grip, "Idle");
        crouch_idle = rig.melee_body_clip(grip, "CrouchIdle");
        jump = rig.melee_navigation_clip(grip, "Jump", false);
        crouch_jump = rig.melee_navigation_clip(grip, "Jump", true);
        constexpr std::string_view gait[]{"Walk","Run","Sprint","CrouchWalk"};
        constexpr std::string_view compass[]{"N","NE","E","SE","S","SW","W","NW"};
        for (unsigned g = 0; g < moves.size(); ++g) for (unsigned d = 0; d < moves[g].size(); ++d)
            moves[g][d] = rig.melee_navigation_clip(grip, std::string(gait[g]) + std::string(compass[d]), g == 3);
        bones.clear();
        for (auto i : rig.animated()) if (rig.upper_joint(i)) bones.push_back({i, {}});
        last = -1.;
        fallback_phase = 0.;
    }

    void update(Pose& pose, const Rig& rig, const Instance& bot, double now, double stride, float crouch,
                std::string_view style, float navigation_alpha, bool hold_crouch_idle) {
        const bool low = crouch > .5f;
        if (bones.empty() || grip != style) bind(rig, style);
        const double dt = now - last;
        const bool reset = last < 0. || dt < 0. || dt > .25;
        last = now;
        rig.overlay(pose, idle, now, Rig::Layer::upper, true);
        if (crouch > .001f) {
            auto low_idle = pose;
            rig.overlay(low_idle, crouch_idle, now, Rig::Layer::upper, true);
            pose = rig.blend(pose, low_idle, crouch);
        }
        const glm::vec2 vel{bot.velocity.x, bot.velocity.z};
        const float speed = glm::length(vel);
        const float crouch_weight = melee_crouch_navigation_weight(crouch, hold_crouch_idle);
        if (!bot.grounded) {
            const auto& clip = low ? crouch_jump : jump;
            const double length = rig.duration(clip);
            if (length > 0) rig.melee_navigation(pose, clip, std::clamp(bot.air_time / length, 0., 1.));
        } else if (crouch_weight > 0.f && speed > .1f && std::isfinite(speed) && std::isfinite(bot.yaw)) {
            const auto still = pose;
            const glm::vec2 dir{std::sin(bot.yaw), std::cos(bot.yaw)};
            const double sector = std::atan2(glm::dot(vel, glm::vec2{-dir.y, dir.x}),
                                             glm::dot(vel, dir)) * (4. / std::numbers::pi);
            const int a = static_cast<int>(std::floor(sector));
            const float u = static_cast<float>(sector - a);
            const auto& row = moves[low ? 3 : speed > 7.f ? 2 : speed > 3.f ? 1 : 0];
            if (stride < 0. || !std::isfinite(stride)) {
                if (!reset) fallback_phase += dt / std::max(.05, std::lerp(rig.duration(row[(a + 8) % 8]), rig.duration(row[(a + 9) % 8]), double(u)));
                stride = fallback_phase;
            }
            stride -= std::floor(stride);
            const auto sample = [&](const auto& row) {
                auto result = still;
                const auto& ka = row[(a + 8) % 8];
                const auto& kb = row[(a + 9) % 8];
                if (u > .0001f) {
                    auto other = result;
                    rig.melee_navigation(other, kb, stride);
                    rig.melee_navigation(result, ka, stride);
                    result = rig.blend(result, other, u);
                } else rig.melee_navigation(result, ka, stride);
                return result;
            };
            if (!low && speed > 3.f && speed < 4.5f) {
                pose = rig.blend(sample(moves[0]), sample(moves[1]), melee_run_weight(speed));
            } else if (!low && speed >= 4.5f && speed <= 7.f) pose = sample(moves[1]);
            else if (!low && speed <= 3.f) pose = sample(moves[0]);
            else pose = sample(row);
            const float weight = melee_navigation_weight(speed, low, navigation_alpha) * crouch_weight;
            if (weight < 1.f) pose = rig.blend(still, pose, weight);
        }
        // Exponential shortest-arc following from the previously displayed joints. A reversal
        // changes the target, not a transition timer. Each target starts from a fresh base pose.
        const float w = reset ? 1.f : static_cast<float>(-std::expm1(-dt / .065));
        for (auto& [i, shown] : bones) {
            auto& target = pose.joints[i];
            if (reset) shown = target;
            else {
                const auto q = glm::dot(shown.rotation, target.rotation) < 0.f ? -target.rotation : target.rotation;
                shown = {glm::mix(shown.translation, target.translation, w),
                         glm::normalize(glm::slerp(shown.rotation, q, w))};
            }
            target = shown;
        }
    }
};

struct WeaponMotion {
    const Rig* rig{};
    std::uint64_t born{}, shot{};
    std::string action;
    double start{}, phase{}, pump_finish{-1.};
    float mechanism_weight{1.f}, entry_crouch{}, peak_crouch{};
    unsigned combo{};
    bool firing{}, reload{}, equip{};
    ReloadPosture posture;
    MeleeNavigation melee;
    std::int64_t reload_end{};
};

struct Animation {
    WeaponMotion weapon;
    GaitState gait;
    FaceRuntime face;
    double last_draw{-1}, fade_start{-1};
    std::uint64_t born{};
    std::string clip;
    Pose current, previous;
    double fixed_seconds{-1}; // copycat-anim-native-v1: clip time set by the copycat state
    // bot-locomotion-v1 / bot-blend-in-v6: shared cycle phase, Idle <-> Movement crossfade (linear alpha before
    // the HermiteCubic ease) and, per blendspace (legs stand/crouch, upper stand/crouch), UE's input filter and
    // sample weights.
    double loco_phase{}, loco_at{-1};
    float loco_alpha{};
    bool loco_moving{}, used_idle_base{};
    std::uint64_t loco_born{};
    std::array<BlendFilter, 4> loco_filter;
    std::array<SampleWeights, 4> loco_weights;
    double health{}, hit_at{-1.};
    std::uint64_t last_hurt{};
    unsigned hit_variant{};
    std::string_view hit_clip{"TP_Core_HitReact_Body_Front_UB"};
    PlantedTurn planted_turn;
    float feet_yaw{}, landing_speed{};
    unsigned last_turn_transition{};
    // Motion matching + inertialization state (shared by the first-person body and bots).
    Inertializer inertializer;
    Pose last_pose{}, prev_pose{};
    double last_pose_dt{1.0 / 60.0}, last_pose_at{-1.};
    bool has_last_pose{}, last_crouched{};
    int last_air_phase{};
    std::string_view rise_clip;
    double rise_at{-1.}, rise_sample{};
    unsigned mm_clip{~0u}, recently_left{~0u};
    double reselect_after{-1.};
    std::string look;
    float phase_adjustment{};
    std::vector<LocomotionWeight> layers[2], target;
    double mm_next_query{-1.};
};

// Both tracks use the same normalized clock, including different FPS and montage lengths.
void equipment_pose(Pose& pose, WeaponMotion& state, const Rig& rig, const Instance& bot, double now,
                    double gait_phase = -1., std::optional<std::string_view> skin_grip = {}, float navigation_alpha = 1.f,
                    bool hold_crouch_idle = false)
{
    const bool changed = state.rig && state.rig != &rig && state.born == bot.born;
    if (state.rig != &rig || state.born != bot.born || now < state.start) {
        state = {};
        state.rig = &rig;
        state.posture.prepare(rig);
        state.born = bot.born;
        state.shot = bot.shot_serial;
    }
    // Authored/static poses can carry a crouch label without a live analog stance.
    const float target = !bot.has_velocity && bot.motion.starts_with("crouch") ? 1.f : bot.crouch;
    const float crouch = state.posture.amount(target, now);
    const bool ads = bot.ads || bot.scoped;
    const bool knife = rig.has_clip("TP_Attack01");
    const std::string_view grip = knife ? skin_grip.value_or(bot.melee_grip) : std::string_view{};
    const auto body_clip = [&](std::string_view suffix) {
        return knife ? rig.melee_body_clip(grip, suffix) : "TP_" + std::string(suffix);
    };
    const bool pump = bot.stock_weapon == "bucky" || bot.weapon == "bucky";
    const auto start = [&](const std::string& action) {
        state.pump_finish = -1.;
        state.action = action;
        state.start = bot.weapon_seconds >= 0 ? now - bot.weapon_seconds : now;
    };
    if (bot.reloading) {
        if (!state.reload) state.entry_crouch = state.peak_crouch = crouch;
        state.peak_crouch = std::max(state.peak_crouch, crouch);
        // A delayed fire edge from the last round must not steal an active reload.
        // Per-shell interruption clears reloading in the simulation before firing.
        if (!state.reload || bot.reload_end != state.reload_end)
            start(bot.empty_reload && rig.has_clip("TP_empty") ? "empty" : "reload");
    } else if ((bot.shot_serial != state.shot && (!bot.local_player || bot.shot_serial)) ||
               (bot.firing && !state.firing)) {
        if (knife) {
            if (now - state.start > 1.) state.combo = 0;
            start(bot.melee_alt ? "Alt_Attack" : "Attack0" + std::to_string(1 + state.combo++ % 4));
        } else {
            start(ads && rig.has_clip("TP_zoom") ? "zoom" : "fire");
        }
    } else if (changed || (bot.equipping && !state.equip)) {
        start(bot.quick_equip && rig.has_clip("TP_EquipFast") ? "EquipFast" : "equip");
    } else if (state.reload && !bot.reloading && (state.action == "reload" || state.action == "empty")) {
        if (pump) state.pump_finish = now;
        else state.action.clear();
    }
    state.shot = bot.shot_serial;
    state.firing = bot.firing;
    state.reload = bot.reloading;
    state.reload_end = bot.reload_end;
    state.equip = bot.equipping;
    using Layer = Rig::Layer;
    rig.overlay(pose, body_clip("idle"), now, Layer::upper, true);
    if (ads) rig.overlay(pose, "TP_ads", now, Layer::upper, true);
    if (crouch > .001f) {
        auto low_pose = pose;
        rig.overlay(low_pose, body_clip("crouch"), now, Layer::upper, true);
        if (ads) rig.overlay(low_pose, rig.has_clip("TP_lowAds") ? "TP_lowAds" : "TP_ads", now, Layer::upper, true);
        pose = rig.blend(pose, low_pose, crouch);
    }
    if (knife) state.melee.update(pose, rig, bot, now, gait_phase, crouch, grip, navigation_alpha,
                                       hold_crouch_idle && skin_grip && grip == "Aggressive");
    state.mechanism_weight = 1.f;
    const auto release_back = [&] {
        if (crouch > .001f && !bot.firing && !bot.equipping) state.posture.release(pose, now);
        else state.posture.reset();
    };
    if (state.action.empty()) { release_back(); return; }
    const auto key = body_clip(state.action);
    const auto length = rig.duration(key);
    const bool reload = state.action == "reload" || state.action == "empty";
    const double span = !reload ? (knife ? rig.melee_action_span(state.action, key) : length) :
        bot.reload_duration > 0 ? bot.reload_duration :
        state.action == "reload" && rig.has_clip("TP_empty") ? 2.3 : rig.reload_time();
    if (pump && reload && length > 0.) {
        // TP_Core_PumpShotgun_S0_Reload_Montage: Reload_Loop and Reload_Exit
        // are montage times, not whole 30 Hz frames. TP and GN share the phase.
        constexpr double loop_in = .30675521, loop_out = .7794444;
        const double age = std::max(0., now - state.start);
        const double time = state.pump_finish >= 0. ? loop_out + now - state.pump_finish :
            age < av::reload::shell_interval ? loop_out * age / av::reload::shell_interval :
            loop_in + (loop_out - loop_in) * std::fmod(age, av::reload::shell_interval) / av::reload::shell_interval;
        if (time >= length) { state.action.clear(); release_back(); return; }
        state.phase = time / length;
    } else {
        if (!(span > 0) || now - state.start >= span) {
            state.action.clear();
            release_back();
            return;
        }
        state.phase = (now - state.start) / span;
    }
    const bool bandit_exit = reload && rig.equipment_id() == "bandit";
    if ((reload && (state.peak_crouch > .001f || bandit_exit)) ||
        (!knife && crouch > .001f && (state.action == "equip" || state.action == "EquipFast"))) {
        const auto base = pose;
        rig.overlay(pose, key, state.phase * length, Layer::upper);
        // Current TP reload/equip tracks are standing actions. This correction belongs AFTER
        // the upper override, BEFORE remap and gameplay aim pitch; never double it on ADS/fire.
        state.posture.apply(pose, crouch);
        if (reload) {
            // Blend body and prop on the same visual envelope without retiming either track.
            const double enter = now - state.start;
            const double left = pump ? (state.pump_finish < 0. ? span : length * (1. - state.phase))
                                     : span - enter;
            const auto ease = [](double remaining) {
                const auto x = static_cast<float>(std::clamp(remaining / .12, 0., 1.));
                return x * x * (3.f - 2.f * x);
            };
            // Releasing Ctrl during the outro must not pull the mechanism back to full reload
            // just before it returns to rest. Standing reloads stay unmodified except for
            // Compact's mismatched terminal grip.
            state.mechanism_weight = std::min(std::lerp(1.f, ease(enter), state.entry_crouch),
                                              std::lerp(1.f, ease(left), state.peak_crouch));
            if (bandit_exit)
                state.mechanism_weight = std::min(state.mechanism_weight, bandit_reload_exit_weight(left));
            if (state.mechanism_weight < 1.f) pose = rig.blend(base, pose, state.mechanism_weight);
        }
    } else rig.overlay(pose, key, state.phase * length, state.action == "fire" ? Layer::weapon_fire : Layer::upper);
    if (crouch > .001f && reload) state.posture.capture(pose, now);
    else state.posture.reset();
}

void hit_layer(Pose& pose, const Rig& core, const Animation& state, double seconds)
{
    if (state.hit_at < 0.) return;
    const auto hit = core.has_clip(state.hit_clip) ? state.hit_clip : "TP_Core_HitReact_Body_Front_UB";
    const double reaction_span = std::min(.64, core.duration(hit));
    if (seconds >= state.hit_at && seconds - state.hit_at < reaction_span) {
        const float hw = hit_react_weight(seconds - state.hit_at, reaction_span);
        if (hw > 1e-3f) {
            Pose reacted = pose;
            core.overlay(reacted, hit, seconds - state.hit_at, Rig::Layer::reaction);
            pose = core.blend(pose, reacted, hw);
        }
    }
}

void idle_legs(Pose& pose, const Rig& core, const Instance& bot, double seconds)
{
    const bool low = bot.crouch > .5f || bot.motion.starts_with("crouch");
    const bool has_live_idle = core.has_clip("TP_Core_Idle_LB");
    core.overlay(pose, has_live_idle ? "TP_Core_Idle_LB" : "TP_Core_IdlePose_LB",
                 has_live_idle ? seconds : 0., Rig::Layer::locomotion, has_live_idle);
    if (bot.crouch > 0 || low) {
        auto crouched = pose;
        core.overlay(crouched, "TP_Core_CrouchIdle_LB", seconds, Rig::Layer::locomotion, true);
        pose = core.blend(pose, crouched, !bot.has_velocity && bot.motion.starts_with("crouch") ? 1.f : bot.crouch);
    }
}

void core_layers(Pose& pose, const Rig& core, const Instance& bot, Animation& state, double seconds)
{
    using Layer = Rig::Layer;
    if (bot.dead || bot.death_seconds >= 0) return;
    if (bot.local_pose || bot.cc_ms) {
        // Presentation only; the fixed sim/replay pose stays untouched.
        hit_layer(pose, core, state, seconds);
        return;
    }
    const bool low = bot.crouch > .5f || bot.motion.starts_with("crouch");
    const bool air_changed = bot.air_phase != state.last_air_phase;
    // Grounded snapshots have already zeroed velocity when the landing clip begins.
    if (bot.air_phase == 1 || bot.air_phase == 2) {
        const float vy = bot.has_velocity ? bot.velocity.y : state.gait.last_vertical_velocity;
        state.landing_speed = std::isfinite(vy) ? std::max(0.f, -vy) : 0.f;
    }
    if (!bot.air_phase || bot.air_phase == 3) state.rise_at = -1.;
    if (bot.air_phase > 0) {
        std::string_view key;
        if (bot.air_phase == 1) {
            if (low) {
                key = "TP_Core_Crouch_Jump_LB";
            } else {
                const glm::vec2 hv(bot.velocity.x, bot.velocity.z);
                const float speed = glm::length(hv);
                if (speed > 1.2f && std::isfinite(speed) && std::isfinite(bot.yaw)) {
                    const glm::vec2 fwd(std::sin(bot.yaw), std::cos(bot.yaw));
                    const glm::vec2 right(-fwd.y, fwd.x);
                    const float df = glm::dot(hv, fwd), dr = glm::dot(hv, right);
                    key = std::abs(df) >= std::abs(dr)
                        ? (df >= 0.f ? "TP_Core_JumpN_LB" : "TP_Core_JumpS_LB")
                        : (dr >= 0.f ? "TP_Core_JumpE_LB" : "TP_Core_JumpW_LB");
                    if (!core.has_clip(key)) key = "TP_Core_Jump_LB";
                } else {
                    key = "TP_Core_Jump_LB";
                }
            }
        } else if (bot.air_phase == 2) {
            key = low ? "TP_Core_CrouchFalling_LB" : "TP_Core_Falling_LB";
        } else {
            // The crouched landing is authored only as a delta from CrouchPose;
            // stacking it on the standing landing collapses the hips in self view.
            key = low && core.has_clip("TP_Core_CrouchPose_LB") ? "TP_Core_CrouchPose_LB" : "TP_Core_JumpLand_LB";
        }
        const bool loop = bot.air_phase == 2;
        const double age = bot.air_time + (bot.air_phase == 1 ? .05 : 0.);
        core.overlay(pose, key, loop ? age : std::min(age, core.duration(key)), Layer::locomotion, loop);
        if (bot.air_phase == 1) {
            state.rise_clip = key;
            state.rise_at = seconds;
            state.rise_sample = age;
        } else if (bot.air_phase == 2 && state.rise_at >= 0.) {
            // Navigation: Jump -> Fall, 0.25 s HermiteCubic. Both authored
            // lower-body clips keep playing; hands and weapon actions stay live.
            const double elapsed = seconds - state.rise_at;
            if (elapsed >= 0. && elapsed < .25) {
                auto rising = pose;
                core.overlay(rising, state.rise_clip,
                    std::min(state.rise_sample + elapsed, core.duration(state.rise_clip)), Layer::locomotion);
                const float t = float(elapsed / .25);
                pose = core.blend(rising, pose, t * t * (3.f - 2.f * t));
            } else state.rise_at = -1.;
        }
        if (bot.air_phase == 3) {
            const float impact = std::clamp(state.landing_speed / 7.f, .25f, 1.f);
            const auto clip = low ? "TP_Core_Crouch_JumpLandAdd" : "TP_Core_JumpLandAdd_LB";
            const auto reference = low ? "TP_Core_CrouchPose" : "TP_Core_IdlePose_LB";
            core.local_additive(pose, clip, reference, age, Layer::locomotion, impact * .65f);
        } else if (bot.air_phase == 1 && low && !bot.reloading && !bot.equipping && !bot.firing) {
            core.local_additive(pose, "TP_Core_Crouch_JumpAdd_UB", "TP_Core_CrouchPose_UB",
                                age, Layer::upper, 1.f);
        }
    }
    const bool idle = !bot.air_phase && !state.gait.moving && state.loco_alpha <= 0.f;
    const auto turn = state.planted_turn.update(bot.yaw, low, idle, seconds);
    state.feet_yaw = turn.feet;
    const double turn_length = turn.clip.empty() ? 0. : core.duration(turn.clip);
    const auto turn_transition = turn_length > 0. ? turn.transition : 0u;
    if (idle) {
        if (!state.used_idle_base) idle_legs(pose, core, bot, seconds);
        if (turn_length > 0.)
            core.overlay(pose, turn.clip, turn_length * turn.phase, Layer::locomotion, false);
        apply_breathing(pose, core.names(), seconds, bot.id, low ? 1.f : bot.crouch,
                        turn_length > 0. ? .35f : 1.f);
    }
    hit_layer(pose, core, state, seconds);
    const double dt = state.last_pose_at >= 0. ? std::max(0.0, seconds - state.last_pose_at) : (1.0 / 60.0);
    if (!state.has_last_pose || dt > 0.25) {
        state.inertializer.reset();
        state.prev_pose = pose;
        state.last_pose = pose;
        state.has_last_pose = true;
    } else {
        const bool crouch_changed = low != state.last_crouched;
        const bool turn_changed = turn_transition != state.last_turn_transition;
        if (air_changed || turn_changed || crouch_changed) {
            const float dur = air_changed ? (bot.air_phase == 3 ? 0.11f : 0.09f) : 0.13f;
            state.inertializer.trigger(state.last_pose, state.prev_pose, state.last_pose_dt,
                                       pose, dur, core.animated());
        }
        state.inertializer.apply(pose, dt, core.animated());
        state.prev_pose = state.last_pose;
        state.last_pose = pose;
    }
    state.last_pose_dt = dt > 1e-4 ? dt : (1.0 / 60.0);
    state.last_pose_at = seconds;
    state.last_air_phase = bot.air_phase;
    state.last_turn_transition = turn_transition;
    state.last_crouched = low;
}

void agent_layers(Pose& pose, const Rig& rig, const Instance& bot, const Animation& animation, double seconds)
{
    using Layer = Rig::Layer;
    const bool dying = bot.dead || bot.death_seconds >= 0;
    const bool hit = animation.hit_at >= 0 && seconds - animation.hit_at < .5;
    const auto face = dying ? "death" : hit ? "react" : bot.weapon == "melee" ? "melee" :
                      bot.firing ? (bot.ads ? "adsFire" : "fire") : bot.ads ? "ads" : "idle";
    rig.face(pose, face, dying ? bot.death_seconds : hit ? seconds - animation.hit_at : seconds, !dying && !hit);
    if (dying || bot.look != "jett") return;
    if (bot.cc_ms == 5) {
        rig.overlay(pose, bot.crouch > .5f ? "TP_Core_CrouchGlide_LB" : "TP_Wushu_S0_PassiveGlide_LB",
                    bot.cc_mst, Layer::lower, true);
    }
    const auto pair = [&](const std::string& action, double at) {
        rig.overlay(pose, action + "_UB", at, Layer::upper);
        rig.overlay(pose, action + "_LB", at, Layer::lower);
    };
    if (bot.blades_active || bot.weapon == "bladestorm") {
        // A blade equip has a high kick in its LB track. Keep locomotion in charge
        // of the feet, including standing idle, as in the original player animator.
        rig.overlay(pose, "TP_Wushu_S0_X_Idle_UB", seconds, Layer::upper, true);
        const auto blades = [&](std::string_view clip, double age) {
            const double duration = rig.duration(clip);
            if (!(age >= 0 && age < duration)) return;
            const auto ease = [](double t) {
                const auto x = float(std::clamp(t, 0., 1.));
                return x*x*(3.f-2.f*x);
            };
            auto action = pose;
            rig.overlay(action, clip, age, Layer::upper);
            pose = rig.blend(pose, action, ease(age/.055) * ease((duration-age)/.10));
        };
        if (bot.equipping && bot.cast.empty())
            blades(bot.quick_equip ? "TP_Wushu_S0_X_QuickEquip_UB" : "TP_Wushu_S0_X_Equip_UB", bot.cast_seconds);
        if (bot.blade_seconds >= 0 || bot.firing)
            blades(bot.blade_burst ? "TP_Wushu_S0_X_RightClickAttack_UB" :
                   (bot.blade_index & 1) ? "TP_Wushu_S0_X_Attack01_UB" : "TP_Wushu_S0_X_Attack02_UB",
                   std::max(0.f, bot.blade_seconds));
    }
    if (bot.cast.starts_with("dash") || bot.cc_ms == 3) {
        const auto dir = bot.cast == "dashW" ? "West" : bot.cast == "dashE" ? "East" :
                         bot.cast == "dashS" ? "South" : "North";
        rig.overlay(pose, std::string("TP_Wushu_S0_E_Dash_") + dir,
                    bot.cc_ms == 3 ? bot.cc_mst : bot.cast_seconds, Layer::full);
    } else if (bot.cast == "updraft" || bot.cc_ms == 4) {
        pair("TP_Wushu_S0_Q_CycloneBoost_Activate", bot.cc_ms == 4 ? bot.cc_mst : bot.cast_seconds);
    } else if (bot.cast == "smokeOutro") {
        pair("TP_Wushu_S0_4_Smoke_Cast_Outro", bot.cast_seconds);
    } else if (bot.cast.starts_with("smoke")) {
        rig.overlay(pose, "TP_Wushu_S0_4_Cast_Loop_IdlePose_UB", bot.cast_seconds, Layer::upper, true);
    }
}

// Lays VALORANT's blended legs and moving upper body over the clip pose for a grounded actor, with the anim
// graph's own blend-in: Navigation Idle -> Movement 0.2 s and Movement -> Idle 0.075 s (HermiteCubic), the cycle
// restarting on entry, and each blendspace's input smoothing and weight speed (bot-blend-in-v6).
void apply_locomotion(Animation& state, const Instance& actor, const Rig& rig,
                      const Locomotion& loco, const MotionMatcher* matcher,
                      double seconds, bool eligible, std::string_view clip)
{
    const auto reset_blendspaces = [&] {
        for (auto& f : state.loco_filter) f.reset();
        for (auto& w : state.loco_weights) w.reset();
    };
    if (state.loco_born != actor.born || state.loco_at < 0 || seconds - state.loco_at > .25) {
        state.loco_born = actor.born;
        state.loco_alpha = 0;
        state.loco_moving = false;
        state.loco_phase = 0;
        state.loco_at = seconds;
        reset_blendspaces();
    }
    const double dt = std::max(0.0, seconds - state.loco_at);
    state.loco_at = seconds;
    const bool moving = eligible && state.gait.moving;
    glm::vec2 raw{};
    if (moving) {
        const float yaw = actor.yaw;
        const glm::vec2 forward{std::sin(yaw), std::cos(yaw)};
        const glm::vec2 right{-std::cos(yaw), std::sin(yaw)};
        const float scale = actor.scale > .05f ? actor.scale : 1.f;
        // m/s -> cm/s; a bigger model takes longer strides, so it reads as a slower input.
        raw = glm::vec2(glm::dot(state.gait.velocity, right), glm::dot(state.gait.velocity, forward)) * (100.f / scale);
    }
    const auto& blend = loco.blend();
    const bool entering = moving && !state.loco_moving;
    // A counter-strafe can cross zero for one tick. Resume the fading gait
    // instead of snapping both feet back to the start of the walk cycle.
    const bool fresh_stride = entering && state.loco_alpha <= 0.f;
    if (fresh_stride) {
        state.phase_adjustment = 0;
        state.recently_left = ~0u;
        state.reselect_after = -1.;
        state.mm_clip = ~0u;
        if (blend.reset_on_enter) state.loco_phase = 0;
        reset_blendspaces();
    }
    if (moving && matcher && !matcher->empty() && (fresh_stride || seconds >= state.mm_next_query)) {
        MotionQuery q{};
        if (state.has_last_pose) {
            std::array<glm::mat4, max_bones> last, prev;
            rig.matrices(state.last_pose, last);
            rig.matrices(state.prev_pose, prev);
            const auto names = rig.names();
            const auto foot = [&](std::string_view name, glm::vec2& point, glm::vec2& speed) {
                const auto it = std::ranges::find(names, name);
                if (it == names.end()) return;
                const auto i = it - names.begin();
                point = glm::vec2(last[i][3]);
                if (state.last_pose_dt > 1e-4)
                    speed = (point - glm::vec2(prev[i][3])) / float(state.last_pose_dt);
            };
            foot("L_Foot", q.foot_l, q.foot_l_vel);
            foot("R_Foot", q.foot_r, q.foot_r_vel);
        }
        q.pelvis_vel = raw;
        q.traj_02 = raw * .2f;
        q.traj_04 = raw * .4f;
        q.crouch = std::clamp(actor.crouch, 0.f, 1.f);
        const float phase = float(state.loco_phase - std::floor(state.loco_phase));
        const auto best = matcher->match(q, state.mm_clip, phase, fresh_stride ? .15f : .20f,
            seconds < state.reselect_after ? state.recently_left : ~0u);
        if (best.valid && (fresh_stride || best.clip != state.mm_clip)) {
            if (fresh_stride) state.loco_phase = best.phase;
            else state.phase_adjustment = std::clamp(std::remainder(best.phase - phase, 1.f), -.08f, .08f);
            state.recently_left = state.mm_clip;
            state.reselect_after = seconds + .25;
            state.mm_clip = best.clip;
        }
        state.mm_next_query = seconds + .12;
    }
    state.loco_moving = moving;
    const float rate = moving ? 1.f / std::max(1e-3f, blend.enter) : -1.f / std::max(1e-3f, blend.exit);
    state.loco_alpha = std::clamp(state.loco_alpha + rate * static_cast<float>(dt), 0.f, 1.f);
    if (!eligible) state.loco_alpha = 0;
    if (state.loco_alpha <= 0) return;

    using Layer = Locomotion::Layer;
    const float c = std::clamp(actor.crouch, 0.f, 1.f);
    auto& layers = state.layers;
    for (auto& layer : layers) layer.clear();
    for (int i = 0; i < 4; ++i) {
        const auto layer = i < 2 ? Layer::legs : Layer::upper;
        const bool crouched = i % 2 == 1;
        const auto& smooth = loco.smoothing(layer, crouched);
        const auto input = state.loco_filter[i].update(seconds, raw, smooth);
        loco.set_weights(layer, crouched, input, state.target);
        const float share = crouched ? c : 1 - c;
        for (const auto& w : state.loco_weights[i].update(state.target, smooth.weight_speed, dt)) {
            if (share * w.weight > 1e-4f) layers[i / 2].push_back({w.clip, share * w.weight, w.rate});
        }
    }
    const auto& legs = layers[0];
    const auto& upper = layers[1];
    // One phase for both layers (sync group RunBase, led by the legs).
    const float stride = std::max(0.f, float(dt * loco.cycle_rate(Layer::legs, legs)));
    // Shorten/lengthen an authored step to regain phase, never reverse it at a zero crossing.
    const float adjustment = std::clamp(state.phase_adjustment * float(1. - std::exp(-dt * 8.)),
                                        -.2f * stride, .25f * stride);
    state.phase_adjustment -= adjustment;
    state.loco_phase += stride + adjustment;
    const float alpha = state.loco_alpha;
    const float a = alpha * alpha * (3 - 2 * alpha); // EAlphaBlendOption::HermiteCubic
    loco.apply(Layer::legs, state.current, rig.animated(), legs, state.loco_phase, a);
    // bot-locomotion-v4: VALORANT's Movement state keeps the Vandal's still UB pose in component space,
    // sways only the gun bone and pulls the hands onto it (Locomotion::upper_body). Rifle hip-fire clips
    // only: ADS and other weapons keep their clip's upper body.
    if (clip.ends_with(":vandal") && loco.has_upper_body()) {
        loco.upper_body(state.current, rig.parents(), rig.animated(), upper, state.loco_phase, actor.crouch, a);
    }
}

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(action);
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, diagnostics;
    const auto status = av::render::cached_compile(shader, sizeof(shader) - 1, "Agent shader", nullptr, nullptr,
                                  entry, profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  &code, &diagnostics);
    if (FAILED(status) && diagnostics) {
        throw std::runtime_error(static_cast<const char*>(diagnostics->GetBufferPointer()));
    }
    require(status, "Compile agent shader");
    return code;
}

ComPtr<ID3D11Buffer> buffer(ID3D11Device* device, unsigned bytes, unsigned flag,
                            const void* contents = nullptr)
{
    const D3D11_BUFFER_DESC desc{bytes, contents ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT,
                                 flag};
    const D3D11_SUBRESOURCE_DATA data{contents};
    ComPtr<ID3D11Buffer> result;
    require(device->CreateBuffer(&desc, contents ? &data : nullptr, &result),
            "Create agent buffer");
    return result;
}

ComPtr<ID3D11ShaderResourceView> texture(ID3D11Device* device, ID3D11DeviceContext* context,
                                        const assets::Texture& input)
{
    if (input.mips.empty()) throw std::runtime_error("Missing agent texture");
    const auto& base = input.mips.front();
    if (input.format == assets::TextureFormat::bc7) {
        if (!base.width || !base.height || base.width > 16384 || base.height > 16384 ||
            (base.width % 4) || (base.height % 4) ||
            input.mips.size() != std::bit_width(std::max(base.width, base.height)))
            throw std::runtime_error("Invalid BC7 agent mip chain");
        const auto format = input.srgb ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM;
        D3D11_TEXTURE2D_DESC desc{base.width, base.height, static_cast<UINT>(input.mips.size()),
            1, format, {1, 0}, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0};
        std::vector<D3D11_SUBRESOURCE_DATA> levels;
        unsigned w = base.width, h = base.height;
        for (const auto& mip : input.mips) {
            const UINT pitch = ((w + 3) / 4) * 16;
            if (mip.width != w || mip.height != h || mip.bytes.size() != std::size_t(pitch)*((h+3)/4))
                throw std::runtime_error("Invalid BC7 agent level");
            levels.push_back({mip.bytes.data(), pitch, 0});
            w = std::max(1u, w/2); h = std::max(1u, h/2);
        }
        ComPtr<ID3D11Texture2D> image;
        ComPtr<ID3D11ShaderResourceView> view;
        const auto start = asset_trace::now();
        require(device->CreateTexture2D(&desc, levels.data(), &image), "Create cooked agent atlas");
        asset_trace::elapsed("texture.agent-bc7-create-cpu", start);
        require(device->CreateShaderResourceView(image.Get(), nullptr, &view), "View cooked agent atlas");
        return view;
    }
    if (input.format != assets::TextureFormat::rgba8 || !base.width || !base.height ||
        base.width > 16384 || base.height > 16384 ||
        base.bytes.size() < std::size_t(base.width) * base.height * 4)
        throw std::runtime_error("Invalid agent RGBA texture");
    const auto format = input.srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
    const D3D11_TEXTURE2D_DESC desc{base.width, base.height, 0, 1, format, {1, 0},
        D3D11_USAGE_DEFAULT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET, 0,
        D3D11_RESOURCE_MISC_GENERATE_MIPS};
    ComPtr<ID3D11Texture2D> image;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture2D(&desc, nullptr, &image), "Create agent atlas");
    require(device->CreateShaderResourceView(image.Get(), nullptr, &view), "Create agent atlas view");
    context->UpdateSubresource(image.Get(), 0, nullptr, base.bytes.data(), base.width * 4, 0);
    context->GenerateMips(view.Get());
    return view;
}

// port: app/site/next/js/CnrSARj_.js (beautified 5706-5743) @f74986c
// port: app/site/next/js/BiMsX6Xn.js (beautified 7011-7046, 8194-8195) @f74986c
std::string advance(Animation& state, const Instance& actor, double seconds, const Rig& rig,
                    std::string_view weapon)
{
    auto gait = advance_gait(state.gait, actor.position, actor.velocity, actor.has_velocity,
        actor.grounded, actor.yaw, actor.crouch, actor.motion, weapon,
        actor.ads || actor.scoped, actor.snapshot_gait, actor.born, actor.id, seconds, rig);
    if (actor.air_phase == 0) return gait;
    // bot-air-anim-v1: drill_body.cpp pose(): low = crouched or a crouch template motion.
    const bool low = actor.crouch > .5f || actor.motion.starts_with("crouch");
    const std::string_view name = actor.air_phase == 1 ? (low ? "crouchJump" : "jump")
        : actor.air_phase == 2 ? (low ? "crouchFall" : "fall") : "land";
    return rig.clip(name, !weapon.empty() && weapon != "melee", actor.ads || actor.scoped);
}

// bot-air-anim-v1: clip time for an air phase, as drill_body.cpp: airTime (+ .05 s jump lead),
// held on the last frame for jump and land; fall loops.
double air_clip_seconds(const Instance& actor, const Rig& rig, std::string_view clip)
{
    double t = actor.air_time + (actor.air_phase == 1 ? .05 : 0.0);
    if (actor.air_phase != 2) t = std::min(t, std::max(0.0, rig.duration(clip) - 1e-3));
    return t;
}

// port: app/site/next/js/CnrSARj_.js (beautified 5630-5703, 5745-5780) @f74986c
const Pose& animate(Animation& state, const Instance& actor, std::string clip,
                    const Rig& rig, double seconds, const Locomotion* loco = nullptr,
                    const MotionMatcher* matcher = nullptr, const Rig* core = nullptr)
{
    if (state.born != actor.born) {
        state.born = actor.born;
        state.last_draw = -1;
        state.fade_start = -1;
        state.clip.clear();
        state.inertializer.reset();
        state.has_last_pose = false;
        state.last_pose_at = -1.;
        state.last_air_phase = 0;
        state.last_turn_transition = 0;
        state.last_crouched = false;
        state.mm_next_query = -1.;
    }
    if (state.last_draw < 0 || seconds - state.last_draw >= .25) {
        state.fade_start = -1;
        state.inertializer.reset();
        state.has_last_pose = false;
    } else if (clip != state.clip) {
        state.previous = state.current;
        state.fade_start = seconds;
    }
    // bot-air-anim-v1: air clips play on the sim's air time with no crouch blend (drill_body.cpp
    // sets crouchBlend 0 in the air; the low variant is already picked by name).
    state.current = state.fixed_seconds >= 0 ? rig.pose(clip, state.fixed_seconds, 0.f)
        : actor.air_phase != 0
        ? rig.pose(clip, air_clip_seconds(actor, rig, clip), 0.f)
        : rig.pose(clip, state.gait.clock, actor.crouch);
    if (state.fade_start >= 0) {
        const auto t = float((seconds - state.fade_start) / .15);
        if (t < 1) {
            state.current = rig.blend(state.previous, state.current, t * t * (3 - 2 * t));
        } else {
            state.fade_start = -1;
        }
    }
    state.used_idle_base = false;
    if (loco) {
        // Not over copycat clips, air clips or the online jump/fall clips.
        const bool eligible = state.fixed_seconds < 0 && actor.air_phase == 0 &&
            (!actor.snapshot_gait || !actor.has_velocity || actor.grounded);
        if (core && eligible && !actor.cc_ms && (state.loco_alpha < 1.f || !state.gait.moving)) {
            // Fade navigation against the same grounded stance at both ends.
            // Never drop to the legacy clip for the last frame of a short step.
            idle_legs(state.current, *core, actor, seconds);
            state.used_idle_base = true;
        }
        apply_locomotion(state, actor, rig, *loco, matcher, seconds, eligible, clip);
    }
    state.clip = std::move(clip);
    state.last_draw = seconds;
    return state.current;
}

Model upload_geometry(ID3D11Device* device, std::span<const Vertex> vertices,
                      std::span<const std::uint16_t> indices, std::vector<glm::mat4> inverse_bind)
{
    Model model;
    model.vertex = buffer(device, unsigned(vertices.size() * sizeof(Vertex)),
                          D3D11_BIND_VERTEX_BUFFER, vertices.data());
    model.index = buffer(device, unsigned(indices.size() * sizeof(std::uint16_t)),
                         D3D11_BIND_INDEX_BUFFER, indices.data());
    model.inverse_bind = std::move(inverse_bind);
    model.index_count = static_cast<unsigned>(indices.size());
    return model;
}

Model upload(ID3D11Device* device, ID3D11DeviceContext* context, Mesh mesh)
{
    Model model = upload_geometry(device, mesh.vertices, mesh.indices, std::move(mesh.inverse_bind));
    model.albedo = texture(device, context, mesh.albedo);
    model.orm = texture(device, context, mesh.orm);
    if (!mesh.normal.mips.empty()) model.normal = texture(device, context, mesh.normal);
    model.blended_indices = mesh.blended_indices;
    if (!mesh.mask.mips.empty()) {
        model.mask = texture(device, context, mesh.mask);
    }
    model.alpha_cutoff = mesh.alpha_cutoff;
    model.double_sided = mesh.double_sided;
    model.head_effect = mesh.head_effect;
    return model;
}

void draw_model(ID3D11DeviceContext* context, const Model& model, bool self_only = false,
                ID3D11BlendState* blend = nullptr, ID3D11DepthStencilState* read_depth = nullptr)
{
    ID3D11ShaderResourceView* images[]{model.albedo.Get(), model.orm.Get(), model.mask.Get(), model.normal.Get()};
    context->PSSetShaderResources(0, 4, images);
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, model.vertex.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(model.index.Get(), DXGI_FORMAT_R16_UINT, 0);
    const unsigned translucent = blend && !self_only ? model.blended_indices : 0;
    context->DrawIndexed(self_only ? model.self_count : model.index_count - translucent,
                         self_only ? model.index_count : 0, 0);
    if (translucent) {
        context->OMSetBlendState(blend, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(read_depth, 0);
        context->DrawIndexed(translucent, model.index_count - translucent, 0);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->OMSetDepthStencilState(nullptr, 0);
    }
}

Model face_mesh(ID3D11Device* device, const fs::path& file)
{
    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;
    const auto scene = assets::load_glb(file);
    for (const auto& node : scene.nodes) {
        if (node.mesh == assets::no_index) {
            continue;
        }
        const auto world = glm::make_mat4(node.world.data());
        for (const auto& part : scene.meshes.at(node.mesh).primitives) {
            if (part.mode != 4 || vertices.size() + part.vertices.size() > 65536 ||
                part.indices.size() % 3 != 0) {
                throw std::runtime_error("Invalid agent effect mesh primitive");
            }
            const auto first = vertices.size();
            for (const auto& source : part.vertices) {
                const auto point = world * glm::vec4(glm::make_vec3(source.position.data()), 1.f);
                vertices.push_back({glm::vec3(point.x, -point.z, point.y) * 100.f,
                    {0, 0, 1}, glm::make_vec2(source.uv1.data()), {}, {1, 0, 0, 0}});
            }
            for (const auto index : part.indices) {
                if (index >= part.vertices.size()) {
                    throw std::runtime_error("Invalid agent effect mesh index");
                }
                indices.push_back(static_cast<std::uint16_t>(first + index));
            }
        }
    }
    if (indices.empty()) {
        throw std::runtime_error("Agent effect mesh contains no triangles");
    }
    Model result;
    result.vertex = buffer(device, unsigned(vertices.size() * sizeof(Vertex)),
                           D3D11_BIND_VERTEX_BUFFER, vertices.data());
    result.index = buffer(device, unsigned(indices.size() * sizeof(std::uint16_t)),
                          D3D11_BIND_INDEX_BUFFER, indices.data());
    result.index_count = static_cast<unsigned>(indices.size());
    return result;
}

ComPtr<ID3D11ShaderResourceView> effect_image(ID3D11Device* device, const fs::path& file,
                                             assets::ImageUsage usage)
{
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() <= 0) {
        throw std::runtime_error("Cannot read agent effect image " + av::path_text(file));
    }
    std::vector<std::byte> raw(static_cast<std::size_t>(input.tellg()));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size()))) {
        throw std::runtime_error("Cannot read agent effect image " + av::path_text(file));
    }
    ComPtr<ID3D11DeviceContext> immediate;
    device->GetImmediateContext(&immediate);
    return texture(device, immediate.Get(), assets::decode_image(raw, av::path_text(file), usage));
}

// A small moving light frustum for the local player. The map's baked lighting stays cached.
struct PlayerShadow {
    struct Constants {
        XMFLOAT4X4 clip_to_light;
        XMFLOAT4 scale;
    };
    static_assert(sizeof(Constants) == 80 && offsetof(Constants, scale) == 64);
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11ShaderResourceView> caster, receiver;
    ComPtr<ID3D11Resource> receiver_texture;
    ComPtr<ID3D11VertexShader> fullscreen;
    ComPtr<ID3D11PixelShader> cutout, resolve, resolve_ms;
    ComPtr<ID3D11SamplerState> compare;
    bool msaa{};

    explicit PlayerShadow(ID3D11Device* gpu)
    {
        const auto vertex = compile("vs_shadow", "vs_5_0");
        require(gpu->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr,
                                        &fullscreen), "Create shadow resolve VS");
        const auto pixel = [&](const char* entry, ComPtr<ID3D11PixelShader>& dest) {
            const auto code = compile(entry, "ps_5_0");
            require(gpu->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(),
                                            nullptr, dest.GetAddressOf()), entry);
        };
        pixel("ps_caster", cutout);
        pixel("ps_shadow", resolve);
        pixel("ps_shadow_ms", resolve_ms);
        constants = buffer(gpu, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER);
        constexpr auto size = self_body::shadow_size;
        const D3D11_TEXTURE2D_DESC desc{size, size, 1, 1, DXGI_FORMAT_R32_TYPELESS, {1, 0},
            D3D11_USAGE_DEFAULT, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE};
        ComPtr<ID3D11Texture2D> texture;
        require(gpu->CreateTexture2D(&desc, nullptr, &texture), "Create player shadow map");
        D3D11_DEPTH_STENCIL_VIEW_DESC dsv{};
        dsv.Format = DXGI_FORMAT_D32_FLOAT;
        dsv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        require(gpu->CreateDepthStencilView(texture.Get(), &dsv, &depth), "Create player shadow DSV");
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R32_FLOAT;
        srv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = 1;
        require(gpu->CreateShaderResourceView(texture.Get(), &srv, &caster), "Create player shadow SRV");
        D3D11_SAMPLER_DESC sampler{};
        sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc = D3D11_COMPARISON_GREATER;
        sampler.MaxAnisotropy = 1;
        require(gpu->CreateSamplerState(&sampler, &compare), "Create player shadow sampler");
    }

    bool bind_receiver(ID3D11Device* gpu, ID3D11DepthStencilView* scene)
    {
        if (!scene) return false;
        ComPtr<ID3D11Resource> texture;
        scene->GetResource(&texture);
        if (texture.Get() == receiver_texture.Get()) return receiver.Get() != nullptr;
        receiver_texture = texture;
        receiver.Reset();
        ComPtr<ID3D11Texture2D> screen;
        if (FAILED(texture.As(&screen))) return false;
        D3D11_TEXTURE2D_DESC desc{};
        screen->GetDesc(&desc);
        if (desc.Format != DXGI_FORMAT_R32_TYPELESS || !(desc.BindFlags & D3D11_BIND_SHADER_RESOURCE))
            return false; // Optional offscreen and test targets may be depth-only.
        msaa = desc.SampleDesc.Count > 1;
        D3D11_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Format = DXGI_FORMAT_R32_FLOAT;
        srv.ViewDimension = msaa ? D3D11_SRV_DIMENSION_TEXTURE2DMS : D3D11_SRV_DIMENSION_TEXTURE2D;
        if (!msaa) srv.Texture2D.MipLevels = 1;
        require(gpu->CreateShaderResourceView(texture.Get(), &srv, &receiver), "Read scene depth for player shadow");
        return true;
    }
};


}

struct Renderer::Data {
    Data(ID3D11Device*, fs::path);
    Model& model(ID3D11DeviceContext*, std::string_view look);
    Animation& animation(const Instance&);
    std::span<const Model> gun(ID3D11DeviceContext*, std::string_view weapon,
                               std::string_view stock_weapon, std::string_view skin,
                               std::optional<glm::vec3>* muzzle = nullptr);

    fs::path folder;
    fs::path root;
    std::map<std::string, fs::path, std::less<>> local_packs;     // <agent>-local.pack: a body with its own rig
    std::map<std::string, fs::path, std::less<>> extracted_packs; // <agent>.pack: a body on the shared rig
    std::map<std::string, fs::path, std::less<>> equipment;
    std::optional<cosmetic::Presentations> skins;
    std::unique_ptr<Rig> motion;
    std::optional<Model> jett_blade;
    std::optional<PlayerShadow> shadow;
    map_detail::Lighting light = default_lighting();
    std::optional<KayoTintTable> tints;
    std::optional<KayoFaceConfig> face_config;
    bool yellow_outline_hdr{};
    Rig rig;
    std::optional<Locomotion> locomotion; // bot-locomotion-v1
    MotionMatcher motion_matcher;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11PixelShader> face_ps;
    ComPtr<ID3D11PixelShader> xray_ps;
    ComPtr<ID3D11PixelShader> ghost_ps; // copycat-ghost-native-v1
    ComPtr<ID3D11VertexShader> glow_vs; // bot-tracking-glow-v1
    ComPtr<ID3D11PixelShader> glow_ps;
    ComPtr<ID3D11RasterizerState> glow_raster;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11SamplerState> gun_sampler;
    unsigned anisotropy{};
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11RasterizerState> gun_raster;
    ComPtr<ID3D11RasterizerState> face_raster;
    ComPtr<ID3D11RasterizerState> local_face_raster;
    ComPtr<ID3D11DepthStencilState> face_depth;
    ComPtr<ID3D11DepthStencilState> xray_depth;
    ComPtr<ID3D11BlendState> face_blend;
    ComPtr<ID3D11Buffer> scene_cb, actor_cb;
    // Stock face projected onto the helmet visor (data/render/agents/kayo-face.json).
    ComPtr<ID3D11ShaderResourceView> face_atlas;
    // Local VALORANT visor mesh and per-state flipbooks (assets-local/agent-effects).
    std::optional<KayoFaceConfig> local_face_config;
    Model face_model;
    ComPtr<ID3D11ShaderResourceView> face_pixel_mask;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>, std::less<>> face_atlases;
    std::map<std::string, Model, std::less<>> models;
    std::map<std::string, Model, std::less<>> face_models;
    std::map<std::string, std::vector<Model>, std::less<>> guns;
    std::map<std::string, std::optional<glm::vec3>, std::less<>> gun_muzzles;
    std::map<unsigned, glm::vec3> muzzles;
    std::map<unsigned, glm::mat4> hands; // raze-bot-anim-v1
    std::set<std::string, std::less<>> looks;
    std::set<std::string, std::less<>> weapons;
    std::unordered_map<unsigned, Animation> animations;
    struct PreparedXray {
        std::size_t index{};
        const Model* model{};
        ActorConstants actor{};
        std::array<glm::mat4, max_bones> joints{};
    };
    std::vector<PreparedXray> xray_cache;
    ActorConstants actor{};
    // copycat-anim-native-v1: app/site/local/copycat-anims/body-clips.mjs, loaded on first use.
    CopycatClips cc;
    // bot-ragdoll-v1: app/site/local/bot-death-clips.json, loaded on first use.
    std::optional<nlohmann::json> death_pack;
    bool death_pack_tried{};
};

namespace {

// A dying body keeps its own animation state, apart from a bot respawned under the same id.
constexpr unsigned corpse_key = 0x80000000u;

unsigned animation_key(const Instance& bot)
{
    return bot.death_seconds >= 0 ? bot.id | corpse_key : bot.id;
}

}

Renderer::Data::Data(ID3D11Device* gpu, fs::path pack_folder)
    : folder(std::move(pack_folder)), rig(folder / "rig.pack"), device(gpu)
{
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.is_regular_file() && entry.path().extension() == ".pack") {
            const auto name = entry.path().stem().string();
            if (name.starts_with("weapon-")) {
                weapons.insert(name.substr(7));
            } else if (name != "rig" && name != "kayo-rig") {
                looks.insert(name);
            }
        }
    }
    const auto vertex = compile("vs", "vs_5_0");
    const auto pixel = compile("ps", "ps_5_0");
    const auto face_pixel = compile("ps_face", "ps_5_0");
    const auto xray_pixel = compile("ps_xray", "ps_5_0");
    const auto ghost_pixel = compile("ps_ghost", "ps_5_0");
    const auto glow_vertex = compile("vs_glow", "vs_5_0");
    const auto glow_pixel = compile("ps_glow", "ps_5_0");
    require(gpu->CreateVertexShader(glow_vertex->GetBufferPointer(), glow_vertex->GetBufferSize(),
                                   nullptr, &glow_vs), "Create agent glow vertex shader");
    require(gpu->CreatePixelShader(glow_pixel->GetBufferPointer(), glow_pixel->GetBufferSize(),
                                  nullptr, &glow_ps), "Create agent glow pixel shader");
    require(gpu->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
                                   nullptr, &vs), "Create agent vertex shader");
    require(gpu->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(),
                                  nullptr, &ps), "Create agent pixel shader");
    require(gpu->CreatePixelShader(face_pixel->GetBufferPointer(), face_pixel->GetBufferSize(),
                                  nullptr, &face_ps), "Create agent face pixel shader");
    require(gpu->CreatePixelShader(xray_pixel->GetBufferPointer(), xray_pixel->GetBufferSize(),
                                  nullptr, &xray_ps), "Create agent xray pixel shader");
    require(gpu->CreatePixelShader(ghost_pixel->GetBufferPointer(), ghost_pixel->GetBufferSize(),
                                  nullptr, &ghost_ps), "Create agent ghost pixel shader");
    const D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position)},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv)},
        {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, offsetof(Vertex, joints)},
        {"BLENDWEIGHT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, weights)},
    };
    require(gpu->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
        vertex->GetBufferPointer(), vertex->GetBufferSize(), &layout), "Create agent input layout");
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_ANISOTROPIC;
    sampling.MaxAnisotropy = 4;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    require(gpu->CreateSamplerState(&sampling, &sampler), "Create agent sampler");
    sampling.AddressU = sampling.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    require(gpu->CreateSamplerState(&sampling, &gun_sampler), "Create agent weapon sampler");
    D3D11_RASTERIZER_DESC state{};
    state.FillMode = D3D11_FILL_SOLID;
    state.CullMode = D3D11_CULL_BACK;
    state.DepthClipEnable = TRUE;
    state.MultisampleEnable = TRUE;
    require(gpu->CreateRasterizerState(&state, &raster), "Create agent rasterizer");
    state.CullMode = D3D11_CULL_FRONT; // bot-tracking-glow-v1: BackSide shell
    require(gpu->CreateRasterizerState(&state, &glow_raster), "Create agent glow rasterizer");
    state.CullMode = D3D11_CULL_BACK;
    state.CullMode = D3D11_CULL_NONE;
    require(gpu->CreateRasterizerState(&state, &gun_raster), "Create agent weapon rasterizer");
    // The local visor mesh keeps its source winding, so it draws both sides without bias.
    require(gpu->CreateRasterizerState(&state, &local_face_raster), "Create local agent face rasterizer");
    state.CullMode = D3D11_CULL_BACK;
    state.DepthBias = -16;
    state.SlopeScaledDepthBias = -1.0f;
    state.DepthClipEnable = TRUE;
    state.MultisampleEnable = TRUE;
    require(gpu->CreateRasterizerState(&state, &face_raster), "Create agent face rasterizer");
    D3D11_DEPTH_STENCIL_DESC depth_desc{};
    depth_desc.DepthEnable = TRUE;
    depth_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depth_desc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(gpu->CreateDepthStencilState(&depth_desc, &face_depth), "Create agent face depth");
    D3D11_DEPTH_STENCIL_DESC xray_depth_desc{};
    xray_depth_desc.DepthEnable = FALSE;
    xray_depth_desc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    xray_depth_desc.DepthFunc = D3D11_COMPARISON_ALWAYS;
    require(gpu->CreateDepthStencilState(&xray_depth_desc, &xray_depth), "Create agent xray depth");
    D3D11_BLEND_DESC blend_desc{};
    blend_desc.RenderTarget[0].BlendEnable = TRUE;
    blend_desc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blend_desc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blend_desc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blend_desc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blend_desc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(gpu->CreateBlendState(&blend_desc, &face_blend), "Create agent face blend");
    scene_cb = buffer(gpu, sizeof(SceneConstants), D3D11_BIND_CONSTANT_BUFFER);
    actor_cb = buffer(gpu, sizeof(ActorConstants), D3D11_BIND_CONSTANT_BUFFER);
}

Animation& Renderer::Data::animation(const Instance& bot)
{
    const auto key = animation_key(bot);
    auto [entry, created] = animations.try_emplace(key);
    if (created) {
        entry->second.gait.at = -1;
        if (key != bot.id) {
            // The dying body starts from the live model's last pose (aimPoseFadeBegin).
            const auto live = animations.find(bot.id);
            if (live != animations.end() && live->second.born == bot.born) {
                entry->second = live->second;
            }
        }
    }
    return entry->second;
}

// port: app/site/next/js/CnrSARj_.js (beautified 5162-5203) @f74986c
Model& Renderer::Data::model(ID3D11DeviceContext* context, std::string_view look)
{
    // Bot selection and seeds keep the upstream Clove id. Only local mesh lookup
    // uses the exported Smonk name; a missing/invalid local pack still loads stock Clove.
    const auto local_look = look == "clove" ? std::string_view{"smonk"} : look;
    if (const auto file = local_packs.find(local_look); file != local_packs.end()) {
        if (auto it = models.find(local_look); it != models.end()) return it->second;
        const auto load = [&](const fs::path& path) {
            auto pack = assets::read_pack(path);
            auto local = std::make_unique<Rig>(pack);
            local->map_from(rig);
            std::optional<Model> blade;
            if (local_look == "jett" && local->has_clip("ABTP_Wushu_S0_X_Idle")) {
                auto parts = local->weapon(pack, "blade");
                blade = upload(device.Get(), context, std::move(parts.at(0)));
            }
            auto mesh = local->mesh(std::move(pack));
            const bool waist = self_body::has_waist_profile(local_look, true);
            const auto self = local->self_body_indices(mesh, waist);
            mesh.indices.insert(mesh.indices.end(), self.begin(), self.end());
            auto body = upload(device.Get(), context, std::move(mesh));
            body.waist_profile = waist;
            body.self_count = static_cast<unsigned>(self.size());
            body.index_count -= body.self_count;
            body.rig = std::move(local);
            if (blade) jett_blade = std::move(blade);
            return body;
        };
        try {
            const auto& original = file->second;
            const auto cooked = original.parent_path() / ".bcn-cache" / original.filename();
            // The cooked source_key is the original pack checksum. Never select by timestamp alone.
            const auto* toggle = std::getenv("AIMVAL_AGENT_BCN");
            if (!toggle || std::string_view(toggle) != "0") {
                std::ifstream cache(cooked, std::ios::binary);
                if (cache) {
                    std::array<char, 36> src{}, dst{};
                    std::ifstream source(original, std::ios::binary);
                    if (source.read(src.data(), src.size()) && cache.read(dst.data(), dst.size()) &&
                        std::string_view(src.data(), 8) == "AIMVALPK" &&
                        std::string_view(dst.data(), 8) == "AIMVALPK" &&
                        std::equal(src.begin()+28, src.end(), dst.begin()+12)) {
                        try { return models.emplace(local_look, load(cooked)).first->second; }
                        catch (const std::exception& e) {
                            av::log(LogLevel::warning, std::string("Cooked agent unavailable: ") + e.what());
                        }
                    }
                }
            }
            return models.emplace(local_look, load(original)).first->second;
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, "Local " + file->first + " unavailable: " + e.what());
            local_packs.erase(file);
        }
    }
    const auto load = [&](std::string_view id) -> Model& {
        if (const auto found = models.find(id); found != models.end()) return found->second;
        auto mesh = rig.mesh(folder / (std::string(id) + ".pack"));
        auto projected = face_config && id == "kayo"
            ? build_visor_face(mesh, rig.head(), *face_config) : std::nullopt;
        if (projected) {
            face_models.emplace(id, upload_geometry(device.Get(), projected->vertices,
                                                     projected->indices, mesh.inverse_bind));
        }
        // Both views share the skinned vertices, textures and animation rig.
        const bool waist = self_body::has_waist_profile(id, false);
        const auto self = rig.self_body_indices(mesh, waist);
        mesh.indices.insert(mesh.indices.end(), self.begin(), self.end());
        auto model = upload(device.Get(), context, std::move(mesh));
        model.waist_profile = waist;
        model.self_count = static_cast<unsigned>(self.size());
        model.index_count -= model.self_count;
        return models.emplace(id, std::move(model)).first->second;
    };
    // A local pack from assets-local replaces the stock KAY/O body, or adds an agent that has no
    // upstream body (Hush). Without a readable pack, that agent draws as the default look.
    if (const auto local = extracted_packs.find(look); local != extracted_packs.end()) {
        if (const auto found = models.find(look); found != models.end()) {
            return found->second;
        }
        try {
            return models.emplace(look, upload(device.Get(), context, rig.mesh(local->second))).first->second;
        } catch (const std::exception& error) {
            av::log(av::LogLevel::warning, std::string("Could not load optional agent: ") + error.what());
            extracted_packs.erase(local);
            if (look == "kayo") {
                local_face_config.reset();
            } else if (const auto listed = looks.find(look); listed != looks.end()) {
                looks.erase(listed);
            }
        }
    }
    if (look == "smonk" && !looks.contains(look) && looks.contains("clove")) look = "clove";
    if (!looks.contains(look)) {
        look = "default";
    }
    return load(look);
}

std::span<const Model> Renderer::Data::gun(ID3D11DeviceContext* context, std::string_view weapon,
                                           std::string_view stock_weapon, std::string_view skin,
                                           std::optional<glm::vec3>* muzzle)
{
    const auto choices = weapon == "tourdeforce" ? tour_de_force_models(weapons)
        : std::array{resolve_skin_pack(weapons, skin, weapon, stock_weapon),
                     resolve_weapon_pack(weapons, stock_weapon, weapon)};
    for (const auto id : choices) {
        if (id.empty()) continue;
        auto [entry, inserted] = guns.try_emplace(std::string(id));
        if (inserted) {
            if (const auto file = equipment.find(id); file != equipment.end()) {
                try {
                    const auto pack = assets::read_pack(file->second);
                    auto motion = std::make_shared<Rig>(pack);
                    if (!motion->equipment_for(rig, id)) throw std::runtime_error("Mismatched weapon rig");
                    auto mesh = motion->mesh(pack);
                    auto model = upload(device.Get(), context, std::move(mesh));
                    model.rig = std::move(motion);
                    entry->second.push_back(std::move(model));
                } catch (const std::exception& e) {
                    av::log(LogLevel::warning, "S0 " + std::string(id) + " unavailable: " + e.what());
                }
            }
        }
        if (inserted && entry->second.empty()) {
            try {
                auto meshes = rig.weapon(folder / ("weapon-" + std::string(id) + ".pack"));
                gun_muzzles[std::string(id)] = weapon_muzzle(meshes);
                for (auto& mesh : meshes) {
                    entry->second.push_back(upload(device.Get(), context, std::move(mesh)));
                }
            } catch (const std::exception& error) {
                entry->second.clear();
                av::log(av::LogLevel::warning,
                        "Could not load 3P weapon " + std::string(id) + ": " + error.what());
            }
        }
        if (!entry->second.empty()) {
            if (muzzle) *muzzle = gun_muzzles[std::string(id)];
            return entry->second;
        }
    }
    return {};
}

Renderer::Renderer(ID3D11Device* device, const fs::path& root)
{
    const auto folder = find_packs(root);
    if (!folder.empty() && fs::is_regular_file(folder / "default.pack")) {
        data_ = std::make_unique<Data>(device, folder);
        data_->root = root;
        // bot-locomotion-v1: data/agents/bot-locomotion.json next to the exe or in a parent folder.
        for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
            const auto file = dir / "data" / "agents" / "bot-locomotion.json";
            if (fs::is_regular_file(file)) {
                try {
                    data_->locomotion = Locomotion::load(file);
                    if (data_->locomotion) {
                        data_->motion_matcher.build(data_->locomotion->build_motion_features(data_->rig));
                        av::log(av::LogLevel::info, "Bot locomotion: " +
                            std::to_string(data_->locomotion->clip_count(Locomotion::Layer::legs)) + " leg / " +
                            std::to_string(data_->locomotion->clip_count(Locomotion::Layer::upper)) + " upper clips, " +
                            std::to_string(data_->motion_matcher.size()) + " match frames from " + av::path_text(file));
                    }
                } catch (const std::exception& e) {
                    av::log(av::LogLevel::warning, std::string("Bot locomotion: ") + e.what());
                }
                break;
            }
            if (dir == dir.root_path()) break;
        }
        if (const auto* hdr = std::getenv("render.yellow_outline_hdr")) {
            data_->yellow_outline_hdr = std::string_view(hdr) == "1";
        }
        if (find_kayo_tints_file(root)) {
            data_->tints = load_kayo_tints(root);
        }
        if (find_kayo_face_file(root)) {
            auto face = load_kayo_face_config(root);
            if (const auto atlas_file = find_kayo_face_atlas(root, face.atlas_path)) {
                std::ifstream input(*atlas_file, std::ios::binary | std::ios::ate);
                if (input) {
                    const auto size = static_cast<std::size_t>(input.tellg());
                    std::vector<std::byte> raw(size);
                    input.seekg(0);
                    if (input.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(size))) {
                        const auto decoded = assets::decode_image(raw, face.atlas_path, assets::ImageUsage::color);
                        ComPtr<ID3D11DeviceContext> immediate;
                        device->GetImmediateContext(&immediate);
                        data_->face_atlas = texture(device, immediate.Get(), decoded);
                        data_->face_config = std::move(face);
                    }
                }
            }
        }
        const auto layers = FileLayers::upward(root);
        const auto register_equipment = [&](std::string_view id) {
            if (const auto file = layers.resolve("content/equipment/weapon-" + std::string(id) + ".pack")) {
                data_->equipment.emplace(id, *file);
                data_->weapons.emplace(id);
            }
        };
        for (auto id : stock_guns) register_equipment(id);
        register_equipment("melee");
        register_equipment("tourdeforce");
        try { data_->skins.emplace(layers); }
        catch (const std::exception& e) { av::log(LogLevel::warning, std::string("Optional 3P skins: ")+e.what()); }
        for (const std::string id : {"jett", "neon", "chamber", "reyna", "iso", "raze", "cypher", "smonk"}) {
            if (const auto file = layers.resolve("content/agents/" + id + "-local.pack"))
                data_->local_packs.emplace(id, *file);
        }
        if (const auto file = layers.resolve("content/agents/core-motion.pack")) {
            try {
                const auto pack = assets::read_pack(*file);
                auto motion = std::make_unique<Rig>(pack);
                if (!motion->same_skeleton(data_->rig))
                    throw std::runtime_error("Core motion skeleton mismatch");
                const auto item = std::ranges::find_if(pack.blobs, [](const auto& b) { return b.name == "locomotion.json"; });
                if (item == pack.blobs.end()) throw std::runtime_error("Missing locomotion table");
                const auto* begin = reinterpret_cast<const char*>(item->bytes.data());
                data_->locomotion = Locomotion::from_json(nlohmann::json::parse(begin, begin + item->bytes.size()));
                data_->motion_matcher.build(data_->locomotion->build_motion_features(data_->rig));
                data_->motion = std::move(motion);
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, std::string("Local locomotion unavailable: ") + e.what());
            }
        }
        for (const auto id : extracted_agents) {
            const auto name = std::string(id) + ".pack";
            if (const auto file = layers.resolve(fs::path("content/agents") / name)) {
                data_->extracted_packs.emplace(id, *file);
            } else if (id != "kayo" && data_->looks.contains(id)) {
                data_->extracted_packs.emplace(id, folder / name);
            }
        }
        if (const auto file = find_kayo_face_atlas(root, "agent-effects/kayo-face.json")) {
            try {
                auto face = read_kayo_face_config(*file);
                const auto required = [&](const std::string& name) {
                    const auto file = find_kayo_face_atlas(root, name);
                    if (!file) {
                        throw std::runtime_error("Missing agent effect asset " + name);
                    }
                    return *file;
                };
                if (!face.mesh_path.empty()) {
                    data_->face_model = face_mesh(device, required(face.mesh_path));
                    if (!face.pixel_mask_path.empty()) {
                        data_->face_pixel_mask = effect_image(
                            device, required(face.pixel_mask_path), assets::ImageUsage::linear);
                    }
                    for (const auto& state : face.states) {
                        if (state.visible && !data_->face_atlases.contains(state.atlas_path)) {
                            data_->face_atlases.emplace(state.atlas_path, effect_image(device,
                                required(state.atlas_path), data_->face_pixel_mask
                                    ? assets::ImageUsage::linear : assets::ImageUsage::color));
                        }
                    }
                    data_->local_face_config = std::move(face);
                }
            } catch (const std::exception& error) {
                av::log(av::LogLevel::warning, error.what());
            }
        }
        return;
    }
    // Without the rig and default packs every humanoid bot falls back to hitbox shapes.
    if (folder.empty()) {
        av::log(av::LogLevel::warning, "Agent packs are missing from " +
            av::path_text(pack_root(root) / "agents") + "; run aimval_import --agents");
    } else {
        av::log(av::LogLevel::warning, "Agent default pack is missing: " +
            av::path_text(folder / "default.pack") + "; run aimval_import --agents");
    }
}

Renderer::~Renderer() = default;

bool Renderer::available() const
{
    return bool(data_);
}

void Renderer::reset()
{
    if (data_) {
        data_->animations.clear();
        data_->muzzles.clear();
    }
}

std::optional<glm::mat4> Renderer::hand(unsigned id) const
{
    if (!data_) return std::nullopt;
    const auto it = data_->hands.find(id);
    return it == data_->hands.end() ? std::nullopt : std::optional(it->second);
}

std::optional<glm::vec3> Renderer::muzzle(unsigned id) const
{
    if (!data_) return std::nullopt;
    const auto it = data_->muzzles.find(id);
    return it == data_->muzzles.end() ? std::nullopt : std::optional(it->second);
}

// copycat-anim-native-v1 (port: CnrSARj_.js aimCopycatMotion, copycat-anim-v1/v2, copycat-reyna-iso-v1..v3):
// the VALORANT clip for a copycat's recorded movement state and its clip time. Clips come from the web's
// app/site/local/copycat-anims/body-clips.mjs (registered like the web: entry base + track, ground -.02).
// The web blends the two nearest direction clips; here the nearer one plays.
std::optional<std::pair<std::string, double>> copycat_clip(Rig& rig, const fs::path& root, CopycatClips& cc, const Instance& bot,
                                                           glm::vec2 velocity, bool moving, double clock,
                                                           bool armed)
{
    if (!cc.tried) {
        cc.tried = true;
        std::vector<fs::path> candidates;
        if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
            candidates.push_back(fs::path(upstream) / "app" / "site" / "local" / "copycat-anims" / "body-clips.mjs");
            candidates.push_back(fs::path(upstream) / "site" / "local" / "copycat-anims" / "body-clips.mjs");
        }
        for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
            candidates.push_back(dir / "original" / "app" / "site" / "local" / "copycat-anims" / "body-clips.mjs");
            if (dir == dir.root_path()) break;
        }
        for (const auto& file : candidates) {
            std::error_code error;
            if (!fs::is_regular_file(file, error)) continue;
            try {
                std::ifstream in(file, std::ios::binary);
                std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
                const auto open = text.find('{', text.find("copycatAnimClips"));
                const auto close = text.rfind('}');
                if (open == std::string::npos || close == std::string::npos || close < open) break;
                const auto pack = nlohmann::json::parse(text.substr(open, close - open + 1));
                const auto& tracks = pack.at("tracks");
                for (const auto& [name, entry] : pack.at("entries").items()) {
                    const auto& track = tracks.at(entry.at("track").get<std::string>());
                    nlohmann::json clip{{"base", entry.at("base")}, {"moving", track.at("moving")},
                                        {"t", track.at("t")}, {"q", track.at("q")},
                                        {"frames", track.at("frames")}, {"duration", track.at("duration")}};
                    rig.add_clip(name, clip, -.02f);
                    cc.length[name] = track.value("length", track.at("duration").get<double>());
                }
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, std::string("Copycat clips: ") + e.what());
            }
            break;
        }
    }
    if (cc.length.empty()) return std::nullopt;
    const int ms = bot.cc_ms;
    if (ms < 1 || ms > 10 || ms == 7) return std::nullopt;
    const double mst = std::max(0.0, bot.cc_mst);
    const float sp = glm::length(velocity);
    const double yaw = bot.yaw, sn = std::sin(yaw), cs = std::cos(yaw);
    const double angle = sp > .3f ? std::atan2(velocity.y * sn - velocity.x * cs, velocity.x * sn + velocity.y * cs) : 0.0;
    constexpr double pi = std::numbers::pi;
    static const std::vector<std::pair<double, const char*>> dir8{{-pi, "S"}, {-pi * .75, "SW"}, {-pi * .5, "W"},
        {-pi * .25, "NW"}, {0, ""}, {pi * .25, "NE"}, {pi * .5, "E"}, {pi * .75, "SE"}, {pi, "S"}};
    static const std::vector<std::pair<double, const char*>> dir4{{-pi, "S"}, {-pi * .5, "W"}, {0, ""},
        {pi * .5, "E"}, {pi, "S"}};
    const auto named = [&](const std::string& key) -> std::string {
        // copycat-hitbox-v1: web suffix rule (TQ[key+suffix] ? suffix : ''), ADS included, like
        // drill_body.cpp so the drawn head and the head hitbox play the same clip.
        if (!armed) return key;
        const std::string full = key + (bot.ads ? ":vandal:ads" : ":vandal");
        return cc.length.contains(full) ? full : key;
    };
    const auto pick = [&](const char* fam, const std::vector<std::pair<double, const char*>>& dirs) {
        std::size_t j = 0;
        while (j < dirs.size() - 2 && angle > dirs[j + 1].first) ++j;
        const auto& a = dirs[j];
        const auto& b = dirs[j + 1];
        const double w = (angle - a.first) / (b.first - a.first);
        return named(std::string(fam) + (w < .5 ? a.second : b.second));
    };
    const auto end = [&](const std::string& name) {
        const auto it = cc.length.find(name);
        return std::max(0.0, (it != cc.length.end() ? it->second : 0.0) - 1e-4);
    };
    std::string clip;
    double t = 0;
    if (ms == 1) {
        if (sp < 1 || !moving) return std::nullopt;
        clip = pick("ccSprint", dir8);
        t = clock * 5.4 / 7.8;
    } else if (ms == 2) {
        clip = pick("ccSlide", dir8);
        t = std::min({mst, .75, end(clip)});
    } else if (ms == 3) {
        clip = pick("ccDash", dir8);
        t = std::min(mst, end(clip));
    } else if (ms == 4) {
        clip = named("ccUpdraft");
        t = std::min(mst, end(clip));
    } else if (ms == 5) {
        clip = named(bot.crouch >= .5f ? "ccCrouchGlide" : "ccGlide");
        t = mst;
    } else if (ms == 6) {
        clip = pick("ccJump", dir4);
        t = std::min(mst + .05, end(clip));
    } else if (ms == 8) {
        const auto s0it = cc.length.find("ccDismissStart");
        const double s0 = s0it != cc.length.end() ? s0it->second : 1.43;
        if (sp > 1.5f) { clip = pick("ccDismiss", dir4); t = std::min(mst, end(clip)); }
        else if (mst < s0) { clip = named("ccDismissStart"); t = mst; }
        else { clip = named("ccDismissIdle"); t = mst - s0; }
    } else if (ms == 9) {
        clip = named("ccDismissEnd");
        t = std::min(mst, end(clip));
    } else if (ms == 10) {
        if (sp > 1) return std::nullopt;
        clip = named("ccIsoCast");
        t = std::min(mst, end(clip));
    }
    if (clip.empty() || !rig.has_clip(clip)) return std::nullopt;
    return std::pair{clip, t};
}

// port: app/site/local/bot-ragdoll.mjs (loadPack, pickDeathClip, clipKey)
std::optional<DeathClip> Renderer::death_clip(std::string_view region, std::string_view side,
                                              double damage)
{
    if (!data_) {
        return std::nullopt;
    }
    auto& d = *data_;
    if (!d.death_pack_tried) {
        d.death_pack_tried = true;
        std::vector<fs::path> candidates;
        if (const auto* upstream = _wgetenv(L"AIMVAL_UPSTREAM"); upstream && *upstream) {
            candidates.push_back(fs::path(upstream) / "app" / "site" / "local" / "bot-death-clips.json");
            candidates.push_back(fs::path(upstream) / "site" / "local" / "bot-death-clips.json");
        }
        for (auto dir = d.root; !dir.empty(); dir = dir.parent_path()) {
            candidates.push_back(dir / "original" / "app" / "site" / "local" / "bot-death-clips.json");
            if (dir == dir.root_path()) {
                break;
            }
        }
        for (const auto& file : candidates) {
            std::error_code error;
            if (!fs::is_regular_file(file, error)) {
                continue;
            }
            try {
                d.death_pack = read_json(file);
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, std::string("Bot death clips: ") + e.what());
            }
            break;
        }
    }
    if (!d.death_pack) {
        return std::nullopt;
    }
    const auto& pack = *d.death_pack;
    const auto& clips = pack.at("clips");
    // BaseDeathReactions, Normal category (the other rows are explosions / falls / special cases)
    const nlohmann::json* best = nullptr;
    const nlohmann::json* first = nullptr;
    for (const auto& row : pack.at("rules")) {
        if (row.value("category", "") != "Normal" || row.value("region", "") != region ||
            row.value("dir", "") != side || !clips.contains(row.value("clip", ""))) {
            continue;
        }
        if (!first) {
            first = &row;
        }
        const double min_damage = row.value("minDamage", 0.0);
        if (damage >= min_damage && (!best || min_damage >= best->value("minDamage", 0.0))) {
            best = &row;
        }
    }
    const auto* chosen = best ? best : first;
    const std::string id = chosen ? chosen->value("clip", "") : std::string("BodyN_Small");
    if (!clips.contains(id)) {
        return std::nullopt;
    }
    const auto& clip = clips.at(id);
    DeathClip result{"death" + id};
    try {
        // patch-bot-ragdoll.cjs register: ground -.02 for every death clip.
        d.rig.add_clip(result.key, clip, -.02f);
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, "Bot death clip " + id + ": " + e.what());
        return std::nullopt;
    }
    const double frames = clip.at("frames").get<double>();
    const double duration = clip.at("duration").get<double>();
    result.hold = std::max(0.0, (frames - 1) / frames * duration - 1e-4);
    result.settle = clip.contains("settle") && clip.at("settle").is_number()
        ? clip.at("settle").get<double>() : duration;
    return result;
}

bool Renderer::add_clip(const std::string& key, const nlohmann::json& clip)
{
    if (!data_) {
        return false;
    }
    try {
        data_->rig.add_clip(key, clip, -.02f);
        return true;
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, "Finisher clip " + key + ": " + e.what());
        return false;
    }
}

void Renderer::set_map(std::string_view id)
{
    if (!data_) {
        return;
    }
    data_->light = default_lighting();
    if (id.empty()) {
        return;
    }
    const auto relative = fs::path("aim-maps") / (std::string(id) + ".lights.json");
    for (auto dir = data_->root; !dir.empty(); dir = dir.parent_path()) {
        if (const auto file = FileLayers::from_content(dir).resolve(relative)) {
            data_->light = map_detail::read_lighting(read_json(*file));
            return;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
}

void Renderer::draw_xray_overlay(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                 unsigned width, unsigned height)
{
    if (!data_ || data_->xray_cache.empty()) return;
    auto& d = *data_;
    context->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(d.raster.Get());
    context->IASetInputLayout(d.layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(d.vs.Get(), nullptr, 0);
    context->PSSetShader(d.xray_ps.Get(), nullptr, 0);
    ID3D11Buffer* constants[]{d.scene_cb.Get(), d.actor_cb.Get()};
    context->VSSetConstantBuffers(0, 2, constants);
    context->PSSetConstantBuffers(0, 2, constants);
    context->PSSetSamplers(0, 1, d.sampler.GetAddressOf());
    context->OMSetDepthStencilState(d.xray_depth.Get(), 0);
    context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
    for (const auto& x : d.xray_cache) {
        if (!x.model) continue;
        context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &x.actor, 0, 0);
        draw_model(context, *x.model);
    }
    context->OMSetDepthStencilState(nullptr, 0);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->PSSetShader(d.ps.Get(), nullptr, 0);
}

void Renderer::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                    ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                    const MapCamera& camera, const MapEnvironment& environment, bool mapped,
                    double seconds, std::span<const Instance> instances, unsigned anisotropy)
{
    if (!data_) {
        return;
    }
    data_->xray_cache.clear();
    if (instances.empty()) {
        return;
    }
    auto& d = *data_;
    if (d.skins) d.skins->begin_frame();
    d.muzzles.clear();
    d.hands.clear();
    if (d.anisotropy != anisotropy) {
        set_texture_filter(d.device.Get(), d.sampler, anisotropy);
        set_texture_filter(d.device.Get(), d.gun_sampler, anisotropy);
        d.anisotropy = anisotropy;
    }
    const auto fwd = map_forward(camera.yaw, camera.pitch);
    auto view = XMMatrixLookToRH(XMVectorSet(camera.eye[0], camera.eye[1], camera.eye[2], 1),
        XMVectorSet(fwd[0], fwd[1], fwd[2], 0), XMVectorSet(0, 1, 0, 0));
    if (camera.roll != 0) {
        view = view * XMMatrixRotationZ(camera.roll);
    }
    const auto tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = XMMatrixPerspectiveFovRH(std::atan(tan_y) * 2,
                                                     float(width) / height, .1f, 200);
    BoundingFrustum local, frustum;
    BoundingFrustum::CreateFromMatrix(local, projection, true);
    local.Transform(frustum, XMMatrixInverse(nullptr, view));
    // port: app/site/next/js/BiMsX6Xn.js (beautified 37000-37030) @f74986c
    const float gain = mapped ? .32f : .48f;
    const auto& light = d.light;
    const float sun_gain = gain * light.sun.intensity * environment.key;
    const float hemi = light.sky.intensity * environment.ambient;
    const auto rgba = [](const std::array<float, 3>& rgb, float scale, float w) {
        return XMFLOAT4(rgb[0] * scale, rgb[1] * scale, rgb[2] * scale, w);
    };
    SceneConstants scene{{}, {camera.eye[0], camera.eye[1], camera.eye[2], self_body::eye_clip_radius},
        rgba(light.sun.direction, 1, 0), rgba(light.sun.color, sun_gain, gain),
        rgba(light.sky.color, hemi, mapped ? .32f : 1.15f), {},
        rgba(light.sky.color, 1, mapped ? 1.f : 0.f), rgba(light.sun.color, 1, 0)};
    XMStoreFloat4x4(&scene.view_projection, view * projection);
    context->UpdateSubresource(d.scene_cb.Get(), 0, nullptr, &scene, 0, 0);

    context->OMSetRenderTargets(1, &target, depth);
    context->OMSetDepthStencilState(nullptr, 0);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    const D3D11_VIEWPORT viewport{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetState(d.raster.Get());
    context->IASetInputLayout(d.layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(d.vs.Get(), nullptr, 0);
    context->PSSetShader(d.ps.Get(), nullptr, 0);
    ID3D11Buffer* constants[]{d.scene_cb.Get(), d.actor_cb.Get()};
    context->VSSetConstantBuffers(0, 2, constants);
    context->PSSetConstantBuffers(0, 2, constants);
    const auto prepare_actor = [&](const Instance& bot, Animation& animation, const Model*& out_model,
                                   ActorConstants& out_actor,
                                   std::array<glm::mat4, max_bones>& out_joints) -> bool {
        const bool dying = bot.death_seconds >= 0;
        std::string clip;
        if (dying) {
            // bot-ragdoll-v1: jQ(mesh, sec, key) with no crouch and no aim pitch.
            clip = std::string(bot.death_clip);
            animation.gait.clock = bot.death_seconds;
            animation.gait.at = seconds;
            animation.fixed_seconds = -1; // bot-death-air-v1: not a copied copycat clip time
        } else {
            const auto weapon = bot.blades_active ? std::string_view{} : bot.weapon == "tourdeforce" ?
                tour_de_force_pose(d.weapons) : resolve_weapon_pack(d.weapons, bot.weapon, bot.stock_weapon);
            const glm::vec3 last_position = animation.gait.position;
            const double last_at = animation.gait.at;
            const bool same_life = animation.gait.born == bot.born;
            const auto jump = glm::length(bot.position - last_position);
            if (!same_life || animation.look != bot.look || !(jump < 3.f) ||
                !(seconds >= last_at && seconds - last_at < .25) || !std::isfinite(bot.yaw)) {
                animation = {};
                animation.look = bot.look;
            }
            if (!std::isfinite(seconds) || !std::isfinite(bot.yaw) ||
                !std::isfinite(glm::length(bot.position))) return false;
            clip = advance(animation, bot, seconds, d.rig, weapon);
            animation.fixed_seconds = -1;
            if (bot.cc_ms != 0) {
                glm::vec2 velocity{};
                if (bot.cc_has_velocity) velocity = bot.cc_velocity;
                else if (bot.has_velocity) velocity = {bot.velocity.x, bot.velocity.z};
                else if (same_life && seconds > last_at && seconds - last_at < .25)
                    velocity = glm::vec2(bot.position.x - last_position.x, bot.position.z - last_position.z)
                        / float(seconds - last_at);
                if (auto cc = copycat_clip(d.rig, d.root, d.cc, bot, velocity, animation.gait.moving, animation.gait.clock,
                                           !weapon.empty() && weapon != "melee")) {
                    clip = std::move(cc->first);
                    animation.fixed_seconds = cc->second;
                }
            }
        }
        // port: app/site/next/js/CnrSARj_.js (beautified 6388-6389, 6722-6744) @f74986c
        const BoundingSphere bounds{{bot.position.x, bot.position.y + bot.scale, bot.position.z},
                                    2 * bot.scale};
        if (!bot.local_player && !frustum.Intersects(bounds)) {
            return false;
        }
        // raze-bot-anim-v1: the sim's layered Raze pose (same one the hitboxes use), no clip fade.
        if (bot.local_pose && !dying) {
            const auto& lp = *bot.local_pose;
            animation.current = d.rig.with_joints(lp.bones, lp.translations, lp.rotations, lp.ground);
            animation.clip = "raze-live";
            animation.last_draw = seconds;
            animation.fade_start = -1;
            animation.born = bot.born;
        }
        if (animation.last_draw < 0 || animation.born != bot.born || seconds < animation.last_draw) {
            animation.planted_turn.reset(bot.yaw, seconds);
            animation.hit_at = -1.;
            animation.last_hurt = bot.hurt.serial;
        } else {
            const bool fresh = bot.hurt.serial && bot.hurt.serial != animation.last_hurt;
            if (fresh) animation.last_hurt = bot.hurt.serial;
            if ((fresh || bot.hit || bot.health < animation.health) &&
                (animation.hit_at < 0. || seconds - animation.hit_at >= .18)) {
                const auto cue = fresh ? bot.hurt : av::anim::HitCue{};
                animation.hit_clip = av::anim::reaction(cue.region, av::anim::side(cue, bot.yaw),
                                                        animation.hit_variant++);
                animation.hit_at = seconds;
            }
        }
        animation.health = bot.health;
        auto pose = bot.local_pose && !dying ? animation.current
            : animate(animation, bot, std::move(clip), d.rig, seconds,
                      d.locomotion && !dying ? &*d.locomotion : nullptr,
                      d.motion_matcher.empty() ? nullptr : &d.motion_matcher, d.motion.get());
        if (!dying && !bot.local_pose && !bot.cc_ms && !bot.blades_active &&
            bot.cast.empty() && bot.weapon != "bladestorm" && bot.ghost < 0) {
            const auto parts = d.gun(context, bot.weapon, bot.stock_weapon, bot.skin);
            if (!parts.empty() && parts.front().rig) {
                const auto& rig = *parts.front().rig;
                const auto* skin = d.skins ? d.skins->get(d.device.Get(), bot.skin, bot.weapon, rig).first : nullptr;
                equipment_pose(pose, animation.weapon, rig, bot, seconds,
                               animation.loco_at == seconds ? animation.loco_phase : -1.,
                               skin ? std::optional<std::string_view>{skin->grip} : std::nullopt,
                               animation.loco_at == seconds ? animation.loco_alpha : 1.f,
                               skin && skin->preview && skin->crouch_idle_when_moving);
            } else animation.weapon = {};
        } else animation.weapon = {};
        if (d.motion) core_layers(pose, *d.motion, bot, animation, seconds);
        const auto& model = d.model(context, bot.look);
        out_model = &model;
        out_actor.model = stage(bot.position, bot.yaw, bot.scale, pose.ground, bot.death_roll);
        out_joints = {};
        const Rig& rig = model.rig ? *model.rig : d.rig;
        if (model.rig) {
            auto local = rig.remap(pose, animation.weapon.rig != nullptr);
            if (!d.motion && bot.look == "jett") core_layers(local, rig, bot, animation, seconds);
            agent_layers(local, rig, bot, animation, seconds);
            rig.matrices(local, out_joints);
        } else {
            rig.matrices(pose, out_joints);
        }
        if ((d.motion || (model.rig && bot.look == "jett")) && !dying && !bot.local_pose && !bot.cc_ms && animation.has_last_pose)
            rig.plant_feet(out_joints, std::remainder(bot.yaw - animation.feet_yaw, 2.f * std::numbers::pi_v<float>));
        if (bot.aim_pitch_enabled && !dying && !bot.local_pose) {
            rig.apply_pitch(out_joints, bot.pitch);
        }
        rig.align_head(out_actor.model, out_joints, bot.head);
        for (unsigned i = 0; i < model.inverse_bind.size(); ++i) {
            out_actor.bones[i] = out_joints[i] * model.inverse_bind[i];
        }
        out_actor.options = {bot.outline ? 1.f : 0.f, bot.first_person ? -bot.legs_projection : 0.f,
                             float(bot.outline_color), 0};
        out_actor.outline_params = {bot.outline_width, bot.outline_strength,
                                    bot.outline_far_widen ? 1.f : 0.f, bot.red_display ? 1.f : 0.f};
        out_actor.burn = {bot.burn_color, bot.burn};
        out_actor.outline_rgb = {0, 0, 0, 0};
        if (bot.outline_color_rgb) {
            out_actor.outline_rgb = {bot.outline_color_rgb->r, bot.outline_color_rgb->g,
                                     bot.outline_color_rgb->b, 0.f};
            out_actor.options.w = 1.f;
        } else if (!bot.upstream_highlight && d.tints) {
            if (const auto* hl = d.tints->find_highlight(static_cast<int>(bot.outline_color))) {
                const auto [rgb, gain, hdr] = hl->outline(d.yellow_outline_hdr);
                out_actor.outline_rgb = {rgb[0], rgb[1], rgb[2], hdr ? 1.f : 0.f};
                out_actor.options.w = gain;
            }
        }
        out_actor.body_projection = {bot.first_person && model.waist_profile ? self_body::waist_offset(bot.pitch) : 0.f, 0.f, 0.f, 0.f};
        out_actor.team_tint = {0, 0, 0, 0};
        out_actor.contact = {bot.position.y, std::max(.01f, bot.scale),
                             bot.first_person ? bot.self_distance : 0.f,
                             model.normal ? -1.f : model.mask ? 1.f : 0.f};
        if (bot.tint_enabled && bot.team_tint >= 0 && d.tints) {
            if (const auto* team = d.tints->find_team(bot.team_tint)) {
                out_actor.team_tint = {team->tint_3p[0], team->tint_3p[1], team->tint_3p[2], 1.f};
            }
        }
        return true;
    };

    // port: app/site/next/js/CnrSARj_.js:260 (next-bot-xray-v1) @91eb5be
    // Draw the x-ray twin before any opaque real bots so visible parts of any bot cover the glow.
    d.xray_cache.clear();
    if (std::ranges::any_of(instances, &Instance::xray)) {
        context->OMSetDepthStencilState(d.xray_depth.Get(), 0);
        context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
        context->PSSetShader(d.xray_ps.Get(), nullptr, 0);
        context->PSSetSamplers(0, 1, d.sampler.GetAddressOf());
        for (std::size_t i = 0; i < instances.size(); ++i) {
            const auto& bot = instances[i];
            if (!bot.xray) {
                continue;
            }
            auto& animation = d.animation(bot);
            Data::PreparedXray cached;
            cached.index = i;
            if (!prepare_actor(bot, animation, cached.model, cached.actor, cached.joints)) {
                continue;
            }
            d.actor = cached.actor;
            context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
            draw_model(context, *cached.model);
            d.xray_cache.push_back(std::move(cached));
        }
        context->OMSetDepthStencilState(nullptr, 0);
        context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
        context->PSSetShader(d.ps.Get(), nullptr, 0);
    }

    // Resolve the player's shadow against the world before drawing opaque opponents.
    const bool player_last = instances.back().local_player;
    for (std::size_t order = 0; order < instances.size(); ++order) {
        const auto i = player_last ? (order == 0 ? instances.size() - 1 : order - 1) : order;
        const auto& bot = instances[i];
        const Model* model_ptr = nullptr;
        std::array<glm::mat4, max_bones> joints{};
        if (bot.xray) {
            const auto it = std::ranges::find(d.xray_cache, i, &Data::PreparedXray::index);
            if (it == d.xray_cache.end()) {
                continue;
            }
            model_ptr = it->model;
            d.actor = it->actor;
            joints = it->joints;
        } else {
            auto& anim = d.animation(bot);
            if (!prepare_actor(bot, anim, model_ptr, d.actor, joints)) {
                continue;
            }
        }
        auto& animation = d.animations.at(animation_key(bot));
        const auto& model = *model_ptr;
        if (bot.ghost >= 0 && !bot.xray) {
            // copycat-ghost-native-v1: the bot's own skinned meshes in the Dismiss ghost material
            // (transparent, depth written), gun and face left out like the web.
            auto ghost = d.actor;
            ghost.team_tint = {bot.ghost, 0, 0, 0};
            context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &ghost, 0, 0);
            context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
            context->PSSetShader(d.ghost_ps.Get(), nullptr, 0);
            draw_model(context, model);
            context->PSSetShader(d.ps.Get(), nullptr, 0);
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            continue;
        }
        const auto draw_equipment = [&](ActorConstants& actor, bool casting) {
            if (bot.blades_active || bot.weapon == "bladestorm") {
                if (bot.look != "jett" || !model.rig || !d.jett_blade || bot.dead || bot.death_seconds >= 0) return;
                Pose markers;
                const auto& rig = *model.rig;
                rig.overlay(markers, "ABTP_Wushu_S0_X_Idle", seconds, Rig::Layer::full, true);
                if (bot.equipping && bot.cast.empty()) rig.overlay(markers, bot.quick_equip ? "ABTP_Wushu_S0_X_QuickEquip" :
                                              "ABTP_Wushu_S0_X_Equip", bot.cast_seconds, Rig::Layer::full);
                auto blade = actor;
                blade.options = {0, 1, 0, 0};
                blade.contact = {};
                blade.team_tint = {};
                const auto socket = rig.weapon_bone();
                context->RSSetState(d.gun_raster.Get());
                for (int k = 0; k < std::clamp(bot.blade_count, 0, 5); ++k) {
                    const auto& m = markers.joints[k];
                    blade.bones[socket] = glm::translate(joints[socket], m.translation) * glm::mat4_cast(m.rotation);
                    context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &blade, 0, 0);
                    draw_model(context, *d.jett_blade);
                }
                context->RSSetState(d.raster.Get());
                return;
            }
            if (bot.local_player && !bot.cast.empty()) return;
            // Stock gun meshes always index the shared palette's weapon socket.
            const auto& socket = joints[model.rig ? model.rig->weapon_bone() : d.rig.weapon_bone()];
            if (bot.local_pose && !bot.dead && bot.death_seconds < 0) {
                d.hands[bot.id] = actor.model * socket;
            }
            std::optional<glm::vec3> gun_muzzle;
            const auto gun = d.gun(context, bot.weapon, bot.stock_weapon, bot.skin, &gun_muzzle);
            // bot-ragdoll-v1: the death clip hides the gun (NotifyState_HideEquippable).
            if (!gun.empty() && bot.death_seconds < 0) {
                if (const auto& rig = gun.front().rig) {
                    const auto& part = gun.front();
                    auto mechanism = rig->rest();
                    const auto& motion = animation.weapon;
                    const bool tour_idle = bot.weapon == "tourdeforce" && motion.rig == rig.get() &&
                                           rig->has_clip("GN_idle");
                    if (tour_idle) rig->overlay(mechanism, "GN_idle", seconds, Rig::Layer::full, true);
                    if (motion.rig == rig.get() && !motion.action.empty()) {
                        const auto key = "GN_" + motion.action;
                        if (tour_idle && motion.mechanism_weight < 1.f) {
                            const auto base = mechanism;
                            rig->overlay(mechanism, key, motion.phase * rig->duration(key), Rig::Layer::full);
                            mechanism = rig->blend(base, mechanism, motion.mechanism_weight);
                        } else {
                            rig->overlay(mechanism, key, motion.phase * rig->duration(key), Rig::Layer::full);
                            if (motion.mechanism_weight < 1.f)
                                mechanism = rig->blend(rig->rest(), mechanism, motion.mechanism_weight);
                        }
                    }
                    // Same attachment as the original embedded Vandal, after the ActorX Y reflection.
                    const auto mount = socket *
                        glm::mat4_cast(glm::quat(.5f, .5f, -.5f, .5f));
                    const auto mechanism_clip = motion.rig == rig.get() && !motion.action.empty()
                        ? "GN_" + motion.action : std::string{};
                    rig->equipment_matrices(mechanism, actor.bones, mechanism_clip,
                                            motion.phase, motion.mechanism_weight);
                    if (!casting && rig->muzzle() >= 0 && !bot.dead)
                        d.muzzles[bot.id] = glm::vec3(actor.model * mount * actor.bones[rig->muzzle()][3]);
                    for (std::size_t j = rig->equipment_start(); j < part.inverse_bind.size(); ++j)
                        actor.bones[j] = mount * actor.bones[j] * part.inverse_bind[j];
                    if (motion.action == "reload") {
                        const int mag = rig->hidden_magazine(motion.phase);
                        if (mag >= 0) actor.bones[mag] = glm::scale(mount, glm::vec3(0.f));
                    }
                    // S0 atlases use the normal/ORM path. The legacy gun pass forces alpha to 1.
                    actor.options = {};
                    actor.outline_params = {};
                    actor.contact = {0, 0, 0, -1};
                    actor.outline_rgb = {};
                    actor.team_tint = {};
                    context->PSSetSamplers(0, 1, d.gun_sampler.GetAddressOf());
                    if (d.skins) {
                        auto [spec, look] = d.skins->get(d.device.Get(), bot.skin, bot.weapon, *rig);
                        if (look) {
                            actor.contact.w = -2; // viewmodel ORM has no emissive channel
                            context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &actor, 0, 0);
                            constexpr UINT stride = sizeof(Vertex), offset = 0;
                            context->IASetVertexBuffers(0, 1, look->mesh->vertices.GetAddressOf(), &stride, &offset);
                            context->IASetIndexBuffer(look->mesh->indices.Get(), DXGI_FORMAT_R16_UINT, 0);
                            const auto draw_surface = [&](std::size_t n) {
                                const auto& surface = spec->parts[n];
                                const auto& mat = look->materials[look->materials_by_part[n]];
                                ID3D11ShaderResourceView* maps[]{mat.albedo.Get(), mat.orm.Get(), nullptr, mat.normal.Get()};
                                context->PSSetShaderResources(0, 4, maps);
                                // The same solid surfaces cast shadows from either authored side.
                                context->RSSetState(surface.two_sided ? d.gun_raster.Get() : d.raster.Get());
                                context->DrawIndexed(surface.count, surface.first, 0);
                            };
                            // Solid pieces populate depth first. Thin authored VFX sheets
                            // blend in source order without writing depth or casting a solid shadow.
                            for (std::size_t n = 0; n < spec->parts.size(); ++n)
                                if (!spec->parts[n].blend) draw_surface(n);
                            if (!casting) {
                                if (look->blended) {
                                    context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
                                    context->OMSetDepthStencilState(d.face_depth.Get(), 0);
                                    for (std::size_t n = 0; n < spec->parts.size(); ++n)
                                        if (spec->parts[n].blend) draw_surface(n);
                                    context->OMSetDepthStencilState(nullptr, 0);
                                    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                                }
                                context->RSSetState(d.raster.Get());
                            }
                            return;
                        }
                    }
                    context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &actor, 0, 0);
                    draw_model(context, part, false, casting ? nullptr : d.face_blend.Get(), d.face_depth.Get());
                    return;
                }
                if (!casting && gun_muzzle && !bot.dead) {
                    d.muzzles[bot.id] = glm::vec3(actor.model * socket *
                                                  glm::vec4(*gun_muzzle, 1));
                }
                actor.bones = joints;
                actor.bones[d.rig.weapon_bone()] = socket;
                actor.outline_rgb = {0, 0, 0, 0};
                actor.team_tint = {0, 0, 0, 0};
                actor.contact = {};
                context->PSSetSamplers(0, 1, d.gun_sampler.GetAddressOf());
                for (const auto& part : gun) {
                    actor.options = {0, 1.f, part.alpha_cutoff > 0 ? 1.f : 0.f,
                                       part.alpha_cutoff};
                    context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &actor, 0, 0);
                    if (part.double_sided) {
                        context->RSSetState(d.gun_raster.Get());
                    }
                    draw_model(context, part);
                    if (part.double_sided) {
                        context->RSSetState(d.raster.Get());
                    }
                }
            }
        };
        if (bot.local_player && depth) {
            if (!d.shadow) d.shadow.emplace(d.device.Get());
            auto& shadow = *d.shadow;
            if (shadow.bind_receiver(d.device.Get(), depth)) {
                const auto& sun = light.sun.direction;
                const auto axis = XMVector3Normalize(XMVectorSet(sun[0], std::max(.35f, sun[1]), sun[2], 0));
                const auto center = XMVectorSet(bot.position.x, bot.position.y + .95f, bot.position.z, 1);
                const auto up = std::abs(XMVectorGetY(axis)) > .97f ? XMVectorSet(0,0,1,0) : XMVectorSet(0,1,0,0);
                const auto sun_view = XMMatrixLookAtRH(XMVectorAdd(center, XMVectorScale(axis, 4.f)), center, up);
                const auto world_to_light = sun_view * XMMatrixOrthographicRH(4.4f, 4.4f, .1f, 10.f);
                auto light_scene = scene;
                XMStoreFloat4x4(&light_scene.view_projection, world_to_light);
                context->UpdateSubresource(d.scene_cb.Get(), 0, nullptr, &light_scene, 0, 0);
                constexpr float size = float(self_body::shadow_size);
                const D3D11_VIEWPORT shadow_viewport{0, 0, size, size, 0, 1};
                context->RSSetViewports(1, &shadow_viewport);
                context->OMSetRenderTargets(0, nullptr, shadow.depth.Get());
                context->ClearDepthStencilView(shadow.depth.Get(), D3D11_CLEAR_DEPTH, 1, 0);
                context->PSSetShader(shadow.cutout.Get(), nullptr, 0);
                context->PSSetSamplers(0, 1, d.sampler.GetAddressOf());
                auto caster = d.actor;
                caster.options = {}; // full pose, no camera projection or shoulder cut
                caster.body_projection = {};
                context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &caster, 0, 0);
                draw_model(context, model);
                draw_equipment(caster, true);

                PlayerShadow::Constants params{};
                XMStoreFloat4x4(&params.clip_to_light, XMMatrixInverse(nullptr, view * projection) * world_to_light);
                params.scale = {1.f/float(width), 1.f/float(height), 1.f/size, .34f};
                context->UpdateSubresource(shadow.constants.Get(), 0, nullptr, &params, 0, 0);
                // Unbind both depth targets before sampling either texture.
                context->OMSetRenderTargets(1, &target, nullptr);
                context->RSSetViewports(1, &viewport);
                context->RSSetState(d.gun_raster.Get());
                context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
                context->IASetInputLayout(nullptr);
                context->VSSetShader(shadow.fullscreen.Get(), nullptr, 0);
                context->PSSetShader(shadow.msaa ? shadow.resolve_ms.Get() : shadow.resolve.Get(), nullptr, 0);
                context->PSSetConstantBuffers(2, 1, shadow.constants.GetAddressOf());
                context->PSSetSamplers(1, 1, shadow.compare.GetAddressOf());
                ID3D11ShaderResourceView* inputs[]{shadow.caster.Get(), shadow.msaa ? nullptr : shadow.receiver.Get(),
                                                  shadow.msaa ? shadow.receiver.Get() : nullptr};
                context->PSSetShaderResources(12, 3, inputs);
                context->Draw(3, 0);
                ID3D11ShaderResourceView* clear[3]{};
                context->PSSetShaderResources(12, 3, clear);
                ID3D11SamplerState* no_sampler = nullptr;
                ID3D11Buffer* no_buffer = nullptr;
                context->PSSetSamplers(1, 1, &no_sampler);
                context->PSSetConstantBuffers(2, 1, &no_buffer);
                context->OMSetRenderTargets(1, &target, depth);
                context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                context->RSSetState(d.raster.Get());
                context->IASetInputLayout(d.layout.Get());
                context->UpdateSubresource(d.scene_cb.Get(), 0, nullptr, &scene, 0, 0);
                context->VSSetShader(d.vs.Get(), nullptr, 0);
                context->PSSetShader(d.ps.Get(), nullptr, 0);
            }
        }
        if (bot.first_person && camera.pitch >= -.05f) continue;
        context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
        context->PSSetSamplers(0, 1, d.sampler.GetAddressOf());
        draw_model(context, model, bot.first_person, d.face_blend.Get(), d.face_depth.Get());
        if (bot.first_person) continue;
        if (bot.track_part != 0 && bot.track_alpha > 0) {
            // bot-tracking-glow-v1: cyan shell on the tracked part (34, 244, 239).
            auto glow = d.actor;
            glow.head_mask = (model.rig ? *model.rig : d.rig).head_mask();
            glow.contact = {float(bot.track_part), float(width), float(height), 0};
            glow.team_tint = {34.f / 255, 244.f / 255, 239.f / 255, bot.track_alpha};
            context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &glow, 0, 0);
            context->RSSetState(d.glow_raster.Get());
            context->OMSetDepthStencilState(d.face_depth.Get(), 0);
            context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
            context->VSSetShader(d.glow_vs.Get(), nullptr, 0);
            context->PSSetShader(d.glow_ps.Get(), nullptr, 0);
            draw_model(context, model);
            context->VSSetShader(d.vs.Get(), nullptr, 0);
            context->PSSetShader(d.ps.Get(), nullptr, 0);
            context->RSSetState(d.raster.Get());
            context->OMSetDepthStencilState(nullptr, 0);
            context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
            context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
        }
        if (bot.look == "kayo" && face_vfx_enabled(bot.face_vfx)) {
            // The local visor mesh plays the VALORANT flipbooks; the stock helmet gets the
            // generated face projected onto its visor triangles.
            const bool local_face = d.local_face_config && model.head_effect;
            const auto projected = d.face_models.find("kayo");
            const bool stock_face = !local_face && d.face_config && d.face_atlas &&
                                    projected != d.face_models.end();
            const auto& fc = local_face ? *d.local_face_config : *d.face_config;
            const auto fstate = local_face || stock_face
                ? step_face_state(animation.face, fc, seconds, bot.born,
                                  bot.ads || bot.scoped, bot.firing, bot.hit, bot.dead)
                : FaceState::idle;
            const auto& spec = fc.state(fstate);
            if ((local_face || stock_face) && spec.visible) {
                const unsigned frame = face_frame_index(spec, seconds - animation.face.state_start);
                const auto frame_uv = face_frame_uv(frame, spec.columns, spec.rows);
                const auto glitch_uv = face_glitch_uv(spec, fc.glitch_hz, fc.glitch_uv_scale,
                                                      seconds, bot.id);
                d.actor.options = {frame_uv.x, frame_uv.y, 1.f / float(spec.columns), 1.f / float(spec.rows)};
                if (local_face) {
                    d.actor.bones[0] = joints[d.rig.head()] * *model.head_effect * face_local_transform(fc);
                    d.actor.outline_rgb = {spec.color_a, spec.pixel_blue};
                    d.actor.team_tint = {glitch_uv.x, glitch_uv.y, fc.emissive_gain, d.face_pixel_mask ? 1.f : 0.f};
                    d.actor.contact = {spec.color_b, 0};
                } else {
                    d.actor.outline_rgb = {0, 0, 0, 0};
                    d.actor.team_tint = {glitch_uv.x, glitch_uv.y, fc.emissive_gain, 0};
                    d.actor.contact = {};
                }
                context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
                context->RSSetState(local_face ? d.local_face_raster.Get() : d.face_raster.Get());
                context->OMSetDepthStencilState(d.face_depth.Get(), 0);
                context->OMSetBlendState(d.face_blend.Get(), nullptr, UINT_MAX);
                context->PSSetShader(d.face_ps.Get(), nullptr, 0);
                if (local_face) {
                    d.face_model.albedo = d.face_atlases.at(spec.atlas_path);
                    d.face_model.orm = d.face_pixel_mask;
                    draw_model(context, d.face_model);
                } else {
                    ID3D11ShaderResourceView* face_images[]{d.face_atlas.Get()};
                    context->PSSetShaderResources(0, 1, face_images);
                    constexpr UINT stride = sizeof(Vertex), offset = 0;
                    context->IASetVertexBuffers(0, 1, projected->second.vertex.GetAddressOf(), &stride, &offset);
                    context->IASetIndexBuffer(projected->second.index.Get(), DXGI_FORMAT_R16_UINT, 0);
                    context->DrawIndexed(projected->second.index_count, 0, 0);
                }
                context->RSSetState(d.raster.Get());
                context->OMSetDepthStencilState(nullptr, 0);
                context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
                context->PSSetShader(d.ps.Get(), nullptr, 0);
            }
        }
        draw_equipment(d.actor, false);
    }
    // Old IDs can accumulate in endless drills, including bots killed while already off camera.
    std::erase_if(d.animations, [seconds](const auto& pair) {
        return seconds - pair.second.gait.at > .25;
    });
}

}
