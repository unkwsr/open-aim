#include "system.hpp"
#include "../viewmodel/game_shader.hpp"

#include <d3d11.h>
#include <d3dcompiler.h>
#include "av/core/log.hpp"
#include "av/render/shader_cache.hpp"
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <random>
#include <sstream>
#include <stdexcept>
#include <unordered_map>

namespace av::vfx {
namespace {

using Microsoft::WRL::ComPtr;

constexpr const char shader[] =
#include "shader.inc"
;

using Vertex = av::render::game_shader::ParticleVertex;

struct Constants {
    glm::mat4 world;
    glm::mat4 projection;
    glm::vec4 tint;
    glm::vec4 mode;
    glm::vec4 shape;
    glm::vec4 extent;
    glm::vec4 axis;
    glm::vec4 color_info;
    glm::vec4 color_extra;
    glm::vec4 camera;
    std::array<glm::vec4, 3> layer_a;
    std::array<glm::vec4, 3> layer_b;
    glm::vec4 layer_op;
    glm::vec4 layer_flags;
    glm::vec4 layer_srgb;
    glm::vec4 layer_polar;
    glm::vec4 radial;
    glm::vec4 radial_shape;
    glm::vec4 layer_clamp;
    glm::vec4 blades;
    glm::vec4 turbine_a;
    glm::vec4 turbine_b;
    glm::vec4 turbine_c;
    glm::vec4 layer_bias;
    glm::vec4 wave_x;
    glm::vec4 wave_y;
    glm::vec4 distort;
    glm::vec4 distort_info;
    glm::vec4 bounds_min;
    glm::vec4 bounds_span;
    glm::vec4 emission;
    glm::vec4 dissolve{0};
    glm::vec4 style;
    glm::vec4 mote_offset;
    glm::vec4 ramp_control;
    glm::vec4 flow_uv;
    glm::vec4 flow_info;
    glm::vec4 flow_white;
    glm::vec4 erode_uv;
    glm::vec4 erode_info;
    glm::vec4 erode_edge;
    glm::vec4 rim;
    glm::vec4 screen;
    glm::vec4 edge_u;
    glm::vec4 edge_v;
    glm::vec4 flame;
    glm::vec4 flame_cut;
    glm::vec4 picture{0};
};

struct PostConstants {
    glm::vec4 a;  // texel size xy, threshold, strength
    glm::vec4 b;  // soft knee, bloom size, bg_is_srgb, exposure in front of the film curve (0: AgX)
    glm::vec4 c;  // factors on the frame behind
};

struct Target {
    ComPtr<ID3D11Texture2D> texture;
    ComPtr<ID3D11Texture2D> resolved;
    unsigned samples{1};
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11ShaderResourceView> srv;
    unsigned width{};
    unsigned height{};
    DXGI_FORMAT format{DXGI_FORMAT_UNKNOWN};
};

constexpr int bloom_levels = 5;
constexpr std::size_t max_shots = 6;       // overlapping fire effects in a spray
constexpr std::size_t max_particles = 192; // drawn per frame for one skin

void require(HRESULT status, const char* action);

Target make_target(ID3D11Device* device, unsigned width, unsigned height,
                   DXGI_FORMAT format = DXGI_FORMAT_R16G16B16A16_FLOAT, bool with_rtv = true, unsigned samples = 1)
{
    Target target;
    target.width = (std::max)(width, 1u);
    target.height = (std::max)(height, 1u);
    target.format = format;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = target.width;
    desc.Height = target.height;
    desc.MipLevels = desc.ArraySize = 1;
    desc.SampleDesc.Count = samples;
    target.samples = samples;
    desc.Format = format;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | (with_rtv ? D3D11_BIND_RENDER_TARGET : 0);
    require(device->CreateTexture2D(&desc, nullptr, &target.texture), "Create VFX target");
    if (with_rtv) {
        require(device->CreateRenderTargetView(target.texture.Get(), nullptr, &target.rtv),
                "Create VFX target view");
    }
    if (samples > 1) {
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        require(device->CreateTexture2D(&desc, nullptr, &target.resolved), "Create VFX resolve");
    }
    require(device->CreateShaderResourceView(target.resolved ? target.resolved.Get() : target.texture.Get(), nullptr, &target.srv),
            "Create VFX sampler view");
    return target;
}

bool is_srgb_format(DXGI_FORMAT format)
{
    return format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
           format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
}

struct Mesh {
    ComPtr<ID3D11Buffer> vertices;
    ComPtr<ID3D11Buffer> indices;
    ComPtr<ID3D11Buffer> axes{}; // for a game's own vertex shader, see axes_of
    unsigned count{};
    glm::vec3 bounds_min{0};
    glm::vec3 bounds_span{1};
};

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

// The depth buffer's first sample as centimeters from the camera, for the shaders of a game.
constexpr char distance_shader[] = R"HLSL(
Texture2DMS<float> depth : register(t0);
RWTexture2D<float> distances : register(u0);
RWTexture2D<uint2> marks : register(u1);
cbuffer Lens : register(b0) { float4 lens; }; // two numbers of the projection
[numthreads(8, 8, 1)]
void cs_main(uint3 at : SV_DispatchThreadID) {
    float back = depth.Load(int2(at.xy), 0) + lens.x;
    float away = abs(back) > 1e-7 ? lens.y / back : 1e4;
    distances[at.xy] = (away > 0 ? min(away, 1e4) : 1e4) * 100;
    // Only the gun and the hands are in this depth buffer: the game's mark for first person, where its fake lights fall.
    marks[at.xy] = uint2(0, away > 0 && away < 100 ? 8 : 0);
}
)HLSL";

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> error;
    if (FAILED(av::render::cached_compile(shader, sizeof(shader) - 1, "vfx", nullptr, nullptr, entry, profile,
                          D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error))) {
        throw std::runtime_error(error ? static_cast<const char*>(error->GetBufferPointer())
                                       : "Could not compile the VFX shader");
    }
    return code;
}

ComPtr<ID3D11Buffer> buffer(ID3D11Device* device, unsigned bytes, unsigned binding,
                             const void* contents)
{
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = bytes;
    desc.BindFlags = binding;
    desc.Usage = contents ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT;
    D3D11_SUBRESOURCE_DATA initial{contents, 0, 0};
    ComPtr<ID3D11Buffer> result;
    require(device->CreateBuffer(&desc, contents ? &initial : nullptr, &result),
            "Create VFX buffer");
    return result;
}

// Per vertex the direction its picture runs in, then the normal and on which side the picture's other direction lies.
std::vector<glm::vec4> axes_of(const std::vector<Vertex>& vertices, const std::vector<std::uint16_t>& indices)
{
    std::vector<glm::vec3> across(vertices.size(), glm::vec3{0}), down(vertices.size(), glm::vec3{0});
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const auto &a = vertices.at(indices[i]), &b = vertices.at(indices[i + 1]), &c = vertices.at(indices[i + 2]);
        const glm::vec3 e = b.position - a.position, f = c.position - a.position;
        const glm::vec2 g = b.uv - a.uv, h = c.uv - a.uv;
        const float area = g.x * h.y - h.x * g.y;
        if (std::abs(area) < 1e-12f) continue;
        const float turn = area < 0 ? -1.f : 1.f; // weighted by the triangle's size, as its area isn't divided out
        for (int k = 0; k < 3; ++k) {
            across[indices[i + k]] += (e * h.y - f * g.y) * turn;
            down[indices[i + k]] += (f * g.x - e * h.x) * turn;
        }
    }
    std::vector<glm::vec4> out;
    out.reserve(vertices.size() * 2);
    for (std::size_t i = 0; i < vertices.size(); ++i) {
        const glm::vec3 n = glm::dot(vertices[i].normal, vertices[i].normal) > 1e-12f ? glm::normalize(vertices[i].normal) : glm::vec3{0, 0, 1};
        glm::vec3 t = across[i] - n * glm::dot(n, across[i]);
        if (glm::dot(t, t) < 1e-12f) t = glm::cross(n, std::abs(n.z) < .9f ? glm::vec3{0, 0, 1} : glm::vec3{1, 0, 0});
        t = glm::normalize(t);
        out.emplace_back(t, 0.f);
        out.emplace_back(n, glm::dot(glm::cross(n, t), down[i]) < 0 ? -1.f : 1.f);
    }
    return out;
}

Mesh upload(ID3D11Device* device, const std::vector<Vertex>& vertices,
            const std::vector<std::uint16_t>& indices, glm::vec3 bounds_min = {0, 0, 0},
            glm::vec3 bounds_span = {1, 1, 1})
{
    Mesh mesh;
    mesh.vertices = buffer(device, static_cast<unsigned>(vertices.size() * sizeof(Vertex)),
                           D3D11_BIND_VERTEX_BUFFER, vertices.data());
    mesh.indices = buffer(device, static_cast<unsigned>(indices.size() * sizeof(std::uint16_t)),
                          D3D11_BIND_INDEX_BUFFER, indices.data());
    mesh.count = static_cast<unsigned>(indices.size());
    mesh.bounds_min = bounds_min;
    mesh.bounds_span = bounds_span;
    return mesh;
}

constexpr int beam_segments = 32;

Mesh quad(ID3D11Device* device)
{
    return upload(device,
        {{{0, 0, 0}, {0, 0, 1}, {0, 0}, {0, 0}, {1, 1, 1, 1}},
         {{0, 0, 0}, {0, 0, 1}, {1, 0}, {1, 0}, {1, 1, 1, 1}},
         {{0, 0, 0}, {0, 0, 1}, {0, 1}, {0, 1}, {1, 1, 1, 1}},
         {{0, 0, 0}, {0, 0, 1}, {1, 1}, {1, 1}, {1, 1, 1, 1}}},
        {0, 1, 2, 2, 1, 3});
}

// The same card with real corners, for a game's own vertex shader.
Mesh card(ID3D11Device* device, int quarters)
{
    std::vector<Vertex> vertices;
    for (const float v : {0.f, 1.f})
        for (const float u : {0.f, 1.f}) {
            glm::vec2 at{u, v};
            for (int i = 0; i < quarters; ++i) at = {1 - at.y, at.x};
            vertices.push_back({{u - .5f, .5f - v, 0}, {0, 0, 1}, at, at, {1, 1, 1, 1}});
        }
    const std::vector<std::uint16_t> indices{0, 1, 2, 2, 1, 3};
    auto out = upload(device, vertices, indices);
    const auto axes = axes_of(vertices, indices);
    out.axes = buffer(device, static_cast<unsigned>(axes.size() * sizeof(axes[0])), D3D11_BIND_VERTEX_BUFFER, axes.data());
    return out;
}

