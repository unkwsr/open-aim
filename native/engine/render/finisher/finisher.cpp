#include "finisher.hpp"

#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/log.hpp"
#include "av/core/skin_levels.hpp"
#include "av/render/shader_cache.hpp"

#include <d3d11.h>
#include <d3dcompiler.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <numbers>
#include <stdexcept>

namespace av::finisher {
namespace {

using Microsoft::WRL::ComPtr;
using nlohmann::json;
using Bytes = std::span<const std::byte>;

constexpr const char shader[] =
#include "finisher_shader.inc"
;
constexpr float sample_rate = 20.f; // the packs hold 20 samples a second
constexpr float fade_seconds = .5f; // everything leaves together at the end
constexpr unsigned max_bones = 128;
constexpr unsigned particle_budget = 220;
// A particle wider than this share of the screen height is faded: a finisher next to the player
// must never cover the view.
constexpr float widest_particle = .9f;

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) throw std::runtime_error(std::string("Finisher: ") + action);
}

void check(bool ok, const std::string& what)
{
    if (!ok) throw std::runtime_error("Finisher data: " + what);
}

struct Vertex { // 40 bytes, as written by the converter
    float position[3], normal[3], uv[2];
    std::uint8_t joints[4], weights[4];
};
static_assert(sizeof(Vertex) == 40);

struct Constants {
    glm::mat4 view_projection;
    glm::mat4 place;
    glm::vec4 eye;
    glm::vec4 tint;    // opacity in w
    glm::vec4 glow;    // presence in w
    glm::vec4 rim;     // mode in w
    glm::vec4 options; // cutout, has light picture, seconds, sky
    std::array<glm::vec4, max_bones * 3> bones;
};

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code, log;
    const auto status = av::render::cached_compile(shader, sizeof(shader) - 1, "finisher", nullptr, nullptr, entry, profile,
                                   D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &log);
    if (FAILED(status) && log) throw std::runtime_error(static_cast<const char*>(log->GetBufferPointer()));
    require(status, "compile shader");
    return code;
}

ComPtr<ID3D11Buffer> buffer(ID3D11Device* device, unsigned bytes, unsigned bind, const void* data)
{
    const D3D11_BUFFER_DESC desc{bytes, data ? D3D11_USAGE_IMMUTABLE : D3D11_USAGE_DEFAULT, bind};
    const D3D11_SUBRESOURCE_DATA contents{data};
    ComPtr<ID3D11Buffer> result;
    require(device->CreateBuffer(&desc, data ? &contents : nullptr, &result), "create buffer");
    return result;
}

ComPtr<ID3D11ShaderResourceView> upload(ID3D11Device* device, const assets::Texture& texture, bool srgb)
{
    using F = assets::TextureFormat;
    check(!texture.mips.empty(), "texture without pixels");
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = texture.mips.front().width;
    desc.Height = texture.mips.front().height;
    desc.MipLevels = static_cast<UINT>(texture.mips.size());
    desc.ArraySize = 1;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    switch (texture.format) {
    case F::rgba8: desc.Format = srgb ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM; break;
    case F::bc1: desc.Format = srgb ? DXGI_FORMAT_BC1_UNORM_SRGB : DXGI_FORMAT_BC1_UNORM; break;
    case F::bc3: desc.Format = srgb ? DXGI_FORMAT_BC3_UNORM_SRGB : DXGI_FORMAT_BC3_UNORM; break;
    case F::bc7: desc.Format = srgb ? DXGI_FORMAT_BC7_UNORM_SRGB : DXGI_FORMAT_BC7_UNORM; break;
    case F::bc5: desc.Format = DXGI_FORMAT_BC5_UNORM; break;
    case F::bc4: desc.Format = DXGI_FORMAT_BC4_UNORM; break;
    }
    std::vector<D3D11_SUBRESOURCE_DATA> data;
    for (const auto& mip : texture.mips) {
        const UINT pitch = texture.format == F::rgba8 ? mip.width * 4 :
            ((mip.width + 3) / 4) * (texture.format == F::bc1 || texture.format == F::bc4 ? 8 : 16);
        data.push_back({mip.bytes.data(), pitch, 0});
    }
    ComPtr<ID3D11Texture2D> image;
    ComPtr<ID3D11ShaderResourceView> view;
    require(device->CreateTexture2D(&desc, data.data(), &image), "create texture");
    require(device->CreateShaderResourceView(image.Get(), nullptr, &view), "create texture view");
    return view;
}

