#include "drill_runtime.hpp"
#include "drill_record.hpp"
#include "weapon_model.hpp"

#include <map>
#include <av/sim/drill_shuffle.hpp>

#include <algorithm>
#include <av/core/json.hpp>
#include <glm/geometric.hpp>

namespace av::sim {
namespace {

using namespace drill_detail;
using nlohmann::json;

Settings settings(const json& drill, const json& movement)
{
    const auto& combat = drill.at("combat");
    const auto& bots = drill.at("bots");
    const auto& base = movement.at("base");
    const auto& jump = movement.at("jump");
    const auto& capsule = movement.at("capsule");
    const auto& eye = movement.at("eye");
    const auto& smoke = drill.at("copycatSmoke");
    const double halfJump = jump.at("duration").get<double>() / 2;
    return {
        combat.at("playerHealth"), combat.at("botHealth"), combat.at("regenDelay"),
        combat.at("regenRate"), eye.at("stand"), eye.at("crouch"),
        combat.at("minTargetDistance"), combat.at("headOrLegChance"), capsule.at("radius"),
        capsule.at("halfHeight"), base.at("accel"), base.at("friction"), base.at("frictionMin"),
        base.at("braking"), base.at("maxSpeed"), movement.at("aboveMaxDecay"),
        2 * jump.at("height").get<double>() / (halfJump * halfJump), bots.at("jumpGravity"),
        bots.at("spawnGroundUp"), bots.at("spawnGroundDown"), bots.at("groundFollow"),
        bots.at("stopEpsilon"), bots.at("movingThreshold"), bots.at("turnJump"),
        bots.at("turnEpsilon"), bots.at("engagedTurnRate"), bots.at("idleTurnRate"),
        bots.at("engagedTurnEase"), bots.at("idleTurnEase"), combat.at("resumeRunRatio"),
        combat.at("strafeFireRatio"), combat.at("rankRange"), combat.at("sightGraceTicks"),
        range(combat.at("fireInterval")), range(combat.at("resumeDelay")),
        movement.at("crouch").at("transitionSeconds"),
        movement.at("modes").at("crouch").at("maxSpeed"),
        smoke.at("radius"), smoke.at("expansion"), smoke.at("life"), smoke.at("fade"),
        smoke.at("growCurve"), smoke.at("fadeCurve"), bots.at("tagFarMeters"), bots.at("tag"),
        FlashRules::load(drill)
    };
}

// port: app/site/next/js/OkAdunfX.js (beautified 12893-12905) @f74986c
// A Studio drill may list extra starts. The round seed picks one and the scene keeps only it.
void pick_player_spawn(SceneDoc& doc, std::uint32_t seed)
{
    if (doc.playerSpawns.empty()) {
        return;
    }
    std::vector<PlayerSpawn> starts{doc.playerSpawn};
    starts.insert(starts.end(), doc.playerSpawns.begin(), doc.playerSpawns.end());
    std::uint32_t hash = seed ^ 2654435769u;
    hash = (hash ^ (hash >> 16)) * 73244475u;
    hash = (hash ^ (hash >> 16)) * 73244475u;
    hash ^= hash >> 16;
    doc.playerSpawn = starts[hash % starts.size()];
    doc.playerSpawns.clear();
}

// port: app/site/next/js/BPUvDycd.js (beautified 8-42) @f74986c
int moment_stars(const std::optional<double>& parSeconds, const DrillResult& result)
{
    const auto round2 = [](double value) { return std::round(value * 100) / 100; };
    if (result.endReason != "cleared") {
        return 0;
    }
    const double seconds = round2(std::max(0.0, result.time));
    const bool allDowned = result.targetsTotal && result.kills >= *result.targetsTotal;
    const bool unhurt = result.damageTaken <= 0;
    if (!parSeconds || *parSeconds <= 0) {
        return allDowned ? (unhurt ? 3 : 2) : 1;
    }
    const double par = round2(*parSeconds);
    if (seconds > round2(par * 1.5)) {
        return 1;
    }
    return seconds <= par && unhurt && allDowned ? 3 : 2;
}

Vec3 direction(ViewAngles view)
{
    const double cosine = std::cos(view.pitch);
    return {-std::sin(view.yaw) * cosine, std::sin(view.pitch), -std::cos(view.yaw) * cosine};
}

}

// A lethal enemy shot held back by lethal grace, applied a moment later.
struct HeldShot {
    std::uint32_t botId = 0;
    std::uint64_t bornTick = 0;
    std::int64_t tick = 0;
    DrillEnemyShot shot;
};

// port: app/site/next/js/CnrSARj_.js:12-14 @91eb5be
struct WaveState {
    json config, plans = json::array();
    Random rng;
    int index = -1, started = 0;
    bool live = false, over = false;
    double nextAt = 0, startAt = 0;
    std::vector<int> bag;
    struct Entry {
        std::string id;
        double at = 0;
        int left = 1;
        bool armed = false, pending = true, came = false;
    };
    std::vector<Entry> entries;
};

struct DrillRound::State {
    const DrillBodies& bodies;
    const MovementRules& movement;
    const WeaponRules& weapons;
    const CollisionWorld& collision;
    const ProjectileWorld& projectiles;
    const ProjectileWorld& botGround;
    DrillFile drill;
    Settings tuning;
    json rules;
    AbilityRules abilityRules;
    const WeaponDefinition* weapon;
    WeaponState gun;
    const WeaponDefinition* baseWeapon;
    WeaponState baseGun;
    AbilityState ability;
    AbilityView abilityView;
    std::vector<AbilityEvent> abilityEvents;
    std::vector<AbilityEvent> pendingAbilityEvents;
    std::string abilityWeaponId;
    bool abilityWeaponActive = false;
    struct PendingEquip {
        std::string id;
        WeaponState state;
        double readySeconds = 0;
    };
    std::optional<PendingEquip> pendingEquip;
    ShotRandom random;
    PlayerState player;
    DrillResult result;
    std::vector<Spawner> spawners;
    std::vector<Dispatcher> dispatchers;
    std::optional<WaveState> waves;
    std::vector<Bot> actors;
    std::vector<MovementBlocker> blockers;
    std::vector<DrillBot> views;
    std::vector<DrillSpawn> spawns;
    std::vector<DrillEnemyShot> enemyShots;
    std::vector<HeldShot> heldShots;
    std::vector<DrillHit> hits;
    // round-record-v1
    record::Recorder recorder;
    std::vector<std::uint32_t> tickKills;
    DrillBodies::Shapes recordShapes{};
    std::vector<DrillFlash> flashes;
    std::vector<DrillFlashThrow> flashThrows;
    DrillBlind blind;
    ResolvedShot resolved;
    std::vector<DrillBodies::Shapes> shapes;
    std::vector<ShotTarget> targets;
    // presented-hit-v1 (port: app/site/local/presented-hitboxes.mjs): bot hit shapes as they were
    // before this tick moved the bots, i.e. the frame on screen when the click came in.
    struct PresentedTarget {
        std::uint32_t id{};
        std::uint64_t bornTick{};
        bool humanoid{};
        std::size_t count{};
        DrillBodies::Shapes shapes{};
    };
    std::vector<PresentedTarget> presented;
    std::int64_t presentedTick = -1;
    std::int64_t tick = 0, lastKill = -1, lastHurt = -1;
    std::uint32_t equipCount = 0;
    std::uint32_t lastId = 0;
    std::size_t misses = 0, expired = 0;
    double killScore = 0, reactionScore = 0, coverage = 0;
    double health, armor, armorMax, armorAbsorb, armorPool, armorReserve;
    std::map<std::string, std::array<double, 3>, std::less<>> armorTable; // kind -> points, absorb, pool
    std::string armorKind;

    // port: app/site/next/js/BiMsX6Xn.js (w5: armorKind, armor = points, armorPool = pool) @buy-menu-v1
    bool buy_armor(std::string_view kind)
    {
        const auto it = armorTable.find(kind);
        if (it == armorTable.end()) return false;
        armorKind = std::string(kind);
        armor = armorMax = it->second[0];
        armorAbsorb = it->second[1];
        armorPool = armorReserve = it->second[2];
        return true;
    }
    bool tracking, trackingZones, trackPct, trackMs, botSmokes;
    std::vector<PropSmoke> propSmokes;
    std::size_t sceneSmokeCount = 0;
    std::array<double, 3> killPoints;
    double reactionBonus, quickReaction, slowReaction, trackingPoints, trackingBody;
    double expiredPenalty;
    
    // port: app/site/next/js/CnrSARj_.js (beautified 10038-10220) @f74986c
    MoveDodgeState moveDodgeState;
    MoveDodgeRules moveDodgeRules;
    MirrorHistory mirrorHistory;
    HunterSharedState hunterState;

