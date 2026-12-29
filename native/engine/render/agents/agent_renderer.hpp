#pragma once

#include "head_capsule.hpp"
#include "av/core/self_body.hpp"
#include "av/core/hit_animation.hpp"
#include "av/render/static_map.hpp"

#include <glm/vec2.hpp>
#include <nlohmann/json_fwd.hpp>
#include <glm/vec3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/gtc/quaternion.hpp>

#include <memory>
#include <vector>

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace av::agents {

// Agents whose body can come from the player's own VALORANT install (aimval_import --agent-rig).
inline constexpr std::string_view extracted_agents[] = {"kayo", "hush"};

struct Instance {
    unsigned id{};
    std::uint64_t born{};
    glm::vec3 position{};
    float yaw{}, scale{1}, crouch{};
    std::string_view look, motion, weapon;
    bool ads{}, outline{true}, xray{false};
    // 0 = Red (Default), 1 = Purple (Tritanopia), 2 = Yellow (Deuteranopia), 3 = Yellow (Protanopia).
    unsigned outline_color{};
    float outline_width{1.f};
    float outline_strength{1.f};
    bool outline_far_widen{true};
    std::optional<glm::vec3> outline_color_rgb;
    // -1 = untinted model, 0..7 = Glitched (Vulcan) team index.
    int team_tint{-1};
    // A/B switches: team emissive tinting and game-file highlight colors.
    bool tint_enabled{true};
    bool upstream_highlight{false};
    glm::vec3 velocity{};
    bool has_velocity{false};
    bool grounded{true};
    float pitch{};
    bool scoped{false};
    bool firing{false};
    bool reloading{false};
    bool equipping{false};
    bool hit{false};
    bool dead{false};
    bool face_vfx{true};
    std::string_view stock_weapon;
    bool snapshot_gait{true};
    // bot-air-anim-v1: drill bot jump state from the sim (DrillBot airPhase/airTime):
    // 0 grounded, 1 rising (jump), 2 falling (fall), 3 landing (land). Same clip choice and
    // clip time as the bot's hitboxes (engine/sim/src/drill_body.cpp).
    int air_phase{0};
    double air_time{0};
    // copycat-anim-native-v1: recorded movement state of a copycat bot (DrillBot ccMs/ccMst).
    int cc_ms{0};
    // copycat-hitbox-v1: the sim's walk velocity (DrillBot walkVelocity), so the copycat clip's
    // direction matches the one the hitboxes use (drill_body.cpp copycat_motion).
    glm::vec2 cc_velocity{};
    bool cc_has_velocity{false};
    // raze-bot-anim-v1: a whole local pose from the sim (the COUNTER RAZE ULT bot's layered Raze
    // clips): skeleton bone of each joint, its local translation and rotation. Replaces the clip.
    struct LocalPose {
        std::vector<unsigned> bones;
        std::vector<glm::vec3> translations;
        std::vector<glm::quat> rotations;
        float ground{-.02f};
    };
    std::shared_ptr<const LocalPose> local_pose;
    // copycat-ghost-native-v1: >= 0 draws the bot as Reyna's Dismiss ghost (value = birth flash 1 -> 0),
    // with no gun or face; < 0 the usual look.
    float ghost{-1.f};
    // bot-red-display-v1: BOT TRACKING's rules.botLook "red-display" (grey body, red lights).
    bool red_display{false};
    // bot-tracking-glow-v1 (CnrSARj_.js __aimTrOlSet): cyan shell on the part you track,
    // 0 none, 1 torso, 2 head; alpha fades it out.
    int track_part{0};
    float track_alpha{0};
    double cc_mst{0};
    bool aim_pitch_enabled{true};
    std::array<HeadCapsule, 3> head{};
    float death_roll{};
    // bot-ragdoll-v1: a killed bot playing a VALORANT death clip when death_seconds >= 0.
    std::string_view death_clip;
    double death_seconds{-1};
    // skin-finishers-v1: 0 whole .. 1 burnt away; the burning edge has this colour.
    float burn{};
    glm::vec3 burn_color{1};
    // Equipped skin id for a remote player. Only an exact local 3P pack is used.
    std::string_view skin;
    bool first_person{};
    float legs_projection{1.f};
    double health{};
    std::string cast;
    float cast_seconds{}, blade_seconds{-1};
    int blade_count{5}, blade_index{1};
    bool blade_burst{}, blades_active{}, quick_equip{};
    std::uint64_t shot_serial{};
    bool melee_alt{}, empty_reload{};
    std::string melee_grip;
    double weapon_seconds{-1};
    bool local_player{}; // shared pose for camera body, preview and sun shadow
    float self_distance{self_body::distance_cm * .01f};
    float reload_duration{};
    std::int64_t reload_end{};
    av::anim::HitCue hurt;
};

// One clip of app/site/local/bot-death-clips.json, registered in the rig under `key`.
struct DeathClip {
    std::string key;
    double settle{}, hold{};
};

class Renderer {
public:
    Renderer(ID3D11Device*, const std::filesystem::path& root);
    ~Renderer();

    // port: app/site/local/bot-ragdoll.mjs (pickDeathClip). Region is Headshot, Legshot or
    // Normal; side is Front, Rear, Left or Right. Empty until the clip pack is found.
    [[nodiscard]] std::optional<DeathClip> death_clip(std::string_view region,
                                                      std::string_view side, double damage);
    // skin-finishers-v1: a victim's animation in the same format. False when it does not fit the rig.
    bool add_clip(const std::string& key, const nlohmann::json& clip);

    [[nodiscard]] bool available() const;
    void reset();
    // World muzzle of an agent's third-person weapon as of the last draw, when it was drawn.
    [[nodiscard]] std::optional<glm::vec3> muzzle(unsigned id) const;
    // raze-bot-anim-v1: world matrix of the R_WeaponPoint bone of a bot drawn with a local pose
    // (last draw), for the Raze bot's launcher.
    [[nodiscard]] std::optional<glm::mat4> hand(unsigned id) const;
    void set_map(std::string_view id);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const MapCamera&, const MapEnvironment&,
              bool mapped, double seconds, std::span<const Instance>, unsigned anisotropy = 1);
    // xray-overlay-v1: redraw this frame's x-ray bodies on top (after smokes / Cyber Cage), no depth.
    void draw_xray_overlay(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height);

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}
