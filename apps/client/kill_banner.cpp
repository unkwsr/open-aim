#include "kill_banner.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char shader[] = R"HLSL(
    cbuffer Banner : register(b0) {
        float4 rect;
        float4 tint;
        float opacity;
    };
    Texture2D sprite : register(t0);
    SamplerState spriteSampler : register(s0);

    float4 vs(uint id : SV_VertexID) : SV_Position {
        return float4(id == 2 ? 3 : -1, id == 1 ? -3 : 1, 0, 1);
    }

    float4 ps(float4 position : SV_Position) : SV_Target {
        float2 uv = (position.xy - rect.xy) / rect.zw;
        if (any(uv < 0) || any(uv > 1)) {
            discard;
        }
        float4 color = sprite.Sample(spriteSampler, uv);
        return float4(color.rgb * tint.rgb, color.a * tint.a * opacity);
    }
)HLSL";

void require(HRESULT result, const char* operation)
{
    if (FAILED(result)) {
        throw std::runtime_error(operation);
    }
}

ComPtr<ID3DBlob> compile(const char* entry, const char* profile)
{
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> error;
    const auto hr = D3DCompile(shader, sizeof(shader) - 1, "kill banner", nullptr, nullptr,
                               entry, profile, D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &error);
    if (FAILED(hr) && error) {
        throw std::runtime_error(static_cast<const char*>(error->GetBufferPointer()));
    }
    require(hr, "Compile kill banner shader");
    return code;
}

} // namespace

KillBanner::KillBanner(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), root_(root), layers_(av::FileLayers::upward(root))
{
    const auto fx_path = root / "data/render/hit-fx.json";
    std::error_code error;
    if (std::filesystem::is_regular_file(fx_path, error)) {
        const auto fx = av::read_json(fx_path);
        if (const auto it = fx.find("killBanner"); it != fx.end()) {
            const auto& banner = *it;
            directory_ = banner.value("directory", directory_);
            default_family_ = banner.value("defaultFamily", default_family_);
            pop_seconds_ = std::clamp(banner.value("popSeconds", pop_seconds_), .01, 5.);
            hold_seconds_ = std::clamp(banner.value("holdSeconds", hold_seconds_), 0., 10.);
            fade_seconds_ = std::clamp(banner.value("fadeSeconds", fade_seconds_), .01, 10.);
            scale_from_ = std::max(0.f, banner.value("scaleFrom", scale_from_));
            scale_overshoot_ = std::max(0.f, banner.value("scaleOvershoot", scale_overshoot_));
            scale_rest_ = std::max(0.f, banner.value("scaleRest", scale_rest_));
            height_fraction_ = std::clamp(banner.value("heightFraction", height_fraction_), .01f, 1.f);
            bottom_fraction_ = std::clamp(banner.value("bottomFraction", bottom_fraction_), 0.f, .9f);
            headshot_scale_ = std::clamp(banner.value("headshotScale", headshot_scale_), .01f, 2.f);
            headshot_offset_x_ = banner.value("headshotOffsetX", headshot_offset_x_);
            headshot_offset_y_ = banner.value("headshotOffsetY", headshot_offset_y_);
            max_live_ = std::max(1u, banner.value("maxLive", max_live_));
            if (const auto tint = banner.find("tint");
                tint != banner.end() && tint->is_array() && tint->size() >= 3) {
                tint_[0] = (*tint)[0].get<float>();
                tint_[1] = (*tint)[1].get<float>();
                tint_[2] = (*tint)[2].get<float>();
            }
        }
    }
    // registry.json names the banner family a skin family uses, e.g. Prelude to Chaos -> demonstone.
    const auto registry = root / "data/skins/registry.json";
    if (std::filesystem::is_regular_file(registry, error)) {
        const auto doc = av::read_json(registry);
        for (const auto& entry : doc.value("skins", nlohmann::json::array())) {
            const auto family = entry.value("family", std::string{});
            const auto banner = entry.value("killBanner", std::string{});
            if (!family.empty() && !banner.empty()) {
                skin_families_.emplace_back(family, banner);
            }
        }
    }

    const auto vs = compile("vs", "vs_5_0");
    const auto ps = compile("ps", "ps_5_0");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr,
                                       &vs_), "Create kill banner vertex shader");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr,
                                      &ps_), "Create kill banner pixel shader");
    const D3D11_BUFFER_DESC buffer{sizeof(Constants), D3D11_USAGE_DEFAULT,
                                   D3D11_BIND_CONSTANT_BUFFER};
    require(device->CreateBuffer(&buffer, nullptr, &constants_), "Create kill banner constants");
    D3D11_BLEND_DESC blend{};
    auto& target = blend.RenderTarget[0];
    target.BlendEnable = true;
    target.SrcBlend = target.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA;
    target.DestBlend = target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    target.BlendOp = target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    require(device->CreateBlendState(&blend, &blend_), "Create kill banner blending");
    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = raster.ScissorEnable = true;
    require(device->CreateRasterizerState(&raster, &raster_), "Create kill banner rasterizer");
    D3D11_SAMPLER_DESC sampler{};
    sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&sampler, &sampler_), "Create kill banner sampler");

    families_.push_back(Family{default_family_});
    load(families_.front());
    available_ = !families_.front().tiers.empty();
}

