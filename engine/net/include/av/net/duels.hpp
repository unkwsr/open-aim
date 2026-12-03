#pragma once

#include "av/net/simulation.hpp"
#include "av/sim/drill_body.hpp"

namespace av::net {

struct DuelSide {
    sim::Vec3 low, high;
    double yawLow, yawHigh;
    sim::Vec3 peek;
};

struct DuelSetup {
    std::string id;
    std::array<DuelSide, roomCapacity> sides; // Attacker, defender.
    Tick freeze, limit;
    double weight;
};

struct DuelRules {
    explicit DuelRules(const std::filesystem::path& root);
    sim::WeaponRules weapons;
    sim::DrillBodies bodies;
    double health, armor, absorption;
    std::map<std::string, double, std::less<>> loadoutArmor;
    Tick resultTicks;
    std::uint16_t targetScore;
};

[[nodiscard]] std::vector<DuelSetup> load_duel_setups(const std::filesystem::path& folder,
                                                    std::string_view map, bool drafts);
[[nodiscard]] std::vector<DuelSetup> parse_duel_setups(const nlohmann::json& doc,
                                                     std::string_view map);
[[nodiscard]] bool duel_visible(const sim::ProjectileWorld& world, sim::Vec3 a, sim::Vec3 b);
void find_duel_peeks(std::span<DuelSetup> setups, const MovementMap& map,
                     const sim::MovementRules& rules);
[[nodiscard]] std::unique_ptr<RoomSimulation> make_duel_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& movement,
    std::shared_ptr<const DuelRules> rules, std::shared_ptr<const std::vector<DuelSetup>> setups,
    std::uint32_t seed, std::string_view weapon = "vandal");

} // namespace av::net
