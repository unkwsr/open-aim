#pragma once

#include <string>

namespace aimval {

struct CombatHitBreakdown {
    int head{0};
    int body{0};
    int legs{0};

    [[nodiscard]] int total_hits() const noexcept { return head + body + legs; }
};

struct CombatReport {
    bool active{false};
    std::string killer_name;
    std::string killer_agent;
    std::string killer_weapon;
    int killer_health{0};
    int killer_armor{0};
    int damage_dealt{0};
    int damage_taken{0};
    CombatHitBreakdown hits_dealt;
    CombatHitBreakdown hits_taken;
};

[[nodiscard]] inline CombatReport combat_report_fixture()
{
    CombatReport report;
    report.active = true;
    report.killer_name = "KAY/O";
    report.killer_agent = "kayo";
    report.killer_weapon = "Vandal";
    report.killer_health = 64;
    report.killer_armor = 25;
    report.damage_dealt = 120;
    report.damage_taken = 160;
    report.hits_dealt = {0, 3, 0};
    report.hits_taken = {1, 0, 0};
    return report;
}

} // namespace aimval
