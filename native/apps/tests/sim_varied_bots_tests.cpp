// varied-bots-v1, iso-shield-hitbox-v1: habits drawn at each spawn, how they show in the shipped fight
// drills, and Iso's shield being hit where it is drawn.
#include "av/sim/studio.hpp"
#include "drill_personality.hpp"
#include "drill_runtime.hpp"
#include "drill_targets.hpp"
#include "sim_drill_player.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <map>
#include <numbers>
#include <set>

using namespace av::sim;
using namespace av::sim::drill_detail;

namespace {

// Only what roll_personality reads from a frame.
struct RollWorld {
    test::DrillResources resources;
    Settings settings{};
    CollisionWorld collision{std::span<const Triangle>{}};
    ProjectileWorld projectiles{std::span<const ProjectileTriangle>{}};
    HunterSharedState shared;
    Frame frame{0, 0, {}, settings, collision, projectiles, projectiles, resources.weapons, {}, false, {}};

    RollWorld()
    {
        frame.hunter = &shared;
        frame.variedBots = true;
    }
};

struct FightStats {
    std::size_t ticks = 0, moving = 0, low = 0, crouches = 0, shots = 0, spawns = 0;
    double longestStill = 0; // seconds in one spot while in the fight
    std::vector<int> volleys; // bullets fired with no longer gap than the gun's own
    std::vector<double> path;

    [[nodiscard]] double share(std::size_t part) const
    {
        return ticks ? static_cast<double>(part) / static_cast<double>(ticks) : 0;
    }
};

std::optional<DrillFile> shipped(const char* name)
{
    const auto path = test::upstream() / "scenarios" / name;
    if (!std::filesystem::is_regular_file(path)) return std::nullopt;
    return load_drill(path);
}

// Bots fight a player who walks up to them and aims but never fires. Their bullets miss, so the
// fight goes on.
FightStats watch(DrillFile file, std::optional<bool> varied, std::uint32_t seed, int ticks,
                 const test::DrillResources& resources, const test::DrillWorld& world)
{
    if (varied) file.doc.rules.extras["variedBots"] = *varied;
    for (auto& actor : file.doc.actors) {
        for (auto& behavior : actor.behaviors) {
            if (auto* shooter = std::get_if<ShooterBehavior>(&behavior.data)) shooter->aimErrorDeg = 60;
        }
    }
    DrillRound round(std::move(file), test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles,
                     {.seed = seed, .botGround = &world.ground});
    test::ScriptedPlayer player(resources.bodies, world.projectiles, {round.player().view.yaw, 0},
                                true, false, false);
    struct Life {
        std::uint64_t born = 0;
        Vec3 last{};
        bool fighting = false, low = false;
        int still = 0, volley = 0;
        std::int64_t shotAt = -1000;
    };
    std::map<std::uint32_t, Life> lives;
    FightStats out;
    for (int t = 0; t < ticks && !round.result().complete; ++t) {
        auto input = player.next(round);
        input.fire = false;
        round.step(input);
        for (const auto& shot : round.enemy_shots()) {
            auto& life = lives[shot.id];
            if (t - life.shotAt > 20 && life.volley > 0) {
                out.volleys.push_back(life.volley);
                life.volley = 0;
            }
            ++life.volley;
            ++out.shots;
            life.shotAt = t;
            life.fighting = true;
        }
        for (const auto& bot : round.bots()) {
            if (!bot.alive) continue;
            auto& life = lives[bot.id];
            if (life.born != bot.bornTick || life.last == Vec3{}) {
                life = {.born = bot.bornTick, .last = bot.position};
                ++out.spawns;
            }
            const double moved = std::hypot(bot.position.x - life.last.x, bot.position.z - life.last.z);
            life.last = bot.position;
            // Layout 1 bots never shoot: being close to you counts as the fight too.
            life.fighting |= std::hypot(bot.position.x - round.player().position.x,
                                        bot.position.z - round.player().position.z) < 8;
            out.path.insert(out.path.end(), {bot.position.x, bot.position.z, bot.crouch});
            if (!life.fighting) continue;
            ++out.ticks;
            const bool moves = moved > .5 / 128;
            out.moving += moves;
            life.still = moves ? 0 : life.still + 1;
            out.longestStill = std::max(out.longestStill, life.still / 128.0);
            out.low += bot.crouch > .5;
            out.crouches += bot.crouch > .5 && !life.low;
            life.low = bot.crouch > .5;
        }
    }
    return out;
}

DrillFile shield_drill(bool varied, bool headsOnly = false)
{
    DrillFile file;
    file.doc.rules.duration = 60;
    file.doc.rules.weapon = "vandal";
    file.doc.rules.extras["isoDuel"] = {{"dropAt", 0.1}, {"timeout", 30.0}, {"botShield", true}};
    file.doc.rules.extras["variedBots"] = varied;
    file.doc.rules.extras["headshotOnly"] = headsOnly;
    SceneBlock floor;
    floor.position = {0, -0.5, 0};
    floor.size = {40, 1, 40};
    floor.collidable = true;
    file.doc.blocks.push_back(floor);
    file.doc.playerSpawn.position = {0, 0, 0};
    SceneActor bot;
    bot.id = "bot";
    bot.body.shape = BodyShape::humanoid;
    bot.health = 1000;
    file.doc.actors.push_back(bot);
    file.doc.extras["dispatchers"] = nlohmann::json::array({{
        {"id", "d1"}, {"interval", {0.0, 0.0}}, {"spawnDelay", {0.0, 0.0}}, {"maxAlive", 1},
        {"routes", {{{"templateId", "bot"}, {"at", {{"x", 0.0}, {"y", 0.0}, {"z", -5.0}}}}}},
    }});
    return file;
}

} // namespace

