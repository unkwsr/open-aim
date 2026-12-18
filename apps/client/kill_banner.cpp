#include "kill_banner.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/log.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#include <d3dcompiler.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char shader[] = R"HLSL(
    cbuffer Banner : register(b0) {
        float4 rect;
        float4 tint;
        float opacity;
        float rotation;
        int atlasCell;
    };
    Texture2D sprite : register(t0);
    SamplerState spriteSampler : register(s0);

    float4 vs(uint id : SV_VertexID) : SV_Position {
        return float4(id == 2 ? 3 : -1, id == 1 ? -3 : 1, 0, 1);
    }

    float4 ps(float4 position : SV_Position) : SV_Target {
        float2 center = rect.xy + rect.zw * 0.5;
        float2 d = position.xy - center;
        float cs = cos(rotation);
        float sn = sin(rotation);
        float2 local = float2(d.x * cs + d.y * sn, -d.x * sn + d.y * cs);
        float2 uv = local / rect.zw + 0.5;
        if (any(uv < 0) || any(uv > 1)) {
            discard;
        }
        if (atlasCell >= 0) uv = (float2(atlasCell % 14, atlasCell / 14) + clamp(uv,.003,.997)) / float2(14,20);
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

std::array<float, 4> rgba(const std::array<float, 3>& color, float alpha = 1.f)
{
    return {color[0], color[1], color[2], alpha};
}

} // namespace

