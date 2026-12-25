#pragma once

#include "av/core/json.hpp"

#include <d3d11.h>
#include <glm/glm.hpp>
#include <wrl/client.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

// "gameShader" (docs/SKINS_VFX.md): a material drawn by the compiled pixel shader its own game made for it. The shader and
// its numbers lie in the local pack; this file only builds what stands around it: a vertex shader that matches, the
// buffers, and a layer that holds the light before the film curve.
namespace av::render::game_shader {

// What a shader can ask for each frame. View space, meters, as the viewmodel has it.
struct Frame {
    glm::mat4 projection{1};
    glm::mat4 view_to_world{1};
    glm::vec2 size{1};
    float seconds{};
    glm::vec3 sun{0, 1, 0};     // towards it, in view space
    glm::vec3 sun_light{};      // its color and strength, as the map gives them
    glm::vec3 ambient{1};       // hue of the light at the gun
    float place{3.5f};          // how bright the place is
    float cube_gain{1};
    float cube_mips{1};
    ID3D11ShaderResourceView* distance{}; // of particles: what stands behind each pixel, centimeters from the camera
    ID3D11ShaderResourceView* scene{};    // of particles: the light of the picture behind them, linear and before the film curve
    ID3D11ShaderResourceView* marks{};    // of particles: what each pixel belongs to (the game's stencil), one sample
    float pre_exposure{1};      // of particles: undoes the exposure of the layer they are drawn into
    ID3D11ShaderResourceView* cube{};
    bool mirrored{};            // left handed
    const struct PlainMesh* plain{}; // the mesh that is drawn next, for a material that reads it from buffers
    std::span<const glm::mat4> bones; // from the mesh's space to the view, for a material with the game's own vertex shader
    // Seconds since each of these began, below zero when it isn't on: draw, reload, inspect, shot. Then the magazine, 0 to 1.
    // Then seconds in the hand and since the last kill, the kills, and the skin's meter (any number, off without one).
    // Then the strikes of a knife: the first five light ones of a row and the heavy one. Last since aiming down the sight
    // and since leaving it.
    std::array<float, 17> clocks{-1, -1, -1, -1, -1, -1, -1, 0, meter_off, -1, -1, -1, -1, -1, -1, -1, -1};
    static constexpr float meter_off = -1e9f;
};

// What one particle of an effect brings its shader.
struct Particle {
    glm::vec4 color{1};      // linear light and opacity, as the emitter has them
    glm::vec4 dynamic{0};    // the emitter's own numbers for its material (ParameterDynamic)
    glm::vec4 cell{1, 1, 0, 0}; // of a sheet of pictures: size and place
    glm::vec4 next{0};       // place of the next cell, how far it already shows, then how much of its life is over, 0 to 1
    ID3D11Buffer* axes{};    // two vec4 per vertex of its mesh: first axis; normal and which way the second axis points
    glm::vec4 flight{0};     // which way it flies in view space, and how fast in centimeters a second
};

// The effects' vertices (slot 0), for a mesh drawn with the game's own vertex shader.
struct ParticleVertex {
    glm::vec3 position, normal;
    glm::vec2 uv, uv1;
    glm::vec4 color{1};
    glm::vec2 uv2{uv1}, uv3{uv2}; // the last set again where there are no more
};

// How the caller's vertices (slot 0) lie in memory.
struct VertexPlaces {
    unsigned position{}, tangent{}, joints{}, weights{};
};
// What the game's vertex shaders read besides (slot 1).
struct MoreVertex {
    glm::vec4 normal{0}; // w: which way the third axis points
    std::array<glm::vec2, 4> uv{};
    std::array<std::uint8_t, 4> color{255, 255, 255, 255};
    // In the game's own space, as the normal: the packs keep the mesh with its second axis the other way round.
    glm::vec3 position{0};
    glm::vec4 tangent{0};
};
// The same for plain meshes of the game, whose vertex shaders look their data up in buffers.
struct PlainMesh {
    PlainMesh(ID3D11Device* device, std::span<const MoreVertex> vertices, std::span<const glm::vec4> tangents);
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> uv, axes, color;
};

class Material {
public:
    using Bytes = std::function<std::span<const std::byte>(const std::string& name)>;
    using Picture = std::function<ID3D11ShaderResourceView*(const std::string& name, bool color)>;

    // Throws with the reason when the shader or its description can't be used.
    static std::shared_ptr<Material> load(ID3D11Device* device, const nlohmann::json& spec, const Bytes& bytes,
                                          const Picture& picture, const VertexPlaces& places);
    // The same for a particle. `effect_source`: the effects' own shader text with `Vertex`, `Pixel` and `vs_main`, which
    // places it from the constants in b0. A vertex shader around it hands the game's pixel shader what it reads.
    static std::shared_ptr<Material> load_particle(ID3D11Device* device, const nlohmann::json& spec, const Bytes& bytes,
                                                   const Picture& picture, std::string_view effect_source);
    virtual ~Material() = default;

    // Everything but the mesh, the bones (b10) and the depth state. `component`: from the mesh's space to the view.
    virtual void bind(ID3D11DeviceContext* context, const Frame& frame, const glm::mat4& component) = 0;
    // For one made by load_particle: both shaders, their numbers and pictures, and a blend into a premultiplied layer.
    virtual void bind_particle(ID3D11DeviceContext* context, const Frame& frame, const glm::mat4& component,
                               const Particle& particle) = 0;
    [[nodiscard]] virtual bool see_through() const = 0;
    // Its color is a factor on the picture behind it (light cast on the gun): for a particle, drawn into a layer of factors.
    [[nodiscard]] virtual bool modulates() const = 0;
    // Whether it reads Frame::scene or Frame::marks; both cost a pass.
    [[nodiscard]] virtual bool reads_scene() const = 0;
    [[nodiscard]] virtual bool reads_marks() const = 0;
    // Drawn by the game's own vertex shader: the mesh then needs its MoreVertex stream in slot 1.
    [[nodiscard]] virtual bool own_vertices() const = 0;
    // One of them made for plain meshes: `component` then holds the bone as well, and Frame::plain the mesh.
    [[nodiscard]] virtual bool plain() const = 0;
};

// The light of all game shaded parts, 16 bit float, with the samples of the depth buffer. Alpha is how much of the
// picture behind still shows (1 = nothing drawn).
class Layer {
public:
    explicit Layer(ID3D11Device* device);
    ~Layer();
    void open(ID3D11DeviceContext* context, ID3D11DepthStencilView* depth);
    // The light behind glass: the picture in `target` with what the layer already holds over it. Goes on with the layer.
    ID3D11ShaderResourceView* scene(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth);
    // Film curve, then over `target`, which holds encoded sRGB. Leaves its own shaders bound.
    void composite(ID3D11DeviceContext* context, ID3D11RenderTargetView* target);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace av::render::game_shader
