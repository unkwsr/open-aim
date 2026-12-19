#include "agent_renderer.hpp"

#include "av/core/path_text.hpp"
#include "av/render/scene_target.hpp"
#include "agent_data.hpp"
#include "kayo_face.hpp"
#include "kayo_tints.hpp"
#include "src/map_data.hpp"

#include "av/assets/image.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"

#include <DirectXCollision.h>
#include <d3dcompiler.h>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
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

struct ActorConstants {
    glm::mat4 model;
    std::array<glm::mat4, max_bones> bones{};
    glm::vec4 options;
    glm::vec4 outline_rgb;
    glm::vec4 team_tint;
    glm::vec4 contact;
    glm::vec4 outline_params;
};

struct Model {
    ComPtr<ID3D11Buffer> vertex, index;
    ComPtr<ID3D11ShaderResourceView> albedo, orm, mask;
    std::vector<glm::mat4> inverse_bind;
    std::optional<glm::mat4> head_effect;
    unsigned index_count{};
    float alpha_cutoff{};
    bool double_sided{};
};

// copycat-anim-native-v1: the web's copycat clips, registered in the rig on first use.
struct CopycatClips {
    bool tried{};
    std::unordered_map<std::string, double> length; // clip name -> track length (s)
};

struct Animation {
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
    bool loco_moving{};
    std::uint64_t loco_born{};
    std::array<BlendFilter, 4> loco_filter;
    std::array<SampleWeights, 4> loco_weights;
};