glm::vec3 vec3(const json& value)
{
    return {value.at(0).get<float>(), value.at(1).get<float>(), value.at(2).get<float>()};
}

std::optional<glm::vec2> window(const json& value, const char* key)
{
    if (!value.contains(key)) return {};
    return glm::vec2{value.at(key).at(0).get<float>(), value.at(key).at(1).get<float>()};
}

// Three rows of a 3x4 matrix, as the converter writes them.
glm::mat4 rows(const float* m)
{
    return glm::transpose(glm::mat4{m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], 0, 0, 0, 1});
}

const assets::PackedBlob& blob(const assets::Pack& pack, std::string_view name)
{
    const auto found = std::ranges::find(pack.blobs, name, &assets::PackedBlob::name);
    check(found != pack.blobs.end(), "missing " + std::string(name));
    return *found;
}

}

Catalog::Catalog(const std::filesystem::path& root)
{
    std::ifstream file(root / "data/skins/finishers.json", std::ios::binary);
    if (!file) return;
    try {
        const auto document = json::parse(file);
        for (const auto& [skin, id] : document.items()) skins_.emplace_back(skin, id.get<std::string>());
        std::ranges::sort(skins_);
    } catch (const std::exception& error) {
        skins_.clear();
        av::log(LogLevel::warning, std::string("Finisher list: ") + error.what());
    }
}

std::string_view Catalog::find(std::string_view skin) const
{
    // A level's own look pack plays the finisher of the skin it stands in for.
    const auto owner = skin_levels::owner(skin);
    const auto found = std::ranges::lower_bound(skins_, owner, {}, [](const auto& row) { return std::string_view(row.first); });
    if (found == skins_.end() || found->first != owner) return {};
    return skin_levels::locked(skin, skin_levels::Part::finisher) ? std::string_view{} : std::string_view(found->second);
}

Script Script::parse(const json& description, Bytes bytes)
{
    Script out;
    out.id = description.at("id").get<std::string>();
    out.length = description.at("length").get<float>();
    check(out.length > 0 && out.length < 20, "length");
    out.loop = window(description, "loop");
    check(!out.loop || (out.loop->x >= 0 && out.loop->y > out.loop->x + .05f && out.loop->y <= out.length), "loop");
    const auto& offsets = description.at("offsets");
    const auto floats = [&](const std::string& name, std::size_t count) {
        const auto at = offsets.at(name).get<std::array<std::size_t, 2>>();
        check(at[0] <= bytes.size() && at[1] <= bytes.size() - at[0] && at[1] == count * 4, "size of " + name);
        std::vector<float> values(count);
        std::memcpy(values.data(), bytes.data() + at[0], at[1]);
        return values;
    };
    for (const auto& item : description.at("nodes")) {
        Node node{item.at("name").get<std::string>(), item.at("from").get<float>(), item.at("to").get<float>(), {}};
        const auto count = item.value("samples", 0u);
        const auto values = count ? floats(node.name + ".track", std::size_t{count} * 12)
                                  : item.at("matrix").get<std::vector<float>>();
        check(!values.empty() && values.size() % 12 == 0, "node " + node.name);
        for (std::size_t i = 0; i < values.size(); i += 12) node.samples.push_back(rows(&values[i]));
        out.nodes.push_back(std::move(node));
    }
    for (const auto& item : description.at("scene")) {
        Prop prop;
        prop.name = item.at("name").get<std::string>();
        prop.base = item.value("base", "");
        prop.light = item.value("light", "");
        prop.vertices = item.at("vertices").get<unsigned>();
        prop.indices = item.at("indices").get<unsigned>();
        prop.bones = item.at("bones").get<unsigned>();
        prop.samples = item.at("samples").get<unsigned>();
        check(prop.vertices && prop.vertices < 65536 && prop.indices % 3 == 0 && prop.bones &&
              prop.bones <= max_bones && prop.samples, "prop " + prop.name);
        prop.from = item.at("from").get<float>();
        prop.to = item.at("to").get<float>();
        for (const auto& span : item.value("spans", json::array())) {
            prop.spans.push_back({span.at(0).get<float>(), span.at(1).get<float>()});
        }
        prop.in = window(item, "in");
        prop.out = window(item, "out");
        prop.tint = vec3(item.at("tint"));
        prop.glow = vec3(item.at("glow"));
        prop.rim = vec3(item.at("rim"));
        prop.opacity = item.value("opacity", 1.f);
        const auto mode = item.value("mode", std::string("solid"));
        prop.mode = mode == "add" ? 2 : mode == "blend" ? 1 : 0;
        prop.cutout = item.value("cutout", false);
        prop.sky = item.value("sky", false);
        prop.cull = item.value("cull", false);
        if (prop.sky && !prop.mode) prop.mode = 1; // never writes depth
        const auto values = floats(prop.name + ".bones", std::size_t{prop.samples} * prop.bones * 12);
        prop.palette.resize(values.size() / 4);
        std::memcpy(prop.palette.data(), values.data(), values.size() * 4);
        out.props.push_back(std::move(prop));
    }
    for (const auto& item : description.at("sounds")) {
        out.sounds.push_back({item.at("t").get<float>(), item.at("files").get<std::vector<std::string>>()});
    }
    std::ranges::sort(out.sounds, {}, &Sound::at);
    const auto& body = description.at("body");
    if (body.contains("clip") && body.at("clip").is_object()) out.clip = body.at("clip");
    if (body.contains("hide")) out.hide = body.at("hide").get<float>();
    out.burn = window(body, "burn");
    if (body.contains("color")) out.color = vec3(body.at("color"));
    for (const auto& key : body.value("move", json::array())) {
        out.move.push_back({key.at(0).get<float>(), key.at(1).get<float>(), key.at(2).get<float>(), key.at(3).get<float>()});
    }
    return out;
}