    State(DrillFile file, const std::filesystem::path& drillRules,
          const DrillBodies& bodyRules, const MovementRules& movementRules,
          const WeaponRules& weaponRules, const CollisionWorld& pawn,
          const ProjectileWorld& bullets, const DrillOptions& options)
        : bodies(bodyRules), movement(movementRules), weapons(weaponRules), collision(pawn),
          projectiles(bullets), botGround(options.botGround ? *options.botGround : bullets),
          drill(std::move(file)),
          rules(av::read_json(drillRules)),
          abilityRules(AbilityRules::load(
              av::read_json(drillRules.parent_path() / "upstream.json"))),
          weapon(&weapons.weapon(drill.doc.rules.weapon)),
          gun(equip_weapon(*weapon)), baseWeapon(weapon), baseGun(gun), random(seed(options))
    {
        tuning = settings(rules, movementRules.document());
        const auto scene = drill.doc.rules;
        const auto chosen = scene.agent ? agent_from_string(*scene.agent)
            : options.agent.value_or(AgentId::jett);
        ability.agent = chosen == AgentId::none ? AgentId::jett : chosen;
        // port: app/site/local/jett-kit.mjs, neon-kit.mjs, chamber-kit.mjs @f74986c
        // Jett and Neon need a movable, non-melee round or their own scene rules. Chamber
        // needs any non-melee weapon; upstream does not require a movable round for it.
        const bool melee = scene.weapon == "melee";
        const auto agentKey = agent_name(ability.agent);
        const bool sceneOptIn = !melee && scene.playerMovable
            || scene.extras.contains(agentKey) && !scene.extras.at(agentKey).is_null();
        const bool kitEnabled = (ability.agent == AgentId::chamber
            || ability.agent == AgentId::reyna || ability.agent == AgentId::iso
            || ability.agent == AgentId::raze) ? !melee : sceneOptIn;
        ability.enabled = abilityRules.enabled && scene.abilities.value_or(true) && kitEnabled;
        ability.tailwindCharges = abilityRules.jett.tailwind.maxCharges;
        ability.updraftCharges = abilityRules.jett.updraft.maxCharges;
        ability.blades = abilityRules.jett.bladestormKnives;
        ability.cloudburst.charges = abilityRules.jett.cloudburst.maxCharges;
        ability.headhunterAmmo = weapons.weapon(
            abilityRules.chamber.headhunterWeapon).magazineSize;
        ability.tourdeforceAmmo = weapons.weapon(
            abilityRules.chamber.tourdeforceWeapon).magazineSize;
        ability.reCharges = abilityRules.reyna.devourCharges;
        ability.reHealth = tuning.health;
        ability.isoCharges = abilityRules.iso.charges;
        ability.rzCharges = abilityRules.raze.charges;
        apply_rank(drill, rules, options, result);
        // port: app/drill-shuffle.js (v1.5.0) Creator-to-lobby scene shuffle @f74986c
        const std::string* share = drill.item.shareCode.empty() ? nullptr : &drill.item.shareCode;
        Random shuffleRng{seed(options)};
        drill_detail::apply_scene_shuffle(drill.doc, shuffleRng, share);
        pick_player_spawn(drill.doc, seed(options));
        const Random round{seed(options)};
        spawners = make_spawners(drill.doc, round);
        dispatchers = make_dispatchers(drill.doc, round);
        if (const auto it = drill.doc.extras.find("waves"); it != drill.doc.extras.end()
            && it->is_object() && it->contains("plans") && (*it)["plans"].is_array()) {
            waves.emplace();
            waves->config = *it;
            waves->rng = round.fork(57005);
            waves->nextAt = std::max(0.0, it->value("first", 0.0));
            for (const auto& plan : (*it)["plans"]) {
                if (plan.is_object() && plan.contains("bots") && plan["bots"].is_array()
                    && !plan["bots"].empty()) waves->plans.push_back(plan);
            }
            waves->over = waves->plans.empty();
        }
        result.targetsTotal = targets_total(drill.doc, dispatchers);
        propSmokes = make_prop_smokes(drill.doc, rules);
        sceneSmokeCount = propSmokes.size();
        botSmokes = !propSmokes.empty()
            || std::ranges::any_of(drill.doc.actors, [](const SceneActor& actor) {
            return std::ranges::any_of(actor.behaviors, [](const Behavior& entry) {
                const auto* replay = entry.as<ReplayBehavior>();
                return replay && !replay->smokes.empty();
            });
        });
        reset_player();
        player.view.yaw = drill.doc.playerSpawn.yaw;
        const auto& score = rules.at("scoring");
        tracking = drill.doc.rules.scoring == "tracking";
        trackingZones = tracking && drill.doc.rules.extras.value("trackingZones", false);
        trackPct = tracking && drill.doc.rules.extras.value("trackPct", false);
        trackMs = tracking && drill.doc.rules.extras.value("trackMs", false);
        result.trackingZones = trackingZones;
        result.trackPct = trackPct;
        result.trackMs = trackMs;
        killPoints = score.at("killPoints");
        reactionBonus = score.at("reactionBonus");
        quickReaction = score.at("quickReaction");
        slowReaction = score.at("slowReaction");
        trackingPoints = score.at("trackingPoints");
        trackingBody = score.at("trackingBody");
        expiredPenalty = std::max(0.0, drill.doc.rules.extras.value("expiredPenalty", 0.0));
        
        // port: app/site/next/js/CnrSARj_.js (beautified 10038-10220) @f74986c
        moveDodgeRules = move_dodge_rules(drill.doc.rules.extras);
        const auto kind = drill.doc.rules.extras.value("startArmor", std::string("heavy"));
        // buy-menu-v1: keep the armor table so the buy menu can swap kinds mid-round.
        for (const auto& [name, row] : rules.at("combat").at("armor").items()) {
            armorTable[name] = row.get<std::array<double, 3>>();
        }
        armorKind = kind == "none" ? std::string() : kind;
        const std::array<double, 3> armorSettings = kind == "none" ? std::array<double, 3>{}
            : rules.at("combat").at("armor").at(kind).get<std::array<double, 3>>();
        armor = armorMax = armorSettings[0];
        armorAbsorb = armorSettings[1];
        armorPool = armorReserve = armorSettings[2];
        health = tuning.health;
    }

    std::uint32_t seed(const DrillOptions& options) const
    {
        return options.seed.value_or(static_cast<std::uint32_t>(drill.doc.meta.seed));
    }

    // port: app/site/next/js/BiMsX6Xn.js (v5 initial player) @f74986c
    void reset_player()
    {
        const auto& spawn = drill.doc.playerSpawn;
        player.position = point(spawn.position);
        player.velocity = {};
        player.grounded = true;
        player.stationaryTicks = 0;
        player.jumpStartY = player.position.y;
        player.jumpHighY = player.position.y;
        player.landSlowElapsed = 0;
        player.landSlowIntensity = 0;
    }

    // port: app/site/next/js/BiMsX6Xn.js (b5 fall respawn) @f74986c
    void respawn_player()
    {
        reset_player();
        player.grounded = false;
    }

    // Ability events emitted between ticks (weapon key, slot switch) survive the next clear.
    void stage_pending_events(std::size_t before)
    {
        if (abilityEvents.size() > before) {
            pendingAbilityEvents.insert(pendingAbilityEvents.end(),
                abilityEvents.begin() + static_cast<std::ptrdiff_t>(before), abilityEvents.end());
            abilityEvents.resize(before);
        }
    }

    // port: app/site/next/js/CnrSARj_.js (Blade Storm toggle, chamber-kit-v1) @f74986c
    void save_ability_ammo()
    {
        if (!abilityWeaponActive) {
            return;
        }
        if (abilityWeaponId == abilityRules.jett.bladestormWeapon) {
            ability.blades = gun.magazine;
        } else if (abilityWeaponId == abilityRules.chamber.headhunterWeapon) {
            ability.headhunterAmmo = gun.magazine;
        } else if (abilityWeaponId == abilityRules.chamber.tourdeforceWeapon) {
            ability.tourdeforceAmmo = gun.magazine;
        }
    }

    void end_ability_weapon()
    {
        if (!abilityWeaponActive) {
            return;
        }
        save_ability_ammo();
        const auto slot = abilityWeaponId == abilityRules.jett.bladestormWeapon ? AbilitySlot::x
            : abilityWeaponId == abilityRules.chamber.headhunterWeapon ? AbilitySlot::q
                                                                       : AbilitySlot::x;
        abilityEvents.push_back({AbilityEventType::end, slot, 0, "weapon"});
        abilityWeaponActive = false;
        abilityWeaponId.clear();
        ability.bladestormActive = false;
        ability.chamberActive = false;
        weapon = baseWeapon;
        gun = baseGun;
        if (weapon->id == "melee") {
            // port: app/site/next/js/OkAdunfX.js:852,948 (Ur clears melee events, reset to katana) @91eb5be
            gun.naru = {av::melee::NaruForm::katana, -1, true};
            gun.melee = {};
        }
        gun.tick = tick;
        gun.equipReadyTick = tick + static_cast<std::int64_t>(
            std::ceil(baseWeapon->equipReadySeconds * tick_rate - 1e-9));
        ++equipCount;
    }

    void begin_ability_weapon(std::string_view id, int ammo)
    {
        if (abilityWeaponActive) {
            save_ability_ammo();
            if (abilityWeaponId == id) {
                end_ability_weapon();
                return;
            }
        } else {
            baseWeapon = weapon;
            baseGun = gun;
        }
        weapon = &weapons.weapon(id);
        gun = equip_weapon(*weapon);
        gun.tick = tick;
        gun.equipReadyTick = tick + static_cast<std::int64_t>(
            std::ceil(weapon->equipReadySeconds * tick_rate - 1e-9));
        gun.magazine = ammo;
        abilityWeaponActive = true;
        abilityWeaponId = id;
        ability.bladestormActive = id == abilityRules.jett.bladestormWeapon;
        ability.chamberActive = !ability.bladestormActive;
        abilityEvents.push_back({AbilityEventType::swap,
            ability.bladestormActive ? AbilitySlot::x
                : id == abilityRules.chamber.headhunterWeapon ? AbilitySlot::q : AbilitySlot::x,
            0, "equip"});
        ++equipCount;
    }

