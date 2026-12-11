#pragma once

#include "head_capsule.hpp"
#include "av/render/static_map.hpp"

#include <glm/vec3.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace av::agents {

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
    // Equipped skin id for a remote player. Only an exact local 3P pack is used.
    std::string_view skin;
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

    [[nodiscard]] bool available() const;
    void reset();
    // World muzzle of an agent's third-person weapon as of the last draw, when it was drawn.
    [[nodiscard]] std::optional<glm::vec3> muzzle(unsigned id) const;
    void set_map(std::string_view id);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, ID3D11DepthStencilView*,
              unsigned width, unsigned height, const MapCamera&, const MapEnvironment&,
              bool mapped, double seconds, std::span<const Instance>, unsigned anisotropy = 1,
              const GroundShadows* ground_shadows = nullptr, bool map_shadows_bound = false);

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}
