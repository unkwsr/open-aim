#include "av/core/json.hpp"
#include "av/sim/hitscan.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <numbers>
#include <stdexcept>

int aimval_movement_main(int argc, char** argv);
int weapon_benchmark(const std::filesystem::path& output);

namespace {

using namespace av::sim;
using nlohmann::json;
namespace fs = std::filesystem;

constexpr double positionTolerance = 0.001;
constexpr double directionToleranceDegrees = 0.001;
constexpr double spreadToleranceDegrees = 1e-9;
constexpr double damageTolerance = 1e-9;
constexpr double recoilToleranceRadians = 1e-9;
constexpr double traceSensitivity = 0.4;
constexpr auto traceSeed = 8675309u;

Vec3 vec(const json& entry)
{
    return {entry.at("x").get<double>(), entry.at("y").get<double>(), entry.at("z").get<double>()};
}

double distance(Vec3 value)
{
    return std::sqrt(value.x * value.x + value.y * value.y + value.z * value.z);
}

std::string_view zone_name(HitZone zone)
{
    switch (zone) {
    case HitZone::head: return "head";
    case HitZone::body: return "body";
    case HitZone::legs: return "legs";
    }
    throw std::runtime_error("Unknown hit zone");
}

// Stationary pose for the actor in tools/trace/scenarios.mjs 42-66.
// port: app/site/next/js/BiMsX6Xn.js (beautified 7451-7466, 8107-8174, 8221-8265) @f74986c
std::array<HitShape, 3> standing_head(Vec3 anchor)
{
    const glm::dquat rotation{0.0315714031457901, 0.0036685827653855085,
                              0.07682441920042038, -0.9965379238128662};
    return {{
        {HitShapeKind::capsule, HitZone::head,
         anchor + Vec3{0.00839997362345457, 1.8706998825073242, 0.01709999516606331},
         rotation, 0.1147, 0.03},
        {HitShapeKind::capsule, HitZone::head,
         anchor + Vec3{0.007299973163753748, 1.8970999717712402, -0.023600004613399506},
         rotation, 0.1122, 0.025},
        {HitShapeKind::sphere, HitZone::head,
         anchor + Vec3{0.0059999730437994, 1.9120999574661255, 0.0038999971002340317},
         {}, 0.12},
    }};
}

struct ShotComparison {
    json errors = json::object();
    json first = nullptr;
    std::size_t frame = 0;

    void compare(std::string_view field, const json& expected, const json& actual)
    {
        if (expected != actual && first.is_null()) {
            first = {{"frame", frame}, {"field", field}, {"expected", expected}, {"actual", actual}};
        }
    }