TEST_CASE("Varied bots draw different habits inside their limits, the same ones for the same seed")
{
    RollWorld world;
    std::map<BotStyle, int> styles;
    BotStyle previous = BotStyle::balanced, before = BotStyle::balanced;
    double lowCrouch = 1, highCrouch = 0, shortest = 9, longest = 0;
    for (std::uint32_t life = 1; life <= 600; ++life) {
        Bot bot;
        bot.rng = Random{1234};
        bot.view.id = 3;
        bot.view.bornTick = life * 640;
        const auto recent = world.shared.recentStyles;
        sync_personality(bot, true, world.frame);
        const auto& who = bot.personality;
        REQUIRE(who.active);
        ++styles[who.style];
        if (life > 1) CHECK(who.style != previous);
        if (life > 2) CHECK(who.style != before);
        before = previous;
        previous = who.style;
        CHECK(who.strafe >= .55);
        CHECK(who.strafe <= 1.6);
        CHECK(who.crouch >= 0);
        CHECK(who.crouch <= .92);
        lowCrouch = std::min(lowCrouch, who.crouch);
        highCrouch = std::max(highCrouch, who.crouch);
        shortest = std::min(shortest, who.strafe);
        longest = std::max(longest, who.strafe);
        CHECK(bot.rng.state == Random{1234}.state); // the bot's main stream is untouched

        const double crouch = who.crouch;
        sync_personality(bot, true, world.frame); // same life: same habits
        CHECK(bot.personality.crouch == crouch);
        world.shared.recentStyles = recent;
        Bot twin;
        twin.rng = Random{1234};
        twin.view.id = 3;
        twin.view.bornTick = life * 640;
        sync_personality(twin, true, world.frame);
        CHECK(twin.personality.style == who.style);
        CHECK(twin.personality.crouch == crouch);
        sync_personality(twin, false, world.frame);
        CHECK_FALSE(twin.personality.active);
    }
    CHECK(styles.size() == bot_style_count);
    for (const auto& [style, count] : styles) {
        INFO(bot_style_name(style));
        CHECK(count > 40);
    }
    CHECK(lowCrouch < .08);
    CHECK(highCrouch > .8);
    CHECK(shortest < .75);
    CHECK(longest > 1.4);
}

TEST_CASE("Varied bots tap far away and spray up close")
{
    const auto average = [](double distance) {
        Bot bot;
        bot.personality.active = true;
        bot.style.rng = Random{99};
        int shots = 0, volleys = 0;
        while (volleys < 2000) {
            ++shots;
            const double pause = style_after_shot(bot, distance);
            if (pause > 0) {
                CHECK(pause < 1.1);
                ++volleys;
            }
        }
        return static_cast<double>(shots) / volleys;
    };
    const double near = average(4), far = average(30);
    CHECK(near > 6);
    CHECK(far < near * .6);
    Bot classic;
    CHECK(style_after_shot(classic, 10) == 0);
}

TEST_CASE("Shipped fight drills: varied bots keep moving, crouch and change their fire")
{
    const test::DrillResources resources;
    for (const char* name : {"aim-rush-layout-1.json", "aim-rush-layout-2.json", "aim-rush-boxyard.json",
                             "iso-ult-kill-contract.json"}) {
        const auto file = shipped(name);
        if (!file) {
            MESSAGE("skipping: upstream scenario missing");
            return;
        }
        INFO(std::string(name));
        const auto world = test::drill_world(file->doc, resources.movement.capsule().walkableNormal);
        FightStats classic, varied;
        const auto add = [](FightStats& sum, const FightStats& one) {
            sum.ticks += one.ticks;
            sum.moving += one.moving;
            sum.low += one.low;
            sum.crouches += one.crouches;
            sum.shots += one.shots;
            sum.spawns += one.spawns;
            sum.longestStill = std::max(sum.longestStill, one.longestStill);
            sum.volleys.insert(sum.volleys.end(), one.volleys.begin(), one.volleys.end());
        };
        for (const std::uint32_t seed : {1u, 2u, 3u}) {
            const auto a = watch(*file, false, seed, 128 * 25, resources, world);
            const auto b = watch(*file, true, seed, 128 * 25, resources, world);
            if (seed == 1) {
                // No rule at all is Classic, and a varied round plays the same again from its seed.
                CHECK(watch(*file, std::nullopt, seed, 128 * 25, resources, world).path == a.path);
                CHECK(watch(*file, true, seed, 128 * 25, resources, world).path == b.path);
            }
            CHECK(a.path != b.path);
            add(classic, a);
            add(varied, b);
        }
        const std::set<int> sizes(varied.volleys.begin(), varied.volleys.end());
        MESSAGE(std::string(name) << ": moving " << classic.share(classic.moving) << " -> " << varied.share(varied.moving)
                << ", low " << classic.share(classic.low) << " -> " << varied.share(varied.low)
                << ", crouches " << classic.crouches << " -> " << varied.crouches
                << ", still " << classic.longestStill << " s -> " << varied.longestStill
                << " s, shots " << classic.shots << " -> " << varied.shots
                << ", spawns " << classic.spawns << " -> " << varied.spawns
                << ", volley sizes " << sizes.size());
        CHECK((varied.shots > 0) == (classic.shots > 0));
        CHECK(varied.longestStill < 4.5);
        CHECK(varied.share(varied.moving) > .15);
        CHECK(varied.crouches > 0);
        if (varied.shots > 0) CHECK(sizes.size() >= 4);
    }
}

