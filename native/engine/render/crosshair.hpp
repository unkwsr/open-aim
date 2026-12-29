#pragma once

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;

namespace av {

struct CrosshairInput {
    float movement_error_px{};
    float firing_error_px{};
    float fade{}; // 0 keeps the upper inner line; 1 hides it.
    float spread_px{};
    float scope{};
    float stretch{1};
    bool ads{};
    bool warden_scope{};
    bool tour_scope{};
    // The held skin. Its own zoomed scope picture (aim-ads/scope/<skin>.png) replaces the plain Warden's.
    std::string scope_skin;
    bool shotgun{};
    bool spectating{};
    bool hit{};
    // ads-crosshair-follow-v1: screen-fraction shift (OkAdunfX.js translate3d(x*100%, y*100%)).
    float offset_x{};
    float offset_y{};
};

struct CrosshairRect {
    std::array<float, 4> bounds;
    std::array<float, 4> color;
};

[[nodiscard]] std::vector<CrosshairRect> crosshair_rects(const nlohmann::json& profile,
                                                         const CrosshairInput& input);
[[nodiscard]] bool sniper_scope(std::wstring_view id);

class Crosshair {
public:
    Crosshair(ID3D11Device* device, const std::filesystem::path& root, bool scope_texture);
    ~Crosshair();

    void draw(ID3D11DeviceContext* context, ID3D11RenderTargetView* target,
              unsigned width, unsigned height, const nlohmann::json& profile,
              const CrosshairInput& input);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