    void apply_ability_weapon(AbilityWeaponRequest request)
    {
        switch (request) {
        case AbilityWeaponRequest::bladeStorm:
            if (!abilityRules.jett.bladestorm) {
                return;
            }
            if (!ability.bladestormActive && ability.blades <= 0) {
                return;
            }
            begin_ability_weapon(abilityRules.jett.bladestormWeapon, ability.blades);
            break;
        case AbilityWeaponRequest::chamberHeadhunter:
            if (!abilityRules.chamber.headhunter) {
                return;
            }
            begin_ability_weapon(abilityRules.chamber.headhunterWeapon,
                                 ability.headhunterAmmo);
            break;
        case AbilityWeaponRequest::chamberTourdeForce:
            if (!abilityRules.chamber.tourdeforce) {
                return;
            }
            begin_ability_weapon(abilityRules.chamber.tourdeforceWeapon,
                                 ability.tourdeforceAmmo);
            break;
        default:
            break;
        }
    }

    [[nodiscard]] double floor_distance() const
    {
        // port: app/site/next/js/CnrSARj_.js (wD pawn ray) and jett-kit.mjs @f74986c
        const auto& glide = abilityRules.jett.glide;
        const double reach = glide.floorRayMeters;
        const double hit = collision.floor_distance(
            player.position + Vec3{0, glide.floorRayOffset, 0}, reach,
            glide.floorRayMinNormal);
        return hit < reach ? std::max(0.0, hit - glide.floorRayOffset)
                           : std::numeric_limits<double>::infinity();
    }

    // port: app/site/local/weapon-loadout.mjs (select) @f74986c
    // port: app/site/next/js/CnrSARj_.js (switch request and equipTick) @f74986c
    void equip(std::string_view id, WeaponState state, double readySeconds)
    {
        // agent-kits-v1: reyna-switch-mid-dismiss-v1 (CnrSARj_.js:20850,22519).
        if (ability.enabled && ability.agent == AgentId::reyna && reyna_hands_busy(ability, tick)) {
            pendingEquip = PendingEquip{std::string(id), state, readySeconds};
            return;
        }
        const auto before = abilityEvents.size();
        // A slot switch while an ability weapon is out returns the held gun and then
        // applies the requested slot, so the player's choice wins over the restore.
        if (abilityWeaponActive) {
            end_ability_weapon();
        }
        weapon = &weapons.weapon(id);
        state.tick = tick;
        state.zoomLevel = 0;
        state.adsAmount = 0;
        state.zoomMagnification = state.zoomFrom = state.zoomTarget = 1;
        state.zoomAmount = 1;
        state.zoomDuration = 0;
        state.zoomUnlockTick = 0;
        state.reloadEndTick = 0;
        state.burstRemaining = 0;
        state.firedThisPress = false;
        if (weapon->id == "melee") state.viewmodel_burst = {};
        state.equipReadyTick = tick + std::max<std::int64_t>(0,
            std::llround(readySeconds * tick_rate));
        if (weapon->id == "melee") {
            // port: app/site/next/js/OkAdunfX.js:852,948 (Ur clears melee events, reset to katana) @91eb5be
            state.naru = {av::melee::NaruForm::katana, -1, true};
            state.melee = {};
        } else {
            state.naru.was_melee = false;
        }
        gun = state;
        ++equipCount;
        stage_pending_events(before);
    }

    void cancel_ability_weapon()
    {
        const auto before = abilityEvents.size();
        end_ability_weapon();
        stage_pending_events(before);
    }

    void snapshot_presented()
    {
        presented.clear();
        for (const auto& actor : actors) {
            const auto& bot = actor.view;
            if (!bot.visible || !bot.alive) continue;
            auto& entry = presented.emplace_back();
            entry.id = bot.id;
            entry.bornTick = bot.bornTick;
            entry.humanoid = bot.body->shape == BodyShape::humanoid;
            entry.count = bodies.place(*bot.body, bot_pose(bot), entry.shapes).size();
        }
        presentedTick = tick;
    }

    void make_targets()
    {
        shapes.resize(actors.size());
        targets.clear();
        for (std::size_t i = 0; i < actors.size(); ++i) {
            const auto& bot = actors[i].view;
            if (!bot.visible || !bot.alive) {
                continue;
            }
            if (presentedTick == tick) {
                // Same bot (id and spawn) as on screen: test the shown pose; damage stays live.
                const auto shown = std::ranges::find_if(presented, [&](const PresentedTarget& t) {
                    return t.id == bot.id && t.bornTick == bot.bornTick;
                });
                if (shown != presented.end()) {
                    targets.push_back({bot.id, std::span<const HitShape>(shown->shapes.data(), shown->count),
                                       shown->humanoid});
                    continue;
                }
            }
            const auto boxes = bodies.place(*bot.body, bot_pose(bot), shapes[i]);
            targets.push_back({bot.id, boxes, bot.body->shape == BodyShape::humanoid});
        }
    }

    // port: app/site/next/js/OkAdunfX.js (beautified 421-467, 9565-9627) @f74986c
    void killed(Bot& bot)
    {
        bot.view.alive = false;
        bot.tagType = -1;
        bot.killedTick = tick;
        ++result.kills;
        tickKills.push_back(bot.view.id);
        recorder.out.kills.push_back({tick, bot.view.id, std::string(bot.view.templateId),
            std::ranges::any_of(hits, [&](const DrillHit& h) { return h.id == bot.view.id && h.zone == HitZone::head; }),
            bot.view.position.x + bot.view.offset.x, bot.view.position.z + bot.view.offset.z});
        std::optional<std::int64_t> reactionTicks;
        killScore += killPoints[std::min<std::size_t>(misses, killPoints.size() - 1)];
        const auto killMisses = static_cast<std::uint64_t>(misses);
        misses = 0;
        if (drill.doc.empty_arena()) {
            auto reaction = tick - static_cast<std::int64_t>(bot.view.bornTick);
            if (lastKill >= 0) {
                reaction = std::min(reaction, tick - lastKill);
            }
            reactionTicks = reaction;
            reactionScore += reactionBonus * std::clamp(
                (slowReaction - reaction * tick_seconds) / (slowReaction - quickReaction),
                0.0, 1.0);
        }
        result.killLog.push_back({bot.view.id, killMisses, reactionTicks});
        lastKill = tick;
        if (ability.enabled && ability.agent == AgentId::reyna) {
            reyna_on_kill(ability, abilityRules, bot.view.id,
                          bot.view.position + bot.view.offset, tick, abilityEvents);
        }
    }

    // port: app/site/next/js/BiMsX6Xn.js T5 and CnrSARj_.js __aimKRFlush @91eb5be
    void apply_kill_refill()
    {
        const auto& scene = drill.doc.rules;
        const bool healOnKill = scene.healOnKill.value_or(false);
        const double ha = scene.extras.value("healAmount", 0.0);
        const bool part = ha > 0.0 && ha < tuning.health;
        const bool hp = healOnKill;
        const bool sh = scene.shieldOnKill.has_value()
            ? *scene.shieldOnKill
            : (hp && !part);
        if (hp) {
            health = part ? std::min(tuning.health, std::max(0.0, health) + ha)
                          : tuning.health;
        }
        if (sh && armorMax > 0) {
            const double sa = scene.shieldAmount.value_or(0.0);
            if (sa > 0.0 && sa < armorMax) {
                armor = std::min(armorMax, std::max(0.0, armor) + sa);
            } else {
                armor = armorMax;
                if (armorReserve > 0) {
                    armorPool = armorReserve;
                }
            }
        }
    }

    void flush_kill_refills(int count)
    {
        if (count <= 0) {
            return;
        }
        const auto& scene = drill.doc.rules;
        if (!scene.healOnKill.value_or(false) && !scene.shieldOnKill.value_or(false)) {
            return;
        }
        if (scene.playerDeath == "endRound" && health <= 0) {
            return;
        }
        for (int i = 0; i < count; ++i) {
            apply_kill_refill();
        }
    }

