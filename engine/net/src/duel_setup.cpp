#include "av/net/duels.hpp"

#include "av/core/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <set>
#include <stdexcept>

namespace av::net {
namespace {

using Json = nlohmann::json;

double number(const Json& value, double min, double max)
{
    const auto n = value.get<double>();
    if (!std::isfinite(n) || n < min || n > max) {
        throw std::runtime_error("Duel value is outside its supported range");
    }
    return n;
}

Tick time_ticks(const Json& value, double minimum)
{
    return static_cast<Tick>(std::ceil(number(value, minimum, 500) * tickRate));
}

const std::filesystem::path& require_ruleset_file(const std::filesystem::path& path)
{
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        throw RulesetMissing(path);
    }
    return path;
}

const std::filesystem::path& require_ruleset_dir(const std::filesystem::path& root)
{
    std::error_code ec;
    if (!std::filesystem::is_directory(root, ec)) {
        throw RulesetMissing(root);
    }
    return root;
}

sim::Vec3 position(const Json& value)
{
    if (!value.is_array() || value.size() != 3) {
        throw std::runtime_error("Expected a duel spawn coordinate");
    }
    return {number(value[0], -10000, 10000), number(value[1], -10000, 10000),
            number(value[2], -10000, 10000)};
}

DuelSide read_side(const Json& value)
{
    const auto& spawn = value.at("spawn");
    const auto& area = spawn.at("area");
    const auto& yaw = spawn.at("yaw");
    DuelSide side{position(area.at(0)), position(area.at(1)),
                  number(yaw.at(0), -2 * std::numbers::pi, 2 * std::numbers::pi),
                  number(yaw.at(1), -2 * std::numbers::pi, 2 * std::numbers::pi), {}};
    if (side.low.x > side.high.x || side.low.y > side.high.y || side.low.z > side.high.z
        || side.yawLow > side.yawHigh) {
        throw std::runtime_error("Reversed duel spawn range");
    }
    side.peek = (side.low + side.high) * 0.5;
    return side;
}

DuelSetup read_setup(const Json& entry)
{
    auto id = entry.at("id").get<std::string>();
    if (id.empty() || id.size() > maxDuelSceneId) throw std::runtime_error("Invalid scene ID");
    const auto& sides = entry.at("sides");
    return {std::move(id), {read_side(sides.at("attacker")), read_side(sides.at("defender"))},
            time_ticks(entry.at("freezeSeconds"), 0),
            time_ticks(entry.at("timeLimit"), 1.0 / tickRate),
            number(entry.value("weight", Json(1)), 0.000001, 1e6)};
}

const Json& scene_entries(const Json& doc, std::string_view map)
{
    const auto& entries = doc.at("setups");
    if (doc.at("map").get_ref<const std::string&>() != map
        || !entries.is_array() || entries.size() > 65535) {
        throw std::runtime_error("Invalid duel setup file");
    }
    return entries;
}

bool check_spawns(DuelSide& side, const MovementMap& map, const sim::Capsule& capsule)
{
    const sim::Vec3 lift(0, capsule.halfHeight, 0);
    const auto center = (side.low + side.high) * 0.5;
    const auto positions = [&](int axis) {
        return std::array{side.low[axis], center[axis], side.high[axis]};
    };
    for (const auto x : positions(0)) {
        for (const auto y : positions(1)) {
            for (const auto z : positions(2)) {
                const sim::Vec3 feet{x, y, z};
                const auto landed = map.collision.move(feet + lift, {}, capsule, true);
                const auto stand = landed.center - lift;
                if (!landed.grounded || landed.hitWall || std::abs(stand.y - feet.y) > 0.16
                    || map.collision.in_kill_volume(feet) || map.collision.in_kill_volume(stand)) {
                    return false;
                }
                if (std::ranges::find(side.checkedSpawns, stand) == side.checkedSpawns.end())
                    side.checkedSpawns.push_back(stand);
            }
        }
    }
    return true;
}

} // namespace

bool DuelSceneLists::publish(std::shared_ptr<const DuelSceneList> next)
{
    if (!next || next->scenes.empty() || (latest_ && next->revision <= latest_->revision))
        return false;
    latest_ = std::move(next);
    return true;
}

