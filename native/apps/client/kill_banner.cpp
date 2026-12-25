#include "kill_banner.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/skin_levels.hpp"
#include "av/core/kill_stage.hpp"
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
        float dissolve;
        float4 maskRect;
    };
    Texture2D sprite : register(t0);
    Texture2D mask : register(t1);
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
        if (atlasCell == -2) uv.x = 1 - uv.x; // mirrored
        if (atlasCell >= 0) uv = (float2(atlasCell % 14, atlasCell / 14) + clamp(uv,.003,.997)) / float2(14,20);
        float4 color = sprite.Sample(spriteSampler, uv);
        float alpha = color.a * tint.a * opacity;
        // AnimatedMaterialWidget dissolve: the mask (over the widget's box) reveals its dark
        // texels first as the progress goes 0 -> 1.
        if (dissolve < 1) {
            float2 muv = saturate((position.xy - maskRect.xy) / max(maskRect.zw, 1));
            float m = mask.Sample(spriteSampler, muv).r;
            alpha *= saturate((dissolve * 1.1 - m) / 0.1);
        }
        // The soft shadow (-3): on a dark ground its falloff has only a few 8 bit steps, which showed as rings.
        // Up to one step of noise on the blended color (hence the division by alpha) hides their edges.
        if (atlasCell == -3 && alpha > 0) {
            float noise = frac(52.9829189 * frac(dot(floor(position.xy), float2(0.06711056, 0.00583715))));
            return float4(color.rgb * tint.rgb + noise * saturate(alpha * 25) / (255 * alpha), alpha);
        }
        return float4(color.rgb * tint.rgb, alpha);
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
    : device_(device), layers_(av::FileLayers::upward(root)), data_root_(root / "data")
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
    // The widget data and killbanner-game.json go with the game's painted pictures. headshot_x.png comes with those; without
    // it the pictures are the older ones, which killbanner.json tints and places.
    const bool painted = layers_.resolve(std::filesystem::path(directory_) / default_family_ / "headshot_x.png").has_value();
    // Material colors, layer tinting and widget animation timing.
    load_config(root, painted);
    // VALORANT's widget trees, keyframes and KillBannerData; legacy recreation without them.
    if (painted) load_umg(root);

    // registry.json names the banner family a skin family uses, e.g. Prelude to Chaos -> demonstone.
    const auto registry = root / "data/skins/registry.json";
    if (std::filesystem::is_regular_file(registry, error)) {
        kill_banner_looks::add_registry(table_, av::read_json(registry));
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

void KillBanner::load_config(const std::filesystem::path& root, bool painted)
{
    std::error_code error;
    auto path = root / "data/ui/killbanner-game.json";
    if (!painted || !std::filesystem::is_regular_file(path, error)) {
        path = root / "data/ui/killbanner.json";
    }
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
    wings_in_order_ =
        std::find(layer_order_.begin(), layer_order_.end(), "wings") != layer_order_.end();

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
            if (const auto wings = value.find("wings"); wings != value.end() && wings->is_string()) {
                config.wings = wings->get<std::string>();
            }
            if (const auto hs = value.find("headshotEmblem");
                hs != value.end() && hs->is_string()) {
                config.headshot_emblem = hs->get<std::string>();
            }
            if (const auto skull = value.find("headshotSkull");
                skull != value.end() && skull->is_boolean()) {
                config.headshot_skull = skull->get<bool>();
            }
            configs_[id] = config;
        }
    }

    kill_banner_looks::add_skins(table_, doc);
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