    // port: app/site/next/js/CnrSARj_.js:12-14 @91eb5be
    void step_waves(const Frame& frame)
    {
        if (!waves || waves->over) return;
        auto& w = *waves;
        const auto size = static_cast<int>(w.plans.size());
        const auto order = w.config.value("order", std::string{});
        if (!w.live) {
            if (frame.elapsed < w.nextAt) return;
            int pick = 0;
            if (size > 1 && order == "sequence") {
                pick = (w.index + 1) % size;
            } else if (size > 1 && order == "weighted") {
                double total = 0;
                for (const auto& plan : w.plans) total += std::max(0.0, plan.value("weight", 0.0));
                if (total <= 0) pick = static_cast<int>(w.rng.index(size));
                else {
                    double value = w.rng.next() * total;
                    pick = size - 1;
                    for (int i = 0; i < size; ++i) {
                        value -= std::max(0.0, w.plans[i].value("weight", 0.0));
                        if (value < 0) { pick = i; break; }
                    }
                }
            } else if (size > 1) {
                if (w.bag.empty()) {
                    for (int i = 0; i < size; ++i) w.bag.push_back(i);
                    for (int i = size - 1; i > 0; --i)
                        std::swap(w.bag[i], w.bag[w.rng.index(i + 1)]);
                    if (w.bag.front() == w.index)
                        std::swap(w.bag.front(), w.bag[1 + w.rng.index(size - 1)]);
                }
                pick = w.bag.front();
                w.bag.erase(w.bag.begin());
            }
            w.index = pick;
            ++w.started;
            w.live = true;
            w.startAt = frame.elapsed;
            w.entries.clear();
            const auto& plan = w.plans[pick];
            for (const auto& row : plan["bots"]) {
                if (!row.is_object() || !row.contains("d") || !row["d"].is_string()) continue;
                const auto id = row["d"].get<std::string>();
                w.entries.push_back({id, std::max(0.0, row.value("at", 0.0)),
                    std::max(1, row.value("n", 1))});
                const auto d = std::ranges::find(dispatchers, id, &Dispatcher::id);
                if (d != dispatchers.end() && !d->gate.afterKill.empty()) {
                    d->gate.killSeen = frame.tick;
                    d->gate.initialized = true;
                    d->gate.killWait = row.value("free", false) || row.value("first", false)
                        ? std::optional(frame.elapsed) : std::nullopt;
                }
            }
            if (w.started > 1 && plan.value("refill", true)) {
                if (w.config.value("hp", false)) {
                    const double amount = w.config.value("hpAmount", 0.0);
                    if (amount > 0 && amount < 100) health = std::min(tuning.health, std::max(0.0, health) + amount);
                    // port: app/site/next/js/BiMsX6Xn.js T5 @91eb5be, non-kill heal
                    else { health = tuning.health; armor = armorMax; }
                }
                if (w.config.value("ammo", false) && drill.doc.rules.limitedAmmo.value_or(false)) {
                    gun.magazine = weapon->magazineSize;
                    gun.reloadEndTick = 0;
                }
            }
        }
        for (auto& entry : w.entries) {
            if (entry.pending && frame.elapsed >= w.startAt + entry.at) {
                entry.pending = false;
                entry.armed = true;
            }
        }
        const auto belongs = [&](const Bot& bot) {
            return std::ranges::any_of(w.entries, [&](const auto& e) { return e.id == bot.view.spawnerId; });
        };
        const double limit = w.config.value("limit", 0.0);
        const bool timeout = limit > 0 && frame.elapsed >= w.startAt + limit;
        if (timeout) {
            for (auto& bot : actors) if (bot.view.alive && belongs(bot)) {
                bot.view.alive = bot.view.visible = false;
                bot.expiredTick = frame.tick;
                bot.leaveAt = -1;
            }
        }
        const bool pending = std::ranges::any_of(w.entries, [](const auto& e) { return e.pending || e.armed; });
        const bool alive = std::ranges::any_of(actors, [&](const auto& bot) { return bot.view.alive && belongs(bot); });
        if (!timeout && (pending || alive)) return;
        w.live = false;
        const int count = std::max(0, w.config.value("count", 0));
        if (count && w.started >= count) { w.over = true; return; }
        double lo = 0, hi = 0;
        const auto& next = w.plans[(w.index + 1) % size];
        if (order == "sequence" && next.contains("gap") && next["gap"].is_number()) {
            lo = hi = next["gap"].get<double>();
        } else if (w.config.contains("gap") && w.config["gap"].is_array() && w.config["gap"].size() >= 2) {
            lo = w.config["gap"][0].get<double>(); hi = w.config["gap"][1].get<double>();
        } else if (w.config.contains("gap") && w.config["gap"].is_number()) {
            lo = hi = w.config["gap"].get<double>();
        }
        lo = std::max(0.0, lo); hi = std::max(lo, hi);
        w.nextAt = frame.elapsed + (hi > lo ? w.rng.range({lo, hi}) : lo);
    }

    // port: app/site/next/js/CnrSARj_.js (beautified 2653-2678) @f74986c
    void player_shot(const WeaponShot& shot)
    {
        ++result.shots;
        result.shootingErrors.push_back(DrillResult::ErrorSample::from_shot(
            static_cast<std::uint64_t>(tick), shot));
        resolved = resolve_weapon_shot(projectiles, weapons, *weapon, shot, targets);
        const bool invincible = drill.doc.rules.extras.value("targetsInvincible", false);
        for (const auto& pellet : resolved.pellets) {
            const auto damage = [&](const ShotImpact& hit) {
                if (!hit.actor || !hit.zone) {
                    return;
                }
                // Ported from open-aim/app/site/next/js/index.uPZ7wDgX.js @ 91eb5be (rules.headshotOnly).
                if (drill.doc.rules.extras.value("headshotOnly", false) && *hit.zone != HitZone::head) {
                    return;
                }
                const auto bot = std::ranges::find_if(actors, [&](const Bot& item) {
                    return item.view.id == *hit.actor;
                });
                double dealt = hit.damage;
                if (bot != actors.end() && bot->actor->dotBody.value_or(false)) {
                    if (shot.buckyAlternate && &pellet == &resolved.pellets.front()
                        && pellet.first && &hit == &*pellet.first && weapon->model) {
                        dealt = weapon->model->altDamage[static_cast<std::size_t>(HitZone::body)]
                            * hit.wallMultiplier;
                    } else {
                        dealt = weapon_damage(*weapon, HitZone::body, hit.distance)
                            * hit.wallMultiplier;
                    }
                }
                hits.push_back({*hit.actor, *hit.zone, dealt});
                if (bot == actors.end() || !bot->view.alive || invincible) {
                    return;
                }
                bot->view.health -= dealt;
                if (bot->view.health <= 0) {
                    killed(*bot);
                    refill_weapon_on_kill(gun, *weapon, shot);
                } else if (bot->actor->hitSlow.value_or(false)) {
                    const int type = hit.wallMultiplier < 1 ? 2
                        : shot.pelletCount > 1 && hit.distance > tuning.tagFarMeters ? 1 : 0;
                    if (tuning.tag[type][1] <= tag_scale(*bot, tuning)) {
                        bot->tagType = type;
                        bot->tagTime = 0;
                    }
                }
            };
            if (pellet.first) {
                damage(*pellet.first);
            }
            for (const auto& impact : pellet.additional) {
                damage(impact);
            }
        }
        if (!hits.empty()) {
            ++result.hits;
            const ShotImpact* primary = resolved.primary < resolved.pellets.size()
                && resolved.pellets[resolved.primary].first
                ? &*resolved.pellets[resolved.primary].first : nullptr;
            const auto first = primary && primary->actor ? std::ranges::find_if(
                actors, [&](const Bot& item) { return item.view.id == *primary->actor; })
                : actors.end();
            if (first != actors.end() && first->view.body->shape == BodyShape::humanoid) {
                ++result.humanoidHits;
                result.headshots += primary->zone == HitZone::head;
            }
        } else if (!targets.empty()) {
            ++misses;
        }
    }

    // port: app/site/next/js/BiMsX6Xn.js (beautified 6821-6873) @f74986c
    // port: app/site/next/js/CnrSARj_.js (beautified 2713-2795) @f74986c
    // openVaim 1.5.0 post-kill-grace-v1: CnrSARj_.js __aimPKOn. A kill opens a window
    // (rules.postKillGrace seconds, default 1, false turns it off) where a shot that
    // would kill the player misses instead.
    [[nodiscard]] bool post_kill_grace() const
    {
        const auto& value = drill.doc.rules.extras.value("postKillGrace", nlohmann::json(1.0));
        if (!value.is_number() && !value.is_boolean()) return post_kill_window(1.0);
        if (value.is_boolean()) return value.get<bool>() && post_kill_window(1.0);
        return post_kill_window(value.get<double>());
    }

    [[nodiscard]] bool post_kill_window(double seconds) const
    {
        const auto window = static_cast<std::int64_t>(std::llround(seconds * 128));
        return window > 0 && lastKill >= 0 && tick >= lastKill && tick - lastKill <= window;
    }

    // Armor first, then health; returns the damage dealt.
    double take_damage(double raw)
    {
        if (ability.enabled && ability.agent == AgentId::reyna && reyna_protected(ability, tick)) {
            return 0.0;
        }
        if (ability.enabled && ability.agent == AgentId::iso && iso_absorb(ability, tick, raw)) {
            abilityEvents.push_back({AbilityEventType::end, AbilitySlot::e, 0, "isoShieldBreak"});
            return 0.0;
        }
        const double absorbed = std::min(armor, raw * armorAbsorb);
        const double lost = std::min(health, raw - absorbed);
        armor -= absorbed;
        health -= lost;
        if (absorbed + lost > 0) {
            lastHurt = tick;
            if (ability.enabled && ability.agent == AgentId::reyna) {
                reyna_damage(ability, abilityRules, absorbed + lost, health, tick);
            }
        }
        return absorbed + lost;
    }

