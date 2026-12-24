#pragma once

#include <array>
#include <set>
#include <string>
#include <string_view>

namespace av::agents {
// An ability is its own item, not the skin of the previous buy slot. Keep an
// older content installation usable without drawing an unrelated rifle.
inline std::array<std::string_view, 2> tour_de_force_models(
    const std::set<std::string, std::less<>>& available)
{
    using namespace std::string_view_literals;
    return {available.contains("tourdeforce") ? "tourdeforce"sv : ""sv,
            available.contains("operator") ? "operator"sv : ""sv};
}
inline std::string_view tour_de_force_pose(const std::set<std::string,std::less<>>& available)
{
    const auto choices=tour_de_force_models(available);
    return choices[0].empty() ? choices[1] : choices[0];
}
} // namespace av::agents
