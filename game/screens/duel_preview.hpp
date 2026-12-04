#pragma once

#include <algorithm>
#include <array>
#include <format>
#include <string>

namespace aimval {

inline constexpr std::array<const char*, 8> duel_color_names{
    "Purple", "Blue", "Cyan", "Green", "Yellow", "Orange", "Pink", "Red"};

inline constexpr std::array<const char*, 8> duel_color_hexes{
    "#B35DFF", "#3DA4F6", "#2EC6D3", "#89CA63", "#DECB37", "#EA8F5B", "#D780DC", "#ED499D"};

// Builds the KAY/O lobby preview markup, falling back to a tinted badge when
// installed builds omit the combat report portrait asset.
[[nodiscard]] inline std::string duel_preview_markup(int color_index, bool has_kayo_icon)
{
    const int idx = std::clamp(color_index, 0, 7);
    const std::string icon = has_kayo_icon
        ? std::format("<img class='duel-preview-icon' src='/ui/hud/combat_report/agent_kayo.png' style='border: 2px solid {};'/>",
                      duel_color_hexes[idx])
        : std::format("<div class='duel-preview-icon duel-preview-badge' style='background-color: {}; border: 2px solid {};'></div>",
                      duel_color_hexes[idx], duel_color_hexes[idx]);
    return std::format(
        "{}<div class='duel-preview-info'><strong>KAY/O</strong><span class='es-soft'>{}</span></div>",
        icon, duel_color_names[idx]);
}

} // namespace aimval
