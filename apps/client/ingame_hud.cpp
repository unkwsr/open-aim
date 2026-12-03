#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ingame_hud.hpp"

#include "av/assets/image.hpp"
#include "av/assets/pack.hpp"
#include "av/core/json.hpp"

#include <d3dcompiler.h>
#include <imgui.h>
#include <imgui_impl_dx11.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <numbers>
#include <stdexcept>

namespace aimval {
namespace {

using Microsoft::WRL::ComPtr;

constexpr char sprite_shader[] = R"(
    cbuffer Sprite : register(b0) {
        float4 rect;
        float4 tint;
        float4 xform; // x = cos(angle), y = sin(angle), z = flip_x (-1 or +1)
    };
    Texture2D tex : register(t0);
    SamplerState samp : register(s0);
    struct Vertex { float4 position : SV_POSITION; float2 uv : TEXCOORD0; };
    Vertex vs(uint id : SV_VERTEXID) {
        const float2 corner[4] = {
            float2(-1,  1),
            float2( 1,  1),
            float2(-1, -1),
            float2( 1, -1)
        };
        const float2 uv[4] = {
            float2(0, 0),
            float2(1, 0),
            float2(0, 1),
            float2(1, 1)
        };
        const float2 local = corner[id] * rect.zw;
        const float2 rotated = float2(
            local.x * xform.x - local.y * xform.y,
            local.x * xform.y + local.y * xform.x
        );
        Vertex output;
        output.position = float4(rect.xy + rotated, 0, 1);
        output.uv = float2(xform.z < 0.0 ? (1.0 - uv[id].x) : uv[id].x, uv[id].y);
        return output;
    }
    float4 ps(Vertex vertex) : SV_TARGET {
        return tex.Sample(samp, vertex.uv) * tint;
    }
)";

constexpr char minimap_shader[] = R"(
    cbuffer Minimap : register(b0) {
        float4 rect;      // xy center NDC, zw half-size NDC
        float4 player_uv; // xy player uv, z cos(yaw), w sin(yaw)
        float4 scale_uv;  // xy radius_m * scaleU / scaleV
    };
    Texture2D map_tex : register(t0);
    SamplerState map_samp : register(s0);
    struct Vertex { float4 position : SV_POSITION; float2 local : TEXCOORD0; };
    Vertex vs(uint id : SV_VERTEXID) {
        const float2 corner[4] = {
            float2(-1,  1),
            float2( 1,  1),
            float2(-1, -1),
            float2( 1, -1)
        };
        Vertex output;
        output.position = float4(rect.xy + corner[id] * rect.zw, 0, 1);
        output.local = float2(corner[id].x, -corner[id].y); // +y down, -y up
        return output;
    }
    float4 ps(Vertex vertex) : SV_TARGET {
        const float r = length(vertex.local);
        if (r > 1.0) discard;

        const float edge_aa = smoothstep(1.0, 0.985, r);
        float4 out_col = float4(0.050, 0.066, 0.088, 0.78);

        // Rotate screen offset (sy < 0 is forward) into world XZ then map UV.
        const float cos_y = player_uv.z;
        const float sin_y = player_uv.w;
        const float wx = vertex.local.x * cos_y + vertex.local.y * sin_y;
        const float wz = -vertex.local.x * sin_y + vertex.local.y * cos_y;
        const float2 uv = player_uv.xy + float2(wx * scale_uv.x, wz * scale_uv.y);
        const float4 map_col = map_tex.Sample(map_samp, uv);

        // Tint minimap geometry cool light grey-blue over the dark radar dish.
        const float3 map_rgb = lerp(float3(0.45, 0.53, 0.63), float3(0.84, 0.90, 0.96), map_col.rgb);
        out_col.rgb = lerp(out_col.rgb, map_rgb, map_col.a * 0.92);

        // Subtle 90-degree forward FOV cone.
        if (vertex.local.y < 0.0 && abs(vertex.local.x) < -vertex.local.y && r < 0.88) {
            const float cone_fade = (1.0 - r / 0.88) * 0.11;
            out_col.rgb = lerp(out_col.rgb, float3(0.85, 0.95, 1.0), cone_fade);
        }

        // Crisp outer rim.
        const float rim = smoothstep(0.968, 0.982, r) * smoothstep(1.0, 0.988, r);
        out_col.rgb = lerp(out_col.rgb, float3(0.78, 0.84, 0.90), rim * 0.65);
        out_col.a = max(out_col.a, rim * 0.75) * edge_aa;
        return out_col;
    }
)";

