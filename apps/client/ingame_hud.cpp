#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "ingame_hud.hpp"
#include "../installer_common/theme.hpp"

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

// port: app/site/local/wave-hud.mjs:30-44 @91eb5be
WaveHudText wave_hud_text(const av::sim::DrillWaves& w)
{
    using Phase = av::sim::DrillWaves::Phase;
    if (w.phase == Phase::done) return {"All waves", "Cleared", {}};
    const auto wave = std::format("{}/{}", w.wave, w.waves);
    if (w.phase == Phase::gap) {
        const auto suffix = w.next > 0 ? std::format(" in {:.1f} s", w.next) : std::string{};
        if (w.group > 1) return {"Next group" + suffix,
            std::format("{}/{}", w.group, w.groups), "Wave " + wave};
        return {std::string(w.first ? "First wave" : "Next wave") + suffix, wave,
            w.plays > 1 ? std::format("Play {}/{}", w.play, w.plays) : std::string{}};
    }
    std::string sub;
    const auto add = [&](std::string text) { if (!sub.empty()) sub += "   "; sub += text; };
    if (w.groups > 1) add(std::format("Group {}/{}", w.group, w.groups));
    if (w.plays > 1) add(std::format("Play {}/{}", w.play, w.plays));
    if (w.round > 1) add(std::format("Round {}", w.round));
    return {"Wave", wave, sub};
}

namespace {

using Microsoft::WRL::ComPtr;
namespace theme = av::installer::theme;

constexpr ImU32 hud_color(COLORREF color, int alpha = 255)
{
    return color | static_cast<ImU32>(alpha) << 24;
}

void draw_shot_error(ImDrawList& draw, ImFont* font, const IngameHudData& data,
                     float width, float scale)
{
    if (data.shot_graph_mode == ShotGraphMode::off) return;
    // app/shooting-error.js:21-26,66-116 and app/theme-esports.css:554-563 at 91eb5be.
    const auto& graph = data.shot_errors;
    const bool numbers = data.shot_graph_mode == ShotGraphMode::numbers;
    constexpr float axis = 30, plot_width = 91, plot_height = 34;
    const float x = width - (16 + axis + plot_width + (numbers ? 40 : 2)) * scale;
    const auto point = [&](float dx, float dy) {
        return ImVec2{x + dx * scale, (120 + dy) * scale};
    };
    const auto label = [&](float dx, float dy, float size, ImU32 color,
                           const std::string& text, bool right = false) {
        auto at = point(dx, dy);
        if (right) at.x -= font->CalcTextSizeA(size * scale, FLT_MAX, 0, text.c_str()).x;
        draw.AddText(font, size * scale, {at.x + scale, at.y + scale},
                     hud_color(theme::background, 204), text.c_str());
        draw.AddText(font, size * scale, at, color, text.c_str());
    };
    constexpr float top = 15, bottom = top + plot_height;
    const auto firing = hud_color(theme::amber);
    const auto movement = hud_color(theme::platinum);
    draw.AddRectFilled(point(axis, top), point(axis + plot_width, bottom),
                       hud_color(theme::background, 160));
    draw.AddRect(point(axis, top), point(axis + plot_width, bottom),
                 hud_color(theme::amber, 192), 0, 0, scale);
    draw.AddLine(point(axis, top + plot_height / 2), point(axis + plot_width, top + plot_height / 2),
                 hud_color(theme::text, 32), scale);
    label(0, 0, 11, hud_color(theme::text), "Shooting error");
    const double limit = graph.scale();
    const int digits = limit < 1 ? 2 : 1;
    label(axis - 3, top, 9, hud_color(theme::muted), std::format("{:.{}f}\xc2\xb0", limit, digits), true);
    label(axis - 3, top + plot_height / 2 - 5, 9, hud_color(theme::muted),
          std::format("{:.{}f}\xc2\xb0", limit / 2, digits), true);
    const auto bar = [&](double degrees) {
        return degrees > 0 ? std::max(1.f, std::round(float(degrees / limit) * (plot_height - 2))) : 0.f;
    };
    for (std::size_t i = 0; i < graph.count; ++i) {
        const auto& shot = graph.at(i);
        const float left = axis + 1 + float(ShotErrorGraph::capacity - graph.count + i) * 3;
        const float fire = bar(shot.firing);
        const float move = shot.movement > .01 ? std::min(plot_height - 2 - fire, bar(shot.movement)) : 0;
        constexpr float base = bottom - 1;
        draw.AddRectFilled(point(left, base - fire), point(left + 2, base), firing);
        draw.AddRectFilled(point(left, base - fire - move), point(left + 2, base - fire), movement);
    }
    if (numbers) {
        const auto* shot = graph.count ? &graph.at(graph.count - 1) : nullptr;
        label(axis + plot_width + 4, top + 3, 10, movement,
              shot ? std::format("{:.2f}\xc2\xb0", shot->movement) : "-");
        label(axis + plot_width + 4, top + 18, 10, firing,
              shot ? std::format("{:.2f}\xc2\xb0", shot->firing) : "-");
    }
}

void draw_angle_aids(ImDrawList& draw, const IngameHudData& data, ImVec2 center, float scale)
{
    // app/angle-aids.js:13-28,41-67 at 91eb5be.
    if (data.guide_ndc) {
        const auto& ndc = *data.guide_ndc;
        const ImVec2 target{center.x * (1.f + ndc[0]), center.y * (1.f - ndc[1])};
        draw.AddLine(center, target, hud_color(theme::background, 64), 4 * scale);
        draw.AddLine(center, target, hud_color(theme::accent, int(data.guide_alpha * 255)), 2 * scale);
    }
    if (data.order_total) {
        const float start = center.x - (data.order_total - 1) * 5.5f * scale;
        for (unsigned i = 0; i < data.order_total; ++i) {
            const ImVec2 point{start + float(i) * 11 * scale, center.y + 29 * scale};
            draw.AddCircleFilled(point, 3 * scale, i < data.order_done
                ? hud_color(theme::text, 217) : hud_color(theme::background, 64));
            if (i >= data.order_done)
                draw.AddCircle(point, 3 * scale, hud_color(theme::text, 179), 0, scale);
        }
    }
    if (data.height_tick) {
        const auto tick = *data.height_tick;
        const float y = center.y + tick.offset * scale;
        draw.AddRectFilled({center.x + 16 * scale, center.y - scale},
                           {center.x + 19 * scale, center.y + scale}, hud_color(theme::text, 115));
        draw.AddRectFilled({center.x + 19 * scale, y - 2 * scale},
                           {center.x + 29 * scale, y + 2 * scale}, hud_color(theme::background, 153));
        draw.AddRectFilled({center.x + 20 * scale, y - scale}, {center.x + 28 * scale, y + scale},
                           hud_color(tick.level ? theme::green : theme::amber));
    }
}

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
        float4 out_col = float4(0.095, 0.110, 0.105, 0.985);