// Where vs_main puts a sprite, as a matrix for that card.
glm::mat4 card_place(const Constants& cb)
{
    const glm::vec3 center{cb.world[3]}, eye = glm::normalize(center + glm::vec3{0, 0, -1e-6f});
    glm::vec3 across{1, 0, 0}, along{0, 1, 0};
    if (cb.axis.w > .5f) {
        along = glm::normalize(glm::mat3{cb.world} * glm::vec3{cb.axis});
        along -= eye * glm::dot(along, eye);
        if (glm::dot(along, along) < 1e-6f) along = glm::cross(glm::vec3{1, 0, 0}, eye);
        along = glm::normalize(along);
        across = glm::normalize(glm::cross(along, eye));
    }
    const float sine = cb.distort_info.z, cosine = cb.distort_info.w;
    const glm::vec3 x = across * cosine + along * sine, y = along * cosine - across * sine;
    const glm::vec2 size = glm::abs(glm::vec2{cb.extent});
    return {{x * cb.extent.x, 0}, {y * cb.extent.y, 0}, {glm::cross(x, y) * ((size.x + size.y) * .5f), 0},
            {center + y * (cb.extent.z * size.y), 1}};
}

Mesh strip(ID3D11Device* device)
{
    std::vector<Vertex> vertices;
    std::vector<std::uint16_t> indices;
    for (int i = 0; i <= beam_segments; ++i) {
        const float t = static_cast<float>(i) / beam_segments;
        vertices.push_back({{0, 0, 0}, {0, 0, 1}, {t, 0}, {t, 0}, {1, 1, 1, 1}});
        vertices.push_back({{0, 0, 0}, {0, 0, 1}, {t, 1}, {t, 1}, {1, 1, 1, 1}});
    }
    for (int i = 0; i < beam_segments; ++i) {
        const auto a = static_cast<std::uint16_t>(i * 2);
        indices.insert(indices.end(), {a, static_cast<std::uint16_t>(a + 1),
                                        static_cast<std::uint16_t>(a + 2),
                                        static_cast<std::uint16_t>(a + 2),
                                        static_cast<std::uint16_t>(a + 1),
                                        static_cast<std::uint16_t>(a + 3)});
    }
    return upload(device, vertices, indices);
}

// Muzzle effects ride the animated Muzzle bone so they follow fire recoil, ADS and handedness.
// descriptor.cpp resolves the Muzzle to MuzzlePoint fallback.

glm::vec3 axis_vector(std::string_view axis)
{
    return axis == "x" ? glm::vec3{1, 0, 0} : axis == "y" ? glm::vec3{0, 1, 0}
         : axis == "z" ? glm::vec3{0, 0, 1} : glm::vec3{0};
}

float curve_at(const std::vector<glm::vec2>& points, float t)
{
    if (points.empty()) {
        return 0.f;
    }
    if (t <= points.front().x) {
        return points.front().y;
    }
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (t <= points[i].x) {
            const float span = points[i].x - points[i - 1].x;
            const float mix = span > 0.f ? (t - points[i - 1].x) / span : 0.f;
            return glm::mix(points[i - 1].y, points[i].y, mix);
        }
    }
    return points.back().y;
}

// The emitter's numbers for its shader at a particle age.
glm::vec4 numbers_at(const std::vector<std::array<float, 5>>& points, float t)
{
    if (points.empty()) return glm::vec4{0};
    const auto row = [&](std::size_t i) { return glm::vec4{points[i][1], points[i][2], points[i][3], points[i][4]}; };
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (t > points[i][0]) continue;
        if (!i) return row(0);
        const float span = points[i][0] - points[i - 1][0];
        return glm::mix(row(i - 1), row(i), span > 0.f ? (t - points[i - 1][0]) / span : 1.f);
    }
    return row(points.size() - 1);
}

// U and V offset of a layer at a particle age.
glm::vec2 offset_at(const std::vector<glm::vec3>& points, float t)
{
    if (points.empty()) return {0, 0};
    if (t <= points.front().x) return {points.front().y, points.front().z};
    for (std::size_t i = 1; i < points.size(); ++i) {
        if (t <= points[i].x) {
            const float span = points[i].x - points[i - 1].x;
            const auto at = glm::mix(points[i - 1], points[i],
                                     span > 0.f ? (t - points[i - 1].x) / span : 0.f);
            return {at.y, at.z};
        }
    }
    return {points.back().y, points.back().z};
}

// Scale and offset of a flow or erode picture. Whole turns of the scroll are dropped, so a long
// session does not lose precision.
glm::vec4 map_place(const Layer& layer, float seconds, float age)
{
    auto offset = layer.offset + layer.age_scroll * age + offset_at(layer.offset_curve, age);
    offset += glm::fract(layer.scroll * seconds);
    return {layer.scale, offset};
}

float smooth_window(float edge0, float edge1, float x)
{
    if (edge1 <= edge0) {
        return 1.f;
    }
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

bool timed_active(const Effect& effect, float seconds)
{
    if (seconds < 0) {
        return false;
    }
    return seconds >= effect.delay && seconds <= effect.delay + effect.lifetime;
}

// The remaining fraction of a one-shot effect after its delay, shaped by the optional fade
// windows from the cooked FXC timeline.
float timed_life(const Effect& effect, float seconds)
{
    const float local = seconds - effect.delay;
    float life = effect.fade_with_life ? 1.f - local / (std::max)(effect.lifetime, 1e-4f) : 1.f;
    if (effect.fade_in.y > effect.fade_in.x) {
        life *= smooth_window(effect.fade_in.x, effect.fade_in.y, local);
    }
    if (effect.fade_out.y > effect.fade_out.x) {
        life *= 1.f - smooth_window(effect.fade_out.x, effect.fade_out.y, local);
    }
    return std::clamp(life, 0.f, 1.f);
}

struct Playback {
    bool active{true};
    float life{1};
    float age{};
};

glm::mat4 tip_matrix(const Effect& effect, const Frame& frame)
{
    return effect.bone == "MuzzlePoint_Silencer"
        ? glm::translate(glm::mat4{1}, frame.muzzle_tip) : glm::mat4{1};
}

// Seconds since the event that starts a particle effect. Loops run on the shared clock.
float particle_clock(const Effect& effect, const Frame& frame)
{
    if (effect.particles->period > 0.f && effect.on_idle) return frame.seconds;
    if (effect.on_fire || effect.on_heavy_fire) return frame.fire_seconds;
    if (effect.on_equip) return frame.equip_seconds;
    if (effect.on_reload) return frame.reload_seconds;
    if (effect.on_inspect) return frame.inspect_seconds;
    if (effect.on_kill) return frame.kill_seconds;
    if (effect.on_finisher) return frame.finisher_seconds;
    if (effect.on_ads) return frame.ads_seconds;
    return frame.seconds;
}

// What is left of a swing's effects after something else took over: they go out where the blade was.
float cut_fade(const Effect& effect, const Frame& frame)
{
    constexpr float seconds = .08f;
    const bool swing = (effect.on_fire || effect.on_heavy_fire) && !effect.on_idle;
    return swing && frame.fire_cut >= 0.f ? std::clamp(1.f - frame.fire_cut / seconds, 0.f, 1.f) : 1.f;
}

Playback playback(const Effect& effect, const Frame& frame)
{
    if (effect.on_ads) {
        // One-shot parts of the frame (its fade in flash) run once from the moment the sight opens.
        if (effect.lifetime > 0.f) {
            return {frame.ads > 0 && timed_active(effect, frame.ads_seconds),
                    timed_life(effect, frame.ads_seconds),
                    std::clamp((frame.ads_seconds - effect.delay) / effect.lifetime, 0.f, 1.f)};
        }
        return {frame.ads > 0, frame.ads, 1 - frame.ads};
    }
    if (effect.states && frame.states && !(effect.states & frame.states)) return {false};
    if (effect.on_idle) return {};
    float elapsed;
    if (effect.on_fire || effect.on_heavy_fire) {
        if (!shot_matches(effect, frame.fire_heavy, frame.swing)) return {false};
        elapsed = frame.fire_seconds - (std::max)(frame.fire_cut, 0.f);
    } else if (effect.on_equip) {
        elapsed = frame.equip_seconds;
    } else if (effect.on_reload) {
        elapsed = frame.reload_seconds;
    } else if (effect.on_inspect) {
        elapsed = frame.inspect_seconds;
    } else if (effect.on_kill) {
        elapsed = frame.kill_seconds;
    } else if (effect.on_finisher) {
        elapsed = frame.finisher_seconds;
    } else {
        return {};
    }
    return {timed_active(effect, elapsed), timed_life(effect, elapsed),
            std::clamp((elapsed - effect.delay) / (std::max)(effect.lifetime, 1e-4f), 0.f, 1.f)};
}


}