void require(HRESULT result, const char* op)
{
    if (FAILED(result)) {
        throw std::runtime_error(op);
    }
}

ComPtr<ID3DBlob> compile(const char* source, std::size_t size, const char* entry,
                         const char* profile, const char* label)
{
    ComPtr<ID3DBlob> code;
    require(D3DCompile(source, size, label, nullptr, nullptr, entry, profile,
                       D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, nullptr),
            label);
    return code;
}

std::filesystem::path find_map_pack(const std::filesystem::path& root, std::string_view map_id)
{
    for (auto dir = root; !dir.empty(); dir = dir.parent_path()) {
        std::error_code ec;
        const auto p1 = av::pack_root(dir) / "maps" / (std::string(map_id) + ".pack");
        if (std::filesystem::is_regular_file(p1, ec)) {
            return p1;
        }
        const auto p2 = dir / "content" / "maps" / (std::string(map_id) + ".pack");
        if (std::filesystem::is_regular_file(p2, ec)) {
            return p2;
        }
        if (dir == dir.root_path()) {
            break;
        }
    }
    return {};
}

ImU32 rgba_u32(float r, float g, float b, float a)
{
    return IM_COL32(
        static_cast<int>(std::clamp(r, 0.f, 1.f) * 255.f),
        static_cast<int>(std::clamp(g, 0.f, 1.f) * 255.f),
        static_cast<int>(std::clamp(b, 0.f, 1.f) * 255.f),
        static_cast<int>(std::clamp(a, 0.f, 1.f) * 255.f));
}

void add_chamfered_quad(ImDrawList* dl, ImVec2 p0, ImVec2 p1, ImVec2 p2, ImVec2 p3, ImU32 fill)
{
    const ImVec2 pts[4] = {p0, p1, p2, p3};
    dl->AddConvexPolyFilled(pts, 4, fill);
}

void draw_centered_text(ImDrawList* dl, ImFont* font, float size, ImVec2 center,
                        ImU32 color, const char* text)
{
    const ImVec2 dim = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
    const ImVec2 pos(center.x - dim.x * 0.5f, center.y - dim.y * 0.5f);
    dl->AddText(font, size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 175), text);
    dl->AddText(font, size, pos, color, text);
}

} // namespace

