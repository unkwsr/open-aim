#pragma once

#include "av/sim/weapons.hpp"

#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace aimval {

// Slot and draw-time rules from data/rulesets/player-loadout.json.
struct DrillLoadoutRules {
    std::vector<std::string> sidearms;
    std::array<double, 3> readySeconds{};
    std::map<std::string, double, std::less<>> weaponReadySeconds;
    std::string secondaryWeapon, meleeWeapon, meleeViewmodel, meleeSkin;

    [[nodiscard]] static DrillLoadoutRules load(const std::filesystem::path& file);
    [[nodiscard]] int slot_for(std::string_view weapon) const;
    [[nodiscard]] double ready_seconds(int slot, const av::sim::WeaponDefinition&) const;
};

}