        // Rotate screen offset (sy < 0 is forward) into world XZ then map UV.
        const float cos_y = player_uv.z;
        const float sin_y = player_uv.w;
        const float wx = vertex.local.x * cos_y + vertex.local.y * sin_y;
        const float wz = -vertex.local.x * sin_y + vertex.local.y * cos_y;
        const float2 uv = player_uv.xy + float2(wx * scale_uv.x, wz * scale_uv.y);
        const float4 map_col = map_tex.Sample(map_samp, uv);

        // Valorant minimap geometry: muted grey walls over a dark green-grey dish.
        const float3 map_rgb = lerp(float3(0.24, 0.26, 0.25), float3(0.63, 0.65, 0.63), map_col.rgb);
        out_col.rgb = lerp(out_col.rgb, map_rgb, map_col.a * 0.95);
        out_col.a = max(out_col.a, map_col.a * 0.95) * edge_aa;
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

void draw_centered_text(ImDrawList* dl, ImFont* font, float size, ImVec2 center,
                        ImU32 color, const char* text)
{
    const ImVec2 dim = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
    const ImVec2 pos(center.x - dim.x * 0.5f, center.y - dim.y * 0.5f);
    dl->AddText(font, size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 175), text);
    dl->AddText(font, size, pos, color, text);
}

void draw_right_text(ImDrawList* dl, ImFont* font, float size, ImVec2 right_center,
                     ImU32 color, const char* text)
{
    const ImVec2 dim = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
    const ImVec2 pos(right_center.x - dim.x, right_center.y - dim.y * 0.5f);
    dl->AddText(font, size, {pos.x + 1.f, pos.y + 1.f}, IM_COL32(0, 0, 0, 175), text);
    dl->AddText(font, size, pos, color, text);
}

std::string upper_ascii(std::string_view text)
{
    std::string out(text);
    for (char& ch : out) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - ('a' - 'A'));
    }
    return out;
}

struct WeaponRowLayout {
    float top{};
    float icon_h{};
    float cy{};
    float total_h{};
};

struct WeaponColumnLayout {
    float column_alpha{1.f};
    float flash{0.f};
    float right_edge{};
    float line_x{};
    float icon_right{};
    float key_x{};
    float diamond_x{};
    std::vector<WeaponRowLayout> rows;
};