KillBanner::KillBanner(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), layers_(av::FileLayers::upward(root))
{
    const auto fx_path = root / "data/render/hit-fx.json";
    std::error_code error;
    if (std::filesystem::is_regular_file(fx_path, error)) {
        const auto fx = av::read_json(fx_path);
        if (const auto it = fx.find("killBanner"); it != fx.end()) {
            const auto& banner = *it;
            directory_ = banner.value("directory", directory_);
            default_family_ = banner.value("defaultFamily", default_family_);
            height_fraction_ = std::clamp(banner.value("heightFraction", height_fraction_),
                                          .01f, 1.f);
            bottom_fraction_ = std::clamp(banner.value("bottomFraction", bottom_fraction_),
                                          0.f, .9f);
            max_live_ = std::max(1u, banner.value("maxLive", max_live_));
        }
    }
    // Material colors, layer tinting and widget animation timing.
    load_config(root);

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
            for (const auto& variant : entry.value("variants", nlohmann::json::array())) {
                const auto vid = variant.value("id", std::string{});
                const auto vbanner = variant.value("killBanner", std::string{});
                if (!vid.empty() && !vbanner.empty()) {
                    skin_variants_.emplace_back(vid, vbanner);
                }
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

void KillBanner::load_config(const std::filesystem::path& root)
{
    const auto path = root / "data/ui/killbanner.json";
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        return;
    }
    const auto doc = av::read_json(path);
    directory_ = doc.value("directory", directory_);
    default_family_ = doc.value("defaultFamily", default_family_);
    height_fraction_ = std::clamp(doc.value("heightFraction", height_fraction_), .01f, 1.f);
    bottom_fraction_ = std::clamp(doc.value("bottomFraction", bottom_fraction_), 0.f, .9f);
    max_live_ = std::max(1u, doc.value("maxLive", max_live_));

    if (const auto it = doc.find("layerOrder");
        it != doc.end() && it->is_array()) {
        std::vector<std::string> order;
        for (const auto& layer : *it) {
            if (layer.is_string()) {
                order.push_back(layer.get<std::string>());
            }
        }
        if (!order.empty()) {
            layer_order_ = std::move(order);
        }
    }

    if (const auto it = doc.find("layout"); it != doc.end() && it->is_object()) {
        const auto& layout = *it;
        frame_fraction_ = std::max(.01f, layout.value("frameFraction", frame_fraction_));
        ring_fraction_ = std::max(.01f, layout.value("ringFraction", ring_fraction_));
        emblem_width_fraction_ = std::max(.01f,
            layout.value("emblemWidthFraction", emblem_width_fraction_));
        emblem_height_fraction_ = std::max(.01f,
            layout.value("emblemHeightFraction", emblem_height_fraction_));
        pip_fraction_ = std::max(.01f, layout.value("pipFraction", pip_fraction_));
        pip_radius_fraction_ = std::max(0.f, layout.value("pipRadiusFraction", pip_radius_fraction_));
        headshot_scale_ = std::clamp(layout.value("headshotScale", headshot_scale_), .01f, 2.f);
        headshot_offset_x_ = layout.value("headshotOffsetX", headshot_offset_x_);
        headshot_offset_y_ = layout.value("headshotOffsetY", headshot_offset_y_);
        pip_count_ = std::clamp(layout.value("pipCount", pip_count_), 1u, 8u);
        pixel_scale_ = std::clamp(layout.value("pixelScale", pixel_scale_), .05f, 4.f);
        bottom_px_ = std::clamp(layout.value("bottomPx", bottom_px_), 0.f, 900.f);
    }

    if (const auto it = doc.find("timing"); it != doc.end() && it->is_object()) {
        const auto& timing = *it;
        intro_seconds_ = std::clamp(timing.value("introSeconds", intro_seconds_), .05, 10.);
        fade_start_ = std::clamp(timing.value("fadeStart", fade_start_), 0., intro_seconds_);
        fade_seconds_ = std::clamp(timing.value("fadeSeconds", fade_seconds_), .01, 5.);
        slide_start_ = std::clamp(timing.value("slideStart", slide_start_), 0., 2.);
        slide_seconds_ = std::clamp(timing.value("slideSeconds", slide_seconds_), .001, 2.);
        slide_offset_ = std::max(0.f, timing.value("slideOffset", slide_offset_));
        wheel_fade_start_ = std::clamp(timing.value("wheelFadeStart", wheel_fade_start_), 0., 2.);
        wheel_fade_seconds_ = std::clamp(timing.value("wheelFadeSeconds", wheel_fade_seconds_),
                                         .001, 2.);
        wheel_scale_from_ = std::max(0.f, timing.value("wheelScaleFrom", wheel_scale_from_));
        emblem_squash_seconds_ = std::clamp(
            timing.value("emblemSquashSeconds", emblem_squash_seconds_), .001, .5);
        emblem_squash_min_at_ = std::clamp(
            timing.value("emblemSquashMinAt", emblem_squash_min_at_), 0., emblem_squash_seconds_);
        emblem_squash_scale_ = std::max(0.f,
            timing.value("emblemSquashScale", emblem_squash_scale_));
        headshot_flicker_seconds_ = std::clamp(
            timing.value("headshotFlickerSeconds", headshot_flicker_seconds_), .01, 5.);
        headshot_scale_seconds_ = std::clamp(
            timing.value("headshotScaleSeconds", headshot_scale_seconds_), .001, 2.);
        headshot_scale_from_ = std::max(0.f,
            timing.value("headshotScaleFrom", headshot_scale_from_));
        if (const auto bounce = timing.find("badgeBounce");
            bounce != timing.end() && bounce->is_array()) {
            std::vector<float> values;
            for (const auto& value : *bounce) {
                if (value.is_number()) {
                    values.push_back(value.get<float>());
                }
            }
            if (values.size() >= 2) {
                badge_bounce_ = std::move(values);
            }
        }
        badge_bounce_interval_ = std::clamp(
            timing.value("badgeBounceInterval", badge_bounce_interval_), .01, 1.);
        flicker_interval_ = std::clamp(timing.value("flickerInterval", flicker_interval_), .01, 2.);
        flicker_seconds_ = std::clamp(timing.value("flickerSeconds", flicker_seconds_), .01, 5.);
    }

    if (const auto it = doc.find("families"); it != doc.end() && it->is_object()) {
        for (const auto& [id, value] : it->items()) {
            if (!value.is_object()) {
                continue;
            }
            Config config;
            config.headshot_offset_x = headshot_offset_x_;
            config.headshot_offset_y = headshot_offset_y_;
            if (const auto color = value.find("primaryColor");
                color != value.end() && color->is_array() && color->size() >= 3) {
                config.primary = {(*color)[0].get<float>(), (*color)[1].get<float>(),
                                  (*color)[2].get<float>()};
            }
            if (const auto layers = value.find("layers");
                layers != value.end() && layers->is_object()) {
                config.frame_primary = layers->value("frame", "primary") == "primary";
                config.ring_primary = layers->value("ring", "primary") == "primary";
                config.pip_primary = layers->value("pip", "texture") == "primary";
                config.emblem_primary = layers->value("emblem", "texture") == "primary";
            }
            config.headshot = value.value("headshot", config.headshot);
            config.has_ring = value.value("hasRing", config.has_ring);
            config.has_pip = value.value("hasPip", config.has_pip);
            config.pip_radius_fraction = value.value("pipRadiusFraction",
                                                     config.pip_radius_fraction);
            config.headshot_offset_x = value.value("headshotOffsetX", config.headshot_offset_x);
            config.headshot_offset_y = value.value("headshotOffsetY", config.headshot_offset_y);
            configs_[id] = config;
        }
    }

    if (const auto it = doc.find("skins"); it != doc.end() && it->is_object()) {
        for (const auto& [skin_id, banner] : it->items()) {
            if (banner.is_string() && !skin_id.empty()) {
                skin_variants_.emplace_back(skin_id, banner.get<std::string>());
            }
        }
    }
}

KillBanner::Config KillBanner::config_for(std::string_view id) const
{
    if (const auto it = configs_.find(std::string(id)); it != configs_.end()) {
        return it->second;
    }
    if (const auto it = configs_.find(default_family_); it != configs_.end()) {
        return it->second;
    }
    return {};
}

bool KillBanner::add(const std::filesystem::path& file, Sprite& sprite)
{
    const auto resolved = file.is_absolute() ? std::optional{file} : layers_.resolve(file);
    if (!resolved) {
        return false;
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
    return true;
}

bool KillBanner::add_first(const std::filesystem::path& first,
                           const std::filesystem::path& second, Sprite& sprite)
{
    return add(first, sprite) || add(second, sprite);
}

void KillBanner::load(Family& family)
{
    if (family.loaded) {
        return;
    }
    family.loaded = true;
    family.config = config_for(family.id);
    const auto folder = std::filesystem::path(directory_).string() + "/" + family.id;
    const auto fallback = std::filesystem::path(directory_).string() + "/" + default_family_;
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
    add_first(folder + "/frame.png", fallback + "/frame.png", family.frame);
    if (family.config.has_ring) {
        add_first(folder + "/ring.png", fallback + "/ring.png", family.ring);
    }
    if (family.config.has_pip) {
        add_first(folder + "/pip.png", fallback + "/pip.png", family.pip);
    }
    if (!add(std::filesystem::path(directory_).string() + "/" + family.config.headshot,
             family.headshot)) {
        add_first(folder + "/headshot.png", fallback + "/headshot.png", family.headshot);
    }
}

unsigned KillBanner::family_for(std::string_view skin)
{
    auto id = default_family_;
    bool matched = false;
    for (const auto& [variant, banner] : skin_variants_) {
        if (skin == variant) {
            id = banner;
            matched = true;
            break;
        }
    }
    if (!matched) {
        for (const auto& [family, banner] : skin_families_) {
            if (skin == family ||
                (skin.size() > family.size() && skin.starts_with(family) &&
                 skin[family.size()] == '-')) {
                id = banner;
                break;
            }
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
    const auto* custom = av::custom_skins::find(skin);
    // "n" means no HUD banner for this skin, including the default family.
    // Clear transient state so a previous banner cannot resume after switching back.
    if (custom && custom->has('n')) {
        active_.clear();
        tier23_ = 0;
        previous23_ = seconds;
        return;
    }
    const bool has_atlas = custom && custom->has('b');
    if (!has_atlas || seconds < previous23_) tier23_ = 0;
    previous23_ = seconds;
    if ((!has_atlas && !atlas_skin_.empty()) || (has_atlas && atlas_skin_ != skin)) {
        banner23_ = {};
        tier23_ = 0;
        atlas_skin_ = has_atlas ? std::string(skin) : std::string{};
        if (has_atlas) try {
            const auto b = av::read_json(custom->asset("effects/controller.json")).at("banner");
            atlas_seconds_ = b.at("seconds").get<std::array<double,2>>();
            atlas_intro_ = b.at("introFrames").get<std::array<int,2>>();
            atlas_fps_ = std::clamp(b.at("fps").get<int>(),1,120);
            atlas_fade_ = std::clamp(b.at("fadeFrames").get<int>(),1,55);
            if (atlas_intro_[0]<1 || atlas_intro_[1]<1 || atlas_intro_[0]>55 || atlas_intro_[1]>280 ||
                4*(atlas_intro_[0]+atlas_fade_)+atlas_intro_[1]+atlas_fade_>280)
                throw std::runtime_error("Invalid atlas frame count");
            add(custom->asset("ui/banner.png"), banner23_);
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Optional banner disabled: ") + e.what());
        }
    }
    if (has_atlas && banner23_.view && width && height) {
        for (const auto& kill : kills) {
            if (!kill.skin.empty() && kill.skin != skin) continue;
            tier23_ = kill.ordinal ? (kill.ordinal-1)%5+1 : std::clamp(kill.tier,1u,5u);
            born23_ = kill.seconds;
        }
        active_.clear();
        const double age = seconds-born23_;
        const bool ace = tier23_ == 5;
        const double end = atlas_seconds_[ace ? 1 : 0];
        if (tier23_ && age >= 0 && age < end) {
            const int intro = atlas_intro_[ace ? 1 : 0];
            const auto fade_at = end-double(atlas_fade_)/atlas_fps_;
            const int frame = age < fade_at ? std::min(int(age*atlas_fps_),intro-1) :
                              intro+std::clamp(int((age-fade_at)*atlas_fps_),0,atlas_fade_-1);
            const float sx = height*(336.f/1080.f), sy = height*(240.f/1080.f);
            draw_sprite(context,target,width,height,banner23_,
                        {(width-sx)*.5f,.8f*height-.5f*sy,sx,sy},{1,1,1,1},1.f,0.f,
                        int(tier23_-1)*(atlas_intro_[0]+atlas_fade_)+frame);
        }
        return;
    }
    if (!available_ || !width || !height) {
        return;
    }
    // The clock is the drill's tick time, which restarts at 0 with every new drill. A banner
    // born on the old clock would get a negative age: the headshot badge's 2x-to-1x intro then
    // scales without bound (a frozen, screen-filling red skull) and the banner never expires.
    std::erase_if(active_, [&](const Entry& entry) { return entry.born > seconds; });
    if (!kills.empty()) {
        for (const auto& kill : kills) {
            if (!kill.skin.empty()) {
                const auto* source = av::custom_skins::find(kill.skin);
                if (source && source->has('n')) continue;
            }
            const auto family = family_for(kill.skin.empty() ? skin : std::string_view(kill.skin));
            if (active_.size() >= max_live_) {
                active_.erase(active_.begin());
            }
            active_.push_back({family, kill.tier, kill.headshot, seconds});
        }
    }
    std::erase_if(active_, [&](const Entry& entry) {
        return seconds - entry.born >= intro_seconds_;
    });
    if (active_.empty()) {
        return;
    }
    const auto white = std::array<float, 4>{1, 1, 1, 1};
    for (const auto& entry : active_) {
        const auto& family = families_[entry.family];
        const auto& config = family.config;
        const auto index = std::min<std::size_t>(entry.tier ? entry.tier - 1 : 0,
                                                 family.tiers.size() - 1);
        const auto& sprite = family.tiers[index];
        if (!sprite.view || !sprite.width || !sprite.height) {
            continue;
        }
        const auto age = seconds - entry.born;
        const float opacity = age < fade_start_ ? 1.f
            : static_cast<float>(1 - std::clamp((age - fade_start_) / fade_seconds_, 0., 1.));

        float slide = static_cast<float>(slide_offset_);
        if (age >= slide_start_ + slide_seconds_) {
            slide = 0.f;
        } else if (age > slide_start_) {
            slide *= static_cast<float>(1 - (age - slide_start_) / slide_seconds_);
        }

        float wheel_scale = 1.f;
        float wheel_opacity = 1.f;
        if (age < wheel_fade_start_) {
            wheel_scale = wheel_scale_from_;
            wheel_opacity = 0.f;
        } else if (age < wheel_fade_start_ + wheel_fade_seconds_) {
            const auto t = static_cast<float>((age - wheel_fade_start_) / wheel_fade_seconds_);
            wheel_scale = std::lerp(wheel_scale_from_, 1.f, t);
            wheel_opacity = t;
        }

        float emblem_scale = 1.f;
        if (age < emblem_squash_seconds_) {
            if (age < emblem_squash_min_at_) {
                emblem_scale = std::lerp(1.f, emblem_squash_scale_,
                    static_cast<float>(age / emblem_squash_min_at_));
            } else {
                emblem_scale = std::lerp(emblem_squash_scale_, 1.f,
                    static_cast<float>((age - emblem_squash_min_at_) /
                        (emblem_squash_seconds_ - emblem_squash_min_at_)));
            }
        }
        // HeadshotFlicker also bounces the badge: 1.155, 1, 1.106, 1, 1.076, 1, 1.049, 1.
        if (entry.headshot && badge_bounce_.size() >= 2 &&
            age < badge_bounce_interval_ * static_cast<double>(badge_bounce_.size() - 1)) {
            const auto position = age / badge_bounce_interval_;
            const auto index = std::min<std::size_t>(static_cast<std::size_t>(position),
                                                     badge_bounce_.size() - 2);
            const auto t = static_cast<float>(position - static_cast<double>(index));
            emblem_scale *= std::lerp(badge_bounce_[index], badge_bounce_[index + 1], t);
        }

        // Scaled with the window height like the ability bar (1080p reference), and lifted
        // bottom_px_ above the bottom edge so it clears the abilities row.
        const auto hscale = static_cast<float>(height) / 1080.f;
        const auto px = pixel_scale_ * hscale;
        // Reference box: the default frame's 256 px height (pip radius, headshot offsets).
        const auto base = 256.f * px;
        const auto bottom = static_cast<float>(height) - bottom_px_ * hscale - slide * hscale;
        const auto center_x = width * .5f;
        const auto center_y = bottom - base * .5f;

        const auto draw_centered = [&](const Sprite& layer, float layer_width,
                                       float layer_height, std::array<float, 4> tint,
                                       float layer_opacity) {
            if (!layer.view || !layer.width || !layer.height) {
                return;
            }
            const std::array<float, 4> rect{center_x - layer_width * .5f,
                                            center_y - layer_height * .5f,
                                            layer_width, layer_height};
            draw_sprite(context, target, width, height, layer, rect, tint,
                        layer_opacity);
        };

        // Native size of a layer, so a 240 px Yokai frame and a 184 px Yokai emblem keep
        // their real size instead of being squeezed into the default banner's proportions.
        const auto native_w = [&](const Sprite& layer) { return layer.width * px; };
        const auto native_h = [&](const Sprite& layer) { return layer.height * px; };

        // UMG overlay order: FrameBG, KillWheel (RingBG plus pips), then the emblem badge.
        const auto frame_width = native_w(family.frame);
        const auto frame_height = native_h(family.frame);
        const auto ring_width = native_w(family.ring) * wheel_scale;
        const auto ring_height = native_h(family.ring) * wheel_scale;
        const auto pip_width = native_w(family.pip) * wheel_scale;
        const auto pip_height = native_h(family.pip) * wheel_scale;
        const auto pip_radius = base * config.pip_radius_fraction * wheel_scale;
        const auto pips = std::clamp(entry.tier, 1u, pip_count_);
        const auto emblem_width = native_w(sprite) * emblem_scale;
        const auto emblem_height = native_h(sprite) * emblem_scale;

        const auto aspect = [](const Sprite& layer, float fallback_ratio) {
            return (layer.width && layer.height)
                ? static_cast<float>(layer.width) / static_cast<float>(layer.height)
                : fallback_ratio;
        };

        const auto& mark = family.headshot.view ? family.headshot
                                                 : families_.front().headshot;
        float headshot_anim = 1.f;
        if (entry.headshot && age < headshot_scale_seconds_) {
            headshot_anim = std::lerp(headshot_scale_from_, 1.f,
                static_cast<float>(std::clamp(age / headshot_scale_seconds_, 0., 1.)));
        }
        std::array<float, 4> skull_tint = white;
        std::array<float, 4> emblem_tint = config.emblem_primary ? rgba(config.primary) : white;
        if (entry.headshot && age < flicker_seconds_) {
            const auto blink = static_cast<int>(age / flicker_interval_) % 2;
            skull_tint = blink ? std::array<float, 4>{1, 0, 0, 1} : white;
            emblem_tint = blink ? white : std::array<float, 4>{1, 0, 0, 1};
        }
        const auto mark_height = base * headshot_scale_ * headshot_anim;
        const auto mark_width = mark_height * aspect(mark, 1.f);
        // headshotOffsetY counts up from the banner bottom, so 1 sits at the emblem top.
        const auto mark_anchor = bottom - base * config.headshot_offset_y;

        for (const auto& layer : layer_order_) {
            if (layer == "frame") {
                draw_centered(family.frame, frame_width, frame_height,
                              config.frame_primary ? rgba(config.primary) : white, opacity);
            } else if (layer == "ring" && config.has_ring) {
                draw_centered(family.ring, ring_width, ring_height,
                              config.ring_primary ? rgba(config.primary) : white,
                              opacity * wheel_opacity);
            } else if (layer == "pips" && config.has_pip && family.pip.view) {
                for (unsigned i = 0; i < pips; ++i) {
                    const auto angle = -std::numbers::pi_v<float> * .5f +
                        static_cast<float>(i) * 2.f * std::numbers::pi_v<float> / pip_count_;
                    const std::array<float, 4> rect{
                        center_x + std::cos(angle) * pip_radius - pip_width * .5f,
                        center_y + std::sin(angle) * pip_radius - pip_height * .5f,
                        pip_width, pip_height};
                    draw_sprite(context, target, width, height, family.pip, rect,
                                config.pip_primary ? rgba(config.primary) : white,
                                opacity * wheel_opacity,
                                angle + std::numbers::pi_v<float> * .5f);
                }
            } else if (layer == "emblem") {
                draw_centered(sprite, emblem_width, emblem_height, emblem_tint, opacity);
            } else if (layer == "headshot" && entry.headshot && mark.view && mark.width &&
                       mark.height) {
                std::array<float, 4> badge{center_x - mark_width * .5f +
                                               base * config.headshot_offset_x,
                                           mark_anchor - mark_height, mark_width, mark_height};
                draw_sprite(context, target, width, height, mark, badge, skull_tint, opacity);
            }
        }
    }
}

void KillBanner::draw_sprite(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                             unsigned width, unsigned height, const Sprite& sprite,
                             std::array<float, 4> rect, std::array<float, 4> tint, float opacity,
                             float rotation, int cell)
{
    Constants constants{};
    constants.rect = rect;
    constants.tint = tint;
    constants.opacity = opacity;
    constants.rotation = rotation;
    constants.atlas_cell = cell;
    const float cx = rect[0] + rect[2] * .5f;
    const float cy = rect[1] + rect[3] * .5f;
    const float hw = std::abs(rect[2] * .5f * std::cos(rotation)) +
        std::abs(rect[3] * .5f * std::sin(rotation));
    const float hh = std::abs(rect[2] * .5f * std::sin(rotation)) +
        std::abs(rect[3] * .5f * std::cos(rotation));
    D3D11_RECT bounds{static_cast<LONG>(std::floor(cx - hw)),
                      static_cast<LONG>(std::floor(cy - hh)),
                      static_cast<LONG>(std::ceil(cx + hw)),
                      static_cast<LONG>(std::ceil(cy + hh))};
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

} // namespace aimval