void KillBanner::add(const std::filesystem::path& file, Sprite& sprite)
{
    const auto resolved = layers_.resolve(file);
    if (!resolved) {
        return;
    }
    const auto bytes = av::assets::read_asset_bytes(*resolved);
    const auto decoded = av::assets::decode_image(bytes, resolved->filename().string(),
                                                  av::assets::ImageUsage::color);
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
    require(device_->CreateTexture2D(&texture, &data, &image), "Upload kill banner texture");
    require(device_->CreateShaderResourceView(image.Get(), nullptr, &sprite.view),
            "Create kill banner view");
    sprite.width = mip.width;
    sprite.height = mip.height;
}

void KillBanner::load(Family& family)
{
    if (family.loaded) {
        return;
    }
    family.loaded = true;
    const auto folder = std::filesystem::path(directory_).string() + "/" + family.id;
    for (unsigned tier = 1; tier <= 5; ++tier) {
        Sprite sprite;
        add(folder + "/kill" + std::to_string(tier) + ".png", sprite);
        if (!sprite.view && tier == 1) {
            add(folder + "/emblem.png", sprite);
        }
        if (!sprite.view) {
            break;
        }
        family.tiers.push_back(std::move(sprite));
    }
    add(folder + "/headshot.png", family.headshot);
}

unsigned KillBanner::family_for(std::string_view skin)
{
    auto id = default_family_;
    for (const auto& [family, banner] : skin_families_) {
        if (skin == family ||
            (skin.size() > family.size() && skin.starts_with(family) &&
             skin[family.size()] == '-')) {
            id = banner;
            break;
        }
    }
    for (unsigned index = 0; index < families_.size(); ++index) {
        if (families_[index].id == id) {
            return index;
        }
    }
    families_.push_back(Family{id});
    load(families_.back());
    if (families_.back().tiers.empty()) {
        // Unknown or unextracted family: fall back to the default icon set.
        return 0;
    }
    return static_cast<unsigned>(families_.size() - 1);
}

