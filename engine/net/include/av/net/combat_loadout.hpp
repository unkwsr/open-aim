#pragma once

#include "av/net/simulation.hpp"

namespace av::net {

struct PlayerLoadoutRules {
    std::vector<std::string> sidearms;
    std::array<double, 3> readySeconds{};
    std::map<std::string, double, std::less<>> weaponReadySeconds;
    std::string secondaryWeapon, meleeWeapon, meleeViewmodel, meleeSkin;

    [[nodiscard]] static PlayerLoadoutRules load(const std::filesystem::path& file);
    [[nodiscard]] int slot_for(std::string_view weapon) const;
    [[nodiscard]] double ready_seconds(int slot, const sim::WeaponDefinition&) const;
};

class CombatLoadout {
public:
    CombatLoadout(const sim::WeaponRules& weapons, const PlayerLoadoutRules& rules);
    void reset(std::string_view weapon);
    bool select(int slot);
    void aim(std::uint32_t buttons);
    [[nodiscard]] std::optional<sim::WeaponShot> advance(const sim::PlayerInput& input,
        const sim::PlayerState& player, sim::Vec3 eye, sim::ShotRandom& random, bool frozen);
    [[nodiscard]] WeaponSnapshot snapshot() const;
    void restore(const WeaponSnapshot&);
    [[nodiscard]] int active() const { return active_; }
    [[nodiscard]] const sim::WeaponDefinition& weapon() const { return *slots_[active_]; }
    [[nodiscard]] const sim::WeaponDefinition* weapon(int slot) const { return slots_[slot]; }
    [[nodiscard]] const sim::WeaponState& gun() const { return gun_; }
    [[nodiscard]] std::string_view start_weapon() const { return start_; }

private:
    const sim::WeaponRules* weapons_;
    const PlayerLoadoutRules* rules_;
    std::string_view start_;
    std::array<const sim::WeaponDefinition*, 3> slots_{};
    std::array<int, 3> magazines_{};
    int active_ = 0;
    sim::WeaponState gun_;
};

} // namespace av::net
