#include "loadout_rules.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <stdexcept>

namespace aimval {

DrillLoadoutRules DrillLoadoutRules::load(const std::filesystem::path& file)
{
    const auto doc = av::read_json(file);
    DrillLoadoutRules rules;
    rules.sidearms = doc.at("sidearms").get<std::vector<std::string>>();
    rules.secondaryWeapon = doc.at("secondaryWeapon").get<std::string>();
    rules.meleeWeapon = doc.at("meleeWeapon").get<std::string>();
    rules.meleeViewmodel = doc.at("meleeViewmodel").get<std::string>();
    rules.meleeSkin = doc.at("meleeSkin").get<std::string>();
    const auto& ready = doc.at("readySeconds");
    rules.readySeconds = {ready.at("primary").get<double>(), ready.at("secondary").get<double>(),
                          ready.at("melee").get<double>()};
    for (const auto& [weapon, seconds] : doc.at("weaponReadySeconds").items()) {
        rules.weaponReadySeconds.emplace(weapon, seconds.get<double>());
    }
    if (rules.sidearms.empty() || rules.secondaryWeapon.empty() || rules.meleeWeapon.empty() ||
        rules.meleeViewmodel.empty() || rules.meleeSkin.empty() ||
        std::ranges::any_of(rules.readySeconds, [](double seconds) { return !(seconds >= 0); })) {
        throw std::runtime_error("Invalid player-loadout.json");
    }
    return rules;
}

int DrillLoadoutRules::slot_for(std::string_view weapon) const
{
    if (weapon == meleeWeapon || weapon == "knife") return 2;
    return std::ranges::find(sidearms, weapon) != sidearms.end() ? 1 : 0;
}

double DrillLoadoutRules::ready_seconds(int slot, const av::sim::WeaponDefinition& definition) const
{
    if (definition.equipReadySeconds > 0) return definition.equipReadySeconds;
    if (const auto found = weaponReadySeconds.find(definition.id);
        found != weaponReadySeconds.end()) return found->second;
    return readySeconds.at(slot);
}

}
