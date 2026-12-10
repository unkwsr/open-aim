#pragma once

#include "head_capsule.hpp"
#include "av/render/static_map.hpp"

#include <glm/vec3.hpp>

#include <optional>
#include <span>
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
    bool aim_pitch_enabled{true};
    std::array<HeadCapsule, 3> head{};
    float death_roll{};
    // Equipped skin id for a remote player. Only an exact local 3P pack is used.
    std::string_view skin;
};

class Renderer {
public:
    Renderer(ID3D11Device*, const std::filesystem::path& root);
    ~Renderer();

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
