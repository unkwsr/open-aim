#include "studio_internal.hpp"

#include <atomic>
#include <chrono>

// The Creator's drill object and its item constructors. Ported from
// app/studio/drill.js @f74986c; keep the field order and defaults identical so a
// saved aimval-drill.json opens in upstream and the other way round.

namespace av::sim {
namespace {

using studio_detail::json;

std::atomic<std::uint64_t> id_counter{0};

std::string base36(std::uint64_t value)
{
    if (value == 0) {
        return "0";
    }
    constexpr char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::string out;
    while (value != 0) {
        out.insert(out.begin(), digits[value % 36]);
        value /= 36;
    }
    return out;
}

constexpr double dot_height = 1.6;
constexpr double default_jump_height = 1.15;
constexpr double peek_width_default = 1.4;

std::string move_short(std::string_view move)
{
    if (move == "still") {
        return "Holder";
    }
    if (move == "strafe") {
        return "Strafer";
    }
    if (move == "peek") {
        return "Peeker";
    }
    if (move == "cross") {
        return "Runner";
    }
    if (move == "patrol") {
        return "Rusher";
    }
    if (move == "orbit") return "Orbit";
    if (move == "copycat") {
        return "Copycat";
    }
    if (move == "mirror") {
        return "Mirror";
    }
    if (move == "hunter") {
        return "Hunter";
    }
    return "Bot";
}

std::string block_label(std::string_view shape)
{
    if (shape == "box") {
        return "Box";
    }
    if (shape == "floor") {
        return "Floor";
    }
    if (shape == "ramp") {
        return "Ramp";
    }
    if (shape == "stairs") {
        return "Stairs";
    }
    if (shape == "window") {
        return "Window wall";
    }
    if (shape == "door") {
        return "Door wall";
    }
    if (shape == "pillar") {
        return "Pillar";
    }
    if (shape == "room") {
        return "Room";
    }
    return "Block";
}

struct BlockDefault {
    double w;
    double d;
    double h;
    double lift;
    const char* color;
};

BlockDefault block_default(std::string_view shape)
{
    // app/studio/drill.js BLOCK_SHAPES @f74986c.
    if (shape == "box") {
        return {2, 2, 1.2, 0, "#8a7356"};
    }
    if (shape == "floor") {
        return {6, 6, 0.3, 2, "#6b7280"};
    }
    if (shape == "ramp") {
        return {3, 6, 2.3, 0, "#7a8190"};
    }
    if (shape == "stairs") {
        return {2.5, 5, 2.3, 0, "#7a8190"};
    }
    if (shape == "window") {
        return {4, 0.3, 3, 0, "#59606b"};
    }
    if (shape == "door") {
        return {4, 0.3, 3, 0, "#59606b"};
    }
    if (shape == "pillar") {
        return {1, 1, 3, 0, "#9aa1ae"};
    }
    if (shape == "room") {
        return {6, 6, 3, 0, "#59606b"};
    }
    return {2, 2, 1.2, 0, "#8a7356"};
}

} // namespace

std::string studio_new_id(std::string_view prefix)
{
    // Port: app/studio/drill.js newId @f74986c. Upstream encodes Date.now() in
    // base 36; a counter keeps two items apart in the same millisecond.
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return std::string(prefix) + "-" + base36(static_cast<std::uint64_t>(millis)) + "-"
        + base36(id_counter.fetch_add(1));
}

StudioDrill new_drill(std::string_view place)
{
    // Port: app/studio/drill.js newDrill @f74986c.
    return json{{"v", 1},
        {"name", "My drill"},
        {"note", ""},
        {"place", std::string(place)},
        {"rangeSize", "medium"},
        {"arenaTheme", "charcoal"},
        {"start", json{{"x", 0}, {"y", 0}, {"z", 8}, {"facing", 0}}},
        {"round", json{{"goal", "score"}, {"time", 60}, {"par", 0}, {"weapon", "vandal"},
                          {"auto", true}, {"move", false}, {"die", false}, {"ammo", false},
                          {"order", "together"}, {"atOnce", 1}, {"gap", 1}}},
        {"items", json::array()}};
}

StudioDrill boxyard_drill()
{
    // Port: app/studio/boxyards.js and studio.js boxyardDrill lines 724-731 @91eb5be.
    struct CoverSpec {
        const char* id;
        double x, z, w, d, h;
    };
    static constexpr CoverSpec covers[]{
        {"start-wall", 0, 14, 4, 2, 2.7},
        {"left-1", -11.5, 10, 3.5, 3.5, 2.7},
        {"left-wing-1", -15.5, 4, 5, 2, 2.7},
        {"left-stack", -9.5, 0, 3.5, 4.5, 3.6},
        {"left-head", -14, -5, 2.4, 1.4, 1.4},
        {"left-wing-2", -16.25, -11, 3.5, 2.5, 2.7},
        {"mid-head", -3.75, 7.5, 2.4, 1.4, 1.4},
        {"mid-near-right", 5, 9, 3.5, 3, 2.7},
        {"center-a", -2, 1.5, 4, 3, 2.7},
        {"center-b", 1.75, -0.5, 3.5, 3, 2.7},
        {"mid-far", -3, -5.25, 3.5, 2.5, 2.7},
        {"far-left", -6.5, -11, 4, 3, 2.7},
        {"far-right", 5, -11.5, 4.5, 3, 2.7},
        {"back-right", 10, -17.5, 2.5, 5, 2.7},
        {"back-head", -1, -17, 2.4, 1.4, 1.4},
        {"right-1", 11.5, 11, 3, 3, 2.7},
        {"right-2", 10, 2.5, 3.5, 4.5, 3.6},
        {"right-3", 10.25, -5, 4.5, 3.5, 2.7},
        {"lane-head", 15.25, -2, 1.6, 1.4, 1.4},
    };
    StudioDrill drill = new_drill("range");
    drill["name"] = "Boxyard drill";
    drill["arena"] = json{{"x0", -18}, {"x1", 18}, {"z0", -20}, {"z1", 20}};
    drill["arenaWallHeight"] = 4;
    drill["arenaTheme"] = "light";
    drill["floorSurface"] = "crates";
    drill["wallSurface"] = "crates";
    drill["floorTileScale"] = 2.4;
    drill["start"] = json{{"x", 0}, {"y", 0}, {"z", 17}, {"facing", 0},
        {"spots", json::array({
            json{{"x", -3.5}, {"y", 0}, {"z", 17.5}, {"facing", 0}},
            json{{"x", -11.5}, {"y", 0}, {"z", 16.5}, {"facing", 0}},
            json{{"x", 4}, {"y", 0}, {"z", 17}, {"facing", 0}},
            json{{"x", 10.5}, {"y", 0}, {"z", 17}, {"facing", 0}},
        })}};
    drill["round"]["move"] = true;
    for (const auto& cover : covers) {
        json block = new_block("box", {cover.x, 0, cover.z});
        block["id"] = cover.id;
        block["w"] = cover.w;
        block["d"] = cover.d;
        block["h"] = cover.h;
        block["lift"] = 0;
        drill["items"].push_back(std::move(block));
    }
    return drill;
}

StudioDrill new_bot(std::string_view move, const ScenePoint& at)
{
    // Port: app/studio/drill.js newBot @f74986c. Field order is kept for humans;
    // JSON object comparison in tests does not depend on it.
    json bot{{"id", studio_new_id("bot")},
        {"kind", "bot"},
        {"move", std::string(move)},
        {"x", at.x},
        {"y", at.y},
        {"z", at.z},
        {"look", "phoenix"},
        {"weapon", ""},
        {"crouch", false},
        {"form", "person"},
        {"dotSize", "medium"},
        {"dotHeight", dot_height},
        {"wall", nullptr},
        {"shoots", "off"},
        {"hp", 150},
        {"back", true},
        {"backAfter", 1.5},
        {"speed", "run"},
        {"speedScale", nullptr},
        {"width", 3},
        {"wait", 1.2},
        {"delay", 0},
        {"peekStrafe", true},
        {"peekShootChance", 50},
        {"orbitRadius", 4}, {"orbitArc", 360}, {"orbitStart", 0},
        {"orbitClockwise", true}, {"orbitFacing", "player"},
        {"coverWait", 1},
        {"unpredictable", false},
        {"adTurn", move == "peek" ? json::array({0.06, 0.14})
            : move == "hunter" ? json::array({0.25, 0.5}) : json::array({0.2, 0.45})},
        {"adPause", json::array({0.05, 0.2})},
        {"adBurst", 0},
        {"adBurstTaps", 4},
        {"adHold", 0},
        {"adHoldMin", 0.4},
        {"adHoldMax", 1.0},
        {"peekAd", false},
        {"hunterAdCustom", false},
        {"peekWidth", peek_width_default},
        {"spots", json::array()},
        {"randomWait", 0},
        {"zone", json{{"on", false}, {"w", 6}, {"d", 2}, {"turn", 0}}},
        {"tradeOf", nullptr},
        {"tradeMin", 0.3},
        {"tradeMax", 1},
        {"tradeStart", false},
        {"tradeStartMin", 0},
        {"tradeStartMax", 0},
        {"hitSlow", false},
        {"jump", false},
        {"jumpHeight", default_jump_height},
        {"jumpMin", 1.5},
        {"jumpMax", 3},
        {"crouchRandom", false},
        {"crouchStill", true},
        {"crouchMin", 0.5},
        {"crouchMax", 1.2},
        {"crouchGapMin", 2},
        {"crouchGapMax", 4},
        {"facing", nullptr},
        {"peekFacing", nullptr},
        {"flash", json{{"on", false}, {"agent", "phoenix"}, {"curve", "right"}, {"wait", 1},
                          {"height", 2.2}, {"at", 1}, {"target", nullptr}, {"bounce", "wall"}}},
        {"trigger", nullptr},
        {"crosshairTrigger", nullptr},
        {"track", nullptr},
        {"playback", "loop"},
        {"replaySpeed", 1},
        {"mirror", false},
        {"randomStart", false},
        {"fireWhen", "mine"},
        {"mirrorSide", "same"},
        {"mirrorDepth", "toward"},
        {"mirrorDelay", 0},
        {"mirrorReach", 1},
        {"hunterHold", 10},
        {"hunterJiggle", 0},
        {"hunterFight", "peek"},
        {"hunterPeek", 5},
        {"hunterLine", nullptr},
        {"hunterPose", "stand"},
        {"hunterJiggle2", "none"},
        {"hunterStop", nullptr},
        {"hunterDots", json::array()},
        {"hunterVias", json::array()},
        {"hunterMoves", json::array({"wide", "jiggle", "delay"})},
        {"hunterAfter", json::array({"hold", "repeek"})},
        {"hunterFights", json::array({"stand", "ad"})},
        {"hunterChaos", 50}};
    if (move == "peek") {
        bot["route"] = json::array({json{{"x", at.x - 2}, {"y", at.y}, {"z", at.z}, {"wait", 0}},
            json{{"x", at.x}, {"y", at.y}, {"z", at.z}, {"wait", 1.2}}});
    } else if (move == "cross") {
        bot["route"] = json::array({json{{"x", at.x - 4}, {"y", at.y}, {"z", at.z}, {"wait", 0}},
            json{{"x", at.x + 4}, {"y", at.y}, {"z", at.z}, {"wait", 0}}});
    } else if (move == "patrol") {
        bot["route"] = json::array({json{{"x", at.x}, {"y", at.y}, {"z", at.z}, {"wait", 0}},
            json{{"x", at.x}, {"y", at.y}, {"z", at.z + 5}, {"wait", 1}}});
    }
    if (move == "peek" || move == "cross" || move == "patrol") {
        const auto& first = bot["route"][0];
        bot["x"] = first["x"];
        bot["y"] = first["y"];
        bot["z"] = first["z"];
    }
    if (move == "copycat") {
        bot["shoots"] = "gold";
    }
    if (move == "hunter") {
        bot["shoots"] = "gold";
        bot["hunterV"] = 2;
    }
    return bot;
}

StudioDrill new_dot(const ScenePoint& at)
{
    // Port: app/studio/drill.js newDot @f74986c.
    json bot = new_bot("still", at);
    bot["form"] = "dot";
    bot["shoots"] = "off";
    bot["width"] = 2;
    bot["wall"] = nullptr;
    bot["dotHp"] = 150;
    return bot;
}

StudioDrill new_targets(const ScenePoint& at)
{
    // Port: app/studio/drill.js newTargets @f74986c.
    return json{{"id", studio_new_id("tz")}, {"kind", "targets"}, {"x", at.x}, {"y", at.y},
        {"z", at.z}, {"lift", 1.6}, {"width", 6}, {"height", 2.5}, {"count", 1},
        {"size", "medium"}, {"vanish", 0}, {"motion", "still"}, {"color", "#2fe0c8"}};
}

StudioDrill new_wall(const ScenePoint& at)
{
    // Port: app/studio/drill.js newWall @f74986c.
    return json{{"id", studio_new_id("wall")}, {"kind", "wall"}, {"x", at.x}, {"y", at.y},
        {"z", at.z}, {"length", 4}, {"height", 2}, {"turn", 0}};
}

StudioDrill new_block(std::string_view shape, const ScenePoint& at)
{
    // Port: app/studio/drill.js newBlock @f74986c.
    const auto defaults = block_default(shape);
    return json{{"id", studio_new_id("blk")}, {"kind", "block"}, {"shape", std::string(shape)},
        {"x", at.x}, {"y", at.y}, {"z", at.z}, {"w", defaults.w}, {"d", defaults.d},
        {"h", defaults.h}, {"lift", defaults.lift}, {"turn", 0}, {"color", defaults.color},
        {"open", "front"}};
}

StudioDrill new_smoke(const ScenePoint& at)
{
    // Port: app/studio/drill.js newSmoke @f74986c.
    return json{{"id", studio_new_id("smoke")}, {"kind", "smoke"}, {"x", at.x}, {"y", at.y},
        {"z", at.z}, {"agent", "omen"}, {"at", 0}, {"height", 0}, {"life", 0}};
}

StudioDrill new_trigger(const StudioDrill& bot, const ScenePoint& start)
{
    // Port: app/studio/drill.js newTrigger @f74986c.
    const double x = studio_detail::number(bot, "x", 0.0);
    const double z = studio_detail::number(bot, "z", 0.0);
    const double dx = x - start.x;
    const double dz = z - start.z;
    const double length = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
    const double mx = start.x + dx * 0.4;
    const double mz = start.z + dz * 0.4;
    const double ax = -dz / length * 3.0;
    const double az = dx / length * 3.0;
    const auto round1 = [](double value) { return studio_detail::js_round(value * 10.0) / 10.0; };
    return json{{"a", json{{"x", round1(mx + ax)}, {"z", round1(mz + az)}}},
        {"b", json{{"x", round1(mx - ax)}, {"z", round1(mz - az)}}}};
}

void normalize(StudioDrill& drill)
{
    // Port: app/studio/drill.js normalize @f74986c, including the arena theme and
    // surface cleanup from app/studio/arena.js @f74986c.
    if (studio_detail::number(drill, "compiled", 0) < 6
        && studio_detail::text(drill, "arenaTheme", "charcoal") != "original"
        && studio_detail::text(drill, "floorSurface") == "plain") {
        drill["floorSurface"] = "tile";
    }
    if (studio_detail::text(drill, "arenaTheme") == "original") {
        if (!studio_detail::has(drill, "floorSurface")) {
            drill["floorSurface"] = "plain";
        }
        if (!studio_detail::has(drill, "wallSurface")) {
            drill["wallSurface"] = "plain";
        }
    }
    drill["arenaTheme"] =
        studio_detail::text(drill, "arenaTheme", "charcoal") != "light" ? "charcoal" : "light";
    for (const auto* key : {"floorSurface", "wallSurface"}) {
        if (studio_detail::text(drill, key) == "stone") {
            drill[key] = "tile";
        }
    }
    if (!drill.contains("items") || !drill["items"].is_array()) {
        drill["items"] = json::array();
    }
    for (auto& item : drill["items"]) {
        if (studio_detail::text(item, "kind") == "smoke") {
            const auto agent = studio_detail::text(item, "agent", "omen");
            if (agent != "omen" && agent != "cypher") {
                item["agent"] = "omen";
            }
        }
        const auto kind = studio_detail::text(item, "kind");
        if (kind == "wall" || kind == "block") {
            if (studio_detail::text(item, "surface") == "stone") {
                item["surface"] = "tile";
            }
            const auto color = studio_detail::text(item, "surfaceColor");
            const bool valid = color.size() == 7 && color.front() == '#'
                && std::all_of(color.begin() + 1, color.end(),
                    [](unsigned char ch) { return std::isxdigit(ch) != 0; });
            if (!valid) {
                item.erase("surfaceColor");
            }
        }
    }
    static constexpr const char* bot_keys[] = {"spots", "randomWait", "zone", "tradeOf",
        "tradeMin", "tradeMax", "tradeStart", "tradeStartMin", "tradeStartMax", "peekStrafe",
        "peekWidth", "peekFacing", "peekShootChance", "orbitRadius", "orbitArc", "orbitStart",
        "orbitClockwise", "orbitFacing", "speedScale", "form", "dotSize", "dotHeight", "wall",
        "coverWait", "flash", "unpredictable", "adTurn", "adPause", "adBurst", "adBurstTaps",
        "adHold", "adHoldMin", "adHoldMax", "peekAd", "hunterAdCustom", "hitSlow", "jump",
        "jumpHeight", "jumpMin",
        "jumpMax", "crouchRandom", "crouchStill", "crouchMin", "crouchMax", "crouchGapMin",
        "crouchMax", "crouchGapMin", "crouchGapMax", "track", "playback", "replaySpeed", "mirror",
        "randomStart", "fireWhen", "trigger", "crosshairTrigger", "mirrorSide", "mirrorDepth", "mirrorDelay",
        "mirrorReach", "hunterHold", "hunterJiggle", "hunterFight", "hunterPeek", "hunterLine",
        "hunterPose", "hunterJiggle2", "hunterStop", "hunterDots", "hunterVias", "hunterMoves",
        "hunterAfter", "hunterFights", "hunterChaos"};
    for (auto& item : drill["items"]) {
        if (studio_detail::text(item, "kind") != "bot") {
            continue;
        }
        const ScenePoint at{studio_detail::number(item, "x", 0.0),
            studio_detail::number(item, "y", 0.0), studio_detail::number(item, "z", 0.0)};
        const auto fresh = new_bot(studio_detail::text(item, "move", "still"), at);
        for (const auto* key : bot_keys) {
            if (!item.contains(key)) {
                item[key] = fresh[key];
            }
        }
    }
}

std::string item_name(const StudioDrill& drill, const StudioDrill& item)
{
    // Port: app/studio/drill.js itemName @f74986c. Numbering counts the earlier
    // items of the same kind (bots by move and dot form, blocks by shape and
    // invisible flag, others by kind and invisible flag).
    const auto kind = studio_detail::text(item, "kind");
    const auto move = studio_detail::text(item, "move");
    const auto shape = studio_detail::text(item, "shape");
    const bool invisible = studio_detail::flag(item, "invisible", false);
    const bool dot = is_dot(item);
    std::size_t number = 0;
    bool found = false;
    if (drill.contains("items") && drill["items"].is_array()) {
        for (const auto& other : drill["items"]) {
            if (&other == &item) {
                found = true;
                break;
            }
            bool same = false;
            if (studio_detail::text(other, "kind") == kind) {
                if (kind == "bot") {
                    same = is_dot(other) == dot
                        && (dot || studio_detail::text(other, "move") == move);
                } else if (kind == "block") {
                    same = studio_detail::text(other, "shape") == shape
                        && studio_detail::flag(other, "invisible", false) == invisible;
                } else {
                    same = studio_detail::flag(other, "invisible", false) == invisible;
                }
            }
            if (same) {
                ++number;
            }
        }
    }
    if (!found) {
        // Upstream's same.indexOf(item) is -1 for a copy that is not in the
        // drill, which names it "Holder 0" (app/studio/drill.js itemName @f74986c).
        number = static_cast<std::size_t>(-1);
    }
    ++number;
    if (kind == "bot") {
        return dot ? "Dot " + std::to_string(number) : move_short(move) + " "
            + std::to_string(number);
    }
    if (kind == "block") {
        return invisible ? "Invisible floor " + std::to_string(number)
                         : block_label(shape) + " " + std::to_string(number);
    }
    if (invisible) {
        return "Invisible wall " + std::to_string(number);
    }
    const std::string label = kind == "targets" ? "Targets"
        : kind == "wall"                   ? "Wall"
        : kind == "smoke"                  ? "Smoke"
                                           : "Item";
    return label + " " + std::to_string(number);
}

bool is_dot(const StudioDrill& bot)
{
    return studio_detail::text(bot, "form") == "dot";
}

bool is_hunter2(const StudioDrill& bot)
{
    if (!bot.is_object() || studio_detail::text(bot, "move") != "hunter") {
        return false;
    }
    const auto it = bot.find("hunterV");
    return it != bot.end() && it->is_number() && it->get<int>() == 2;
}

void to_hunter2(StudioDrill& bot)
{
    if (!bot.is_object()) {
        return;
    }
    const auto fit = bot.find("hunterFight");
    const bool fight_bool = fit != bot.end() && fit->is_boolean() && fit->get<bool>();
    const std::string fight_str = fit != bot.end() && fit->is_string()
        ? fit->get<std::string>()
        : std::string{};
    const std::string jiggle2 = studio_detail::text(bot, "hunterJiggle2", "none");
    const std::string pose = studio_detail::text(bot, "hunterPose", "stand");

    json dots = json::array();
    if (const auto stop_it = bot.find("hunterStop");
        stop_it != bot.end() && stop_it->is_object()) {
        const auto x_it = stop_it->find("x");
        const auto z_it = stop_it->find("z");
        if (x_it != stop_it->end() && x_it->is_number() && std::isfinite(x_it->get<double>())
            && z_it != stop_it->end() && z_it->is_number() && std::isfinite(z_it->get<double>())) {
            dots.push_back(json{{"x", x_it->get<double>()}, {"z", z_it->get<double>()}});
        }
    }

    json moves = json::array({"hold"});
    if (fight_str == "peek") {
        if (jiggle2 == "jiggle") {
            moves = json::array({"jiggle"});
        } else if (jiggle2 == "random") {
            moves = json::array({"wide", "jiggle"});
        } else {
            moves = json::array({"wide"});
        }
    }

    json after = fight_str == "rush" ? json::array({"push"}) : json::array({"hold"});

    json fights = json::array({"stand"});
    if (fight_bool) {
        fights = json::array({"ad"});
    } else if (pose == "crouch") {
        fights = json::array({"crouch"});
    } else if (pose == "jump") {
        fights = json::array({"jump"});
    } else if (pose == "random") {
        fights = json::array({"crouch", "jump"});
    }

    bot["hunterV"] = 2;
    bot["hunterDots"] = std::move(dots);
    bot["hunterVias"] = json::array();
    bot["hunterMoves"] = std::move(moves);
    bot["hunterAfter"] = std::move(after);
    bot["hunterFights"] = std::move(fights);
    bot["hunterChaos"] = 50;
}

} // namespace av::sim