void KillBanner::load_wings(Family& family)
{
    family.wings.reset();
    family.wing_sprites.clear();
    const auto& relative = family.config.wings;
    if (relative.empty()) {
        return;
    }
    // "ui/killbanner-wings/yokai.json" under data/ (data/overrides first, like the textures).
    const std::filesystem::path path(relative);
    std::optional<std::filesystem::path> file;
    std::error_code error;
    if (!path.has_root_path() && *path.lexically_normal().begin() != "..") {
        file = layers_.resolve(path);
        if (!file && std::filesystem::is_regular_file(data_root_ / path, error)) {
            file = data_root_ / path;
        }
    }
    if (!file) {
        av::log(av::LogLevel::warning, "Kill banner " + family.id + ": wings " + relative +
                                           " not found under data/, drawing no wings");
        return;
    }
    try {
        family.wings = kill_banner_wings::parse(av::read_json(*file));
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning, "Kill banner " + family.id + ": wings " + relative +
                                           " unreadable: " + e.what());
        family.wings.reset();
    }
    if (!family.wings) {
        av::log(av::LogLevel::warning, "Kill banner " + family.id + ": wings " + relative +
                                           " has no usable tier, drawing no wings");
        return;
    }
    const auto folder = std::filesystem::path(directory_).string() + "/";
    std::size_t missing = 0;
    for (const auto& tier : family.wings->tiers) {
        for (const auto& layer : tier.layers) {
            if (family.wing_sprites.contains(layer.file)) {
                continue;
            }
            Sprite sprite;
            try {
                add(folder + layer.file, sprite);
            } catch (const std::exception& e) {
                av::log(av::LogLevel::warning, "Kill banner " + family.id + ": wing " +
                                                   layer.file + " failed to load: " + e.what());
                sprite = {};
            }
            if (!sprite.view) {
                ++missing;
            }
            family.wing_sprites.emplace(layer.file, std::move(sprite));
        }
    }
    if (missing) {
        av::log(av::LogLevel::warning, "Kill banner " + family.id + ": " +
                                           std::to_string(missing) + " of " +
                                           std::to_string(family.wing_sprites.size()) +
                                           " wing textures missing in " + directory_ +
                                           ", those layers are skipped");
    }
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
    for (unsigned tier = 1; tier <= std::max(5u, table_.looks(family.id)); ++tier) {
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
    load_wings(family);
    if (!family.config.headshot_emblem.empty()) {
        bool loaded = false;
        try {
            loaded = add(std::filesystem::path(directory_).string() + "/" +
                             family.config.headshot_emblem,
                         family.headshot_emblem);
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning, std::string("Kill banner headshot emblem failed: ") +
                                               e.what());
        }
        if (!loaded || !family.headshot_emblem.view) {
            family.headshot_emblem = {};
            av::log(av::LogLevel::warning, "Kill banner " + family.id + ": headshotEmblem " +
                                               family.config.headshot_emblem +
                                               " missing, using the normal emblem");
        }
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
    if (umg_) {
        load_effects(family);
    }
}

unsigned KillBanner::family_for(std::string_view skin)
{
    const auto id = table_.family(skin);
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
        banner_ = {};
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
            tier23_ = kill.ordinal ? av::kill_stage(kill.ordinal) : std::clamp(kill.tier,1u,5u);
            born23_ = kill.seconds;
        }
        active_.clear();
        banner_ = {};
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
    // Load the equipped skin's art before its first kill, so that kill cannot hitch.
    if (warm_skin_ != skin) {
        warm_skin_ = skin;
        static_cast<void>(family_for(skin));
    }
    // The clock is the drill's tick time, which restarts at 0 with every new drill. A banner
    // born on the old clock would get a negative age: the headshot badge's 2x-to-1x intro then
    // scales without bound (a frozen, screen-filling red skull) and the banner never expires.
    std::erase_if(active_, [&](const Entry& entry) { return entry.born > seconds; });
    // The drill clock restarts with every drill: a banner from the old clock is dropped.
    if (banner_.active && banner_.trigger > seconds) {
        banner_ = {};
    }
    for (const auto& kill : kills) {
        if (!kill.skin.empty()) {
            const auto* source = av::custom_skins::find(kill.skin);
            if (source && source->has('n')) continue;
        }
        const auto family = family_for(kill.skin.empty() ? skin : std::string_view(kill.skin));
        // kill-stage-sync-v1: the same look as the kill sound counts (av::kill_look).
        const auto looks = table_.looks(families_[family].id);
        const auto stage = kill.ordinal ? av::kill_look(kill.ordinal, looks)
                                        : std::clamp(kill.tier, 1u, looks);
        av::log(av::LogLevel::info,
                "Kill banner: kill " + std::to_string(kill.ordinal) + " stage " +
                    std::to_string(stage) + (kill.headshot ? " headshot" : " body") +
                    " family " + families_[family].id);
        if (umg_) {
            // One live widget: a kill while it is up re-triggers it (VALORANT's flow between
            // kills); another family starts a fresh banner.
            if (banner_family_ != family) {
                banner_.active = false;
            }
            banner_family_ = family;
            kill_banner_umg::trigger(*umg_, banner_, stage, kill.headshot, seconds);
            continue;
        }
        if (active_.size() >= max_live_) {
            active_.erase(active_.begin());
        }
        active_.push_back({family, stage, kill.headshot, seconds});
    }
    if (umg_) {
        draw_umg(context, target, width, height, seconds);
    } else {
        draw_legacy(context, target, width, height, seconds);
    }
}

