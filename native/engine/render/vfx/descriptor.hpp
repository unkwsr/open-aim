#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Data-driven skin effects (docs/SKINS_VFX.md). A skin's descriptor lists effects bound to bones
// of the gun skeleton and to weapon events. This file holds the pure data and placement math so
// it can be tested without a GPU; system.cpp draws it.
namespace av::vfx {

enum class Kind { mesh, sprite, beam, material };

struct MaterialEffect {
    std::string group;
    float base{};
    float idle_gain{};
    float inspect_gain{};
    float equip_gain{};
    bool smooth_inspect{};
    [[nodiscard]] float strength(float idle_pulse, float inspect_triangle,
                                 float equip_glow = 0.f) const;
};

struct MaterialMotion {
    glm::vec2 rise{0};
    glm::vec2 fall{0};
    glm::vec2 amplitude{0};
    glm::vec2 gap{0};
    glm::vec2 inspect_window{0}; // Peak and ramp as fractions of the inspect clip.
    glm::vec2 equip_glow{0};     // Rise and fall in seconds after equip finishes.
    [[nodiscard]] float inspect_triangle(float progress) const;
    [[nodiscard]] float equip_envelope(float post_equip_seconds) const;
};

// How an effect picks its color. `rgb` is the particle's peak color (HDR, linear). A LUT reads a
// ramp at the layer opacity raised to `exponent` (VALORANT's v2 and v3 chromas); an iridescence
// gradient is read at a coordinate that follows the camera heading (v1).
struct ColorSpec {
    glm::vec3 rgb{1};
    glm::vec3 low_rgb{0};
    std::string lut;
    float exponent{1};
    std::string gradient;
    float gradient_scale{1};
    float gradient_offset{0};
    float gradient_v{.5f};
    float glow_intensity{0};
    // Desaturation(lut, saturation) * saturation_multiplier, VALORANT's LUT color parameters.
    // Zero saturation and 1 multiplier leave the ramp color alone.
    float saturation{0};
    float saturation_multiplier{1};
    // Subtract the ramp's left-edge color so the transparent tail carries no color. Riot's godray
    // material samples the ramp directly, which is what `ramp_floor: false` asks for.
    bool ramp_floor{true};
    int ramp_layer{-1}; // Independent brightness texture, excluded from opacity.
    bool ramp_along_mesh{};
    float ramp_age_scroll{};
};

// One alpha texture layer of an effect's material. UVs are scaled about the center (or from the
// texture origin, VALORANT's Scale Center = false), offset, scrolled per second and rotated (turns)
// about the center, like VALORANT's material parameters.
struct Layer {
    std::string texture;
    glm::vec2 scale{1};
    glm::vec2 offset{0};
    glm::vec2 scroll{0};
    glm::vec2 age_scroll{0};
    float rotate{0};
    float power{1};
    float bias{0};
    bool multiply{true};
    bool clamp{false};  // clamp instead of wrap, like a texture sampled with Extend addressing
    bool clip{false};   // zero outside [0, 1], like Blender Image Texture CLIP addressing
    bool center{true};  // scale about (0.5, 0.5); false is VALORANT's Scale Center = false
    bool srgb{false};   // linearize the sample, like a Texture2D whose SRGB is true in Unreal
    bool polar{false};  // convert UVs with Unreal's UVPolar before layer_uv
    glm::vec3 wave_x{0};  // period, speed, amplitude for UV.x sine distortion
    glm::vec3 wave_y{0};  // period, speed, amplitude for UV.y sine distortion
    // [age, U offset] sampled by normalized particle age, from Cascade ParameterDynamic.
    std::vector<glm::vec2> offset_curve;
};

struct DistortSpec {
    std::string texture;
    glm::vec2 scale{1};
    glm::vec2 scroll{0};
    float strength{0};
    bool srgb{false};
};

// DStone_IdleTurbine_MAT parameters evaluated over mesh UV1 (TEXCOORD_1).
struct TurbineSpec {
    bool enabled{};
    float blade_power{1};
    float blade_add{0};
    float blade_mult{1};
    float additive_power{10};
    float additive_mult{5};
    float gradient_power{1};
    float gradient_mult{2};
    float add{0};
    float sub_power{50};
    float sub_mult{1};
    bool square{false};
};

struct Effect {
    std::string name;
    Kind kind{Kind::mesh};
    MaterialEffect material;
    std::string bone;
    std::string mesh;
    // Unreal units: centimeters, degrees as roll, pitch, yaw. Converted at placement time.
    glm::vec3 location{0};
    glm::vec3 rotation{0};
    glm::vec3 size{1};
    std::optional<glm::mat4> matrix; // Row major, in mirrored skeleton centimeters.
    float alpha{1};
    bool additive{};
    bool fade_with_life{true};
    glm::vec3 pulse{0}; // Period in seconds, center, amplitude.
    glm::vec2 ribbon{0}; // Width and camera lift in centimeters.
    float mote_loop{}; // Seconds. Packed UV1.x carries phase.
    glm::vec3 mote_offset{0}; // Sine, cosine, and rise in local centimeters.
    std::vector<glm::vec2> scale_curve;
    bool texture_emission{}; // layer 0 green stores emission detail separately from red opacity
    std::vector<Layer> layers;
    DistortSpec distort;
    glm::vec2 fresnel{0};   // multiplier, power; zero multiplier is off
    bool fresnel_schlick{false};
    glm::vec2 gradient{0};  // Gradient Mult, Gradient Power along the mesh V coordinate; zero is off
    // Multiply opacity by the mesh's baked vertex color alpha (Riot's mesh particle shaders do;
    // the .blend ports of the other Prelude effects do not).
    bool vertex_color{};
    // "back" or "front" culls like VALORANT's single sided effect materials. Empty draws both
    // faces, which is what most VFX use.
    std::string cull;
    // Radial disc (VALORANT's RadialGradientExponential): radius, density, noise radius, noise
    // density on the planar mesh UV, shaped by radial_shape (multiplier, power). Layer 0 streaks
    // are read at polar coordinates inside the noise radius. A zero radius turns it off.
    glm::vec4 radial{0};
    glm::vec2 radial_shape{1, 1};
    // Bladed glow on the planar mesh UV: opacity falls from 1 at `inner` to 0 at `outer` (UV
    // distance from the center) and is scaled by base + depth * sin(count * angle). Zero outer is off.
    glm::vec4 blades{0};    // inner, outer, count, depth
    float blade_base{1};
    TurbineSpec turbine;
    ColorSpec color;
    bool on_idle{};
    bool on_fire{};
    bool on_heavy_fire{};
    bool primary_only{};
    bool on_ads{};
    bool on_equip{};
    bool on_reload{};
    bool on_inspect{};
    bool no_depth{};        // draw over the gun, for a water orb held in front of it
    bool arms{};            // bind to the arms skeleton instead of the gun skeleton
    float lifetime{};       // seconds, for fire, equip, reload and inspect effects
    float delay{};          // seconds after the event before the effect becomes active
    // Fade windows in seconds relative to delay. Zero width leaves that end unfaded.
    glm::vec2 fade_in{0};
    glm::vec2 fade_out{0};
    // [age, threshold] from Cascade ParameterDynamic Dissolve. Higher values hide the layer.
    std::vector<glm::vec2> dissolve;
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
    // soft knee (Smoothness) and blur size. Not used: there is no bloom pass (no-bloom-v1).
    glm::vec4 bloom{1.f, 0.4f, 0.1f, 0.4f};
    MaterialMotion material_motion;
    std::vector<Effect> effects;
};

// One row of data/skins/registry.json that matches a viewmodel id.
struct SkinEntry {
    std::string family;
    std::string chroma;
    std::string vfx;  // descriptor path relative to the data root
};
[[nodiscard]] std::optional<SkinEntry> find_skin(const nlohmann::json& registry, std::string_view id);

// Resolves an effect's bone index in a gun skeleton. Muzzle effects fall back to MuzzlePoint on
// rigs that only carry that name. Returns -1 when neither exists.
[[nodiscard]] int find_effect_bone(std::span<const std::string> names, std::string_view bone);

// Reads data/skins/<family>.vfx.json for one chroma key (standard, green, white, blue). Effect
// colors are objects keyed by chroma, or one value for every chroma.
[[nodiscard]] Descriptor parse_descriptor(const nlohmann::json& document, std::string_view chroma);

// FRotator (degrees) to the quaternion Unreal builds from it, in Unreal's left handed frame.
[[nodiscard]] glm::quat unreal_rotator(float roll, float pitch, float yaw);

// Placement in the bone frame of the mirrored gun skeleton (positions have Y negated). A particle
// with Unreal location L, rotation R and size S sits at T(S*L) * (S R S) * diag(size) where S
// mirrors Y. Mesh vertices are already mirrored by the importer.
[[nodiscard]] glm::mat4 local_matrix(const Effect& effect);

// One vertex of a packed effect mesh (<id>.vfx.bin). Positions and normals are UE centimeters in
// the mirrored skeleton frame, uv is top-down like Unreal's, and color is the mesh's baked vertex
// color (glTF _UE_COLOR_0); it is white when the source mesh had no vertex color.
struct PackedVertex {
    glm::vec3 position{0};
    glm::vec3 normal{0, 0, 1};
    glm::vec2 uv{0};
    glm::vec2 uv1{0};
    glm::vec4 color{1};
};

struct PackedMesh {
    std::vector<PackedVertex> vertices;
    std::vector<std::uint16_t> indices;
    glm::vec3 bounds_min{0};
    glm::vec3 bounds_span{1};
};

// Reads one mesh from the pack's manifest (`meshes` and `offsets` tables) and binary. A mesh entry
// with `"color": true` carries an RGBA8 vertex color after its uvs.
[[nodiscard]] PackedMesh read_mesh(const nlohmann::json& table, std::span<const std::byte> bytes,
                                   std::string_view name);

}
