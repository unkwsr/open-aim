#include "av/sim/hitscan.hpp"

#include <doctest/doctest.h>

#include <numbers>

namespace {

using namespace av::sim;

const auto dataDir = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";

const WeaponRules& rules()
{
    static const auto result = WeaponRules::load(dataDir / "upstream-weapons.json",
                                                 dataDir / "upstream.json");
    return result;
}

}

TEST_CASE("Melee skin records primary and alternate viewmodel attacks")
{
    const auto& melee = rules().weapon("melee");
    auto state = equip_weapon(melee);
    ShotRandom random(1);
    PlayerState player;
    WeaponInput input;
    input.alternate = true;
    state.equipReadyTick = 2;
    CHECK_FALSE(step_weapon(state, melee, input, player, {}, random));
    CHECK(state.viewmodel_burst.last_tick == -1);
    CHECK_FALSE(step_weapon(state, melee, input, player, {}, random));
    CHECK(state.viewmodel_burst.last_tick == 2);
    CHECK(state.viewmodel_burst.heavy);
    input.alternate = false;
    input.fire = true;
    CHECK_FALSE(step_weapon(state, melee, input, player, {}, random));
    CHECK(state.viewmodel_burst.last_tick == 3);
    CHECK_FALSE(state.viewmodel_burst.heavy);
    CHECK_FALSE(step_weapon(state, melee, input, player, {}, random));
    CHECK(state.viewmodel_burst.last_tick == 3);
}

TEST_CASE("Weapon cadence, reload and burst use upstream tick intervals")
{
    const auto& vandal = rules().weapon("vandal");
    auto state = equip_weapon(vandal);
    ShotRandom random(1);
    PlayerState player;
    WeaponInput input;
    input.fire = true;
    const auto first = step_weapon(state, vandal, input, player, {}, random);
    REQUIRE(first);
    CHECK(first->spreadDegrees == 0.25);
    CHECK(state.magazine == 24);
    for (int i = 0; i < 12; ++i) {
        CHECK_FALSE(step_weapon(state, vandal, input, player, {}, random));
    }
    const auto second = step_weapon(state, vandal, input, player, {}, random);
    REQUIRE(second);
    CHECK(second->spreadDegrees > first->spreadDegrees);
    CHECK(state.viewmodel_burst.first_tick == 1);
    CHECK(state.viewmodel_burst.last_tick == 14);
    CHECK(state.viewmodel_burst.interval_ticks == 13);
    CHECK(state.viewmodel_burst.index == 1);
    input.fire = false;
    input.reload = true;
    CHECK_FALSE(step_weapon(state, vandal, input, player, {}, random));
    CHECK(state.reloadEndTick - state.tick == 319);
    input.reload = false;
    for (int i = 0; i < 319; ++i) {
        CHECK_FALSE(step_weapon(state, vandal, input, player, {}, random));
    }
    CHECK(state.magazine == vandal.magazineSize);
    CHECK(state.reloadEndTick == 0);
    CHECK(state.cameraRecoil.pitch == doctest::Approx(0));
    input.fire = true;
    REQUIRE(step_weapon(state, vandal, input, player, {}, random));
    CHECK(state.viewmodel_burst.first_tick == state.tick);
    CHECK(state.viewmodel_burst.index == 0);

    const auto& bulldog = rules().weapon("bulldog");
    auto burst = equip_weapon(bulldog);
    update_weapon_zoom(burst, bulldog, 1);
    input.fire = true;
    REQUIRE(step_weapon(burst, bulldog, input, player, {}, random));
    input.fire = false;
    for (int tick = 2; tick <= 23; ++tick) {
        const auto shot = step_weapon(burst, bulldog, input, player, {}, random);
        CHECK(shot.has_value() == (tick == 11 || tick == 21));
    }
    CHECK(burst.viewmodel_burst.last_tick == 21);
    CHECK(burst.viewmodel_burst.interval_ticks == 10);
    CHECK(burst.viewmodel_burst.index == 2);
}

TEST_CASE("Weapon movement error and alternate fire select the upstream channels")
{
    const auto& vandal = rules().weapon("vandal");
    ShotRandom random(1);
    WeaponInput input;
    input.fire = true;
    PlayerState player;
    auto run = equip_weapon(vandal);
    player.velocity.x = vandal.runSpeed;
    const auto running = step_weapon(run, vandal, input, player, {}, random);
    REQUIRE(running);
    CHECK(running->spreadDegrees == doctest::Approx(6.25));

    auto crouch = equip_weapon(vandal);
    input.crouchHeld = true;
    player.crouchAmount = 1;
    player.velocity = {};
    const auto crouched = step_weapon(crouch, vandal, input, player, {}, random);
    REQUIRE(crouched);
    CHECK(crouched->spreadDegrees == doctest::Approx(0.2125));

    const auto& bucky = rules().weapon("bucky");
    auto alt = equip_weapon(bucky);
    input.fire = false;
    input.alternate = true;
    const auto shell = step_weapon(alt, bucky, input, player, {}, random);
    REQUIRE(shell);
    CHECK(shell->buckyAlternate);
    CHECK(shell->pelletCount == 6);
    CHECK(shell->spreadDegrees == 2);
    CHECK(shell->pellets[0].direction == Vec3(0, 0, -1));

    const auto& bladestorm = rules().weapon("bladestorm");
    auto knives = equip_weapon(bladestorm);
    const auto burst = step_weapon(knives, bladestorm, input, player, {}, random);
    REQUIRE(burst);
    CHECK(burst->knifeBurst);
    CHECK(burst->pelletCount == 5);
    CHECK(knives.magazine == 0);
    refill_weapon_on_kill(knives, bladestorm, *burst);
    CHECK(knives.magazine == 0);
}