float Script::moment(float seconds) const
{
    if (!loop || seconds < loop->y) return seconds;
    return loop->x + std::fmod(seconds - loop->x, loop->y - loop->x);
}

BodyState Script::body(float seconds) const
{
    BodyState state;
    state.color = color;
    if (burn) state.burn = std::clamp((seconds - burn->x) / std::max(.01f, burn->y - burn->x), 0.f, 1.f);
    // A body that VALORANT leaves lying burns away with the rest of the finisher.
    else state.burn = std::clamp((seconds - (length - fade_seconds)) / fade_seconds, 0.f, 1.f);
    state.hidden = seconds >= length || state.burn >= 1 || (hide && seconds >= *hide);
    if (!move.empty()) {
        const auto next = std::ranges::find_if(move, [&](const auto& key) { return key.x >= seconds; });
        glm::vec4 key = next == move.end() ? move.back() : *next;
        if (next != move.end() && next != move.begin()) {
            const auto& before = *(next - 1);
            key = glm::mix(before, *next, (seconds - before.x) / std::max(1e-4f, next->x - before.x));
        }
        state.offset = glm::vec3{key.z, key.w, key.y} * .01f;
    }
    return state;
}

glm::mat4 sample(const Script::Node& node, float seconds)
{
    const float at = std::max(0.f, seconds - node.from) * sample_rate;
    const auto last = node.samples.size() - 1;
    const auto low = std::min(last, static_cast<std::size_t>(at)), high = std::min(last, low + 1);
    const float k = std::clamp(at - static_cast<float>(low), 0.f, 1.f);
    return node.samples[low] * (1 - k) + node.samples[high] * k;
}

float presence(const Script::Prop& prop, float seconds)
{
    if (seconds < prop.from || seconds >= prop.to) return 0;
    if (!prop.spans.empty() && std::ranges::none_of(prop.spans, [&](glm::vec2 span) {
            return seconds >= span.x && seconds < span.y; })) return 0;
    float value = 1;
    if (prop.in) value *= std::clamp((seconds - prop.in->x) / std::max(.01f, prop.in->y - prop.in->x), 0.f, 1.f);
    if (prop.out) value *= 1 - std::clamp((seconds - prop.out->x) / std::max(.01f, prop.out->y - prop.out->x), 0.f, 1.f);
    return value;
}