TEST_CASE("Creator Hunters of both versions fight with varied habits")
{
    const test::DrillResources resources;
    for (const int version : {1, 2}) {
        CAPTURE(version);
        StudioDrill drill = new_drill("range");
        drill["round"]["goal"] = "score";
        drill["round"]["time"] = 30;
        drill["round"]["move"] = true;
        drill["start"] = {{"x", 0.0}, {"y", 0.0}, {"z", 8.0}, {"facing", 0.0}};
        auto bot = new_bot("hunter", {0.0, 0.0, -10.0});
        bot["hunterV"] = version;
        bot["hunterFight"] = true;
        if (version == 2) {
            bot["hunterDots"] = {{{"x", 2.0}, {"z", -2.0}}};
            bot["hunterMoves"] = {"wide", "delay"};
            bot["hunterAfter"] = {"hold"};
            bot["hunterFights"] = {"stand"};
            bot["hunterChaos"] = 0.5;
        }
        bot["shoots"] = "gold";
        bot["delay"] = 0.05;
        drill["items"].push_back(bot);
        DrillFile file;
        file.doc = compile(drill, 1).doc;
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        std::size_t moving = 0, ticks = 0, crouches = 0, shots = 0;
        for (std::uint32_t seed = 1; seed <= 6; ++seed) {
            CHECK(watch(file, false, seed, 128 * 20, resources, world).path
                  == watch(file, std::nullopt, seed, 128 * 20, resources, world).path);
            const auto varied = watch(file, true, seed, 128 * 20, resources, world);
            CHECK(varied.path == watch(file, true, seed, 128 * 20, resources, world).path);
            moving += varied.moving;
            ticks += varied.ticks;
            crouches += varied.crouches;
            shots += varied.shots;
        }
        REQUIRE(ticks > 0);
        MESSAGE("Hunter v" << version << ": moving " << static_cast<double>(moving) / ticks
                << ", crouches " << crouches << ", shots " << shots);
        CHECK(static_cast<double>(moving) / ticks > .2);
        CHECK(crouches > 0);
        CHECK(shots > 0);
    }
}

TEST_CASE("Iso's shield is hit where it is drawn, and only while it is up")
{
    const test::DrillResources resources;
    const auto fire_at = [&](DrillRound& round, double x, double y) {
        const Vec3 d = Vec3{x, y, -5} - round.pose().eye;
        DrillInput in;
        in.movement.view = {std::atan2(-d.x, -d.z), std::atan2(d.y, std::hypot(d.x, d.z))};
        for (int t = 0; t < 140; ++t) round.step(in); // draw, and let the gun settle
        in.fire = true;
        round.step(in);
    };
    for (const bool varied : {false, true}) {
        CAPTURE(varied);
        auto file = shield_drill(varied);
        const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
        DrillRound round(file, test::rules, resources.bodies, resources.movement,
                         resources.weapons, world.collision, world.projectiles);
        for (int t = 0; t < 3; ++t) round.step({});
        REQUIRE(round.bots().size() == 1);
        REQUIRE(round.bots()[0].isoShield);
        const double health = round.bots()[0].health;

        fire_at(round, .52, 1.75); // beside the head, inside the shield
        CHECK(round.bots()[0].isoShield == !varied);
        CHECK(round.bots()[0].health == health); // the shield takes it all
        if (!varied) continue;
        fire_at(round, .52, 1.75); // the shield is gone: only the body counts again
        CHECK(round.bots()[0].health == health);
        fire_at(round, 0, 1.1);
        CHECK(round.bots()[0].health < health);
    }

    // Headshots only: the shield still breaks from its side.
    auto file = shield_drill(true, true);
    const auto world = test::drill_world(file.doc, resources.movement.capsule().walkableNormal);
    DrillRound round(file, test::rules, resources.bodies, resources.movement,
                     resources.weapons, world.collision, world.projectiles);
    for (int t = 0; t < 3; ++t) round.step({});
    REQUIRE(round.bots().size() == 1);
    fire_at(round, .52, 1.0);
    CHECK_FALSE(round.bots()[0].isoShield);
}
