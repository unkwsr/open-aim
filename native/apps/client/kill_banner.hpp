#pragma once

#include "av/core/file_layers.hpp"
#include "drill_session.hpp"

#include <array>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aimval {

// Bottom center kill banner. The icon textures are extracted from VALORANT into the ignored
// assets layer (ui/killbanner/<family>/); a missing family falls back to the default set.
// Colors, layer order and widget animation timing come from data/ui/killbanner.json.
class KillBanner {
public:
    KillBanner(ID3D11Device*, const std::filesystem::path& root);

    // True when the default icon set resolved at construction.
    [[nodiscard]] bool available() const { return available_; }

    // Pops in, holds and fades one banner per kill; timings come from data/ui/killbanner.json.
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
              std::span<const DrillKillEvent> kills, double seconds, std::string_view skin);

private:
    struct Sprite {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        unsigned width{}, height{};
    };
    struct Config {
        std::array<float, 3> primary{1, 1, 1};
        bool frame_primary{true};
        bool ring_primary{true};
        bool pip_primary{false};
        bool emblem_primary{false};
        bool has_ring{true};
        bool has_pip{true};
        std::string headshot{"default/headshot.png"};
        float pip_radius_fraction{.539f};
        float headshot_offset_x{0.f};
        float headshot_offset_y{1.02f};
    };
    struct Family {
        std::string id;
        bool loaded{};
        Config config;
        std::vector<Sprite> tiers;
        Sprite frame;
        Sprite ring;
        Sprite pip;
        Sprite headshot;
    };
    struct Entry {
        unsigned family{};
        unsigned tier{1};
        bool headshot{};
        double born{};
    };
    struct Constants {
        std::array<float, 4> rect{};
        std::array<float, 4> tint{};
        float opacity{1};
        float rotation{0};
        int atlas_cell{-1};
        float padding{};
    };

    [[nodiscard]] unsigned family_for(std::string_view skin);
    [[nodiscard]] Config config_for(std::string_view id) const;
    void load_config(const std::filesystem::path& root);
    void load(Family& family);
    bool add(const std::filesystem::path& file, Sprite& sprite);
    bool add_first(const std::filesystem::path& first, const std::filesystem::path& second,
                   Sprite& sprite);
    void draw_sprite(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width,
                     unsigned height, const Sprite&, std::array<float, 4> rect,
                     std::array<float, 4> tint, float opacity, float rotation = 0.f, int cell = -1);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    av::FileLayers layers_;
    std::string directory_{"ui/killbanner"};
    std::string default_family_{"default"};
    std::map<std::string, Config> configs_;
    std::vector<std::pair<std::string, std::string>> skin_variants_;
    std::vector<std::pair<std::string, std::string>> skin_families_;
    std::vector<Family> families_;
    std::vector<Entry> active_;
    Sprite banner23_;
    unsigned tier23_{};
    double born23_{-1.}, previous23_{-1.};
    std::string atlas_skin_;
    std::array<double,2> atlas_seconds_{};
    std::array<int,2> atlas_intro_{};
    int atlas_fps_{}, atlas_fade_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;

    // Layout fractions are relative to the banner height.
    std::vector<std::string> layer_order_{"frame", "ring", "pips", "emblem", "headshot"};
    float frame_fraction_{1.f};
    float ring_fraction_{.703f};
    float emblem_width_fraction_{.297f};
    float emblem_height_fraction_{.391f};
    float pip_fraction_{.25f};
    float pip_radius_fraction_{.539f};
    float headshot_scale_{.24f};
    // Banner layers draw at their native texture size times pixel_scale_ at 1080p, so each
    // family keeps its own proportions; bottom_px_ is the gap below the banner at 1080p.
    float pixel_scale_{.586f};
    float bottom_px_{200.f};
    float headshot_offset_x_{};
    float headshot_offset_y_{1.02f};
    unsigned pip_count_{5};
    float height_fraction_{.20f};
    float bottom_fraction_{.1f};

    // UMG IntroAnimation and HeadshotFlicker keys (60000 ticks per second).
    double intro_seconds_{2.108};
    double fade_start_{1.953};
    double fade_seconds_{.155};
    double slide_start_{.05};
    double slide_seconds_{.05};
    float slide_offset_{30.f};
    double wheel_fade_start_{.05};
    double wheel_fade_seconds_{.10};
    float wheel_scale_from_{1.1f};
    double emblem_squash_seconds_{.0175};
    double emblem_squash_min_at_{.00268};
    float emblem_squash_scale_{.6f};
    double headshot_flicker_seconds_{.55};
    double headshot_scale_seconds_{.25};
    float headshot_scale_from_{2.f};
    std::vector<float> badge_bounce_{1.155f, 1.f, 1.106f, 1.f, 1.076f, 1.f, 1.049f, 1.f};
    double badge_bounce_interval_{.05};
    double flicker_interval_{.05};
    double flicker_seconds_{.35};
    unsigned max_live_{1};
    bool available_{};
};

} // namespace aimval
