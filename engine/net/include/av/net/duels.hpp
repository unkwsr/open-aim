#pragma once

#include "av/net/simulation.hpp"
#include "av/net/combat_loadout.hpp"
#include "av/sim/drill_body.hpp"

#include <numbers>

namespace av::net {

struct DuelSide {
    sim::Vec3 low, high;
    double yawLow, yawHigh;
    sim::Vec3 peek;
    std::vector<sim::Vec3> checkedSpawns;
};

struct DuelSetup {
    std::string id;
    std::array<DuelSide, roomCapacity> sides; // Attacker, defender.
    Tick freeze, limit;
    double weight;
};

struct DuelSceneList {
    std::uint64_t revision = 0;
    std::vector<DuelSetup> scenes;
};

class DuelSceneLists {
public:
    bool publish(std::shared_ptr<const DuelSceneList> next);
    [[nodiscard]] const std::shared_ptr<const DuelSceneList>& latest() const { return latest_; }

private:
    std::shared_ptr<const DuelSceneList> latest_;
};

struct DuelMap {
    std::shared_ptr<const MovementMap> movement;
    std::shared_ptr<const DuelSceneLists> lists;
};

using LoadDuelMap = std::function<std::optional<DuelMap>(std::string_view)>;
inline constexpr Tick duelLoadTimeout = 90 * tickRate;

[[nodiscard]] DuelSceneList validate_duel_list(const nlohmann::json& doc, std::string_view map,
    const MovementMap& movement, const sim::MovementRules& rules,
    const std::function<void(std::string_view, std::string_view)>& invalid);
[[nodiscard]] std::shared_ptr<DuelSceneLists> load_duel_scene_lists(
    const std::filesystem::path& folder, std::string_view map, bool drafts,
    const MovementMap& movement, const sim::MovementRules& rules,
    const std::function<void(std::string_view, std::string_view)>& invalid,
    const std::function<void(std::string_view)>& failed = {});

struct DuelRules {
    explicit DuelRules(const std::filesystem::path& root);
    sim::WeaponRules weapons;
    sim::DrillBodies bodies;
    PlayerLoadoutRules loadout;
    double health, armor, absorption;
    std::map<std::string, double, std::less<>> loadoutArmor;
    std::map<std::string, std::vector<std::string>, std::less<>> loadoutTiers;
    Tick resultTicks;
    std::uint16_t sceneLimit = 0;
};

[[nodiscard]] std::vector<DuelSetup> load_duel_setups(const std::filesystem::path& folder,
                                                    std::string_view map, bool drafts);
[[nodiscard]] std::vector<DuelSetup> parse_duel_setups(const nlohmann::json& doc,
                                                     std::string_view map);
[[nodiscard]] bool duel_visible(const sim::ProjectileWorld& world, sim::Vec3 a, sim::Vec3 b);

struct SightConfig {
    double maxRangeMeters = 90.0;
    double coneHalfAngleRadians = 51.5 * std::numbers::pi / 180.0;
    Tick lingerTicks = tickRate / 2;
};

inline constexpr SightConfig defaultSightConfig{};

[[nodiscard]] bool duel_can_see(const sim::ProjectileWorld* world,
                                const sim::MovementRules& rules,
                                const sim::PlayerState& viewer,
                                const sim::PlayerState& target,
                                const SightConfig& config = defaultSightConfig);

class SightTracker {
public:
    void reset() { lastSeen_.reset(); }
    [[nodiscard]] bool update(Tick now, bool directSight,
                              Tick lingerTicks = defaultSightConfig.lingerTicks)
    {
        if (directSight) {
            lastSeen_ = now;
            return true;
        }
        return lastSeen_ && now >= *lastSeen_ && now - *lastSeen_ <= lingerTicks;
    }

private:
    std::optional<Tick> lastSeen_;
};
void find_duel_peeks(std::span<DuelSetup> setups, const MovementMap& map,
                     const sim::MovementRules& rules);
[[nodiscard]] std::unique_ptr<RoomSimulation> make_duel_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& movement,
    std::shared_ptr<const DuelRules> rules, std::shared_ptr<const std::vector<DuelSetup>> setups,
    std::uint32_t seed, std::string_view weapon = "vandal", std::uint16_t sceneLimit = 0);
[[nodiscard]] std::unique_ptr<RoomSimulation> make_duel_simulation(
    DuelMap map, const sim::MovementRules& movement, std::shared_ptr<const DuelRules> rules,
    std::uint32_t seed, std::string_view weapon, std::string_view name, LoadDuelMap load,
    std::uint16_t sceneLimit = 0);
[[nodiscard]] std::unique_ptr<RoomSimulation> make_pvp_simulation(
    std::shared_ptr<const MovementMap> map, const sim::MovementRules& movement,
    std::shared_ptr<const DuelRules> rules);

} // namespace av::net