glm::mat4 placement(glm::vec3 feet, float yaw)
{
    const glm::vec3 forward{std::sin(yaw), 0, std::cos(yaw)}, side{std::cos(yaw), 0, -std::sin(yaw)};
    return {glm::vec4{forward * .01f, 0}, glm::vec4{side * .01f, 0}, glm::vec4{0, .01f, 0, 0}, glm::vec4{feet, 1}};
}

glm::mat4 placement(glm::vec3 at, glm::vec3 direction)
{
    const float length = glm::length(direction);
    const glm::vec3 forward = length > 1e-5f ? direction / length : glm::vec3{0, 0, 1};
    const glm::vec3 across = glm::cross(glm::vec3{0, 1, 0}, forward);
    const glm::vec3 side = glm::length(across) > 1e-4f ? glm::normalize(across) : glm::vec3{1, 0, 0};
    return {glm::vec4{forward * .01f, 0}, glm::vec4{side * .01f, 0}, glm::vec4{glm::cross(forward, side) * .01f, 0}, glm::vec4{at, 1}};
}

struct Effect::Impl {
    struct Prop {
        ComPtr<ID3D11Buffer> vertex, index;
        ComPtr<ID3D11ShaderResourceView> base, light;
    };
    ComPtr<ID3D11Device> device;
    Script script;
    std::vector<Prop> props;
    std::unique_ptr<vfx::System> particles;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>> textures;
    std::vector<std::string> names;
    std::vector<std::uint8_t> hidden; // per node, this frame
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster, one_sided;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11DepthStencilState> solid, tested;
    ComPtr<ID3D11ShaderResourceView> white;
    std::size_t drawn{};
};

Effect::Effect(ID3D11Device* device, const std::filesystem::path& file) : impl_(std::make_unique<Impl>())
{
    auto& s = *impl_;
    s.device = device;
    const auto pack = assets::read_pack(file);
    const auto& text = blob(pack, "finisher.json").bytes;
    const auto* start = reinterpret_cast<const char*>(text.data());
    const auto description = json::parse(start, start + text.size());
    const Bytes bytes = blob(pack, "finisher.bin").bytes;
    s.script = Script::parse(description, bytes);

    assets::Texture dot;
    dot.format = assets::TextureFormat::rgba8;
    assets::TextureMip pixel;
    pixel.width = pixel.height = 1;
    pixel.bytes.assign(4, std::uint8_t{255});
    dot.mips.push_back(std::move(pixel));
    s.white = upload(device, dot, false);
    const auto picture = [&](const std::string& name, bool srgb) -> ID3D11ShaderResourceView* {
        if (name.empty()) return s.white.Get(); // an effect layer or color without a picture
        auto& view = s.textures[name + (srgb ? "|s" : "|l")];
        if (!view) {
            const auto found = std::ranges::find(pack.images, name, &assets::PackedImage::name);
            check(found != pack.images.end(), "missing picture " + name);
            view = upload(device, found->texture, srgb);
        }
        return view.Get();
    };
    const auto& offsets = description.at("offsets");
    for (const auto& prop : s.script.props) {
        const auto part = [&](const char* suffix, std::size_t size) {
            const auto at = offsets.at(prop.name + suffix).get<std::array<std::size_t, 2>>();
            check(at[0] <= bytes.size() && at[1] == size && at[1] <= bytes.size() - at[0], prop.name + suffix);
            return bytes.subspan(at[0], at[1]);
        };
        const auto indices = part(".index", prop.indices * std::size_t{2});
        for (std::size_t i = 0; i < prop.indices; ++i) {
            std::uint16_t value;
            std::memcpy(&value, indices.data() + i * 2, 2);
            check(value < prop.vertices, prop.name + " index");
        }
        Impl::Prop gpu;
        gpu.vertex = buffer(device, prop.vertices * unsigned(sizeof(Vertex)), D3D11_BIND_VERTEX_BUFFER,
                            part(".vertex", prop.vertices * sizeof(Vertex)).data());
        gpu.index = buffer(device, prop.indices * 2, D3D11_BIND_INDEX_BUFFER, indices.data());
        if (!prop.base.empty()) gpu.base = picture(prop.base, true);
        if (!prop.light.empty()) gpu.light = picture(prop.light, true);
        s.props.push_back(std::move(gpu));
    }
    // Also draws the props' light: it owns the HDR layer and the bloom.
    s.particles = std::make_unique<vfx::System>(device, vfx::parse_descriptor(description.at("descriptor"), "standard"),
        description, bytes, [&](const std::string& name, bool color) { return picture(name, color); });
    for (const auto& node : s.script.nodes) s.names.push_back(node.name);
    s.hidden.resize(s.names.size());

    const auto vs = compile("vs", "vs_5_0"), ps = compile("ps", "ps_5_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &s.vs), "vertex shader");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &s.ps), "pixel shader");
    constexpr D3D11_INPUT_ELEMENT_DESC layout[]{
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDINDICES", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0},
        {"BLENDWEIGHT", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 36, D3D11_INPUT_PER_VERTEX_DATA, 0}};
    require(device->CreateInputLayout(layout, 5, vs->GetBufferPointer(), vs->GetBufferSize(), &s.layout), "input layout");
    s.constants = buffer(device, sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER, nullptr);
    D3D11_SAMPLER_DESC sampling{};
    sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    sampling.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampling, &s.sampler), "sampler");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    raster.MultisampleEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &s.raster), "rasterizer");
    raster.CullMode = D3D11_CULL_BACK;
    raster.FrontCounterClockwise = TRUE; // the same winding as the effects' meshes
    require(device->CreateRasterizerState(&raster, &s.one_sided), "one-sided rasterizer");
    D3D11_BLEND_DESC blending{};
    auto& target = blending.RenderTarget[0];
    target.BlendEnable = TRUE;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blending, &s.blend), "blend state");
    D3D11_DEPTH_STENCIL_DESC depth{};
    depth.DepthEnable = TRUE;
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depth.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    require(device->CreateDepthStencilState(&depth, &s.solid), "depth state");
    depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    require(device->CreateDepthStencilState(&depth, &s.tested), "depth state");
}

