#include "av/sim/hitscan.hpp"
#include "av/sim/drill_round.hpp"
#include "av/core/melee_motion.hpp"
#include "av/core/reload_tail.hpp"

#include <doctest/doctest.h>

#include <cmath>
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

TEST_CASE("Scope zoom click and key cycles")
{
    for (const auto* id : {"marshal", "outlaw", "operator"}) {
        const int levels = static_cast<int>(rules().weapon(id).levels.size());
        REQUIRE(levels > 0);
        double opened = -1e9;
        CHECK(scope_click_zoom(0, levels, false, 1., opened) == 1);
        CHECK(scope_click_zoom(1, levels, false, 1.1, opened) == (levels > 1 ? 1 : 0));
        CHECK(scope_click_zoom(1, levels, false, 1.21, opened) == (levels > 1 ? 2 : 0));
        CHECK(scope_click_zoom(0, levels, true, 2., opened) == 1);
        CHECK(scope_click_zoom(1, levels, true, 2.01, opened) == 0);
        CHECK(scope_second_zoom(0, levels, true) == std::min(2, levels));
        CHECK(scope_second_zoom(std::min(2, levels), levels, true) == 0);
        CHECK(scope_second_zoom(std::min(2, levels), levels, false) == std::min(2, levels));
    }
    double opened = -1e9;
    CHECK(scope_click_zoom(0, 0, true, 0., opened) == 0);
    CHECK(scope_second_zoom(0, 0, true) == 0);
}

TEST_CASE("Melee events follow upstream light combo and heavy cadence")
{
    const auto& knife = rules().weapon("melee");
    auto state = equip_weapon(knife);
    ShotRandom random(1);
    WeaponInput input;
    input.fire = true;
    const auto step = [&] { (void)step_weapon(state, knife, input, PlayerState{}, {}, random); };
    step();
    CHECK(state.melee.tick == 1);
    CHECK(state.melee.combo == 0);
    for (int i = 0; i < 63; ++i) step();
    CHECK(state.melee.tick == 1);
    step();
    CHECK(state.melee.combo == 1);
    for (int i = 0; i < 64; ++i) step();
    CHECK(state.melee.combo == 2);
    input.alternate = true;
    for (int i = 0; i < 64; ++i) step();
    CHECK(state.melee.heavy);
    const auto heavy_tick = state.melee.tick;
    input.alternate = false;
    for (int i = 0; i < 127; ++i) step();
    CHECK(state.melee.tick == heavy_tick);
    step();
    CHECK_FALSE(state.melee.heavy);
    CHECK(state.melee.combo == 0);
}

TEST_CASE("Melee combo window and per skin swing counts")
{
    using av::melee::swing_count;
    CHECK(swing_count("knife") == 3);
    CHECK(swing_count("xenohunter-knife") == 7);
    CHECK(swing_count("vct-2025-karambit-red") == 4);
    CHECK(swing_count("vct-2026-sigil-red") == 5);
    CHECK(swing_count("naru-kami") == 4);
    CHECK(swing_count("naru-kami", true) == 3);
    CHECK(swing_count("prime-kunai-v1") == 4);
    CHECK(swing_count("silkleaf-fan") == 4);
    CHECK(swing_count("damascus-karambit") == 4);
    CHECK(swing_count("champions-2021-karambit-mvp") == 4);
    CHECK(swing_count("champions-2021-karambit") == 3);
    // Imported melee skins take the count from their own motion pack once it is loaded.
    CHECK(swing_count("melee-test-blade-standard") == 3);
    av::melee::imported_swings().set("melee-test-blade-standard", 4);
    CHECK(swing_count("melee-test-blade-standard") == 4);
    CHECK(swing_count("melee-test-blade-red") == 3);
    const auto& knife = rules().weapon("melee");
    for (const auto count : {3u, 4u, 5u, 7u}) {
        auto state = equip_weapon(knife);
        ShotRandom random(1);
        WeaponInput input;
        input.fire = true;
        input.meleeSwingCount = count;
        const auto step = [&] { (void)step_weapon(state, knife, input, PlayerState{}, {}, random); };
        step();
        for (unsigned swing = 1; swing <= count; ++swing) {
            for (int tick = 0; tick < 64; ++tick) step();
            CHECK(state.melee.combo == swing % count);
        }
        input.fire = false;
        for (int tick = 0; tick < 95; ++tick) step();
        input.fire = true;
        step();
        CHECK(state.melee.combo == 1);
        input.fire = false;
        for (int tick = 0; tick < 96; ++tick) step();
        input.fire = true;
        step();
        CHECK(state.melee.combo == 0);
    }
}

