#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>

namespace av::anim {

enum class Region { body, head, leg };
enum class Side { front, back, left, right };
struct HitCue {
    std::uint64_t serial{};
    Region region{Region::body};
    float from_x{}, from_z{}; // World-space direction toward the source, not bullet travel.
};

inline Side side(const HitCue& h, float yaw) noexcept
{
    const float sn = std::sin(yaw), cs = std::cos(yaw);
    const float front = h.from_x * sn + h.from_z * cs;
    const float left = h.from_x * cs - h.from_z * sn;
    if (!std::isfinite(front) || !std::isfinite(left)) return Side::front;
    if (std::abs(front) >= std::abs(left)) return front < 0.f ? Side::back : Side::front;
    return left < 0.f ? Side::right : Side::left;
}

// Names are not uniform in the export. There is no Head_Front_Alt_01.
inline std::string_view reaction(Region region, Side direction, unsigned variation) noexcept
{
    static constexpr std::string_view names[12][3]{
        {"TP_Core_HitReact_Body_Front_UB", "TP_Core_HitReact_Body_Front_Alt_01_UB", "TP_Core_HitReact_Body_Front_Alt_02_UB"},
        {"TP_Core_HitReact_Body_Back_UB", "TP_Core_HitReact_Body_Back_Alt1_UB", "TP_Core_HitReact_Body_Back_Alt2_UB"},
        {"TP_Core_HitReact_Body_Left_UB", "TP_Core_HitReact_Body_Left_Alt1_UB", "TP_Core_HitReact_Body_Left_Alt2_UB"},
        {"TP_Core_HitReact_Body_Right_UB", "TP_Core_HitReact_Body_Right_Alt1_UB", "TP_Core_HitReact_Body_Right_Alt2_UB"},
        {"TP_Core_HitReact_Head_Front_UB", "TP_Core_HitReact_Head_Front_Alt_02_UB", {}},
        {"TP_Core_HitReact_Head_Back_UB", "TP_Core_HitReact_Head_Back_Alt1_UB", "TP_Core_HitReact_Head_Back_Alt2_UB"},
        {"TP_Core_HitReact_Head_Left_UB", "TP_Core_HitReact_Head_Left_Alt1_UB", "TP_Core_HitReact_Head_Left_Alt2_UB"},
        {"TP_Core_HitReact_Head_Right_UB", "TP_Core_HitReact_Head_Right_Alt1_UB", "TP_Core_HitReact_Head_Right_Alt2_UB"},
        {"TP_Core_HitReact_Leg_Front", "TP_Core_HitReact_Leg_Front_Alt_01", "TP_Core_HitReact_Leg_Front_Alt_02"},
        {"TP_Core_HitReact_Leg_Back", "TP_Core_HitReact_Leg_Back_Alt1", "TP_Core_HitReact_Leg_Back_Alt2"},
        {"TP_Core_HitReact_Leg_Left", "TP_Core_HitReact_Leg_Left_Alt1", "TP_Core_HitReact_Leg_Left_Alt2"},
        {"TP_Core_HitReact_Leg_Right", "TP_Core_HitReact_Leg_Right_Alt1", "TP_Core_HitReact_Leg_Right_Alt2"},
    };
    const auto& group = names[static_cast<unsigned>(region) * 4 + static_cast<unsigned>(direction)];
    return group[variation % (group[2].empty() ? 2 : 3)];
}
} // namespace av::anim
