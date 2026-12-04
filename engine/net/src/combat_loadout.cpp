#include "av/net/combat_loadout.hpp"

#include "av/core/json.hpp"
#include "av/net/moves.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace av::net {

PlayerLoadoutRules PlayerLoadoutRules::load(const std::filesystem::path& file)
{
    const auto doc = read_json(file);
    PlayerLoadoutRules rules;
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

int PlayerLoadoutRules::slot_for(std::string_view weapon) const
{
    if (weapon == meleeWeapon || weapon == "knife") return 2;
    return std::ranges::find(sidearms, weapon) != sidearms.end() ? 1 : 0;
}

double PlayerLoadoutRules::ready_seconds(int slot, const sim::WeaponDefinition& definition) const
{
    if (definition.equipReadySeconds > 0) return definition.equipReadySeconds;
    if (const auto found = weaponReadySeconds.find(definition.id);
        found != weaponReadySeconds.end()) return found->second;
    return readySeconds.at(slot);
}

CombatLoadout::CombatLoadout(const sim::WeaponRules& weapons, const PlayerLoadoutRules& rules)
    : weapons_(&weapons), rules_(&rules)
{
}

void CombatLoadout::reset(std::string_view start)
{
    active_ = rules_->slot_for(start);
    slots_ = {nullptr, &weapons_->weapon(rules_->secondaryWeapon), &weapons_->weapon(rules_->meleeWeapon)};
    slots_[active_] = &weapons_->weapon(start);
    start_ = weapon().id;
    for (std::size_t i = 0; i < slots_.size(); ++i) {
        magazines_[i] = slots_[i] ? slots_[i]->magazineSize : 0;
    }
    gun_ = sim::equip_weapon(weapon());
}

bool CombatLoadout::select(int slot)
{
    if (slot < 0 || slot >= static_cast<int>(slots_.size()) || slot == active_ || !slots_[slot])
        return false;
    magazines_[active_] = gun_.magazine;
    active_ = slot;
    gun_ = sim::equip_weapon(weapon());
    gun_.magazine = magazines_[slot];
    gun_.equipReadyTick = std::llround(rules_->ready_seconds(slot, weapon()) / sim::tick_seconds);
    return true;
}

void CombatLoadout::aim(std::uint32_t buttons)
{
    sim::update_weapon_zoom(gun_, weapon(), requested_zoom(buttons));
}

std::optional<sim::WeaponShot> CombatLoadout::advance(const sim::PlayerInput& input,
    const sim::PlayerState& player, sim::Vec3 eye, sim::ShotRandom& random, bool frozen)
{
    sim::WeaponInput fire;
    fire.fire = input.shotCount != 0 && !(input.buttons & burstViewButton);
    fire.alternate = (input.buttons & alternateButton) != 0;
    fire.reload = (input.buttons & reloadButton) != 0;
    fire.crouchHeld = (input.buttons & static_cast<std::uint32_t>(sim::MoveButton::crouch)) != 0;
    fire.blocked = frozen;
    return sim::step_weapon(gun_, weapon(), fire, player, eye, random);
}

WeaponSnapshot CombatLoadout::snapshot() const
{
    const auto remaining = [&](std::int64_t end) {
        return static_cast<std::uint16_t>(std::clamp<std::int64_t>(end - gun_.tick, 0, 65535));
    };
    std::uint32_t magazines = 0;
    for (int i = 0; i < static_cast<int>(slots_.size()); ++i)
        magazines |= static_cast<std::uint32_t>(i == active_ ? gun_.magazine : magazines_[i]) << (8 * i);
    return {static_cast<std::uint8_t>(gun_.stance), static_cast<std::uint8_t>(active_ + 1),
        static_cast<std::uint8_t>(gun_.zoomLevel), static_cast<std::uint8_t>(gun_.burstRemaining),
        static_cast<std::uint16_t>(gun_.magazine),
        static_cast<std::uint16_t>(std::lround(std::clamp(gun_.adsAmount, 0.0, 1.0) * 65535)),
        remaining(gun_.reloadEndTick), remaining(gun_.equipReadyTick), remaining(gun_.zoomUnlockTick),
        0, 0, magazines, static_cast<std::uint16_t>(
            std::clamp<std::int64_t>(gun_.tick - gun_.lastFireTick + fireAgeBias, 0, 65535))};
}

void CombatLoadout::restore(const WeaponSnapshot& snapshot)
{
    if (!snapshot.slot || snapshot.slot > slots_.size() || !slots_[snapshot.slot - 1]) return;
    select(snapshot.slot - 1);
    for (int i = 0; i < static_cast<int>(slots_.size()); ++i)
        magazines_[i] = static_cast<int>((snapshot.magazines >> (8 * i)) & 255u);
    gun_.magazine = snapshot.magazine;
    gun_.burstRemaining = snapshot.burst;
    gun_.stance = std::min<unsigned>(snapshot.stance, 3);
    gun_.zoomLevel = std::min<int>(snapshot.zoom, static_cast<int>(weapon().levels.size()));
    gun_.adsAmount = snapshot.ads / 65535.0;
    const auto deadline = [&](auto duration) { return duration ? gun_.tick + duration : 0; };
    gun_.reloadEndTick = deadline(snapshot.reload);
    gun_.equipReadyTick = deadline(snapshot.equip);
    gun_.zoomUnlockTick = deadline(snapshot.zoomLock);
    gun_.lastFireTick = gun_.tick + fireAgeBias - snapshot.fireAge;
}

} // namespace av::net