TEST_CASE("Weapon hitscan handles shaped targets, falloff and projectile surfaces")
{
    const auto& phantom = rules().weapon("phantom");
    CHECK(weapon_damage(phantom, HitZone::head, 19.99) == 156);
    CHECK(weapon_damage(phantom, HitZone::head, 20) == 140);
    CHECK(weapon_damage(phantom, HitZone::legs, 80) == 29.75);
    const HitShape head{HitShapeKind::sphere, HitZone::head, {0, 0, -5}, {}, 0.1};
    const HitShape body{HitShapeKind::capsule, HitZone::body, {0, 0, -6},
                        {1, 0, 0, 0}, 0.2, 0.5};
    const HitShape leg{HitShapeKind::box, HitZone::legs, {0, 0, -7},
                       {1, 0, 0, 0}, 0, 0, {0.1, 0.2, 0.3}};
    const Vec3 forward{0, 0, -1};
    REQUIRE(ray_hit_shape({}, forward, leg));
    CHECK(*ray_hit_shape({}, forward, leg) == doctest::Approx(6.7));
    const std::array actors{ShotTarget{9, std::span(&body, 1)}, ShotTarget{8, std::span(&head, 1)}};
    const auto clean = hitscan(ProjectileWorld{}, rules(), phantom, {}, forward, actors);
    REQUIRE(clean.first);
    CHECK(clean.first->actor == 8);
    CHECK(clean.first->zone == HitZone::head);
    CHECK(clean.first->damage == 156);
    REQUIRE(clean.additional.size() == 1);
    CHECK(clean.additional.front().actor == 9);
    CHECK(clean.additional.front().zone == HitZone::body);

    const Triangle front{glm::vec3{-1, -1, -2}, {1, -1, -2}, {0, 1, -2}};
    const Triangle back{glm::vec3{-1, -1, -2.5f}, {0, 1, -2.5f}, {1, -1, -2.5f}};
    const std::array wall{ProjectileTriangle{front, ShotSurface::concrete},
                          ProjectileTriangle{back, ShotSurface::concrete}};
    const auto penetrated = hitscan(ProjectileWorld(wall), rules(), phantom, {}, forward, actors);
    REQUIRE(penetrated.first);
    CHECK(penetrated.first->actor == 8);
    CHECK(penetrated.first->damage == doctest::Approx(78));
    CHECK(penetrated.holes.size() == 2);

    const auto& classic = rules().weapon("classic");
    const auto stopped = hitscan(ProjectileWorld(wall), rules(), classic, {}, forward, actors);
    REQUIRE(stopped.first);
    CHECK_FALSE(stopped.first->actor);
    CHECK(stopped.first->distance == 2);
    CHECK(stopped.additional.empty());
}

TEST_CASE("Weapon ADS and scope sensitivity scale raw counts at each zoom level")
{
    const auto& vandal = rules().weapon("vandal");
    const auto& operatorWeapon = rules().weapon("operator");
    auto rifle = equip_weapon(vandal);
    auto sniper = equip_weapon(operatorWeapon);
    REQUIRE(operatorWeapon.levels.size() == 2);
    const auto movement = MovementRules::load(dataDir / "upstream.json");
    constexpr double ads = 1.2;
    constexpr double scoped = 0.75;
    constexpr double sensitivity = 0.15;
    constexpr double counts = 16'000;
    constexpr double radToDeg = 180 / std::numbers::pi;
    const auto check = [&](const WeaponState& state, const WeaponDefinition& weapon,
                           double expected) {
        const double multiplier = weapon_sensitivity(state, weapon, ads, scoped);
        CHECK(multiplier == doctest::Approx(expected));
        const auto look = movement.mouse_look({}, counts, 0, sensitivity * multiplier);
        const double analyticYaw = -counts * 0.07 * sensitivity * expected;
        CHECK(std::abs(look.yaw * radToDeg - analyticYaw) < 1e-9);
    };
    check(rifle, vandal, 1);
    update_weapon_zoom(rifle, vandal, 1);
    check(rifle, vandal, ads / 1.25);
    CHECK(weapon_movement_ratio(rifle, vandal) == doctest::Approx(0.76));
    CHECK(rifle.adsAmount == doctest::Approx(tick_seconds / 0.15));
    update_weapon_zoom(sniper, operatorWeapon, 1);
    check(sniper, operatorWeapon, scoped / 2.5);
    update_weapon_zoom(sniper, operatorWeapon, 2);
    check(sniper, operatorWeapon, scoped / 5);

    WeaponInput input;
    input.fire = true;
    ShotRandom random(1);
    REQUIRE(step_weapon(sniper, operatorWeapon, input, PlayerState{}, {}, random));
    CHECK(sniper.zoomLevel == 0);
    check(sniper, operatorWeapon, 1);
    update_weapon_zoom(sniper, operatorWeapon, 2);
    CHECK(sniper.zoomLevel == 0);
}