TEST_CASE("Shell reload commits only loaded rounds and allows a shot on the first insert")
{
    for (const auto* id : {"bucky", "marshal"}) {
        const auto& weapon = rules().weapon(id);
        auto state = equip_weapon(weapon);
        state.magazine = 0;
        ShotRandom random(1);
        PlayerState player;
        WeaponInput input;
        input.reload = true;
        const auto step = [&] { return step_weapon(state, weapon, input, player, {}, random); };
        CHECK_FALSE(step());
        const int insert = weapon.id == "bucky" ? 64 : 40;
        REQUIRE(state.reloadRoundEndTick == insert);
        input.reload = false;
        input.fire = true;
        for (int i = 2; i < insert; ++i) CHECK_FALSE(step());
        CHECK(state.magazine == 0);
        REQUIRE(step());
        CHECK(state.magazine == 0);
        // Firing the last shell starts a fresh automatic empty reload.
        CHECK(state.reloadRoundEndTick == state.tick + insert);
        CHECK(state.reloadEndTick == state.tick + 320);
        CHECK(state.reloadPerRound);

        state = equip_weapon(weapon);
        state.magazine = 2;
        input.fire = false;
        input.reload = true;
        CHECK_FALSE(step());
        input.reload = false;
        input.fire = true;
        REQUIRE(step());
        CHECK(state.magazine == 1);
        CHECK(state.reloadRoundEndTick == 0);
        CHECK(state.reloadEndTick == 0);
        CHECK_FALSE(state.reloadPerRound);
    }
}

