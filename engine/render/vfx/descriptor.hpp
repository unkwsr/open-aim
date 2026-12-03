#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Data-driven skin effects (docs/SKINS_VFX.md). A skin's descriptor lists effects bound to bones
// of the gun skeleton and to weapon events. This file holds the pure data and placement math so
// it can be tested without a GPU; system.cpp draws it.
namespace av::vfx {

enum class Kind { mesh, sprite, beam };

// How an effect picks its color. `rgb` is the particle's peak color (HDR, linear). A LUT reads a
// ramp at the layer opacity raised to `exponent` (VALORANT's v2 and v3 chromas); an iridescence
// gradient is read at a coordinate that follows the camera heading (v1).
struct ColorSpec {
    glm::vec3 rgb{1};
    std::string lut;
    float exponent{1};
    std::string gradient;
    float gradient_scale{1};
    float gradient_offset{0};
    float gradient_v{.5f};
    float glow_intensity{0};
};

// One alpha texture layer of an effect's material. UVs are scaled about the center, offset,
// scrolled per second and rotated (turns) about the center, like VALORANT's material parameters.
struct Layer {
    std::string texture;
    glm::vec2 scale{1};
    glm::vec2 offset{0};
    glm::vec2 scroll{0};
    float rotate{0};
    float power{1};
    float bias{0};
    bool multiply{true};
    bool clamp{false};  // clamp instead of wrap, like a texture sampled with Extend addressing
    bool clip{false};   // zero outside [0, 1], like Blender Image Texture CLIP addressing
    glm::vec3 wave_x{0};  // period, speed, amplitude for UV.x sine distortion
    glm::vec3 wave_y{0};  // period, speed, amplitude for UV.y sine distortion
};

struct DistortSpec {
    std::string texture;
    glm::vec2 scale{1};
    glm::vec2 scroll{0};
    float strength{0};
};

struct Effect {
    std::string name;
    Kind kind{Kind::mesh};
    std::string bone;
    std::string mesh;
    // Unreal units: centimeters, degrees as roll, pitch, yaw. Converted at placement time.
    glm::vec3 location{0};
    glm::vec3 rotation{0};
    glm::vec3 size{1};
    float alpha{1};
    std::vector<Layer> layers;
    DistortSpec distort;
    glm::vec2 fresnel{0};   // multiplier, power; zero multiplier is off
    glm::vec2 gradient{0};  // multiplier, power along the mesh V coordinate; zero is off
    float grazing_fade{};  // facing cosine at full coverage, zero disables the fade
    // Fraction of the V range at the V=1 rim that fades to zero, so a cone's open end does
    // not draw its geometry edge. Zero disables the fade.
    float rim_fade{};
    // Radial disc (VALORANT's RadialGradientExponential): radius, density, noise radius, noise
    // density on the planar mesh UV, shaped by radial_shape (multiplier, power). Layer 0 streaks
    // are read at polar coordinates inside the noise radius. A zero radius turns it off.
    glm::vec4 radial{0};
    glm::vec2 radial_shape{1, 1};
    // Bladed glow on the planar mesh UV: opacity falls from 1 at `inner` to 0 at `outer` (UV
    // distance from the center) and is scaled by base + depth * sin(count * angle). Zero outer is off.
    glm::vec4 blades{0};    // inner, outer, count, depth
    float blade_base{1};
    ColorSpec color;
    bool on_idle{};
    bool on_fire{};
    bool on_ads{};
    float lifetime{};       // seconds, for fire effects
    // Sprite and beam only. A beam is a strip of `length` by `width` cm, pivoting at one end and
    // turning about its axis to face the camera. A sprite faces the camera.
    glm::vec2 extent{1};
    float pivot{0};
    std::string axis;       // "x", "y" or "z" in the bone frame, empty for a camera facing sprite
    float jitter{0};        // beam wobble in cm
    glm::vec2 flipbook{0};  // columns, rows of the first layer; the frame follows the effect life
};

struct Descriptor {
    std::string skin;
    // Gun bones that keep their idle motion (orb bob, turbine) while equip, reload and fire clips
    // replace the rest of the pose.
    std::vector<std::string> idle_bones;
    // Bloom of the effect layer (the .blend's Glare Bloom): highlight threshold, strength,
    // soft knee (Smoothness) and blur size. Strength 0 turns the bloom off.
    glm::vec4 bloom{1.f, 0.4f, 0.1f, 0.4f};
    std::vector<Effect> effects;
};

// One row of data/skins/registry.json that matches a viewmodel id.
struct SkinEntry {
    std::string family;
    std::string chroma;
    std::string vfx;  // descriptor path relative to the data root
};
[[nodiscard]] std::optional<SkinEntry> find_skin(const nlohmann::json& registry, std::string_view id);

// Reads data/skins/<family>.vfx.json for one chroma key (standard, green, white, blue). Effect
// colors are objects keyed by chroma, or one value for every chroma.
[[nodiscard]] Descriptor parse_descriptor(const nlohmann::json& document, std::string_view chroma);

// FRotator (degrees) to the quaternion Unreal builds from it, in Unreal's left handed frame.
[[nodiscard]] glm::quat unreal_rotator(float roll, float pitch, float yaw);

// Placement in the bone frame of the mirrored gun skeleton (positions have Y negated). A particle
// with Unreal location L, rotation R and size S sits at T(S*L) * (S R S) * diag(size) where S
// mirrors Y. Mesh vertices are already mirrored by the importer.
[[nodiscard]] glm::mat4 local_matrix(const Effect& effect);

}
