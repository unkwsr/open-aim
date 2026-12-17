#include "av/core/json.hpp"
#include "av/sim/hitscan.hpp"

#include <chrono>
#include <fstream>
#include <iostream>

int weapon_benchmark(const std::filesystem::path& output)
{
#ifndef NDEBUG
    std::cerr << "Weapon benchmark requires a Release build. Output: " << output << '\n';
    return 2;
#else
    using namespace av::sim;
    using Clock = std::chrono::steady_clock;
    const auto data = std::filesystem::path(AV_TEST_SOURCE_ROOT) / "data/rulesets";
    const auto rules = WeaponRules::load(data / "upstream-weapons.json", data / "upstream.json");
    const auto& vandal = rules.weapon("vandal");
    const Triangle entry{glm::vec3{-3, -3, -2}, {3, -3, -2}, {0, 4, -2}};
    const Triangle exit{glm::vec3{-3, -3, -2.25f}, {0, 4, -2.25f}, {3, -3, -2.25f}};
    const std::array walls{ProjectileTriangle{entry, ShotSurface::wood},
                           ProjectileTriangle{exit, ShotSurface::wood}};
    const ProjectileWorld world(walls);
    const HitShape shape{HitShapeKind::capsule, HitZone::body, {0, 0, -8},
                         {1, 0, 0, 0}, 0.25, 0.5};
    const std::array targets{ShotTarget{1, std::span(&shape, 1)}};
    const PlayerState player;
    constexpr std::size_t samples = 100'000;
    constexpr std::size_t warmup = 1'000;
    const auto run = [&](bool fire, std::size_t count) {
        auto state = equip_weapon(vandal);
        auto initial = state;
        ShotRandom random(8675309);
        WeaponInput input;
        input.fire = fire;
        input.holdFire = false;
        input.limitedAmmo = false;
        double checksum = 0;
        const auto start = Clock::now();
        for (std::size_t i = 0; i < count; ++i) {
            // Re-arm the single shot with recovered spray between measured trigger pulls.
            if (fire) {
                state = initial;
            }
            const auto shot = step_weapon(state, vandal, input, player, {}, random);
            if (shot) {
                const auto result = resolve_weapon_shot(world, rules, vandal, *shot, targets);
                const auto& impact = result.pellets[result.primary].first;
                checksum += impact ? impact->damage : 0;
            } else {
                checksum += state.hip.time;
            }
        }
        const auto elapsed = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
        return std::pair{elapsed / count, checksum};
    };
    (void)run(false, warmup);
    (void)run(true, warmup);
    const auto tick = run(false, samples);
    const auto shot = run(true, samples);
    if (!(tick.second > 0 && shot.second > 0)) {
        std::cerr << "Weapon benchmark produced no tick or damage data\n";
        return 1;
    }
    const nlohmann::json result{
        {"configuration", "Release"},
        {"weapon", vandal.id},
        {"samplesPerMeasurement", samples},
        {"meanNsPerWeaponTick", tick.first},
        {"meanNsPerShotWithHitscan", shot.first},
        {"tickWorkload", "Idle weapon tick"},
        {"shotWorkload", "Recovered first shot tick, 2 wood triangles, 1 capsule target"},
        {"shotDamageChecksum", shot.second},
    };
    if (output.has_parent_path()) {
        std::filesystem::create_directories(output.parent_path());
    }
    std::ofstream file(output);
    file << result.dump(2) << '\n';
    file.close();
    if (!file) {
        std::cerr << "Could not write " << output << '\n';
        return 2;
    }
    std::cout << result.dump() << '\n';
    return 0;
#endif
}