IngameHud::IngameHud(ID3D11Device* device, const std::filesystem::path& root)
    : device_(device), root_(root), layers_(av::FileLayers::upward(root))
{
    const auto vs = compile(sprite_shader, sizeof(sprite_shader) - 1, "vs", "vs_5_0", "hud_sprite_vs");
    const auto ps = compile(sprite_shader, sizeof(sprite_shader) - 1, "ps", "ps_5_0", "hud_sprite_ps");
    const auto mvs = compile(minimap_shader, sizeof(minimap_shader) - 1, "vs", "vs_5_0", "hud_minimap_vs");
    const auto mps = compile(minimap_shader, sizeof(minimap_shader) - 1, "ps", "ps_5_0", "hud_minimap_ps");
    require(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &sprite_vs_),
            "Create HUD sprite VS");
    require(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &sprite_ps_),
            "Create HUD sprite PS");
    require(device->CreateVertexShader(mvs->GetBufferPointer(), mvs->GetBufferSize(), nullptr, &minimap_vs_),
            "Create HUD minimap VS");
    require(device->CreatePixelShader(mps->GetBufferPointer(), mps->GetBufferSize(), nullptr, &minimap_ps_),
            "Create HUD minimap PS");

    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = sizeof(SpriteConstants);
    cb.Usage = D3D11_USAGE_DYNAMIC;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cb.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    require(device->CreateBuffer(&cb, nullptr, &sprite_cb_), "Create HUD sprite CB");
    cb.ByteWidth = sizeof(MinimapConstants);
    require(device->CreateBuffer(&cb, nullptr, &minimap_cb_), "Create HUD minimap CB");

    D3D11_BLEND_DESC blend{};
    blend.RenderTarget[0] = {TRUE, D3D11_BLEND_SRC_ALPHA, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_INV_SRC_ALPHA,
        D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL};
    require(device->CreateBlendState(&blend, &blend_), "Create HUD blend");

    D3D11_RASTERIZER_DESC raster{};
    raster.FillMode = D3D11_FILL_SOLID;
    raster.CullMode = D3D11_CULL_NONE;
    raster.DepthClipEnable = TRUE;
    require(device->CreateRasterizerState(&raster, &raster_), "Create HUD raster");

    D3D11_SAMPLER_DESC samp{};
    samp.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samp.MaxLOD = D3D11_FLOAT32_MAX;
    require(device->CreateSamplerState(&samp, &sampler_), "Create HUD sampler");

    samp.AddressU = samp.AddressV = samp.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    samp.BorderColor[0] = samp.BorderColor[1] = samp.BorderColor[2] = samp.BorderColor[3] = 0.f;
    require(device->CreateSamplerState(&samp, &minimap_sampler_), "Create HUD minimap sampler");

    IMGUI_CHECKVERSION();
    auto* previous = ImGui::GetCurrentContext();
    imgui_ = ImGui::CreateContext();
    ImGui::SetCurrentContext(imgui_);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
    ImGui::StyleColorsDark();
    io.Fonts->AddFontDefault();
    if (const auto* windows = std::getenv("WINDIR")) {
        const auto bahn = std::filesystem::path(windows) / "Fonts/bahnschrift.ttf";
        const auto arial = std::filesystem::path(windows) / "Fonts/arialbd.ttf";
        const auto font_path = std::filesystem::exists(bahn) ? bahn : arial;
        if (std::filesystem::exists(font_path)) {
            font_big_ = io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 44.f);
            font_med_ = io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 26.f);
            font_small_ = io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 15.f);
        }
    }
    ComPtr<ID3D11DeviceContext> ctx;
    device_->GetImmediateContext(&ctx);
    if (!ImGui_ImplDX11_Init(device_.Get(), ctx.Get())) {
        ImGui::DestroyContext(imgui_);
        ImGui::SetCurrentContext(previous);
        throw std::runtime_error("Cannot initialize HUD ImGui backend");
    }
    ImGui::SetCurrentContext(previous);

    load_sprites();
}

IngameHud::~IngameHud()
{
    if (!imgui_) {
        return;
    }
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(imgui_);
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext(imgui_);
    ImGui::SetCurrentContext(previous);
}

bool IngameHud::load_sprite(const std::filesystem::path& rel, Sprite& out)
{
    const auto file = layers_.resolve(rel);
    if (!file) {
        return false;
    }
    const auto bytes = av::assets::read_asset_bytes(*file);
    const auto decoded = av::assets::decode_image(bytes, file->filename().string(),
                                                  av::assets::ImageUsage::color);
    if (decoded.mips.empty()) {
        return false;
    }
    const auto& mip = decoded.mips.front();
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = mip.width;
    desc.Height = mip.height;
    desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    const D3D11_SUBRESOURCE_DATA init{mip.bytes.data(), mip.width * 4, 0};
    ComPtr<ID3D11Texture2D> tex;
    require(device_->CreateTexture2D(&desc, &init, &tex), "Create HUD sprite texture");
    require(device_->CreateShaderResourceView(tex.Get(), nullptr, &out.view), "Create HUD sprite SRV");
    out.width = mip.width;
    out.height = mip.height;
    return true;
}

void IngameHud::load_sprites()
{
    (void)load_sprite("ui/hud/ammo_icon.png", ammo_icon_);
    (void)load_sprite("ui/hud/minimap_player.png", player_arrow_);
    (void)load_sprite("ui/hud/minimap_ring.png", minimap_ring_);
    (void)load_sprite("ui/hud/frames/bottom_outline.png", bottom_outline_);
    (void)load_sprite("ui/hud/frames/bottom_separator.png", bottom_separator_);
    (void)load_sprite("ui/hud/frames/charge_ornament.png", charge_ornament_);
    (void)load_sprite("ui/hud/frames/top_ornament.png", top_ornament_);
    (void)load_sprite("ui/hud/frames/top_endpoint.png", top_endpoint_);
    for (int n = 1; n <= 4; ++n) {
        for (int k = 1; k <= n; ++k) {
            (void)load_sprite(
                std::format("ui/hud/frames/charge_{}_{}.png", n, k),
                charge_segs_[n - 1][k - 1]);
        }
    }
    static constexpr std::array<const char*, 3> agents{"jett", "neon", "chamber"};
    static constexpr std::array<const char*, 4> slots{"c", "q", "e", "x"};
    for (std::size_t a = 0; a < agents.size(); ++a) {
        for (std::size_t s = 0; s < slots.size(); ++s) {
            (void)load_sprite(
                std::format("ui/hud/abilities/{}_{}.png", agents[a], slots[s]),
                ability_icons_[a][s]);
        }
    }
}