Effect::~Effect() = default;

const Script& Effect::script() const noexcept { return impl_->script; }
std::size_t Effect::drawn() const noexcept { return impl_->drawn; }

void Effect::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                  unsigned width, unsigned height, const MapCamera& camera, const glm::mat4& place, float seconds,
                  const Look& options)
{
    if (!width || !height) return;
    // The same camera as the map, the bots and DrillDraw.
    const auto look = map_forward(camera.yaw, camera.pitch);
    const glm::vec3 eye{camera.eye[0], camera.eye[1], camera.eye[2]};
    auto view = glm::lookAtRH(eye, eye + glm::vec3{look[0], look[1], look[2]}, glm::vec3{0, 1, 0});
    if (camera.roll != 0) view = glm::rotate(glm::mat4{1}, camera.roll, glm::vec3{0, 0, 1}) * view;
    const float tan_y = std::tan(camera.fov_16_9 * (std::numbers::pi_v<float> / 360)) * 9 / 16;
    const auto projection = glm::perspectiveRH_ZO(std::atan(tan_y) * 2, float(width) / float(height), .1f, 200.f);
    draw(context, target, depth, width, height, View{projection, view, eye}, place, seconds, options);
}

void Effect::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                  unsigned width, unsigned height, const View& from, const glm::mat4& place, float seconds,
                  const Look& options)
{
    auto& s = *impl_;
    s.drawn = 0;
    seconds = s.script.moment(seconds);
    if (seconds < 0 || seconds >= s.script.length || options.opacity <= 0 || !target || !width || !height) return;
    const float fade = std::clamp((s.script.length - seconds) / fade_seconds, 0.f, 1.f) * std::min(options.opacity, 1.f);
    const auto& [projection, view, eye] = from;

    const D3D11_VIEWPORT port{0, 0, float(width), float(height), 0, 1};
    context->RSSetViewports(1, &port);
    // The layer opens with the first thing drawn; a moment that shows nothing costs no bloom pass.
    s.particles->defer_hdr(context, target, depth);

    context->IASetInputLayout(s.layout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(s.vs.Get(), nullptr, 0);
    context->PSSetShader(s.ps.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetConstantBuffers(0, 1, s.constants.GetAddressOf());
    context->PSSetSamplers(0, 1, s.sampler.GetAddressOf());
    context->OMSetBlendState(s.blend.Get(), nullptr, UINT_MAX);
    for (const int pass : {0, 1}) {
        context->OMSetDepthStencilState(pass ? s.tested.Get() : s.solid.Get(), 0);
        for (std::size_t i = 0; i < s.props.size(); ++i) {
            const auto& prop = s.script.props[i];
            const float present = presence(prop, seconds) * fade;
            if ((prop.mode != 0) != (pass == 1) || present <= .002f) continue;
            const auto& gpu = s.props[i];
            Constants c{};
            c.view_projection = projection * view;
            c.place = place;
            c.eye = {eye, 1};
            c.tint = {prop.tint, prop.opacity};
            c.glow = {prop.glow, present};
            c.rim = {prop.rim, float(prop.mode)};
            c.options = {prop.cutout ? 1.f : 0.f, gpu.light ? 1.f : 0.f, seconds, prop.sky ? 1.f : 0.f};
            const float at = std::max(0.f, seconds - prop.from) * sample_rate;
            const auto low = std::min<std::size_t>(prop.samples - 1, static_cast<std::size_t>(at));
            const auto high = std::min<std::size_t>(prop.samples - 1, low + 1);
            const float k = std::clamp(at - float(low), 0.f, 1.f);
            const auto count = std::size_t{prop.bones} * 3;
            for (std::size_t r = 0; r < count; ++r) {
                c.bones[r] = glm::mix(prop.palette[low * count + r], prop.palette[high * count + r], k);
            }
            s.particles->open_hdr(context);
            context->RSSetState(prop.cull ? s.one_sided.Get() : s.raster.Get());
            context->UpdateSubresource(s.constants.Get(), 0, nullptr, &c, 0, 0);
            ID3D11ShaderResourceView* const pictures[]{gpu.base ? gpu.base.Get() : s.white.Get(),
                                                      gpu.light ? gpu.light.Get() : s.white.Get()};
            context->PSSetShaderResources(0, 2, pictures);
            constexpr UINT stride = sizeof(Vertex), offset = 0;
            context->IASetVertexBuffers(0, 1, gpu.vertex.GetAddressOf(), &stride, &offset);
            context->IASetIndexBuffer(gpu.index.Get(), DXGI_FORMAT_R16_UINT, 0);
            context->DrawIndexed(prop.indices, 0, 0);
            ++s.drawn;
        }
    }

    // A node outside its time skips its effects.
    std::vector<glm::mat4> bones(s.script.nodes.size());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const auto& node = s.script.nodes[i];
        const bool shown = seconds >= node.from && seconds < node.to;
        s.hidden[i] = !shown;
        bones[i] = shown ? sample(node, seconds) : glm::mat4{1};
    }
    vfx::Frame frame{};
    frame.projection = projection;
    frame.mount = view * place;
    frame.bones = s.names;
    frame.bone_world = bones;
    frame.bone_hidden = s.hidden;
    frame.seconds = seconds;
    frame.inspect_seconds = seconds;
    frame.up = glm::vec3(view[1]);
    frame.particle_budget = particle_budget;
    frame.widest = widest_particle;
    frame.opacity = fade;
    // A place that moves had its particles somewhere else when it let them go.
    const glm::vec3 back = glm::inverse(glm::mat3(place)) * -options.drift;
    frame.bone_at = [&s, back, seconds](std::size_t bone, float at) {
        auto then = sample(s.script.nodes[bone], at);
        then[3] += glm::vec4{back * (seconds - at), 0};
        return then;
    };
    s.particles->draw(context, frame);
    s.drawn += s.particles->drawn().size();
}

struct Library::Impl {
    struct Item {
        std::future<std::shared_ptr<Effect>> loading;
        std::shared_ptr<Effect> effect;
    };
    ComPtr<ID3D11Device> device;
    std::filesystem::path packs;
    std::mutex mutex;
    std::map<std::string, Item, std::less<>> items;
};

namespace {

std::shared_ptr<Effect> read_effect(ID3D11Device* device, const std::filesystem::path& file)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) return {};
    try {
        return std::make_shared<Effect>(device, file);
    } catch (const std::exception& e) {
        av::log(LogLevel::warning, "Finisher " + file.stem().string() + ": " + e.what());
        return {};
    }
}

}