struct System::Impl {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11SamplerState> clamped;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11RasterizerState> cull_back;
    ComPtr<ID3D11RasterizerState> cull_front;
    ComPtr<ID3D11BlendState> translucent;
    ComPtr<ID3D11BlendState> upsample;
    ComPtr<ID3D11BlendState> replace;
    ComPtr<ID3D11DepthStencilState> no_depth;
    ComPtr<ID3D11VertexShader> screen_vs;
    ComPtr<ID3D11PixelShader> threshold_ps;
    ComPtr<ID3D11PixelShader> down_ps;
    ComPtr<ID3D11PixelShader> up_ps;
    ComPtr<ID3D11PixelShader> composite_ps;
    ComPtr<ID3D11Buffer> post_constants;
    ComPtr<ID3D11Device> gpu;
    std::unordered_map<std::string, MaterialEffect> materials;
    // Seeded per session so idle glow pulses never repeat the same pattern.
    std::minstd_rand pulse_random{std::random_device{}()};
    float last_time{};
    float idle_start{};
    float pulse_start{};
    float next_pulse{};
    float rise{}, fall{}, amplitude{}, idle_pulse{}, inspect_triangle{}, equip_glow{};
    Target hdr;
    Target background;
    Target factors; // what game shaders multiply the frame behind with, made when the first of them shows
    bool factors_open{};
    void bind_factors(ID3D11DeviceContext* context);
    std::array<Target, bloom_levels> mips;
    ComPtr<ID3D11RenderTargetView> final_view;
    ComPtr<ID3D11DepthStencilView> depth_view;
    D3D11_TEXTURE2D_DESC target_desc{};
    D3D11_VIEWPORT viewport{};
    bool hdr_active{};
    bool hdr_open{}; // this frame's layer exists (open_hdr)
    float bloom_scale{1};
    std::optional<glm::vec4> bloom_look;
    // Start times of the latest shots, newest last, so a spray keeps the sparks of earlier ones.
    struct Shot {
        float at;
        std::uint32_t id;
        unsigned spray;
        bool heavy;
        unsigned swing;
        std::vector<bool> starts; // per effect: what the skin's script allowed at that moment
    };
    std::vector<Shot> shots;
    std::vector<float> shot_timers; // last start of each script timer
    std::uint32_t shot_count{};
    // Which of a group of random effects shows; it changes with every equip.
    std::uint32_t equip_id{std::random_device{}()};
    float equip_at{-1e9f};
    // The gun's depth, copied once in a frame that has effects fading against it.
    ComPtr<ID3D11Texture2D> depth_copy;
    ComPtr<ID3D11ShaderResourceView> depth_srv;
    D3D11_TEXTURE2D_DESC depth_desc{};
    bool depth_ready{};
    bool copy_depth(ID3D11DeviceContext* context);
    // The same in centimeters, made once in a frame that draws with the shaders of a game.
    ComPtr<ID3D11ComputeShader> measure;
    ComPtr<ID3D11Buffer> lens;
    ComPtr<ID3D11Texture2D> distance;
    ComPtr<ID3D11ShaderResourceView> distance_srv;
    ComPtr<ID3D11UnorderedAccessView> distance_uav;
    ComPtr<ID3D11Texture2D> marks;
    ComPtr<ID3D11ShaderResourceView> marks_srv;
    ComPtr<ID3D11UnorderedAccessView> marks_uav;
    ComPtr<ID3D11ComputeShader> scene_cs;
    ComPtr<ID3D11Texture2D> scene;
    ComPtr<ID3D11ShaderResourceView> scene_srv;
    ComPtr<ID3D11UnorderedAccessView> scene_uav;
    bool scene_ready{};
    ID3D11ShaderResourceView* scene_light(ID3D11DeviceContext* context);
    bool distance_ready{};
    ID3D11ShaderResourceView* distances(ID3D11DeviceContext* context, const glm::mat4& projection);
    ComPtr<ID3D11DepthStencilState> depth;
    Descriptor descriptor;
    // Per effect: what draw() would otherwise look up by name every frame.
    struct Bound {
        const Mesh* mesh{};
        std::array<ID3D11ShaderResourceView*, 7> views{};
        std::shared_ptr<av::render::game_shader::Material> game; // effects with the shader of their own game
        // The bone of the last skeleton asked for; a system sees one gun and one or two arm rigs.
        const std::string* names{};
        std::size_t name_count{};
        int bone{-1};
    };
    std::vector<Bound> bound;
    // Ribbons (Effect::trail): the particles that left the bone, oldest first, and where the bone was last.
    struct TrailPoint {
        float born;
        std::uint32_t id;
        glm::mat4 from; // the effect's place in the world at that moment
        float tiled;
    };
    struct Trail {
        std::vector<TrailPoint> points;
        std::uint32_t next{};
        float until{-1e9f}; // born up to here
        glm::mat4 last{1};
        ComPtr<ID3D11Buffer> vertices;
    };
    std::unordered_map<std::size_t, Trail> trails;
    ComPtr<ID3D11Buffer> trail_indices;
    unsigned grow_trail(ID3D11DeviceContext* context, std::size_t effect_index, const Frame& frame, const glm::mat4& world);
    std::vector<float> gains; // per effect, set_effect_gains; empty = all 1
    // Views resolved once at construction, owned by the caller's texture cache.
    std::unordered_map<std::string, ID3D11ShaderResourceView*> views;
    std::unordered_map<std::string, Mesh> meshes;
    Mesh sprite;
    Mesh beam;
    std::array<Mesh, 4> cards; // the picture turned by 0 to 3 quarters
};

constexpr std::size_t max_trail = 256;

// Lets the ribbon's particles leave and fly on, and lays the strip through them. Returns how many indices to draw.
unsigned System::Impl::grow_trail(ID3D11DeviceContext* context, std::size_t effect_index, const Frame& frame, const glm::mat4& world)
{
    const auto& effect = descriptor.effects[effect_index];
    const auto& particles = *effect.particles;
    auto& trail = trails[effect_index];
    const glm::mat4 view_to_world = frame.game ? frame.game->view_to_world : glm::mat4{1};
    const glm::mat4 here = view_to_world * world;
    const float now = frame.seconds, longest = (std::max)(particles.life.x, particles.life.y) + particles.hold;
    if (now < trail.until || now - trail.until > .25f) { // a new start, or the clock jumped: as if the bone had stood still
        trail.points.clear();
        trail.until = now - longest;
        trail.last = here;
    }
    const auto running = [&](float at) {
        return std::ranges::any_of(shots, [&](const Shot& shot) {
            return shot.spray >= effect.after_shots && shot.starts[effect_index] && at >= shot.at && at <= shot.at + effect.trail.stop;
        });
    };
    const auto place = [&](const TrailPoint& point) -> std::optional<std::pair<glm::vec3, ParticleState>> {
        const auto particle = particle_at(particles, 0, now - point.born, point.id);
        if (!particle) return std::nullopt;
        return std::pair{glm::vec3{point.from * particle->local[3]} + glm::vec3{particle->drift_seconds.x, particle->lift_seconds, particle->drift_seconds.y} * .01f, *particle};
    };
    const float step = 1.f / effect.trail.rate, before = trail.until;
    for (float at = (std::floor(before / step) + 1.f) * step; at <= now; at += step) {
        if (!running(at)) continue;
        const float part = std::clamp((at - before) / (std::max)(now - before, 1e-5f), 0.f, 1.f);
        const glm::mat4 from = trail.last * (1.f - part) + here * part;
        float tiled = 0;
        if (!trail.points.empty()) {
            // How far the one before had come when this one left.
            const auto& old = trail.points.back();
            const auto then = particle_at(particles, 0, at - old.born, old.id);
            tiled = old.tiled;
            if (then) {
                const glm::vec3 there = glm::vec3{old.from * then->local[3]} + glm::vec3{then->drift_seconds.x, then->lift_seconds, then->drift_seconds.y} * .01f;
                tiled += glm::length(there - glm::vec3{from[3]}) * 100.f / effect.trail.tile;
            }
        }
        trail.points.push_back({at, trail.next++, from, tiled});
    }
    trail.until = now;
    trail.last = here;
    std::erase_if(trail.points, [&](const TrailPoint& point) { return now - point.born >= longest; });
    if (trail.points.size() > max_trail) trail.points.erase(trail.points.begin(), trail.points.end() - max_trail);

    const glm::mat4 to_view = glm::inverse(view_to_world);
    struct Knot { glm::vec3 at; float width, along, tiled; glm::vec4 color; };
    std::vector<Knot> knots;
    for (auto point = trail.points.rbegin(); point != trail.points.rend(); ++point) { // the newest is the start of the picture
        const auto placed = place(*point);
        if (!placed) continue;
        const glm::vec3 at{to_view * glm::vec4{placed->first, 1}};
        const float along = knots.empty() ? 0.f : knots.back().along + glm::length(at - knots.back().at);
        knots.push_back({at, effect.extent.x * placed->second.size.x * .01f, along, point->tiled,
                         glm::vec4{placed->second.color, placed->second.alpha}});
    }
    if (knots.size() < 2 || knots.back().along < 1e-5f) return 0;
    std::vector<Vertex> vertices;
    glm::vec3 across{1, 0, 0};
    for (std::size_t i = 0; i < knots.size(); ++i) {
        const auto& knot = knots[i];
        const glm::vec3 ahead = knots[(std::min)(i + 1, knots.size() - 1)].at - knots[i ? i - 1 : 0].at;
        const glm::vec3 side = glm::cross(ahead, knot.at); // the camera is the origin
        if (const float size = glm::length(side); size > 1e-7f) across = side / size;
        const glm::vec3 normal = -glm::normalize(knot.at + glm::vec3{0, 0, -1e-5f});
        const float u = knot.along / knots.back().along;
        for (const float v : {0.f, 1.f}) {
            vertices.push_back({knot.at + across * ((v - .5f) * knot.width), normal, {u, v}, {knot.tiled, v}, knot.color});
        }
    }
    ComPtr<ID3D11Device> device;
    context->GetDevice(&device);
    if (!trail.vertices) {
        const D3D11_BUFFER_DESC desc{static_cast<UINT>(max_trail * 2 * sizeof(Vertex)), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER,
                                     D3D11_CPU_ACCESS_WRITE, 0, 0};
        require(device->CreateBuffer(&desc, nullptr, &trail.vertices), "Create a ribbon");
    }
    if (!trail_indices) {
        std::vector<std::uint16_t> indices;
        for (std::size_t i = 0; i + 1 < max_trail; ++i) {
            const auto n = static_cast<std::uint16_t>(i * 2);
            for (const int k : {0, 1, 2, 2, 1, 3}) indices.push_back(static_cast<std::uint16_t>(n + k));
        }
        trail_indices = buffer(device.Get(), static_cast<unsigned>(indices.size() * sizeof(std::uint16_t)), D3D11_BIND_INDEX_BUFFER, indices.data());
    }
    D3D11_MAPPED_SUBRESOURCE mapping{};
    require(context->Map(trail.vertices.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapping), "Map a ribbon");
    std::memcpy(mapping.pData, vertices.data(), vertices.size() * sizeof(Vertex));
    context->Unmap(trail.vertices.Get(), 0);
    return static_cast<unsigned>((knots.size() - 1) * 6);
}

// Reads the bound depth buffer into a texture the effect shader can sample. False when the format
// cannot be read; the effects then stay hard edged.
bool System::Impl::copy_depth(ID3D11DeviceContext* context)
{
    if (depth_ready) return depth_srv != nullptr;
    depth_ready = true;
    if (!depth_view) return false;
    ComPtr<ID3D11Resource> resource;
    depth_view->GetResource(&resource);
    ComPtr<ID3D11Texture2D> source;
    if (FAILED(resource.As(&source))) return false;
    D3D11_TEXTURE2D_DESC desc{};
    source->GetDesc(&desc);
    if (desc.Width != depth_desc.Width || desc.Height != depth_desc.Height ||
        desc.Format != depth_desc.Format || desc.SampleDesc.Count != depth_desc.SampleDesc.Count) {
        depth_desc = desc;
        depth_copy.Reset();
        depth_srv.Reset();
        const bool packed = desc.Format == DXGI_FORMAT_D24_UNORM_S8_UINT ||
                            desc.Format == DXGI_FORMAT_R24G8_TYPELESS;
        if (!packed && desc.Format != DXGI_FORMAT_D32_FLOAT && desc.Format != DXGI_FORMAT_R32_TYPELESS) {
            return false;
        }
        desc.Format = packed ? DXGI_FORMAT_R24G8_TYPELESS : DXGI_FORMAT_R32_TYPELESS;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.CPUAccessFlags = desc.MiscFlags = 0;
        D3D11_SHADER_RESOURCE_VIEW_DESC view{};
        view.Format = packed ? DXGI_FORMAT_R24_UNORM_X8_TYPELESS : DXGI_FORMAT_R32_FLOAT;
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        if (desc.ArraySize != 1 || FAILED(gpu->CreateTexture2D(&desc, nullptr, &depth_copy)) ||
            FAILED(gpu->CreateShaderResourceView(depth_copy.Get(), &view, &depth_srv))) {
            depth_copy.Reset();
            depth_srv.Reset();
            return false;
        }
    }
    if (!depth_copy) return false;
    context->CopyResource(depth_copy.Get(), source.Get());
    return true;
}

