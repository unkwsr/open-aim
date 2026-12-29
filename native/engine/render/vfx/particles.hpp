#pragma once

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// Spawned particles of one effect (descriptor field "particles", docs/SKINS_VFX.md). Every value is
// a closed function of time and a hash, so there is no simulation state: any frame rate, a paused
// clock and a single screenshot all show the same picture.
namespace av::vfx {

struct Range3 {
    glm::vec3 low{0};
    glm::vec3 high{0};
};

struct ParticleSpec {
    // Seconds at which each particle is born, after the event (or inside each period of a loop).
    std::vector<float> births;
    float period{};              // loop length in seconds; zero plays once per event
    glm::vec2 life{1};           // seconds, random between
    float hold{};                // seconds its last look stays after that, see bridge_gaps
    // Unreal frame, centimeters, relative to the effect placement.
    Range3 location;
    Range3 velocity;             // per second
    Range3 acceleration;
    glm::vec2 lift{0};           // acceleration straight up in the world, random between
    glm::vec4 drift{0};          // acceleration along the world's two level axes (x, z), low then high
    glm::vec2 drag{0};           // velocity lost per second (exponential)
    glm::vec3 sphere{0};         // radius low, radius high, one when only the shell is used
    glm::vec2 radial_velocity{0}; // along the direction from the start point
    Range3 size{{1, 1, 1}, {1, 1, 1}}; // multiplies the effect size or extent
    bool uniform_size{};         // one random number for the three axes
    Range3 rotation;             // mesh start rotation, turns as roll, pitch, yaw
    Range3 rotation_rate;        // turns per second
    glm::vec2 spin{0};           // sprite start angle, turns
    glm::vec2 spin_rate{0};      // turns per second
    Range3 orbit_offset;
    Range3 orbit_rotation;       // turns
    Range3 orbit_rate;           // turns per second
    glm::vec3 mesh_pivot{0};     // moves the mesh before it is scaled and turned
    float camera_lift{};         // centimeters toward the camera
    glm::vec2 alpha{1};          // multiplies the effect alpha, random between
    std::vector<glm::vec4> size_curve;  // age, then a factor per axis
    std::vector<glm::vec4> color_curve; // age, then an rgb factor
    std::vector<glm::vec2> alpha_curve;
    std::vector<glm::vec2> frame_curve; // age, flipbook cell
    bool random_frame{};
    bool frame_blend{}; // a game's own shader fades from one cell into the next
    glm::vec2 flip{0};           // chance to mirror the picture (not the place) across and along, 1 = always
    bool flip_together{};        // one throw for both
    // One matrix per birth (mirrored, relative to the bone) for particles that stay where a moving
    // blade left them. Empty when they follow the bone.
    std::vector<glm::mat4> anchors;
    bool world{};                // stays where it was born while its bone moves on (Frame::bone_at)
    bool along_velocity{};       // sprites stretch along their flight instead of a fixed axis
    std::uint32_t seed{};
};

struct ParticleState {
    glm::mat4 local{1};          // placement inside the effect frame, mirrored like local_matrix
    glm::vec3 size{1};           // current size factor (already in `local` for meshes)
    glm::bvec2 flip{false};      // the picture is mirrored across, along
    glm::vec3 color{1};
    float alpha{1};
    float age{};                 // 0 at birth, 1 at death
    float spin{};                // radians
    glm::vec3 heading{0};        // unit flight direction, mirrored; zero while at rest
    float speed{};               // centimeters a second along it
    float lift_seconds{};        // squared age times half the lift, centimeters along world up
    glm::vec2 drift_seconds{0};  // the same along the world's x and z
    int frame{-1};               // flipbook cell, or negative to follow the age
    float frame_part{};          // how far it is on the way to the next one
};

constexpr std::size_t max_births = 128;

[[nodiscard]] ParticleSpec parse_particles(const nlohmann::json& spec, std::string_view name);

// The age a game shader sees. The game gives a particle without a lifetime no age at all: it stays at 0, and shaders
// read anything above as already on its way (Gaia's Vengeance: the ring of the sight was cut away).
inline constexpr float lasting_life = 1e6f;
[[nodiscard]] inline float shader_age(const ParticleSpec& spec, float age)
{
    return spec.life.x >= lasting_life ? 0.f : age;
}

// State of birth `index` at `seconds` on the effect clock, or nothing while it is not alive.
[[nodiscard]] std::optional<ParticleState> particle_at(const ParticleSpec& spec, std::size_t index,
                                                       float seconds, std::uint32_t shot = 0);

}