std::shared_ptr<Library> Library::of(ID3D11Device* device, const std::filesystem::path& root)
{
    static std::mutex mutex;
    static std::map<std::pair<ID3D11Device*, std::filesystem::path>, std::weak_ptr<Library>> all;
    const std::lock_guard lock(mutex);
    auto& known = all[{device, root}];
    auto library = known.lock();
    if (!library) known = library = std::make_shared<Library>(device, root);
    return library;
}

Library::Library(ID3D11Device* device, const std::filesystem::path& root) : impl_(std::make_unique<Impl>())
{
    impl_->device = device;
    impl_->packs = pack_root(root) / "finishers";
}

Library::~Library() = default;

void Library::load(std::span<const std::string_view> names)
{
    const std::lock_guard lock(impl_->mutex);
    for (const auto name : names) {
        if (impl_->items.contains(name)) continue;
        impl_->items[std::string(name)].loading = std::async(std::launch::async,
            [device = impl_->device, file = impl_->packs / (std::string(name) + ".pack")] { return read_effect(device.Get(), file); });
    }
}

std::shared_ptr<Effect> Library::ready(std::string_view name)
{
    const std::lock_guard lock(impl_->mutex);
    const auto found = impl_->items.find(name);
    if (found == impl_->items.end()) return {};
    auto& item = found->second;
    if (item.loading.valid() && item.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) item.effect = item.loading.get();
    return item.effect;
}