void KillBanner::draw_legacy(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                             unsigned width, unsigned height, double seconds)
{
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
        // Headshot emblem swap (Sea of Stars), else the tier art.
        const bool headshot_swap = entry.headshot && family.headshot_emblem.view;
        const Sprite* emblem = headshot_swap ? &family.headshot_emblem : &sprite;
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
                                       float layer_opacity, float dx = 0.f, float dy = 0.f) {
            if (!layer.view || !layer.width || !layer.height) {
                return;
            }
            const std::array<float, 4> rect{center_x + dx - layer_width * .5f,
                                            center_y + dy - layer_height * .5f,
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
        const auto emblem_width = native_w(*emblem) * emblem_scale;
        const auto emblem_height = native_h(*emblem) * emblem_scale;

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

        // Yokai wings: the stage's widget layers placed in frame units around the banner
        // center (frame.png height = 1), intro from the kill, outro backwards at the end.
        const auto draw_wings = [&] {
            if (!family.wings) {
                return;
            }
            const auto* tier = kill_banner_wings::tier_for_look(*family.wings, entry.tier);
            if (!tier) {
                return;
            }
            const auto frame_px = family.frame.view ? native_h(family.frame) : base;
            const auto time = kill_banner_wings::timeline(*tier, age, intro_seconds_);
            for (const auto& placed : kill_banner_wings::place(*family.wings, *tier, time)) {
                const auto found = family.wing_sprites.find(tier->layers[placed.layer].file);
                if (found == family.wing_sprites.end() || !found->second.view) {
                    continue;
                }
                const auto w = placed.width * frame_px;
                const auto h = placed.height * frame_px;
                const std::array<float, 4> rect{center_x + placed.center_x * frame_px - w * .5f,
                                                center_y + placed.center_y * frame_px - h * .5f,
                                                w, h};
                draw_sprite(context, target, width, height, found->second, rect,
                            {placed.color[0], placed.color[1], placed.color[2], 1.f},
                            opacity * placed.color[3], placed.rotation);
            }
        };
        const bool skull = !headshot_swap || config.headshot_skull;
        if (entry.headshot && skull && !mark.view && !warned_headshot_) {
            warned_headshot_ = true;
            av::log(av::LogLevel::warning, "Kill banner " + family.id + ": no headshot badge (" +
                                               directory_ + "/" + config.headshot +
                                               " missing), headshots only flicker the emblem");
        }

        for (const auto& layer : layer_order_) {
            if (layer == "wings") {
                draw_wings();
            } else if (layer == "frame") {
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
                if (!wings_in_order_) {
                    draw_wings();
                }
                draw_centered(*emblem, emblem_width, emblem_height, emblem_tint, opacity);
            } else if (layer == "headshot" && entry.headshot && skull && mark.view &&
                       mark.width && mark.height) {
                std::array<float, 4> badge{center_x - mark_width * .5f +
                                               base * config.headshot_offset_x,
                                           mark_anchor - mark_height, mark_width, mark_height};
                draw_sprite(context, target, width, height, mark, badge, skull_tint, opacity);
            }
        }
    }
}

