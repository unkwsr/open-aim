#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace av {

// Visual and audio equip selection only. A fresh purchase and the first
// ability acquisition each get a full appearance; ordinary reselects do not.
struct TourDeForcePresentation {
    void purchase(std::string_view weapon, std::uint32_t equip_count) {
        if (weapon == "tourdeforce") initial_ = equip_count;
    }

    void ability_equip(std::string_view active_ability_weapon, std::uint32_t equip_count) {
        if (active_ability_weapon == "tourdeforce" && !ability_seen_) {
            ability_seen_ = true;
            initial_ = equip_count;
        }
    }

    [[nodiscard]] bool initial(std::string_view weapon, std::uint32_t equip_count) const {
        return weapon == "tourdeforce" && initial_ && *initial_ == equip_count;
    }

private:
    std::optional<std::uint32_t> initial_;
    bool ability_seen_{};
};

} // namespace av
