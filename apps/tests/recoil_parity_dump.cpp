// recoil-parity-v1: headless dump of the native spray for a standing full-mag spray, no mouse
// movement, then 0.5 s release. Compared against tools/recoil_parity/web_spray.mjs, which runs the
// web functions (BiMsX6Xn.js gM/mM/xA/l5) on the same JSON. Not part of the CMake test target;
// built by hand (see team/antigravity-notes.md, brief 5).
#include "av/sim/weapons.hpp"

#include <cstdio>
#include <filesystem>
#include <numbers>
#include <string>

using namespace av::sim;

int main(int argc, char** argv)
{
    const std::filesystem::path data = argc > 1 ? argv[1] : "data/rulesets";
    const auto rules = WeaponRules::load(data / "upstream-weapons.json", data / "upstream.json");
    const double deg = 180 / std::numbers::pi;
    const char* guns[] = {"vandal", "phantom", "spectre", "sheriff", "classic", "ghost",
                          "guardian", "operator"};
    std::printf("{");
    bool firstGun = true;
    for (const char* id : guns) {
        const auto& weapon = rules.weapon(id);
        auto state = equip_weapon(weapon);
        ShotRandom random(1);
        PlayerState player;
        WeaponInput input;
        input.limitedAmmo = false;
        const int shots = weapon.magazineSize < 30 ? weapon.magazineSize : 30;
        int fired = 0;
        int releaseTick = -1;
        std::printf("%s\"%s\":[", firstGun ? "" : ",", id);
        firstGun = false;
        for (int t = 0; t < 4000; ++t) {
            input.fire = fired < shots;
            const auto shot = step_weapon(state, weapon, input, player, {}, random);
            if (shot) ++fired;
            if (fired >= shots && releaseTick < 0 && !shot) releaseTick = t;
            std::printf("%s{\"t\":%lld,\"f\":%d,\"err\":%.9g,\"p\":%.9g,\"y\":%.9g,\"cp\":%.9g,\"cy\":%.9g}",
                        t ? "," : "", static_cast<long long>(state.tick), shot ? 1 : 0,
                        shot ? shot->firingDegrees : 0.0,
                        state.shotRecoil.pitch * deg, state.shotRecoil.yaw * deg,
                        state.cameraRecoil.pitch * deg, state.cameraRecoil.yaw * deg);
            if (releaseTick >= 0 && t - releaseTick >= 64) break;
        }
        std::printf("]");
    }
    std::printf("}\n");
    return 0;
}