void KillBanner::draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                      unsigned width, unsigned height, std::span<const DrillKillEvent> kills,
                      double seconds, std::string_view skin)
{
    if (!available_ || !width || !height) {
        return;
    }
    if (!kills.empty()) {
        const auto family = family_for(skin);
        for (const auto& kill : kills) {
            if (active_.size() >= max_live_) {
                active_.erase(active_.begin());
            }
            active_.push_back({family, kill.tier, kill.headshot, seconds});
        }
    }
    const auto total = pop_seconds_ + hold_seconds_ + fade_seconds_;
    std::erase_if(active_, [&](const Entry& entry) {
        return seconds - entry.born >= total;
    });
    if (active_.empty()) {
        return;
    }
    for (const auto& entry : active_) {
        const auto& family = families_[entry.family];
        const auto index = std::min<std::size_t>(entry.tier ? entry.tier - 1 : 0,
                                                 family.tiers.size() - 1);
        const auto& sprite = family.tiers[index];
        if (!sprite.view || !sprite.width || !sprite.height) {
            continue;
        }
        const auto age = seconds - entry.born;
        const auto grow = std::clamp(age / pop_seconds_, 0., 1.);
        const auto settle = std::clamp((age - pop_seconds_) / pop_seconds_, 0., 1.);
        const auto scale = age < pop_seconds_
            ? std::lerp(scale_from_, scale_overshoot_, static_cast<float>(grow))
            : std::lerp(scale_overshoot_, scale_rest_, static_cast<float>(settle));
        const auto fade_start = pop_seconds_ + hold_seconds_;
        const float opacity = age < fade_start ? 1.f
            : static_cast<float>(1 - std::clamp((age - fade_start) / fade_seconds_, 0., 1.));
        const auto banner_height = height_fraction_ * height * scale;
        const auto banner_width = banner_height * sprite.width / sprite.height;
        const auto bottom = height * (1.f - bottom_fraction_);
        std::array<float, 4> rect{width * .5f - banner_width * .5f, bottom - banner_height,
                                  banner_width, banner_height};
        draw_sprite(context, target, width, height, sprite, rect, tint_, opacity);
        const auto& mark = family.headshot.view ? family.headshot
                                                 : families_.front().headshot;
        if (entry.headshot && mark.view) {
            const auto size = banner_height * headshot_scale_;
            const auto aspect = float(mark.width) / float(mark.height);
            // headshotOffsetY counts up from the banner bottom, so 1 sits at the emblem top.
            const auto anchor = bottom - banner_height * headshot_offset_y_;
            std::array<float, 4> badge{width * .5f - size * aspect * .5f +
                                           banner_height * headshot_offset_x_,
                                       anchor - size, size * aspect, size};
            draw_sprite(context, target, width, height, mark, badge, tint_, opacity);
        }
    }
}

void KillBanner::draw_sprite(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                             unsigned width, unsigned height, const Sprite& sprite,
                             std::array<float, 4> rect, std::array<float, 4> tint, float opacity)
{
    Constants constants{};
    constants.rect = rect;
    constants.tint = tint;
    constants.opacity = opacity;
    D3D11_RECT bounds{static_cast<LONG>(std::floor(rect[0])), static_cast<LONG>(std::floor(rect[1])),
                      static_cast<LONG>(std::ceil(rect[0] + rect[2])),
                      static_cast<LONG>(std::ceil(rect[1] + rect[3]))};
    bounds.left = std::max<LONG>(0, bounds.left);
    bounds.top = std::max<LONG>(0, bounds.top);
    bounds.right = std::min<LONG>(static_cast<LONG>(width), bounds.right);
    bounds.bottom = std::min<LONG>(static_cast<LONG>(height), bounds.bottom);
    if (bounds.right <= bounds.left || bounds.bottom <= bounds.top) {
        return;
    }
    context->OMSetRenderTargets(1, &target, nullptr);
    context->OMSetBlendState(blend_.Get(), nullptr, UINT_MAX);
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    context->RSSetViewports(1, &viewport);
    context->RSSetScissorRects(1, &bounds);
    context->RSSetState(raster_.Get());
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vs_.Get(), nullptr, 0);
    context->PSSetShader(ps_.Get(), nullptr, 0);
    context->UpdateSubresource(constants_.Get(), 0, nullptr, &constants, 0, 0);
    context->PSSetConstantBuffers(0, 1, constants_.GetAddressOf());
    context->PSSetShaderResources(0, 1, sprite.view.GetAddressOf());
    context->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    context->Draw(3, 0);
    ID3D11ShaderResourceView* none = nullptr;
    context->PSSetShaderResources(0, 1, &none);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->RSSetState(nullptr);
}

}
