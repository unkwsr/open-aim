#include "av/sim/drill_shuffle.hpp"

#include "drill_runtime.hpp"

#include <algorithm>
#include <functional>
#include <string_view>

namespace av::sim::drill_detail {
namespace {

// port: app/drill-shuffle.js (v1.5.0) AGENTS @f74986c
constexpr std::string_view kAgents[] = {"phoenix", "astra", "breach", "brimstone", "chamber", "clove", "cypher",
    "deadlock", "fade", "gekko", "harbor", "iso", "jett", "kayo", "killjoy", "miks", "neon", "omen", "raze",
    "reyna", "sage", "skye", "sova", "tejo", "veto", "viper", "vyse", "waylay", "yoru"};

// port: app/drill-shuffle.js (v1.5.0) RIFLES @f74986c
constexpr std::string_view kRifles[] = {"vandal", "phantom"};

// jett-only-v1: every shuffled bot is Jett; flashers keep theirs.
std::vector<std::string> drill_pool() { return {"jett"}; }

// port: app/drill-shuffle.js (v1.5.0) two-agents-v1 @f74986c
std::vector<std::string> multi_pool(const std::string& key, Random& rng)
{
    std::vector<std::string> pool;
    pool.reserve(std::size(kAgents));
    for (const auto agent : kAgents) {
        if (agent != "jett") {
            pool.emplace_back(agent);
        }
    }
    // The upstream fixedKey path seeds the agent draw from the drill code, so the
    // same pair comes back on every Start. AimVal keeps that shape but draws with
    // its own seeded RNG instead of FNV-1a + xorshift.
    std::string seed_key = "drill-agents:";
    seed_key += key.empty() ? std::string{} : key;
    Random seeded{static_cast<std::uint32_t>(std::hash<std::string>{}(seed_key))};
    for (auto i = pool.size(); i > 0; --i) {
        std::swap(pool[seeded.index(i)], pool[i - 1]);
    }
    pool.insert(pool.begin(), "jett");
    return pool;
}

// Fisher-Yates, matching upstream's shuffle(list, rnd).
template <typename T>
std::vector<T> shuffled(const std::vector<T>& list, Random& rng)
{
    auto out = list;
    for (auto i = out.size(); i > 0; --i) {
        std::swap(out[rng.index(i)], out[i - 1]);
    }
    return out;
}

} // namespace

void apply_scene_shuffle(SceneDoc& doc, Random& rng, const std::string* shareCode)
{
    const auto it = doc.extras.find("aimShuffle");
    if (it == doc.extras.end() || !it->is_object()) {
        return;
    }
    const auto& cfg = *it;
    const auto groupsIt = cfg.find("groups");
    if (!cfg.contains("groups") || !groupsIt->is_array()) {
        return;
    }
    // two-agents-v1: a scene with aimShuffle.agentCount draws that many agents,
    // picked once per drill from the drill code; Jett is always one of them.
    std::vector<std::string> pool = drill_pool();
    if (cfg.contains("agentCount") && cfg.at("agentCount").is_number_integer()
        && cfg.at("agentCount").get<int>() > 1) {
        const int n = cfg.at("agentCount").get<int>();
        pool = multi_pool(shareCode ? *shareCode : std::string{}, rng);
        if (static_cast<int>(pool.size()) > n) {
            pool.resize(static_cast<std::size_t>(n));
        }
    }

    // The crouch draw uses the round RNG (new each Start, loads nothing).
    std::vector<std::size_t> crouchers;
    for (std::size_t i = 0; i < groupsIt->size(); ++i) {
        const auto& group = groupsIt->at(i);
        if (group.is_object() && group.value("crouchable", false)) {
            crouchers.push_back(i);
        }
    }
    // Fisher-Yates over indices, same shape as upstream's shuffle of the group list.
    for (auto i = crouchers.size(); i > 0; --i) {
        std::swap(crouchers[rng.index(i)], crouchers[i - 1]);
    }
    long crouchCount = 0;
    if (cfg.contains("crouch") && cfg.at("crouch").is_number_integer()) {
        crouchCount = cfg.at("crouch").get<long>();
    }
    if (crouchCount > static_cast<long>(crouchers.size())) {
        crouchCount = static_cast<long>(crouchers.size());
    }
    std::vector<bool> crouching(groupsIt->size(), false);
    for (long i = 0; i < crouchCount; ++i) {
        crouching[crouchers[static_cast<std::size_t>(i)]] = true;
    }

    // The agent bag is drawn lazily without repeats until the pool is exhausted.
    std::vector<std::string> bag;
    const auto nextAgent = [&] {
        if (bag.empty()) {
            bag = shuffled(pool, rng);
        }
        const auto agent = bag.back();
        bag.pop_back();
        return agent;
    };

    for (std::size_t i = 0; i < groupsIt->size(); ++i) {
        const auto& group = groupsIt->at(i);
        if (!group.is_object() || !group.contains("actors") || !group.at("actors").is_array()) {
            continue;
        }
        const bool keepLook = group.value("keepLook", false);
        const bool keepWeapon = group.value("keepWeapon", false);
        // Look and weapon draws happen per group even when the group has no
        // actors, matching upstream's draw order.
        const std::string look = keepLook ? std::string{} : nextAgent();
        const std::string weapon = keepWeapon
            ? std::string{}
            : std::string{kRifles[rng.index(std::size(kRifles))]};
        for (const auto& idValue : group.at("actors")) {
            if (!idValue.is_string()) {
                continue;
            }
            const auto& id = idValue.get_ref<const std::string&>();
            auto actorIt = std::find_if(doc.actors.begin(), doc.actors.end(),
                [&](const SceneActor& actor) { return actor.id == id; });
            if (actorIt == doc.actors.end()) {
                continue;
            }
            SceneActor& actor = *actorIt;
            if (!look.empty()) {
                // "phoenix" means the default look: drop any custom agent model.
                if (look == "phoenix") {
                    actor.body.look.reset();
                } else {
                    actor.body.look = look;
                }
            }
            if (!weapon.empty()) {
                actor.body.weapon = weapon;
            }
            if (group.value("crouchable", false) && cfg.contains("crouch")) {
                if (crouching[i]) {
                    actor.body.motion = "crouch";
                } else if (actor.body.motion && *actor.body.motion == "crouch") {
                    actor.body.motion.reset();
                }
            }
        }
    }
}

} // namespace av::sim::drill_detail