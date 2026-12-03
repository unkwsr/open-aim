#pragma once

#include "av/core/file_layers.hpp"
#include "drill_session.hpp"

#include <array>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aimval {

// Bottom center kill banner. The icon textures are extracted from VALORANT into the ignored
// assets layer (ui/killbanner/<family>/); a missing family falls back to the default set.
class KillBanner {
public:
    KillBanner(ID3D11Device*, const std::filesystem::path& root);

    // True when the default icon set resolved at construction.
    [[nodiscard]] bool available() const { return available_; }

    // Pops in, holds and fades one icon per kill; timings come from data/render/hit-fx.json.
    void draw(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width, unsigned height,
              std::span<const DrillKillEvent> kills, double seconds, std::string_view skin);

private:
    struct Sprite {
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        unsigned width{}, height{};
    };
    struct Family {
        std::string id;
        bool loaded{};
        std::vector<Sprite> tiers;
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
        std::array<float, 3> padding{};
    };

    [[nodiscard]] unsigned family_for(std::string_view skin);
    void load(Family& family);
    void add(const std::filesystem::path& file, Sprite& sprite);
    void draw_sprite(ID3D11DeviceContext*, ID3D11RenderTargetView*, unsigned width,
                     unsigned height, const Sprite&, std::array<float, 4> rect,
                     std::array<float, 4> tint, float opacity);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    std::filesystem::path root_;
    av::FileLayers layers_;
    std::string directory_{"ui/killbanner"};
    std::string default_family_{"default"};
    std::vector<std::pair<std::string, std::string>> skin_families_;
    std::vector<Family> families_;
    std::vector<Entry> active_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    std::array<float, 4> tint_{1, 1, 1, 1};
    double pop_seconds_{.12}, hold_seconds_{.55}, fade_seconds_{.25};
    float scale_from_{.55f}, scale_overshoot_{1.08f}, scale_rest_{1};
    float height_fraction_{.17f}, bottom_fraction_{.1f};
    float headshot_scale_{.42f}, headshot_offset_x_{.3f}, headshot_offset_y_{.58f};
    unsigned max_live_{2};
    bool available_{};
};

}
