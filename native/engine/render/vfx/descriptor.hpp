#pragma once

#include "particles.hpp"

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

// What the weapon is doing, for effects that show only in some of these states.
namespace state {
constexpr unsigned idle = 1, fire = 2, equip = 4, reload = 8, inspect = 16, ads = 32;

// What a draw allows. VALORANT leaves the draw's state when the gun is ready, before its clip has ended: what belongs to the
// hold starts there, under the last of the draw's own effects. Waiting for the clip leaves a gap without either.
[[nodiscard]] constexpr unsigned while_drawing(bool game_effects, float equip_seconds, float ready_seconds)
{
    return game_effects && ready_seconds > 0.f && equip_seconds >= ready_seconds ? equip | idle : equip;
}
// The same for a reload: the magazine is full and the gun may fire before the hands are back.
[[nodiscard]] constexpr unsigned while_reloading(bool game_effects, bool magazine_full)
{
    return game_effects && magazine_full ? reload | idle : reload;
}
// How much of an action's last pose is left when the hold (or whatever follows) has begun. The hold brings its own sway at
// once, so the gun has to ease into it; a shot or the sight may not wait for that.
[[nodiscard]] constexpr float pose_left(float seconds_since, bool into_hold)
{
    const float u = seconds_since / (into_hold ? .3f : .12f);
    return u < 0.f || u >= 1.f ? 0.f : 1.f - u * u * (3.f - 2.f * u);
}
}

// Color of the first person bullet beam: HDR at birth, then the color it fades to.
struct TracerColor {
    glm::vec3 from{15, 3, .3f};
    glm::vec3 to{1};
    float half_width{.02f}; // meters
};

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
    std::string picture;       // color texture read where the first layer is read
    bool ramp_mask{};          // read the LUT at the layers' mask, before the particle fades it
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
    float rotate_rate{0}; // turns per second
    float power{1};
    float bias{0};
    bool multiply{true};
    bool clamp{false};  // clamp instead of wrap, like a texture sampled with Extend addressing
    bool clip{false};   // zero outside [0, 1], like Blender Image Texture CLIP addressing
    bool center{true};  // scale about (0.5, 0.5); false is VALORANT's Scale Center = false
    bool second_uv{false}; // read at the mesh's second uv set ("uvSet": 1)
    bool srgb{false};   // linearize the sample, like a Texture2D whose SRGB is true in Unreal
    bool polar{false};  // convert UVs with Unreal's UVPolar before layer_uv
    glm::vec3 wave_x{0};  // period, speed, amplitude for UV.x sine distortion
    glm::vec3 wave_y{0};  // period, speed, amplitude for UV.y sine distortion
    // [age, U offset, V offset] sampled by normalized particle age, from Cascade ParameterDynamic.
    std::vector<glm::vec3> offset_curve;
    std::vector<glm::vec2> offset_curve_v; // [age, V offset] on its own clock, added on top; particles only
};

// Panning brightness of a liquid or energy surface. It picks the color from the effect's LUT, and
// its bright veins turn into `white`; the rest of the surface keeps only `opacity`.
struct FlowSpec {
    Layer map;              // an empty texture turns the flow off
    glm::vec3 white{0};
    float width{4};         // power that thins the veins
    float strength{1};
    float opacity{1};
};

// Dissolve by a noise picture: the part whose noise is under the age threshold is gone.
struct ErodeSpec {
    Layer map;
    float hardness{4};
    std::vector<glm::vec2> curve; // [age, threshold], 0 shows everything and 1 nothing
    glm::vec3 edge{0};            // color added where the surface is about to go
    float edge_width{0};
};

// A flame that burns from V = 1 toward V = 0. Its heat falls with the distance from the root, broken up
// by a noise picture; the color ramp is read at the heat and the surface shows between the cut values.
struct FlameSpec {
    Layer map;
    float power{1};
    float height{1};  // how fast the heat falls: larger is a shorter flame
    float bias{0};    // added to the heat everywhere
    glm::vec2 cut{0, 1};
    std::vector<glm::vec3> curve; // [age, power, height] over the particle's life
};