    void record_enemy_shot(DrillEnemyShot shot)
    {
        shot.healthAfter = health;
        ++result.enemyShotsFaced;
        if (shot.hit) {
            ++result.enemyShotsHit;
            result.damageTaken += shot.damage;
        }
        enemyShots.push_back(std::move(shot));
        if (health <= 0 && drill.doc.rules.playerDeath == "endRound") {
            result.playerDied = result.complete = true;
        }
    }

    // Rush mimic bots (replay copy 1) skip move-dodge and lethal grace upstream.
    static bool mimic(const Bot& bot)
    {
        return std::ranges::any_of(bot.actor->behaviors, [](const auto& behavior) {
            const auto* replay = behavior.template as<ReplayBehavior>();
            return replay && replay->extras.value("copy", 0) == 1;
        });
    }

    static DrillEnemyShot traded_miss(DrillEnemyShot shot, int traded)
    {
        shot.hit = false;
        shot.damage = 0;
        shot.traded = traded;
        return shot;
    }

    // openVaim 1.5.0 lethal-grace-v1: CnrSARj_.js hB queue. A held lethal shot lands
    // 0.15 s later unless its bot died or respawned, or post-kill grace started.
    void apply_held_shots()
    {
        const auto hold = static_cast<std::int64_t>(std::llround(0.15 * 128));
        std::vector<HeldShot> waiting;
        for (auto& held : heldShots) {
            if (held.tick > tick) continue;
            if (tick - held.tick < hold) {
                waiting.push_back(std::move(held));
                continue;
            }
            const auto bot = std::ranges::find_if(actors, [&](const Bot& b) {
                return b.view.id == held.botId;
            });
            if (bot == actors.end() || !bot->view.alive || bot->view.bornTick != held.bornTick) {
                record_enemy_shot(traded_miss(std::move(held.shot), 1));
            } else if (post_kill_grace()) {
                record_enemy_shot(traded_miss(std::move(held.shot), 2));
            } else {
                held.shot.damage = take_damage(held.shot.damage);
                record_enemy_shot(std::move(held.shot));
            }
        }
        heldShots = std::move(waiting);
    }

    void apply_enemy_shots(Vec3 eye)
    {
        apply_held_shots();
        const auto lethalGrace = drill.doc.rules.extras.value("lethalGrace", nlohmann::json(true));
        const bool lethalGraceOn = !(lethalGrace.is_boolean() && !lethalGrace.get<bool>());
        for (auto& bot : actors) {
            if (!bot.pendingShot) {
                continue;
            }
            auto shot = *bot.pendingShot;
            bot.pendingShot.reset();
            if (!bot.view.alive) {
                continue;
            }
            const auto& botWeapon = weapons.weapon(bot.actor->body.weapon.value_or("vandal"));
            
            // port: app/site/next/js/CnrSARj_.js (beautified 3163-3180, 12030-12311, openVaim 1.5.0)
            // Move-dodge check before wall collision (skipped for rush mimic bots).
            if (shot.hit && moveDodgeRules.enabled && !mimic(bot)) {
                double aimErrorDeg = 2.8;
                for (const auto& behavior : bot.actor->behaviors) {
                    if (const auto* shooter = behavior.as<ShooterBehavior>()) {
                        aimErrorDeg = shooter->aimErrorDeg;
                        break;
                    }
                }
                // The shooter sets damage = hits x zone damage; recover hits to rebuild it.
                const double each = weapon_damage(botWeapon, shot.zone, shot.distance);
                const int hits = each > 0
                    ? std::max(1, static_cast<int>(std::llround(shot.damage / each))) : 1;
                const auto dodged = aim_move_dodge(moveDodgeState, moveDodgeRules, player.position,
                    tick, bot.view.id, {true, shot.zone, hits}, aimErrorDeg,
                    bot.view.position + bot.view.offset);
                shot.hit = dodged.hit;
                shot.zone = dodged.zone;
                shot.damage = dodged.hit
                    ? dodged.hits * weapon_damage(botWeapon, dodged.zone, shot.distance) : 0;
            }
            
            if (shot.hit) {
                auto target = eye;
                if (shot.zone != HitZone::head) {
                    const auto& combat = rules.at("combat");
                    const double ratio = combat.at(
                        shot.zone == HitZone::body ? "bodyAimHeight" : "legAimHeight");
                    target.y = player.position.y + (eye.y - player.position.y) * ratio;
                }
                const auto origin = bot.view.position + bot.view.offset + Vec3{0, tuning.eyeStand, 0};
                const auto delta = target - origin;
                const double distance = glm::length(delta);
                if (distance > 0) {
                    const HitShape shape{HitShapeKind::sphere, shot.zone, target};
                    const ShotTarget probe{0, std::span(&shape, 1), false};
                    auto wall = hitscan(projectiles, weapons, botWeapon, origin,
                                        delta / distance, std::span(&probe, 1));
                    if (wall.first && !wall.first->actor && wall.first->distance < distance) {
                        shot.hit = false;
                        shot.damage = 0;
                    } else if (wall.first && wall.first->actor) {
                        shot.damage *= wall.first->wallMultiplier;
                    }
                    shot.trace = std::move(wall);
                }
            }
            if (!shot.trace) {
                shot.trace = hitscan(projectiles, weapons, botWeapon, shot.origin, shot.direction, {});
            }
            if (shot.hit && shot.damage > 0 && lethalGraceOn && health > 0 && !mimic(bot)) {
                const double absorbed = std::min(armor, shot.damage * armorAbsorb);
                if (shot.damage - absorbed >= health) {
                    if (post_kill_grace()) {
                        record_enemy_shot(traded_miss(std::move(shot), 2));
                    } else {
                        heldShots.push_back({bot.view.id, bot.view.bornTick, tick, std::move(shot)});
                    }
                    continue;
                }
            }
            if (shot.hit) {
                shot.damage = take_damage(shot.damage);
            }
            record_enemy_shot(std::move(shot));
        }
        if (armorPool > 0 && lastHurt >= 0
            && (tick - lastHurt) * tick_seconds >= tuning.regenDelay) {
            const double restored = std::min({armorMax - armor, armorPool,
                                              tuning.regenRate * tick_seconds});
            armor += restored;
            armorPool -= restored;
        }
    }

    // port: app/site/next/js/CnrSARj_.js (beautified 61100-61240) @f74986c
    // A flash pops when its detonation tick arrives. The line from the eye to the boom is
    // blocked by walls and smokes; the blind then depends on the player's view angles.
    void resolve_flashes(const Frame& frame, Vec3 eye, const ProjectileWorld& walls)
    {
        for (auto& bot : actors) {
            auto& throw_ = bot.flashThrow;
            if (!throw_.active || throw_.resolved) {
                continue;
            }
            if (throw_.detonateAt > frame.elapsed + 1e-9
                || throw_.detonateAt <= frame.elapsed - tick_seconds - 1e-9) {
                continue;
            }
            throw_.resolved = true;
            const auto delta = throw_.target - eye;
            const double distance = glm::length(delta);
            bool blocked = false;
            if (distance > 1e-4) {
                for (const auto& hit : walls.crossings(eye, delta / distance, distance)) {
                    if (hit.entering && hit.distance < distance - tuning.flash.occlusionMargin) {
                        blocked = true;
                        break;
                    }
                }
            }
            if (!blocked) {
                blocked = smoke_blocks(eye, throw_.target, frame);
            }
            const auto blindness = flash_blind(tuning.flash,
                {eye, player.view.yaw, player.view.pitch, throw_.target, blocked});
            flashes.push_back({bot.view.id, throw_.target, blindness.seconds, blindness.yawDeg,
                               blindness.pitchDeg, blindness.angleDeg, blindness.fraction,
                               blindness.blocked});
            ++this->result.flashesFaced;
            if (blindness.seconds > 0) {
                blind = {throw_.target, throw_.detonateAt, throw_.detonateAt + blindness.seconds,
                         blindness.seconds};
            }
            if (flash_counts_as_blind(tuning.flash, flashes.back())) {
                ++this->result.flashesBlinded;
                this->result.flashBlindSeconds += flashes.back().seconds;
            }
        }
    }

    // round-record-v1: one recorder tick (drill_record.hpp).
    record::Tick record_input(Vec3 eye, bool shot)
    {
        record::Tick t;
        t.tick = tick;
        t.view = player.view;
        t.eye = eye;
        t.feet = player.position;
        t.blind = blind.active(tick * tick_seconds);
        t.dead = health <= 0;
        t.bots = views;
        t.shot = shot;
        if (shot) {
            for (const auto& pellet : resolved.pellets) {
                if (pellet.first && pellet.first->actor) { t.hitActor = pellet.first->actor; break; }
            }
        }
        t.kills = tickKills;
        return t;
    }