void IngameHud::set_map(std::string_view map_id)
{
    if (loaded_map_ == map_id) {
        return;
    }
    loaded_map_ = std::string(map_id);
    map_srv_.Reset();
    has_map_ = false;
    if (map_id.empty() || map_id == "range") {
        return;
    }
    const auto pack_path = find_map_pack(root_, map_id);
    if (pack_path.empty()) {
        return;
    }
    try {
        const auto pack = av::assets::read_pack(pack_path);
        for (const auto& image : pack.images) {
            if (!image.name.ends_with(".minimap.png") ||
                image.texture.format != av::assets::TextureFormat::rgba8 ||
                image.texture.mips.empty()) {
                continue;
            }
            const auto& mip = image.texture.mips.front();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = mip.width;
            desc.Height = mip.height;
            desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            const D3D11_SUBRESOURCE_DATA init{mip.bytes.data(), mip.width * 4, 0};
            ComPtr<ID3D11Texture2D> tex;
            require(device_->CreateTexture2D(&desc, &init, &tex), "Create minimap texture");
            require(device_->CreateShaderResourceView(tex.Get(), nullptr, &map_srv_),
                    "Create minimap SRV");
            has_map_ = true;
            break;
        }
        for (const auto& blob : pack.blobs) {
            if (!blob.name.ends_with(".minimap.json")) {
                continue;
            }
            const std::string text(reinterpret_cast<const char*>(blob.bytes.data()),
                                   blob.bytes.size());
            const auto json = nlohmann::json::parse(text, nullptr, false);
            if (!json.is_discarded() && json.contains("transform")) {
                const auto& t = json["transform"];
                scale_u_ = t.value("scaleU", 1.0);
                offset_u_ = t.value("offsetU", 0.0);
                scale_v_ = t.value("scaleV", 1.0);
                offset_v_ = t.value("offsetV", 0.0);
            }
            break;
        }
    } catch (...) {
        map_srv_.Reset();
        has_map_ = false;
    }
}