bool KillBanner::add_any(const std::vector<std::filesystem::path>& candidates, Sprite& sprite)
{
    for (const auto& file : candidates) {
        if (file.empty()) {
            continue;
        }
        try {
            if (add(file, sprite) && sprite.view) {
                return true;
            }
        } catch (const std::exception& e) {
            av::log(av::LogLevel::warning,
                    "Kill banner: " + file.generic_string() + " failed to load: " + e.what());
        }
        sprite = {};
    }
    return false;
}

void KillBanner::load_umg(const std::filesystem::path& root)
{
    const auto path = root / "data/ui/killbanner-umg.json";
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        av::log(av::LogLevel::warning, "Kill banner: data/ui/killbanner-umg.json missing, "
                                       "drawing the legacy recreation");
        return;
    }
    try {
        umg_ = kill_banner_umg::parse(av::read_json(path));
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning,
                std::string("Kill banner: killbanner-umg.json unreadable: ") + e.what());
        umg_.reset();
    }
    if (!umg_) {
        av::log(av::LogLevel::warning, "Kill banner: killbanner-umg.json has no IntroAnimation, "
                                       "drawing the legacy recreation");
        return;
    }
    const auto families = root / "data/ui/killbanner-families.json";
    try {
        if (std::filesystem::is_regular_file(families, error)) {
            table_.game = av::read_json(families);
        }
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning,
                std::string("Kill banner: killbanner-families.json unreadable: ") + e.what());
        table_.game = nlohmann::json{};
    }
    if (!table_.game.is_object()) {
        av::log(av::LogLevel::warning, "Kill banner: no KillBannerData (killbanner-families.json), "
                                       "colours and radii come from killbanner.json");
    }
    // Shared art: the wheel ring's top-down dissolve ramp and the shadow vignette.
    const auto dir = std::filesystem::path(directory_).string() + "/";
    const auto shared = [&](const char* fixed, const std::string& asset) {
        return std::vector<std::filesystem::path>{
            dir + default_family_ + "/" + fixed, dir + default_family_ + "/" + asset + ".png",
            dir + "common/" + asset + ".png"};
    };
    if (!add_any(shared("ring_dissolve.png", umg_->ring_dissolve), ring_dissolve_)) {
        av::log(av::LogLevel::info, "Kill banner: no ring dissolve (" + umg_->ring_dissolve +
                                        ") in " + directory_ + ", the ring fades in without it");
    }
    if (!add_any(shared("shadow.png", umg_->shadow), shadow_)) {
        av::log(av::LogLevel::info, "Kill banner: no shadow (" + umg_->shadow + ") in " +
                                        directory_ + ", drawing none");
    }
    // Flame and spark flipbooks. Missing frames only cost their effect.
    const auto effects = root / "data/ui/killbanner-fx.json";
    try {
        if (std::filesystem::is_regular_file(effects, error)) {
            fx_ = kill_banner_fx::parse(av::read_json(effects));
        }
    } catch (const std::exception& e) {
        av::log(av::LogLevel::warning,
                std::string("Kill banner: killbanner-fx.json unreadable: ") + e.what());
    }
    for (const auto* name : {"HeroFlame", "XSparks", "LargeSparks"}) {
        load_book(name);
    }
    av::log(av::LogLevel::info, "Kill banner: drawing VALORANT's KillBanner widget data (" +
                                    std::to_string(table_.game.is_object()
                                                       ? table_.game.size() : 0) +
                                    " KillBannerData families)");
}

void KillBanner::load_book(const std::string& name)
{
    const auto book = fx_.books.find(name);
    if (book == fx_.books.end()) {
        return;
    }
    unsigned absent = 0;
    for (const auto& [tick, texture] : book->second.frames) {
        if (!texture.empty() && !fx_sprites_.contains(texture)) {
            Sprite sprite;
            absent += !add_any({std::filesystem::path(directory_) / texture}, sprite);
            fx_sprites_.emplace(texture, std::move(sprite));
        }
    }
    if (absent) {
        av::log(av::LogLevel::info, "Kill banner: " + std::to_string(absent) + " frames of " +
                                        name + " missing in " + directory_);
    }
}