void System::Impl::bind_factors(ID3D11DeviceContext* context)
{
    if (factors.width != hdr.width || factors.height != hdr.height || factors.samples != hdr.samples) {
        factors = make_target(gpu.Get(), hdr.width, hdr.height, DXGI_FORMAT_R16G16B16A16_FLOAT, true, hdr.samples);
    }
    if (!factors_open) {
        const float one[4]{1, 1, 1, 1};
        context->ClearRenderTargetView(factors.rtv.Get(), one);
        factors_open = true;
    }
    context->OMSetRenderTargets(1, factors.rtv.GetAddressOf(), depth_view.Get());
}

ID3D11ShaderResourceView* System::Impl::distances(ID3D11DeviceContext* context, const glm::mat4& projection)
{
    if (distance_ready) return distance_srv.Get();
    distance_ready = true;
    if (!copy_depth(context)) {
        distance_srv.Reset();
        return nullptr;
    }
    if (!measure) {
        ComPtr<ID3DBlob> code, error;
        require(av::render::cached_compile(distance_shader, sizeof(distance_shader) - 1, "vfx distance", nullptr, nullptr, "cs_main",
                                         "cs_5_0", D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error), "Compile the distance shader");
        require(gpu->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &measure), "Create the distance shader");
        lens = buffer(gpu.Get(), sizeof(glm::vec4), D3D11_BIND_CONSTANT_BUFFER, nullptr);
    }
    D3D11_TEXTURE2D_DESC desc{};
    if (distance) distance->GetDesc(&desc);
    if (!distance_srv || desc.Width != depth_desc.Width || desc.Height != depth_desc.Height) {
        desc = {depth_desc.Width, depth_desc.Height, 1, 1, DXGI_FORMAT_R32_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT,
                D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, 0, 0};
        distance.Reset();
        distance_srv.Reset();
        distance_uav.Reset();
        marks.Reset();
        marks_srv.Reset();
        marks_uav.Reset();
        require(gpu->CreateTexture2D(&desc, nullptr, &distance), "Create the distance picture");
        require(gpu->CreateShaderResourceView(distance.Get(), nullptr, &distance_srv), "Create the distance view");
        require(gpu->CreateUnorderedAccessView(distance.Get(), nullptr, &distance_uav), "Create the distance target");
        desc.Format = DXGI_FORMAT_R8G8_UINT;
        require(gpu->CreateTexture2D(&desc, nullptr, &marks), "Create the marks");
        D3D11_SHADER_RESOURCE_VIEW_DESC view{}; // the game's shaders read its stencil, a picture with samples
        view.Format = desc.Format;
        view.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMS;
        require(gpu->CreateShaderResourceView(marks.Get(), &view, &marks_srv), "Create the marks view");
        require(gpu->CreateUnorderedAccessView(marks.Get(), nullptr, &marks_uav), "Create the marks target");
    }
    const glm::vec4 numbers{projection[2][2], projection[3][2], 0, 0};
    context->UpdateSubresource(lens.Get(), 0, nullptr, &numbers, 0, 0);
    context->CSSetShader(measure.Get(), nullptr, 0);
    context->CSSetConstantBuffers(0, 1, lens.GetAddressOf());
    context->CSSetShaderResources(0, 1, depth_srv.GetAddressOf());
    ID3D11UnorderedAccessView* const targets[2]{distance_uav.Get(), marks_uav.Get()};
    context->CSSetUnorderedAccessViews(0, 2, targets, nullptr);
    context->Dispatch((desc.Width + 7) / 8, (desc.Height + 7) / 8, 1);
    ID3D11ShaderResourceView* no_view = nullptr;
    ID3D11UnorderedAccessView* const no_targets[2]{};
    context->CSSetShaderResources(0, 1, &no_view);
    context->CSSetUnorderedAccessViews(0, 2, no_targets, nullptr);
    context->CSSetShader(nullptr, nullptr, 0);
    return distance_srv.Get();
}

ID3D11ShaderResourceView* System::Impl::scene_light(ID3D11DeviceContext* context)
{
    if (scene_ready) return scene_srv.Get();
    scene_ready = true;
    if (!scene_cs) {
        const auto code = compile("cs_scene", "cs_5_0");
        require(gpu->CreateComputeShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &scene_cs), "Create the scene light shader");
    }
    D3D11_TEXTURE2D_DESC desc{};
    if (scene) scene->GetDesc(&desc);
    if (desc.Width != background.width || desc.Height != background.height) {
        desc = {background.width, background.height, 1, 1, DXGI_FORMAT_R16G16B16A16_FLOAT, {1, 0}, D3D11_USAGE_DEFAULT,
                D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, 0, 0};
        scene.Reset();
        scene_srv.Reset();
        scene_uav.Reset();
        require(gpu->CreateTexture2D(&desc, nullptr, &scene), "Create the scene light");
        require(gpu->CreateShaderResourceView(scene.Get(), nullptr, &scene_srv), "Create the scene light view");
        require(gpu->CreateUnorderedAccessView(scene.Get(), nullptr, &scene_uav), "Create the scene light target");
    }
    const PostConstants post{{}, {0, 0, is_srgb_format(target_desc.Format) ? 1.f : 0.f, 0}, {}};
    context->UpdateSubresource(post_constants.Get(), 0, nullptr, &post, 0, 0);
    context->CSSetShader(scene_cs.Get(), nullptr, 0);
    context->CSSetConstantBuffers(1, 1, post_constants.GetAddressOf());
    context->CSSetShaderResources(0, 1, background.srv.GetAddressOf());
    context->CSSetUnorderedAccessViews(0, 1, scene_uav.GetAddressOf(), nullptr);
    context->Dispatch((desc.Width + 7) / 8, (desc.Height + 7) / 8, 1);
    ID3D11ShaderResourceView* no_view = nullptr;
    ID3D11UnorderedAccessView* no_target = nullptr;
    context->CSSetShaderResources(0, 1, &no_view);
    context->CSSetUnorderedAccessViews(0, 1, &no_target, nullptr);
    context->CSSetShader(nullptr, nullptr, 0);
    return scene_srv.Get();
}