// Lays VALORANT's blended legs and moving upper body over the clip pose for a grounded actor, with the anim
// graph's own blend-in: Navigation Idle -> Movement 0.2 s and Movement -> Idle 0.075 s (HermiteCubic), the cycle
// restarting on entry, and each blendspace's input smoothing and weight speed (bot-blend-in-v6).
void apply_locomotion(Animation& state, const Instance& actor, const Rig& rig,
                      const Locomotion& loco, double seconds, bool eligible, std::string_view clip)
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
    if (moving && !state.loco_moving && blend.reset_on_enter) {
        // Movement has bAlwaysResetOnEntry: blendspaces and the cycle start over.
        state.loco_phase = 0;
        reset_blendspaces();
    }
    state.loco_moving = moving;
    const float rate = moving ? 1.f / std::max(1e-3f, blend.enter) : -1.f / std::max(1e-3f, blend.exit);
    state.loco_alpha = std::clamp(state.loco_alpha + rate * static_cast<float>(dt), 0.f, 1.f);
    if (!eligible) state.loco_alpha = 0;
    if (state.loco_alpha <= 0) return;

    using Layer = Locomotion::Layer;
    const float c = std::clamp(actor.crouch, 0.f, 1.f);
    std::vector<LocomotionWeight> layers[2];
    for (int i = 0; i < 4; ++i) {
        const auto layer = i < 2 ? Layer::legs : Layer::upper;
        const bool crouched = i % 2 == 1;
        const auto& smooth = loco.smoothing(layer, crouched);
        const auto input = state.loco_filter[i].update(seconds, raw, smooth);
        const auto target = loco.set_weights(layer, crouched, input);
        const float share = crouched ? c : 1 - c;
        for (const auto& w : state.loco_weights[i].update(target, smooth.weight_speed, dt)) {
            if (share * w.weight > 1e-4f) layers[i / 2].push_back({w.clip, share * w.weight, w.rate});
        }
    }
    const auto& legs = layers[0];
    const auto& upper = layers[1];
    // One phase for both layers (sync group RunBase, led by the legs).
    state.loco_phase += dt * loco.cycle_rate(Layer::legs, legs);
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
    const auto status = D3DCompile(shader, sizeof(shader) - 1, "Agent shader", nullptr, nullptr,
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
    const auto& base = input.mips.front();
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
                    const Rig& rig, double seconds, const Locomotion* loco = nullptr)
{
    if (state.born != actor.born) {
        state.born = actor.born;
        state.last_draw = -1;
        state.fade_start = -1;
        state.clip.clear();
    }
    if (state.last_draw < 0 || seconds - state.last_draw >= .25) {
        state.fade_start = -1;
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
    if (loco) {
        // Not over copycat clips, air clips or the online jump/fall clips.
        const bool eligible = state.fixed_seconds < 0 && actor.air_phase == 0 &&
            (!actor.snapshot_gait || !actor.has_velocity || actor.grounded);
        apply_locomotion(state, actor, rig, *loco, seconds, eligible, clip);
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
    if (!mesh.mask.mips.empty()) {
        model.mask = texture(device, context, mesh.mask);
    }
    model.alpha_cutoff = mesh.alpha_cutoff;
    model.double_sided = mesh.double_sided;
    model.head_effect = mesh.head_effect;
    return model;
}

void draw_model(ID3D11DeviceContext* context, const Model& model)
{
    ID3D11ShaderResourceView* images[]{model.albedo.Get(), model.orm.Get(), model.mask.Get()};
    context->PSSetShaderResources(0, 3, images);
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, model.vertex.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(model.index.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->DrawIndexed(model.index_count, 0, 0);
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
    fs::path local_kayo_pack;
    map_detail::Lighting light = default_lighting();
    std::optional<KayoTintTable> tints;
    std::optional<KayoFaceConfig> face_config;
    bool yellow_outline_hdr{};
    Rig rig;
    std::optional<Locomotion> locomotion; // bot-locomotion-v1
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
    const auto load = [&](std::string_view id) -> Model& {
        if (const auto found = models.find(id); found != models.end()) return found->second;
        auto mesh = rig.mesh(folder / (std::string(id) + ".pack"));
        auto projected = face_config && id == "kayo"
            ? build_visor_face(mesh, rig.head(), *face_config) : std::nullopt;
        if (projected) {
            face_models.emplace(id, upload_geometry(device.Get(), projected->vertices,
                                                     projected->indices, mesh.inverse_bind));
        }
        return models.emplace(id, upload(device.Get(), context, std::move(mesh))).first->second;
    };
    // The local Grenadier pack from assets-local replaces the stock KAY/O body when present.
    if (look == "kayo" && !local_kayo_pack.empty()) {
        if (const auto found = models.find(look); found != models.end()) {
            return found->second;
        }
        try {
            return models.emplace(look, upload(device.Get(), context, rig.mesh(local_kayo_pack))).first->second;
        } catch (const std::exception& error) {
            av::log(av::LogLevel::warning, std::string("Could not load optional agent: ") + error.what());
            local_kayo_pack.clear();
            local_face_config.reset();
        }
    }
    if (!looks.contains(look)) {
        look = "default";
    }
    return load(look);
}

std::span<const Model> Renderer::Data::gun(ID3D11DeviceContext* context, std::string_view weapon,
                                           std::string_view stock_weapon, std::string_view skin,
                                           std::optional<glm::vec3>* muzzle)
{
    const auto resolved = resolve_skin_pack(weapons, skin, weapon, stock_weapon);
    const auto stock = resolve_weapon_pack(weapons, stock_weapon, weapon);
    for (const auto id : {resolved, stock}) {
        if (id.empty()) continue;
        auto [entry, inserted] = guns.try_emplace(std::string(id));
        if (inserted) {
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
                    if (data_->locomotion) av::log(av::LogLevel::info, "Bot locomotion: " +
                        std::to_string(data_->locomotion->clip_count(Locomotion::Layer::legs)) + " leg / " +
                        std::to_string(data_->locomotion->clip_count(Locomotion::Layer::upper)) + " upper clips from " + av::path_text(file));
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
        if (const auto file = FileLayers::upward(root).resolve("content/agents/kayo.pack")) {
            data_->local_kayo_pack = *file;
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
    SceneConstants scene{{}, {camera.eye[0], camera.eye[1], camera.eye[2], 1},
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
            const auto weapon = resolve_weapon_pack(d.weapons, bot.weapon, bot.stock_weapon);
            const glm::vec3 last_position = animation.gait.position;
            const double last_at = animation.gait.at;
            const bool same_life = animation.gait.born == bot.born;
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
        if (!frustum.Intersects(bounds)) {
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
        const auto& pose = bot.local_pose && !dying ? animation.current
            : animate(animation, bot, std::move(clip), d.rig, seconds,
                      d.locomotion && !dying ? &*d.locomotion : nullptr);
        const auto& model = d.model(context, bot.look);
        out_model = &model;
        out_actor.model = stage(bot.position, bot.yaw, bot.scale, pose.ground, bot.death_roll);
        out_joints = {};
        d.rig.matrices(pose, out_joints);
        if (bot.aim_pitch_enabled && !dying && !bot.local_pose) {
            d.rig.apply_pitch(out_joints, bot.pitch);
        }
        d.rig.align_head(out_actor.model, out_joints, bot.head);
        for (unsigned i = 0; i < model.inverse_bind.size(); ++i) {
            out_actor.bones[i] = out_joints[i] * model.inverse_bind[i];
        }
        out_actor.options = {bot.outline ? 1.f : 0.f, 0, float(bot.outline_color), 0};
        out_actor.outline_params = {bot.outline_width, bot.outline_strength,
                                    bot.outline_far_widen ? 1.f : 0.f, bot.red_display ? 1.f : 0.f};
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
        out_actor.team_tint = {0, 0, 0, 0};
        out_actor.contact = {bot.position.y, std::max(.01f, bot.scale), 0.f,
                             model.mask ? 1.f : 0.f};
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

    for (std::size_t i = 0; i < instances.size(); ++i) {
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
        context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
        context->PSSetSamplers(0, 1, d.sampler.GetAddressOf());
        draw_model(context, model);
        if (bot.track_part != 0 && bot.track_alpha > 0) {
            // bot-tracking-glow-v1: cyan shell on the tracked part (34, 244, 239).
            auto glow = d.actor;
            const auto mask = d.rig.head_mask();
            glow.outline_rgb = {std::bit_cast<float>(mask[0]), std::bit_cast<float>(mask[1]),
                                std::bit_cast<float>(mask[2]), std::bit_cast<float>(mask[3])};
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
        if (bot.local_pose && !bot.dead && bot.death_seconds < 0) {
            d.hands[bot.id] = d.actor.model * joints[d.rig.weapon_bone()];
        }
        std::optional<glm::vec3> gun_muzzle;
        const auto gun = d.gun(context, bot.weapon, bot.stock_weapon, bot.skin, &gun_muzzle);
        // bot-ragdoll-v1: the death clip hides the gun (NotifyState_HideEquippable).
        if (!gun.empty() && bot.death_seconds < 0) {
            if (gun_muzzle && !bot.dead) {
                d.muzzles[bot.id] = glm::vec3(d.actor.model * joints[d.rig.weapon_bone()] *
                                              glm::vec4(*gun_muzzle, 1));
            }
            d.actor.bones = joints;
            d.actor.outline_rgb = {0, 0, 0, 0};
            d.actor.team_tint = {0, 0, 0, 0};
            d.actor.contact = {};
            context->PSSetSamplers(0, 1, d.gun_sampler.GetAddressOf());
            for (const auto& part : gun) {
                d.actor.options = {0, 1.f, part.alpha_cutoff > 0 ? 1.f : 0.f,
                                   part.alpha_cutoff};
                context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
                if (part.double_sided) {
                    context->RSSetState(d.gun_raster.Get());
                }
                draw_model(context, part);
                if (part.double_sided) {
                    context->RSSetState(d.raster.Get());
                }
            }
        }
    }
    // Old IDs can accumulate in endless drills, including bots killed while already off camera.
    std::erase_if(d.animations, [seconds](const auto& pair) {
        return seconds - pair.second.gait.at > .25;
    });
}

}
