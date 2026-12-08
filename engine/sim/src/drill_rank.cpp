#include "drill_runtime.hpp"

#include <algorithm>
#include <cctype>

namespace av::sim::drill_detail {
namespace {

constexpr std::array<std::string_view, 10> rankIds{
    "off", "iron", "bronze", "silver", "gold", "platinum",
    "diamond", "ascendant", "immortal", "radiant"
};

// port: app/enemy-rank.js (defaultRank) @f74986c
std::size_t default_rank(const SceneDoc& doc, const nlohmann::json& ranks)
{
    std::array<int, rankIds.size()> counts{};
    for (const auto& actor : doc.actors) {
        if (actor.body.shape != BodyShape::humanoid) {
            continue;
        }
        for (const auto& entry : actor.behaviors) {
            const auto* shooter = entry.as<ShooterBehavior>();
            if (!shooter) {
                continue;
            }
            double bestDistance = std::numeric_limits<double>::infinity();
            std::size_t best = 0;
            for (std::size_t i = 1; i < rankIds.size(); ++i) {
                const auto& data = ranks.at(std::string(rankIds[i]));
                const auto reaction = range(data.at("reaction"));
                const auto authored = shooter->reaction;
                const double distance = std::abs((reaction.min + reaction.max
                                                - authored.min - authored.max) / 2)
                    + ((shooter->difficulty == "hard") == data.at("heads") ? 0 : 0.03);
                if (distance < bestDistance) {
                    best = i;
                    bestDistance = distance;
                }
            }
            ++counts[best];
        }
    }
    std::size_t best = 0;
    for (std::size_t i = 1; i < counts.size(); ++i) {
        if (counts[i] > 0 && counts[i] >= counts[best]) {
            best = i;
        }
    }
    return best;
}

}

// port: app/enemy-rank.js (applyRank, rankRules, sceneWithRank) @f74986c
void apply_rank(DrillFile& drill, const nlohmann::json& data,
                const DrillOptions& options, DrillResult& result)
{
    const auto& ranks = data.at("ranks");
    const auto authored = default_rank(drill.doc, ranks);
    const auto choice = options.rank ? std::ranges::find(rankIds, *options.rank)
                                     : rankIds.begin() + authored;
    if (choice == rankIds.end()) {
        throw std::invalid_argument("Unknown enemy rank: " + *options.rank);
    }
    result.rank = *choice;
    // The default runner plays the authored scene. Rank selection applies lobby rules.
    if (!options.rank) {
        return;
    }
    const auto rank = static_cast<std::size_t>(choice - rankIds.begin());
    int humanoids = 0;
    for (auto& actor : drill.doc.actors) {
        if (actor.body.shape != BodyShape::humanoid) {
            continue;
        }
        ++humanoids;
        if (rank == authored) {
            continue;
        }
        auto& behaviors = actor.behaviors;
        auto slot = std::ranges::find(behaviors, BehaviorKind::shooter, &Behavior::kind);
        ShooterBehavior shooter;
        if (slot != behaviors.end()) {
            shooter = *slot->as<ShooterBehavior>();
            slot = behaviors.erase(slot);
        }
        if (rank == 0) {
            continue;
        }
        const auto& combat = data.at("combat");
        const auto& settings = ranks.at(result.rank);
        shooter.difficulty = settings.at("heads") == true ? "hard" : "easy";
        shooter.reaction = range(settings.at("reaction"));
        shooter.aimErrorDeg = settings.at("error");
        shooter.cadence = "weapon";
        if (!(shooter.maxRangeM > 0)) {
            shooter.maxRangeM = combat.at("rankRange");
        }
        shooter.engage = shooter.engage.value_or("stop");
        shooter.resumeDelay = shooter.resumeDelay.value_or(range(combat.at("resumeDelay")));
        shooter.fireInterval.reset();
        shooter.rePeekReaction.reset();
        behaviors.insert(slot, Behavior{BehaviorKind::shooter, std::move(shooter)});
    }
    if (rank > 0 && !options.ownDrill && humanoids > 0) {
        auto name = drill.item.name;
        std::ranges::transform(name, name.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        const bool holdSite = drill.doc.environment.map && humanoids >= 4 && humanoids <= 5
            && (drill.item.type == DrillType::hold || name.find("hold") != std::string::npos);
        drill.doc.rules.playerDeath = "endRound";
        drill.doc.rules.healOnKill = rank >= (holdSite ? 6u : 8u);
        drill.doc.rules.extras.erase("healAmount");
        drill.doc.rules.shieldOnKill.reset();
        drill.doc.rules.shieldAmount.reset();
    }
}

}