TEST_CASE("Outlaw inserts individual rounds without switching to the shorter clip")
{
    const auto& weapon = rules().weapon("outlaw");
    for (int remaining : {0, 1}) {
        auto state = equip_weapon(weapon);
        state.magazine = remaining;
        ShotRandom random(1);
        PlayerState player;
        WeaponInput input;
        input.reload = true;
        const auto step = [&] { return step_weapon(state, weapon, input, player, {}, random); };
        CHECK_FALSE(step());
        CHECK(state.reloadDurationSeconds == doctest::Approx(remaining ? 2.3 : 3.8));
        CHECK(state.reloadEmpty == (remaining == 0));
        const auto end = state.reloadEndTick;
        REQUIRE(end > 1);
        input.reload = false;
        const int first = remaining ? 158 : 331;
        REQUIRE(state.reloadRoundEndTick == first);
        while (state.tick + 1 < first) CHECK_FALSE(step());
        CHECK(state.magazine == remaining);
        CHECK_FALSE(step());
        CHECK(state.magazine == remaining + 1);
        if (!remaining) {
            REQUIRE(state.reloadRoundEndTick == 333);
            CHECK_FALSE(step());
            CHECK(state.magazine == 1);
            CHECK_FALSE(step());
            CHECK(state.reloadEmpty);
        }
        CHECK(state.magazine == 2);
        CHECK(state.reloadRoundEndTick == 0);
        CHECK(state.reloadEndTick == end);
        while (state.tick < end) CHECK_FALSE(step());
        CHECK(state.reloadEndTick == 0);
    }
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
    // exact-fire-v1: 128 / 9.75 = 13.13 ticks, so the second shot waits for tick 15.
    for (int i = 0; i < 13; ++i) {
        CHECK_FALSE(step_weapon(state, vandal, input, player, {}, random));
    }
    const auto second = step_weapon(state, vandal, input, player, {}, random);
    REQUIRE(second);
    CHECK(second->spreadDegrees > first->spreadDegrees);
    CHECK(state.viewmodel_burst.first_tick == 1);
    CHECK(state.viewmodel_burst.last_tick == 15);
    CHECK(state.viewmodel_burst.interval_ticks == 14);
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

TEST_CASE("Bulldog does not resume a cancelled burst on the next ADS")
{
    const auto& gun = rules().weapon("bulldog");
    auto state = equip_weapon(gun);
    PlayerState player;
    ShotRandom random(1);
    WeaponInput input;
    const auto step = [&] { return step_weapon(state, gun, input, player, {}, random); };
    update_weapon_zoom(state, gun, 1);
    input.fire = true;
    REQUIRE(step());
    REQUIRE(state.burstRemaining > 0);
    input.fire = false;
    input.reload = true;
    REQUIRE_FALSE(step());
    REQUIRE(state.reloadEndTick > state.tick);
    CHECK(state.burstRemaining == 0);
    input.reload = false;
    const auto end = state.reloadEndTick;
    while (state.tick < end) CHECK_FALSE(step());
    update_weapon_zoom(state, gun, 1);
    CHECK_FALSE(step());
    CHECK(state.magazine == gun.magazineSize);
}

TEST_CASE("Vandal and Phantom keep their exact fire rate")
{
    PlayerState player;
    WeaponInput input;
    input.holdFire = true;
    input.limitedAmmo = false;
    for (const auto* id : {"vandal", "phantom"}) {
        for (const bool aimed : {false, true}) {
            CAPTURE(id);
            CAPTURE(aimed);
            const auto& weapon = rules().weapon(id);
            const double rate = aimed ? weapon.zoomFireRate : weapon.fireRate;
            const double gap = tick_rate / rate;
            auto state = equip_weapon(weapon);
            ShotRandom random(1);
            input.fire = true;
            std::int64_t first = 0, last = 0;
            int shots = 0;
            double previousProgress = 0;
            while (shots < 1001) {
                if (aimed) update_weapon_zoom(state, weapon, 1);
                REQUIRE(state.tick < 20000);
                if (!step_weapon(state, weapon, input, player, {}, random)) continue;
                if (shots == 0) first = state.tick;
                else {
                    CHECK(state.tick - last >= static_cast<std::int64_t>(std::floor(gap)));
                    CHECK(state.tick - last <= static_cast<std::int64_t>(std::ceil(gap)));
                    // Each held shot advances the recoil curve by exactly one step.
                    if (shots < 25) {
                        CHECK(state.hip.progress.target - previousProgress == doctest::Approx(1));
                    }
                }
                // Never early, never a full tick late.
                const double due = first + shots * gap;
                CHECK(state.tick >= due - 1e-4);
                CHECK(state.tick < due + 1);
                previousProgress = state.hip.progress.target;
                last = state.tick;
                ++shots;
            }
            CHECK(1000 * tick_rate / static_cast<double>(last - first)
                  == doctest::Approx(rate).epsilon(0.0002));
            // After a pause the next shot starts a fresh count, with no saved-up bonus.
            input.fire = false;
            for (int i = 0; i < 100; ++i) step_weapon(state, weapon, input, player, {}, random);
            input.fire = true;
            REQUIRE(step_weapon(state, weapon, input, player, {}, random));
            const auto start = state.tick;
            while (!step_weapon(state, weapon, input, player, {}, random)) {}
            CHECK(state.tick - start == static_cast<std::int64_t>(std::ceil(gap)));
        }
    }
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

TEST_CASE("Warden and Bandit match extracted upstream stats, damage, cadence, reload and ADS")
{
    const auto& warden = rules().weapon("warden");
    CHECK(warden.canFire);
    CHECK(warden.runSpeed == doctest::Approx(5.4));
    CHECK(warden.magazineSize == 18);
    CHECK(warden.reserveAmmo == 36);
    CHECK(warden.reloadSeconds == doctest::Approx(2.5));
    CHECK(warden.fireRate == doctest::Approx(7.0));
    CHECK(warden.zoomFireRate == doctest::Approx(7.0));
    CHECK(warden.penetration.stopping == doctest::Approx(1.5));
    CHECK(warden.penetration.power == doctest::Approx(1.2));
    CHECK(warden.equipReadySeconds == doctest::Approx(1.0));
    CHECK(warden.zoomMoveRatio == doctest::Approx(0.76));
    CHECK(warden.zoomInSeconds == doctest::Approx(0.1));
    CHECK(warden.zoomOutSeconds == doctest::Approx(0.0));
    CHECK_FALSE(warden.unscopeAfterShot);
    REQUIRE(warden.levels.size() == 1);
    CHECK(warden.levels[0].magnification == doctest::Approx(2.0));
    CHECK(warden.levels[0].viewmodelFovDegrees == doctest::Approx(14.99));
    CHECK(warden.levels[0].scoped);

    for (const double distance : {5.0, 20.0, 40.0}) {
        CHECK(weapon_damage(warden, HitZone::head, distance) == doctest::Approx(200.0));
        CHECK(weapon_damage(warden, HitZone::body, distance) == doctest::Approx(50.0));
        CHECK(weapon_damage(warden, HitZone::legs, distance) == doctest::Approx(42.5));
    }

    const auto& bandit = rules().weapon("bandit");
    CHECK(bandit.canFire);
    CHECK(bandit.runSpeed == doctest::Approx(5.7375));
    CHECK(bandit.magazineSize == 8);
    CHECK(bandit.reserveAmmo == 24);
    CHECK(bandit.reloadSeconds == doctest::Approx(1.5));
    CHECK(bandit.fireRate == doctest::Approx(5.1));
    CHECK(bandit.penetration.stopping == doctest::Approx(1.0));
    CHECK(bandit.penetration.power == doctest::Approx(1.0));
    CHECK(bandit.equipReadySeconds == doctest::Approx(0.75));
    CHECK(bandit.levels.empty());

    CHECK(weapon_damage(bandit, HitZone::head, 5.0) == doctest::Approx(152.1));
    CHECK(weapon_damage(bandit, HitZone::body, 5.0) == doctest::Approx(39.0));
    CHECK(weapon_damage(bandit, HitZone::legs, 5.0) == doctest::Approx(33.15));
    CHECK(weapon_damage(bandit, HitZone::head, 20.0) == doctest::Approx(128.7));
    CHECK(weapon_damage(bandit, HitZone::body, 20.0) == doctest::Approx(39.0));
    CHECK(weapon_damage(bandit, HitZone::legs, 20.0) == doctest::Approx(33.15));
    CHECK(weapon_damage(bandit, HitZone::head, 40.0) == doctest::Approx(112.2));
    CHECK(weapon_damage(bandit, HitZone::body, 40.0) == doctest::Approx(34.0));
    CHECK(weapon_damage(bandit, HitZone::legs, 40.0) == doctest::Approx(28.9));

    ShotRandom random(1);
    PlayerState player;
    WeaponInput input;
    auto wardenState = equip_weapon(warden);
    input.fire = true;
    input.holdFire = true;
    const auto wardenFirst = step_weapon(wardenState, warden, input, player, {}, random);
    REQUIRE(wardenFirst);
    CHECK(wardenFirst->spreadDegrees == doctest::Approx(0.15));
    CHECK(wardenState.magazine == 17);
    for (int i = 0; i < 17; ++i) {
        CHECK_FALSE(step_weapon(wardenState, warden, input, player, {}, random));
    }
    REQUIRE(step_weapon(wardenState, warden, input, player, {}, random));
    input.fire = false;
    input.reload = true;
    CHECK_FALSE(step_weapon(wardenState, warden, input, player, {}, random));
    CHECK(wardenState.reloadEndTick - wardenState.tick == 319);
    input.reload = false;
    for (int i = 0; i < 319; ++i) {
        CHECK_FALSE(step_weapon(wardenState, warden, input, player, {}, random));
    }
    CHECK(wardenState.magazine == 18);

    auto wardenAds = equip_weapon(warden);
    update_weapon_zoom(wardenAds, warden, 1);
    CHECK(wardenAds.zoomLevel == 1);
    CHECK(weapon_movement_ratio(wardenAds, warden) == doctest::Approx(0.76));
    CHECK(weapon_sensitivity(wardenAds, warden, 1.2, 0.75) == doctest::Approx(0.75 / 2.0));
    // The look scale follows the zoom the player just asked for, not the next sim tick.
    const auto wardenHip = equip_weapon(warden);
    CHECK(weapon_sensitivity(wardenHip, warden, 1.2, 0.75) == 1);
    CHECK(look_sensitivity(wardenHip, warden, 1, 1.2, 0.75) == doctest::Approx(0.75 / 2.0));
    CHECK(look_sensitivity(wardenHip, warden, std::nullopt, 1.2, 0.75) == 1);
    CHECK(look_sensitivity(wardenAds, warden, 0, 1.2, 0.75) == 1);
    CHECK(look_sensitivity(wardenAds, warden, std::nullopt, 1.2, 0.75) ==
          doctest::Approx(0.75 / 2.0));
    auto wardenLocked = wardenHip;
    wardenLocked.zoomUnlockTick = wardenLocked.tick + 10;
    CHECK(look_sensitivity(wardenLocked, warden, 1, 1.2, 0.75) == 1);
    input.fire = true;
    const auto wardenScopedShot = step_weapon(wardenAds, warden, input, player, {}, random);
    REQUIRE(wardenScopedShot);
    CHECK(wardenScopedShot->spreadDegrees == doctest::Approx(0.0425));
    CHECK(wardenAds.zoomLevel == 1);

    auto banditState = equip_weapon(bandit);
    const auto banditFirst = step_weapon(banditState, bandit, input, player, {}, random);
    REQUIRE(banditFirst);
    CHECK(banditFirst->spreadDegrees == doctest::Approx(0.275));
    CHECK(banditState.magazine == 7);
    for (int i = 0; i < 24; ++i) {
        CHECK_FALSE(step_weapon(banditState, bandit, input, player, {}, random));
    }
    // semi-auto-v2: the Bandit refires only after its 0.24 s held delay.
    CHECK_FALSE(step_weapon(banditState, bandit, input, player, {}, random));
    input.fire = false;
    CHECK_FALSE(step_weapon(banditState, bandit, input, player, {}, random));
    input.fire = true;
    REQUIRE(step_weapon(banditState, bandit, input, player, {}, random));
    input.fire = false;
    input.reload = true;
    CHECK_FALSE(step_weapon(banditState, bandit, input, player, {}, random));
    CHECK(banditState.reloadEndTick - banditState.tick == 191);
    input.reload = false;
    for (int i = 0; i < 191; ++i) {
        CHECK_FALSE(step_weapon(banditState, bandit, input, player, {}, random));
    }
    CHECK(banditState.magazine == 8);
}

TEST_CASE("ADS camera follow uses adsFollowPitch and adsFollowYaw when zoomed and falls back otherwise")
{
    const auto spray_and_recover = [](const WeaponDefinition& weapon, int zoom_level) {
        auto state = equip_weapon(weapon);
        if (zoom_level > 0) {
            update_weapon_zoom(state, weapon, zoom_level);
            REQUIRE(state.zoomLevel == zoom_level);
        }
        ShotRandom random(1);
        PlayerState player;
        WeaponInput input;
        input.fire = true;
        input.holdFire = true;
        int shots = 0;
        for (int tick = 0; tick < 256 && shots < 10; ++tick) {
            if (step_weapon(state, weapon, input, player, {}, random)) {
                ++shots;
            }
        }
        REQUIRE(shots == 10);
        // Step past the 10th shot's interpolation window so recovery begins and pop is 0.
        input.fire = false;
        input.holdFire = false;
        for (int tick = 0; tick < 32; ++tick) {
            CHECK_FALSE(step_weapon(state, weapon, input, player, {}, random));
            if (state.hip.progress.target == 0 && state.shotRecoil.pitch != 0
                && state.shotRecoil.yaw != 0) {
                return state;
            }
        }
        FAIL("Expected weapon spray to enter recovery with non-zero pitch and yaw recoil");
        return state;
    };

    const auto& vandal = rules().weapon("vandal");
    const auto vandal_hip = spray_and_recover(vandal, 0);
    CHECK(vandal_hip.cameraRecoil.pitch / vandal_hip.shotRecoil.pitch == doctest::Approx(0.5));
    CHECK(vandal_hip.cameraRecoil.yaw / vandal_hip.shotRecoil.yaw == doctest::Approx(0.5));

    const auto vandal_ads = spray_and_recover(vandal, 1);
    CHECK(vandal_ads.cameraRecoil.pitch / vandal_ads.shotRecoil.pitch == doctest::Approx(0.8));
    CHECK(vandal_ads.cameraRecoil.yaw / vandal_ads.shotRecoil.yaw == doctest::Approx(0.8));

    const auto& spectre = rules().weapon("spectre");
    const auto spectre_hip = spray_and_recover(spectre, 0);
    CHECK(spectre_hip.cameraRecoil.pitch / spectre_hip.shotRecoil.pitch == doctest::Approx(0.5));
    CHECK(spectre_hip.cameraRecoil.yaw / spectre_hip.shotRecoil.yaw == doctest::Approx(0.5));

    const auto spectre_ads = spray_and_recover(spectre, 1);
    CHECK(spectre_ads.cameraRecoil.pitch / spectre_ads.shotRecoil.pitch == doctest::Approx(0.5));
    CHECK(spectre_ads.cameraRecoil.yaw / spectre_ads.shotRecoil.yaw == doctest::Approx(0.5));
}

TEST_CASE("Tour de Force ADS transition completes in 0.1 s")
{
    const auto& tdf = rules().weapon("tourdeforce");
    CHECK(tdf.zoomInSeconds == doctest::Approx(0.1));
    auto state = equip_weapon(tdf);
    update_weapon_zoom(state, tdf, 1);
    CHECK(state.zoomLevel == 1);
    CHECK(state.adsAmount == doctest::Approx(tick_seconds / 0.1));
    for (int tick = 2; tick <= 12; ++tick) {
        update_weapon_zoom(state, tdf, 1);
        CHECK(state.adsAmount < 1.0);
    }
    update_weapon_zoom(state, tdf, 1);
    CHECK(state.adsAmount == doctest::Approx(1.0));
    CHECK(state.zoomMagnification == doctest::Approx(2.5));
}

TEST_CASE("Naru Kami form switch thresholds, committed guard, equip reset and swing counts")
{
    const auto& knife = rules().weapon("melee");
    const auto& vandal = rules().weapon("vandal");
    auto state = equip_weapon(knife);
    CHECK(state.naru.form == av::melee::NaruForm::katana);
    CHECK(av::melee::swing_count("naru-kami", state.naru.form == av::melee::NaruForm::kunai) == 4);

    ShotRandom random(1);
    WeaponInput input;
    input.naruKami = true;
    const auto step = [&](const WeaponDefinition& weapon = rules().weapon("melee")) {
        (void)step_weapon(state, weapon, input, PlayerState{}, {}, random);
    };

    // Start inspect on tick 1; hold through 211 ticks (1.6484375 s < 1.65 s).
    input.inspect = true;
    input.inspectHeld = true;
    step();
    CHECK(state.melee.inspect);
    CHECK_FALSE(state.melee.transform);
    CHECK(state.naru.form == av::melee::NaruForm::katana);
    const auto first_inspect_tick = state.melee.tick;
    input.inspect = false;

    for (int i = 0; i < 211; ++i) {
        step();
    }
    CHECK((state.tick - first_inspect_tick) * tick_seconds < 1.65);
    CHECK(state.naru.form == av::melee::NaruForm::katana);
    CHECK_FALSE(state.melee.transform);

    // Tick 212 (1.65625 s >= 1.65 s) commits one katana -> kunai transform.
    step();
    CHECK((state.tick - first_inspect_tick) * tick_seconds >= 1.65);
    CHECK(state.melee.transform);
    CHECK(state.melee.inspect);
    CHECK(state.melee.from == av::melee::NaruForm::katana);
    CHECK(state.melee.form == av::melee::NaruForm::kunai);
    CHECK(state.naru.form == av::melee::NaruForm::kunai);
    const auto first_transform_tick = state.melee.tick;

    // Committed guard: continuing to hold past another 1.03 s without a new press stays kunai.
    for (int i = 0; i < 200; ++i) {
        step();
    }
    CHECK(state.naru.form == av::melee::NaruForm::kunai);
    CHECK(state.melee.tick == first_transform_tick);

    // Swing count in kunai form is 3 (0 -> 1 -> 2 -> 0).
    input.inspectHeld = false;
    input.fire = true;
    step();
    CHECK_FALSE(state.melee.inspect);
    CHECK_FALSE(state.melee.transform);
    CHECK(state.melee.form == av::melee::NaruForm::kunai);
    CHECK(state.melee.combo == 0);
    input.fire = false;
    for (int swing = 1; swing <= 3; ++swing) {
        for (int i = 0; i < 63; ++i) step();
        input.fire = true;
        step();
        input.fire = false;
        CHECK(state.melee.combo == swing % 3);
    }

    // Release and press inspect again in kunai form: 131 ticks (< 1.03 s) stays kunai, 132 commits.
    for (int i = 0; i < 64; ++i) step();
    input.inspect = true;
    input.inspectHeld = true;
    step();
    CHECK(state.melee.inspect);
    CHECK_FALSE(state.melee.transform);
    const auto second_inspect_tick = state.melee.tick;
    input.inspect = false;
    for (int i = 0; i < 131; ++i) {
        step();
    }
    CHECK((state.tick - second_inspect_tick) * tick_seconds < 1.03);
    CHECK(state.naru.form == av::melee::NaruForm::kunai);
    CHECK_FALSE(state.melee.transform);
    step();
    CHECK((state.tick - second_inspect_tick) * tick_seconds >= 1.03);
    CHECK(state.melee.transform);
    CHECK(state.melee.from == av::melee::NaruForm::kunai);
    CHECK(state.melee.form == av::melee::NaruForm::katana);
    CHECK(state.naru.form == av::melee::NaruForm::katana);

    // Swing count in katana form is 4 (0 -> 1 -> 2 -> 3 -> 0).
    input.inspectHeld = false;
    for (int i = 0; i < 64; ++i) step();
    input.fire = true;
    step();
    input.fire = false;
    CHECK(state.melee.combo == 0);
    for (int swing = 1; swing <= 4; ++swing) {
        for (int i = 0; i < 63; ++i) step();
        input.fire = true;
        step();
        input.fire = false;
        CHECK(state.melee.combo == swing % 4);
    }

    // Reset on equip: transform back to kunai, switch to vandal and back to melee -> katana.
    for (int i = 0; i < 64; ++i) step();
    input.inspect = true;
    input.inspectHeld = true;
    step();
    input.inspect = false;
    for (int i = 0; i < 212; ++i) step();
    REQUIRE(state.naru.form == av::melee::NaruForm::kunai);

    input.inspectHeld = false;
    step(vandal);
    CHECK_FALSE(state.naru.was_melee);
    step(knife);
    CHECK(state.naru.was_melee);
    CHECK(state.naru.form == av::melee::NaruForm::katana);

    // DrillRound::equip also resets saved melee slot state to katana when melee equips.
    DrillFile drill;
    drill.doc.rules.weapon = "melee";
    drill.doc.rules.duration = 60;
    const auto rulesDir = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";
    const auto bodies = DrillBodies::load(rulesDir / "upstream-drills.json");
    const auto movement = MovementRules::load(rulesDir / "upstream.json");
    const CollisionWorld collision;
    const ProjectileWorld projectiles;
    DrillRound round(drill, rulesDir / "upstream-drills.json", bodies, movement, rules(),
                     collision, projectiles);
    DrillInput round_input;
    round_input.naruKami = true;
    round_input.inspect = true;
    round_input.inspectHeld = true;
    round.step(round_input);
    round_input.inspect = false;
    for (int i = 0; i < 212; ++i) round.step(round_input);
    REQUIRE(round.weapon_state().naru.form == av::melee::NaruForm::kunai);

    const auto saved_melee = round.weapon_state();
    round.equip("vandal", equip_weapon(vandal), 0.0);
    round.equip("melee", saved_melee, 0.0);
    CHECK(round.weapon_state().naru.form == av::melee::NaruForm::katana);
    CHECK_FALSE(round.weapon_state().melee.inspect);
    CHECK_FALSE(round.weapon_state().melee.transform);
}

TEST_CASE("Semi-auto trigger rules follow the VALORANT gun blueprints")
{
    ShotRandom random(1);
    PlayerState player;
    const auto shots = [&](std::string_view id, bool hold_mode, bool tap) {
        const auto& weapon = rules().weapon(id);
        auto state = equip_weapon(weapon);
        state.equipReadyTick = 0;
        WeaponInput input;
        input.holdFire = hold_mode;
        input.limitedAmmo = false;
        int count = 0;
        for (int tick = 0; tick < 128; ++tick) { // one second
            input.fire = !tap || tick % 2 == 0;  // tap = click every other tick
            if (step_weapon(state, weapon, input, player, {}, random)) ++count;
        }
        return count;
    };
    // Press-only guns: holding fires once in either drill fire mode.
    for (const auto* id : {"shorty", "bucky", "marshal", "outlaw", "operator"}) {
        CAPTURE(id);
        CHECK(shots(id, true, false) == 1);
        CHECK(shots(id, false, false) == 1);
    }
    // AutoPrimaryRefireDelay: holding refires slower than the fire rate (128 ticks/s).
    CHECK(shots("sheriff", true, false) == 3);  // 0.46 s
    CHECK(shots("guardian", true, false) == 3); // 0.33 s = 43 ticks
    CHECK(shots("classic", false, false) == 5); // 0.24 s
    CHECK(shots("ghost", false, false) == 5);
    // Spam clicks stay at the gun's fire rate.
    for (const auto* id : {"sheriff", "guardian", "ghost", "classic", "marshal", "shorty"}) {
        CAPTURE(id);
        const int rate = static_cast<int>(std::ceil(rules().weapon(id).fireRate));
        CHECK(shots(id, true, true) <= rate);
        CHECK(shots(id, false, true) <= rate);
        CHECK(shots(id, false, true) >= 1);
    }
    // IsDown guns stay automatic.
    CHECK(shots("vandal", true, false) >= 9);
    CHECK(shots("odin", true, false) >= 11);
    CHECK(shots("judge", true, false) >= 3);
    CHECK(shots("frenzy", true, false) >= 9);
}

TEST_CASE("knife-forms-v1: an inspect that reaches its timer changes the knife's shape, which then stays")
{
    using av::melee::NaruForm;
    const auto& knife = rules().weapon("melee");
    auto state = equip_weapon(knife);
    ShotRandom random(1);
    WeaponInput input;
    input.formSwap = {3.844, 2.933};
    const auto step = [&](double seconds) {
        for (auto n = std::llround(seconds * tick_rate); n > 0; --n) {
            (void)step_weapon(state, knife, input, PlayerState{}, {}, random);
            input.inspect = input.fire = false;
        }
    };
    const auto inspect = [&](double seconds) { input.inspect = true; step(seconds); };
    step(1);
    inspect(3.8);
    CHECK(state.naru.form == NaruForm::katana);
    step(.1); // a tap is enough, and the clip goes on in the shape it began in
    CHECK(state.naru.form == NaruForm::kunai);
    CHECK(state.melee.form == NaruForm::katana);
    CHECK(state.melee.inspect);
    CHECK_FALSE(state.melee.transform);
    step(6); // only once per inspect
    CHECK(state.naru.form == NaruForm::kunai);
    input.fire = true;
    step(1);
    CHECK(state.melee.form == NaruForm::kunai);
    inspect(2.8); // the way back, cut off by a swing
    input.fire = true;
    step(4);
    CHECK(state.naru.form == NaruForm::kunai);
    inspect(2.5); // and by a new inspect, which starts over
    inspect(2.9);
    CHECK(state.naru.form == NaruForm::kunai);
    step(.1);
    CHECK(state.naru.form == NaruForm::katana);

    // Putting the knife away before the timer is due keeps the shape as well.
    inspect(2);
    (void)step_weapon(state, rules().weapon("vandal"), input, PlayerState{}, {}, random);
    step(4);
    CHECK(state.naru.form == NaruForm::katana);
    inspect(3.9);
    (void)step_weapon(state, rules().weapon("vandal"), input, PlayerState{}, {}, random);
    step(1);
    CHECK(state.naru.form == NaruForm::kunai);
}

TEST_CASE("knife-forms-v1: the shape in hand names its own pack, and an inspect ends in the shape it began in")
{
    using namespace av::melee;
    imported_forms().set("melee-test-scythe", {"melee-test-scythe-knife", {3.8, 2.9}});
    CHECK(form_id("melee-test-scythe", NaruForm::katana) == "melee-test-scythe");
    CHECK(form_id("melee-test-scythe", NaruForm::kunai) == "melee-test-scythe-knife");
    CHECK(form_id("naru-kami", NaruForm::kunai) == "naru-kami");
    imported_forms().set("melee-test-scythe", {});
    CHECK(form_id("melee-test-scythe", NaruForm::kunai) == "melee-test-scythe");
    CHECK(shown_form(NaruForm::kunai, NaruForm::katana, true) == NaruForm::katana);
    CHECK(shown_form(NaruForm::kunai, NaruForm::katana, false) == NaruForm::kunai);
}

TEST_CASE("reload-tail-v1: a reload clip plays on after the gun is ready, until something takes the hands")
{
    av::vm::ReloadTail tail;
    CHECK(tail.age(10, -1.f, 2.5, false) < 0.f);              // no reload yet
    CHECK(tail.age(12.49, 2.49f, 2.5, false) == doctest::Approx(2.49f));
    CHECK(tail.age(12.6, -1.f, 2.5, false) == doctest::Approx(2.6f)); // ready, the clip goes on without a step
    CHECK(tail.age(12.7, -1.f, 2.5, true) < 0.f);             // aiming ends it
    CHECK(tail.age(12.8, -1.f, 2.5, false) < 0.f);            // for good

    CHECK(tail.age(21, 1.f, 2.5, false) == doctest::Approx(1.f));
    CHECK(tail.age(21.1, -1.f, 2.5, false) < 0.f);            // a reload cut short has no rest
}
