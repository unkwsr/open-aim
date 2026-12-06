#include "studio_internal.hpp"

#include <array>
#include <initializer_list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

// The Creator's compiler. Ported function by function from app/studio/drill.js
// and app/studio/arena.js @f74986c. The output is the same scene doc (schema
// version 2) that the shipped drills use, with Creator-only data in the doc's
// top level props, dispatchers and waves keys.
//
// AimVal difference: the seeded Stream replaces Math.random, so the same drill
// and seed compile to the same doc (see studio.hpp). compile() also takes an
// optional map floor lookup, like upstream's floorAt; without it, items keep the
// heights the Studio stored for them.

namespace av::sim {
namespace studio_detail {
namespace {

constexpr double track_stride = 6.0;
constexpr double record_seconds = 30.0;
constexpr double mirror_max_speed = 14.0;
constexpr double track_hz = 30.0;

struct MapSolidsEntry {
    const char* id;
    std::initializer_list<double> solids;
    std::array<double, 4> bounds;
};

// Port: app/studio/map-solids.js MAP_SOLIDS @91eb5be (aimrush1, aimrush2, fastreflex).
const MapSolidsEntry* find_map_solids(std::string_view place)
{
    static const MapSolidsEntry entries[] = {
        {"aimrush1",
         {-11.776, 0.609, 1.029, 9.957, 1, 0, -9.55, -12.598, 1.219, 1.219, 1, 0, 9.55, -12.598,
          1.219, 1.219, 1, 0, -2.083, -6.206, 1.39, 1.387, 0.259, 0.966, 2.081, -6.206, 1.387,
          1.39, 0.966, 0.259, 11.774, 0.61, 1.029, 9.957, 1, 0, -1.498, -2.059, 1.072, 1.064,
          0.966, 0.259, 1.493, -2.059, 1.064, 1.072, 0.259, 0.966, -1.499, 3.222, 1.064, 1.072,
          0.259, 0.966, 1.492, 3.222, 1.072, 1.064, 0.966, 0.259, -2.083, 7.417, 1.387, 1.39,
          0.966, 0.259, 2.081, 7.417, 1.39, 1.387, 0.259, 0.966, -9.55, 13.411, 1.219, 1.219, 1, 0,
          0, 15.635, 5.893, 1.029, 1, 0, 9.55, 13.411, 1.219, 1.219, 1, 0},
         {-15.6, 13, -16.1, 16.9}},
        {"aimrush2",
         {-9.804, -12.722, 1.168, 1.05, 1, 0, -9.753, 13.297, 1.219, 1.219, 1, 0, 9.382, -12.752,
          1.157, 1.055, 1, 0, -2.285, -7.836, 1.372, 1.372, 0.259, 0.966, 1.879, -7.836, 1.372,
          1.372, 0.966, 0.259, -2.437, 9.353, 1.527, 0.95, 1, 0, 1.932, 9.353, 1.527, 0.95, 1, 0,
          9.348, 13.297, 1.219, 1.219, 1, 0, 9.285, -12.418, 0.866, 0.509, 1, 0, -9.709, -12.418,
          0.866, 0.509, 1, 0},
         {-15.8, 12.8, -16.2, 16.8}},
        {"fastreflex",
         {-16.053, -18.085, 0.813, 0.813, 1, 0, -16.662, 0, 0.406, 5.69, 1, 0, -13.818, 2.032,
          0.813, 0.813, 1, 0, -19.507, 19.304, 0.813, 0.813, 1, 0, -11.582, -7.925, 0.813, 0.813,
          1, 0, -10.627, -3.282, 0.813, 0.813, 1, 0, -11.379, 9.957, 0.813, 0.813, 1, 0, -2.235,
          -12.802, 0.813, 0.813, 1, 0, -4.064, 11.176, 0.813, 0.813, 1, 0, 0, -16.662, 5.69, 0.406,
          1, 0, 0, 16.662, 5.69, 0.406, 1, 0, 0.229, 7.772, 0.813, 0.813, 1, 0, 1.651, -8.738,
          0.813, 0.813, 1, 0, 8.941, -8.941, 0.813, 0.813, 1, 0, 12.574, -4.674, 0.813, 0.813, 1,
          0, 6.909, -0.203, 0.813, 0.813, 1, 0, 6.681, 10.77, 0.813, 0.813, 1, 0, 2.438, 13.411,
          0.813, 0.813, 1, 0, 15.24, -14.224, 0.813, 0.813, 1, 0, 14.63, 13.208, 0.813, 0.813, 1,
          0, 16.662, 0, 0.406, 5.69, 1, 0, 20.186, 20.899, 0.813, 0.813, 1, 0},
         {-26.74, 26.74, -26.74, 26.74}},
    };
    for (const auto& entry : entries) {
        if (entry.id == place) {
            return &entry;
        }
    }
    return nullptr;
}

std::string js_base36(std::uint32_t value)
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

struct ArenaRect {
    double x0, x1, z0, z1;
};

ArenaRect arena_rect(const json& drill);

// Port: app/studio/drill.js mirrorSolids @91eb5be.
json mirror_solids(const json& drill, double y = 0.0)
{
    json solids = json::array();
    for (const auto& it : drill["items"]) {
        const auto kind = text(it, "kind");
        double w = 0.0;
        double d = 0.0;
        double bottom = 0.0;
        double top = 0.0;
        if (kind == "wall") {
            w = number(it, "length", 0.0);
            d = it.contains("depth") && it["depth"].is_number()
                ? clamp(it["depth"].get<double>(), 0.05, 1000.0)
                : 0.3;
            bottom = number_in(it, "y", 0.0);
            top = bottom + number(it, "height", 0.0);
        } else if (kind == "block") {
            const auto shape = text(it, "shape");
            if (shape != "box" && shape != "pillar" && shape != "window" && shape != "door"
                && shape != "ramp" && shape != "stairs") {
                continue;
            }
            w = number(it, "w", 0.0);
            d = shape == "pillar" ? w : number(it, "d", 0.0);
            bottom = number_in(it, "y", 0.0) + number_in(it, "lift", 0.0);
            top = bottom + number(it, "h", 0.0);
        } else {
            continue;
        }
        if (!(w > 0.0 && d > 0.0) || bottom > y + 1.4 || top < y + 0.35) {
            continue;
        }
        const double a = rad(number_in(it, "turn", 0.0));
        solids.push_back(r2(number(it, "x", 0.0)));
        solids.push_back(r2(number(it, "z", 0.0)));
        solids.push_back(r2(w / 2.0));
        solids.push_back(r2(d / 2.0));
        solids.push_back(r2(std::cos(a)));
        solids.push_back(r2(-std::sin(a)));
    }
    const auto place = text(drill, "place", "range");
    const auto* map = find_map_solids(place);
    if (map) {
        for (const double v : map->solids) {
            solids.push_back(v);
        }
    }
    json out = json::object();
    if (!solids.empty()) {
        out["solids"] = solids;
    }
    if (place == "range") {
        const auto r = arena_rect(drill);
        out["bounds"] = json::array({r.x0, r.x1, r.z0, r.z1});
    } else if (map) {
        out["bounds"] = json::array({map->bounds[0], map->bounds[1], map->bounds[2],
            map->bounds[3]});
    }
    const json key_input = json::array({place, out.contains("solids") ? out["solids"] : json::array(),
        out.contains("bounds") ? out["bounds"] : json::array()});
    const std::string key_json = key_input.dump();
    std::int32_t hash = 0;
    for (const unsigned char ch : key_json) {
        hash = static_cast<std::int32_t>(
            (static_cast<std::int64_t>(hash) * 31 + static_cast<std::int64_t>(ch)) & 0xffffffff);
    }
    out["gridKey"] = place + ":" + js_base36(static_cast<std::uint32_t>(hash));
    return out;
}

json surface_for(const json& drill, const json* item, bool floor);
double string_scale(const json& drill, const json* item, std::string_view key);
double yaw_to(const json& from, const ScenePoint& start);
bool zone_spawner(const json& bot);

// ---------- arena.js ----------

constexpr double arena_min = 2.0;
constexpr double arena_reach = 200.0;

double arena_size(const json& drill)
{
    static const std::map<std::string, double> sizes{
        {"small", 24}, {"medium", 40}, {"large", 70}};
    const auto preset = sizes.find(text(drill, "rangeSize", "medium"));
    const double base = preset != sizes.end() ? preset->second : 40.0;
    const double value = number_in(drill, "arenaSize", base);
    return clamp(value, 12.0, 400.0);
}

ArenaRect arena_rect(const json& drill)
{
    if (drill.contains("arena") && drill["arena"].is_object()) {
        const auto& a = drill["arena"];
        const std::array<double, 4> values{number(a, "x0", 0.0), number(a, "x1", 0.0),
            number(a, "z0", 0.0), number(a, "z1", 0.0)};
        const bool finite = std::all_of(values.begin(), values.end(),
            [](double v) { return std::isfinite(v); });
        if (finite && values[1] - values[0] >= arena_min && values[3] - values[2] >= arena_min) {
            return {values[0], values[1], values[2], values[3]};
        }
    }
    const double half = arena_size(drill) / 2.0;
    return {-half, half, -half, half};
}

double arena_span(const json& drill)
{
    const auto r = arena_rect(drill);
    return 2.0 * std::max({-r.x0, r.x1, -r.z0, r.z1});
}

double arena_wall_height(const json& drill)
{
    return clamp(number_in(drill, "arenaWallHeight", 0.0), 0.0, 40.0);
}

bool dark_arena(const json& drill)
{
    return text(drill, "arenaTheme", "charcoal") != "light";
}

std::optional<std::string> custom_arena_color(const json& drill, std::string_view key)
{
    if (key != "floor" && key != "wall" && key != "seam" && key != "target") {
        return std::nullopt;
    }
    if (drill.contains("arenaColors") && drill["arenaColors"].is_object()) {
        const auto custom = text(drill["arenaColors"], key);
        if (custom.size() == 7 && custom.front() == '#'
            && std::all_of(custom.begin() + 1, custom.end(),
                [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
            return to_lower(custom);
        }
    }
    return std::nullopt;
}

json palette_color(const json& drill, std::string_view key)
{
    if (const auto custom = custom_arena_color(drill, key)) {
        return *custom;
    }
    if (key == "sky") {
        return dark_arena(drill) ? json("#14171c") : json("#c1c5cb");
    }
    if (key == "target") {
        return dark_arena(drill) ? json("#ffffff") : json("#000000");
    }
    if (key == "floor") {
        return dark_arena(drill) ? json("#1a1a1e") : json("#c6c8cc");
    }
    if (key == "wall") {
        return dark_arena(drill) ? json("#202024") : json("#d9dbdf");
    }
    return dark_arena(drill) ? json("#333338") : json("#a7abb1");
}

std::string arena_color(const json& drill, std::string_view key)
{
    return palette_color(drill, key).get<std::string>();
}

std::string arena_surface(const json& drill)
{
    // Port: app/studio/arena.js line 37 @91eb5be.
    if (text(drill, "floorSurface") == "crates") {
        return "crates";
    }
    if (text(drill, "floorSurface") == "industrial") {
        return "industrial";
    }
    if (text(drill, "floorSurface") == "plain"
        || (text(drill, "arenaTheme") == "original" && !has(drill, "floorSurface"))) {
        return "plain";
    }
    return "tile";
}

json surface_for(const json& drill, const json* item, bool floor)
{
    // Port: app/studio/arena.js lines 42-63 @91eb5be.
    const std::string inherited =
        text(drill, floor ? "floorSurface" : "wallSurface", arena_surface(drill));
    std::string selected = inherited;
    if (item && has(*item, "surface") && text(*item, "surface") != "inherit") {
        selected = text(*item, "surface");
    }
    if (selected.empty()) {
        selected = arena_surface(drill);
    }
    const bool industrial = selected == "industrial";
    const bool crates = selected == "crates";
    const bool surface_floor = floor && (!crates || !item);
    const bool crate_wall = !surface_floor && !item;
    std::string custom_color;
    if (item) {
        const auto color = text(*item, "surfaceColor");
        if (color.size() == 7 && color.front() == '#'
            && std::all_of(color.begin() + 1, color.end(),
                [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
            custom_color = color;
        }
    }
    const auto scale_key = floor ? "floorTileScale" : "wallTileScale";
    const auto own = custom_arena_color(drill, surface_floor ? "floor" : "wall");
    const std::string theme_color = own
        ? *own
        : (crates ? (surface_floor ? "#8f8d82" : (crate_wall ? "#4f5151" : "#b96508"))
                  : (industrial ? (floor ? "#343d42" : "#48606d")
                                : arena_color(drill, floor ? "floor" : "wall")));
    const std::string color = !custom_color.empty() ? custom_color : theme_color;
    json result{{"color", color}};
    if (selected != "plain") {
        result["surface"] = "tile";
        result["surfaceStyle"] = crates
            ? (surface_floor ? "crates-floor" : (crate_wall ? "crates-wall" : "crates"))
            : (industrial ? (floor ? "industrial-grid" : "industrial") : "squares");
        if (item && item->contains("surfaceScale") && (*item)["surfaceScale"].is_number()) {
            result["surfaceScale"] = clamp((*item)["surfaceScale"].get<double>(), 0.25, 8.0);
        } else if (crates) {
            result["surfaceScale"] = surface_floor ? 2.4 : (crate_wall ? 3.2512 : 1.6256);
        } else {
            result["surfaceScale"] = clamp(string_scale(drill, item, scale_key), 0.25, 8.0);
        }
        if (crates) {
            const auto seam = custom_arena_color(drill, "seam");
            result["surfaceSeam"] = seam ? *seam : (surface_floor ? "#aba89b" : "#b8b8ad");
        } else {
            result["surfaceSeam"] = arena_color(drill, "seam");
        }
    }
    return result;
}

double string_scale(const json& drill, const json* item, std::string_view key)
{
    const double theme = std::string(key) == "floorTileScale" ? 2.4 : 1.2;
    if (item && item->contains("surfaceScale") && (*item)["surfaceScale"].is_number()) {
        return clamp((*item)["surfaceScale"].get<double>(), 0.25, 8.0);
    }
    if (drill.contains(std::string(key)) && drill[std::string(key)].is_number()) {
        return clamp(drill[std::string(key)].get<double>(), 0.25, 8.0);
    }
    return theme;
}

json arena_blocks(const json& drill)
{
    const auto r = arena_rect(drill);
    const double height = arena_wall_height(drill);
    const double w = r.x1 - r.x0;
    const double d = r.z1 - r.z0;
    const double cx = (r.x0 + r.x1) / 2.0;
    const double cz = (r.z0 + r.z1) / 2.0;
    const auto box = [&](const char* id, double x, double y, double z, double bw, double bh,
                         double bd, bool floor) {
        json block{{"id", id}, {"shape", "box"}, {"position", point_json(x, y, z)},
            {"rotationY", 0}, {"size", point_json(bw, bh, bd)}, {"collidable", true}};
        const auto surface = surface_for(drill, nullptr, floor);
        for (const auto& [key, value] : surface.items()) {
            block[key] = value;
        }
        return block;
    };
    json blocks = json::array({box("ground", cx, -0.2, cz, w, 0.4, d, true)});
    if (height > 0) {
        blocks.push_back(box("arena-left", r.x0 - 0.15, height / 2, cz, 0.3, height, d + 0.6, false));
        blocks.push_back(box("arena-right", r.x1 + 0.15, height / 2, cz, 0.3, height, d + 0.6, false));
        blocks.push_back(box("arena-back", cx, height / 2, r.z0 - 0.15, w, height, 0.3, false));
        blocks.push_back(box("arena-front", cx, height / 2, r.z1 + 0.15, w, height, 0.3, false));
    }
    return blocks;
}

// ---------- shared bot numbers ----------

constexpr double peek_width = 1.4;

double dot_radius(const json& bot)
{
    const auto size = text(bot, "dotSize", "medium");
    if (size == "small") {
        return 0.12;
    }
    if (size == "large") {
        return 0.32;
    }
    return 0.2;
}

double dot_height_value(const json& bot)
{
    return clamp(number_in(bot, "dotHeight", 1.6), 0.2, 30.0);
}

bool zone_has(const json& bot)
{
    const auto move = text(bot, "move");
    if (move != "still" && move != "strafe" && move != "peek") {
        return false;
    }
    if (!bot.contains("zone") || !bot["zone"].is_object()) {
        return false;
    }
    const auto& zone = bot["zone"];
    return flag(zone, "on", false) && (number(zone, "w", 0.0) > 0 || number(zone, "d", 0.0) > 0);
}

double zone_turn(const json& bot)
{
    if (!bot.contains("zone") || !bot["zone"].is_object()) {
        return 0.0;
    }
    return clamp(number_in(bot["zone"], "turn", 0.0), -90.0, 90.0);
}

json zone_center(const json& bot, const json& spot)
{
    if (text(bot, "move") == "peek" && spot.contains("route") && spot["route"].is_array()) {
        return spot["route"][1];
    }
    return spot;
}

bool spot_wall_present(const json& spot)
{
    return spot.contains("wall") && spot["wall"].is_object()
        && spot["wall"].contains("x") && spot["wall"]["x"].is_number();
}

bool zone_on_wall(const json& bot, const json& spot)
{
    const auto center = zone_center(bot, spot);
    return is_dot(bot) && spot_wall_present(center);
}

std::pair<Vec2, Vec2> zone_axes(const json& bot, const ScenePoint& start, const json& center)
{
    const Vec2 c{number(center, "x", 0.0), number(center, "z", 0.0)};
    if (is_dot(bot) && spot_wall_present(center)) {
        const auto& wall = center["wall"];
        const Vec2 n{number(wall, "x", 0.0), number(wall, "z", 0.0)};
        return {{-n.z, n.x}, n};
    }
    const auto a0 = across_from(c, {start.x, start.z});
    const Vec2 t0{-a0.z, a0.x};
    const double th = rad(zone_turn(bot));
    const double cs = std::cos(th);
    const double sn = std::sin(th);
    return {{a0.x * cs + t0.x * sn, a0.z * cs + t0.z * sn},
        {t0.x * cs - a0.x * sn, t0.z * cs - a0.z * sn}};
}

bool can_random_spot(const json& bot)
{
    return text(bot, "kind") == "bot";
}

std::optional<double> fixed_yaw(const json& bot)
{
    const auto move = text(bot, "move");
    const json* value = nullptr;
    if (move == "peek") {
        if (bot.contains("peekFacing")) {
            value = &bot["peekFacing"];
        }
    } else if (move == "still" || move == "strafe") {
        if (bot.contains("facing")) {
            value = &bot["facing"];
        }
    }
    if (value && value->is_number() && std::isfinite(value->get<double>())) {
        return value->get<double>();
    }
    return std::nullopt;
}

double speed_scale(const json& bot)
{
    const double fallback = text(bot, "weapon").empty() ? 1.25 : 1.0;
    return clamp(number_in(bot, "speedScale", fallback), 0.75, 3.0);
}

double bot_speed(const json& bot)
{
    const double base = text(bot, "speed") == "walk" ? 2.97 : 5.4;
    return round2(base * speed_scale(bot));
}

Vec2 strafe_axis(const json& bot, const ScenePoint& start, const json& at)
{
    if (const auto fixed = fixed_yaw(bot)) {
        const double f = rad(*fixed);
        return {-std::cos(f), std::sin(f)};
    }
    return across_from({number(at, "x", 0.0), number(at, "z", 0.0)}, {start.x, start.z});
}

json strafe_settings(const json& bot)
{
    const double speed = bot_speed(bot);
    const double width = clamp(number(bot, "width", 3.0), 0.4, 12.0);
    if (text(bot, "unpredictable") == "duel") {
        // app/studio/strafe.js strafeSettings @v1.5.0
        return json{{"speed", json::array({speed, speed})},
            {"dwell", json::array({0.08, 0.3})},
            {"travel", json::array({round2(width * 0.5), round2(width)})},
            {"burst", json::array({0.45, 2, 5, round2(std::min(0.35, width * 0.3)),
                          round2(std::min(0.8, width * 0.5)), 0.02, 0.1})},
            {"hold", json::array({0.2, 0.45, 1.1})}};
    }
    if (flag(bot, "unpredictable", false)) {
        return json{{"speed", json::array({speed, speed})},
            {"dwell", json::array({0.03, 0.25})},
            {"travel", json::array({round2(width * 0.45), round2(width)})},
            {"tap", json::array({0.35, round2(std::min(0.5, width * 0.5)),
                          round2(std::min(1.2, width))})}};
    }
    return json{{"speed", json::array({speed, speed})},
        {"dwell", json::array({0.15, 0.6})},
        {"travel", json::array({round2(width * 0.6), round2(width)})}};
}

std::vector<Vec2> peek_modes(const json& bot)
{
    const auto mode = bot.contains("peekStrafe") ? bot["peekStrafe"] : json(true);
    if (mode.is_string() && mode.get<std::string>() == "random") {
        return {{1, 0}, {0, 1}};
    }
    return {mode.is_boolean() && !mode.get<bool>() ? Vec2{0, 0} : Vec2{1, 0}};
}

double peek_width_value(const json& bot)
{
    return clamp(number_in(bot, "peekWidth", peek_width), 0.4, 8.0);
}

double spot_peek_width(const json& bot, const json& spot)
{
    if (spot.contains("peekWidth") && spot["peekWidth"].is_number()) {
        return clamp(spot["peekWidth"].get<double>(), 0.4, 8.0);
    }
    return peek_width_value(bot);
}

json peek_steps(const json& spot, const Vec2& axis, double open, double speed, double width)
{
    static constexpr double jiggle[] = {0.7, -0.5, 0.6, -0.7, 0.4, -0.6};
    static constexpr double waits[] = {0.15, 0.25, 0.2};
    const double scale = width / peek_width;
    json steps = json::array();
    double t = 0;
    double prev = 0;
    for (std::size_t i = 0; t < open && i < 4096; ++i) {
        const double s = jiggle[i % 6] * scale;
        const double wait = waits[i % 3];
        t += std::abs(s - prev) / (speed > 0 ? speed : 1.0) + 0.23 + wait;
        prev = s;
        steps.push_back(json{{"x", number(spot, "x", 0.0) + axis.x * s},
            {"y", number(spot, "y", 0.0)}, {"z", number(spot, "z", 0.0) + axis.z * s},
            {"wait", wait}});
    }
    return steps;
}

json plan(const json& bot, const ScenePoint& start, bool once)
{
    if (!bot.contains("route") || !bot["route"].is_array() || bot["route"].size() < 2) {
        return nullptr;
    }
    const bool flash = bot.contains("flash") && bot["flash"].is_object()
        && flag(bot["flash"], "on", false);
    if (text(bot, "move") == "peek") {
        const auto& cover = bot["route"][0];
        const auto& spot = bot["route"][1];
        const auto axis = strafe_axis(bot, start, spot);
        const bool vanish = flash || once;
        json pts = json::array();
        pts.push_back(json{{"x", number(cover, "x", 0.0)}, {"y", number(cover, "y", 0.0)},
            {"z", number(cover, "z", 0.0)},
            {"wait", vanish ? 0 : number_in(bot, "coverWait", 1.0)}});
        if (flash) {
            pts.push_back(json{{"x", number(cover, "x", 0.0)
                                     + (number(spot, "x", 0.0) - number(cover, "x", 0.0)) * 0.2},
                {"y", number(cover, "y", 0.0)},
                {"z", number(cover, "z", 0.0)
                        + (number(spot, "z", 0.0) - number(cover, "z", 0.0)) * 0.2},
                {"wait", 0}});
        }
        const bool strafe = bot.contains("peekStrafe") && bot["peekStrafe"].is_boolean()
            ? bot["peekStrafe"].get<bool>()
            : true;
        if (strafe) {
            pts.push_back(json{{"x", number(spot, "x", 0.0)}, {"y", number(spot, "y", 0.0)},
                {"z", number(spot, "z", 0.0)}, {"wait", 0.1}});
            for (const auto& step : peek_steps(spot, axis,
                     std::max(0.2, number_in(bot, "wait", 1.2) - 0.1), bot_speed(bot),
                     peek_width_value(bot))) {
                pts.push_back(step);
            }
        } else {
            pts.push_back(json{{"x", number(spot, "x", 0.0)}, {"y", number(spot, "y", 0.0)},
                {"z", number(spot, "z", 0.0)},
                {"wait", std::max(0.1, number_in(bot, "wait", 1.2))}});
        }
        if (vanish) {
            pts.push_back(json{{"x", number(cover, "x", 0.0)}, {"y", number(cover, "y", 0.0)},
                {"z", number(cover, "z", 0.0)}, {"wait", 0}});
        }
        return json{{"pts", pts}, {"loop", !vanish}, {"flashAt", flash ? 1 : -1},
            {"hidden", number_in(bot, "coverWait", 1.0)}};
    }
    json pts = json::array();
    for (const auto& p : bot["route"]) {
        pts.push_back(json{{"x", number(p, "x", 0.0)}, {"y", number(p, "y", 0.0)},
            {"z", number(p, "z", 0.0)}, {"wait", number_in(p, "wait", 0.0)}});
    }
    long flash_at = -1;
    if (flash) {
        const auto requested = static_cast<long>(js_round(number_in(bot["flash"], "at", 1.0)));
        flash_at = std::max(1L, std::min(static_cast<long>(pts.size()) - 1, requested));
        pts[flash_at]["wait"] = 0;
    }
    const bool loop = text(bot, "move") == "patrol" && !flash && !flag(bot, "waveOnce", false);
    return json{{"pts", pts}, {"loop", loop}, {"flashAt", flash_at},
        {"hidden", number_in(bot, "backAfter", 1.5)}};
}

double phoenix_reach()
{
    // app/studio/drill.js PHOENIX_REACH @f74986c: the game's 0.6 s curveball path.
    // PHX_SPEED is keyed on f / PHX.fuse, so the slowdown starts at 0.3 s and
    // reaches x0.7 at the 0.6 s pop, not from 0.5 s on.
    constexpr double speed = 20.0;
    constexpr double dt = 0.042857;
    constexpr double bend_time = 0.6;
    constexpr double fuse = 0.6;
    constexpr double up_arc = 6.0 * 3.14159265358979323846 / 180.0;
    const auto key_at = [](const auto& keys, double x) {
        if (x <= keys[0][0]) {
            return keys[0][1];
        }
        for (std::size_t i = 1; i < keys.size(); ++i) {
            if (x <= keys[i][0]) {
                const double a = keys[i - 1][0];
                const double va = keys[i - 1][1];
                const double b = keys[i][0];
                const double vb = keys[i][1];
                return b == a ? vb : va + (vb - va) * (x - a) / (b - a);
            }
        }
        return keys[keys.size() - 1][1];
    };
    const std::array<std::array<double, 2>, 2> turn{{{0, -25}, {bend_time, 90}}};
    const std::array<std::array<double, 2>, 3> speed_keys{{{0, 1}, {0.5, 1}, {1, 0.7}}};
    double x = 0;
    double y = 0;
    double z = 0;
    double f = 0;
    for (int i = 0; i < 256 && f < fuse; ++i) {
        const double h = std::min(dt, fuse - f);
        const double m = key_at(turn, std::min(f, bend_time)) * 3.14159265358979323846 / 180.0;
        const double g = speed * 1.0 * key_at(speed_keys, f / fuse);
        const double p = std::cos(up_arc) * g * h;
        x += std::cos(m) * p;
        z += std::sin(m) * p;
        y += std::sin(up_arc) * g * h;
        f += h;
    }
    return std::hypot(x, z);
}

json phoenix_star(const json& from, const ScenePoint& start)
{
    const double fx = number(from, "x", 0.0);
    const double fz = number(from, "z", 0.0);
    const double dx = start.x - fx;
    const double dz = start.z - fz;
    const double length = std::hypot(dx, dz);
    const double ux = length > 1e-6 ? dx / length : 0.0;
    const double uz = length > 1e-6 ? dz / length : 1.0;
    const double reach = phoenix_reach();
    return json{{"x", round2(fx + ux * reach)}, {"z", round2(fz + uz * reach)}};
}

json flash_from(const json& bot, const ScenePoint& start)
{
    const auto p = plan(bot, start, false);
    if (p.is_null()) {
        return nullptr;
    }
    const long at = p["flashAt"].get<long>();
    if (at < 0) {
        return nullptr;
    }
    return p["pts"][at];
}

json flash_target(const json& bot, const ScenePoint& start)
{
    const auto from = flash_from(bot, start);
    if (bot.contains("flash") && bot["flash"].is_object() && bot["flash"].contains("target")
        && bot["flash"]["target"].is_object()) {
        return bot["flash"]["target"];
    }
    const auto agent = bot.contains("flash") ? text(bot["flash"], "agent", "phoenix") : "phoenix";
    if (agent == "phoenix") {
        return from.is_null() ? json(nullptr) : phoenix_star(from, start);
    }
    if (from.is_null()) {
        return nullptr;
    }
    const double fx = number(from, "x", 0.0);
    const double fz = number(from, "z", 0.0);
    const double dx = start.x - fx;
    const double dz = start.z - fz;
    const double len = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
    const double reach = text(bot, "move") == "peek" ? 2.5 : 4.0;
    return json{{"x", round2(fx + dx / len * reach)}, {"z", round2(fz + dz / len * reach)}};
}

json flash_curve(const json& flash)
{
    const auto agent = text(flash, "agent", "phoenix");
    const auto curve = text(flash, "curve", "right");
    if (agent == "phoenix") {
        return curve == "left" ? json("left") : json("right");
    }
    if (agent == "skye") {
        return curve == "left" || curve == "right" ? json(curve) : json("straight");
    }
    return nullptr;
}

// ---------- bot templates ----------

json shooter_for(const std::string& rank)
{
    struct Rank {
        const char* id;
        double lo, hi, error;
        bool heads;
    };
    static constexpr Rank ranks[] = {{"iron", 0.9, 1.1, 9, false},
        {"bronze", 0.75, 0.9, 7, false}, {"silver", 0.6, 0.75, 5.5, false},
        {"gold", 0.5, 0.62, 4.5, false}, {"platinum", 0.42, 0.52, 3.5, true},
        {"diamond", 0.34, 0.44, 2.8, true}, {"ascendant", 0.28, 0.36, 2.2, true},
        {"immortal", 0.22, 0.3, 1.6, true}, {"radiant", 0.17, 0.23, 1.1, true}};
    const Rank* found = nullptr;
    for (const auto& rank_row : ranks) {
        if (rank_row.id == rank) {
            found = &rank_row;
            break;
        }
    }
    if (!found) {
        return nullptr;
    }
    return json{{"kind", "shooter"}, {"difficulty", found->heads ? "hard" : "easy"},
        {"reaction", json::array({found->lo, found->hi})}, {"cadence", "weapon"},
        {"aimErrorDeg", found->error}, {"maxRangeM", 80}, {"engage", "stop"},
        {"resumeDelay", json::array({0.4, 0.8})}};
}

json humanoid_body(const json& bot)
{
    json body{{"shape", "humanoid"}, {"headSize", 1}, {"bodyWidth", 0.44},
        {"bodyHeight", 0}};
    const auto look = text(bot, "look");
    if (!look.empty() && look != "phoenix") {
        body["look"] = look;
    }
    if (flag(bot, "crouch", false) && !flag(bot, "crouchRandom", false)
        && text(bot, "move") != "copycat" && text(bot, "move") != "mirror") {
        body["motion"] = "crouch";
    }
    if (!text(bot, "weapon").empty()) {
        body["weapon"] = text(bot, "weapon");
    }
    return body;
}

std::string target_color(const json& drill)
{
    return arena_color(drill, "target");
}

json bot_template(const json& source, const json& drill, const std::string& id,
    const std::string& name, const ScenePoint& start, bool once, Stream& random)
{
    json bot = source;
    if (text(bot, "move") == "peek"
        && bot.contains("peekStrafe") && bot["peekStrafe"].is_string()
        && bot["peekStrafe"].get<std::string>() == "random") {
        bot["peekStrafe"] = random.next() < 0.5;
    }
    const bool clear = text(drill["round"], "goal") == "clear";
    const bool back = flag(bot, "back", true) && !clear;
    const double speed = bot_speed(bot);
    json behaviors = json::array();
    const bool live = text(bot, "move") == "mirror";
    json run;
    if (text(bot, "move") == "copycat") {
        const auto frames = copycat_frames(bot, start);
        if (!frames.empty()) {
            run = frames;
        }
    } else if (live) {
        run = json::array({r2(number(bot, "x", 0.0)), r2(number_in(bot, "y", 0.0)),
            r2(number(bot, "z", 0.0)), 0, 0, 0});
    }
    json run_smokes;
    if (!run.is_null() && !live) {
        const auto smokes = copycat_smokes(bot, start);
        if (!smokes.empty()) {
            run_smokes = smokes;
        }
    }
    if (flag(bot, "jump", false) && text(bot, "move") != "copycat" && !live) {
        const auto bounded = [](double value, double fallback, double low, double high) {
            return clamp(std::isfinite(value) ? value : fallback, low, high);
        };
        const double lo = r2(bounded(number_in(bot, "jumpMin", 1.5), 1.5, 0.5, 10));
        const double hi = r2(bounded(number_in(bot, "jumpMax", 3.0), 3, 0.5, 10));
        behaviors.push_back(json{{"kind", "jump"},
            {"interval", json::array({std::min(lo, hi), std::max(lo, hi)})},
            {"height", r2(bounded(number_in(bot, "jumpHeight", 1.15), 1.15, 0.2, 2))},
            {"playerGravity", true}});
    }
    if (text(bot, "move") == "strafe") {
        json settings = strafe_settings(bot);
        settings["kind"] = "strafe";
        settings["counterStrafe"] = true;
        behaviors.push_back(settings);
    }
    const bool mine = text(bot, "fireWhen", "mine") != "sees";
    if (live) {
        const double dx = start.x - number(bot, "x", 0.0);
        const double dz = start.z - number(bot, "z", 0.0);
        const double len = std::hypot(dx, dz) > 0.0 ? std::hypot(dx, dz) : 1.0;
        const Vec2 toward{dx / len, dz / len};
        json replay{{"kind", "replay"},
            {"live", 1},
            {"hz", track_hz},
            {"frames", run},
            {"playback", "once"},
            {"speed", 1},
            {"randomStart", false},
            {"fireWhen", "sees"},
            {"hold", "move"},
            {"tx", r2(toward.x)},
            {"tz", r2(toward.z)},
            {"side", text(bot, "mirrorSide", "same") == "flip" ? -1 : 1},
            {"depth", text(bot, "mirrorDepth", "toward") == "away" ? 1 : -1},
            {"lag", r2(clamp(number_in(bot, "mirrorDelay", 0.0), 0.0, 1.0))},
            {"reach", r2(clamp(number_in(bot, "mirrorReach", 1.0), 0.5, 2.0))},
            {"maxSpeed", mirror_max_speed}};
        const auto solids = mirror_solids(drill, number_in(bot, "y", 0.0));
        for (const auto& [key, value] : solids.items()) {
            replay[key] = value;
        }
        behaviors.push_back(replay);
    } else if (!run.is_null()) {
        json replay{{"kind", "replay"},
            {"hz", number(bot.contains("track") ? bot["track"] : json::object(), "hz", 30.0)},
            {"frames", run},
            {"playback", text(bot, "playback", "loop")},
            {"speed", r2(clamp(number_in(bot, "replaySpeed", 1.0), 0.75, 1.25))},
            {"randomStart", flag(bot, "randomStart", false)},
            {"fireWhen", mine ? "mine" : "sees"},
            {"hold", mine ? "move" : "stop"}};
        if (!run_smokes.is_null()) {
            replay["smokes"] = run_smokes;
        }
        behaviors.push_back(replay);
    }
    const auto p = plan(bot, start, once);
    if (!p.is_null()) {
        json waypoints = json::array();
        json pauses = json::array();
        const auto& pts = p["pts"];
        for (std::size_t i = 0; i < pts.size(); ++i) {
            waypoints.push_back(point_json(number(pts[i], "x", 0.0),
                number(pts[i], "y", 0.0), number(pts[i], "z", 0.0)));
            const double wait = number_in(pts[i], "wait", 0.0);
            if (wait > 0) {
                pauses.push_back(json{{"at", i}, {"wait", r2(wait)}});
            }
        }
        if (p["loop"].get<bool>()) {
            json path{{"kind", "path"}, {"waypoints", waypoints}, {"loop", true},
                {"speed", speed}, {"counterStrafe", true}};
            if (!pauses.empty()) {
                path["pauses"] = pauses;
            }
            behaviors.push_back(path);
        } else {
            const double hidden = number_in(p, "hidden", 1.0);
            json cross{{"kind", "cross"}, {"waypoints", waypoints}, {"speed", speed},
                {"respawn", back},
                {"interval", json::array({r2(hidden),
                                 r2(hidden + (text(bot, "move") == "peek" ? 0.5 : 1.0))})},
                {"killImmediate", false}, {"counterStrafe", true}};
            if (back) {
                const double after = number_in(bot, "backAfter", 1.5);
                const double spread = after > 0 ? 0.3 : 0.0;
                cross["killDelay"] = json::array({r2(after), r2(after + spread)});
            }
            if (!pauses.empty()) {
                cross["pauses"] = pauses;
            }
            const long flash_at = p["flashAt"].get<long>();
            if (flash_at > 0) {
                const auto target = flash_target(bot, start);
                const auto from = pts[static_cast<std::size_t>(flash_at)];
                if (!target.is_null()) {
                    const auto& flash = bot["flash"];
                    json stop{{"at", flash_at},
                        {"target",
                            point_json(number(target, "x", 0.0),
                                number(from, "y", 0.0) + number_in(flash, "height", 2.2),
                                number(target, "z", 0.0))},
                        {"wait", r2(number_in(flash, "wait", 1.0))}};
                    if (text(flash, "agent", "phoenix") == "kayo"
                        && text(flash, "throw") == "under") {
                        stop["throw"] = "under";
                    }
                    const auto agent = text(flash, "agent", "phoenix");
                    if (!agent.empty() && agent != "phoenix") {
                        stop["agent"] = agent;
                    }
                    if (const auto curve = flash_curve(flash); !curve.is_null()) {
                        stop["curve"] = curve;
                    }
                    cross["flashStops"] = json::array({stop});
                }
            }
            behaviors.push_back(cross);
        }
    }
    json shooter = is_dot(bot) ? json(nullptr) : shooter_for(text(bot, "shoots"));
    if (!shooter.is_null() && !run.is_null() && mine) {
        shooter["engage"] = "move";
    }
    if (!shooter.is_null()) {
        behaviors.push_back(shooter);
    }
    if (p.is_null() || p["loop"].get<bool>()) {
        if (back) {
            const double after = number_in(bot, "backAfter", 1.5);
            const double spread = after > 0 ? 0.3 : 0.0;
            const auto move = text(bot, "move");
            const bool re_spawn = move == "strafe" || move == "peek" || move == "copycat"
                || live || zone_spawner(bot);
            behaviors.push_back(json{{"kind", "respawn"},
                {"delay", json::array({r2(after), r2(after + spread)})},
                {"mode", re_spawn ? "reSpawner" : "inPlace"}});
        } else {
            behaviors.push_back(json{{"kind", "respawn"},
                {"delay", json::array({0.4, 0.9})}, {"mode", "never"}});
        }
    }
    const double raw_hp = number_in(bot, "hp", 150.0);
    const long hp = raw_hp > 0.0 ? std::min(1000L, static_cast<long>(js_round(raw_hp))) : 150L;
    json actor{{"id", id}, {"name", name}, {"body", humanoid_body(bot)},
        {"color", "#ff4655"}, {"behaviors", behaviors}, {"health", hp}};
    if (bot.contains("leaveAfter") && bot["leaveAfter"].is_number()
        && std::isfinite(bot["leaveAfter"].get<double>())
        && bot["leaveAfter"].get<double>() > 0.0) {
        actor["leaveAfter"] = r2(std::min(30.0, bot["leaveAfter"].get<double>()));
    }
    if (flag(bot, "hitSlow", false)) {
        actor["hitSlow"] = true;
    }
    if (is_dot(bot)) {
        const double radius = dot_radius(bot);
        std::string color = target_color(drill);
        if (bot.contains("dotColor") && bot["dotColor"].is_string()) {
            const auto custom = text(bot, "dotColor");
            if (custom.size() == 7 && custom.front() == '#'
                && std::all_of(custom.begin() + 1, custom.end(),
                    [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
                color = to_lower(custom);
            }
        }
        const double raw_dot_hp = bot.contains("dotHp") && bot["dotHp"].is_number()
                && std::isfinite(bot["dotHp"].get<double>())
            ? bot["dotHp"].get<double>()
            : 1.0;
        const long dot_hp = raw_dot_hp > 1.0
            ? std::min(1000L, static_cast<long>(js_round(raw_dot_hp)))
            : 1L;
        actor["body"] = json{{"shape", "sphere"}, {"headSize", radius}, {"radius", radius}};
        actor["color"] = color;
        actor["studioTargetContrast"] = true;
        actor["health"] = dot_hp;
        actor["dotBody"] = true;
        actor["__dotLift"] = r2(dot_height_value(bot));
        return actor;
    }
    if (flag(bot, "crouchRandom", false)) {
        const auto range = [&](std::string_view low_key, std::string_view high_key, double first,
                               double last) {
            const auto bounded = [](double value, double fallback) {
                return r2(clamp(std::isfinite(value) ? value : fallback, 0.3, 10.0));
            };
            const double lo = bounded(number_in(bot, low_key, first), first);
            const double hi = bounded(number_in(bot, high_key, last), last);
            return json::array({std::min(lo, hi), std::max(lo, hi)});
        };
        actor["studioCrouch"] = json{{"duration", range("crouchMin", "crouchMax", 0.5, 1.2)},
            {"interval", range("crouchGapMin", "crouchGapMax", 2, 4)},
            {"still", !bot.contains("crouchStill") || flag(bot, "crouchStill", true)}};
    }
    return actor;
}

json target_template(const json& zone, const json& drill, const std::string& id)
{
    const bool clear = text(drill["round"], "goal") == "clear";
    json behaviors = json::array();
    const auto motion = text(zone, "motion", "still");
    if (motion == "drift") {
        behaviors.push_back(json{{"kind", "sway"},
            {"amplitude", json{{"x", 0.5}, {"y", 0.2}}}, {"frequency", 0.35},
            {"unit", "hz"}});
    }
    if (motion == "fast") {
        behaviors.push_back(json{{"kind", "sway"},
            {"amplitude", json{{"x", 1.2}, {"y", 0.35}}}, {"frequency", 0.8},
            {"unit", "hz"}});
    }
    if (number(zone, "vanish", 0.0) > 0) {
        behaviors.push_back(json{{"kind", "decay"},
            {"lifetime", r2(number(zone, "vanish", 0.0))}, {"growTime", 0.08},
            {"minScale", 0.55}});
    }
    behaviors.push_back(clear
            ? json{{"kind", "respawn"}, {"delay", json::array({0.4, 0.9})}, {"mode", "never"}}
            : json{{"kind", "respawn"}, {"delay", json::array({0.05, 0.15})},
                  {"mode", "reSpawner"}});
    const auto size = text(zone, "size", "medium");
    const double radius = size == "small" ? 0.12 : size == "large" ? 0.32 : 0.2;
    return json{{"id", id}, {"name", item_name(drill, zone)},
        {"body", json{{"shape", "sphere"}, {"headSize", radius}, {"radius", radius}}},
        {"color", target_color(drill)}, {"studioTargetContrast", true},
        {"behaviors", behaviors}};
}

// ---------- spots, zones, trades, waves ----------

json dot_spot_fields(const json& bot, const json& spot)
{
    json out = json::object();
    if (!is_dot(bot)) {
        return out;
    }
    for (const auto* key : {"wall", "facing", "dotHeight"}) {
        if (spot.contains(key)) {
            out[key] = spot[key];
        }
    }
    return out;
}

json bot_at_spot(const json& bot, const json& spot)
{
    json result = bot;
    result["x"] = number(spot, "x", 0.0);
    result["y"] = number(spot, "y", 0.0);
    result["z"] = number(spot, "z", 0.0);
    const auto fields = dot_spot_fields(bot, spot);
    for (const auto& [key, value] : fields.items()) {
        result[key] = value;
    }
    return result;
}

json bot_spots(const json& bot)
{
    json own{{"x", number(bot, "x", 0.0)}, {"y", number(bot, "y", 0.0)},
        {"z", number(bot, "z", 0.0)}};
    if (bot.contains("route")) {
        own["route"] = bot["route"];
    }
    if (is_dot(bot)) {
        own["wall"] = bot.contains("wall") ? bot["wall"] : json(nullptr);
        own["facing"] = bot.contains("facing") ? bot["facing"] : json(nullptr);
        own["dotHeight"] = dot_height_value(bot);
    }
    json spots = json::array({own});
    if (!can_random_spot(bot) || !bot.contains("spots") || !bot["spots"].is_array()) {
        return spots;
    }
    for (const auto& spot : bot["spots"]) {
        if (!spot.is_object() || !spot.contains("x") || !spot.contains("z")
            || !spot["x"].is_number() || !spot["z"].is_number()) {
            continue;
        }
        if (bot.contains("route")
            && (!spot.contains("route") || !spot["route"].is_array()
                || spot["route"].size() < 2)) {
            continue;
        }
        spots.push_back(spot);
    }
    return spots;
}

json dot_wall_snap(const json& drill, double x, double z, double y, double radius,
    double reach = 0.6)
{
    struct Best {
        bool found = false;
        double dist = 0, x = 0, z = 0, nx = 0, nz = 0;
    } best;
    const auto take = [&](double dist, double px, double pz, double nx, double nz) {
        if (dist <= reach && (!best.found || dist < best.dist)) {
            best = {true, dist, px + nx * (radius + 0.02), pz + nz * (radius + 0.02), nx, nz};
        }
    };
    for (const auto& item : drill["items"]) {
        const auto kind = text(item, "kind");
        if (flag(item, "invisible", false)) {
            continue;
        }
        const auto shape = text(item, "shape");
        const bool wall = kind == "wall";
        const bool block = kind == "block"
            && (shape == "box" || shape == "floor" || shape == "pillar" || shape == "window"
                || shape == "door");
        if (!wall && !block) {
            continue;
        }
        const double w = wall ? number(item, "length", 4.0) : number(item, "w", 2.0);
        const double d = wall
            ? (item.contains("depth") && item["depth"].is_number() ? item["depth"].get<double>()
                                                                   : 0.3)
            : shape == "pillar" ? number(item, "w", 1.0) : number(item, "d", 2.0);
        const double height = wall ? number(item, "height", 2.0) : number(item, "h", 1.2);
        const double base = number(item, "y", 0.0)
            + (wall ? 0.0 : number_in(item, "lift", 0.0));
        if (std::isfinite(y) && (y < base - 0.1 || y > base + height + 0.1)) {
            continue;
        }
        const double a = rad(number_in(item, "turn", 0.0));
        const double c = std::cos(a);
        const double s = std::sin(a);
        const double dx = x - number(item, "x", 0.0);
        const double dz = z - number(item, "z", 0.0);
        const double lx = dx * c - dz * s;
        const double lz = dx * s + dz * c;
        const double hw = w / 2.0;
        const double hd = d / 2.0;
        if (std::abs(lx) > hw + reach || std::abs(lz) > hd + reach) {
            continue;
        }
        const auto to_world = [&](double px, double pz) {
            return std::pair<double, double>{number(item, "x", 0.0) + px * c + pz * s,
                number(item, "z", 0.0) - px * s + pz * c};
        };
        const std::array<std::array<double, 4>, 4> faces{{{hw, 0, 1, 0}, {-hw, 0, -1, 0},
            {0, hd, 0, 1}, {0, -hd, 0, -1}}};
        for (const auto& face : faces) {
            const double fx = face[0];
            const double fz = face[1];
            const double nx = face[2];
            const double nz = face[3];
            const bool along = nx != 0 ? std::abs(lz) <= hd + 0.01 : std::abs(lx) <= hw + 0.01;
            if (!along) {
                continue;
            }
            const double dist = nx != 0 ? std::abs(lx - fx) : std::abs(lz - fz);
            const auto [px, pz] = nx != 0
                ? to_world(fx, std::max(-hd, std::min(hd, lz)))
                : to_world(std::max(-hw, std::min(hw, lx)), fz);
            const double wx = nx * c + nz * s;
            const double wz = -nx * s + nz * c;
            take(dist, px, pz, wx, wz);
        }
    }
    if (arena_wall_height(drill) > 0 && text(drill, "place", "range") == "range") {
        const auto r = arena_rect(drill);
        take(std::abs(x - r.x0), r.x0, z, 1, 0);
        take(std::abs(r.x1 - x), r.x1, z, -1, 0);
        take(std::abs(z - r.z0), x, r.z0, 0, 1);
        take(std::abs(r.z1 - z), x, r.z1, 0, -1);
    }
    if (!best.found) {
        return json(nullptr);
    }
    return json{{"x", r2(best.x)}, {"z", r2(best.z)},
        {"normal", json{{"x", r2(best.nx)}, {"z", r2(best.nz)}}}};
}

bool zone_spawner(const json& bot)
{
    return zone_has(bot) && text(bot, "move") != "peek" && !zone_on_wall(bot, bot)
        && !(is_dot(bot) && bot.contains("spots") && bot["spots"].is_array()
            && !bot["spots"].empty())
        && bot_spots(bot).size() == 1
        && !(bot.contains("facing") && bot["facing"].is_number() && zone_turn(bot) != 0);
}

json zone_samples(const json& bot, const ScenePoint& start, const json& spot, int count,
    const json& drill, Stream& random, const StudioFloor& floor_at)
{
    const auto center = zone_center(bot, spot);
    const auto [a, t] = zone_axes(bot, start, center);
    json out = json::array();
    const double cx = number(center, "x", 0.0);
    const double cz = number(center, "z", 0.0);
    const double zone_w = number(bot.contains("zone") ? bot["zone"] : json::object(), "w", 0.0);
    const double zone_d = number(bot.contains("zone") ? bot["zone"] : json::object(), "d", 0.0);
    if (is_dot(bot) && spot_wall_present(center)) {
        const double radius = dot_radius(bot);
        const double base = number_in(center, "dotHeight", dot_height_value(bot));
        const double floor_y = number_in(center, "y", 0.0);
        const auto& wall = center["wall"];
        const double wx = number(wall, "x", 0.0);
        const double wz = number(wall, "z", 0.0);
        for (int tries = 0; static_cast<int>(out.size()) < count && tries < count * 12; ++tries) {
            const double sv = (random.next() - 0.5) * zone_w;
            const double h = clamp(base + (random.next() - 0.5) * zone_d, 0.2, 30.0);
            const double x = cx + a.x * sv;
            const double z = cz + a.z * sv;
            const auto on = dot_wall_snap(drill, x - wx * (radius + 0.02),
                z - wz * (radius + 0.02), floor_y + h, radius, 0.6);
            if (on.is_null()) {
                continue;
            }
            const double onx = number(on["normal"], "x", 0.0);
            const double onz = number(on["normal"], "z", 0.0);
            if (onx * wx + onz * wz < 0.95) {
                continue;
            }
            // Keep points apart on the wall too, counting their height, so a wide
            // wall does not stack them (drill.js zoneSamples @f74986c).
            bool too_close = false;
            for (const auto& point : out) {
                if (std::hypot(number(point, "x", 0.0) - number(on, "x", 0.0),
                        number(point, "z", 0.0) - number(on, "z", 0.0))
                        + std::abs(number(point, "dotHeight", 0.0) - h)
                    < 0.4) {
                    too_close = true;
                    break;
                }
            }
            if (too_close && tries < count * 8) {
                continue;
            }
            out.push_back(json{{"x", r2(number(on, "x", 0.0))}, {"y", floor_y},
                {"z", r2(number(on, "z", 0.0))},
                {"wall", json{{"x", r2(onx)}, {"z", r2(onz)}}},
                {"facing", static_cast<long>(std::fmod(
                                js_round(deg(std::atan2(-onx, -onz))) + 360.0, 360.0))},
                {"dotHeight", r2(h)}});
        }
        if (out.empty()) {
            return json::array({json{{"x", cx}, {"y", floor_y}, {"z", cz},
                {"wall", center["wall"]}, {"facing", center.contains("facing") ? center["facing"] : json(nullptr)},
                {"dotHeight", base}}});
        }
        return out;
    }
    for (int tries = 0; static_cast<int>(out.size()) < count && tries < count * 12; ++tries) {
        const double s = (random.next() - 0.5) * zone_w;
        const double u = (random.next() - 0.5) * zone_d;
        const double x = r2(cx + a.x * s + t.x * u);
        const double z = r2(cz + a.z * s + t.z * u);
        std::optional<double> y = number_in(center, "y", 0.0);
        if (floor_at) {
            y = floor_at(x, z, number_in(center, "y", 0.0));
            if (!y.has_value()) {
                // Off the map's floor: draw another point (drill.js 990).
                continue;
            }
        }
        // Keep points apart, so twelve picks spread over the zone (drill.js 992).
        bool too_close = false;
        for (const auto& point : out) {
            if (std::hypot(number(point, "x", 0.0) - x, number(point, "z", 0.0) - z) < 0.6) {
                too_close = true;
                break;
            }
        }
        if (too_close && tries < count * 8) {
            continue;
        }
        json point{{"x", x}, {"y", *y}, {"z", z}};
        if (is_dot(bot)) {
            point["wall"] = nullptr;
            point["facing"] = nullptr;
            point["dotHeight"] =
                number_in(center, "dotHeight", dot_height_value(bot));
        }
        out.push_back(point);
    }
    if (out.empty()) {
        json fallback{{"x", cx}, {"y", number_in(center, "y", 0.0)}, {"z", cz}};
        const auto fields = dot_spot_fields(bot, center);
        for (const auto& [key, value] : fields.items()) {
            fallback[key] = value;
        }
        return json::array({fallback});
    }
    return out;
}

json spots_with_zones(const json& bot, const ScenePoint& start, const json& drill,
    Stream& random, const StudioFloor& floor_at)
{
    const auto spots = bot_spots(bot);
    if (!zone_has(bot)) {
        return spots;
    }
    const int per = std::max(2, static_cast<int>(std::floor(12.0 / static_cast<double>(spots.size()))));
    json out = json::array();
    for (const auto& spot : spots) {
        for (const auto& point : zone_samples(bot, start, spot, per, drill, random, floor_at)) {
            if (text(bot, "move") == "peek") {
                json copy = spot;
                if (copy.contains("route") && copy["route"].size() >= 2) {
                    copy["route"][1]["x"] = point["x"];
                    copy["route"][1]["y"] = point["y"];
                    copy["route"][1]["z"] = point["z"];
                }
                out.push_back(copy);
            } else {
                out.push_back(point);
            }
        }
    }
    return out;
}

bool uses_own_dispatcher(const json& bot)
{
    if (!can_random_spot(bot) || zone_spawner(bot)) {
        return false;
    }
    return bot_spots(bot).size() > 1 || zone_has(bot)
        || (text(bot, "move") == "peek"
            && (number(bot, "randomWait", 0.0) > 0
                || (bot.contains("peekStrafe") && bot["peekStrafe"].is_string()
                    && bot["peekStrafe"].get<std::string>() == "random")));
}

const json* trade_target(const json& drill, const json& bot)
{
    const auto id = text(bot, "tradeOf");
    if (id.empty() || !drill.contains("items")) {
        return nullptr;
    }
    for (const auto& item : drill["items"]) {
        if (text(item, "kind") == "bot" && text(item, "id") == id
            && text(item, "id") != text(bot, "id")) {
            return &item;
        }
    }
    return nullptr;
}

json wave_list(const json& drill)
{
    const auto& round = drill["round"];
    if (!round.contains("waves") || !round["waves"].is_object()) {
        return json::array();
    }
    const auto& waves = round["waves"];
    if (waves.contains("waves") && waves["waves"].is_array()) {
        return waves["waves"];
    }
    if (waves.contains("plans") && waves["plans"].is_array()) {
        json out = json::array();
        for (const auto& plan_row : waves["plans"]) {
            out.push_back(json{{"id", plan_row.value("id", "")},
                {"name", plan_row.value("name", "")},
                {"groups", json::array({json{{"id", plan_row.value("id", "") + "-g1"},
                    {"bots", plan_row.contains("bots") ? plan_row["bots"] : json::array()}}})}});
        }
        return out;
    }
    return json::array();
}

int wave_plays(const json& wave)
{
    return static_cast<int>(clamp(js_round(number(wave, "plays", 1.0)), 1.0, 5.0));
}

std::string wave_name(const json& wave, std::size_t index)
{
    const auto name = text(wave, "name");
    if (!name.empty() && name.find_first_not_of(" \t\r\n") != std::string::npos) {
        return name;
    }
    return "Wave " + std::string(1, static_cast<char>('A' + (index % 26)));
}

json wave_plans(const json& drill)
{
    const auto& round = drill["round"];
    if (text(round, "order") != "waves" || text(round, "goal") == "track") {
        return json::array();
    }
    std::set<std::string> bot_ids;
    for (const auto& item : drill["items"]) {
        if (text(item, "kind") == "bot") {
            bot_ids.insert(text(item, "id"));
        }
    }
    json out = json::array();
    const auto waves = wave_list(drill);
    for (std::size_t wi = 0; wi < waves.size(); ++wi) {
        const auto& wave = waves[wi];
        const int plays = wave_plays(wave);
        for (int play = 0; play < plays; ++play) {
            bool first = true;
            if (!wave.contains("groups") || !wave["groups"].is_array()) {
                continue;
            }
            const auto& groups = wave["groups"];
            for (std::size_t gi = 0; gi < groups.size(); ++gi) {
                const auto& group = groups[gi];
                std::set<std::string> seen;
                json bots = json::array();
                if (group.contains("bots") && group["bots"].is_array()) {
                    for (const auto& entry : group["bots"]) {
                        if (!entry.is_object() || !entry.contains("bot")) {
                            continue;
                        }
                        const auto id = entry["bot"].is_string() ? entry["bot"].get<std::string>()
                                                                 : std::string();
                        if (id.empty() || !bot_ids.contains(id) || seen.contains(id)) {
                            continue;
                        }
                        seen.insert(id);
                        bots.push_back(entry);
                    }
                }
                if (bots.empty()) {
                    continue;
                }
                const std::string name = wave_name(wave, wi)
                    + (plays > 1 ? " (play " + std::to_string(play + 1) + "/"
                                       + std::to_string(plays) + ")"
                                 : "")
                    + " \xc2\xb7 group " + std::to_string(gi + 1);
                out.push_back(json{{"wave", wi}, {"group", gi}, {"play", play},
                    {"name", name}, {"bots", bots}, {"newWave", first}});
                first = false;
            }
        }
    }
    return out;
}

const json* wave_trade_missing(const json& drill, const std::string& bot_id,
    const json& group_bots)
{
    const json* item = nullptr;
    for (const auto& candidate : drill["items"]) {
        if (text(candidate, "id") == bot_id) {
            item = &candidate;
            break;
        }
    }
    if (!item) {
        return nullptr;
    }
    const json* target = trade_target(drill, *item);
    if (!target) {
        return nullptr;
    }
    for (const auto& entry : group_bots) {
        if (text(entry, "bot") == text(*target, "id")) {
            return nullptr;
        }
    }
    return target;
}

json wave_coming(const json& drill, const std::string& bot_id, const json& group_bots)
{
    const json* item = nullptr;
    for (const auto& candidate : drill["items"]) {
        if (text(candidate, "id") == bot_id) {
            item = &candidate;
            break;
        }
    }
    if (!item || !trade_target(drill, *item) || wave_trade_missing(drill, bot_id, group_bots)) {
        return json{{"first", true}, {"n", 1}};
    }
    const bool start = flag(*item, "tradeStart", false);
    return json{{"first", start}, {"n", (start ? 1 : 0) + 1}};
}

json with_floors(const json& bot, const StudioFloor& floor_at)
{
    if (!floor_at) {
        return bot;
    }
    // Port: drill.js withFloors @f74986c. The bot and every route point take the
    // map's floor height at their x, z.
    json result = bot;
    result["y"] = ground_at(floor_at, number(bot, "x", 0.0), number(bot, "z", 0.0),
        number(bot, "y", 0.0));
    if (bot.contains("route") && bot["route"].is_array()) {
        for (auto& point : result["route"]) {
            if (!point.is_object()) {
                continue;
            }
            point["y"] = ground_at(floor_at, number(point, "x", 0.0),
                number(point, "z", 0.0), number(point, "y", 0.0));
        }
    }
    return result;
}

json random_spot_dispatcher(const json& source, long n, const json& drill,
    const ScenePoint& start, const json* trade, Stream& random, const StudioFloor& floor_at)
{
    const bool clear = text(drill["round"], "goal") == "clear";
    json item = source;
    const auto trigger = !trade && item.contains("trigger") && item["trigger"].is_object()
        ? item["trigger"]
        : json(nullptr);
    if (trade) {
        item["back"] = false;
        item["trigger"] = nullptr;
    }
    const auto modes = text(item, "move") == "peek" ? peek_modes(item) : std::vector<Vec2>{{1, 0}};
    json actors = json::array();
    json routes = json::array();
    long v = 0;
    const auto spots = spots_with_zones(item, start, drill, random, floor_at);
    for (std::size_t g = 0; g < spots.size(); ++g) {
        for (const auto& mode : modes) {
            json bot = item;
            bot["x"] = spots[g]["x"];
            bot["y"] = spots[g]["y"];
            bot["z"] = spots[g]["z"];
            if (spots[g].contains("route")) {
                bot["route"] = spots[g]["route"];
            }
            if (spots[g].contains("peekWidth") && spots[g]["peekWidth"].is_number()) {
                bot["peekWidth"] = spots[g]["peekWidth"];
            }
            const auto spot_fields = dot_spot_fields(item, spots[g]);
            for (const auto& [key, value] : spot_fields.items()) {
                bot[key] = value;
            }
            bot["peekStrafe"] = !(mode.x == 0.0);
            bot = with_floors(bot, floor_at);
            const std::string id = "actor-" + std::to_string(n)
                + (v > 0 ? "-spot" + std::to_string(v + 1) : "");
            ++v;
            const auto actor = bot_template(bot, drill, id, item_name(drill, source), start,
                true, random);
            actors.push_back(actor);
            json route{{"templateId", id}, {"streak", json::array({1, 1})}};
            if (modes.size() > 1) {
                route["group"] = g;
            }
            const auto move = text(bot, "move");
            if (move == "still" || move == "strafe") {
                const bool fixed = bot.contains("facing") && bot["facing"].is_number();
                const double facing = fixed ? rad(number(bot, "facing", 0.0))
                                            : yaw_to(bot, start);
                route["at"] = point_json(number(bot, "x", 0.0), number(bot, "y", 0.0),
                    number(bot, "z", 0.0));
                route["rotationY"] = r2(facing + 3.14159265358979323846);
            } else if (const auto fixed = fixed_yaw(bot)) {
                route["rotationY"] = r2(rad(*fixed) + 3.14159265358979323846);
            }
            if (move == "still") {
                route["point"] = true;
            }
            if (move == "copycat" || move == "mirror") {
                for (const auto& behavior : actor["behaviors"]) {
                    if (text(behavior, "kind") == "replay") {
                        route["at"] = point_json(behavior["frames"][0], behavior["frames"][1],
                            behavior["frames"][2]);
                        route["point"] = true;
                        break;
                    }
                }
            }
            routes.push_back(route);
        }
    }
    const bool peek = text(item, "move") == "peek";
    const double lo = peek ? std::max(0.2, number_in(item, "coverWait", 1.0))
                           : std::max(0.0, number_in(item, "backAfter", 1.5));
    const double extra = peek
        ? clamp(number_in(item, "randomWait", 0.0), 0.0, 10.0)
        : (lo > 0 ? 0.3 : 0.0);
    std::set<std::string> groups;
    for (std::size_t i = 0; i < routes.size(); ++i) {
        groups.insert(routes[i].contains("group") ? routes[i]["group"].dump()
                                                  : "r" + std::to_string(i));
    }
    json dispatcher{{"id", "dispatcher-" + std::to_string(n)}, {"name", item_name(drill, source)},
        {"routes", routes}, {"order", groups.size() > 1 ? "random" : "sequence"},
        {"maxAlive", 1}, {"interval", json::array({r2(lo), r2(lo + extra)})},
        {"faceTarget", !fixed_yaw(item).has_value()}};
    if (peek && flag(item, "back", true) && !clear) {
        const double back = std::max(0.0, number_in(item, "backAfter", 1.5));
        dispatcher["killDelay"] =
            json::array({r2(back), r2(back + (back > 0 ? 0.3 : 0.0))});
    }
    if (trade) {
        for (const auto& [key, value] : trade->items()) {
            dispatcher[key] = value;
        }
        return json{{"dispatcher", dispatcher}, {"actors", actors}};
    }
    if (text(item, "move") == "copycat" && trigger.is_null()) {
        const double delay = r2(std::max(0.05, number_in(item, "delay", 0.0)));
        dispatcher["firstDelay"] = json::array({delay, delay});
    }
    if (!trigger.is_null()) {
        const double delay = r2(std::max(0.05, number_in(item, "delay", 0.0)));
        dispatcher["trigger"] = json{{"a", point2_json(number(trigger["a"], "x", 0.0),
                                            number(trigger["a"], "z", 0.0))},
            {"b", point2_json(number(trigger["b"], "x", 0.0), number(trigger["b"], "z", 0.0))}};
        dispatcher["spawnDelay"] = json::array({delay, delay});
    }
    if (clear || !flag(item, "back", true)) {
        dispatcher["total"] = 1;
    }
    return json{{"dispatcher", dispatcher}, {"actors", actors}};
}

json wave_dispatcher(const json& item, long n, const json& drill, const ScenePoint& start,
    const json* trade, Stream& random, const StudioFloor& floor_at)
{
    json copy = item;
    copy["back"] = false;
    copy["trigger"] = nullptr;
    copy["tradeOf"] = nullptr;
    copy["randomWait"] = 0;
    copy["waveOnce"] = true;
    auto result = random_spot_dispatcher(copy, n, drill, start, nullptr, random, floor_at);
    auto& dispatcher = result["dispatcher"];
    for (const auto* key : {"total", "killDelay", "firstDelay", "trigger", "spawnDelay",
             "afterKill", "afterKillFirst"}) {
        dispatcher.erase(key);
    }
    dispatcher["interval"] = json::array({0, 0});
    dispatcher["wave"] = true;
    if (trade) {
        for (const auto& [key, value] : trade->items()) {
            dispatcher[key] = value;
        }
    }
    return result;
}

double yaw_to(const json& from, const ScenePoint& start)
{
    return std::atan2(-(start.x - number(from, "x", 0.0)), -(start.z - number(from, "z", 0.0)));
}

double yaw_to_point(const json& from, const json& to)
{
    return std::atan2(-(number(to, "x", 0.0) - number(from, "x", 0.0)),
        -(number(to, "z", 0.0) - number(from, "z", 0.0)));
}

json game_block(const json& block, const std::string& id, double base_y)
{
    static const std::map<std::string, std::string> shapes{{"box", "box"}, {"floor", "box"},
        {"ramp", "ramp"}, {"stairs", "stairs"}, {"window", "opening"}, {"door", "opening"},
        {"pillar", "cylinder"}, {"room", "hollow"}};
    const auto shape = text(block, "shape");
    const auto mapped = shapes.find(shape) != shapes.end() ? shapes.at(shape) : std::string("box");
    const double w = std::max(0.05, number(block, "w", 2.0));
    const double h = std::max(0.05, number(block, "h", 1.2));
    const double d = std::max(0.05, number(block, "d", 2.0));
    json result{{"id", id}, {"shape", mapped},
        {"position", point_json(number(block, "x", 0.0),
                         base_y + number_in(block, "lift", 0.0) + h / 2.0,
                         number(block, "z", 0.0))},
        {"rotationY", r2(rad(number_in(block, "turn", 0.0)))},
        {"size", point_json(shape == "pillar" ? w : w, h, shape == "pillar" ? w : d)},
        {"color", text(block, "color", "#6b7280")}, {"collidable", true}};
    if (shape == "stairs") {
        result["steps"] = static_cast<long>(std::max(2.0, std::min(400.0, js_round(h / 0.25))));
    }
    if (shape == "window") {
        result["hole"] = json{{"width", r2(w * 0.75)}, {"height", r2(h * 0.4)},
            {"offsetX", 0}, {"offsetY", r2(h / 30.0)}};
    }
    if (shape == "door") {
        const double dh = r2(h * (2.2 / 3.0));
        result["hole"] = json{{"width", r2(w * 0.35)}, {"height", dh}, {"offsetX", 0},
            {"offsetY", r2((dh - h) / 2.0)}};
    }
    if (shape == "room") {
        result["thickness"] = 0.3;
        const auto open = text(block, "open", "front");
        if (!open.empty() && open != "none") {
            static const std::map<std::string, std::string> faces{{"front", "pz"},
                {"back", "nz"}, {"left", "nx"}, {"right", "px"}};
            if (faces.contains(open)) {
                result["openFaces"] = json::array({faces.at(open)});
            }
        }
    }
    return result;
}

void lift_dots(json& doc)
{
    std::map<std::string, double> lift;
    for (auto& actor : doc["actors"]) {
        if (actor.contains("__dotLift")) {
            lift[text(actor, "id")] = actor["__dotLift"].get<double>();
            actor.erase("__dotLift");
        }
    }
    if (lift.empty()) {
        return;
    }
    const auto up = [](json& point, double amount) {
        if (point.is_object() && point.contains("y") && point["y"].is_number()) {
            point["y"] = r2(point["y"].get<double>() + amount);
        }
    };
    for (auto& actor : doc["actors"]) {
        const auto found = lift.find(text(actor, "id"));
        if (found == lift.end()) {
            continue;
        }
        const double amount = found->second;
        for (auto& behavior : actor["behaviors"]) {
            if (behavior.contains("waypoints") && behavior["waypoints"].is_array()) {
                for (auto& point : behavior["waypoints"]) {
                    up(point, amount);
                }
            }
            if (text(behavior, "kind") == "replay" && behavior.contains("frames")) {
                auto& frames = behavior["frames"];
                for (std::size_t i = 1; i < frames.size();
                     i += static_cast<std::size_t>(track_stride)) {
                    frames[i] = r2(frames[i].get<double>() + amount);
                }
            }
        }
    }
    for (auto& spawner : doc["spawners"]) {
        const auto found = lift.find(text(spawner, "actorTemplateId"));
        if (found == lift.end()) {
            continue;
        }
        const bool snap = flag(spawner, "groundSnap", false);
        up(spawner["position"], snap ? found->second - 0.3 : found->second);
        spawner["groundSnap"] = false;
    }
    if (doc.contains("dispatchers")) {
        for (auto& dispatcher : doc["dispatchers"]) {
            if (!dispatcher.contains("routes")) {
                continue;
            }
            for (auto& route : dispatcher["routes"]) {
                const auto found = lift.find(text(route, "templateId"));
                if (found != lift.end() && route.contains("at")) {
                    up(route["at"], found->second);
                }
            }
        }
    }
}

// Exposed through studio_detail: the raw doc and lobby category.
json compile_doc(const json& source, std::uint64_t seed, std::string& type,
    const StudioFloor& floor_at)
{
    json drill = source;
    if (!drill.contains("items") || !drill["items"].is_array()) {
        drill["items"] = json::array();
    }
    if (!drill.contains("round") || !drill["round"].is_object()) {
        drill["round"] = json{{"goal", "score"}, {"time", 60}, {"weapon", "vandal"}};
    }
    if (!drill.contains("start") || !drill["start"].is_object()) {
        drill["start"] = json{{"x", 0}, {"y", 0}, {"z", 8}, {"facing", 0}};
    }
    Stream random(seed);
    const bool on_map = text(drill, "place", "range") != "range";
    const auto& round = drill["round"];
    const ScenePoint start{number(drill["start"], "x", 0.0),
        number_in(drill["start"], "y", 0.0), number(drill["start"], "z", 0.0)};
    json doc{{"schemaVersion", 2},
        {"meta", json{{"id", "studio-" + text(drill, "code", "new")},
                     {"name", text(drill, "name", "My drill")},
                     {"seed", static_cast<long long>(seed % 2000000000ULL
                                  == 0 ? 1 : seed % 2000000000ULL)},
                     {"createdAt", 0}}},
        {"environment",
            on_map
                ? json{{"skyColor", "#111820"}, {"fogNear", 14}, {"fogFar", 33},
                      {"ambientIntensity", 2}, {"keyLightIntensity", 3},
                      {"fogEnabled", false}, {"map", text(drill, "place", "range")}}
                : json{{"skyColor", arena_color(drill, "sky")}, {"fogNear", 30},
                      {"fogFar", 90}, {"ambientIntensity", 1}, {"keyLightIntensity", 1},
                      {"lightingVersion", 2}, {"fogEnabled", false},
                      {"studioArenaSize", arena_span(drill)}}},
        {"blocks", on_map ? json::array() : arena_blocks(drill)},
        {"playerSpawn", json{{"position", point_json(start.x, start.y, start.z)},
                           {"yaw", r2(rad(number_in(drill["start"], "facing", 0.0)))}}},
        {"spawners", json::array()},
        {"actors", json::array()},
        {"rules", json{{"duration", clamp(number(round, "time", 60.0), 5.0, 1800.0)},
                     {"scoring", text(round, "goal") == "track" ? "tracking" : "clicking"},
                     {"weapon", text(round, "weapon", "vandal")},
                     {"playerMovable", flag(round, "move", false)},
                     {"fireMode",
                         text(round, "goal") == "track" || flag(round, "auto", true)
                             ? "hold"
                             : "single"}}}};
    if (drill["start"].contains("spots") && drill["start"]["spots"].is_array()
        && !drill["start"]["spots"].empty()) {
        json spawns = json::array();
        for (const auto& spot : drill["start"]["spots"]) {
            spawns.push_back(json{{"position", point_json(number(spot, "x", 0.0),
                                            number_in(spot, "y", 0.0), number(spot, "z", 0.0))},
                {"yaw", r2(rad(number_in(spot, "facing",
                                   number_in(drill["start"], "facing", 0.0))))}});
        }
        doc["playerSpawns"] = spawns;
    }
    if (text(round, "goal") == "track") {
        doc["rules"]["targetsInvincible"] = true;
    }
    if (flag(round, "die", false)) {
        doc["rules"]["playerDeath"] = "endRound";
    }
    const bool heal = flag(round, "heal", false);
    if (heal) {
        doc["rules"]["healOnKill"] = true;
        const long hp = static_cast<long>(js_round(number_in(round, "healHp", 0.0)));
        if (hp > 0 && hp < 100) {
            doc["rules"]["healAmount"] = hp;
        }
    }
    const bool has_shield = round.contains("shield") && round["shield"].is_boolean();
    const bool shield = has_shield ? round["shield"].get<bool>() : heal;
    if (shield || heal) {
        doc["rules"]["shieldOnKill"] = shield;
    }
    if (shield) {
        const long sa = static_cast<long>(js_round(number_in(round, "shieldAmt", 0.0)));
        if (sa > 0 && sa < 50) {
            doc["rules"]["shieldAmount"] = sa;
        }
    }
    if (flag(round, "ammo", false)) {
        doc["rules"]["limitedAmmo"] = true;
    }
    const auto dodge = text(round, "dodge");
    if (dodge == "basic") {
        doc["rules"]["moveDodge"] = false;
    } else if (round.contains("dodgeAdad") && round["dodgeAdad"].is_boolean()
        && !round["dodgeAdad"].get<bool>()) {
        doc["rules"]["moveDodgeAdad"] = false;
    } else {
        const auto num = [&](std::string_view key) -> std::optional<double> {
            if (round.contains(key) && round[key].is_number()
                && std::isfinite(round[key].get<double>())) {
                return round[key].get<double>();
            }
            return std::nullopt;
        };
        if (const auto v = num("adadMiss"); v && *v != 50) {
            doc["rules"]["adadMiss"] = clamp(*v / 100.0, 0.0, 1.0);
        }
        if (const auto v = num("adadWin")) {
            doc["rules"]["adadWindow"] = clamp(*v, 0.01, 0.5);
        }
        if (const auto v = num("adadGap"); v && *v != 0.15) {
            doc["rules"]["adadGap"] = clamp(*v, 0.05, 0.4);
        }
        if (flag(round, "adadHeads", false)) {
            doc["rules"]["adadHeads"] = true;
        }
        if (const auto v = num("dashHits"); v && *v != 1) {
            doc["rules"]["dashMaxHits"] =
                clamp(js_round(*v), 0.0, 4.0);
        }
        if (const auto v = num("dashLand"); v && *v != 50) {
            doc["rules"]["dashLand"] = clamp(*v / 100.0, 0.0, 1.0);
        }
        if (round.contains("dodgeDash") && round["dodgeDash"].is_boolean()
            && !round["dodgeDash"].get<bool>()) {
            doc["rules"]["moveDodgeDash"] = false;
        }
    }
    if (text(round, "goal") == "clear") {
        double count = 0;
        for (const auto& item : drill["items"]) {
            if (text(item, "kind") == "bot") {
                count += 1;
            } else if (text(item, "kind") == "targets") {
                count += number(item, "count", 1.0);
            }
        }
        doc["rules"]["moment"] = json{{"parSeconds",
            std::max(1.0, js_round(number(round, "par", 0.0) > 0
                                          ? number(round, "par", 0.0)
                                          : std::max(3.0, count * 2.5)))}};
    }

    const auto plans = wave_plans(drill);
    std::set<std::string> wave_bots;
    for (const auto& plan_row : plans) {
        for (const auto& entry : plan_row["bots"]) {
            wave_bots.insert(text(entry, "bot"));
        }
    }
    const bool one_by_one = text(round, "order", "together") != "together"
        && text(round, "order") != "waves" && text(round, "goal") != "track";
    json routes = json::array();
    json own_dispatchers = json::array();
    json extra_actors = json::array();
    long turn_bots = 0;
    std::map<std::string, long> item_index;
    for (std::size_t i = 0; i < drill["items"].size(); ++i) {
        item_index[text(drill["items"][i], "id")] = static_cast<long>(i + 1);
    }
    long n = 0;
    for (const auto& item : drill["items"]) {
        ++n;
        const auto kind = text(item, "kind");
        if (kind == "wall") {
            const double y = number_in(item, "y", 0.0);
            json block{{"id", "wall-" + std::to_string(n)}, {"shape", "box"},
                {"position", point_json(number(item, "x", 0.0),
                                 y + number(item, "height", 2.0) / 2.0,
                                 number(item, "z", 0.0))},
                {"rotationY", r2(rad(number_in(item, "turn", 0.0)))},
                {"size", point_json(std::max(0.05, number(item, "length", 4.0)),
                            std::max(0.05, number(item, "height", 2.0)),
                            item.contains("depth") && item["depth"].is_number()
                                ? std::max(0.05, item["depth"].get<double>())
                                : 0.3)},
                {"color", "#59606b"}, {"collidable", true}};
            if (flag(item, "invisible", false)) {
                block["bulletCollidable"] = false;
                block["transparent"] = true;
            } else {
                const auto surface = surface_for(drill, &item, false);
                for (const auto& [key, value] : surface.items()) {
                    block[key] = value;
                }
            }
            doc["blocks"].push_back(block);
        } else if (kind == "block") {
            json block = game_block(item, "block-" + std::to_string(n),
                number_in(item, "y", 0.0));
            if (flag(item, "invisible", false)) {
                block["bulletCollidable"] = false;
                block["transparent"] = true;
            } else {
                const auto surface =
                    surface_for(drill, &item, text(item, "shape") == "floor");
                for (const auto& [key, value] : surface.items()) {
                    block[key] = value;
                }
            }
            doc["blocks"].push_back(block);
        } else if (kind == "smoke") {
            const double lift = clamp(number_in(item, "height", 0.0), 0.0, 30.0);
            const double life = clamp(number_in(item, "life", 0.0), 0.0, 1800.0);
            json prop{{"kind", "smoke"}, {"id", "smoke-" + std::to_string(n)},
                {"position", point_json(number(item, "x", 0.0),
                                 number_in(item, "y", 0.0) + lift,
                                 number(item, "z", 0.0))},
                {"agent", "omen"}, {"at", std::max(0.0, number(item, "at", 0.0))}};
            if (life > 0) {
                prop["life"] = r2(life);
            }
            if (!doc.contains("props")) {
                doc["props"] = json::array();
            }
            doc["props"].push_back(prop);
        } else if (kind == "targets") {
            const std::string id = "actor-" + std::to_string(n);
            doc["actors"].push_back(target_template(item, drill, id));
            const double y = number_in(item, "y", 0.0) + number_in(item, "lift", 1.6);
            const double facing = yaw_to(item, start);
            doc["spawners"].push_back(json{{"id", "spawner-" + std::to_string(n)},
                {"name", item_name(drill, item)}, {"kind", "area"},
                {"actorTemplateId", id},
                {"position", point_json(number(item, "x", 0.0), y, number(item, "z", 0.0))},
                {"size", point_json(std::max(0.0, number(item, "width", 6.0)),
                            std::max(0.0, number(item, "height", 2.5)), 0)},
                {"rotationY", r2(facing)}, {"faceTarget", true},
                {"maxAlive", static_cast<long>(std::max(1.0, js_round(number(item, "count", 1.0))))},
                {"spawnDelay", json::array({0.05, 0.2})}, {"minAngularGap", 2},
                {"minAngularGapFromPrevious", 4}});
        } else if (kind == "bot") {
            const std::string id = "actor-" + std::to_string(n);
            json bot = with_floors(item, floor_at);
            const auto wave_found = wave_bots.find(text(item, "id"));
            if (wave_found != wave_bots.end()) {
                const json* tt = trade_target(drill, item);
                const auto tk = tt ? item_index.find(text(*tt, "id")) : item_index.end();
                const double tlo = clamp(number_in(item, "tradeMin", 0.3), 0.0, 5.0);
                const double thi = clamp(number_in(item, "tradeMax", 1.0), tlo, 5.0);
                json trade;
                if (tt && tk != item_index.end()) {
                    json after = json::array({"actor-" + std::to_string(tk->second)});
                    for (int v = 0; v < 63; ++v) {
                        after.push_back("actor-" + std::to_string(tk->second) + "-spot"
                            + std::to_string(v + 2));
                    }
                    // waves-trade-start-v1: upstream maps the trade delay onto the
                    // dispatcher's spawnDelay and points tradeD at the partner.
                    trade = json{{"afterKill", after},
                        {"spawnDelay", json::array({r2(tlo), r2(thi)})},
                        {"tradeD", "dispatcher-" + std::to_string(tk->second)}};
                }
                auto result = wave_dispatcher(item, n, drill, start,
                    trade.is_null() ? nullptr : &trade, random, floor_at);
                own_dispatchers.push_back(result["dispatcher"]);
                for (const auto& actor : result["actors"]) {
                    extra_actors.push_back(actor);
                }
                continue;
            }
            const json* trades = trade_target(drill, item);
            if (trades) {
                json tb = bot;
                tb["back"] = false;
                tb["trigger"] = nullptr;
                const auto tpl = bot_template(tb, drill, id, item_name(drill, item), start, true,
                    random);
                doc["actors"].push_back(tpl);
                json t_first = tb.contains("route") ? tb["route"][0]
                                                    : json{{"x", number(tb, "x", 0.0)},
                                                          {"y", number(tb, "y", 0.0)},
                                                          {"z", number(tb, "z", 0.0)}};
                const bool t_fixed = fixed_yaw(tb).has_value();
                const double t_facing = (t_fixed ? rad(*fixed_yaw(tb)) : yaw_to(t_first, start))
                    + 3.14159265358979323846;
                const auto k = item_index.find(text(*trades, "id"));
                const double lo = clamp(number_in(item, "tradeMin", 0.3), 0.0, 5.0);
                const double hi = clamp(number_in(item, "tradeMax", 1.0), lo, 5.0);
                json after_kill = json::array(
                    {"actor-" + std::to_string(k != item_index.end() ? k->second : 0)});
                if (k != item_index.end()) {
                    for (int v = 0; v < 63; ++v) {
                        after_kill.push_back("actor-" + std::to_string(k->second) + "-spot"
                            + std::to_string(v + 2));
                    }
                }
                const double s_lo = clamp(number_in(item, "tradeStartMin", 0.0), 0.0, 15.0);
                const double s_hi = clamp(number_in(item, "tradeStartMax", 0.0), s_lo, 15.0);
                json first;
                if (flag(item, "tradeStart", false)) {
                    first = s_hi > 0 ? json{{"afterKillFirst", json::array({r2(s_lo), r2(s_hi)})}}
                                     : json{{"afterKillFirst", true}};
                }
                if (uses_own_dispatcher(item)) {
                    doc["actors"].erase(doc["actors"].size() - 1);
                    // randomSpotDispatcher spreads trade.first at the top level and
                    // writes the trade delay as spawnDelay (drill.js 1489).
                    json trade{{"afterKill", after_kill},
                        {"spawnDelay", json::array({r2(lo), r2(hi)})}};
                    if (!first.is_null()) {
                        for (const auto& [key, value] : first.items()) {
                            trade[key] = value;
                        }
                    }
                    auto result = random_spot_dispatcher(item, n, drill, start, &trade, random,
                        floor_at);
                    own_dispatchers.push_back(result["dispatcher"]);
                    for (const auto& actor : result["actors"]) {
                        extra_actors.push_back(actor);
                    }
                    continue;
                }
                json spawner{{"id", "spawner-" + std::to_string(n)},
                    {"name", item_name(drill, item)}, {"kind", "area"},
                    {"actorTemplateId", id},
                    {"position", point_json(number(t_first, "x", 0.0),
                                     number(t_first, "y", 0.0) + 0.3,
                                     number(t_first, "z", 0.0))},
                    {"size", point_json(0, 0, 0)}, {"rotationY", r2(t_facing)},
                    {"faceTarget", !t_fixed}, {"groundSnap", true}, {"maxAlive", 1},
                    {"spawnDelay", json::array({r2(lo), r2(hi)})}, {"afterKill", after_kill}};
                if (!first.is_null()) {
                    for (const auto& [key, value] : first.items()) {
                        spawner[key] = value;
                    }
                }
                if (zone_spawner(item)) {
                    spawner["size"] = point_json(
                        std::max(0.0, number(item["zone"], "w", 0.0)), 0,
                        std::max(0.0, number(item["zone"], "d", 0.0)));
                    spawner["rotationY"] =
                        r2(t_facing - rad(zone_turn(item)));
                }
                doc["spawners"].push_back(spawner);
                continue;
            }
            const bool flash_on = item.contains("flash") && item["flash"].is_object()
                && flag(item["flash"], "on", false);
            const bool turn_taker = one_by_one && !(item.contains("trigger") && item["trigger"].is_object())
                && !(text(bot, "move") == "patrol" && !flash_on)
                && text(bot, "move") != "copycat" && text(bot, "move") != "mirror";
            if (!turn_taker && uses_own_dispatcher(item)) {
                auto result = random_spot_dispatcher(item, n, drill, start, nullptr, random,
                    floor_at);
                own_dispatchers.push_back(result["dispatcher"]);
                for (const auto& actor : result["actors"]) {
                    extra_actors.push_back(actor);
                }
                continue;
            }
            const bool random_peek = text(item, "move") == "peek"
                && item.contains("peekStrafe") && item["peekStrafe"].is_string()
                && item["peekStrafe"].get<std::string>() == "random";
            const auto spots = bot_spots(item);
            if (turn_taker && (spots.size() > 1 || zone_has(item) || random_peek)) {
                json spot_list = spots;
                if (zone_has(item)) {
                    spot_list = json::array();
                    for (const auto& spot : spots) {
                        json one = item;
                        one["spots"] = json::array();
                        one["x"] = number(spot, "x", 0.0);
                        one["y"] = number(spot, "y", 0.0);
                        one["z"] = number(spot, "z", 0.0);
                        if (spot.contains("route")) {
                            one["route"] = spot["route"];
                        }
                        const auto spot_fields = dot_spot_fields(item, spot);
                        for (const auto& [key, value] : spot_fields.items()) {
                            one[key] = value;
                        }
                        const auto sampled = spots_with_zones(one, start, drill, random,
                            floor_at);
                        if (!sampled.empty()) {
                            const auto pick_index = static_cast<std::size_t>(
                                std::min<double>(sampled.size() - 1,
                                    std::floor(random.next() * sampled.size())));
                            spot_list.push_back(sampled[pick_index]);
                        }
                    }
                }
                const auto modes = text(item, "move") == "peek"
                    ? peek_modes(item)
                    : std::vector<Vec2>{{1, 0}};
                json ways = json::array();
                for (std::size_t g = 0; g < spot_list.size(); ++g) {
                    for (const auto& mode : modes) {
                        ways.push_back(json{{"spot", spot_list[g]}, {"g", g},
                            {"mode", mode.x != 0.0}});
                    }
                }
                json pick = json::array();
                for (std::size_t v = 0; v < ways.size(); ++v) {
                    json sb = item;
                    const auto& spot = ways[v]["spot"];
                    sb["x"] = spot["x"];
                    sb["y"] = spot["y"];
                    sb["z"] = spot["z"];
                    if (spot.contains("route")) {
                        sb["route"] = spot["route"];
                    }
                    if (spot.contains("peekWidth") && spot["peekWidth"].is_number()) {
                        sb["peekWidth"] = spot["peekWidth"];
                    }
                    const auto spot_fields = dot_spot_fields(item, spot);
                    for (const auto& [key, value] : spot_fields.items()) {
                        sb[key] = value;
                    }
                    sb["peekStrafe"] = ways[v]["mode"];
                    sb = with_floors(sb, floor_at);
                    const std::string tid = v ? id + "-spot" + std::to_string(v + 1) : id;
                    doc["actors"].push_back(bot_template(sb, drill, tid, item_name(drill, item),
                        start, true, random));
                    const bool fixed_v = fixed_yaw(sb).has_value();
                    json route{{"templateId", tid}, {"streak", json::array({1, 1})}};
                    if (modes.size() > 1) {
                        route["group"] = id + ":" + std::to_string(ways[v]["g"].get<long>());
                    }
                    const auto move = text(sb, "move");
                    if (move == "still" || move == "strafe") {
                        const double facing = fixed_v ? rad(number(sb, "facing", 0.0))
                                                      : yaw_to(sb, start);
                        route["at"] = point_json(number(sb, "x", 0.0),
                            number(sb, "y", 0.0), number(sb, "z", 0.0));
                        route["rotationY"] = r2(facing + 3.14159265358979323846);
                    } else if (const auto fixed = fixed_yaw(sb)) {
                        route["rotationY"] = r2(rad(*fixed) + 3.14159265358979323846);
                    }
                    if (fixed_v) {
                        route["fixed"] = true;
                    }
                    if (move == "still") {
                        route["point"] = true;
                    }
                    pick.push_back(route);
                }
                if (text(round, "goal") == "clear") {
                    routes.push_back(pick[static_cast<std::size_t>(
                        std::min<double>(pick.size() - 1, std::floor(random.next() * pick.size())))]);
                } else {
                    for (const auto& route : pick) {
                        routes.push_back(route);
                    }
                }
                ++turn_bots;
                continue;
            }
            const auto tpl = bot_template(bot, drill, id, item_name(drill, item), start,
                turn_taker, random);
            doc["actors"].push_back(tpl);
            json first;
            for (const auto& behavior : tpl["behaviors"]) {
                if (text(behavior, "kind") == "replay") {
                    first = json{{"x", behavior["frames"][0]},
                        {"y", behavior["frames"][1].get<double>() - 0.3},
                        {"z", behavior["frames"][2]}};
                    break;
                }
            }
            if (first.is_null()) {
                first = bot.contains("route") ? bot["route"][0]
                                              : json{{"x", number(bot, "x", 0.0)},
                                                    {"y", number(bot, "y", 0.0)},
                                                    {"z", number(bot, "z", 0.0)}};
            }
            const bool fixed = fixed_yaw(bot).has_value();
            const double facing = (fixed ? rad(*fixed_yaw(bot)) : yaw_to(first, start))
                + 3.14159265358979323846;
            if (turn_taker) {
                json route{{"templateId", id}, {"streak", json::array({1, 1})}};
                const auto move = text(bot, "move");
                if (move == "still" || move == "strafe") {
                    route["at"] = point_json(number(bot, "x", 0.0), number(bot, "y", 0.0),
                        number(bot, "z", 0.0));
                    route["rotationY"] = r2(facing);
                } else if (fixed) {
                    route["rotationY"] = r2(facing);
                }
                if (fixed) {
                    route["fixed"] = true;
                }
                if (move == "still") {
                    route["point"] = true;
                }
                routes.push_back(route);
                ++turn_bots;
            } else {
                const bool has_run = !first.is_null()
                    && (text(bot, "move") == "copycat" || text(bot, "move") == "mirror");
                const double delay = r2(std::max(0.05, number_in(item, "delay", 0.0)));
                json spawner{{"id", "spawner-" + std::to_string(n)},
                    {"name", item_name(drill, item)}, {"kind", "area"},
                    {"actorTemplateId", id},
                    {"position", point_json(number(first, "x", 0.0),
                                     number(first, "y", 0.0) + 0.3,
                                     number(first, "z", 0.0))},
                    {"size", point_json(0, 0, 0)}, {"rotationY", r2(facing)},
                    {"faceTarget", !fixed}, {"groundSnap", !has_run}, {"maxAlive", 1},
                    {"spawnDelay", json::array({delay, delay})}};
                if (zone_spawner(item)) {
                    spawner["size"] = point_json(
                        std::max(0.0, number(item["zone"], "w", 0.0)), 0,
                        std::max(0.0, number(item["zone"], "d", 0.0)));
                    spawner["minAngularGapFromPrevious"] = 3;
                    spawner["rotationY"] = r2(facing - rad(zone_turn(item)));
                }
                if (item.contains("trigger") && item["trigger"].is_object()) {
                    spawner["trigger"] = json{
                        {"a", point2_json(number(item["trigger"]["a"], "x", 0.0),
                                  number(item["trigger"]["a"], "z", 0.0))},
                        {"b", point2_json(number(item["trigger"]["b"], "x", 0.0),
                                  number(item["trigger"]["b"], "z", 0.0))}};
                }
                doc["spawners"].push_back(spawner);
            }
        }
    }
    if (!routes.empty()) {
        const bool clear = text(round, "goal") == "clear";
        json dispatcher{{"id", "dispatcher-1"}, {"name", "One at a time"},
            {"routes", routes},
            {"order", text(round, "order") == "inOrder" ? "sequence" : "shuffle"},
            {"maxAlive", static_cast<long>(std::max(1.0, std::min(static_cast<double>(turn_bots),
                                      std::max(1.0, js_round(number(round, "atOnce", 1.0))))))},
            {"interval", json::array({r2(number(round, "gap", 1.0)),
                            r2(number(round, "gap", 1.0)
                                + (number(round, "gap", 1.0) > 0 ? 0.5 : 0.0))})},
            {"faceTarget", true}};
        if (text(round, "order") != "inOrder") {
            dispatcher["repeat"] = true;
        }
        bool any_fixed = false;
        for (const auto& route : routes) {
            if (flag(route, "fixed", false)) {
                any_fixed = true;
            }
        }
        dispatcher["faceTarget"] = !any_fixed;
        if (clear) {
            dispatcher["total"] = turn_bots;
        }
        for (auto& route : routes) {
            route.erase("fixed");
        }
        doc["dispatchers"] = json::array({dispatcher});
    }
    if (!own_dispatchers.empty()) {
        if (!doc.contains("dispatchers")) {
            doc["dispatchers"] = json::array();
        }
        for (const auto& dispatcher : own_dispatchers) {
            doc["dispatchers"].push_back(dispatcher);
        }
        for (const auto& actor : extra_actors) {
            doc["actors"].push_back(actor);
        }
    }
    if (!plans.empty()) {
        if (!round.contains("waves") || !round["waves"].is_object()) {
            return doc;
        }
        const auto& w = round["waves"];
        const auto num = [&](std::string_view key, double low, double high, double fallback) {
            return r2(clamp(number_in(w, key, fallback), low, high));
        };
        const double first_gap = num("first", 0.0, 30.0, 1.0);
        const double pause = w.contains("pause") ? num("pause", 0.0, 30.0, 2.0)
                                                 : num("gap", 0.0, 30.0, 2.0);
        const double group_pause = num("groupPause", 0.0, 30.0, 0.5);
        std::set<std::string> wave_numbers;
        for (const auto& plan_row : plans) {
            wave_numbers.insert(plan_row["wave"].dump());
        }
        json wave_doc{{"order", "sequence"}, {"first", first_gap},
            {"gap", json::array({pause, pause})}, {"limit", 0},
            {"count", flag(w, "repeat", false) ? 0 : static_cast<long>(plans.size())}};
        if (!flag(w, "repeat", false)) {
            wave_doc["endRound"] = true;
        }
        wave_doc["hp"] = flag(w, "hp", true);
        if (flag(w, "hp", true) && number_in(w, "hpAmount", 0.0) >= 10
            && number_in(w, "hpAmount", 0.0) < 100) {
            wave_doc["hpAmount"] = static_cast<long>(js_round(number(w, "hpAmount", 0.0)));
        }
        wave_doc["ammo"] = flag(w, "ammo", true);
        wave_doc["total"] = static_cast<long>(wave_numbers.size());
        json wave_plans_json = json::array();
        const auto all_waves = wave_list(drill);
        for (const auto& plan_row : plans) {
            const long wave_index = plan_row["wave"].get<long>();
            const long play_index = plan_row["play"].get<long>();
            std::vector<std::size_t> same_plan;
            for (std::size_t i = 0; i < plans.size(); ++i) {
                if (plans[i]["wave"] == plan_row["wave"] && plans[i]["play"] == plan_row["play"]) {
                    same_plan.push_back(i);
                }
            }
            auto group_of = [&](std::size_t index) {
                auto it = std::find(same_plan.begin(), same_plan.end(), index);
                return static_cast<long>(std::distance(same_plan.begin(), it)) + 1;
            };
            long wave_number = 1;
            for (const auto& other : wave_numbers) {
                if (other == plan_row["wave"].dump()) {
                    break;
                }
                ++wave_number;
            }
            json bots = json::array();
            for (const auto& entry : plan_row["bots"]) {
                const auto id = text(entry, "bot");
                const auto coming = wave_coming(drill, id, plan_row["bots"]);
                const bool free = wave_trade_missing(drill, id, plan_row["bots"]);
                json bot_entry{{"d", "dispatcher-" + std::to_string(item_index[id])},
                    {"at", r2(clamp(number_in(entry, "at", 0.0), 0.0, 30.0))}};
                if (free) {
                    bot_entry["free"] = true;
                }
                const json* item = nullptr;
                for (const auto& candidate : drill["items"]) {
                    if (text(candidate, "id") == id) {
                        item = &candidate;
                        break;
                    }
                }
                if (!free && coming["first"].get<bool>() && item && trade_target(drill, *item)) {
                    bot_entry["first"] = true;
                }
                if (coming["n"].get<long>() > 1) {
                    bot_entry["n"] = coming["n"];
                }
                bots.push_back(bot_entry);
            }
            const long group = plan_row["group"].get<long>();
            wave_plans_json.push_back(json{{"name", plan_row["name"]},
                {"w", wave_number}, {"g", group + 1},
                {"gs", static_cast<long>(same_plan.size())}, {"pl", play_index + 1},
                {"pls", wave_plays(all_waves[static_cast<std::size_t>(wave_index)])},
                {"weight", 1}, {"gap", plan_row["newWave"].get<bool>() ? pause : group_pause},
                {"refill", plan_row["newWave"]}, {"bots", bots}});
        }
        wave_doc["plans"] = wave_plans_json;
        doc["waves"] = wave_doc;
    }
    lift_dots(doc);
    type = text(round, "goal") == "clear" ? "moment"
        : !on_map ? "basic"
        : [&] {
              for (const auto& item : drill["items"]) {
                  if (text(item, "kind") == "bot" && !is_dot(item)
                      && text(item, "shoots", "off") != "off") {
                      return "hold";
                  }
              }
              return "aim";
          }();
    return doc;
}

} // namespace

json compile_doc_json(const StudioDrill& drill, std::uint64_t seed, std::string& type,
    const StudioFloor& floor_at)
{
    return compile_doc(drill, seed, type, floor_at);
}

} // namespace studio_detail

StudioCompiled compile(const StudioDrill& drill, std::uint64_t seed)
{
    return compile(drill, seed, {});
}

StudioCompiled compile(const StudioDrill& drill, std::uint64_t seed,
    const StudioFloor& floor_at)
{
    // Port: app/studio/drill.js compile @f74986c, with the seeded stream noted
    // in studio.hpp.
    std::string type;
    studio_detail::json raw = studio_detail::compile_doc_json(drill, seed, type, floor_at);
    // Targets use sway/decay behaviors the shipped corpus does not have yet; keep
    // them in the raw doc but parse the common part here.
    try {
        return {parse_scene_doc(raw, "studio"), type};
    } catch (const SceneDocError&) {
        studio_detail::json reduced = raw;
        for (auto& actor : reduced["actors"]) {
            studio_detail::json kept = studio_detail::json::array();
            for (auto& behavior : actor["behaviors"]) {
                const auto kind = studio_detail::text(behavior, "kind");
                if (kind != "sway" && kind != "decay") {
                    kept.push_back(behavior);
                }
            }
            actor["behaviors"] = kept;
        }
        return {parse_scene_doc(reduced, "studio"), type};
    }
}

} // namespace av::sim