void IngameHud::draw_sprite(ID3D11DeviceContext* ctx, const Sprite& sprite,
                            std::array<float, 4> rect_px, unsigned screen_w, unsigned screen_h,
                            std::array<float, 4> tint, float angle_rad, bool flip_x)
{
    if (!sprite.view || screen_w == 0 || screen_h == 0) {
        return;
    }
    const float w = static_cast<float>(screen_w);
    const float h = static_cast<float>(screen_h);
    const float cx = (rect_px[0] + rect_px[2] * 0.5f) / w * 2.f - 1.f;
    const float cy = 1.f - (rect_px[1] + rect_px[3] * 0.5f) / h * 2.f;
    const float hw = rect_px[2] / w;
    const float hh = rect_px[3] / h;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(ctx->Map(sprite_cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        SpriteConstants constants{};
        constants.rect = {cx, cy, hw, hh};
        constants.tint = tint;
        constants.xform = {std::cos(angle_rad), std::sin(angle_rad), flip_x ? -1.f : 1.f, 0.f};
        std::memcpy(mapped.pData, &constants, sizeof(constants));
        ctx->Unmap(sprite_cb_.Get(), 0);
    }

    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->VSSetShader(sprite_vs_.Get(), nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, sprite_cb_.GetAddressOf());
    ctx->PSSetShader(sprite_ps_.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, sprite_cb_.GetAddressOf());
    ctx->PSSetShaderResources(0, 1, sprite.view.GetAddressOf());
    ctx->PSSetSamplers(0, 1, sampler_.GetAddressOf());
    ctx->Draw(4, 0);
}

void IngameHud::draw_minimap(ID3D11DeviceContext* ctx, unsigned width, unsigned height,
                             const IngameHudData& data, float scale)
{
    if (!has_map_ || !map_srv_) {
        return;
    }
    const float radius_px = 108.f * scale;
    const float cx_px = 18.f * scale + radius_px;
    const float cy_px = 44.f * scale + radius_px;
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);

    const float u0 = static_cast<float>(data.player_x * scale_u_ + offset_u_);
    const float v0 = static_cast<float>(data.player_z * scale_v_ + offset_v_);
    constexpr float view_radius_meters = 52.f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(ctx->Map(minimap_cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        MinimapConstants constants{};
        constants.rect = {cx_px / w * 2.f - 1.f, 1.f - cy_px / h * 2.f,
                          radius_px * 2.f / w, radius_px * 2.f / h};
        constants.player_uv = {u0, v0, std::cos(data.player_yaw), std::sin(data.player_yaw)};
        constants.scale_uv = {static_cast<float>(view_radius_meters * scale_u_),
                              static_cast<float>(view_radius_meters * scale_v_), 0.f, 0.f};
        std::memcpy(mapped.pData, &constants, sizeof(constants));
        ctx->Unmap(minimap_cb_.Get(), 0);
    }

    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ctx->VSSetShader(minimap_vs_.Get(), nullptr, 0);
    ctx->VSSetConstantBuffers(0, 1, minimap_cb_.GetAddressOf());
    ctx->PSSetShader(minimap_ps_.Get(), nullptr, 0);
    ctx->PSSetConstantBuffers(0, 1, minimap_cb_.GetAddressOf());
    ctx->PSSetShaderResources(0, 1, map_srv_.GetAddressOf());
    ctx->PSSetSamplers(0, 1, minimap_sampler_.GetAddressOf());
    ctx->Draw(4, 0);

    // Draw actual FModel minimap ring around the dish.
    if (minimap_ring_.view) {
        const float ring_r = radius_px * 1.03f;
        draw_sprite(ctx, minimap_ring_,
                    {cx_px - ring_r, cy_px - ring_r, ring_r * 2.f, ring_r * 2.f},
                    width, height, {0.82f, 0.88f, 0.94f, 0.72f});
    }

    // Draw player arrow pointing UP (-90 deg from right-pointing texture).
    const float arrow_sz = 16.f * scale;
    draw_sprite(ctx, player_arrow_,
                {cx_px - arrow_sz * 0.5f, cy_px - arrow_sz * 0.5f, arrow_sz, arrow_sz},
                width, height, {0.96f, 0.98f, 1.0f, 0.96f},
                -std::numbers::pi_v<float> * 0.5f);
}

void IngameHud::draw(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* target,
                     unsigned width, unsigned height, const IngameHudData& data)
{
    if (!data.active || width == 0 || height == 0) {
        return;
    }
    set_map(data.map_id);
    const float scale = static_cast<float>(height) / 1080.f;

    // 1. D3D11 pass: minimap dish + player arrow, ability icons, ammo icon.
    ctx->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT vp{0.f, 0.f, static_cast<float>(width), static_cast<float>(height), 0.f, 1.f};
    ctx->RSSetViewports(1, &vp);
    ctx->RSSetState(raster_.Get());
    const float blend_factor[4]{};
    ctx->OMSetBlendState(blend_.Get(), blend_factor, 0xFFFFFFFFu);

    draw_minimap(ctx, width, height, data, scale);

    // Bottom-center FModel HUD frames, separators, charge ornaments, charge segments, ability icons, ammo icon.
    const float cx = static_cast<float>(width) * 0.5f;
    const float slot_w = 66.f * scale;
    const float slot_gap = 12.f * scale;
    const float bar_w = slot_w * 4.f + slot_gap * 3.f;
    const float bar_x0 = cx - bar_w * 0.5f;
    const float hud_y = static_cast<float>(height) - 94.f * scale;

    // Left health outline (TX_bottomhud_outline) & right mirrored ammo outline.
    const float out_w = 156.f * scale;
    const float out_h = 48.f * scale;
    draw_sprite(ctx, bottom_outline_,
                {bar_x0 - out_w - 6.f * scale, hud_y + 18.f * scale, out_w, out_h},
                width, height, {0.90f, 0.93f, 0.96f, 0.85f}, 0.f, false);
    draw_sprite(ctx, bottom_outline_,
                {bar_x0 + bar_w + 6.f * scale, hud_y + 18.f * scale, out_w, out_h},
                width, height, {0.90f, 0.93f, 0.96f, 0.85f}, 0.f, true);

    // Top-center FModel ornaments flanking the timer.
    const float top_y = 14.f * scale;
    const float hex_hw = 50.f * scale;
    const float orn_w = 56.f * scale;
    const float orn_h = 46.f * scale;
    draw_sprite(ctx, top_ornament_,
                {cx - hex_hw - orn_w * 0.65f, top_y + 4.f * scale, orn_w, orn_h},
                width, height, {0.90f, 0.93f, 0.96f, 0.78f}, 0.f, false);
    draw_sprite(ctx, top_ornament_,
                {cx + hex_hw - orn_w * 0.35f, top_y + 4.f * scale, orn_w, orn_h},
                width, height, {0.90f, 0.93f, 0.96f, 0.78f}, 0.f, true);

    int agent_idx = -1;
    if (data.agent == av::sim::AgentId::jett) agent_idx = 0;
    else if (data.agent == av::sim::AgentId::neon) agent_idx = 1;
    else if (data.agent == av::sim::AgentId::chamber) agent_idx = 2;

    for (int i = 0; i < 4; ++i) {
        const auto& slot = data.abilities[i];
        const float sx = bar_x0 + i * (slot_w + slot_gap);
        const float slot_cx = sx + slot_w * 0.5f;

        if (i < 3) {
            draw_sprite(ctx, bottom_separator_,
                        {sx + slot_w - 1.f * scale, hud_y + 18.f * scale, slot_gap + 2.f * scale, 2.5f * scale},
                        width, height, {0.86f, 0.90f, 0.95f, 0.72f});
        }

        if (agent_idx >= 0) {
            const float icon_sz = 34.f * scale;
            std::array<float, 4> tint{0.72f, 0.75f, 0.80f, 0.32f};
            if (slot.active || slot.primed) {
                tint = {0.34f, 0.94f, 0.72f, 1.0f};
            } else if (slot.available && slot.charges > 0) {
                tint = {0.96f, 0.97f, 0.98f, 0.95f};
            }
            draw_sprite(ctx, ability_icons_[agent_idx][i],
                        {sx + (slot_w - icon_sz) * 0.5f,
                         hud_y + (i == 3 ? 0.f : 4.f) * scale, icon_sz, icon_sz},
                        width, height, tint);
        }

        // Actual FModel charge base ornament & charge segments.
        const float cr_w = 56.f * scale;
        const float cr_h = 12.f * scale;
        const float cr_x = slot_cx - cr_w * 0.5f;
        const float cr_y = hud_y + 45.f * scale;
        draw_sprite(ctx, charge_ornament_, {cr_x, cr_y + 2.f * scale, cr_w, cr_h},
                    width, height, {0.86f, 0.90f, 0.95f, slot.available ? 0.78f : 0.35f});

        const int segs = std::clamp(i == 3 ? 1 : slot.max_charges, 1, 4);
        const float seg_w = 50.f * scale;
        const float seg_h = 8.f * scale;
        for (int s = 0; s < segs; ++s) {
            const bool filled = slot.available && (i == 3 ? slot.charges > 0 : s < slot.charges);
            std::array<float, 4> scol{0.60f, 0.64f, 0.70f, 0.28f};
            if (slot.active || slot.primed) {
                scol = {0.34f, 0.94f, 0.72f, 0.96f};
            } else if (filled) {
                scol = {0.94f, 0.96f, 0.98f, 0.90f};
            }
            draw_sprite(ctx, charge_segs_[segs - 1][s],
                        {slot_cx - seg_w * 0.5f, cr_y + 1.f * scale, seg_w, seg_h},
                        width, height, scol);
        }
    }

    if (!data.is_melee) {
        const float am_x_start = bar_x0 + bar_w + 22.f * scale;
        const float icon_sz = 18.f * scale;
        draw_sprite(ctx, ammo_icon_,
                    {am_x_start + 86.f * scale, hud_y + 27.f * scale, icon_sz, icon_sz},
                    width, height, {0.92f, 0.94f, 0.97f, 0.92f});
    }

    // 2. ImGui DrawList pass: crisp chamfered frames, pips, markers, and Bahnschrift readouts.
    auto* previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(imgui_);
    auto& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DeltaTime = 1.f / 60.f;
    ImGui_ImplDX11_NewFrame();
    ImGui::NewFrame();

    auto* dl = ImGui::GetForegroundDrawList();
    auto* f_big = font_big_ ? font_big_ : ImGui::GetFont();
    auto* f_med = font_med_ ? font_med_ : ImGui::GetFont();
    auto* f_small = font_small_ ? font_small_ : ImGui::GetFont();

    // Minimap enemy dots.
    if (has_map_) {
        const float radius_px = 108.f * scale;
        const float mm_cx = 18.f * scale + radius_px;
        const float mm_cy = 44.f * scale + radius_px;
        constexpr float view_radius_meters = 52.f;
        const float cos_y = std::cos(data.player_yaw);
        const float sin_y = std::sin(data.player_yaw);
        for (const auto& m : data.markers) {
            const float dx = m.x - data.player_x;
            const float dz = m.z - data.player_z;
            const float right_m = dx * cos_y - dz * sin_y;
            const float fwd_m = -dx * sin_y - dz * cos_y;
            float nx = right_m / view_radius_meters;
            float ny = -fwd_m / view_radius_meters;
            const float len = std::hypot(nx, ny);
            const bool clamped = len > 0.92f;
            if (clamped && len > 1e-4f) {
                nx = nx / len * 0.92f;
                ny = ny / len * 0.92f;
            }
            const ImVec2 pt(mm_cx + nx * radius_px, mm_cy + ny * radius_px);
            const float r_dot = (clamped ? 4.2f : 5.2f) * scale;
            const ImU32 col = m.enemy ? IM_COL32(255, 70, 85, 240) : IM_COL32(86, 232, 184, 240);
            dl->AddCircleFilled(pt, r_dot + 1.5f * scale, IM_COL32(10, 12, 16, 220), 16);
            dl->AddCircleFilled(pt, r_dot, col, 16);
        }
    }

    // Top-center timer + score wings.
    const float hex_hh = 20.f * scale;
    const float hex_cy = top_y + hex_hh;
    const ImVec2 hex[6] = {
        {cx - hex_hw, hex_cy},
        {cx - hex_hw * 0.72f, hex_cy - hex_hh},
        {cx + hex_hw * 0.72f, hex_cy - hex_hh},
        {cx + hex_hw, hex_cy},
        {cx + hex_hw * 0.72f, hex_cy + hex_hh},
        {cx - hex_hw * 0.72f, hex_cy + hex_hh},
    };
    dl->AddConvexPolyFilled(hex, 6, IM_COL32(18, 22, 28, 175));
    dl->AddPolyline(hex, 6, IM_COL32(230, 236, 242, 140), ImDrawFlags_Closed, 1.4f * scale);

    const int total_sec = std::max(0, static_cast<int>(std::floor(data.timer_seconds)));
    const auto timer_str = std::format("{}:{:02d}", total_sec / 60, total_sec % 60);
    draw_centered_text(dl, f_med, 26.f * scale, {cx, hex_cy}, IM_COL32(246, 248, 250, 250),
                       timer_str.c_str());

    if (data.show_scores) {
        const float wing_gap = 12.f * scale;
        const float wing_w = 112.f * scale;
        const float wing_hh = 16.f * scale;
        const float bevel = 14.f * scale;

        // Left teal wing.
        const float lx1 = cx - hex_hw - wing_gap;
        const float lx0 = lx1 - wing_w;
        add_chamfered_quad(dl,
            {lx0, hex_cy - wing_hh}, {lx1, hex_cy - wing_hh},
            {lx1 - bevel, hex_cy + wing_hh}, {lx0 + bevel, hex_cy + wing_hh},
            IM_COL32(42, 128, 118, 138));
        dl->AddLine({lx0 - 18.f * scale, hex_cy - wing_hh}, {lx1 + 2.f * scale, hex_cy - wing_hh},
                    IM_COL32(235, 240, 245, 165), 1.3f * scale);
        dl->AddLine({lx0, hex_cy + wing_hh}, {lx1 - bevel, hex_cy + wing_hh},
                    IM_COL32(235, 240, 245, 110), 1.1f * scale);
        const auto left_str = std::format("{}", data.left_score);
        draw_centered_text(dl, f_med, 24.f * scale, {lx1 - 28.f * scale, hex_cy},
                           IM_COL32(246, 248, 250, 245), left_str.c_str());

        // Right red wing.
        const float rx0 = cx + hex_hw + wing_gap;
        const float rx1 = rx0 + wing_w;
        add_chamfered_quad(dl,
            {rx0, hex_cy - wing_hh}, {rx1, hex_cy - wing_hh},
            {rx1 - bevel, hex_cy + wing_hh}, {rx0 + bevel, hex_cy + wing_hh},
            IM_COL32(175, 52, 58, 138));
        dl->AddLine({rx0 - 2.f * scale, hex_cy - wing_hh}, {rx1 + 18.f * scale, hex_cy - wing_hh},
                    IM_COL32(235, 240, 245, 165), 1.3f * scale);
        dl->AddLine({rx0 + bevel, hex_cy + wing_hh}, {rx1, hex_cy + wing_hh},
                    IM_COL32(235, 240, 245, 110), 1.1f * scale);
        const auto right_str = std::format("{}", data.right_score);
        draw_centered_text(dl, f_med, 24.f * scale, {rx0 + 28.f * scale, hex_cy},
                           IM_COL32(246, 248, 250, 245), right_str.c_str());
    }

    // Bottom-center framing & readouts (health left, keybinds/ult pips center, ammo right).
    const float hp_x_end = bar_x0 - 22.f * scale;

    const auto hp_str = std::format("{}", std::max(0, data.health));
    draw_centered_text(dl, f_big, 42.f * scale, {hp_x_end - 66.f * scale, hud_y + 38.f * scale},
                       data.health <= 25 ? IM_COL32(255, 86, 98, 255) : IM_COL32(246, 248, 250, 250),
                       hp_str.c_str());
    if (data.armor > 0) {
        const auto ar_str = std::format("+{}", data.armor);
        draw_centered_text(dl, f_small, 16.f * scale, {hp_x_end - 114.f * scale, hud_y + 44.f * scale},
                           IM_COL32(190, 204, 220, 220), ar_str.c_str());
    }

    // Center ability ult diamond pips & key labels.
    for (int i = 0; i < 4; ++i) {
        const auto& slot = data.abilities[i];
        const float sx = bar_x0 + i * (slot_w + slot_gap);
        const float slot_cx = sx + slot_w * 0.5f;

        if (i == 3 && slot.max_charges > 1) {
            const int count = std::min(slot.max_charges, 8);
            const float pip_step = 8.5f * scale;
            const float pip_x0 = slot_cx - (count - 1) * pip_step * 0.5f;
            const float pip_y = hud_y + 40.f * scale;
            const float pr = 3.0f * scale;
            for (int p = 0; p < count; ++p) {
                const float px = pip_x0 + p * pip_step;
                const bool lit = slot.available && p < slot.charges;
                const ImU32 pcol = slot.active ? IM_COL32(86, 232, 184, 245)
                                 : lit ? IM_COL32(236, 242, 246, 235)
                                       : IM_COL32(140, 148, 158, 90);
                const ImVec2 d[4] = {{px, pip_y - pr}, {px + pr, pip_y}, {px, pip_y + pr}, {px - pr, pip_y}};
                dl->AddConvexPolyFilled(d, 4, pcol);
            }
        }

        draw_centered_text(dl, f_small, 14.f * scale, {slot_cx, hud_y + 66.f * scale},
                           slot.available ? IM_COL32(230, 236, 242, 230) : IM_COL32(160, 168, 178, 120),
                           slot.key.c_str());
    }

    // Right ammo readout.
    const float am_x_start = bar_x0 + bar_w + 22.f * scale;

    if (data.is_melee) {
        draw_centered_text(dl, f_med, 28.f * scale, {am_x_start + 74.f * scale, hud_y + 38.f * scale},
                           IM_COL32(220, 226, 232, 210), "--");
    } else {
        const auto mag_str = std::format("{}", std::max(0, data.magazine));
        draw_centered_text(dl, f_big, 42.f * scale, {am_x_start + 54.f * scale, hud_y + 38.f * scale},
                           data.magazine <= 5 ? IM_COL32(255, 198, 72, 255) : IM_COL32(246, 248, 250, 250),
                           mag_str.c_str());
        const auto res_str = std::format("{}", std::max(0, data.reserve));
        draw_centered_text(dl, f_small, 18.f * scale, {am_x_start + 124.f * scale, hud_y + 36.f * scale},
                           IM_COL32(220, 226, 234, 220), res_str.c_str());
    }

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(previous);
}

} // namespace aimval
