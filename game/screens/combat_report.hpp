#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace aimval {

struct CombatHitBreakdown {
    int head{0};
    int body{0};
    int legs{0};

    [[nodiscard]] int total_hits() const noexcept { return head + body + legs; }
};

struct CombatParticipantReport {
    std::string player_name;
    std::string agent_id;
    std::string agent_name;
    std::string weapon_id;
    std::string weapon_name;
    bool is_killer{false};
    int damage_dealt{0};
    int damage_taken{0};
    CombatHitBreakdown hits_dealt;
    CombatHitBreakdown hits_taken;
};

struct CombatReport {
    bool active{false};
    std::string killer_player_name;
    std::string killer_agent_id;
    std::string killer_agent_name;
    std::string killer_weapon_id;
    std::string killer_weapon_name;
    int killer_health{0};
    int killer_armor{0};
    std::vector<CombatParticipantReport> opponents;
};

[[nodiscard]] inline std::string_view combat_report_agent_texture(std::string_view agent_id) noexcept
{
    if (agent_id == "kayo" || agent_id == "grenadier") {
        return "/ui/hud/combat_report/agent_kayo.png";
    }
    return {};
}

[[nodiscard]] inline std::string_view combat_report_weapon_texture(std::string_view weapon_id) noexcept
{
    if (weapon_id == "vandal") {
        return "/ui/hud/combat_report/weapon_vandal.png";
    }
    if (weapon_id == "phantom") {
        return "/ui/hud/combat_report/weapon_phantom.png";
    }
    return {};
}

[[nodiscard]] inline CombatReport combat_report_fixture()
{
    CombatReport report;
    report.active = true;
    report.killer_player_name = "AcePlayer";
    report.killer_agent_id = "kayo";
    report.killer_agent_name = "KAY/O";
    report.killer_weapon_id = "vandal";
    report.killer_weapon_name = "Vandal";
    report.killer_health = 64;
    report.killer_armor = 25;

    CombatParticipantReport opponent;
    opponent.player_name = "AcePlayer";
    opponent.agent_id = "kayo";
    opponent.agent_name = "KAY/O";
    opponent.weapon_id = "vandal";
    opponent.weapon_name = "Vandal";
    opponent.is_killer = true;
    opponent.damage_dealt = 120;
    opponent.damage_taken = 160;
    opponent.hits_dealt = {0, 3, 0};
    opponent.hits_taken = {1, 0, 0};
    report.opponents.push_back(std::move(opponent));
    return report;
}

} // namespace aimval
