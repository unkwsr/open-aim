#include "agent_renderer.hpp"
#include "av/render/scene_target.hpp"
#include "agent_data.hpp"
#include "kayo_tints.hpp"
#include "src/map_data.hpp"

#include "av/core/file_layers.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"

#include <DirectXCollision.h>
#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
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
};

struct Model {
    ComPtr<ID3D11Buffer> vertex, index;
    ComPtr<ID3D11ShaderResourceView> albedo, orm;
    std::vector<glm::mat4> inverse_bind;
    unsigned index_count{};
};

struct Animation {
    glm::vec3 position{};
    std::uint64_t born{};
    double at{}, clock{}, rate{1}, last_draw{-1}, fade_start{-1};
    std::string_view move_direction{"forward"};
    std::string clip;
    Pose current, previous;
    bool moving{}, running{};
};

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
std::string advance(Animation& state, const Instance& actor, double seconds, const Rig& rig)
{
    const double dt = seconds - state.at;
    if (state.born != actor.born || dt < 0 || dt > .25) {
        state = Animation{};
        state.born = actor.born;
        state.clock = seconds + actor.id * .37;
    } else if (dt > 0) {
        const auto delta = actor.position - state.position;
        const glm::vec2 velocity = glm::vec2(delta.x, delta.z) / float(dt);
        const float speed = glm::length(velocity);
        if (speed < 20) {
            state.moving = speed > .2;
            state.running = speed >= (state.running ? 3.8 : 4.4);
            state.move_direction = state.moving
                ? direction(velocity, actor.yaw, state.move_direction) : "forward";
        }
        const auto gait = motion(actor.motion, state.moving, state.running, state.move_direction);
        const double natural_speed = gait.starts_with("crouchWalk") ? 1.62
            : gait.starts_with("walk") ? 2.97 : gait.starts_with("run") ? 5.4 : 0;
        const double want = natural_speed > 0 && speed < 20
            ? std::clamp(speed / natural_speed, .1, 1.5) : 1;
        state.rate += (want - state.rate) * std::min(1., dt * 60);
        state.clock += dt * state.rate;
    }
    state.position = actor.position;
    state.at = seconds;
    const auto base = motion(actor.motion, state.moving, state.running, state.move_direction);
    return rig.clip(base, !actor.weapon.empty() && actor.weapon != "melee", actor.ads);
}

// port: app/site/next/js/CnrSARj_.js (beautified 5630-5703, 5745-5780) @f74986c
const Pose& animate(Animation& state, const Instance& actor, std::string clip,
                    const Rig& rig, double seconds)
{
    if (state.last_draw < 0 || seconds - state.last_draw >= .25) {
        state.fade_start = -1;
    } else if (clip != state.clip) {
        state.previous = state.current;
        state.fade_start = seconds;
    }
    state.current = rig.pose(clip, state.clock, actor.crouch);
    if (state.fade_start >= 0) {
        const auto t = float((seconds - state.fade_start) / .15);
        if (t < 1) {
            state.current = rig.blend(state.previous, state.current, t * t * (3 - 2 * t));
        } else {
            state.fade_start = -1;
        }
    }
    state.clip = std::move(clip);
    state.last_draw = seconds;
    return state.current;
}

Model upload(ID3D11Device* device, ID3D11DeviceContext* context, Mesh mesh)
{
    Model model;
    model.vertex = buffer(device, unsigned(mesh.vertices.size() * sizeof(Vertex)),
                          D3D11_BIND_VERTEX_BUFFER, mesh.vertices.data());
    model.index = buffer(device, unsigned(mesh.indices.size() * sizeof(std::uint16_t)),
                         D3D11_BIND_INDEX_BUFFER, mesh.indices.data());
    model.albedo = texture(device, context, mesh.albedo);
    model.orm = texture(device, context, mesh.orm);
    model.inverse_bind = std::move(mesh.inverse_bind);
    model.index_count = static_cast<unsigned>(mesh.indices.size());
    return model;
}

void draw_model(ID3D11DeviceContext* context, const Model& model)
{
    ID3D11ShaderResourceView* images[]{model.albedo.Get(), model.orm.Get()};
    context->PSSetShaderResources(0, 2, images);
    constexpr UINT stride = sizeof(Vertex), offset = 0;
    context->IASetVertexBuffers(0, 1, model.vertex.GetAddressOf(), &stride, &offset);
    context->IASetIndexBuffer(model.index.Get(), DXGI_FORMAT_R16_UINT, 0);
    context->DrawIndexed(model.index_count, 0, 0);
}

}

struct Renderer::Data {
    Data(ID3D11Device*, fs::path);
    Model& model(ID3D11DeviceContext*, std::string_view look);
    std::span<const Model> gun(ID3D11DeviceContext*, std::string_view weapon);

    fs::path folder;
    fs::path root;
    map_detail::Lighting light = default_lighting();
    std::optional<KayoTintTable> tints;
    Rig rig;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11SamplerState> gun_sampler;
    unsigned anisotropy{};
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11Buffer> scene_cb, actor_cb;
    std::map<std::string, Model, std::less<>> models;
    std::map<std::string, std::vector<Model>, std::less<>> guns;
    std::set<std::string, std::less<>> looks;
    std::set<std::string, std::less<>> weapons;
    std::unordered_map<unsigned, Animation> animations;
    ActorConstants actor{};
};