Player::Player(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), packs_(pack_root(root) / "finishers"), catalog_(root)
{
}

Player::~Player() = default;

void Player::want(std::span<const std::string_view> skins)
{
    std::vector<std::string_view> ids;
    for (const auto skin : skins) {
        const auto id = catalog_.find(skin);
        if (!id.empty() && std::ranges::find(ids, id) == ids.end()) ids.push_back(id);
    }
    std::erase_if(slots_, [&](Slot& slot) {
        if (std::ranges::find(ids, slot.id) != ids.end()) return false;
        // Destroying the future of a running read would wait for it; it goes once it is done.
        return !slot.loading.valid() || slot.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    });
    for (const auto id : ids) {
        if (std::ranges::find(slots_, id, &Slot::id) != slots_.end()) continue;
        const auto file = packs_ / (std::string(id) + ".pack");
        Slot slot{std::string(id), {}, {}};
        slot.loading = std::async(std::launch::async, [device = ComPtr<ID3D11Device>(device_), file] { return read_effect(device.Get(), file); });
        slots_.push_back(std::move(slot));
    }
}

std::shared_ptr<Effect> Player::ready(std::string_view skin)
{
    const auto id = catalog_.find(skin);
    const auto slot = id.empty() ? slots_.end() : std::ranges::find(slots_, id, &Slot::id);
    if (slot == slots_.end()) return {};
    if (slot->loading.valid() && slot->loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        slot->effect = slot->loading.get();
    }
    return slot->effect;
}

void Player::start(std::shared_ptr<Effect> effect, glm::vec3 feet, float yaw, double now)
{
    current_ = std::move(effect);
    feet_ = feet;
    yaw_ = yaw;
    started_ = now;
    next_sound_ = 0;
}

void Player::stop() { current_.reset(); }

bool Player::playing(double now) const
{
    return current_ && now >= started_ && now - started_ < current_->script().length;
}

float Player::length() const { return current_ ? current_->script().length : 0; }

std::vector<const Sound*> Player::due(double now)
{
    std::vector<const Sound*> result;
    if (!current_) return result;
    const auto& sounds = current_->script().sounds;
    while (next_sound_ < sounds.size() && now - started_ >= sounds[next_sound_].at) result.push_back(&sounds[next_sound_++]);
    return result;
}

void Player::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target, ID3D11DepthStencilView* depth,
                  unsigned width, unsigned height, const MapCamera& camera, double now)
{
    if (!current_) return;
    if (!playing(now)) {
        current_.reset(); // Frees the pack when its skin is gone already.
        return;
    }
    current_->draw(context, target, depth, width, height, camera, placement(feet_, yaw_), float(now - started_));
}

}