    void record_tick(const Frame&, Vec3 eye, bool shot)
    {
        if (!recorder.head) {
            recorder.trackingDrill = tracking;
            recorder.pawn = &collision; recorder.sight = &projectiles; recorder.player = &player; recorder.gun = &gun; recorder.enemyShots = &enemyShots;
            recorder.head = [this](const DrillBot& bot) {
                record::Head head{bot.position + bot.offset + Vec3{0, 1.6 * bot.scale, 0}, 0.12 * bot.scale};
                if (!bot.body) return head;
                const auto shapes = bodies.place(*bot.body, bot_pose(bot), recordShapes);
                bool found = false;
                for (const auto& shape : shapes) {
                    if (shape.zone == HitZone::head && (!found || shape.radius > head.radius)) {
                        head = {shape.center, shape.radius};
                        found = true;
                    }
                }
                if (!found && !shapes.empty()) head = {shapes.front().center, shapes.front().radius};
                return head;
            };
            recorder.sightClear = [this](Vec3 from, Vec3 to) { return projectiles.sight_clear(from, to); };
        }
        recorder.observe(record_input(eye, shot));
        if (result.playerDied && !recorder.out.killerId) {
            for (const auto& s : enemyShots) {
                if (s.damage > 0 && s.healthAfter <= 0) recorder.out.killerId = s.id;
            }
            if (recorder.out.killerId) {
                for (const auto& b : actors) {
                    if (b.view.id == *recorder.out.killerId) recorder.out.killerTemplate = std::string(b.view.templateId);
                }
            }
        }
    }

