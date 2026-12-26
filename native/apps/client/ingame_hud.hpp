#pragma once

#include "player_settings.hpp"
#include "ingame_hud_data.hpp"

#include "av/core/file_layers.hpp"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <d3d11.h>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include <wrl/client.h>

struct ImGuiContext;
struct ImFont;
struct ImDrawList;

namespace aimval {

// In-game HUD: top-left rotating minimap (from content/maps/<id>.pack), top-center
// timer and score wings, and bottom-center health, ability bar and ammo readout.
class IngameHud {
public:
    IngameHud(ID3D11Device*, const std::filesystem::path& root);
    ~IngameHud();
    IngameHud(const IngameHud&) = delete;
    IngameHud& operator=(const IngameHud&) = delete;

    void set_map(std::string_view map_id);
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
              const IngameHudData&);

private:
    struct Sprite {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        unsigned width{}, height{};
    };
    struct SpriteConstants {
        std::array<float, 4> rect{};
        std::array<float, 4> tint{};
        std::array<float, 4> xform{}; // x = cos(angle), y = sin(angle)
    };
    struct MinimapConstants {
        std::array<float, 4> rect{};      // center x, center y, half w, half h (NDC)
        std::array<float, 4> player_uv{}; // u0, v0, cos(yaw), sin(yaw)
        std::array<float, 4> scale_uv{};  // radius_m * scaleU, radius_m * scaleV, 0, 0
    };

    void load_sprites();
    // silhouette: every visible pixel turns white (the kill feed's guns).
    bool load_sprite(const std::filesystem::path& file, Sprite& out, bool silhouette = false);
    void draw_sprite(ID3D11DeviceContext*, const Sprite&, std::array<float, 4> rect_px,
                     unsigned screen_w, unsigned screen_h, std::array<float, 4> tint,
                     float angle_rad = 0.f, bool flip_x = false);
    void draw_minimap(ID3D11DeviceContext*, unsigned width, unsigned height,
                      const IngameHudData&, float scale);
    // web-hud-v1: the web round's HUD layout (default). AIMVAL_HUD_STYLE=valorant keeps the old one.
    void draw_web(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
                  const IngameHudData&);
    void draw_web_minimap_image(ID3D11DeviceContext*, unsigned width, unsigned height,
                                const IngameHudData&, float left, float top, float size);

    ImFont* font_web_{};     // labels and sentences
    ImFont* font_number_{};  // the big counters; null without data/ui/fonts
    ImFont* font_display_{}; // names and headlines; null without data/ui/fonts
    // buy-menu-v2: drawing in buy_menu.hpp.
    void load_buy_data();
    void draw_kill_feed(ImDrawList*, float width, float height, const IngameHudData&);
    // kill-feed-v1: agent id -> face, read the first time that agent shows up (empty = no picture).
    std::unordered_map<std::string, Sprite> feed_faces_;
    const Sprite& feed_face(const std::string& agent);
    std::unordered_map<std::string, Sprite> feed_guns_;
    const Sprite& feed_gun(const std::string& weapon);
    void draw_buy_menu(ImDrawList*, float width, float height, const BuyMenuHud&);
    std::unordered_map<std::string, BuyStats> buy_stats_;
    std::unordered_map<std::string, BuyArmor> buy_armor_;

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    std::filesystem::path root_;
    av::FileLayers layers_;

    ImGuiContext* imgui_{};
    ImFont* font_big_{};
    ImFont* font_med_{};
    ImFont* font_small_{};

    Microsoft::WRL::ComPtr<ID3D11VertexShader> sprite_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> sprite_ps_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> minimap_vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> minimap_ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> sprite_cb_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> minimap_cb_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> minimap_sampler_;

    Sprite ammo_icon_;
    Sprite player_arrow_;
    Sprite minimap_backing_;
    Sprite bottom_outline_;
    Sprite bottom_separator_;
    Sprite charge_ornament_;
    Sprite top_ornament_;
    Sprite top_endpoint_;
    Sprite score_backing_;
    Sprite timer_center_;
    Sprite armor_shield_outline_;
    Sprite armor_shield_fill_;
    Sprite healthbar_;
    Sprite armor_icon_;
    // Indexed by HudPortraitKind: 0=jett, 1=neon, 2=chamber, 3=kayo, 4=bot, 5=reyna, 6=iso, 7=raze, 8=cypher, 9=hush.
    std::array<Sprite, 11> portraits_;
    // web-hud-v1 minimap face (OkAdunfX.js aimFace()): 0=jett-head.png, 1..7 = faces/<agent>.png.
    std::array<Sprite, 9> minimap_faces_;
    Sprite weapon_ornament_;
    std::unordered_map<std::string, Sprite> weapon_icons_;
    // charge_segs_[count - 1][idx] for count in 1..4.
    std::array<std::array<Sprite, 4>, 4> charge_segs_;
    // Indexed by [agent: 0=jett, 1=neon, 2=chamber, 3=reyna, 4=iso, 5=raze, 6=cypher][slot: 0=C, 1=Q, 2=E, 3=X].
    std::array<std::array<Sprite, 4>, 8> ability_icons_;

    std::string loaded_map_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> map_srv_;
    double scale_u_{1.0}, offset_u_{0.0}, scale_v_{1.0}, offset_v_{0.0};
    bool has_map_{};
};

} // namespace aimval