    void tolerance(std::string_view field, double error, double limit)
    {
        auto& maximum = errors[std::string(field)];
        if (maximum.is_null() || maximum.get<double>() < error) {
            maximum = error;
        }
        if ((!std::isfinite(error) || error > limit) && first.is_null()) {
            first = {{"frame", frame}, {"field", field}, {"error", error}, {"tolerance", limit}};
        }
    }
};

void compare_shot(ShotComparison& result, const json& expected, const WeaponShot& shot,
                  const ResolvedShot& resolved)
{
    const auto& ray = resolved.pellets[resolved.primary];
    result.tolerance("originMeters", distance(shot.origin - vec(expected.at("origin"))),
                     positionTolerance);
    const auto other = vec(expected.at("direction"));
    const auto direction = ray.direction;
    const Vec3 cross{direction.y * other.z - direction.z * other.y,
                     direction.z * other.x - direction.x * other.z,
                     direction.x * other.y - direction.y * other.x};
    const double dot = direction.x * other.x + direction.y * other.y + direction.z * other.z;
    result.tolerance("directionDegrees", std::atan2(distance(cross), dot) * 180 / std::numbers::pi,
                     directionToleranceDegrees);
    result.tolerance("spreadDegrees", std::abs(shot.spreadDegrees - expected.at("spreadDeg").get<double>()),
                     spreadToleranceDegrees);
    const auto& impact = ray.first;
    result.compare("hitActorId", expected.at("hitActorId"),
                   impact && impact->actor ? json(*impact->actor) : json(nullptr));
    result.compare("hitPart", expected.at("hitPart"),
                   impact && impact->zone ? json(zone_name(*impact->zone)) : json(nullptr));
    if (impact && !expected.at("hitPoint").is_null()) {
        result.tolerance("hitPointMeters", distance(impact->point - vec(expected.at("hitPoint"))),
                         positionTolerance);
    }
    std::vector<ShotImpact> damage;
    for (const auto& pellet : resolved.pellets) {
        if (pellet.first && pellet.first->actor) {
            damage.push_back(*pellet.first);
        }
        damage.insert(damage.end(), pellet.additional.begin(), pellet.additional.end());
    }
    const auto& expectedDamage = expected.at("damage");
    result.compare("damageCount", expectedDamage.size(), damage.size());
    for (std::size_t i = 0; i < std::min(expectedDamage.size(), damage.size()); ++i) {
        const auto& entry = expectedDamage[i];
        const auto& hit = damage[i];
        result.compare("damageActorId", entry.at("actorId"), json(*hit.actor));
        result.compare("damageZone", entry.at("zone"), json(zone_name(*hit.zone)));
        result.tolerance("damage", std::abs(hit.damage - entry.at("damage").get<double>()),
                         damageTolerance);
    }
}

int replay_weapon_trace(const fs::path& tape)
{
    const auto name = tape.stem().string();
    const auto data = fs::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";
    const auto rules = WeaponRules::load(data / "upstream-weapons.json", data / "upstream.json");
    const auto movement = MovementRules::load(data / "upstream.json");
    const auto& weapon = rules.weapon(name.substr(std::string_view("shot-").size()));

    // The traces retain only the arena's ground plane, 40 x 45 m at y = 0.
    const glm::vec3 sw{-20, 0, 22.5}, se{20, 0, 22.5}, nw{-20, 0, -22.5}, ne{20, 0, -22.5};
    const std::array<Triangle, 2> floor{{{sw, se, ne}, {sw, ne, nw}}};
    const CollisionWorld movementWorld(floor);
    const std::array geometry{ProjectileTriangle{floor[0], ShotSurface::impenetrable},
                              ProjectileTriangle{floor[1], ShotSurface::impenetrable}};
    const ProjectileWorld projectileWorld(geometry);
    const auto shapes = standing_head({0, 0, -8});
    const std::array actors{ShotTarget{1, shapes}};
    PlayerState player;
    auto state = equip_weapon(weapon);
    ShotRandom random(traceSeed);
    WeaponInput input;
    input.limitedAmmo = false; // Arena uses the source drill's unlimited ammunition.
    bool secondaryHeld = false;
    std::size_t shots = 0;
    ShotComparison comparison;
    std::ifstream rows(tape);
    if (!rows) {
        throw std::runtime_error("Could not open weapon trace " + tape.string());
    }
    for (std::string line; std::getline(rows, line); ++comparison.frame) {
        const auto row = json::parse(line);
        const auto& resolved = row.at("input").at("resolved");
        const auto& buttons = row.at("input").at("buttons");
        const bool secondary = std::ranges::find(buttons, json(2)) != buttons.end();
        std::optional<int> zoom;
        if (secondary && !secondaryHeld && !weapon.levels.empty()) {
            zoom = (state.zoomLevel + 1) % (static_cast<int>(weapon.levels.size()) + 1);
        }
        secondaryHeld = secondary;
        update_weapon_zoom(state, weapon, zoom);
        const auto previous = player;
        MovementInput move;
        move.view = movement.mouse_look(player.view, resolved.at("mouseDx"), resolved.at("mouseDy"),
            traceSensitivity * weapon_sensitivity(state, weapon));
        move.forward = resolved.at("forward");
        move.strafe = resolved.at("strafe");
        move.jump = resolved.at("jump");
        move.crouch = resolved.at("crouch");
        move.walk = resolved.at("walk");
        movement.step(player, move, movementWorld,
                      {weapon.runSpeed, weapon_movement_ratio(state, weapon)});
        const auto pose = movement.interpolate(previous, player, 1);
        input.fire = resolved.at("fire");
        input.crouchHeld = move.crouch;
        const auto shot = step_weapon(state, weapon, input, player, pose.eye, random);
        const auto& expected = row.at("shots");
        comparison.compare("shotCount", expected.size(), shot.has_value() ? 1 : 0);
        if (shot && !expected.empty()) {
            compare_shot(comparison, expected.front(), *shot,
                         resolve_weapon_shot(projectileWorld, rules, weapon, *shot, actors));
            ++shots;
        }
        const auto& expectedPlayer = row.at("player");
        comparison.tolerance("recoilPitchRadians",
            std::abs(state.shotRecoil.pitch - expectedPlayer.at("recoilPitch").get<double>()),
            recoilToleranceRadians);
        comparison.tolerance("recoilYawRadians",
            std::abs(state.shotRecoil.yaw - expectedPlayer.at("recoilYaw").get<double>()),
            recoilToleranceRadians);
        comparison.tolerance("cameraKickPitchRadians",
            std::abs(state.cameraRecoil.pitch - expectedPlayer.at("camRecoilPitch").get<double>()),
            recoilToleranceRadians);
        comparison.tolerance("cameraKickYawRadians",
            std::abs(state.cameraRecoil.yaw - expectedPlayer.at("camRecoilYaw").get<double>()),
            recoilToleranceRadians);
        if (!comparison.first.is_null()) {
            break;
        }
    }
    if (comparison.first.is_null() && (!rows.eof() || comparison.frame == 0 || shots == 0)) {
        throw std::runtime_error("Weapon trace is empty, unreadable, or contains no shots");
    }
    const bool passed = comparison.first.is_null();
    json summary{{"trace", tape.filename().string()}, {"frames", comparison.frame},
                 {"shots", shots}, {"maxErrors", comparison.errors}, {"passed", passed}};
    if (!passed) {
        summary["firstDivergence"] = comparison.first;
    }
    std::cout << summary.dump() << '\n';
    return passed ? 0 : 1;
}

}

int main(int argc, char** argv)
{
    try {
        if (argc == 3 && std::string_view(argv[1]) == "--trace"
            && fs::path(argv[2]).stem().string().starts_with("shot-")) {
            return replay_weapon_trace(argv[2]);
        }
        if (argc == 3 && std::string_view(argv[1]) == "--benchmark-weapons") {
            return weapon_benchmark(argv[2]);
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
    return aimval_movement_main(argc, argv);
}