System::System(ID3D11Device* device, Descriptor descriptor, const nlohmann::json& table,
               std::span<const std::byte> bytes, TextureLookup textures, BytesLookup files)
    : impl_(std::make_unique<Impl>())
{
    auto& s = *impl_;
    s.descriptor = std::move(descriptor);
    idle_bones_ = s.descriptor.idle_bones;
    // Older packs can still draw their idle and fire effects before the optic art is imported.
    const auto packed_textures = table.value("textures", std::vector<std::string>{});
    std::erase_if(s.descriptor.effects, [&](const Effect& effect) {
        return effect.on_ads && std::ranges::any_of(effect.layers, [&](const Layer& layer) {
            return std::ranges::find(packed_textures, layer.texture) == packed_textures.end();
        });
    });
    // Dev aid: AIMVAL_VFX_EXPOSURE=<number> tries another exposure without touching the pack.
    char* exposure = nullptr;
    std::size_t exposure_size = 0;
    if (_dupenv_s(&exposure, &exposure_size, "AIMVAL_VFX_EXPOSURE") == 0 && exposure) {
        const float value = std::strtof(exposure, nullptr);
        std::free(exposure);
        if (value > 0) {
            s.descriptor.exposure = (std::min)(value, 10.f);
        }
    }
    // Dev aid: AIMVAL_VFX_BLOOM=1 or 0 turns the bloom pass on or off without touching the pack.
    char* bloom = nullptr;
    std::size_t bloom_size = 0;
    if (_dupenv_s(&bloom, &bloom_size, "AIMVAL_VFX_BLOOM") == 0 && bloom) {
        if (*bloom == '0' || *bloom == '1') s.descriptor.bloom_pass = *bloom == '1';
        std::free(bloom);
    }
    // The exposure is meant for the light of the game's own particles. Sights, counters and outlines were tuned as
    // they show, and light cast on the gun is a factor on the picture behind it: both keep their brightness.
    if (s.descriptor.film && s.descriptor.exposure != 1.f) {
        const float keep = 1.f / s.descriptor.exposure;
        for (auto& effect : s.descriptor.effects) {
            if (!effect.game_shader.is_null() || (effect.particles && !effect.on_ads && !effect.light)) continue;
            effect.color.rgb *= keep;
            effect.color.low_rgb *= keep;
            effect.rim.color *= keep;
            effect.flow.white *= keep;
            effect.erode.edge *= keep;
        }
    }
    // Dev aid: AIMVAL_VFX_ONLY=name,name keeps only the named effects, to inspect one at a time.
    char* only = nullptr;
    std::size_t only_size = 0;
    if (_dupenv_s(&only, &only_size, "AIMVAL_VFX_ONLY") == 0 && only) {
        std::stringstream names(only);
        std::vector<std::string> keep;
        for (std::string item; std::getline(names, item, ',');) {
            keep.push_back(item);
        }
        std::free(only);
        std::erase_if(s.descriptor.effects, [&](const Effect& effect) {
            return std::ranges::find(keep, effect.name) == keep.end();
        });
    }
    const auto vertex = compile("vs_main", "vs_5_0");
    const auto pixel = compile("ps_main", "ps_5_0");
    require(device->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr,
                                       &s.vs), "Create VFX vertex shader");
    require(device->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr,
                                      &s.ps), "Create VFX pixel shader");
    constexpr D3D11_INPUT_ELEMENT_DESC elements[] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, position)},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex, normal)},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv)},
        {"TEXCOORD", 1, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(Vertex, uv1)},
        {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, offsetof(Vertex, color)},
    };
    require(device->CreateInputLayout(elements, 5, vertex->GetBufferPointer(),
                                      vertex->GetBufferSize(), &s.layout), "Create VFX layout");
    s.constants = buffer(device, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, nullptr);
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampling, &s.sampler), "Create VFX sampler");
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    require(device->CreateSamplerState(&sampling, &s.clamped), "Create VFX clamp sampler");
    D3D11_RASTERIZER_DESC rasterizer{};
    rasterizer.FillMode = D3D11_FILL_SOLID;
    rasterizer.CullMode = D3D11_CULL_NONE;
    rasterizer.DepthClipEnable = true;
    rasterizer.MultisampleEnable = true;
    require(device->CreateRasterizerState(&rasterizer, &s.raster), "Create VFX rasterizer");
    // Single sided effect materials cull like Riot does. The glTF meshes wind counter clockwise
    // around their normals, so that is the front face.
    rasterizer.FrontCounterClockwise = TRUE;
    rasterizer.CullMode = D3D11_CULL_BACK;
    require(device->CreateRasterizerState(&rasterizer, &s.cull_back), "Create VFX cull state");
    rasterizer.CullMode = D3D11_CULL_FRONT;
    require(device->CreateRasterizerState(&rasterizer, &s.cull_front), "Create VFX cull state");
    D3D11_BLEND_DESC blending{};
    auto& target = blending.RenderTarget[0];
    target.BlendEnable = true;
    // VALORANT's effect materials are unlit translucent: emissive * opacity + background *
    // (1 - opacity). The shader writes the premultiplied color and the opacity.
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blending, &s.translucent), "Create VFX blend state");
    target.SrcBlend = D3D11_BLEND_SRC_ALPHA;
    target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    target.SrcBlendAlpha = D3D11_BLEND_ZERO;
    target.DestBlendAlpha = D3D11_BLEND_ONE;
    require(device->CreateBlendState(&blending, &s.upsample), "Create VFX bloom blend state");
    target.BlendEnable = false;
    require(device->CreateBlendState(&blending, &s.replace), "Create VFX copy blend state");
    D3D11_DEPTH_STENCIL_DESC flat{};
    require(device->CreateDepthStencilState(&flat, &s.no_depth), "Create VFX flat depth state");
    s.gpu = device;
    const auto make_pixel = [&](const char* entry, ComPtr<ID3D11PixelShader>& out) {
        const auto code = compile(entry, "ps_5_0");
        require(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr,
                                          &out), "Create VFX post shader");
    };
    const auto screen = compile("vs_screen", "vs_5_0");
    require(device->CreateVertexShader(screen->GetBufferPointer(), screen->GetBufferSize(), nullptr,
                                       &s.screen_vs), "Create VFX screen shader");
    make_pixel("ps_threshold", s.threshold_ps);
    make_pixel("ps_down", s.down_ps);
    make_pixel("ps_up", s.up_ps);
    make_pixel("ps_composite", s.composite_ps);
    s.post_constants = buffer(device, sizeof(PostConstants), D3D11_BIND_CONSTANT_BUFFER, nullptr);
    D3D11_DEPTH_STENCIL_DESC test{};
    test.DepthEnable = true;
    test.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    test.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&test, &s.depth), "Create VFX depth state");

    for (const auto& effect : s.descriptor.effects) {
        if (effect.kind == Kind::material) {
            s.materials.emplace(effect.material.group, effect.material);
            continue;
        }
        for (const auto& layer : effect.layers) {
            s.views.try_emplace("m:" + layer.texture, textures(layer.texture, false));
        }
        if (!effect.distort.texture.empty()) {
            s.views.try_emplace("m:" + effect.distort.texture, textures(effect.distort.texture, false));
        }
        for (const auto* map : {&effect.flow.map, &effect.erode.map, &effect.flame.map}) {
            if (!map->texture.empty()) s.views.try_emplace("m:" + map->texture, textures(map->texture, false));
        }
        const auto& ramp = !effect.color.picture.empty() ? effect.color.picture
            : effect.color.lut.empty() ? effect.color.gradient : effect.color.lut;
        s.views.try_emplace("c:" + ramp, textures(ramp, true));
    }
    s.views.try_emplace("m:", textures("", false));
    s.sprite = quad(device);
    s.beam = strip(device);
    for (int i = 0; i < 4; ++i) s.cards[i] = card(device, i);
    // Mesh table: { meshes: { name: { verts, tris, color } }, offsets: { "name.mesh": [at, size] } }
    // with positions, normals, uvs, an optional RGBA8 vertex color and 16 bit indices in the binary,
    // like the viewmodel meshes.
    for (const auto& effect : s.descriptor.effects) {
        if (effect.kind != Kind::mesh || s.meshes.contains(effect.mesh)) {
            continue;
        }
        const auto mesh = read_mesh(table, bytes, effect.mesh);
        const auto count = mesh.vertices.size();
        std::vector<Vertex> vertices(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& source = mesh.vertices[i];
            vertices[i] = {source.position, source.normal, source.uv, source.uv1, source.color, source.uv2, source.uv3};
        }
        s.meshes.emplace(effect.mesh,
                         upload(device, vertices, mesh.indices, mesh.bounds_min, mesh.bounds_span));
        const auto axes = axes_of(vertices, mesh.indices);
        s.meshes.at(effect.mesh).axes = buffer(device, static_cast<unsigned>(axes.size() * sizeof(axes[0])), D3D11_BIND_VERTEX_BUFFER, axes.data());
    }
    for (const auto& effect : s.descriptor.effects) {
        auto& bound = s.bound.emplace_back();
        if (effect.kind == Kind::material) continue;
        bound.mesh = effect.kind == Kind::mesh ? &s.meshes.at(effect.mesh)
                   : effect.kind == Kind::sprite ? &s.sprite : &s.beam;
        for (std::size_t i = 0; i < 3; ++i) {
            bound.views[i] = s.views.at("m:" + (i < effect.layers.size() ? effect.layers[i].texture : std::string{}));
        }
        const auto& ramp = !effect.color.picture.empty() ? effect.color.picture
            : effect.color.lut.empty() ? effect.color.gradient : effect.color.lut;
        bound.views[3] = s.views.at("c:" + ramp);
        bound.views[4] = s.views.at("m:" + effect.distort.texture);
        if (!effect.flow.map.texture.empty()) bound.views[5] = s.views.at("m:" + effect.flow.map.texture);
        const auto& burn = !effect.erode.map.texture.empty() ? effect.erode.map : effect.flame.map;
        if (!burn.texture.empty()) bound.views[6] = s.views.at("m:" + burn.texture);
        if (!effect.game_shader.is_null()) {
            if (!files) throw std::runtime_error("no files for the shader of " + effect.name);
            try { // one shader that does not fit leaves out its own effect, not all of them
                bound.game = av::render::game_shader::Material::load_particle(device, effect.game_shader, files, textures,
                                                                              std::string_view{shader, sizeof(shader) - 1});
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, "Effect left out: " + effect.name + ": " + e.what());
            }
        }
    }
}

System::~System() = default;

void System::update_materials(float seconds, bool idle, float inspect_progress,
                              float post_equip_seconds)
{
    auto& s = *impl_;
    if (s.materials.empty()) return;
    if (!std::isfinite(seconds)) seconds = 0;
    const auto& motion = s.descriptor.material_motion;
    s.inspect_triangle = motion.inspect_triangle(inspect_progress);
    s.equip_glow = motion.equip_envelope(post_equip_seconds);
    s.idle_pulse = 0;
    if (!idle || seconds < s.last_time || seconds - s.last_time > 60.f) {
        s.idle_start = seconds;
        s.next_pulse = -1;
    }
    s.last_time = seconds;
    if (!idle || motion.rise.x <= 0 || motion.rise.y < motion.rise.x ||
        motion.fall.x <= 0 || motion.fall.y < motion.fall.x) return;
    const float time = seconds - s.idle_start;
    const auto sample = [&](glm::vec2 range) {
        return glm::mix(range.x, range.y, std::generate_canonical<float, 24>(s.pulse_random));
    };
    if (s.next_pulse < 0) {
        // The first pulse waits one random gap after idle starts, so it is not tied to equip.
        s.next_pulse = (std::max)(0.f, sample(motion.gap));
        s.amplitude = 0;
    }
    while (time >= s.next_pulse) {
        s.pulse_start = s.next_pulse;
        s.rise = sample(motion.rise);
        s.fall = sample(motion.fall);
        s.amplitude = sample(motion.amplitude);
        s.next_pulse += s.rise + s.fall + (std::max)(0.f, sample(motion.gap));
    }
    const float age = time - s.pulse_start;
    s.idle_pulse = s.amplitude * (age < s.rise ? smooth_window(0, s.rise, age)
        : 1 - smooth_window(s.rise, s.rise + s.fall, age));
}

void System::set_bloom_scale(float scale) noexcept
{
    impl_->bloom_scale = std::isfinite(scale) ? std::clamp(scale, 0.f, 4.f) : 1.f;
}

void System::set_bloom_look(std::optional<glm::vec4> bloom) noexcept
{
    impl_->bloom_look = bloom;
}

bool System::film() const noexcept { return impl_->descriptor.film; }

glm::vec4 System::descriptor_bloom() const noexcept
{
    return impl_->descriptor.bloom;
}

float System::material_strength(const std::string& group) const
{
    const auto& s = *impl_;
    const auto it = s.materials.find(group);
    return it == s.materials.end() ? 1.f
        : it->second.strength(s.idle_pulse, s.inspect_triangle, s.equip_glow);
}

void System::prepare(ID3D11RenderTargetView* target)
{
    auto& s = *impl_;
    if (!target) return;
    ComPtr<ID3D11Resource> resource;
    target->GetResource(&resource);
    ComPtr<ID3D11Texture2D> texture;
    require(resource.As(&texture), "Read the effect target");
    texture->GetDesc(&s.target_desc);
    if (s.hdr.width != s.target_desc.Width || s.hdr.height != s.target_desc.Height ||
        s.hdr.samples != s.target_desc.SampleDesc.Count) {
        s.hdr = make_target(s.gpu.Get(), s.target_desc.Width, s.target_desc.Height,
                            DXGI_FORMAT_R16G16B16A16_FLOAT, true, s.target_desc.SampleDesc.Count);
        for (int i = 0; i < bloom_levels; ++i) {
            s.mips[static_cast<std::size_t>(i)] = make_target(
                s.gpu.Get(), s.target_desc.Width >> (i + 1), s.target_desc.Height >> (i + 1));
        }
    }
    if (s.background.width != s.target_desc.Width || s.background.height != s.target_desc.Height ||
        s.background.format != s.target_desc.Format) {
        s.background = make_target(s.gpu.Get(), s.target_desc.Width, s.target_desc.Height,
                                   s.target_desc.Format, false);
    }
}

ID3D11RenderTargetView* System::begin_hdr(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                                          ID3D11DepthStencilView* depth)
{
    defer_hdr(context, target, depth);
    return open_hdr(context);
}

void System::defer_hdr(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                       ID3D11DepthStencilView* depth)
{
    auto& s = *impl_;
    s.final_view = target;
    s.depth_view = depth;
    s.hdr_active = target != nullptr;
    s.hdr_open = s.factors_open = false;
    if (!target) return;
    UINT viewport_count = 1;
    context->RSGetViewports(&viewport_count, &s.viewport);
    prepare(target);
}

ID3D11RenderTargetView* System::open_hdr(ID3D11DeviceContext* context)
{
    auto& s = *impl_;
    if (!s.hdr_active) return nullptr;
    ID3D11RenderTargetView* hdr_view = s.hdr.rtv.Get();
    if (s.hdr_open) return hdr_view;
    ComPtr<ID3D11Resource> texture;
    s.final_view->GetResource(&texture);
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (s.target_desc.SampleDesc.Count > 1) {
        context->ResolveSubresource(s.background.texture.Get(), 0, texture.Get(), 0, s.target_desc.Format);
    } else {
        context->CopyResource(s.background.texture.Get(), texture.Get());
    }
    const float clear[4]{0, 0, 0, 0};
    context->ClearRenderTargetView(hdr_view, clear);
    context->OMSetRenderTargets(1, &hdr_view, s.depth_view.Get());
    context->RSSetViewports(1, &s.viewport);
    s.hdr_open = true;
    return hdr_view;
}