Renderer::Data::Data(ID3D11Device* gpu, fs::path pack_folder)
    : folder(std::move(pack_folder)), rig(folder / "rig.pack"), device(gpu)
{
    for (const auto& entry : fs::directory_iterator(folder)) {
        if (entry.is_regular_file() && entry.path().extension() == ".pack") {
            const auto name = entry.path().stem().string();
            if (name.starts_with("weapon-")) {
                weapons.insert(name.substr(7));
            } else if (name != "rig") {
                looks.insert(name);
            }
        }
    }
    const auto vertex = compile("vs", "vs_5_0");
    const auto pixel = compile("ps", "ps_5_0");
    require(gpu->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(),
                                   nullptr, &vs), "Create agent vertex shader");
    require(gpu->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(),
                                  nullptr, &ps), "Create agent pixel shader");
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
    scene_cb = buffer(gpu, sizeof(SceneConstants), D3D11_BIND_CONSTANT_BUFFER);
    actor_cb = buffer(gpu, sizeof(ActorConstants), D3D11_BIND_CONSTANT_BUFFER);
}

// port: app/site/next/js/CnrSARj_.js (beautified 5162-5203) @f74986c
Model& Renderer::Data::model(ID3D11DeviceContext* context, std::string_view look)
{
    if (!looks.contains(look)) {
        look = "default";
    }
    if (const auto found = models.find(look); found != models.end()) {
        return found->second;
    }
    return models.emplace(look, upload(device.Get(), context,
        rig.mesh(folder / (std::string(look) + ".pack")))).first->second;
}

std::span<const Model> Renderer::Data::gun(ID3D11DeviceContext* context, std::string_view weapon)
{
    if (!weapons.contains(weapon)) {
        return {};
    }
    if (const auto found = guns.find(weapon); found != guns.end()) {
        return found->second;
    }
    std::vector<Model> parts;
    for (auto& mesh : rig.weapon(folder / ("weapon-" + std::string(weapon) + ".pack"))) {
        parts.push_back(upload(device.Get(), context, std::move(mesh)));
    }
    return guns.emplace(weapon, std::move(parts)).first->second;
}

Renderer::Renderer(ID3D11Device* device, const fs::path& root)
{
    const auto folder = find_packs(root);
    if (!folder.empty() && fs::is_regular_file(folder / "default.pack")) {
        data_ = std::make_unique<Data>(device, folder);
        data_->root = root;
        if (find_kayo_tints_file(root)) {
            data_->tints = load_kayo_tints(root);
        }
        return;
    }
    // Without the rig and default packs every humanoid bot falls back to hitbox shapes.
    if (folder.empty()) {
        av::log(av::LogLevel::warning, "Agent packs are missing from " +
            (pack_root(root) / "agents").string() + "; run aimval_import --agents");
    } else {
        av::log(av::LogLevel::warning, "Agent default pack is missing: " +
            (folder / "default.pack").string() + "; run aimval_import --agents");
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
    }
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

void Renderer::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                    ID3D11DepthStencilView* depth, unsigned width, unsigned height,
                    const MapCamera& camera, const MapEnvironment& environment, bool mapped,
                    double seconds, std::span<const Instance> instances, unsigned anisotropy)
{
    if (!data_ || instances.empty()) {
        return;
    }
    auto& d = *data_;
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
    for (const auto& bot : instances) {
        auto [entry, created] = d.animations.try_emplace(bot.id);
        auto& animation = entry->second;
        if (created) {
            animation.at = -1;
        }
        auto clip = advance(animation, bot, seconds, d.rig);
        // port: app/site/next/js/CnrSARj_.js (beautified 6388-6389, 6722-6744) @f74986c
        const BoundingSphere bounds{{bot.position.x, bot.position.y + bot.scale, bot.position.z},
                                    2 * bot.scale};
        if (!frustum.Intersects(bounds)) {
            continue;
        }
        const auto& pose = animate(animation, bot, std::move(clip), d.rig, seconds);
        const auto& model = d.model(context, bot.look);
        d.actor.model = stage(bot.position, bot.yaw, bot.scale, pose.ground);
        std::array<glm::mat4, max_bones> joints{};
        d.rig.matrices(pose, joints);
        d.rig.align_head(d.actor.model, joints, bot.head);
        for (unsigned i = 0; i < model.inverse_bind.size(); ++i) {
            d.actor.bones[i] = joints[i] * model.inverse_bind[i];
        }
        d.actor.options = {bot.outline ? 1.f : 0.f, 0, float(bot.outline_color), 0};
        d.actor.outline_rgb = {0, 0, 0, 0};
        if (!bot.upstream_highlight && d.tints) {
            if (const auto* hl = d.tints->find_highlight(static_cast<int>(bot.outline_color))) {
                d.actor.outline_rgb = {hl->linear[0], hl->linear[1], hl->linear[2], 1.f};
            }
        }
        d.actor.team_tint = {0, 0, 0, 0};
        if (bot.tint_enabled && bot.team_tint >= 0 && d.tints) {
            if (const auto* team = d.tints->find_team(bot.team_tint)) {
                d.actor.team_tint = {team->tint_3p[0], team->tint_3p[1], team->tint_3p[2], 1.f};
            }
        }
        context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
        context->PSSetSamplers(0, 1, d.sampler.GetAddressOf());
        draw_model(context, model);
        const auto gun = d.gun(context, bot.weapon);
        if (!gun.empty()) {
            d.actor.bones = joints;
            d.actor.options = {0, 1.f, 0, 0};
            d.actor.outline_rgb = {0, 0, 0, 0};
            d.actor.team_tint = {0, 0, 0, 0};
            context->UpdateSubresource(d.actor_cb.Get(), 0, nullptr, &d.actor, 0, 0);
            context->PSSetSamplers(0, 1, d.gun_sampler.GetAddressOf());
            for (const auto& part : gun) {
                draw_model(context, part);
            }
        }
    }
    // Old IDs can accumulate in endless drills, including bots killed while already off camera.
    std::erase_if(d.animations, [seconds](const auto& pair) {
        return seconds - pair.second.at > .25;
    });
}

}
