#include "crosshair.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/log.hpp"
#include "av/render/d3d11_renderer.hpp"

#include <d3dcompiler.h>
#include <nlohmann/json.hpp>
#include <wrl/client.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>

namespace av {
namespace {
using nlohmann::json;
using Microsoft::WRL::ComPtr;
using Rgba = std::array<float, 4>;

constexpr const char shader[] =
#include "crosshair_shader.inc"
;

constexpr std::array palette{0xffffff, 0x00ff00, 0x7fff00, 0xdfff00,
                            0xffff00, 0x00ffff, 0xff00ff, 0xff0000};

Rgba color(int index, std::string_view value, float alpha)
{
    int rgb = 0xffffff;
    if (index >= 0 && index < static_cast<int>(palette.size())) {
        rgb = palette[index];
    } else if (index == 8 && value.size() == 7 && value.starts_with('#')) {
        const auto end = value.data() + value.size();
        const auto parsed = std::from_chars(value.data() + 1, end, rgb, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != end || rgb < 0) {
            rgb = 0xffffff;
        }
    }
    return {static_cast<float>((rgb >> 16) & 255) / 255,
            static_cast<float>((rgb >> 8) & 255) / 255,
            static_cast<float>(rgb & 255) / 255, alpha};
}

float setting(const json& json, const std::string& key, float fallback, float limit)
{
    const auto value = json.value(key, fallback);
    return std::isfinite(value) ? std::clamp(value, 0.f, limit) : fallback;
}

void rect(std::vector<CrosshairRect>& out, float x, float y, float w, float h, Rgba color)
{
    if (w > 0 && h > 0 && color[3] > 0) {
        out.push_back({{x, y, x + w, y + h}, color});
    }
}

void dot(std::vector<CrosshairRect>& out, float thickness, float stretch, Rgba color)
{
    const float x = std::round(thickness * stretch);
    const float y = std::round(thickness);
    rect(out, -std::floor(x * .5f), -std::floor(y * .5f), x, y, color);
}

// port: app/site/next/js/BiMsX6Xn.js:4221 (T0, R0) @f74986c
void lines(std::vector<CrosshairRect>& out, float thickness, float horizontal, float vertical,
           float offset, float stretch, float fade, Rgba rgba)
{
    const float h = std::round(thickness);
    const float w = std::round(thickness * stretch);
    const float lx = std::round(horizontal * stretch);
    const float ly = std::round(vertical);
    const float x = -std::floor(w * .5f);
    const float y = -std::floor(h * .5f);
    const float cx = x + w * .5f;
    const float cy = y + h * .5f;
    const auto snap = [](float value, float center) {
        const float fraction = center - std::floor(center);
        return std::floor(value - fraction + .55f) + fraction;
    };
    const float dx = snap(offset * stretch, cx);
    const float dy = snap(offset, cy);
    rect(out, cx - dx - lx, y, lx, h, rgba);
    rect(out, cx + dx, y, lx, h, rgba);
    auto top = rgba;
    top[3] *= 1 - fade;
    rect(out, x, cy - dy - ly, w, ly, top);
    rect(out, x, cy + dy, w, ly, rgba);
    if (offset < .5f && offset * stretch < .5f) {
        rect(out, cx - dx, cy - dy, 2 * dx, 2 * dy, rgba);
    }
}

void require(HRESULT status, const char* action)
{
    if (FAILED(status)) {
        throw std::runtime_error(std::string(action) + " (" + std::to_string(status) + ")");
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> error;
    const auto hr = D3DCompile(shader, sizeof(shader) - 1, "crosshair", nullptr, nullptr, entry,
                               profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error);
    if (FAILED(hr) && error) {
        throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    }
    require(hr, "Compile crosshair shader");
    return code;
}

struct Constants {
    std::array<std::array<float, 4>, 24> bounds{};
    std::array<Rgba, 24> colors{};
    std::array<float, 2> center{};
    float scope{};
    float stretch{};
    unsigned count{};
    unsigned textured{};
    float spread_radius{};
    float scope_dot{};
    unsigned scope_style{};
    std::array<float, 3> scope_pad{};
};

}

// port: app/site/next/js/BiMsX6Xn.js:44 (rx, Va, PU, n5) @f74986c
std::vector<CrosshairRect> crosshair_rects(const json& profile, const CrosshairInput& input)
{
    std::vector<CrosshairRect> parts;
    const float stretch = std::clamp(input.stretch, .25f, 4.f);
    const bool advanced = profile.value("advancedOptions", false);
    if (input.scope > 0) {
        const auto sniper = advanced ? profile : json::object();
        if (sniper.value("sniperCenterDot", true) &&
            setting(sniper, "sniperDotThickness", 1, 4) > 0) {
            rect(parts, 0, 0, 1, 1,
                color(sniper.value("sniperColorIndex", 7), sniper.value("sniperColor",
                    sniper.value("sniperCustomColor", "#ffffff")),
                    setting(sniper, "sniperDotOpacity", .75f, 1) *
                    input.scope * input.scope * (3 - 2 * input.scope)));
        }
        return parts;
    }
    if (input.spectating && !profile.value("showSpectatedCrosshair", true)) {
        return parts;
    }
    if (input.shotgun && !profile.value("primaryOnShotguns", false) && !input.ads) {
        return parts;
    }
    const auto& cfg = input.ads && advanced && !profile.value("adsUsePrimary", true) &&
        profile.contains("ads") ? profile.at("ads") : profile;
    const auto rgba = color(cfg.value("colorIndex", 0),
        cfg.value("color", cfg.value("customColor", "#ffffff")), 1);
    for (const std::string name : {"inner", "outer"}) {
        const bool inner = name == "inner";
        if (!cfg.value(name + "Lines", true)) {
            continue;
        }
        const float max_length = inner ? 20.f : 10.f;
        const float length = setting(cfg, name + "Length", inner ? 6.f : 2.f, max_length);
        const float vertical = cfg.value(name + "VerticalSeparate", false)
            ? setting(cfg, name + "VerticalLength", length, max_length) : length;
        const float thickness = setting(cfg, name + "Thickness", 2, 10);
        auto ink = rgba;
        ink[3] = setting(cfg, name + "Opacity", inner ? .8f : .35f, 1);
        const float movement = cfg.value(name + "MovementError", !inner)
            ? input.movement_error_px * setting(cfg, name + "MovementErrorScale", 1, 3) : 0;
        const float firing = cfg.value(name + "FiringError", true)
            ? input.firing_error_px * setting(cfg, name + "FiringErrorScale", 1, 3) : 0;
        const float fixed = setting(cfg, name + "Offset", inner ? 3.f : 10.f, inner ? 20.f : 40.f);
        const float offset = std::max(0.f, fixed + movement + firing +
            (cfg.value("overrideErrorOffset", false) ? 0 : input.spread_px));
        const float fade = inner && profile.value("fadeWithFiringError", true)
            ? std::clamp(input.fade, 0.f, 1.f) : 0;
        lines(parts, thickness, length, vertical, offset, stretch, fade, ink);
    }
    if (cfg.value("centerDot", false)) {
        auto ink = rgba;
        ink[3] = setting(cfg, "centerDotOpacity", 1, 1);
        dot(parts, setting(cfg, "centerDotThickness", 2, 6), stretch, ink);
    }
    if (!cfg.value("outlines", true)) {
        return parts;
    }
    std::vector<CrosshairRect> result;
    result.reserve(parts.size() * 2);
    const auto edge = std::round(setting(cfg, "outlineThickness", 1, 6));
    const auto opacity = setting(cfg, "outlineOpacity", .5f, 1);
    for (const auto& part : parts) {
        auto bounds = part.bounds;
        bounds[0] -= edge;
        bounds[1] -= edge;
        bounds[2] += edge;
        bounds[3] += edge;
        result.push_back({bounds, {0, 0, 0, part.color[3] * opacity}});
    }
    result.insert(result.end(), parts.begin(), parts.end());
    return result;
}

bool sniper_scope(std::wstring_view id)
{
    return id == L"marshal" || id == L"outlaw" || id == L"operator" ||
        id == L"rogue-operator" || id == L"warden" || id == L"tourdeforce";
}

struct Crosshair::Impl {
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11BlendState> blend;
    ComPtr<ID3D11RasterizerState> raster;
    ComPtr<ID3D11ShaderResourceView> housing;
    ComPtr<ID3D11ShaderResourceView> warden_housing;
    ComPtr<ID3D11ShaderResourceView> tour_housing;
    std::function<ComPtr<ID3D11ShaderResourceView>(const std::string&, const char*)> upload;
    std::map<std::string, ComPtr<ID3D11ShaderResourceView>> skin_housings; // null: the skin has none
    ComPtr<ID3D11SamplerState> sampler;
};

Crosshair::Crosshair(ID3D11Device* device, const std::filesystem::path& root, bool scope_texture)
    : impl_(std::make_unique<Impl>())
{
    auto& gpu = *impl_;
    const auto vs = compile("vs_main", "vs_5_0");
    const auto ps = compile("ps_main", "ps_5_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr,
                                       &gpu.vs), "Create crosshair vertex shader");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr,
                                      &gpu.ps), "Create crosshair pixel shader");
    D3D11_BUFFER_DESC buffer{};
    buffer.ByteWidth = sizeof(Constants);
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    require(device->CreateBuffer(&buffer, nullptr, &gpu.constants), "Create crosshair constants");
    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = true;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_ONE;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blend, &gpu.blend), "Create crosshair blending");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = raster.ScissorEnable = true;
    require(device->CreateRasterizerState(&raster, &gpu.raster), "Create crosshair rasterizer");

    if (!scope_texture) {
        return;
    }
    const auto upload_scope = [device = ComPtr<ID3D11Device>(device),
                               layers = FileLayers::from_content(root)](
                                  const std::string& relative, const char* label)
        -> ComPtr<ID3D11ShaderResourceView> {
        const auto file = layers.resolve(relative);
        if (!file) {
            return {};
        }
        const auto bytes = assets::read_asset_bytes(*file);
        const auto decoded = assets::decode_image(
            bytes, file->filename().string(), assets::ImageUsage::color);
        const auto& mip = decoded.mips.front();
        D3D11_TEXTURE2D_DESC texture{};
        texture.Width = mip.width;
        texture.Height = mip.height;
        texture.ArraySize = texture.MipLevels = texture.SampleDesc.Count = 1;
        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        texture.Usage = D3D11_USAGE_IMMUTABLE;
        const D3D11_SUBRESOURCE_DATA data{mip.bytes.data(), mip.width * 4, 0};
        ComPtr<ID3D11Texture2D> image;
        require(device->CreateTexture2D(&texture, &data, &image),
                (std::string("Upload ") + label).c_str());
        ComPtr<ID3D11ShaderResourceView> view;
        require(device->CreateShaderResourceView(image.Get(), nullptr, &view),
                (std::string("Create ") + label + " view").c_str());
        return view;
    };
    gpu.housing = upload_scope("media/sniper-scope/reference.jpg", "scope housing");
    gpu.warden_housing = upload_scope("aim-ads/warden/overlay.png", "warden scope overlay");
    gpu.tour_housing = upload_scope("aim-ads/tour-de-force/overlay.png", "tourdeforce scope overlay");
    if (!gpu.housing && !gpu.warden_housing && !gpu.tour_housing) {
        return;
    }
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &gpu.sampler), "Create scope sampler");
    gpu.upload = upload_scope;
}