std::vector<Placement> System::placements(const Frame& frame) const
{
    const auto& s = *impl_;
    std::vector<Placement> result;
    for (const auto& effect : s.descriptor.effects) {
        if (effect.kind == Kind::material) continue;
        Placement placement;
        placement.effect = effect.name;
        placement.bone = effect.bone;
        const auto state = playback(effect, frame);
        placement.active = state.active && cut_fade(effect, frame) > 0.f;
        placement.life = state.life;
        const auto& bones = effect.arms && !frame.arms_bones.empty() ? frame.arms_bones : frame.bones;
        const auto& bone_world = effect.arms && !frame.arms_bone_world.empty() ? frame.arms_bone_world : frame.bone_world;
        const auto& mount = effect.arms && !frame.arms_bones.empty() ? frame.arms_mount : frame.mount;
        const int bone = find_effect_bone(bones, effect.bone);
        if (bone < 0) {
            placement.active = false;
            result.push_back(std::move(placement));
            continue;
        }
        placement.bone = bones[static_cast<std::size_t>(bone)];
        const auto index = static_cast<std::size_t>(bone);
        const auto world = mount * bone_world[index] * tip_matrix(effect, frame) * local_matrix(effect);
        placement.center = glm::vec3{world[3]};
        placement.axis_locked = !effect.axis.empty();
        placement.extent = effect.extent;
        placement.pivot = effect.pivot;
        placement.sprite = effect.kind == Kind::sprite;
        if (placement.axis_locked) {
            placement.long_axis = glm::normalize(glm::mat3(world) * axis_vector(effect.axis));
        }
        result.push_back(std::move(placement));
    }
    return result;
}