DuelRules::DuelRules(const std::filesystem::path& root)
    : weapons(sim::WeaponRules::load(
          require_ruleset_file(require_ruleset_dir(root) / "upstream-weapons.json"),
          require_ruleset_file(root / "upstream.json"))),
      bodies(sim::DrillBodies::load(require_ruleset_file(root / "upstream-drills.json"))),
      loadout(PlayerLoadoutRules::load(require_ruleset_file(root / "player-loadout.json")))
{
    const auto combat = read_json(root / "upstream-drills.json").at("combat");
    const auto armorData = combat.at("armor").at("heavy");
    health = number(combat.at("playerHealth"), 1, 500);
    armor = number(armorData.at(0), 0, 500);
    absorption = number(armorData.at(1), 0, 1);
    const auto duel = read_json(require_ruleset_file(root / "duels.json"));
    if (duel.contains("loadouts")) {
        for (const auto& tier : duel.at("loadouts")) {
            const double points = number(tier.at("armor"), 0, 500);
            auto name = tier.at("name").get<std::string>();
            std::ranges::transform(name, name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            auto& weaponsInTier = loadoutTiers["random-" + name];
            for (const auto& weapon : tier.at("weapons")) {
                const auto id = weapon.get<std::string>();
                weaponsInTier.push_back(id);
                if (!loadoutArmor.emplace(id, points).second) {
                    throw std::runtime_error("Duplicate duel loadout weapon");
                }
            }
        }
    }
    loadoutArmor.try_emplace("vandal", armor);
    resultTicks = time_ticks(duel.at("resultSeconds"), 1.0 / tickRate);
    if (duel.contains("sceneLimit")) {
        const auto& limit = duel.at("sceneLimit");
        if (!limit.is_number_integer()) throw std::runtime_error("Duel sceneLimit must be an integer");
        sceneLimit = static_cast<std::uint16_t>(number(limit, 0, 10000));
    }
}

std::vector<DuelSetup> load_duel_setups(const std::filesystem::path& folder,
                                        std::string_view map, bool drafts)
{
    if (map.empty() || !std::ranges::all_of(map, [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-';
        })) {
        throw std::runtime_error("Invalid duel map name");
    }
    auto path = folder / (std::string(map) + ".json");
    if (!std::filesystem::exists(path) && drafts) {
        path = folder / (std::string(map) + ".draft.json");
    }
    if (!std::filesystem::exists(path)) return {};

    return parse_duel_setups(read_json(path), map);
}

std::vector<DuelSetup> parse_duel_setups(const nlohmann::json& doc, std::string_view map)
{
    std::vector<DuelSetup> setups;
    std::set<std::string> ids;
    for (const auto& entry : scene_entries(doc, map)) {
        auto setup = read_setup(entry);
        if (!ids.insert(setup.id).second) throw std::runtime_error("Duplicate duel setup ID");
        setups.push_back(std::move(setup));
    }
    return setups;
}

DuelSceneList validate_duel_list(const nlohmann::json& doc, std::string_view map,
    const MovementMap& movement, const sim::MovementRules& rules,
    const std::function<void(std::string_view, std::string_view)>& invalid)
{
    DuelSceneList list;
    if (doc.contains("revision")) {
        const auto& revision = doc.at("revision");
        if (!revision.is_number_unsigned()) throw std::runtime_error("Invalid scene revision");
        list.revision = revision.get<std::uint64_t>();
    }
    std::set<std::string> ids;
    const auto& capsule = rules.capsule();
    for (const auto& entry : scene_entries(doc, map)) {
        std::string id = "<missing ID>";
        try {
            if (entry.is_object() && entry.contains("id") && entry.at("id").is_string())
                id = entry.at("id").get<std::string>();
            auto setup = read_setup(entry);
            auto& [a, b] = setup.sides;
            if (!check_spawns(a, movement, capsule) || !check_spawns(b, movement, capsule))
                throw std::runtime_error("Spawn fails collision or kill-volume validation");
            for (const auto& first : a.checkedSpawns) {
                for (const auto& second : b.checkedSpawns) {
                    const auto delta = first - second;
                    const auto vertical = std::max(0.0, std::abs(delta.y)
                        - 2 * (capsule.halfHeight - capsule.radius));
                    if (std::hypot(delta.x, delta.z, vertical) < 2 * capsule.radius)
                        throw std::runtime_error("Spawn capsules can overlap");
                }
            }
            if (!ids.insert(setup.id).second) throw std::runtime_error("Duplicate scene ID");
            list.scenes.push_back(std::move(setup));
        } catch (const std::exception& error) {
            invalid(id, error.what());
        }
    }
    find_duel_peeks(list.scenes, movement, rules);
    return list;
}

std::shared_ptr<DuelSceneLists> load_duel_scene_lists(
    const std::filesystem::path& folder, std::string_view map, bool drafts,
    const MovementMap& movement, const sim::MovementRules& rules,
    const std::function<void(std::string_view, std::string_view)>& invalid,
    const std::function<void(std::string_view)>& failed)
{
    auto lists = std::make_shared<DuelSceneLists>();
    const auto local = folder / (std::string(map) + ".json");
    const auto draft = folder / (std::string(map) + ".draft.json");
    const auto cache = folder / (std::string(map) + ".cache.json");
    for (const auto& file : {std::filesystem::exists(local) || !drafts ? local : draft, cache}) {
        try {
            if (std::filesystem::exists(file)) {
                lists->publish(std::make_shared<DuelSceneList>(
                    validate_duel_list(read_json(file), map, movement, rules, invalid)));
            }
        } catch (const std::exception& error) {
            if (failed) failed(error.what());
        }
    }
    return lists;
}

bool duel_visible(const sim::ProjectileWorld& world, sim::Vec3 a, sim::Vec3 b)
{
    const auto delta = b - a;
    const auto distance = glm::length(delta);
    return distance == 0 || std::ranges::all_of(world.crossings(a, delta / distance, distance),
        [](const auto& hit) {
            return hit.surface <= sim::ShotSurface::glass;
        });
}

bool duel_can_see(const sim::ProjectileWorld* world,
                  const sim::MovementRules& rules,
                  const sim::PlayerState& viewer,
                  const sim::PlayerState& target,
                  const SightConfig& config)
{
    const auto viewerEye = rules.interpolate(viewer, viewer, 1).eye;
    const auto targetHead = rules.interpolate(target, target, 1).eye;
    const auto targetFeet = target.position + sim::Vec3(0.0, 0.1, 0.0);
    const auto targetChest = (targetFeet + targetHead) * 0.5;
    const double cosPitch = std::cos(viewer.view.pitch);
    const sim::Vec3 forward{
        -std::sin(viewer.view.yaw) * cosPitch,
        std::sin(viewer.view.pitch),
        -std::cos(viewer.view.yaw) * cosPitch};
    const double cosHalfAngle = std::cos(config.coneHalfAngleRadians);
    for (const auto& point : {targetHead, targetChest, targetFeet}) {
        const auto delta = point - viewerEye;
        const double distance = glm::length(delta);
        if (distance == 0) return true;
        if (distance > config.maxRangeMeters) continue;
        if (glm::dot(delta / distance, forward) < cosHalfAngle) continue;
        if (!world || duel_visible(*world, viewerEye, point)) return true;
    }
    return false;
}

void find_duel_peeks(std::span<DuelSetup> setups, const MovementMap& map,
                     const sim::MovementRules& rules)
{
    const auto& capsule = rules.capsule();
    const sim::Vec3 lift(0, capsule.halfHeight, 0);
    const auto eye = [&](sim::Vec3 feet) {
        sim::PlayerState p;
        p.position = feet;
        return rules.interpolate(p, p, 1).eye;
    };
    // Match the setup draft tool's 5 m straight-path search, using the real movement capsule.
    constexpr double radius = 5;
    constexpr int directions = 32;
    for (auto& setup : setups) {
        const std::array centers{setup.sides[0].peek, setup.sides[1].peek};
        for (std::size_t slot = 0; slot < centers.size(); ++slot) {
            const auto start = centers[slot];
            const auto target = eye(centers[1 - slot]);
            if (duel_visible(map.projectiles, eye(start), target)) continue;
            double best = radius + capsule.radius;
            double farthest = 0;
            for (int i = 0; i < directions; ++i) {
                const double yaw = i * 2 * std::numbers::pi / directions;
                const sim::Vec3 step(std::cos(yaw) * capsule.radius, 0,
                                     std::sin(yaw) * capsule.radius);
                auto p = start;
                for (double distance = capsule.radius; distance < best; distance += capsule.radius) {
                    const auto moved = map.collision.move(p + lift, step, capsule, true);
                    if (!moved.grounded || moved.hitWall
                        || map.collision.in_kill_volume(moved.center - lift)) break;
                    p = moved.center - lift;
                    if (duel_visible(map.projectiles, eye(p), target)) {
                        best = distance;
                        setup.sides[slot].peek = p;
                        break;
                    }
                    if (best > radius && distance > farthest) {
                        farthest = distance;
                        setup.sides[slot].peek = p;
                    }
                }
            }
        }
    }
}

} // namespace av::net
