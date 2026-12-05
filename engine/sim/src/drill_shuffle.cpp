#include "av/sim/drill_shuffle.hpp"

#include "drill_runtime.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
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

// port: app/drill-shuffle.js seeded() @v1.5.0: FNV-1a over the key, then the same
// generator shape as upstream, so a drill code picks the same agents and rifles as upstream.
struct KeySeeded {
    std::uint32_t h = 2166136261u;
    explicit KeySeeded(std::string_view key)
    {
        for (const unsigned char ch : key) {
            h = (h ^ ch) * 16777619u;
        }
    }
    double next()
    {
        h += 0x6d2b79f5u;
        std::uint32_t t = (h ^ (h >> 15)) * (1u | h);
        t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
        return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
    }
    std::size_t index(std::size_t count) { return static_cast<std::size_t>(next() * count); }
};

// Draws from the drill-code generator when there is a code (upstream fixedKey), else the round RNG.
struct Pick {
    KeySeeded* keyed;
    Random* round;
    std::size_t index(std::size_t count) { return keyed ? keyed->index(count) : round->index(count); }
};

// Fisher-Yates, matching upstream's shuffle(list, rnd): i from n-1 down to 1, j = floor(rnd * (i + 1)).
template <typename T, typename R>
void shuffle_in_place(std::vector<T>& out, R& rng)
{
    for (auto i = out.size(); i > 1; --i) {
        std::swap(out[rng.index(i)], out[i - 1]);
    }
}

// port: app/drill-shuffle.js (v1.5.0) two-agents-v1
std::vector<std::string> multi_pool(const std::string& key)
{
    std::vector<std::string> pool;
    pool.reserve(std::size(kAgents));
    for (const auto agent : kAgents) {
        if (agent != "jett") {
            pool.emplace_back(agent);
        }
    }
    KeySeeded seeded{"drill-agents:" + key};
    shuffle_in_place(pool, seeded);
    pool.insert(pool.begin(), "jett");
    return pool;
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
        pool = multi_pool(shareCode ? *shareCode : std::string{});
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
    shuffle_in_place(crouchers, rng);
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
    // fixed-drill-models-v1: upstream main.js passes the drill code as fixedKey, so agents and
    // rifles repeat on every Start of the same drill; only crouching uses the round RNG.
    std::optional<KeySeeded> keyed;
    if (shareCode && !shareCode->empty()) {
        keyed.emplace("drill-models:" + *shareCode);
    }
    Pick pick{keyed ? &*keyed : nullptr, &rng};
    std::vector<std::string> bag;
    const auto nextAgent = [&] {
        if (bag.empty()) {
            bag = pool;
            shuffle_in_place(bag, pick);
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
            : std::string{kRifles[pick.index(std::size(kRifles))]};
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