WeaponColumnLayout compute_weapon_column(const IngameHudData& data, unsigned width,
                                         unsigned height, float scale)
{
    WeaponColumnLayout out;
    const double age = std::max(0.0, data.hud_time_seconds - data.last_slot_change_seconds);
    out.flash = age < 0.28 ? static_cast<float>(1.0 - age / 0.28) : 0.f;
    if (age >= 3.6) out.column_alpha = 0.30f;
    else if (age > 3.0) out.column_alpha = 1.f - 0.70f * static_cast<float>((age - 3.0) / 0.6);

    out.right_edge = static_cast<float>(width) - 18.f * scale;
    out.diamond_x = out.right_edge - 6.f * scale;
    out.key_x = out.right_edge - 21.f * scale;
    out.line_x = out.right_edge - 34.f * scale;
    out.icon_right = out.line_x - 10.f * scale;

    const float gap = 10.f * scale;
    float total_h = 0.f;
    out.rows.reserve(data.weapons.size());
    for (std::size_t i = 0; i < data.weapons.size(); ++i) {
        const auto& w = data.weapons[i];
        const float icon_h = w.equipped ? 38.f * scale : 26.f * scale;
        const float label_h = w.equipped ? (!w.skin_name.empty() ? 28.f * scale : 16.f * scale) : 0.f;
        const float row_total = icon_h + label_h;
        out.rows.push_back({total_h, icon_h, total_h + icon_h * .5f, row_total});
        total_h += row_total + (i + 1 < data.weapons.size() ? gap : 0.f);
    }
    const float top_y = static_cast<float>(height) * 0.54f - total_h * .5f;
    for (auto& r : out.rows) {
        r.top += top_y;
        r.cy += top_y;
    }
    return out;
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
            font_big_ = io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 48.f);
            font_med_ = io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 32.f);
            font_small_ = io.Fonts->AddFontFromFileTTF(font_path.string().c_str(), 18.f);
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
    (void)load_sprite("ui/hud/minimap_backing.png", minimap_backing_);
    (void)load_sprite("ui/hud/frames/bottom_outline.png", bottom_outline_);
    (void)load_sprite("ui/hud/frames/bottom_separator.png", bottom_separator_);
    (void)load_sprite("ui/hud/frames/charge_ornament.png", charge_ornament_);
    (void)load_sprite("ui/hud/frames/top_ornament.png", top_ornament_);
    (void)load_sprite("ui/hud/frames/top_endpoint.png", top_endpoint_);
    (void)load_sprite("ui/hud/frames/score_backing.png", score_backing_);
    (void)load_sprite("ui/hud/frames/timer_center.png", timer_center_);
    (void)load_sprite("ui/hud/frames/armor_shield_outline.png", armor_shield_outline_);
    (void)load_sprite("ui/hud/frames/armor_shield_fill.png", armor_shield_fill_);
    (void)load_sprite("ui/hud/frames/healthbar.png", healthbar_);
    (void)load_sprite("ui/hud/frames/armor_icon.png", armor_icon_);
    static constexpr std::array<const char*, 5> portrait_names{
        "jett", "neon", "chamber", "kayo", "bot"};
    for (std::size_t i = 0; i < portrait_names.size(); ++i) {
        (void)load_sprite(
            std::format("ui/hud/portraits/{}.png", portrait_names[i]),
            portraits_[i]);
    }
    (void)load_sprite("ui/hud/frames/weapon_ornament.png", weapon_ornament_);
    static constexpr std::array<const char*, 21> weapon_ids{
        "vandal", "phantom", "bulldog", "guardian", "warden", "classic", "shorty", "frenzy",
        "ghost", "bandit", "sheriff", "stinger", "spectre", "bucky", "judge", "marshal",
        "outlaw", "operator", "ares", "odin", "melee"};
    for (const char* wid : weapon_ids) {
        Sprite sp;
        if (load_sprite(std::format("ui/hud/weapons/{}.png", wid), sp) ||
            load_sprite(std::format("local/equipment-icons/{}.png", wid), sp)) {
            weapon_icons_.emplace(wid, std::move(sp));
        }
    }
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
    const float backing_r = 140.f * scale;
    const float map_r = 135.f * scale;
    const float cx_px = 12.f * scale + backing_r;
    const float cy_px = 40.f * scale + backing_r;
    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);

    // FModel circular minimap backing: dark dish and crisp outer rim.
    draw_sprite(ctx, minimap_backing_,
                {cx_px - backing_r, cy_px - backing_r, backing_r * 2.f, backing_r * 2.f},
                width, height, {0.86f, 0.89f, 0.88f, 0.96f});

    const float u0 = static_cast<float>(data.player_x * scale_u_ + offset_u_);
    const float v0 = static_cast<float>(data.player_z * scale_v_ + offset_v_);
    constexpr float view_radius_meters = 90.f;

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(ctx->Map(minimap_cb_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        MinimapConstants constants{};
        constants.rect = {cx_px / w * 2.f - 1.f, 1.f - cy_px / h * 2.f,
                          map_r * 2.f / w, map_r * 2.f / h};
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

    // Draw player arrow pointing UP (-90 deg from right-pointing texture).
    const float arrow_sz = 18.f * scale;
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

    // Ability anchors and sizes come from Widget_AbilityHUD_Default at 1920x1080.
    static const bool legacy_ability_layout = [] {
        const auto* layout = std::getenv("hud.ability_layout");
        return layout && std::string_view(layout) == "legacy";
    }();
    const auto abilities = ability_bar_layout(width, height, legacy_ability_layout);
    const float cx = static_cast<float>(width) * 0.5f;
    const float bottom = static_cast<float>(height);
    const float bar_bottom = bottom - 30.f * scale;
    const float bar_left = cx - 422.f * scale;
    const float readout_y = bottom - 58.f * scale;

    const auto find_weapon_icon = [&](std::string_view id) -> const Sprite* {
        if (const auto it = weapon_icons_.find(std::string(id)); it != weapon_icons_.end() && it->second.view) {
            return &it->second;
        }
        if (id == "headhunter") {
            if (const auto it = weapon_icons_.find("sheriff"); it != weapon_icons_.end() && it->second.view) {
                return &it->second;
            }
        } else if (id == "tourdeforce") {
            if (const auto it = weapon_icons_.find("operator"); it != weapon_icons_.end() && it->second.view) {
                return &it->second;
            }
        }
        return nullptr;
    };
    const auto wcol = !data.dead && !data.weapons.empty()
        ? compute_weapon_column(data, width, height, scale)
        : WeaponColumnLayout{};

    if (!data.dead) {
        draw_sprite(ctx, bottom_separator_,
                    {abilities.row_left, abilities.charge_top, 4.f * abilities.pitch, 1.f * scale},
                    width, height, {0.90f, 0.93f, 0.95f, 0.44f});

        // Left health outline (TX_bottomhud_outline) and right mirrored ammo outline.
        const float out_w = 206.f * scale;
        const float out_h = 56.f * scale;
        draw_sprite(ctx, bottom_outline_, {bar_left, bar_bottom - out_h, out_w, out_h},
                    width, height, {0.90f, 0.93f, 0.95f, 0.86f}, 0.f, false);
        draw_sprite(ctx, bottom_outline_, {cx + 216.f * scale, bar_bottom - out_h, out_w, out_h},
                    width, height, {0.90f, 0.93f, 0.95f, 0.86f}, 0.f, true);
    }

    // Top-center timer plate, team score boxes, team portrait bars, ornaments, and wing lines.
    const float top_y0 = 15.0f * scale;
    const float top_line_y = top_y0 + 2.2f * scale;
    const float wing_len = 445.0f * scale;
    draw_sprite(ctx, top_ornament_, {cx - 128.0f * scale, top_y0, 128.0f * scale, 128.0f * scale},
                width, height, {0.92f, 0.94f, 0.96f, 0.34f}, 0.f, false);
    draw_sprite(ctx, top_ornament_, {cx, top_y0, 128.0f * scale, 128.0f * scale},
                width, height, {0.92f, 0.94f, 0.96f, 0.34f}, 0.f, true);
    draw_sprite(ctx, bottom_separator_,
                {cx - 128.0f * scale - wing_len, top_line_y, wing_len, 1.1f * scale},
                width, height, {0.96f, 0.97f, 0.98f, 0.50f});
    draw_sprite(ctx, bottom_separator_,
                {cx + 128.0f * scale, top_line_y, wing_len, 1.1f * scale},
                width, height, {0.96f, 0.97f, 0.98f, 0.50f});
    draw_sprite(ctx, bottom_separator_,
                {cx - 573.0f * scale, top_line_y, 6.0f * scale, 2.2f * scale},
                width, height, {0.96f, 0.97f, 0.98f, 0.72f});
    draw_sprite(ctx, bottom_separator_,
                {cx + 567.0f * scale, top_line_y, 6.0f * scale, 2.2f * scale},
                width, height, {0.96f, 0.97f, 0.98f, 0.72f});

    const float timer_y = 20.0f * scale;
    const float timer_h = 44.5f * scale;
    const float bar_h = 38.0f * scale;
    const float bar_y = timer_y + (timer_h - bar_h) * 0.5f;
    draw_sprite(ctx, timer_center_, {cx - 62.0f * scale, timer_y, 124.0f * scale, timer_h},
                width, height, {0.55f, 0.57f, 0.58f, 0.55f});

    static constexpr std::array<float, 4> score_tint{0.55f, 0.58f, 0.60f, 0.35f};
    static constexpr std::array<float, 4> ally_tint{0.337f, 0.910f, 0.722f, 0.38f};
    static constexpr std::array<float, 4> enemy_tint{1.0f, 0.275f, 0.333f, 0.38f};
    if (data.show_scores) {
        draw_sprite(ctx, score_backing_, {cx - 189.0f * scale, bar_y, 88.0f * scale, bar_h},
                    width, height, score_tint, 0.f, false);
        draw_sprite(ctx, score_backing_, {cx + 101.0f * scale, bar_y, 88.0f * scale, bar_h},
                    width, height, score_tint, 0.f, true);
    }

    const float bar_inner_x = 205.0f * scale;
    const float bar_center_w = 336.0f * scale;
    const float endcap_w = 32.0f * scale;
    // Left (ally) team bar.
    draw_sprite(ctx, top_endpoint_, {cx - bar_inner_x, bar_y, endcap_w, bar_h},
                width, height, ally_tint, 0.f, true);
    draw_sprite(ctx, bottom_separator_, {cx - bar_inner_x - bar_center_w, bar_y, bar_center_w, bar_h},
                width, height, ally_tint);
    draw_sprite(ctx, top_endpoint_, {cx - bar_inner_x - bar_center_w - endcap_w, bar_y, endcap_w, bar_h},
                width, height, ally_tint, 0.f, false);
    // Right (enemy) team bar.
    draw_sprite(ctx, top_endpoint_, {cx + bar_inner_x - endcap_w, bar_y, endcap_w, bar_h},
                width, height, enemy_tint, 0.f, false);
    draw_sprite(ctx, bottom_separator_, {cx + bar_inner_x, bar_y, bar_center_w, bar_h},
                width, height, enemy_tint);
    draw_sprite(ctx, top_endpoint_, {cx + bar_inner_x + bar_center_w, bar_y, endcap_w, bar_h},
                width, height, enemy_tint, 0.f, true);

    const auto draw_team_portraits = [&](const std::vector<HudPortrait>& list, float dir) {
        const float slot_pitch = (336.0f / 5.0f) * scale;
        const float portrait_size = 34.0f * scale;
        const float status_w = 34.0f * scale;
        const float status_h = 3.5f * scale;
        const std::size_t count = std::min<std::size_t>(list.size(), 5);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& p = list[i];
            const float slot_cx = cx + dir * (bar_inner_x + (static_cast<float>(i) + 0.5f) * slot_pitch);
            const auto idx = static_cast<int>(p.kind);
            if (idx >= 1 && idx <= 5) {
                const std::array<float, 4> ptint = p.alive
                    ? std::array<float, 4>{1.0f, 1.0f, 1.0f, 1.0f}
                    : std::array<float, 4>{0.42f, 0.44f, 0.48f, 0.55f};
                draw_sprite(ctx, portraits_[static_cast<std::size_t>(idx - 1)],
                            {slot_cx - portrait_size * 0.5f, bar_y + 1.0f * scale, portrait_size, portrait_size},
                            width, height, ptint);
            }
            const std::array<float, 4> stint = p.alive
                ? std::array<float, 4>{0.96f, 0.98f, 1.0f, 0.95f}
                : std::array<float, 4>{0.18f, 0.20f, 0.24f, 0.55f};
            draw_sprite(ctx, healthbar_,
                        {slot_cx - status_w * 0.5f, bar_y + bar_h - 2.5f * scale, status_w, status_h},
                        width, height, stint);
        }
    };
    draw_team_portraits(data.ally_portraits, -1.0f);
    draw_team_portraits(data.enemy_portraits, 1.0f);

    if (!data.dead) {
        int agent_idx = -1;
        if (data.agent == av::sim::AgentId::jett) agent_idx = 0;
        else if (data.agent == av::sim::AgentId::neon) agent_idx = 1;
        else if (data.agent == av::sim::AgentId::chamber) agent_idx = 2;

        for (int i = 0; i < 4; ++i) {
            const auto& slot = data.abilities[i];
            const float slot_cx = abilities.slot_cx(i);

            if (i < 3) {
                const float separator_width = legacy_ability_layout
                    ? abilities.slot - abilities.charge_width + 2.f * scale
                    : abilities.pitch - abilities.slot;
                draw_sprite(ctx, bottom_separator_,
                            {slot_cx + abilities.slot * .5f - (legacy_ability_layout ? scale : 0.f),
                             abilities.charge_top, separator_width, scale},
                            width, height, {0.90f, 0.93f, 0.95f, 0.64f});
            }

            if (agent_idx >= 0) {
                const float icon_sz = abilities.icon_size;
                std::array<float, 4> tint{0.62f, 0.66f, 0.70f, 0.38f};
                if (slot.active || slot.primed) {
                    tint = {0.34f, 0.94f, 0.72f, 1.0f};
                } else if (slot.available && slot.charges > 0) {
                    tint = {0.96f, 0.97f, 0.98f, 0.96f};
                }
                draw_sprite(ctx, ability_icons_[agent_idx][i],
                            {slot_cx - icon_sz * 0.5f, abilities.icon_cy - icon_sz * 0.5f, icon_sz, icon_sz},
                            width, height, tint);
            }

            // The ultimate pips occupy the charge ornament in the new layout.
            const float ornament_width = legacy_ability_layout ? abilities.charge_width : abilities.slot;
            draw_sprite(ctx, charge_ornament_,
                        {slot_cx - ornament_width * .5f, abilities.charge_top,
                         ornament_width, abilities.charge_height},
                        width, height, {0.88f, 0.91f, 0.94f, slot.available ? 0.60f : 0.30f});
            if (!legacy_ability_layout && i == 3 && slot.max_charges > 1) {
                continue;
            }

            const int segs = std::clamp(i == 3 ? 1 : slot.max_charges, 1, 4);
            for (int s = 0; s < segs; ++s) {
                const bool filled = slot.available && (i == 3 ? slot.charges > 0 : s < slot.charges);
                std::array<float, 4> scol{0.62f, 0.66f, 0.70f, 0.30f};
                if (slot.active || slot.primed) {
                    scol = {0.34f, 0.94f, 0.72f, 0.96f};
                } else if (filled) {
                    scol = {0.94f, 0.96f, 0.98f, 0.92f};
                }
                draw_sprite(ctx, charge_segs_[segs - 1][s],
                            {slot_cx - abilities.charge_width * .5f, abilities.charge_top,
                             abilities.charge_width, abilities.charge_height},
                            width, height, scol);
            }
        }

        if (!data.is_melee) {
            draw_sprite(ctx, ammo_icon_,
                        {cx + 366.f * scale, readout_y - 12.f * scale,
                         24.f * scale, 24.f * scale},
                        width, height, {0.92f, 0.94f, 0.97f, 0.92f});
        }
        if (data.health || data.armor) {
            const float shield_sz = 42.f * scale;
            const std::array<float, 4> shield_rect{
                cx - 400.f * scale - shield_sz * .5f,
                readout_y - shield_sz * .5f,
                shield_sz,
                shield_sz};
            const int armor_val = data.armor.value_or(0);
            const auto type = data.armor ? data.armor_type : IngameHudData::ArmorType::none;
            const bool has_shield_sprites = armor_shield_outline_.view && armor_shield_fill_.view;
            if (has_shield_sprites) {
                std::array<float, 4> fill_col{0.925f, 0.914f, 0.886f, 0.0f};
                std::array<float, 4> stroke_col{0.925f, 0.914f, 0.886f, 0.25f};
                if (type == IngameHudData::ArmorType::heavy) {
                    if (armor_val > 0) {
                        // ArmorHUDElement_CharacterHUD_Standard: DefenderFillColor (7F2F8871) & DefenderStrokeColor (22FFC5).
                        fill_col = {0.184f, 0.533f, 0.443f, 0.50f};
                        stroke_col = {0.133f, 1.000f, 0.773f, 1.00f};
                    } else {
                        // MI_UI_Temp_FillableArmor: Destroyed_Fill_Color & Destroyed_Outline_Color.
                        fill_col = {0.925f, 0.914f, 0.886f, 0.30f};
                        stroke_col = {0.925f, 0.914f, 0.886f, 0.394f};
                    }
                } else if (type == IngameHudData::ArmorType::light) {
                    if (armor_val > 0) {
                        fill_col = {0.925f, 0.914f, 0.886f, 0.22f};
                        stroke_col = {0.925f, 0.914f, 0.886f, 0.92f};
                    } else {
                        fill_col = {0.925f, 0.914f, 0.886f, 0.30f};
                        stroke_col = {0.925f, 0.914f, 0.886f, 0.394f};
                    }
                }
                if (fill_col[3] > 0.0f) {
                    draw_sprite(ctx, armor_shield_fill_, shield_rect, width, height, fill_col);
                }
                draw_sprite(ctx, armor_shield_outline_, shield_rect, width, height, stroke_col);
            } else if (data.armor) {
                const std::array<float, 4> fallback_col =
                    type == IngameHudData::ArmorType::heavy && armor_val > 0
                        ? std::array<float, 4>{0.133f, 1.000f, 0.773f, 0.92f}
                        : std::array<float, 4>{0.94f, 0.96f, 0.98f, 0.88f};
                draw_sprite(ctx, armor_icon_,
                            {cx - 417.f * scale, readout_y - 17.f * scale,
                             34.f * scale, 34.f * scale},
                            width, height, fallback_col);
            }
        }

        // Right-edge weapon inventory column.
        for (std::size_t i = 0; i < data.weapons.size(); ++i) {
            const auto& slot = data.weapons[i];
            const auto& row = wcol.rows[i];
            const float row_alpha = (slot.equipped ? 1.0f : 0.45f) * wcol.column_alpha;
            if (weapon_ornament_.view) {
                const float orn_w = 14.f * scale;
                const float orn_h = std::max(row.icon_h, 30.f * scale);
                draw_sprite(ctx, weapon_ornament_,
                            {wcol.line_x - orn_w * .5f, row.cy - orn_h * .5f, orn_w, orn_h},
                            width, height, {1.f, 1.f, 1.f, row_alpha});
            }
            if (const auto* icon = find_weapon_icon(slot.weapon_id)) {
                const float aspect = icon->height > 0
                    ? static_cast<float>(icon->width) / static_cast<float>(icon->height)
                    : 3.66f;
                const float max_w = slot.equipped ? 150.f * scale : 104.f * scale;
                const float icon_w = std::min(max_w, row.icon_h * aspect);
                const float icon_h = icon_w / aspect;
                draw_sprite(ctx, *icon,
                            {wcol.icon_right - icon_w, row.cy - icon_h * .5f, icon_w, icon_h},
                            width, height, {1.f, 1.f, 1.f, row_alpha});
            }
        }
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
    draw_shot_error(*dl, f_small, data, static_cast<float>(width), scale);
    draw_angle_aids(*dl, data, {width * .5f, height * .5f}, scale);

    // Minimap enemy dots.
    if (has_map_) {
        const float radius_px = 135.f * scale;
        const float mm_cx = 12.f * scale + 140.f * scale;
        const float mm_cy = 40.f * scale + 140.f * scale;
        dl->AddCircle({mm_cx, mm_cy}, 140.f * scale, IM_COL32(224, 230, 234, 120), 96, 1.4f * scale);
        constexpr float view_radius_meters = 90.f;
        const float cos_y = std::cos(data.player_yaw);
        const float sin_y = std::sin(data.player_yaw);
        for (const auto& p : data.pulses) {
            const float dx = p.x - data.player_x;
            const float dz = p.z - data.player_z;
            const float right_m = dx * cos_y - dz * sin_y;
            const float fwd_m = -dx * sin_y - dz * cos_y;
            float nx = right_m / view_radius_meters;
            float ny = -fwd_m / view_radius_meters;
            const float len = std::hypot(nx, ny);
            if (len > 0.92f && len > 1e-4f) {
                nx = nx / len * 0.92f;
                ny = ny / len * 0.92f;
            }
            const ImVec2 pt(mm_cx + nx * radius_px, mm_cy + ny * radius_px);
            const float phase = std::fmod(std::max(0.f, p.age_seconds), 1.0f);
            const float fade = 1.0f - phase;
            const auto alpha = static_cast<int>(std::clamp(fade * 200.f, 0.f, 255.f));
            const ImU32 col = p.enemy ? IM_COL32(255, 70, 85, alpha) : IM_COL32(86, 232, 184, alpha);
            if (p.radius_meters > 0.f) {
                const float area_px = (p.radius_meters / view_radius_meters) * radius_px;
                dl->AddCircleFilled(pt, area_px, IM_COL32(255, 70, 85, 36), 32);
                dl->AddCircle(pt, area_px * (0.65f + 0.5f * phase), col, 32, 1.5f * scale);
            } else {
                dl->AddCircle(pt, (4.f + 12.f * phase) * scale, col, 24, 1.6f * scale);
            }
        }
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
            const bool numbered = m.order > 0;
            // port: app/site/next/js/OkAdunfX.js:950 (f() circular minimap bot order dots) @91eb5be
            const float r_dot = (numbered ? (clamped ? 5.8f : 6.8f) : (clamped ? 3.8f : 4.5f)) * scale;
            const ImU32 col = m.enemy ? IM_COL32(255, 70, 85, 240) : IM_COL32(86, 232, 184, 240);
            dl->AddCircleFilled(pt, r_dot + 1.2f * scale, IM_COL32(10, 12, 16, 200), 16);
            dl->AddCircleFilled(pt, r_dot, col, 16);
            if (numbered) {
                const auto label = std::format("{}", m.order);
                draw_centered_text(dl, f_small, 9.5f * scale, pt,
                                   IM_COL32(255, 255, 255, 255), label.c_str());
            }
        }
    }

    // Top-center timer and score readouts, 22/28 pt in the UMG reference.
    const float top_center_y = 42.25f * scale;
    const int total_sec = std::max(0, static_cast<int>(std::floor(data.timer_seconds)));
    const auto timer_str = std::format("{}:{:02d}", total_sec / 60, total_sec % 60);
    draw_centered_text(dl, f_med, 28.f * scale, {cx, top_center_y}, IM_COL32(250, 251, 252, 250),
                       timer_str.c_str());

    if (data.waves) {
        const auto text = wave_hud_text(*data.waves);
        const bool done = data.waves->phase == av::sim::DrillWaves::Phase::done;
        const bool gap = data.waves->phase == av::sim::DrillWaves::Phase::gap;
        const float top = 100.f * scale, half = 70.f * scale;
        dl->AddRectFilled({cx - half, top}, {cx + half, top + 65.f * scale}, IM_COL32(9, 11, 15, 209));
        dl->AddRectFilled({cx - half, top}, {cx + half, top + 3.f * scale},
            done ? IM_COL32(93, 252, 176, 255) : gap ? IM_COL32(255, 255, 255, 128) : IM_COL32(255, 70, 85, 255));
        draw_centered_text(dl, f_small, 12.f * scale, {cx, top + 17.f * scale},
                           gap ? IM_COL32(255, 255, 255, 255) : IM_COL32(152, 161, 169, 255), text.label.c_str());
        draw_centered_text(dl, f_med, 26.f * scale, {cx, top + 43.f * scale},
                           done ? IM_COL32(93, 252, 176, 255) : IM_COL32(255, 255, 255, gap ? 179 : 255), text.value.c_str());
        if (!text.sub.empty()) draw_centered_text(dl, f_small, 11.f * scale,
            {cx, top + 76.f * scale}, IM_COL32(214, 217, 223, 255), text.sub.c_str());
    }

    if (data.show_scores) {
        const auto left_str = std::format("{}", data.left_score);
        draw_centered_text(dl, f_med, 22.f * scale, {cx - 145.0f * scale, top_center_y},
                           IM_COL32(246, 248, 250, 245), left_str.c_str());
        const auto right_str = std::format("{}", data.right_score);
        draw_centered_text(dl, f_med, 22.f * scale, {cx + 145.0f * scale, top_center_y},
                           IM_COL32(246, 248, 250, 245), right_str.c_str());
    }

    if (!data.dead) {
        // Bottom readouts: health right edge, armor shield left, ammo right edge.
        if (data.health) {
            const auto hp_str = std::format("{}", std::max(0, *data.health));
            draw_right_text(dl, f_big, 36.f * scale, {cx - 320.f * scale, readout_y},
                            *data.health <= 25 ? IM_COL32(255, 86, 98, 255) : IM_COL32(246, 248, 250, 250),
                            hp_str.c_str());
        }
        if (data.health || data.armor) {
            const int armor_val = data.armor.value_or(0);
            const auto ar_str = std::format("{}", armor_val);
            const ImU32 ar_col = data.armor && armor_val > 0
                ? IM_COL32(236, 240, 244, 245)
                : IM_COL32(236, 233, 226, 110);
            draw_centered_text(dl, f_small, 14.f * scale,
                               {cx - 400.f * scale, readout_y - 2.f * scale},
                               ar_col, ar_str.c_str());
        }

        // Ability key labels and ult points.
        for (int i = 0; i < 4; ++i) {
            const auto& slot = data.abilities[i];
            const float slot_cx = abilities.slot_cx(i);

            if (i == 3 && slot.max_charges > 1) {
                const int count = std::min(slot.max_charges, 8);
                const float pip_step = 8.5f * scale;
                const float pip_x0 = slot_cx - (count - 1) * pip_step * 0.5f;
                const float pip_y = abilities.pip_cy;
                const float pr = 2.6f * scale;
                for (int p = 0; p < count; ++p) {
                    const float px = pip_x0 + p * pip_step;
                    const bool lit = slot.available && p < slot.charges;
                    const ImU32 pcol = slot.active ? IM_COL32(86, 232, 184, 245)
                                     : lit ? IM_COL32(236, 242, 246, 235)
                                           : IM_COL32(120, 128, 138, 90);
                    const ImVec2 d[4] = {{px, pip_y - pr}, {px + pr, pip_y}, {px, pip_y + pr}, {px - pr, pip_y}};
                    dl->AddConvexPolyFilled(d, 4, pcol);
                }
            }

            draw_centered_text(dl, f_small, 10.f * scale,
                               {slot_cx, abilities.key_cy},
                               slot.available ? IM_COL32(230, 236, 242, 230) : IM_COL32(160, 168, 178, 120),
                               slot.key.c_str());
        }

        // Right ammo readout.
        if (data.is_melee) {
            draw_centered_text(dl, f_med, 28.f * scale,
                               {cx + 374.f * scale, readout_y},
                               IM_COL32(220, 226, 232, 210), "--");
        } else {
            const auto mag_str = std::format("{}", std::max(0, data.magazine));
            draw_right_text(dl, f_big, 36.f * scale,
                            {cx + 361.f * scale, readout_y},
                            data.magazine <= 5 ? IM_COL32(255, 198, 72, 255) : IM_COL32(246, 248, 250, 250),
                            mag_str.c_str());
            const auto res_str = std::format("{}", std::max(0, data.reserve));
            draw_right_text(dl, f_small, 16.f * scale,
                            {cx + 416.f * scale, readout_y},
                            IM_COL32(220, 226, 234, 220), res_str.c_str());
        }

        // Right-edge weapon inventory column text, ornament fallback, keybind and diamond.
        for (std::size_t i = 0; i < data.weapons.size(); ++i) {
            const auto& slot = data.weapons[i];
            const auto& row = wcol.rows[i];
            const float row_alpha = (slot.equipped ? 1.0f : 0.45f) * wcol.column_alpha;
            if (slot.equipped && wcol.flash > 0.f) {
                const int wash_a = static_cast<int>(36.f * wcol.flash * wcol.column_alpha);
                dl->AddRectFilled({wcol.icon_right - 154.f * scale, row.top - 2.f * scale},
                                  {wcol.right_edge, row.top + row.total_h + 2.f * scale},
                                  IM_COL32(255, 255, 255, wash_a), 2.f * scale);
            }
            if (!weapon_ornament_.view) {
                const int line_a = static_cast<int>(190.f * row_alpha);
                dl->AddLine({wcol.line_x, row.cy - row.icon_h * .45f},
                            {wcol.line_x, row.cy + row.icon_h * .45f},
                            IM_COL32(240, 244, 248, line_a), 1.5f * scale);
            }
            const auto* icon = find_weapon_icon(slot.weapon_id);
            const auto name_upper = upper_ascii(
                slot.display_name.empty() ? slot.weapon_id : slot.display_name);
            if (!icon) {
                const int text_a = static_cast<int>(235.f * row_alpha);
                draw_right_text(dl, f_med, (slot.equipped ? 16.f : 12.f) * scale,
                                {wcol.icon_right, row.cy},
                                IM_COL32(248, 250, 252, text_a), name_upper.c_str());
            }
            if (!slot.keybind.empty()) {
                const int key_a = static_cast<int>(235.f * row_alpha);
                draw_centered_text(dl, f_small, (slot.equipped ? 14.f : 12.f) * scale,
                                   {wcol.key_x, row.cy},
                                   IM_COL32(246, 248, 250, key_a), slot.keybind.c_str());
            }
            const float dr = (slot.equipped ? 4.4f : 3.0f) * scale;
            const int d_a = static_cast<int>((slot.equipped ? 230.f : 185.f) * row_alpha);
            const ImVec2 diamond[4]{
                {wcol.diamond_x, row.cy - dr},
                {wcol.diamond_x + dr, row.cy},
                {wcol.diamond_x, row.cy + dr},
                {wcol.diamond_x - dr, row.cy},
            };
            dl->AddConvexPolyFilled(diamond, 4, IM_COL32(248, 250, 252, d_a));

            if (slot.equipped) {
                const int name_a = static_cast<int>(235.f * wcol.column_alpha);
                if (icon) {
                    draw_right_text(dl, f_med, 13.f * scale,
                                    {wcol.icon_right, row.top + row.icon_h + 7.f * scale},
                                    IM_COL32(250, 252, 255, name_a), name_upper.c_str());
                }
                if (!slot.skin_name.empty()) {
                    const auto skin_upper = upper_ascii(slot.skin_name);
                    const int skin_a = static_cast<int>(170.f * wcol.column_alpha);
                    draw_right_text(dl, f_small, 10.f * scale,
                                    {wcol.icon_right, row.top + row.icon_h + 21.f * scale},
                                    IM_COL32(226, 232, 238, skin_a), skin_upper.c_str());
                }
            }
        }
    }

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    ImGui::SetCurrentContext(previous);
}

} // namespace aimval
