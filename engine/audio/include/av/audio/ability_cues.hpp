#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace av::audio {

struct AbilityCueGroup {
    std::string_view path;
    unsigned variants;
};

// Upstream aim-audio/jett.mjs:15,59-72 and neon.mjs:11-15,63-76 @ 91eb5be.
inline constexpr std::array<AbilityCueGroup, 51> ability_cues{{
    AbilityCueGroup{"jett/prime", 1}, {"jett/dash", 1}, {"jett/updraft", 1},
    {"jett/equip", 1}, {"jett/equip-weapon", 1}, {"jett/equip-dash", 1},
    {"jett/throw", 1}, {"jett/burst", 5}, {"jett/burst-last", 1},
    {"neon/equip", 1}, {"neon/bar", 2}, {"neon/slide", 7},
    {"neon/slide-whoosh", 6}, {"neon/slide-concrete", 4}, {"neon/slide-skid", 3},
    {"neon/jump", 3}, {"neon/land", 3}, {"neon/run", 8},
    {"neon/sprint", 8}, {"neon/air", 5},
    // agent-kits-v1: aim-audio/reyna.mjs (20..25)
    {"reyna/devour-start", 1}, {"reyna/devour-loop", 1}, {"reyna/devour-end", 1},
    {"reyna/dismiss-start", 1}, {"reyna/dismiss-loop", 1}, {"reyna/dismiss-end", 1},
    // agent-kits-v1: aim-audio/iso.mjs (26..39)
    {"iso/equip", 1}, {"iso/shield-form", 1}, {"iso/shield-form-hi", 1},
    {"iso/shield-refresh", 1}, {"iso/shield-refresh-hi", 1}, {"iso/aura", 1},
    {"iso/orb-spawn", 2}, {"iso/orb-shot", 1}, {"iso/orb-timeout", 1},
    {"iso/shield-break", 1}, {"iso/shield-break-lfe", 1}, {"iso/shield-timeout", 1},
    {"iso/focus-end", 1}, {"iso/ready", 1},
    // agent-kits-v1: aim-audio/raze-kit.mjs (40..45)
    {"raze-intercept/activate-energy", 1}, {"raze-intercept/activate-mechanical", 1},
    {"raze-intercept/throw", 1}, {"raze-intercept/satchel", 1},
    {"raze-intercept/fire", 1}, {"raze-intercept/explode", 1},
    // upstream-pick-a89394b: Jett Cloudburst (46..50)
    {"jett/equip-smoke", 1}, {"jett/smoke-throw", 1}, {"jett/smoke-flight", 1},
    {"jett/smoke-form", 1}, {"jett/smoke-loop", 1}
}};

inline std::string ability_clip(const AbilityCueGroup& group, unsigned variant = 0)
{
    return "aim-audio/" + std::string(group.path)
        + (group.variants > 1 ? "-" + std::to_string(variant % group.variants + 1) : "")
        + ".wav";
}

inline std::vector<std::string> ability_references()
{
    std::vector<std::string> files;
    for (const auto& group : ability_cues)
        for (unsigned i = 0; i < group.variants; ++i) files.push_back(ability_clip(group, i));
    return files;
}

}