void System::draw(ID3D11DeviceContext* context, const Frame& frame)
{
    auto& s = *impl_;
    drawn_.clear();
    if (!s.hdr_active) {
        ComPtr<ID3D11RenderTargetView> view;
        ComPtr<ID3D11DepthStencilView> depth;
        {
            ID3D11RenderTargetView* raw_view = nullptr;
            ID3D11DepthStencilView* raw_depth = nullptr;
            context->OMGetRenderTargets(1, &raw_view, &raw_depth);
            view.Attach(raw_view);
            depth.Attach(raw_depth);
        }
        defer_hdr(context, view.Get(), depth.Get());
        if (!s.hdr_active) {
            return;
        }
    }
    context->OMSetBlendState(s.translucent.Get(), nullptr, UINT_MAX);
    context->OMSetDepthStencilState(s.depth.Get(), 0);
    context->RSSetState(s.raster.Get());
    context->IASetInputLayout(s.layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(s.vs.Get(), nullptr, 0);
    context->PSSetShader(s.ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    const std::array<ID3D11SamplerState*, 2> samplers{s.sampler.Get(), s.clamped.Get()};
    context->PSSetSamplers(0, 2, samplers.data());

    if (frame.fire_seconds >= 0.f) {
        const float at = frame.seconds - frame.fire_seconds;
        if (s.shots.empty() || std::abs(at - s.shots.back().at) > 2e-3f) {
            if (!s.shots.empty() && at < s.shots.back().at) s.shots.clear();
            // Full automatic guns fire at least every third of a second; a longer pause ends the spray.
            const bool follows = !s.shots.empty() && at - s.shots.back().at < .35f;
            s.shots.push_back({at, ++s.shot_count, follows ? s.shots.back().spray + 1 : 1u,
                               frame.fire_heavy, frame.swing,
                               shot_starts(s.descriptor.effects, at, frame.meter_before, frame.meter_after,
                                           s.shot_timers)});
            if (s.shots.size() > max_shots) s.shots.erase(s.shots.begin());
        }
    } else {
        s.shots.clear();
    }
    if (frame.equip_seconds >= 0.f) {
        const float at = frame.seconds - frame.equip_seconds;
        if (std::abs(at - s.equip_at) > 2e-3f) {
            s.equip_at = at;
            ++s.equip_id;
            s.trails.clear();
        }
    }
    s.depth_ready = s.distance_ready = s.scene_ready = false;
    std::size_t particle_budget = frame.particle_budget ? frame.particle_budget : max_particles;
    for (std::size_t effect_index = 0; effect_index < s.descriptor.effects.size(); ++effect_index) {
        const auto& effect = s.descriptor.effects[effect_index];
        if (effect.kind == Kind::material) continue;
        // Skin state gain (set_effect_gains); 0 hides the effect.
        const float gain = (effect_index < s.gains.size() ? s.gains[effect_index] : 1.f) * cut_fade(effect, frame);
        if (gain <= 0.f) continue;
        auto state = playback(effect, frame);
        if (effect.particles) {
            // Births and lives decide what shows; the event only has to have happened.
            // Shots are matched one by one below, so an earlier swing fades out during the next one.
            const bool finisher_off = effect.on_finisher && frame.finisher_seconds < 0.f;
            state = {!finisher_off && (!effect.states || !frame.states || (effect.states & frame.states)), 1.f, 0.f};
        }
        if (!state.active) continue;
        if (effect.pick.z > 1.f) {
            std::uint32_t dice = s.equip_id * 0x9e3779b9u ^ static_cast<std::uint32_t>(effect.pick.x) * 0x85ebca6bu;
            dice ^= dice >> 15;
            dice *= 0xc2b2ae35u;
            dice ^= dice >> 13;
            if (dice % static_cast<std::uint32_t>(effect.pick.z) != static_cast<std::uint32_t>(effect.pick.y)) continue;
        }
        const float life = state.life;
        const auto& bones = effect.arms && !frame.arms_bones.empty() ? frame.arms_bones : frame.bones;
        const auto& bone_world = effect.arms && !frame.arms_bone_world.empty() ? frame.arms_bone_world : frame.bone_world;
        const auto& mount = effect.arms && !frame.arms_bones.empty() ? frame.arms_mount : frame.mount;
        auto& bound = s.bound[effect_index];
        if (bound.names != bones.data() || bound.name_count != bones.size()) {
            bound.names = bones.data();
            bound.name_count = bones.size();
            bound.bone = find_effect_bone(bones, effect.bone);
        }
        if (!effect.game_shader.is_null() && (!bound.game || !frame.game)) continue;
        const auto bone = bound.bone;
        if (bone < 0) {
            continue;
        }
        const auto index = static_cast<std::size_t>(bone);
        if (!frame.bone_hidden.empty() && frame.bone_hidden[index]) continue;
        const auto world = mount * bone_world[index] * tip_matrix(effect, frame) * local_matrix(effect);
        const Mesh& mesh = *bound.mesh;

        Constants cb{};
        cb.world = world;
        cb.projection = frame.projection;
        // The far plane: depth becomes w, so it passes only where the depth buffer is still clear.
        if (effect.sky) for (int c = 0; c < 4; ++c) cb.projection[c][2] = cb.projection[c][3];
        const float pulse = effect.pulse.x > 0
            ? effect.pulse.y + effect.pulse.z * std::sin(glm::two_pi<float>() * frame.seconds / effect.pulse.x)
            : 1.f;
        cb.tint = {effect.color.rgb * pulse, effect.alpha * life * gain};
        const bool lut = !effect.color.lut.empty();
        const bool gradient = !effect.color.gradient.empty();
        const bool picture = !effect.color.picture.empty();
        cb.mode = {frame.seconds, static_cast<float>(effect.kind), static_cast<float>(effect.layers.size()),
                   picture ? 3.f : lut ? 1.f : gradient ? 2.f : 0.f};
        cb.shape = {effect.fresnel.x, effect.fresnel.y, effect.gradient.x, effect.gradient.y};
        // Sprite and beam sizes are given in centimeters and the view space is in meters.
        const float extent_scale = effect.scale_curve.empty() ? 1.f : curve_at(effect.scale_curve, state.age);
        cb.extent = {effect.extent * (.01f * extent_scale), effect.pivot, effect.jitter * .01f};
        cb.style = {effect.additive ? 1.f : 0.f, effect.ribbon * .01f, effect.mote_loop};
        cb.mote_offset = {effect.mote_offset, 0};
        cb.ramp_control = {static_cast<float>(effect.color.ramp_layer + 1),
                           effect.color.ramp_mask ? 2.f : effect.color.ramp_along_mesh ? 1.f : 0.f,
                           effect.color.ramp_age_scroll * state.age,
                           effect.color.ramp_age_scroll != 0.f ? 1.f : 0.f};
        const auto axis = axis_vector(effect.axis);
        cb.axis = {axis, effect.axis.empty() ? 0.f : 1.f};
        cb.color_info = {effect.color.exponent, effect.color.gradient_scale,
                         effect.color.gradient_offset, effect.color.gradient_v};
        cb.color_extra = {effect.color.saturation, effect.color.saturation_multiplier,
                          effect.color.ramp_floor ? 1.f : 0.f, effect.vertex_color ? 1.f : 0.f};
        // The camera sits at the view origin looking down -Z.
        const auto to_bone = glm::inverse(glm::mat3(world));
        cb.camera = {glm::normalize(to_bone * glm::vec3{0, 0, -1}), effect.color.glow_intensity};
        cb.distort_info.w = 1.f;
        cb.picture = {bound.game ? effect.picture_turn : 0.f, 0, 0, 0};
        const float age = std::clamp(1.f - life, 0.f, 1.f);
        cb.dissolve.x = curve_at(effect.dissolve, age);
        for (std::size_t i = 0; i < effect.layers.size() && i < 3; ++i) {
            const auto& layer = effect.layers[i];
            cb.layer_a[i] = {layer.scale, layer.offset + layer.age_scroll * state.age};
            if (!layer.offset_curve.empty()) {
                const auto offset = offset_at(layer.offset_curve, effect.fade_with_life ? age : state.age);
                cb.layer_a[i].z += offset.x;
                cb.layer_a[i].w += offset.y;
            }
            cb.layer_b[i] = {layer.scroll, layer.rotate + glm::fract(layer.rotate_rate * frame.seconds), layer.power};
            cb.layer_op[static_cast<int>(i)] = layer.multiply ? 1.f : 0.f;
            cb.layer_flags[static_cast<int>(i)] = (layer.center ? 1.f : 0.f) + (layer.second_uv ? 2.f : 0.f);
            cb.layer_srgb[static_cast<int>(i)] = layer.srgb ? 1.f : 0.f;
            cb.layer_polar[static_cast<int>(i)] = layer.polar ? 1.f : 0.f;
            cb.layer_clamp[static_cast<int>(i)] = layer.clip ? 2.f : layer.clamp ? 1.f : 0.f;
            cb.layer_bias[static_cast<int>(i)] = layer.bias;
        }
        cb.layer_polar.w = effect.fresnel_schlick ? 1.f : 0.f;
        if (!effect.layers.empty()) {
            cb.wave_x = {effect.layers[0].wave_x, 0};
            cb.wave_y = {effect.layers[0].wave_y, 0};
        }
        cb.distort = {effect.distort.scale, effect.distort.scroll};
        cb.distort_info = {effect.distort.strength, effect.distort.srgb ? 1.f : 0.f, 0, 1};
        cb.radial = effect.radial;
        cb.radial_shape = {effect.radial_shape, 0, 0};
        cb.blades = effect.blades;
        cb.radial_shape.z = effect.blade_base;
        cb.turbine_a = {effect.turbine.blade_power, effect.turbine.blade_add,
                        effect.turbine.blade_mult, effect.turbine.enabled ? 1.f : 0.f};
        cb.turbine_b = {effect.turbine.additive_power, effect.turbine.additive_mult,
                        effect.turbine.gradient_power, effect.turbine.gradient_mult};
        cb.turbine_c = {effect.turbine.add, effect.turbine.sub_power,
                        effect.turbine.sub_mult, effect.turbine.square ? 1.f : 0.f};
        cb.bounds_min = {mesh.bounds_min, 0};
        cb.bounds_span = {mesh.bounds_span, 0};
        cb.emission = {effect.color.low_rgb, effect.texture_emission ? 1.f : 0.f};
        if (effect.flipbook.x > 0 && effect.flipbook.y > 0 && !effect.layers.empty()) {
            // Flipbook: the first layer shows one cell, picked by how far the effect has aged.
            const int cells = static_cast<int>(effect.flipbook.x * effect.flipbook.y);
            const int cell = (std::min)(cells - 1, static_cast<int>((1 - life) * static_cast<float>(cells)));
            const int column = cell % static_cast<int>(effect.flipbook.x);
            const int row = cell / static_cast<int>(effect.flipbook.x);
            cb.layer_a[0] = {1 / effect.flipbook.x, 1 / effect.flipbook.y,
                             (static_cast<float>(column) + .5f) / effect.flipbook.x - .5f,
                             (static_cast<float>(row) + .5f) / effect.flipbook.y - .5f};
        }
        const bool flow = !effect.flow.map.texture.empty();
        const bool erode = !effect.erode.map.texture.empty();
        if (flow) {
            const auto& map = effect.flow.map;
            cb.flow_uv = map_place(map, frame.seconds, state.age);
            cb.flow_info = {1.f, effect.flow.width, effect.flow.opacity, map.rotate};
            cb.flow_white = {effect.flow.white * effect.flow.strength, map.srgb ? 1.f : 0.f};
            if (lut) cb.ramp_control.y = 3.f;
        }
        const bool flame = !effect.flame.map.texture.empty() && !erode;
        if (flame) {
            cb.erode_uv = map_place(effect.flame.map, frame.seconds, state.age);
            cb.flame = {effect.flame.power, effect.flame.height, effect.flame.bias, effect.flame.map.rotate};
            cb.flame_cut = {effect.flame.cut, 1.f, 0.f};
        }
        if (erode) {
            const auto& map = effect.erode.map;
            cb.erode_uv = map_place(map, frame.seconds, state.age);
            cb.erode_info = {1.f, curve_at(effect.erode.curve, state.age), effect.erode.hardness, map.rotate};
            cb.erode_edge = {effect.erode.edge, effect.erode.edge_width};
        }
        if (effect.rim.color != glm::vec3{0}) cb.rim = {effect.rim.color, effect.rim.power};
        cb.edge_u = effect.edge_u;
        cb.edge_v = effect.edge_v;
        const bool soft = !effect.sky && (effect.soft_fade > 0.f || effect.light) && s.copy_depth(context);
        cb.screen = {soft ? effect.soft_fade * .01f : 0.f, effect.light ? soft ? 2.f : 1.f : 0.f,
                     is_srgb_format(s.target_desc.Format) ? 0.f : 1.f, 0};
        if (!effect.particles) {
            open_hdr(context);
            context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);
        }
        context->RSSetState(effect.cull == "back" ? s.cull_back.Get()
                           : effect.cull == "front" ? s.cull_front.Get()
                                                    : s.raster.Get());

        std::array<ID3D11ShaderResourceView*, 9> views{};
        std::ranges::copy(bound.views, views.begin());
        if (effect.light) views[7] = s.background.srv.Get();
        if (soft) views[8] = s.depth_srv.Get();
        context->PSSetShaderResources(0, static_cast<UINT>(views.size()), views.data());

        const UINT stride = sizeof(Vertex);
        const UINT offset = 0;
        context->IASetVertexBuffers(0, 1, mesh.vertices.GetAddressOf(), &stride, &offset);
        context->IASetIndexBuffer(mesh.indices.Get(), DXGI_FORMAT_R16_UINT, 0);
        context->OMSetDepthStencilState(effect.no_depth ? s.no_depth.Get() : s.depth.Get(), 0);
        // The game's own shader in place of ours for one draw. Everything it changed goes back afterwards.
        glm::vec4 shown_cell{1, 1, 0, 0}, next_cell{0}, flight{0};
        unsigned count = mesh.count;
        const auto draw_mesh = [&](float age_now) {
            if (!bound.game) {
                context->DrawIndexed(count, 0, 0);
                return;
            }
            auto game = *frame.game;
            game.pre_exposure = s.descriptor.film && s.descriptor.exposure > 0.f ? 1.f / s.descriptor.exposure : 1.f;
            game.distance = s.distances(context, frame.projection);
            if (bound.game->reads_marks() && game.distance) game.marks = s.marks_srv.Get();
            if (bound.game->reads_scene()) game.scene = s.scene_light(context);
            // the game's meshes carry centimeters and `world` brings them into meters
            const bool factor = bound.game->modulates();
            if (factor) s.bind_factors(context);
            const bool as_card = bound.game->own_vertices() && effect.kind == Kind::sprite;
            const auto& flat = s.cards[static_cast<std::size_t>(std::lround(effect.picture_turn * 4.f) & 3)];
            if (as_card) context->IASetVertexBuffers(0, 1, flat.vertices.GetAddressOf(), &stride, &offset);
            bound.game->bind_particle(context, game, as_card ? card_place(cb) : cb.world,
                                      {cb.tint, numbers_at(effect.dynamic, age_now), shown_cell,
                                       {glm::vec3(next_cell), effect.particles ? shader_age(*effect.particles, age_now) : age_now},
                                       as_card ? flat.axes.Get() : mesh.axes.Get(), flight});
            context->DrawIndexed(count, 0, 0);
            if (as_card) context->IASetVertexBuffers(0, 1, mesh.vertices.GetAddressOf(), &stride, &offset);
            if (bound.game->own_vertices()) {
                context->IASetInputLayout(s.layout.Get());
                context->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
            }
            if (factor) context->OMSetRenderTargets(1, s.hdr.rtv.GetAddressOf(), s.depth_view.Get());
            context->VSSetShader(s.vs.Get(), nullptr, 0);
            context->PSSetShader(s.ps.Get(), nullptr, 0);
            context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
            context->PSSetConstantBuffers(1, 1, s.post_constants.GetAddressOf());
            context->PSSetSamplers(0, 2, samplers.data());
            context->PSSetShaderResources(0, static_cast<UINT>(views.size()), views.data());
            context->OMSetBlendState(s.translucent.Get(), nullptr, UINT_MAX);
        };
        if (!effect.particles) {
            draw_mesh(age);
            drawn_.push_back(effect.name);
            continue;
        }
        const auto& particles = *effect.particles;
        if (effect.trail.rate > 0.f) {
            count = s.grow_trail(context, effect_index, frame, world);
            if (!count) continue;
            cb.world = glm::mat4{1};
            cb.mode.y = static_cast<float>(Kind::mesh);
            cb.style = {cb.style.x, 0, 0, 0};
            cb.tint = {effect.color.rgb * pulse, effect.alpha * gain * frame.opacity};
            cb.color_extra.w = 1.f;
            open_hdr(context);
            context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);
            context->IASetVertexBuffers(0, 1, s.trails[effect_index].vertices.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(s.trail_indices.Get(), DXGI_FORMAT_R16_UINT, 0);
            draw_mesh(0);
            drawn_.push_back(effect.name);
            continue;
        }
        const auto base_a = cb.layer_a;
        bool shown = false;
        const auto draw_births = [&](float clock, std::uint32_t shot, float until = 1e9f) {
            for (std::size_t birth = 0; birth < particles.births.size() && particle_budget; ++birth) {
                if (particles.births[birth] >= until) continue;
                const auto particle = particle_at(particles, birth, clock, shot);
                if (!particle) continue;
                const float alpha = effect.alpha * particle->alpha * gain * frame.opacity;
                const float span = (std::max)({std::abs(particle->size.x), std::abs(particle->size.y),
                                               std::abs(particle->size.z)});
                if (alpha <= 1e-3f || span <= 1e-4f) continue;
                const auto from = particles.world && frame.bone_at
                    ? mount * frame.bone_at(index, particles.births[birth]) * local_matrix(effect) : world;
                const auto frame_at = particles.anchors.empty() ? from : from * particles.anchors[birth];
                auto placed = frame_at * particle->local;
                if (effect.kind != Kind::mesh) {
                    // Sprites take their size from the extent; the axes only need directions.
                    placed = frame_at;
                    placed[3] = frame_at * particle->local[3];
                }
                // View space is in meters; for a held gun its +Y is close enough to world up.
                placed[3] += glm::vec4{frame.up * (particle->lift_seconds * .01f), 0.f};
                if (frame.game && particle->drift_seconds != glm::vec2{0}) { // a fixed direction of the map, whichever way the gun looks
                    const glm::vec3 drift{particle->drift_seconds.x, 0, particle->drift_seconds.y};
                    placed[3] += glm::vec4{glm::transpose(glm::mat3{frame.game->view_to_world}) * drift * .01f, 0.f};
                }
                if (particles.camera_lift != 0.f) {
                    const glm::vec3 center{placed[3]};
                    const float distance = glm::length(center);
                    const float lift = (std::min)(particles.camera_lift * .01f, distance - .05f);
                    if (distance > .05f) placed[3] -= glm::vec4{center / distance * lift, 0.f};
                }
                const float grow = effect.scale_curve.empty() ? 1.f : curve_at(effect.scale_curve, particle->age);
                cb.extent.x = effect.extent.x * particle->size.x * grow * .01f;
                cb.extent.y = effect.extent.y * particle->size.y * grow * .01f;
                // A negative size mirrors the picture in place, like Unreal's sprites.
                if (particle->flip.x) cb.extent.x = -cb.extent.x;
                if (particle->flip.y) cb.extent.y = -cb.extent.y;
                float share = 1.f;
                if (frame.widest > 0.f && !effect.sky && !effect.ground) {
                    // Meshes: the farthest side of their box; sprites: their own width.
                    const auto side = (glm::max)(glm::abs(mesh.bounds_min), glm::abs(mesh.bounds_min + mesh.bounds_span));
                    const float across = effect.kind == Kind::mesh
                        ? 2.f * (std::max)({side.x, side.y, side.z}) *
                            (std::max)({glm::length(glm::vec3{placed[0]}), glm::length(glm::vec3{placed[1]}),
                                        glm::length(glm::vec3{placed[2]})})
                        : (std::max)(std::abs(cb.extent.x), std::abs(cb.extent.y));
                    const float away = (std::max)(.1f, glm::length(glm::vec3{placed[3]}));
                    const float covers = across * std::abs(frame.projection[1][1]) * .5f / away;
                    share = std::clamp(2.f - covers / frame.widest, 0.f, 1.f);
                    if (share <= 0.f) continue;
                }
                cb.world = placed;
                flight = particle->speed > 0.f ? glm::vec4{glm::normalize(glm::mat3(frame_at) * particle->heading), particle->speed} : glm::vec4{0};
                cb.tint = {effect.color.rgb * pulse * particle->color, alpha * share};
                if (particles.along_velocity && glm::dot(particle->heading, particle->heading) > 1e-6f) {
                    cb.axis = {particle->heading, 1.f};
                }
                cb.distort_info.z = std::sin(particle->spin);
                cb.distort_info.w = std::cos(particle->spin);
                if (effect.kind == Kind::mesh && std::abs(glm::determinant(glm::mat3(particle->local))) > 1e-12f) {
                    const auto view = glm::inverse(glm::mat3(particle->local)) *
                        (glm::inverse(glm::mat3(frame_at)) * glm::vec3{0, 0, -1});
                    cb.camera = {glm::normalize(view), effect.color.glow_intensity};
                }
                cb.dissolve.x = curve_at(effect.dissolve, particle->age);
                cb.ramp_control.z = effect.color.ramp_age_scroll * particle->age;
                cb.layer_a = base_a;
                for (std::size_t i = 0; i < effect.layers.size() && i < 3; ++i) {
                    const auto& layer = effect.layers[i];
                    cb.layer_a[i].z += layer.age_scroll.x * particle->age;
                    cb.layer_a[i].w += layer.age_scroll.y * particle->age;
                    if (!layer.offset_curve.empty()) {
                        const auto offset = offset_at(layer.offset_curve, particle->age);
                        cb.layer_a[i].z += offset.x;
                        cb.layer_a[i].w += offset.y;
                    }
                    if (!layer.offset_curve_v.empty()) cb.layer_a[i].w += curve_at(layer.offset_curve_v, particle->age);
                }
                if (flow) cb.flow_uv = map_place(effect.flow.map, frame.seconds, particle->age);
                if (flame) {
                    cb.erode_uv = map_place(effect.flame.map, frame.seconds, particle->age);
                    if (!effect.flame.curve.empty()) {
                        const auto shape = offset_at(effect.flame.curve, particle->age);
                        cb.flame.x = (std::max)(shape.x, .05f);
                        cb.flame.y = shape.y;
                    }
                }
                if (erode) {
                    cb.erode_uv = map_place(effect.erode.map, frame.seconds, particle->age);
                    // Two particles of one emitter must not dissolve in the same places.
                    const auto turn = static_cast<float>((birth * 7 + shot * 3) % 16) / 16.f;
                    cb.erode_uv.z += turn;
                    cb.erode_uv.w += turn * .62f;
                    cb.erode_info.y = curve_at(effect.erode.curve, particle->age);
                }
                if (effect.flipbook.x > 0 && effect.flipbook.y > 0 && (bound.game || !effect.layers.empty())) {
                    const int columns = static_cast<int>(effect.flipbook.x);
                    const int cells = columns * static_cast<int>(effect.flipbook.y);
                    const int cell = particle->frame >= 0 ? particles.random_frame ? particle->frame % cells
                            : (std::min)(particle->frame, cells - 1)
                        : (std::min)(cells - 1, static_cast<int>(particle->age * static_cast<float>(cells)));
                    cb.layer_a[0] = {1 / effect.flipbook.x, 1 / effect.flipbook.y,
                                     (static_cast<float>(cell % columns) + .5f) / effect.flipbook.x - .5f,
                                     (static_cast<float>(cell / columns) + .5f) / effect.flipbook.y - .5f};
                    const auto place = [&](int n) { return glm::vec2{n % columns, n / columns} / effect.flipbook; };
                    shown_cell = {1.f / effect.flipbook, place(cell)};
                    next_cell = {place((std::min)(cell + 1, cells - 1)), particle->frame_part, 0};
                }
                open_hdr(context);
                context->UpdateSubresource(s.constants.Get(), 0, nullptr, &cb, 0, 0);
                draw_mesh(particle->age);
                --particle_budget;
                shown = true;
            }
        };
        const float clock = particle_clock(effect, frame);
        if ((effect.on_fire || effect.on_heavy_fire) && !effect.on_idle) {
            // Newest first, so the budget runs out on the oldest sparks.
            for (std::size_t i = s.shots.size(); i-- > 0;) {
                const auto& shot = s.shots[i];
                const bool wanted = shot.starts[effect_index] && shot_matches(effect, shot.heavy, shot.swing) && shot.spray >= effect.after_shots &&
                    (!effect.before_shots || shot.spray < effect.before_shots);
                // A new swing cuts off what the last one had not spawned yet, and so does anything else that took over.
                const bool latest = i + 1 == s.shots.size();
                const float until = !latest ? (effect.swings ? s.shots[i + 1].at - shot.at : 1e9f)
                    : frame.fire_cut >= 0.f ? frame.fire_seconds - frame.fire_cut : 1e9f;
                if (wanted) draw_births(frame.seconds - shot.at, shot.id, until);
                if (effect.latest_shot) break;
            }
        } else if (clock >= 0.f) {
            draw_births(clock, static_cast<std::uint32_t>(
                effect.on_idle ? 0 : std::lround((frame.seconds - clock) * 60.f)));
        }
        if (shown) drawn_.push_back(effect.name);
    }
    ID3D11ShaderResourceView* unbound[9]{};
    context->PSSetShaderResources(0, 9, unbound);
    context->RSSetState(s.raster.Get());
    // Resolve effects before the bloom and tonemap passes sample them.
    context->OMSetRenderTargets(0, nullptr, nullptr);
    if (s.hdr_open && s.hdr.resolved) {
        context->ResolveSubresource(s.hdr.resolved.Get(), 0, s.hdr.texture.Get(), 0, s.hdr.format);
    }
    if (s.factors_open && s.factors.resolved) {
        context->ResolveSubresource(s.factors.resolved.Get(), 0, s.factors.texture.Get(), 0, s.factors.format);
    }
    // Bloom and composite.
    // Each pass reads what the one before drew. Direct3D binds nothing for a picture that is still the render
    // target, and what a shader reads from nothing differs by card (black, white on some Intel): target off first.
    const auto fullscreen = [&](std::span<ID3D11ShaderResourceView* const> inputs, ID3D11PixelShader* shader,
                                ID3D11RenderTargetView* destination, unsigned width, unsigned height) {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->PSSetShaderResources(0, static_cast<UINT>(inputs.size()), inputs.data());
        const D3D11_VIEWPORT port{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
        context->RSSetViewports(1, &port);
        context->OMSetRenderTargets(1, &destination, nullptr);
        context->IASetInputLayout(nullptr);
        context->VSSetShader(s.screen_vs.Get(), nullptr, 0);
        context->PSSetShader(shader, nullptr, 0);
        context->Draw(3, 0);
        ID3D11ShaderResourceView* none[4]{};
        context->PSSetShaderResources(0, 4, none);
    };
    const float bg_srgb = is_srgb_format(s.target_desc.Format) ? 1.f : 0.f;
    // An effect layer with the game's light keeps the game's bloom, whatever the gun's own glow asks for.
    const glm::vec4 bloom_look = s.descriptor.film ? s.descriptor.bloom : s.bloom_look.value_or(s.descriptor.bloom);
    const float bloom_strength = bloom_look.y * s.bloom_scale;
    const float film = s.descriptor.film ? s.descriptor.exposure : 0.f;
    const auto update_post = [&](const Target& source) {
        const PostConstants post{
            {1.f / static_cast<float>(source.width), 1.f / static_cast<float>(source.height),
             film > 0 ? bloom_look.x / film : bloom_look.x, bloom_strength},
            {bloom_look.z, bloom_look.w, bg_srgb, film},
            {s.factors_open ? 1.f : 0.f, 0, 0, 0}};
        context->UpdateSubresource(s.post_constants.Get(), 0, nullptr, &post, 0, 0);
    };
    if (s.hdr_open) {
        context->OMSetDepthStencilState(s.no_depth.Get(), 0);
        context->PSSetConstantBuffers(1, 1, s.post_constants.GetAddressOf());
        const bool bloom = s.descriptor.bloom_pass && bloom_strength > 0;
        if (bloom) {
            context->OMSetBlendState(s.replace.Get(), nullptr, UINT_MAX);
            update_post(s.hdr);
            fullscreen({s.hdr.srv.GetAddressOf(), 1}, s.threshold_ps.Get(), s.mips[0].rtv.Get(), s.mips[0].width, s.mips[0].height);
            for (int i = 1; i < bloom_levels; ++i) {
                const auto& from = s.mips[static_cast<std::size_t>(i - 1)];
                const auto& to = s.mips[static_cast<std::size_t>(i)];
                update_post(from);
                fullscreen({from.srv.GetAddressOf(), 1}, s.down_ps.Get(), to.rtv.Get(), to.width, to.height);
            }
            context->OMSetBlendState(s.upsample.Get(), nullptr, UINT_MAX);
            for (int i = bloom_levels - 2; i >= 0; --i) {
                const auto& from = s.mips[static_cast<std::size_t>(i + 1)];
                const auto& to = s.mips[static_cast<std::size_t>(i)];
                update_post(from);
                fullscreen({from.srv.GetAddressOf(), 1}, s.up_ps.Get(), to.rtv.Get(), to.width, to.height);
            }
        }
        context->OMSetBlendState(s.replace.Get(), nullptr, UINT_MAX);
        update_post(s.hdr);
        ID3D11ShaderResourceView* const inputs[4]{s.hdr.srv.Get(), s.mips[0].srv.Get(), s.background.srv.Get(),
                                                  s.factors_open ? s.factors.srv.Get() : nullptr};
        if (!bloom) {
            const float clear[4]{0, 0, 0, 0};
            context->ClearRenderTargetView(s.mips[0].rtv.Get(), clear);
        }
        fullscreen(inputs, s.composite_ps.Get(), s.final_view.Get(), s.target_desc.Width, s.target_desc.Height);
    }
    context->RSSetViewports(1, &s.viewport);
    context->OMSetRenderTargets(1, s.final_view.GetAddressOf(), s.depth_view.Get());
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->OMSetDepthStencilState(nullptr, 0);
    s.final_view.Reset();
    s.depth_view.Reset();
    s.hdr_active = s.hdr_open = false;
}

void System::set_effect_gains(const std::function<float(std::string_view effect)>& gain)
{
    auto& s = *impl_;
    s.gains.resize(s.descriptor.effects.size());
    for (std::size_t i = 0; i < s.gains.size(); ++i) s.gains[i] = gain(s.descriptor.effects[i].name);
}

}