// Edge light that adds color toward the silhouette of a mesh.
struct RimSpec {
    glm::vec3 color{0};
    float power{2};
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
    // Drawn by the pixel shader its own game made for it (engine/render/viewmodel/game_shader.hpp) instead of ours; null: ours.
    // Then `color` and `alpha` are the emitter's own and `dynamic` its numbers for the shader: [age, x, y, z, w].
    nlohmann::json game_shader;
    std::vector<std::array<float, 5>> dynamic;
    std::vector<Layer> layers;
    DistortSpec distort;
    FlowSpec flow;
    ErodeSpec erode;
    FlameSpec flame;
    RimSpec rim;
    // Fade along the mesh UVs: zero to full over [x, y] from the start and over [z, w] from the end.
    glm::vec4 edge_u{0};
    glm::vec4 edge_v{0};
    float soft_fade{0};     // centimeters over which the effect fades before it cuts into the gun
    bool light{false};      // light cast on the gun: the color multiplies the picture behind it
    unsigned after_shots{0}; // shows only after this many shots of one spray
    unsigned before_shots{0}; // hides from this shot of a spray on; zero never hides
    bool latest_shot{};     // a loop of the firing state: only the newest shot shows it
    // A ribbon: one strip through particles that keep leaving the bone and stay in the world. With after_shots it runs
    // from that shot of a spray until `stop` seconds after its last one.
    struct Trail {
        float rate{};   // particles per second, 0: not a ribbon
        float tile{100}; // centimeters of flight per repeat, for the second set of picture places
        float stop{};
    } trail;
    // What the skin's own script asks before a shot starts this effect: the skin meter (av/core/skin_state.hpp)
    // around that shot, and a timer that all effects of the same number share.
    struct ShotRule {
        bool on{};
        bool after{}; // reads the meter after the shot changed it, not before
        float above{-1e9f}, below{1e9f};
        bool above_open{}, below_open{}; // the limit itself does not count
        float cooldown{};
        unsigned timer{};
        [[nodiscard]] bool allows(float before_shot, float after_shot) const
        {
            const float value = after ? after_shot : before_shot;
            return (above_open ? value > above : value >= above) && (below_open ? value < below : value <= below);
        }
    } shot_rule;
    glm::vec3 pick{0};      // group, index, count: one index of the group shows per equip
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
    unsigned swings{};      // melee light attacks that show it, bit 0 is the first; zero is all
    bool on_ads{};
    bool on_equip{};
    bool on_reload{};
    bool on_inspect{};
    bool on_kill{};         // every kill (Frame::kill_seconds)
    bool on_finisher{};     // the skin's kill finisher (Frame::finisher_seconds, skin_state.hpp)
    bool no_depth{};        // draw over the gun, for a water orb held in front of it
    bool ground{};          // lies on the floor and cannot hide the view, so its size never fades it
    bool sky{};             // a cloud or dome around the place: only where nothing else was drawn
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
    // How far (turns) the picture is turned on a sprite or beam that shows it with a game's own shader. Layers carry their
    // own `rotate`.
    float picture_turn{0};
    std::string axis;       // "x", "y" or "z" in the bone frame, empty for a camera facing sprite
    float jitter{0};        // beam wobble in cm
    std::optional<ParticleSpec> particles; // spawn many copies instead of one
    unsigned states{};      // state:: bits this effect is limited to; zero shows it in all of them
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
    // The bloom is drawn only for packs that ask for it: every look tuned before 2026-12-23 was judged without.
    bool bloom_pass{false};
    // Tone mapped with the game's film curve. Effects made in Blender were matched in its AgX curve and keep that.
    bool film{false};
    // Exposure of the game's light before that curve.
    float exposure{1};
    MaterialMotion material_motion;
    // The skin brings its own muzzle flash, so the stock one stays off.
    bool own_muzzle{};
    std::optional<TracerColor> tracer; // the skin's own bullet tracer
    std::vector<Effect> effects;
};

// One row of data/skins/registry.json that matches a viewmodel id.
struct SkinEntry {
    std::string family;
    std::string chroma;
    std::string vfx;  // descriptor path relative to the data root
    // Optional skin state rules and kill finisher on the registry row (av/core/skin_state.hpp).
    // A descriptor's own "state" and "finisher" win over these.
    nlohmann::json state{};
    nlohmann::json finisher{};
};
[[nodiscard]] std::optional<SkinEntry> find_skin(const nlohmann::json& registry, std::string_view id);

// Whether a fire effect belongs to this shot. `swing` counts a melee combo from zero.
// Whether the rules of a skin's script let a new shot start effects, per effect; `last` keeps each timer's last start.
[[nodiscard]] std::vector<bool> shot_starts(std::span<const Effect> effects, float at, float meter_before,
                                            float meter_after, std::vector<float>& last);
[[nodiscard]] bool shot_matches(const Effect& effect, bool heavy, unsigned swing);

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
    glm::vec2 uv2{0}, uv3{0}; // the last set again where the mesh has no more
};

struct PackedMesh {
    std::vector<PackedVertex> vertices;
    std::vector<std::uint16_t> indices;
    glm::vec3 bounds_min{0};
    glm::vec3 bounds_span{1};
};

// A sight's opening may end a few hundredths before the same picture's lasting copy starts. Its last look stays until then,
// or the sight is gone for a frame (SplashX, Reaver).
void let_sights_stay(std::span<Effect> effects);
void bridge_gaps(std::span<Effect> effects);

// Reads one mesh from the pack's manifest (`meshes` and `offsets` tables) and binary. A mesh entry
// with `"color": true` carries an RGBA8 vertex color after its uvs.
[[nodiscard]] PackedMesh read_mesh(const nlohmann::json& table, std::span<const std::byte> bytes,
                                   std::string_view name);

}
