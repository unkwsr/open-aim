#pragma once

#include <algorithm>
#include <cmath>
#include <string_view>

// port: app/site/next/js/BiMsX6Xn.js (zb, Vb, Sa, Kt) and app/site/next/js/Hwnlm6zD.js (the
// game shell: --game-frame-w/h, --game-stretch-x, --game-hud-stretch above 1.005) with
// app/theme-esports.css (VALORANT stretch scales the stage column by --game-hud-stretch).
struct ScreenLayout {
    // The game frame as a fraction of the window; the rest is black bars.
    double width{1}, height{1};
    // Aspect the 3D camera renders with.
    double camera_aspect{16. / 9.};
    // Horizontal stretch of the crosshair and sights inside the stage column.
    double stretch_x{1};
    // Horizontal stretch of the whole stage column (world and HUD).
    double hud_stretch{1};
};

inline constexpr double screen_aspect_16_9 = 16. / 9.;

// screen_aspect: the window; resolution_aspect: the chosen resolution, or the window for native.
[[nodiscard]] inline ScreenLayout screen_layout(double screen_aspect, double resolution_aspect,
                                                std::string_view method, std::string_view scaling)
{
    const auto valid = [](double v) { return std::isfinite(v) && v > 0 ? v : screen_aspect_16_9; };
    const double r = valid(screen_aspect), s = valid(resolution_aspect);
    double a = 1, o = 1;
    if (scaling == "fit") {
        if (s < r) a = s / r;
        else o = r / s;
    }
    double c = 1, l = 1;
    if (method == "letterbox") {
        // Requested change from the web (which bars a narrow resolution top and bottom inside
        // a stretched 16:9 view): the resolution keeps its own shape, bars on the left and
        // right (top and bottom for a wider one), nothing stretched.
        a = o = 1;
        if (s < r) c = s / r;
        else l = r / s;
    }
    const double u = a * c, f = o * l;
    const double A = method == "valorant" ? screen_aspect_16_9 : s;
    // aim-fill-stretch-hud: Fill + Stretch to fill stretches the HUD with the world.
    const double H = r * u / f / s;
    const bool W = method == "fill" && H > 1.005;
    ScreenLayout out;
    out.width = u;
    out.height = f;
    out.camera_aspect = A;
    out.stretch_x = method == "valorant" || W ? 1 : r * u / f / A;
    out.hud_stretch = method == "valorant" || W ? H : 1;
    return out;
}

// The shell sets --game-hud-stretch only above 1.005.
[[nodiscard]] inline double applied_hud_stretch(const ScreenLayout& layout)
{
    return layout.hud_stretch > 1.005 ? layout.hud_stretch : 1;
}