Crosshair::~Crosshair() = default;

void Crosshair::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                     unsigned width, unsigned height, const json& profile,
                     const CrosshairInput& input)
{
    if (!width || !height) {
        return;
    }
    // Read when the skin is first held, not on the first zoom.
    ID3D11ShaderResourceView* skin_housing = nullptr;
    if (impl_->upload && !input.scope_skin.empty()) {
        auto found = impl_->skin_housings.find(input.scope_skin);
        if (found == impl_->skin_housings.end()) {
            ComPtr<ID3D11ShaderResourceView> view;
            try {
                view = impl_->upload("aim-ads/scope/" + input.scope_skin + ".png", "skin scope overlay");
            } catch (const std::exception& error) {
                log(LogLevel::warning, "Scope picture of " + input.scope_skin + ": " + error.what());
            }
            found = impl_->skin_housings.emplace(input.scope_skin, std::move(view)).first;
        }
        skin_housing = found->second.Get();
    }
    // Upstream draws no crosshair hit marker: body and head feedback are the
    // separate hit-feedback pools plus the impact sprite (app/site/aim-audio/hit-feedback.mjs
    // and app/site/next/js/OkAdunfX.js:841 @ f74986c).
    auto rects = crosshair_rects(profile, input);
    const auto scope = std::clamp(input.scope, 0.f, 1.f);
    const float ring = input.shotgun && !input.ads && !profile.value("primaryOnShotguns", false)
        ? std::clamp(input.spread_px, 0.f, static_cast<float>(height)) : 0.f;
    if (rects.empty() && scope <= 0 && ring <= 0) {
        return;
    }
    auto& gpu = *impl_;
    Constants cb;
    cb.center = {static_cast<float>(width / 2) + std::round(input.offset_x * width),
                 static_cast<float>(height / 2) + std::round(input.offset_y * height)};
    ID3D11ShaderResourceView* const scope_srv = input.tour_scope ? gpu.tour_housing.Get()
        : !input.warden_scope ? gpu.housing.Get()
        : skin_housing ? skin_housing : gpu.warden_housing.Get();
    cb.stretch = std::clamp(input.stretch, .25f, 4.f);
    cb.scope = scope;
    cb.count = static_cast<unsigned>(rects.size());
    cb.textured = scope_srv ? 1 : 0;
    cb.scope_style = input.tour_scope ? 2 : input.warden_scope ? 1 : 0;
    cb.spread_radius = ring;
    if (scope > 0) {
        const auto sniper = profile.value("advancedOptions", false) ? profile : json::object();
        // port: app/site/next/js/Dc2Dm9E6.js:2 ($b) @f74986c
        cb.scope_dot = setting(sniper, "sniperDotThickness", 1, 4) * height * (6.f / 1080);
    }
    D3D11_RECT bounds{0, 0, static_cast<LONG>(width), static_cast<LONG>(height)};
    if (scope <= 0 && ring <= 0) {
        bounds = {static_cast<LONG>(width), static_cast<LONG>(height), 0, 0};
    }
    for (std::size_t i = 0; i < rects.size(); ++i) {
        cb.bounds[i] = rects[i].bounds;
        cb.colors[i] = rects[i].color;
        const auto& b = rects[i].bounds;
        bounds.left = std::min(bounds.left, static_cast<LONG>(std::floor(b[0] + cb.center[0])));
        bounds.top = std::min(bounds.top, static_cast<LONG>(std::floor(b[1] + cb.center[1])));
        bounds.right = std::max(bounds.right, static_cast<LONG>(std::ceil(b[2] + cb.center[0])));
        bounds.bottom = std::max(bounds.bottom, static_cast<LONG>(std::ceil(b[3] + cb.center[1])));
    }
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(gpu.blend.Get(), nullptr, UINT_MAX);
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetScissorRects(1, &bounds);
    context->RSSetState(gpu.raster.Get());
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(gpu.vs.Get(), nullptr, 0);
    context->PSSetShader(gpu.ps.Get(), nullptr, 0);
    context->UpdateSubresource(gpu.constants.Get(), 0, nullptr, &cb, 0, 0);
    context->PSSetConstantBuffers(0, 1, gpu.constants.GetAddressOf());
    context->PSSetShaderResources(0, 1, &scope_srv);
    context->PSSetSamplers(0, 1, gpu.sampler.GetAddressOf());
    context->Draw(3, 0);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->RSSetState(nullptr);
}

}