void KillBanner::load_effects(Family& family)
{
    namespace kb = kill_banner_umg;
    const auto& config = family.config;
    auto game = kb::family_from(table_.game, family.id);
    if (!game) {
        // Older families without game data: killbanner.json's fractions of the 256 px design.
        kb::Family fallback;
        fallback.primary = config.primary;
        fallback.slice_radius = config.pip_radius_fraction * 2.f * 256.f;
        const float mark = umg_->mark_box * umg_->mark_scale;
        fallback.headshot_offset = {config.headshot_offset_x * 256.f,
                                    128.f - mark * .5f - config.headshot_offset_y * 256.f};
        game = fallback;
        av::log(av::LogLevel::info, "Kill banner " + family.id +
                                        ": no KillBannerData, using killbanner.json values");
    }
    game->has_ring = config.has_ring;
    family.game = *game;
    const nlohmann::json* entry = nullptr;
    if (table_.game.is_object()) {
        for (const auto& [key, value] : table_.game.items()) {
            if (kb::normalized(key) == kb::normalized(family.id)) {
                entry = &value;
                break;
            }
        }
    }
    family.fx_tiers = kill_banner_fx::tier_books(fx_, entry);
    for (const auto& name : family.fx_tiers) {
        load_book(name);
    }

    const auto dir = std::filesystem::path(directory_).string() + "/";
    const auto own = dir + family.id + "/";
    const auto base = dir + default_family_ + "/";
    const auto named = [](const std::string& folder, const std::string& asset) {
        return asset.empty() ? std::filesystem::path{}
                             : std::filesystem::path(folder + kb::asset_name(asset) + ".png");
    };
    std::string missing;
    const auto note = [&](const char* what) {
        missing += missing.empty() ? what : std::string(", ") + what;
    };
    if (!add_any({own + "pip_glow.png", named(own, game->pip_glow)}, family.pip_glow)) {
        note("pip glow");
    }
    if (!add_any({own + "frame_dissolve.png", named(own, game->frame_dissolve),
                  base + "frame_dissolve.png", named(base, umg_->frame_dissolve)},
                 family.frame_dissolve)) {
        note("frame dissolve");
    }
    if (!add_any({own + "emblem_dissolve.png", named(own, game->emblem_dissolve),
                  base + "emblem_dissolve.png", named(base, umg_->emblem_dissolve)},
                 family.emblem_dissolve)) {
        note("emblem dissolve");
    }
    if (!missing.empty()) {
        av::log(av::LogLevel::info, "Kill banner " + family.id + ": no " + missing + " art in " +
                                        directory_ + ", those effects are skipped");
    }
}

void KillBanner::draw_fx(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                         unsigned width, unsigned height, const Family& family, double seconds,
                         float cx, float cy, float px, float opacity)
{
    for (const auto& layer :
         kill_banner_fx::evaluate(fx_, *umg_, banner_, family.fx_tiers, seconds)) {
        const auto found = fx_sprites_.find(layer.texture);
        if (found == fx_sprites_.end() || !found->second.view) {
            continue;
        }
        const float w = layer.width * px;
        const float h = layer.height * px;
        const std::array<float, 4> rect{cx + layer.x * px - w * .5f, cy + layer.y * px - h * .5f,
                                        w, h};
        draw_sprite(context, target, width, height, found->second, rect,
                    rgba(family.game.primary), opacity,
                    layer.angle * std::numbers::pi_v<float> / 180.f, layer.mirrored ? -2 : -1);
    }
}