    void step(const DrillInput& input)
    {
        if (result.complete) {
            return;
        }
        ++tick;
        const auto& scene = drill.doc.rules;
        const bool movable = scene.playerMovable;
        update_weapon_zoom(gun, *weapon, input.zoom);
        auto move = input.movement;
        if (!movable) {
            move = {};
            move.view = input.movement.view;
        }
        abilityEvents.clear();
        abilityEvents.insert(abilityEvents.end(), pendingAbilityEvents.begin(),
                             pendingAbilityEvents.end());
        pendingAbilityEvents.clear();
        if (input.weaponSelect) {
            end_ability_weapon();
        }
        AbilityInput actions;
        actions.cPressed = input.ability1;
        actions.qPressed = input.ability2;
        actions.ePressed = input.ability3;
        actions.xPressed = input.ultimate;
        actions.alternatePressed = input.alternate;
        actions.alternateHeld = input.alternate;
        actions.glideHeld = input.glide;
        actions.weaponKeyPressed = input.weaponSelect;
        actions.fireHeld = input.fire;
        const bool previousGrounded = player.grounded;
        // port: app/site/next/js/CnrSARj_.js (air-tracking-v2 jump pads) @91eb5be
        if (movable && player.grounded) {
            if (const auto it = scene.extras.find("jumpPads");
                it != scene.extras.end() && it->is_array()) {
                for (const auto& p : *it) {
                    const double px = p.value("x", 0.0);
                    const double py = p.value("y", 0.0);
                    const double pz = p.value("z", 0.0);
                    const double pr = p.value("r", 0.0);
                    if (std::hypot(player.position.x - px, player.position.z - pz) < pr
                        && player.position.y < py + 0.4) {
                        const double vx = player.velocity.x;
                        const double vz = player.velocity.z;
                        const double s = std::hypot(vx, vz);
                        const double push = p.value("push", 0.0);
                        const double k = s > 0.5 ? push / s : 0.0;
                        player.velocity.x = vx + vx * k;
                        player.velocity.y = p.value("vy", 0.0);
                        player.velocity.z = vz + vz * k;
                        player.grounded = false;
                        break;
                    }
                }
            }
        }
        // port: app/site/next/js/CnrSARj_.js (__aimGlideFloor) @f74986c
        // The ray runs only while glide is held, the player is airborne and falling. On the
        // first tick after walking off a ledge the vertical velocity is exactly 0, so the
        // distance is unlimited that tick.
        const bool glideFloorRay = actions.glideHeld && !player.grounded
            && player.velocity.y < 0;
        AbilityStep abilityStep;
        ability.reHealth = health;
        std::optional<RazeMoveMods> razeMods;
        if (ability.enabled && ability.agent == AgentId::reyna) {
            const Vec3 preEye = movement.interpolate(player, player, 1).eye;
            step_reyna(ability, abilityRules, tick, actions.qPressed, actions.ePressed, preEye,
                       [this](Vec3 a, Vec3 b) { return projectiles.sight_clear(a, b); },
                       health, abilityStep.events);
            if (pendingEquip && !reyna_hands_busy(ability, tick)
                && ability.reDismissUntil != tick) {
                const auto prevReady = gun.equipReadyTick;
                const bool silentReequip = ability.reEquipFastAt == tick;
                auto req = std::move(*pendingEquip);
                pendingEquip.reset();
                equip(req.id, req.state, req.readySeconds);
                if (silentReequip) {
                    gun.equipReadyTick = prevReady;
                }
            }
            const auto mod = reyna_movement(ability, abilityRules, tick);
            abilityStep.runSpeedMultiplier = mod.speed;
            abilityStep.accelMultiplier = mod.acceleration;
            abilityStep.blockFire = reyna_fire_blocked(ability, abilityRules, tick);
        } else if (ability.enabled && ability.agent == AgentId::raze) {
            player.view = move.view;
            if (actions.weaponKeyPressed) {
                (void)raze_holster(ability);
            }
            const Vec3 preEye = movement.interpolate(player, player, 1).eye;
            const auto rayFn = [this](Vec3 from, Vec3 dir, double len) -> std::optional<RazeRayHit> {
                for (const auto& c : projectiles.crossings(from, dir, len)) {
                    if (c.entering && c.surface != ShotSurface::ignored && c.surface != ShotSurface::free) {
                        return RazeRayHit{c.distance, c.normal};
                    }
                }
                return std::nullopt;
            };
            const auto hurtFn = [this](Vec3 from, double radius, double inner, double maxDmg, double minDmg) {
                for (auto& bot : actors) {
                    if (!bot.view.alive) continue;
                    const Vec3 feet = bot.view.position + bot.view.offset;
                    const double seg = abilityRules.raze.capsuleHalf - abilityRules.raze.capsuleRadius;
                    const double cy = feet.y + abilityRules.raze.capsuleHalf;
                    const double dy = std::max(0.0, std::abs(from.y - cy) - seg);
                    const double d = std::max(0.0, std::hypot(from.x - feet.x, dy, from.z - feet.z)
                                                   - abilityRules.raze.capsuleRadius);
                    if (d > radius) continue;
                    const double u = radius > inner ? std::clamp((d - inner) / (radius - inner), 0.0, 1.0) : 0.0;
                    const double dmg = maxDmg + (minDmg - maxDmg) * u;
                    if (dmg <= 0) continue;
                    bot.view.health -= dmg;
                    if (bot.view.health <= 0) {
                        killed(bot);
                    }
                }
            };
            step_raze(ability, abilityRules, tick, actions.qPressed, actions.xPressed,
                      actions.fireHeld, scene.limitedAmmo.value_or(false), player, preEye,
                      rayFn, hurtFn, abilityStep.events);
            razeMods = raze_mods(ability, abilityRules, tick);
            abilityStep.blockFire = raze_hands_busy(ability, abilityRules, tick);
            if (abilityStep.blockFire && weapon->runSpeed > 0) {
                abilityStep.runSpeedOverride = abilityRules.raze.runSpeed;
            }
        } else {
            abilityStep = ability_before_movement(ability, abilityRules, tick, actions, move,
                player, previousGrounded, player.hitWall, player.wallNormal,
                glideFloorRay ? floor_distance() : std::numeric_limits<double>::infinity(),
                weapon->runSpeed);
        }
        apply_ability_weapon(abilityStep.weapon);
        for (const auto& event : abilityStep.events) {
            abilityEvents.push_back(event);
        }
        if (abilityStep.forceCrouch) {
            move.crouch = true;
        }
        if (abilityStep.blockJump) {
            move.jump = false;
        }
        MovementModifiers modifiers{weapon->runSpeed, weapon_movement_ratio(gun, *weapon)};
        if (abilityStep.runSpeedOverride > 0) {
            modifiers.weaponRunSpeed = abilityStep.runSpeedOverride;
        }
        modifiers.weaponRunSpeed *= abilityStep.runSpeedMultiplier;
        modifiers.accelMultiplier = abilityStep.accelMultiplier;
        modifiers.hardSpeedCap = ability.enabled && ability.agent == AgentId::reyna
            && reyna_protected(ability, tick); // reyna-dismiss-cap-v1
        if (razeMods) {
            modifiers.accelMultiplier *= razeMods->accel;
            modifiers.frictionMultiplier = razeMods->friction;
            modifiers.brakingMultiplier = razeMods->braking;
            modifiers.aboveMaxDecayOverride = razeMods->decay;
        }
        modifiers.gravityScale = abilityStep.gravityScale;
        modifiers.forceVelocity = abilityStep.forceSlide;
        modifiers.glide = abilityStep.glide;
        // port: CnrSARj_.js:47 (bot-collision-v1) @91eb5be.
        blockers.clear();
        for (const auto& actor : actors) {
            const auto& bot = actor.view;
            if (bot.alive && bot.visible && bot.body && bot.body->shape == BodyShape::humanoid) {
                blockers.push_back({bot.position + bot.offset, bot.scale});
            }
        }
        modifiers.blockers = blockers;
        movement.step(player, move, collision, modifiers);
        
        // port: app/site/next/js/CnrSARj_.js (beautified 10038-10220) @f74986c
        // Record position history for move-dodge system.
        if (moveDodgeRules.enabled) {
            aim_pos_hist(moveDodgeState, player.position, static_cast<double>(tick), 
                         static_cast<int>(move.strafe), moveDodgeRules);
        }
        
        ability_after_movement(ability, abilityRules, tick, actions, player, player.hitWall,
                               player.wallNormal, abilityEvents);
        if (player.inKillVolume) {
            result.fell = true;
            if (scene.playerDeath == "endRound") {
                result.playerDied = result.complete = true;
            } else {
                respawn_player();
            }
        }
        const auto eye = movement.interpolate(player, player, 1).eye;
        // upstream-pick-a89394b: Jett Cloudburst (C).
        if (ability.enabled && ability.agent == AgentId::jett) {
            const auto& cb = abilityRules.jett.cloudburst;
            const auto sceneJett = scene.extras.value("jett", nlohmann::json::object());
            const bool defaultCloudburst = scene.playerMovable && scene.weapon != "melee";
            if (sceneJett.is_object() ? sceneJett.value("cloudburst", defaultCloudburst)
                                      : defaultCloudburst) {
                const int previousPhase = ability.cloudburst.phase;
                const ViewAngles cloudAim{player.view.yaw + gun.shotRecoil.yaw,
                                          player.view.pitch + gun.shotRecoil.pitch};
                step_cloudburst(ability.cloudburst, cb, abilityRules.jett.unlimited, tick,
                                input.ability1, input.ability1Held, eye, cloudAim,
                                tuning.gravity, projectiles);
                if (previousPhase == 0 && ability.cloudburst.phase == 1) {
                    abilityEvents.push_back({AbilityEventType::accepted, AbilitySlot::c, 0,
                                             "cloudburst"});
                }
                if (previousPhase == 2 && ability.cloudburst.phase == 0) {
                    abilityEvents.push_back({AbilityEventType::end, AbilitySlot::c, 0,
                                             "cloudburst"});
                }
                abilityStep.blockFire |= tick < ability.cloudburst.blockUntil;
            }
        }
        propSmokes.resize(sceneSmokeCount);
        const auto& cb = abilityRules.jett.cloudburst;
        for (const auto& zone : ability.cloudburst.zones) {
            if (zone.bornTick < 0 || tick - zone.bornTick >= cb.lifeTicks) continue;
            propSmokes.push_back({zone.position, zone.bornTick,
                {cb.expandTicks, cb.lifeTicks, 0, cb.telegraphTicks, cb.radius, true,
                 cb.expandCurve, cb.contractCurve}});
        }
        const bool hasSmokes = botSmokes || propSmokes.size() > sceneSmokeCount;
        mirrorHistory.write(player, tick);
        Frame frame{tick, tick * tick_seconds, eye, tuning, collision,
                    projectiles, botGround, weapons, {}, hasSmokes, propSmokes,
                    &mirrorHistory, player.view.yaw, &hunterState};

        spawns.clear();
        enemyShots.clear();
        hits.clear();
        tickKills.clear();
        flashes.clear();
        flashThrows.clear();
        resolved.pellets.clear();
        step_waves(frame);
        std::vector<std::string> armedWaves;
        if (waves && waves->live && !waves->over) {
            auto& entries = waves->entries;
            const auto alive = [&](std::string_view id) {
                return std::ranges::any_of(actors, [&](const Bot& b) {
                    return b.view.alive && b.view.spawnerId == id;
                });
            };
            for (auto& e : entries) {
                if (!e.armed) continue;
                const auto d = std::ranges::find(dispatchers, e.id, &Dispatcher::id);
                if (d == dispatchers.end() || d->gate.afterKill.empty() || d->tradeDispatcher.empty()
                    || d->gate.killWait) continue;
                const auto target = std::ranges::find(entries, d->tradeDispatcher, &WaveState::Entry::id);
                if (target == entries.end() || target->armed || target->pending || alive(target->id)
                    || alive(e.id)) continue;
                const bool unseenKill = std::ranges::any_of(actors, [&](const Bot& b) {
                    return b.killedTick > d->gate.killSeen && std::ranges::find(
                        d->gate.afterKill, b.view.templateId) != d->gate.afterKill.end();
                });
                if (!unseenKill) e.armed = false;
            }
            const bool pending = std::ranges::any_of(entries, [](const auto& e) { return e.pending; });
            const bool anyAlive = std::ranges::any_of(entries, [&](const auto& e) { return alive(e.id); });
            if (!pending && !anyAlive) {
                Dispatcher* first = nullptr;
                Dispatcher* fresh = nullptr;
                bool stuck = true;
                for (const auto& e : entries) {
                    if (!e.armed) continue;
                    const auto d = std::ranges::find(dispatchers, e.id, &Dispatcher::id);
                    if (d == dispatchers.end() || d->gate.afterKill.empty() || d->gate.killWait
                        || std::ranges::any_of(actors, [&](const Bot& b) {
                            return std::ranges::find(d->gate.afterKill, b.view.templateId)
                                != d->gate.afterKill.end() && (b.view.alive || b.killedTick > d->gate.killSeen);
                        })) { stuck = false; break; }
                    if (!first) first = &*d;
                    if (!fresh && !e.came) fresh = &*d;
                }
                if (stuck && (fresh || first)) (fresh ? fresh : first)->gate.killWait = frame.elapsed;
            }
            for (const auto& e : entries) if (e.armed) armedWaves.push_back(e.id);
        }
        std::vector<int> emitted;
        emitted.reserve(dispatchers.size());
        for (const auto& d : dispatchers) emitted.push_back(d.emitted);
        spawn_bots(actors, spawners, dispatchers, lastId, spawns, frame, armedWaves);
        if (waves && waves->live) {
            for (std::size_t i = 0; i < dispatchers.size(); ++i) {
                if (!dispatchers[i].wave || dispatchers[i].emitted == emitted[i]) continue;
                const auto e = std::ranges::find(waves->entries, dispatchers[i].id, &WaveState::Entry::id);
                if (e != waves->entries.end()) {
                    e->came = true;
                    if (--e->left <= 0) e->armed = false;
                }
            }
        }
        frame.actors = actors;
        if (input.fire || input.alternate) snapshot_presented();
        for (auto& bot : actors) {
            update_bot(bot, frame);
        }
        resolve_flashes(frame, eye, projectiles);
        // port: app/site/next/js/CnrSARj_.js leave-after-v1 @91eb5be, after flash resolution
        // and before the expired events.
        for (auto& bot : actors) {
            const bool timed_out = bot.actor->leaveAfter && *bot.actor->leaveAfter > 0.0
                && (frame.tick - static_cast<std::int64_t>(bot.view.bornTick)) * tick_seconds
                    >= *bot.actor->leaveAfter - 1e-9;
            const bool left_early = bot.leaveAt >= 0.0 && frame.elapsed >= bot.leaveAt - 1e-9;
            if (bot.view.alive && (timed_out || left_early)) {
                bot.view.alive = bot.view.visible = false;
                bot.expiredTick = frame.tick;
                bot.leaveAt = -1;
            }
            expired += bot.expiredTick == tick;
        }
        for (const auto& bot : actors) {
            // Keep the throw visible for a moment past the pop so the client can draw the
            // burst, even when the player turned away from it.
            if (bot.flashThrow.active
                && bot.flashThrow.detonateAt + 0.25 > frame.elapsed) {
                const auto& throw_ = bot.flashThrow;
                flashThrows.push_back({bot.view.id, throw_.origin, throw_.target,
                                       throw_.thrownAt, throw_.detonateAt, throw_.yaw,
                                       throw_.scale, throw_.right});
            }
        }

        WeaponInput fire;
        fire.meleeSwingCount = input.meleeSwingCount;
        fire.fire = input.fire && !abilityStep.blockFire;
        fire.reload = input.reload;
        fire.alternate = input.alternate && !abilityStep.blockFire;
        fire.inspect = input.inspect && !abilityStep.blockFire;
        fire.inspectHeld = input.inspectHeld;
        fire.naruKami = input.naruKami;
        fire.kuronamiMelee = input.kuronamiMelee;
        fire.holdFire = scene.fireMode == "hold";
        fire.limitedAmmo = scene.limitedAmmo.value_or(false)
            || (abilityWeaponActive && abilityWeaponId == abilityRules.jett.bladestormWeapon);
        fire.movable = movable;
        fire.blocked = abilityStep.blockFire;
        fire.crouchHeld = move.crouch;
        const auto killsBefore = result.kills;
        const auto shot = step_weapon(gun, *weapon, fire, player, eye, random);
        if ((tracking && input.fire) || shot) {
            make_targets();
        }
        if (tracking && input.fire) {
            ++recorder.out.frames;
            const ViewAngles aim{player.view.yaw + gun.shotRecoil.yaw,
                                 player.view.pitch + gun.shotRecoil.pitch};
            const auto ray = direction(aim);
            double nearest = std::numeric_limits<double>::infinity();
            HitZone hitZone = HitZone::body;
            for (const auto& target : targets) {
                for (const auto& shape : target.shapes) {
                    const auto distance = ray_hit_shape(eye, ray, shape);
                    if (distance && *distance < nearest) {
                        nearest = *distance;
                        hitZone = shape.zone;
                    }
                }
            }
            if (std::isfinite(nearest)) {
                ++result.covered;
                if (trackingZones && hitZone == HitZone::head) {
                    ++result.coveredHead;
                }
                coverage += trackingZones && hitZone != HitZone::head ? trackingBody : 1.0;
            }
        }
        if (shot) {
            hunterState.playerShotTick = tick;
            player_shot(*shot);
        }
        if (abilityWeaponActive) {
            save_ability_ammo();
        }
        // port: app/site/next/js/CnrSARj_.js (YD, unlimited Blade Storm) @f74986c
        // Upstream forces jettRules unlimited, so every throw restores all five knives.
        if (ability.bladestormActive && abilityRules.jett.unlimited) {
            ability.blades = abilityRules.jett.bladestormKnives;
            gun.magazine = ability.blades;
        }
        const int tickKills = static_cast<int>(result.kills - killsBefore);
        if (tickKills > 0) {
            ability_on_kill(ability, abilityRules, tickKills, abilityEvents);
            if (ability.bladestormActive && shot && !shot->knifeBurst) {
                abilityEvents.push_back({AbilityEventType::refill, AbilitySlot::x,
                                         ability.blades, "kill"});
            }
        } else if (ability.bladestormActive && !abilityRules.jett.unlimited) {
            ability.blades = gun.magazine;
        }
        if (ability.enabled && ability.agent == AgentId::iso) {
            std::vector<IsoShotRay> isoShots;
            if (shot && shot->pelletCount > 0) {
                IsoShotRay r;
                r.origin = shot->origin;
                r.direction = shot->pellets[0].direction;
                r.hitActor = !hits.empty();
                if (!r.hitActor) {
                    for (const auto& c : projectiles.crossings(r.origin, r.direction, 200.0)) {
                        if (c.entering && c.surface != ShotSurface::ignored && c.surface != ShotSurface::free) {
                            r.hasHitPoint = true;
                            r.hitPoint = r.origin + r.direction * c.distance;
                            break;
                        }
                    }
                }
                isoShots.push_back(r);
            }
            std::vector<IsoKillTarget> isoKills;
            for (const auto kid : this->tickKills) {
                if (const auto it = std::ranges::find_if(actors, [&](const Bot& b) { return b.view.id == kid; });
                    it != actors.end()) {
                    isoKills.push_back({kid, it->view.position + it->view.offset});
                }
            }
            const auto orbOnly = iso_after_tick(
                ability, abilityRules, tick, isoShots, isoKills, eye,
                [this](Vec3 a, Vec3 b) { return projectiles.sight_clear(a, b); },
                [this](Vec3 from, Vec3 dir, double len) -> std::optional<double> {
                    for (const auto& c : projectiles.crossings(from, dir, len)) {
                        if (c.entering && c.surface != ShotSurface::ignored && c.surface != ShotSurface::free) {
                            return c.distance;
                        }
                    }
                    return std::nullopt;
                },
                abilityEvents);
            if (!orbOnly.empty()) {
                if (result.shots > 0) --result.shots;
                if (misses > 0) --misses;
            }
        }
        apply_enemy_shots(eye);
        flush_kill_refills(static_cast<int>(result.kills - killsBefore));

        views.clear();
        for (const auto& bot : actors) {
            views.push_back(bot.view);
        }
        result.time = frame.elapsed;
        result.expired = expired;
        record_tick(frame, eye, shot.has_value());
        result.healthLeft = health;
        const bool waveAlive = waves && std::ranges::any_of(actors, [&](const Bot& b) {
            return b.view.alive && std::ranges::any_of(dispatchers, [&](const Dispatcher& d) {
                return d.wave && d.id == b.view.spawnerId;
            });
        });
        const bool cleared = waves
            ? (waves->over && !waveAlive && (waves->config.value("endRound", false)
                || targets_exhausted(actors, spawners, dispatchers, true)))
            : targets_exhausted(actors, spawners, dispatchers);
        result.complete |= frame.elapsed >= scene.duration || cleared;
        if (result.complete) {
            result.endReason = cleared ? "cleared" : result.playerDied ? "died" : "time";
            if (drill.doc.rules.moment) {
                result.stars = moment_stars(drill.doc.rules.moment->parSeconds, result);
            }
        }
        // port: app/site/next/js/OkAdunfX.js Dc() @91eb5be
        if (tracking) {
            if (trackPct) {
                result.score = std::min(100.0, std::round(
                    static_cast<double>(result.covered + result.coveredHead) * tick_seconds
                    / std::max(0.001, scene.duration) * 100.0));
            } else if (trackMs) {
                const double head = static_cast<double>(result.coveredHead);
                const double body = static_cast<double>(result.covered - result.coveredHead);
                result.score = std::round((head * 2.0 + body) * tick_seconds * 1000.0);
            } else {
                result.score = std::round(
                    std::clamp(coverage * tick_seconds / scene.duration, 0.0, 1.0)
                    * trackingPoints);
            }
        } else {
            result.score = std::max(
                0.0, killScore + std::round(reactionScore) - expired * expiredPenalty);
        }
        if (result.complete) {
            recorder.finish(record_input(eye, shot.has_value()));
        }
        abilityView = ability_view(ability, abilityRules, tick);
        abilityView.fireBlocked |= tick < ability.cloudburst.blockUntil;
        abilityView.abilityWeapon = abilityWeaponActive ? std::string_view(abilityWeaponId)
                                                       : std::string_view{};
        abilityView.chamberWeapon = ability.chamberActive ? abilityView.abilityWeapon
                                                          : std::string_view{};
    }
};

DrillRound::DrillRound(DrillFile file, const std::filesystem::path& drillRules,
                       const DrillBodies& bodies, const MovementRules& movement,
                       const WeaponRules& weapons, const CollisionWorld& collision,
                       const ProjectileWorld& projectiles, DrillOptions options)
    : state_(std::make_unique<State>(std::move(file), drillRules, bodies, movement, weapons,
                                     collision, projectiles, options))
{
}

DrillRound::~DrillRound() = default;
void DrillRound::step(const DrillInput& input) { state_->step(input); }
void DrillRound::equip(std::string_view weapon, WeaponState state, double readySeconds)
{
    state_->equip(weapon, state, readySeconds);
}
void DrillRound::cancel_ability_weapon() { state_->cancel_ability_weapon(); }
std::uint64_t DrillRound::tick() const { return state_->tick; }
const PlayerState& DrillRound::player() const { return state_->player; }
const WeaponState& DrillRound::weapon_state() const { return state_->gun; }
const WeaponDefinition& DrillRound::weapon() const { return *state_->weapon; }
std::uint32_t DrillRound::equip_count() const { return state_->equipCount; }
MovementPose DrillRound::pose() const
{
    return state_->movement.interpolate(state_->player, state_->player, 1);
}
const DrillResult& DrillRound::result() const { return state_->result; }
const DrillRecord& DrillRound::record() const { return state_->recorder.out; }
std::optional<DrillWaves> DrillRound::wave_state() const
{
    if (!state_->waves || state_->waves->plans.empty()) return std::nullopt;
    const auto& w = *state_->waves;
    const auto size = static_cast<int>(w.plans.size());
    const bool nextSequence = !w.live && !w.over && w.config.value("order", std::string{}) == "sequence";
    const int index = nextSequence ? (w.index + 1) % size : std::max(0, w.index);
    const auto& p = w.plans[index];
    DrillWaves result;
    result.phase = w.over ? DrillWaves::Phase::done : w.live ? DrillWaves::Phase::live : DrillWaves::Phase::gap;
    result.next = w.live || w.over ? 0 : std::max(0.0, std::round((w.nextAt - state_->result.time) * 10) / 10);
    result.wave = p.value("w", 1); result.waves = w.config.value("total", 1);
    result.group = p.value("g", 1); result.groups = p.value("gs", 1);
    result.play = p.value("pl", 1); result.plays = p.value("pls", 1);
    result.round = std::max(0, w.started - 1) / size + 1;
    result.first = w.started == 0;
    return result;
}
std::span<const DrillBot> DrillRound::bots() const { return state_->views; }
std::span<const DrillSpawn> DrillRound::spawns() const { return state_->spawns; }
std::span<const DrillEnemyShot> DrillRound::enemy_shots() const { return state_->enemyShots; }
double DrillRound::health() const { return state_->health; }
std::optional<double> DrillRound::armor() const
{
    return state_->armorMax > 0 ? std::optional(state_->armor) : std::nullopt;
}
double DrillRound::armor_max() const { return state_->armorMax; }
bool DrillRound::buy_armor(std::string_view kind) { return state_->buy_armor(kind); }
std::string_view DrillRound::armor_kind() const { return state_->armorKind; }
std::span<const PelletResult> DrillRound::pellets() const { return state_->resolved.pellets; }
std::span<const DrillHit> DrillRound::hits() const { return state_->hits; }
std::span<const DrillFlash> DrillRound::flashes() const { return state_->flashes; }
std::span<const DrillFlashThrow> DrillRound::flash_throws() const { return state_->flashThrows; }
const DrillBlind& DrillRound::blind() const { return state_->blind; }
const FlashRules& DrillRound::flash_rules() const { return state_->tuning.flash; }
const AbilityView& DrillRound::abilities() const { return state_->abilityView; }
const AbilityState& DrillRound::ability_state() const { return state_->ability; }
const CloudburstRules& DrillRound::cloudburst_rules() const { return state_->abilityRules.jett.cloudburst; }
std::span<const AbilityEvent> DrillRound::ability_events() const
{
    return state_->abilityEvents;
}

}
