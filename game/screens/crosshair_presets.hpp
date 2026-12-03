#pragma once

#include <nlohmann/json.hpp>

namespace aimval {

struct CrosshairPreset {
    const char* name;
    int color, length, thickness, offset;
};

inline constexpr CrosshairPreset crosshair_presets[]{
    {"TenZ", 5, 4, 2, 2},
    {"Demon1", 0, 0, 2, 0},
    {"Aspas", 1, 3, 2, 2},
    {"Yay", 0, 4, 2, 0},
    {"Classic", 0, 4, 2, 2},
};

inline nlohmann::json preset_settings(const CrosshairPreset& preset)
{
    const bool dot = preset.length == 0;
    return {
        {"colorIndex", preset.color}, {"outlines", dot},
        {"outlineThickness", 1}, {"outlineOpacity", .5},
        {"centerDot", dot}, {"centerDotThickness", 2}, {"centerDotOpacity", 1},
        {"innerLines", !dot}, {"innerLength", preset.length},
        {"innerThickness", preset.thickness}, {"innerOffset", preset.offset},
        {"innerOpacity", 1}, {"innerVerticalSeparate", false},
        {"innerMovementError", false}, {"innerFiringError", false},
        {"outerLines", false}, {"overrideErrorOffset", true}, {"fadeWithFiringError", false},
    };
}

}