void KillBanner::draw_umg(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                          unsigned width, unsigned height, double seconds)
{
    namespace kb = kill_banner_umg;
    const auto& spec = *umg_;
    if (!kb::alive(spec, banner_, seconds)) {
        banner_.active = false;
        return;
    }
    if (banner_family_ >= families_.size()) {
        banner_ = {};
        return;
    }
    const auto& family = families_[banner_family_];
    const auto& config = family.config;
    const auto pose = kb::evaluate(spec, banner_, family.game, seconds);
    if (!pose.visible || family.tiers.empty()) {
        return;
    }
    // Design pixels to screen: BannerHolder scale times the 1080p HUD scale, centred on the
    // BannerScaleBox anchor (50% x, 80% y), GlobalHolder translation on top.
    const float px = spec.holder_scale * static_cast<float>(height) / 1080.f;
    const float anchor_x = static_cast<float>(width) * spec.anchor_x;
    const float anchor_y = static_cast<float>(height) * spec.anchor_y;
    const float cx = anchor_x + pose.x * px;
    const float cy = anchor_y + pose.y * px;
    const float opacity = pose.opacity;
    const auto white = std::array<float, 4>{1, 1, 1, 1};
    const auto box = [](float x, float y, float w, float h) {
        return std::array<float, 4>{x - w * .5f, y - h * .5f, w, h};
    };

    // Shadow (UI_Hud_Killbanner_VignetteFlat), behind everything.
    if (shadow_.view) {
        const float size = spec.shadow_size * px;
        draw_sprite(context, target, width, height, shadow_, box(cx, cy, size, size), white,
                    opacity * pose.shadow_opacity, 0.f, -3);
    }

    draw_fx(context, target, width, height, family, seconds, cx, cy, px, opacity);

    // FrameMaterial: native size, untinted, dissolving in once per shown banner.
    if (family.frame.view) {
        const auto rect = box(cx, cy, family.frame.width * px, family.frame.height * px);
        const Mask dissolve{&family.frame_dissolve, pose.frame_dissolve, rect};
        draw_sprite(context, target, width, height, family.frame, rect, white, opacity, 0.f, -1,
                    &dissolve);
    }

    // KillBanner_Wheel: ring (untinted, top-down dissolve) then the pips in the SpinHolder.
    const float wheel_opacity = opacity * pose.wheel_opacity;
    if (config.has_ring && family.ring.view) {
        const auto rect = box(cx, cy, family.ring.width * px * pose.wheel_scale_x,
                              family.ring.height * px * pose.wheel_scale_y);
        const Mask dissolve{&ring_dissolve_, pose.ring_dissolve, rect};
        draw_sprite(context, target, width, height, family.ring, rect, white, wheel_opacity, 0.f,
                    -1, &dissolve);
    }
    if (config.has_pip && family.pip.view) {
        const std::array<float, 4> glow{pose.glow_tint[0], pose.glow_tint[1], pose.glow_tint[2],
                                        1.f};
        for (const auto& pip : pose.pips) {
            const float radians = pip.angle * std::numbers::pi_v<float> / 180.f;
            const float local = -pip.radius + pip.offset; // up the slice, negative = outward
            const float x = cx - local * std::sin(radians) * px * pose.wheel_scale_x;
            const float y = cy + local * std::cos(radians) * px * pose.wheel_scale_y;
            const float sx = px * pose.wheel_scale_x * pip.scale_x;
            const float sy = px * pose.wheel_scale_y * pip.scale_y;
            if (family.pip_glow.view) {
                draw_sprite(context, target, width, height, family.pip_glow,
                            box(x, y, family.pip_glow.width * sx, family.pip_glow.height * sy),
                            glow, wheel_opacity * pip.glow_opacity, radians);
            }
            draw_sprite(context, target, width, height, family.pip,
                        box(x, y, family.pip.width * sx, family.pip.height * sy), white,
                        wheel_opacity * pip.up_opacity, radians);
        }
    }

    // KillBadgeMaterial: the emblem (headshotEmblem on a headshot) and the headshot mark on it.
    const auto index = std::min<std::size_t>(banner_.kills ? banner_.kills - 1 : 0,
                                             family.tiers.size() - 1);
    const bool swap = banner_.headshot && family.headshot_emblem.view;
    const Sprite& emblem = swap ? family.headshot_emblem : family.tiers[index];
    const float bx = px * pose.badge_scale_x;
    const float by = px * pose.badge_scale_y;
    const auto emblem_rect = box(cx, cy, emblem.width * bx, emblem.height * by);
    const float badge_box = std::max(spec.mark_box, 1.f);
    const auto badge_rect = box(cx, cy, std::max(emblem.width * 1.f, badge_box) * bx,
                                std::max(emblem.height * 1.f, badge_box) * by);
    const Mask badge_mask{&family.emblem_dissolve, pose.badge_dissolve, badge_rect};
    draw_sprite(context, target, width, height, emblem, emblem_rect, pose.emblem_color, opacity,
                0.f, -1, &badge_mask);

    const auto& mark = family.headshot.view ? family.headshot : families_.front().headshot;
    const bool show_mark = pose.headshot && (!swap || config.headshot_skull);
    if (show_mark && !mark.view && !warned_headshot_) {
        warned_headshot_ = true;
        av::log(av::LogLevel::warning, "Kill banner " + family.id + ": no headshot mark (" +
                                           directory_ + "/" + config.headshot +
                                           " missing), headshots only flicker the emblem");
    }
    if (show_mark && mark.view && pose.reticle_opacity > 0.f) {
        // HeadshotReticleHolder scales about the emblem centre, so the offset scales with it.
        const float rx = bx * pose.reticle_scale_x;
        const float ry = by * pose.reticle_scale_y;
        draw_sprite(context, target, width, height, mark,
                    box(cx + pose.mark_offset[0] * rx, cy + pose.mark_offset[1] * ry,
                        pose.mark_size * rx, pose.mark_size * ry),
                    pose.mark_color, opacity * pose.reticle_opacity, 0.f, -1, &badge_mask);
    }

    // OptionalEffects (Yokai wings), painted last, outside the GlobalHolder drop.
    if (family.wings) {
        if (const auto* tier = kill_banner_wings::tier_for_look(*family.wings, banner_.kills)) {
            const float frame_px = family.frame.view ? family.frame.height * px : 256.f * px;
            const auto time = kill_banner_wings::timeline(
                *tier, seconds - banner_.trigger, kb::lifetime(spec, banner_.kills));
            for (const auto& placed : kill_banner_wings::place(*family.wings, *tier, time)) {
                const auto found = family.wing_sprites.find(tier->layers[placed.layer].file);
                if (found == family.wing_sprites.end() || !found->second.view) {
                    continue;
                }
                draw_sprite(context, target, width, height, found->second,
                            box(anchor_x + placed.center_x * frame_px,
                                anchor_y + placed.center_y * frame_px, placed.width * frame_px,
                                placed.height * frame_px),
                            {placed.color[0], placed.color[1], placed.color[2], 1.f},
                            opacity * placed.color[3], placed.rotation);
            }
        }
    }
}

void KillBanner::draw_sprite(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
                             unsigned width, unsigned height, const Sprite& sprite,
                             std::array<float, 4> rect, std::array<float, 4> tint, float opacity,
                             float rotation, int cell, const Mask* mask)
{
    const bool masked = mask && mask->sprite && mask->sprite->view && mask->progress < 1.f;
    if (masked && mask->progress <= 0.f) {
        return;
    }
    if (!(opacity * tint[3] > 1e-3f)) {
        return;
    }
    Constants constants{};
    constants.dissolve = masked ? mask->progress : 1.f;
    constants.mask_rect = masked ? mask->rect : std::array<float, 4>{};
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
    ID3D11ShaderResourceView* views[2] = {sprite.view.Get(),
                                          masked ? mask->sprite->view.Get() : nullptr};
    context->PSSetShaderResources(0, 2, views);
    context->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    context->Draw(3, 0);
    ID3D11ShaderResourceView* none[2] = {nullptr, nullptr};
    context->PSSetShaderResources(0, 2, none);
    context->OMSetBlendState(nullptr, nullptr, UINT_MAX);
    context->RSSetState(nullptr);
}

} // namespace aimval
