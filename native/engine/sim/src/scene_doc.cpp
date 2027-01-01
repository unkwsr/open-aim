#include "av/sim/scene_doc.hpp"

#include "av/core/json.hpp"
#include "av/sim/abilities.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <initializer_list>
#include <set>
#include <string>
#include <utility>

// Ported from upstream 1.4.3, commit f74986c.
// Scene doc validation: app/site/next/js/D_iGclxB.js `cs`, `It`, `Ot`, `Pt`
// (beautified from the shipped bundle; see docs/DRILLS.md for line level cites).
// Drill item and scene identity: docs/CONTENT_FORMATS.md, read from
// scenarios/*.json.

namespace av::sim {

namespace {

using json = nlohmann::json;

constexpr std::array<std::string_view, 15> kMapIds{
    "ascent", "bonsai", "triad", "plummet", "jam", "infinity", "rook", "duality",
    "juliett", "pitt", "port", "aimrush1", "aimrush2", "fastreflex", "canyon"};

constexpr double kMaxDurationSeconds = 86400.0;

[[noreturn]] void fail(std::string_view drill, const std::string& field, const std::string& message)
{
    throw SceneDocError(std::string(drill), field, message);
}

const json& require_object(const json& value, std::string_view drill, const std::string& field)
{
    if (!value.is_object()) {
        fail(drill, field, "expected an object");
    }
    return value;
}

const json& require_member(
    const json& object, std::string_view key, std::string_view drill, const std::string& path)
{
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) {
        fail(drill, path.empty() ? std::string(key) : path + "." + std::string(key),
            "is required");
    }
    return *it;
}

const json* optional_member(const json& object, std::string_view key)
{
    const auto it = object.find(key);
    if (it == object.end() || it->is_null()) {
        return nullptr;
    }
    return &*it;
}

const json& require_array(const json& value, std::string_view drill, const std::string& field)
{
    if (!value.is_array()) {
        fail(drill, field, "expected an array");
    }
    return value;
}

double require_number(const json& value, std::string_view drill, const std::string& field)
{
    if (!value.is_number()) {
        fail(drill, field, "expected a number");
    }
    return value.get<double>();
}

std::int64_t require_integer(const json& value, std::string_view drill, const std::string& field)
{
    if (!value.is_number_integer()) {
        fail(drill, field, "expected a whole number");
    }
    return value.get<std::int64_t>();
}

std::string require_string(const json& value, std::string_view drill, const std::string& field)
{
    if (!value.is_string()) {
        fail(drill, field, "expected a string");
    }
    return value.get<std::string>();
}

bool require_bool(const json& value, std::string_view drill, const std::string& field)
{
    if (!value.is_boolean()) {
        fail(drill, field, "expected true or false");
    }
    return value.get<bool>();
}

std::string indexed(const std::string& path, std::size_t index)
{
    return path + "[" + std::to_string(index) + "]";
}

ScenePoint parse_point(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    ScenePoint point;
    point.x = require_number(require_member(object, "x", drill, path), drill, path + ".x");
    point.y = require_number(require_member(object, "y", drill, path), drill, path + ".y");
    point.z = require_number(require_member(object, "z", drill, path), drill, path + ".z");
    return point;
}

ScenePoint2 parse_point2(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    ScenePoint2 point;
    point.x = require_number(require_member(object, "x", drill, path), drill, path + ".x");
    point.z = require_number(require_member(object, "z", drill, path), drill, path + ".z");
    return point;
}

std::vector<ScenePoint2> parse_points2(
    const json& value, std::string_view drill, const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<ScenePoint2> points;
    points.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        points.push_back(parse_point2(array[i], drill, indexed(path, i)));
    }
    return points;
}

HunterWalkGrid parse_walk_grid(
    const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    HunterWalkGrid walk;
    walk.x0 = require_number(require_member(object, "x0", drill, path), drill, path + ".x0");
    walk.z0 = require_number(require_member(object, "z0", drill, path), drill, path + ".z0");
    walk.c = require_number(require_member(object, "c", drill, path), drill, path + ".c");
    walk.w = static_cast<int>(
        require_integer(require_member(object, "w", drill, path), drill, path + ".w"));
    walk.h = static_cast<int>(
        require_integer(require_member(object, "h", drill, path), drill, path + ".h"));
    walk.base =
        require_number(require_member(object, "base", drill, path), drill, path + ".base");
    walk.q = require_number(require_member(object, "q", drill, path), drill, path + ".q");
    walk.runs =
        require_string(require_member(object, "runs", drill, path), drill, path + ".runs");
    walk.ys = require_string(require_member(object, "ys", drill, path), drill, path + ".ys");
    if (walk.w <= 0 || walk.h <= 0 || walk.c <= 0.0 || walk.q <= 0.0) {
        fail(drill, path, "walk grid dimensions, cell size and step must be positive");
    }
    return walk;
}

SceneRange parse_range(const json& value, std::string_view drill, const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    if (array.size() != 2) {
        fail(drill, path, "expected a [min, max] pair");
    }
    SceneRange range;
    range.min = require_number(array[0], drill, path + "[0]");
    range.max = require_number(array[1], drill, path + "[1]");
    return range;
}

std::vector<double> parse_number_array(
    const json& value, std::string_view drill, const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<double> numbers;
    numbers.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        numbers.push_back(require_number(array[i], drill, indexed(path, i)));
    }
    return numbers;
}

std::vector<ScenePoint> parse_points(
    const json& value, std::string_view drill, const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<ScenePoint> points;
    points.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        points.push_back(parse_point(array[i], drill, indexed(path, i)));
    }
    return points;
}

json extras_of(const json& object, std::initializer_list<std::string_view> known)
{
    json extras = json::object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const bool is_known = std::any_of(known.begin(), known.end(),
            [&](std::string_view known_key) { return std::string_view(it.key()) == known_key; });
        if (!is_known) {
            extras[it.key()] = it.value();
        }
    }
    return extras;
}

DrillType parse_drill_type(std::string_view text, std::string_view drill, const std::string& path)
{
    if (text == "aim") {
        return DrillType::aim;
    }
    if (text == "hold") {
        return DrillType::hold;
    }
    if (text == "flash") {
        return DrillType::flash;
    }
    if (text == "moment") {
        return DrillType::moment;
    }
    // The Creator export writes "basic" for a range drill (tools/export-studio-drills.mjs
    // @f74986c); shipped lobby drills use aim/hold/flash/moment.
    if (text == "basic") {
        return DrillType::basic;
    }
    fail(drill, path,
        "unknown drill type \"" + std::string(text) + "\" (expected aim, hold, flash, moment or basic)");
}

BlockShape parse_block_shape(std::string_view text, std::string_view drill, const std::string& path)
{
    if (text == "box") {
        return BlockShape::box;
    }
    if (text == "plane") {
        return BlockShape::plane;
    }
    if (text == "ramp") {
        return BlockShape::ramp;
    }
    if (text == "cylinder") {
        return BlockShape::cylinder;
    }
    if (text == "hollow") {
        return BlockShape::hollow;
    }
    if (text == "opening") {
        return BlockShape::opening;
    }
    if (text == "arch") {
        return BlockShape::arch;
    }
    if (text == "stairs") {
        return BlockShape::stairs;
    }
    fail(drill, path,
        "unknown block shape \"" + std::string(text)
            + "\" (expected box, plane, ramp, cylinder, hollow, opening, arch or stairs)");
}

BodyShape parse_body_shape(std::string_view text, std::string_view drill, const std::string& path)
{
    if (text == "humanoid") {
        return BodyShape::humanoid;
    }
    if (text == "sphere") {
        return BodyShape::sphere;
    }
    fail(drill, path,
        "unknown body shape \"" + std::string(text) + "\" (expected humanoid or sphere)");
}

SpawnerKind parse_spawner_kind(
    std::string_view text, std::string_view drill, const std::string& path)
{
    if (text == "fixed") {
        return SpawnerKind::fixed;
    }
    if (text == "area") {
        return SpawnerKind::area;
    }
    fail(drill, path,
        "spawner kind \"" + std::string(text)
            + "\" is not ported (AimVal reads fixed and area)");
}

BehaviorKind parse_behavior_kind(
    std::string_view text, std::string_view drill, const std::string& path)
{
    if (text == "replay") {
        return BehaviorKind::replay;
    }
    if (text == "strafe") {
        return BehaviorKind::strafe;
    }
    if (text == "jump") {
        return BehaviorKind::jump;
    }
    if (text == "path") {
        return BehaviorKind::path;
    }
    if (text == "cross") {
        return BehaviorKind::cross;
    }
    if (text == "shooter") {
        return BehaviorKind::shooter;
    }
    if (text == "respawn") {
        return BehaviorKind::respawn;
    }
    if (text == "sway") {
        return BehaviorKind::sway;
    }
    if (text == "decay") {
        return BehaviorKind::decay;
    }
    fail(drill, path,
        "unknown behavior kind \"" + std::string(text)
            + "\" (AimVal reads replay, strafe, jump, path, cross, shooter, respawn, sway and decay)");
}

void require_size_positive(const ScenePoint& size, std::string_view drill, const std::string& path)
{
    if (size.x <= 0.0 || size.y <= 0.0 || size.z <= 0.0) {
        fail(drill, path, "block size must be positive on every axis");
    }
}

void require_size_non_negative(
    const ScenePoint& size, std::string_view drill, const std::string& path)
{
    if (size.x < 0.0 || size.y < 0.0 || size.z < 0.0) {
        fail(drill, path, "spawner size must not be negative");
    }
}

SceneMeta parse_meta(const json& value, std::string_view drill)
{
    const std::string path = std::string("scene.doc.meta");
    const auto& object = require_object(value, drill, path);
    SceneMeta meta;
    meta.id = require_string(require_member(object, "id", drill, path), drill, path + ".id");
    meta.name = require_string(require_member(object, "name", drill, path), drill, path + ".name");
    meta.seed = require_integer(require_member(object, "seed", drill, path), drill, path + ".seed");
    if (const auto* createdAt = optional_member(object, "createdAt")) {
        meta.createdAt = require_number(*createdAt, drill, path + ".createdAt");
    }
    return meta;
}

SceneEnvironment parse_environment(const json& value, std::string_view drill)
{
    const std::string path = std::string("scene.doc.environment");
    const auto& object = require_object(value, drill, path);
    SceneEnvironment environment;
    environment.skyColor =
        require_string(require_member(object, "skyColor", drill, path), drill, path + ".skyColor");
    environment.fogNear =
        require_number(require_member(object, "fogNear", drill, path), drill, path + ".fogNear");
    environment.fogFar =
        require_number(require_member(object, "fogFar", drill, path), drill, path + ".fogFar");
    environment.ambientIntensity = require_number(
        require_member(object, "ambientIntensity", drill, path), drill, path + ".ambientIntensity");
    environment.keyLightIntensity = require_number(
        require_member(object, "keyLightIntensity", drill, path), drill,
        path + ".keyLightIntensity");
    if (const auto* fogEnabled = optional_member(object, "fogEnabled")) {
        environment.fogEnabled = require_bool(*fogEnabled, drill, path + ".fogEnabled");
    }
    if (const auto* map = optional_member(object, "map")) {
        environment.map = require_string(*map, drill, path + ".map");
    }
    if (const auto* version = optional_member(object, "lightingVersion")) {
        environment.lightingVersion =
            require_integer(*version, drill, path + ".lightingVersion");
        if (*environment.lightingVersion != 2) {
            fail(drill, path + ".lightingVersion", "unsupported lighting version (2 required)");
        }
    }
    if (const auto* arenaSize = optional_member(object, "studioArenaSize")) {
        environment.studioArenaSize = require_number(*arenaSize, drill, path + ".studioArenaSize");
    }
    if (const auto* blockEdges = optional_member(object, "blockEdges")) {
        environment.blockEdges = require_bool(*blockEdges, drill, path + ".blockEdges");
    }
    if (const auto* sunDirection = optional_member(object, "sunDirection")) {
        environment.sunDirection = parse_point(*sunDirection, drill, path + ".sunDirection");
    }
    if (const auto* sunColor = optional_member(object, "sunColor")) {
        environment.sunColor = require_string(*sunColor, drill, path + ".sunColor");
    }
    if (const auto* skyLightColor = optional_member(object, "skyLightColor")) {
        environment.skyLightColor =
            require_string(*skyLightColor, drill, path + ".skyLightColor");
    }
    if (const auto* bounceIntensity = optional_member(object, "bounceIntensity")) {
        environment.bounceIntensity =
            require_number(*bounceIntensity, drill, path + ".bounceIntensity");
    }
    if (const auto* bounceColor = optional_member(object, "bounceColor")) {
        environment.bounceColor = require_string(*bounceColor, drill, path + ".bounceColor");
    }
    environment.extras = extras_of(object,
        {"skyColor", "fogNear", "fogFar", "ambientIntensity", "keyLightIntensity", "fogEnabled",
            "map", "lightingVersion", "studioArenaSize", "blockEdges", "sunDirection", "sunColor",
            "skyLightColor", "bounceIntensity", "bounceColor"});
    return environment;
}

BlockHole parse_hole(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    BlockHole hole;
    hole.width =
        require_number(require_member(object, "width", drill, path), drill, path + ".width");
    hole.height =
        require_number(require_member(object, "height", drill, path), drill, path + ".height");
    hole.offsetX =
        require_number(require_member(object, "offsetX", drill, path), drill, path + ".offsetX");
    hole.offsetY =
        require_number(require_member(object, "offsetY", drill, path), drill, path + ".offsetY");
    return hole;
}

std::vector<std::string> parse_string_array(
    const json& value, std::string_view drill, const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<std::string> strings;
    strings.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        strings.push_back(require_string(array[i], drill, indexed(path, i)));
    }
    return strings;
}

SceneBlock parse_block(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    SceneBlock block;
    block.id = require_string(require_member(object, "id", drill, path), drill, path + ".id");
    if (const auto* shape = optional_member(object, "shape")) {
        block.shape = parse_block_shape(require_string(*shape, drill, path + ".shape"), drill,
            path + ".shape");
    }
    block.position = parse_point(
        require_member(object, "position", drill, path), drill, path + ".position");
    block.rotationY = require_number(
        require_member(object, "rotationY", drill, path), drill, path + ".rotationY");
    block.size = parse_point(require_member(object, "size", drill, path), drill, path + ".size");
    require_size_positive(block.size, drill, path + ".size");
    block.color =
        require_string(require_member(object, "color", drill, path), drill, path + ".color");
    if (const auto* collidable = optional_member(object, "collidable")) {
        block.collidable = require_bool(*collidable, drill, path + ".collidable");
    }
    if (const auto* bulletCollidable = optional_member(object, "bulletCollidable")) {
        block.bulletCollidable = require_bool(*bulletCollidable, drill, path + ".bulletCollidable");
    }
    if (const auto* transparent = optional_member(object, "transparent")) {
        block.transparent = require_bool(*transparent, drill, path + ".transparent");
    }
    if (const auto* surface = optional_member(object, "surface")) {
        block.surface = require_string(*surface, drill, path + ".surface");
    }
    if (const auto* surfaceSeam = optional_member(object, "surfaceSeam")) {
        block.surfaceSeam = require_string(*surfaceSeam, drill, path + ".surfaceSeam");
    }
    if (const auto* surfaceScale = optional_member(object, "surfaceScale")) {
        block.surfaceScale = require_number(*surfaceScale, drill, path + ".surfaceScale");
    }
    if (const auto* surfaceStyle = optional_member(object, "surfaceStyle")) {
        block.surfaceStyle = require_string(*surfaceStyle, drill, path + ".surfaceStyle");
    }
    if (const auto* thickness = optional_member(object, "thickness")) {
        block.thickness = require_number(*thickness, drill, path + ".thickness");
    }
    if (const auto* steps = optional_member(object, "steps")) {
        block.steps = require_integer(*steps, drill, path + ".steps");
    }
    if (const auto* openFaces = optional_member(object, "openFaces")) {
        block.openFaces = parse_string_array(*openFaces, drill, path + ".openFaces");
    }
    if (const auto* hole = optional_member(object, "hole")) {
        block.hole = parse_hole(*hole, drill, path + ".hole");
    }
    if (const auto* archRise = optional_member(object, "archRise")) {
        block.archRise = require_number(*archRise, drill, path + ".archRise");
    }
    block.extras = extras_of(object,
        {"id", "shape", "position", "rotationY", "size", "color", "collidable",
            "bulletCollidable", "transparent", "surface", "surfaceSeam", "surfaceScale",
            "surfaceStyle", "thickness", "steps", "openFaces", "hole", "archRise"});
    return block;
}

PlayerSpawn parse_player_spawn(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    PlayerSpawn spawn;
    spawn.position = parse_point(
        require_member(object, "position", drill, path), drill, path + ".position");
    spawn.yaw = require_number(require_member(object, "yaw", drill, path), drill, path + ".yaw");
    return spawn;
}

SpawnerTrigger parse_trigger(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    const auto parse_end = [&](std::string_view key) {
        const std::string endPath = path + "." + std::string(key);
        const auto& end = require_object(
            require_member(object, key, drill, path), drill, endPath);
        const auto& x = require_member(end, "x", drill, endPath);
        const auto& z = require_member(end, "z", drill, endPath);
        return std::pair{require_number(x, drill, endPath + ".x"),
            require_number(z, drill, endPath + ".z")};
    };
    const auto [ax, az] = parse_end("a");
    const auto [bx, bz] = parse_end("b");
    return SpawnerTrigger{ax, az, bx, bz};
}

CrosshairTrigger parse_crosshair_trigger(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    CrosshairTrigger out;
    out.targets = parse_string_array(
        require_member(object, "targets", drill, path), drill, path + ".targets");
    if (out.targets.empty()) {
        fail(drill, path + ".targets", "expected at least one target template id");
    }
    if (const auto* zone = optional_member(object, "zone")) {
        const auto text = require_string(*zone, drill, path + ".zone");
        if (text == "any") out.zone = CrosshairZone::any;
        else if (text == "head") out.zone = CrosshairZone::head;
        else if (text == "body") out.zone = CrosshairZone::body;
        else fail(drill, path + ".zone", "expected 'any', 'head', or 'body'");
    }
    if (const auto* coneDeg = optional_member(object, "coneDeg")) {
        out.coneDeg = require_number(*coneDeg, drill, path + ".coneDeg");
        if (out.coneDeg < 0.0 || out.coneDeg > 90.0) {
            fail(drill, path + ".coneDeg", "must be in [0, 90]");
        }
    }
    if (const auto* requireSight = optional_member(object, "requireSight")) {
        out.requireSight = require_bool(*requireSight, drill, path + ".requireSight");
    }
    const auto parse_time_range = [&](const char* key, SceneRange& dst) {
        if (const auto* v = optional_member(object, key)) {
            if (v->is_number()) {
                const double s = require_number(*v, drill, path + "." + key);
                dst = {s, s};
            } else {
                dst = parse_range(*v, drill, path + "." + key);
            }
            if (dst.min < 0.0 || dst.max < dst.min) {
                fail(drill, path + "." + key, "expected non-negative [min, max]");
            }
        }
    };
    parse_time_range("dwell", out.dwell);
    parse_time_range("delay", out.delay);
    if (const auto* resetOnLeave = optional_member(object, "resetOnLeave")) {
        out.resetOnLeave = require_bool(*resetOnLeave, drill, path + ".resetOnLeave");
    }
    if (const auto* repeatable = optional_member(object, "repeatable")) {
        out.repeatable = require_bool(*repeatable, drill, path + ".repeatable");
    }
    if (const auto* holdShooter = optional_member(object, "holdShooter")) {
        out.holdShooter = require_bool(*holdShooter, drill, path + ".holdShooter");
    }
    return out;
}

SceneSpawner parse_spawner(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    SceneSpawner spawner;
    spawner.id = require_string(require_member(object, "id", drill, path), drill, path + ".id");
    if (const auto* kind = optional_member(object, "kind")) {
        spawner.kind =
            parse_spawner_kind(require_string(*kind, drill, path + ".kind"), drill, path + ".kind");
    }
    spawner.actorTemplateId = require_string(
        require_member(object, "actorTemplateId", drill, path), drill, path + ".actorTemplateId");
    spawner.position = parse_point(
        require_member(object, "position", drill, path), drill, path + ".position");
    spawner.size = parse_point(require_member(object, "size", drill, path), drill, path + ".size");
    require_size_non_negative(spawner.size, drill, path + ".size");
    spawner.maxAlive = require_integer(
        require_member(object, "maxAlive", drill, path), drill, path + ".maxAlive");
    if (spawner.maxAlive < 0) {
        fail(drill, path + ".maxAlive", "must be zero or more");
    }
    spawner.spawnDelay = parse_range(
        require_member(object, "spawnDelay", drill, path), drill, path + ".spawnDelay");
    if (const auto* faceTarget = optional_member(object, "faceTarget")) {
        spawner.faceTarget = require_bool(*faceTarget, drill, path + ".faceTarget");
    }
    if (const auto* groundSnap = optional_member(object, "groundSnap")) {
        spawner.groundSnap = require_bool(*groundSnap, drill, path + ".groundSnap");
    }
    if (const auto* name = optional_member(object, "name")) {
        spawner.name = require_string(*name, drill, path + ".name");
    }
    if (const auto* rotationY = optional_member(object, "rotationY")) {
        spawner.rotationY = require_number(*rotationY, drill, path + ".rotationY");
    }
    if (const auto* pacing = optional_member(object, "pacing")) {
        spawner.pacing = require_string(*pacing, drill, path + ".pacing");
    }
    if (const auto* slotCount = optional_member(object, "slotCount")) {
        spawner.slotCount = require_integer(*slotCount, drill, path + ".slotCount");
    }
    if (const auto* columns = optional_member(object, "columns")) {
        spawner.columns = require_integer(*columns, drill, path + ".columns");
    }
    if (const auto* rows = optional_member(object, "rows")) {
        spawner.rows = require_integer(*rows, drill, path + ".rows");
    }
    if (const auto* minShowGap = optional_member(object, "minShowGap")) {
        spawner.minShowGap = require_number(*minShowGap, drill, path + ".minShowGap");
    }
    if (const auto* minAngularGap = optional_member(object, "minAngularGap")) {
        spawner.minAngularGap = require_number(*minAngularGap, drill, path + ".minAngularGap");
    }
    if (const auto* minAngularGapFromPrevious =
            optional_member(object, "minAngularGapFromPrevious")) {
        spawner.minAngularGapFromPrevious = require_number(
            *minAngularGapFromPrevious, drill, path + ".minAngularGapFromPrevious");
    }
    if (const auto* trigger = optional_member(object, "trigger")) {
        spawner.trigger = parse_trigger(*trigger, drill, path + ".trigger");
    }
    if (const auto* afterKill = optional_member(object, "afterKill")) {
        spawner.afterKill = parse_string_array(*afterKill, drill, path + ".afterKill");
    }
    if (const auto* afterKillFirst = optional_member(object, "afterKillFirst")) {
        // studio-trade-start-v1: true means the first appearance comes at once;
        // a [min, max] pair delays it by that random window.
        if (afterKillFirst->is_boolean()) {
            if (!afterKillFirst->get<bool>()) {
                fail(drill, path + ".afterKillFirst", "expected true or a [min, max] pair");
            }
            spawner.afterKillFirst = SceneRange{};
        } else {
            spawner.afterKillFirst = parse_range(*afterKillFirst, drill, path + ".afterKillFirst");
        }
    }
    if (const auto* ct = optional_member(object, "crosshairTrigger")) {
        spawner.crosshairTrigger = parse_crosshair_trigger(*ct, drill, path + ".crosshairTrigger");
    }
    spawner.extras = extras_of(object,
        {"id", "kind", "actorTemplateId", "position", "size", "maxAlive", "spawnDelay",
            "faceTarget", "groundSnap", "name", "rotationY", "pacing", "slotCount", "columns",
            "rows", "minShowGap", "minAngularGap", "minAngularGapFromPrevious", "trigger",
            "afterKill", "afterKillFirst", "crosshairTrigger"});
    return spawner;
}

ActorBody parse_body(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    ActorBody body;
    if (const auto* shape = optional_member(object, "shape")) {
        const auto shapeText = require_string(*shape, drill, path + ".shape");
        body.shape = parse_body_shape(shapeText, drill, path + ".shape");
    }
    body.headSize =
        require_number(require_member(object, "headSize", drill, path), drill, path + ".headSize");
    if (const auto* bodyWidth = optional_member(object, "bodyWidth")) {
        body.bodyWidth = require_number(*bodyWidth, drill, path + ".bodyWidth");
    }
    if (const auto* bodyHeight = optional_member(object, "bodyHeight")) {
        body.bodyHeight = require_number(*bodyHeight, drill, path + ".bodyHeight");
    }
    if (const auto* weapon = optional_member(object, "weapon")) {
        body.weapon = require_string(*weapon, drill, path + ".weapon");
    }
    if (const auto* look = optional_member(object, "look")) {
        body.look = require_string(*look, drill, path + ".look");
    }
    if (const auto* motion = optional_member(object, "motion")) {
        body.motion = require_string(*motion, drill, path + ".motion");
    }
    if (const auto* weaponPose = optional_member(object, "weaponPose")) {
        body.weaponPose = require_string(*weaponPose, drill, path + ".weaponPose");
    }
    if (const auto* radius = optional_member(object, "radius")) {
        body.radius = require_number(*radius, drill, path + ".radius");
        if (body.shape != BodyShape::sphere) {
            fail(drill, path + ".radius", "only sphere bodies take a radius");
        }
        if (*body.radius <= 0.0) {
            fail(drill, path + ".radius", "must be greater than zero");
        }
    }
    if (const auto* dropWeapon = optional_member(object, "dropWeapon")) {
        body.dropWeapon = require_bool(*dropWeapon, drill, path + ".dropWeapon");
    }
    body.extras = extras_of(object,
        {"shape", "headSize", "bodyWidth", "bodyHeight", "weapon", "look", "motion",
            "weaponPose", "radius", "dropWeapon"});
    return body;
}

std::vector<BehaviorPause> parse_pauses(const json& value, std::string_view drill,
    const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<BehaviorPause> pauses;
    pauses.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        const std::string itemPath = indexed(path, i);
        const auto& object = require_object(array[i], drill, itemPath);
        BehaviorPause pause;
        pause.at = require_number(require_member(object, "at", drill, itemPath), drill,
            itemPath + ".at");
        pause.wait = require_number(require_member(object, "wait", drill, itemPath), drill,
            itemPath + ".wait");
        pauses.push_back(pause);
    }
    return pauses;
}

std::vector<BehaviorLegSpeed> parse_leg_speeds(const json& value, std::string_view drill,
    const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<BehaviorLegSpeed> speeds;
    speeds.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        const std::string itemPath = indexed(path, i);
        const auto& object = require_object(array[i], drill, itemPath);
        BehaviorLegSpeed speed;
        speed.at = require_number(require_member(object, "at", drill, itemPath), drill,
            itemPath + ".at");
        speed.speed = require_number(require_member(object, "speed", drill, itemPath), drill,
            itemPath + ".speed");
        speeds.push_back(speed);
    }
    return speeds;
}

std::vector<BehaviorFlashStop> parse_flash_stops(const json& value, std::string_view drill,
    const std::string& path)
{
    const auto& array = require_array(value, drill, path);
    std::vector<BehaviorFlashStop> stops;
    stops.reserve(array.size());
    for (std::size_t i = 0; i < array.size(); ++i) {
        const std::string itemPath = indexed(path, i);
        const auto& object = require_object(array[i], drill, itemPath);
        BehaviorFlashStop stop;
        stop.at = require_number(require_member(object, "at", drill, itemPath), drill,
            itemPath + ".at");
        stop.target = parse_point(
            require_member(object, "target", drill, itemPath), drill, itemPath + ".target");
        stop.wait = require_number(require_member(object, "wait", drill, itemPath), drill,
            itemPath + ".wait");
        if (const auto* agent = optional_member(object, "agent")) {
            stop.agent = require_string(*agent, drill, itemPath + ".agent");
        }
        if (const auto* curve = optional_member(object, "curve")) {
            stop.curve = require_string(*curve, drill, itemPath + ".curve");
        }
        if (const auto* normal = optional_member(object, "normal")) {
            stop.normal = parse_point(*normal, drill, itemPath + ".normal");
        }
        stop.extras = extras_of(object, {"at", "target", "wait", "agent", "curve", "normal"});
        stops.push_back(stop);
    }
    return stops;
}

Behavior parse_behavior(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    const auto kindPath = path + ".kind";
    const auto kind = parse_behavior_kind(
        require_string(require_member(object, "kind", drill, path), drill, kindPath), drill,
        kindPath);
    Behavior behavior;
    behavior.kind = kind;
    switch (kind) {
    case BehaviorKind::respawn: {
        RespawnBehavior respawn;
        respawn.delay = parse_range(
            require_member(object, "delay", drill, path), drill, path + ".delay");
        if (const auto* mode = optional_member(object, "mode")) {
            respawn.mode = require_string(*mode, drill, path + ".mode");
        }
        respawn.extras = extras_of(object, {"kind", "delay", "mode"});
        behavior.data = std::move(respawn);
        break;
    }
    case BehaviorKind::shooter: {
        ShooterBehavior shooter;
        shooter.difficulty =
            require_string(require_member(object, "difficulty", drill, path), drill,
                path + ".difficulty");
        shooter.cadence = [&]() -> std::optional<std::string> {
            if (const auto* cadence = optional_member(object, "cadence")) {
                return require_string(*cadence, drill, path + ".cadence");
            }
            return std::nullopt;
        }();
        shooter.reaction = parse_range(
            require_member(object, "reaction", drill, path), drill, path + ".reaction");
        shooter.aimErrorDeg = require_number(
            require_member(object, "aimErrorDeg", drill, path), drill, path + ".aimErrorDeg");
        shooter.maxRangeM = require_number(
            require_member(object, "maxRangeM", drill, path), drill, path + ".maxRangeM");
        if (const auto* engage = optional_member(object, "engage")) {
            shooter.engage = require_string(*engage, drill, path + ".engage");
        }
        if (const auto* resumeDelay = optional_member(object, "resumeDelay")) {
            shooter.resumeDelay = parse_range(*resumeDelay, drill, path + ".resumeDelay");
        }
        if (const auto* fireInterval = optional_member(object, "fireInterval")) {
            shooter.fireInterval = parse_range(*fireInterval, drill, path + ".fireInterval");
        }
        if (const auto* rePeek = optional_member(object, "rePeekReaction")) {
            shooter.rePeekReaction = parse_range(*rePeek, drill, path + ".rePeekReaction");
        }
        shooter.extras = extras_of(object,
            {"kind", "difficulty", "cadence", "reaction", "aimErrorDeg", "maxRangeM", "engage",
                "resumeDelay", "fireInterval", "rePeekReaction"});
        behavior.data = std::move(shooter);
        break;
    }
    case BehaviorKind::cross: {
        CrossBehavior cross;
        cross.waypoints = parse_points(
            require_member(object, "waypoints", drill, path), drill, path + ".waypoints");
        cross.speed = require_number(
            require_member(object, "speed", drill, path), drill, path + ".speed");
        cross.interval = parse_range(
            require_member(object, "interval", drill, path), drill, path + ".interval");
        if (const auto* killDelay = optional_member(object, "killDelay")) {
            cross.killDelay = parse_range(*killDelay, drill, path + ".killDelay");
        }
        if (const auto* killImmediate = optional_member(object, "killImmediate")) {
            cross.killImmediate = require_bool(*killImmediate, drill, path + ".killImmediate");
        }
        if (const auto* respawn = optional_member(object, "respawn")) {
            cross.respawn = require_bool(*respawn, drill, path + ".respawn");
        }
        if (const auto* counterStrafe = optional_member(object, "counterStrafe")) {
            cross.counterStrafe =
                require_bool(*counterStrafe, drill, path + ".counterStrafe");
        }
        if (const auto* pauses = optional_member(object, "pauses")) {
            cross.pauses = parse_pauses(*pauses, drill, path + ".pauses");
        }
        if (const auto* legSpeeds = optional_member(object, "legSpeeds")) {
            cross.legSpeeds = parse_leg_speeds(*legSpeeds, drill, path + ".legSpeeds");
        }
        if (const auto* flashStops = optional_member(object, "flashStops")) {
            cross.flashStops = parse_flash_stops(*flashStops, drill, path + ".flashStops");
        }
        cross.extras = extras_of(object,
            {"kind", "waypoints", "speed", "interval", "killDelay", "killImmediate", "respawn",
                "counterStrafe", "pauses", "legSpeeds", "flashStops"});
        behavior.data = std::move(cross);
        break;
    }
    case BehaviorKind::strafe: {
        StrafeBehavior strafe;
        strafe.speed = parse_range(
            require_member(object, "speed", drill, path), drill, path + ".speed");
        strafe.travel = parse_range(
            require_member(object, "travel", drill, path), drill, path + ".travel");
        if (const auto* dwell = optional_member(object, "dwell")) {
            strafe.dwell = parse_range(*dwell, drill, path + ".dwell");
        }
        if (const auto* tap = optional_member(object, "tap")) {
            strafe.tap = parse_number_array(*tap, drill, path + ".tap");
        }
        if (const auto* burst = optional_member(object, "burst")) {
            strafe.burst = parse_number_array(*burst, drill, path + ".burst");
        }
        if (const auto* hold = optional_member(object, "hold")) {
            strafe.hold = parse_number_array(*hold, drill, path + ".hold");
        }
        if (const auto* turn = optional_member(object, "turn")) {
            strafe.turn = parse_range(*turn, drill, path + ".turn");
        }
        if (const auto* counterStrafe = optional_member(object, "counterStrafe")) {
            strafe.counterStrafe =
                require_bool(*counterStrafe, drill, path + ".counterStrafe");
        }
        strafe.extras = extras_of(
            object, {"kind", "speed", "travel", "dwell", "tap", "burst", "hold", "turn",
                "counterStrafe"});
        behavior.data = std::move(strafe);
        break;
    }
    case BehaviorKind::replay: {
        ReplayBehavior replay;
        replay.hz =
            require_number(require_member(object, "hz", drill, path), drill, path + ".hz");
        replay.playback = require_string(
            require_member(object, "playback", drill, path), drill, path + ".playback");
        replay.hold = require_string(
            require_member(object, "hold", drill, path), drill, path + ".hold");
        replay.fireWhen = require_string(
            require_member(object, "fireWhen", drill, path), drill, path + ".fireWhen");
        if (const auto* randomStart = optional_member(object, "randomStart")) {
            replay.randomStart = require_bool(*randomStart, drill, path + ".randomStart");
        }
        if (const auto* speed = optional_member(object, "speed")) {
            replay.speed = require_number(*speed, drill, path + ".speed");
        }
        if (const auto* delay = optional_member(object, "delay")) {
            replay.delay = require_number(*delay, drill, path + ".delay");
        }
        replay.frames = parse_number_array(
            require_member(object, "frames", drill, path), drill, path + ".frames");
        if (replay.frames.size() % 6 != 0) {
            fail(drill, path + ".frames", "expected six numbers per recorded sample");
        }
        if (const auto* smokes = optional_member(object, "smokes")) {
            replay.smokes = parse_number_array(*smokes, drill, path + ".smokes");
            if (replay.smokes.size() % 4 != 0) {
                fail(drill, path + ".smokes", "expected four numbers per smoke");
            }
        }
        if (const auto* live = optional_member(object, "live")) {
            const auto value = require_integer(*live, drill, path + ".live");
            if (value < 0) {
                fail(drill, path + ".live", "must be at least 0");
            }
            replay.live = static_cast<int>(value);
        }
        if (const auto* tx = optional_member(object, "tx")) {
            replay.tx = require_number(*tx, drill, path + ".tx");
        }
        if (const auto* tz = optional_member(object, "tz")) {
            replay.tz = require_number(*tz, drill, path + ".tz");
        }
        if (const auto* side = optional_member(object, "side")) {
            replay.side = require_number(*side, drill, path + ".side");
        }
        if (const auto* depth = optional_member(object, "depth")) {
            replay.depth = require_number(*depth, drill, path + ".depth");
        }
        if (const auto* lag = optional_member(object, "lag")) {
            replay.lag = require_number(*lag, drill, path + ".lag");
        }
        if (const auto* reach = optional_member(object, "reach")) {
            replay.reach = require_number(*reach, drill, path + ".reach");
        }
        if (const auto* maxSpeed = optional_member(object, "maxSpeed")) {
            replay.maxSpeed = require_number(*maxSpeed, drill, path + ".maxSpeed");
        }
        if (const auto* solids = optional_member(object, "solids")) {
            replay.solids = parse_number_array(*solids, drill, path + ".solids");
            if (replay.solids.size() % 6 != 0) {
                fail(drill, path + ".solids", "expected six numbers per solid");
            }
        }
        if (const auto* bounds = optional_member(object, "bounds")) {
            replay.bounds = parse_number_array(*bounds, drill, path + ".bounds");
            if (replay.bounds.size() != 4) {
                fail(drill, path + ".bounds", "expected four numbers for bounds");
            }
        }
        if (const auto* gridKey = optional_member(object, "gridKey")) {
            replay.gridKey = require_string(*gridKey, drill, path + ".gridKey");
        }
        if (const auto* hv = optional_member(object, "hv")) {
            replay.hv = static_cast<int>(require_integer(*hv, drill, path + ".hv"));
        }
        if (const auto* hid = optional_member(object, "hid")) {
            replay.hid = require_string(*hid, drill, path + ".hid");
        }
        if (const auto* runSpeed = optional_member(object, "runSpeed")) {
            replay.runSpeed = require_number(*runSpeed, drill, path + ".runSpeed");
        }
        if (const auto* holdRange = optional_member(object, "holdRange")) {
            replay.holdRange = require_number(*holdRange, drill, path + ".holdRange");
        }
        if (const auto* closeRange = optional_member(object, "closeRange")) {
            replay.closeRange = require_number(*closeRange, drill, path + ".closeRange");
        }
        if (const auto* jiggle = optional_member(object, "jiggle")) {
            replay.jiggle = require_number(*jiggle, drill, path + ".jiggle");
        }
        if (const auto* fight = optional_member(object, "fight")) {
            if (fight->is_boolean()) {
                replay.fight = fight->get<bool>() ? 1 : 0;
            } else {
                replay.fight = static_cast<int>(require_integer(*fight, drill, path + ".fight"));
            }
        }
        if (const auto* leakRange = optional_member(object, "leakRange")) {
            replay.leakRange = require_number(*leakRange, drill, path + ".leakRange");
        }
        if (const auto* leakBox = optional_member(object, "leakBox")) {
            const auto& box = require_object(*leakBox, drill, path + ".leakBox");
            HunterLeakBox parsed;
            parsed.x = require_number(
                require_member(box, "x", drill, path + ".leakBox"), drill, path + ".leakBox.x");
            parsed.z = require_number(
                require_member(box, "z", drill, path + ".leakBox"), drill, path + ".leakBox.z");
            parsed.h = require_number(
                require_member(box, "h", drill, path + ".leakBox"), drill, path + ".leakBox.h");
            replay.leakBox = parsed;
        }
        if (const auto* peekFrom = optional_member(object, "peekFrom")) {
            replay.peekFrom = parse_point2(*peekFrom, drill, path + ".peekFrom");
        }
        if (const auto* peekDir = optional_member(object, "peekDir")) {
            replay.peekDir = parse_point2(*peekDir, drill, path + ".peekDir");
        }
        if (const auto* peekDist = optional_member(object, "peekDist")) {
            replay.peekDist = require_number(*peekDist, drill, path + ".peekDist");
        }
        if (const auto* peekA = optional_member(object, "peekA")) {
            replay.peekA = parse_point2(*peekA, drill, path + ".peekA");
        }
        if (const auto* peekB = optional_member(object, "peekB")) {
            replay.peekB = parse_point2(*peekB, drill, path + ".peekB");
        }
        if (const auto* jigglePeek = optional_member(object, "jigglePeek")) {
            replay.jigglePeek = require_string(*jigglePeek, drill, path + ".jigglePeek");
        }
        if (const auto* pose = optional_member(object, "pose")) {
            replay.pose = require_string(*pose, drill, path + ".pose");
        }
        if (const auto* jumpHeight = optional_member(object, "jumpHeight")) {
            replay.jumpHeight = require_number(*jumpHeight, drill, path + ".jumpHeight");
        }
        if (const auto* stopAt = optional_member(object, "stopAt")) {
            replay.stopAt = parse_point2(*stopAt, drill, path + ".stopAt");
        }
        if (const auto* accel = optional_member(object, "accel")) {
            replay.accel = require_number(*accel, drill, path + ".accel");
        }
        if (const auto* keep = optional_member(object, "keep")) {
            replay.keep = require_number(*keep, drill, path + ".keep");
        }
        if (const auto* dots = optional_member(object, "dots")) {
            replay.dots = parse_points2(*dots, drill, path + ".dots");
        }
        if (const auto* vias = optional_member(object, "vias")) {
            replay.vias = parse_points2(*vias, drill, path + ".vias");
        }
        bool string_moves = false;
        if (const auto* moves = optional_member(object, "moves");
            moves && moves->is_array()
            && std::all_of(moves->begin(), moves->end(),
                [](const json& item) { return item.is_string(); })) {
            replay.moves = parse_string_array(*moves, drill, path + ".moves");
            string_moves = true;
        }
        if (const auto* after = optional_member(object, "after")) {
            replay.after = parse_string_array(*after, drill, path + ".after");
        }
        if (const auto* fights = optional_member(object, "fights")) {
            replay.fights = parse_string_array(*fights, drill, path + ".fights");
        }
        if (const auto* adTurn = optional_member(object, "adTurn")) {
            replay.adTurn = parse_range(*adTurn, drill, path + ".adTurn");
        }
        if (const auto* adPause = optional_member(object, "adPause")) {
            replay.adPause = parse_range(*adPause, drill, path + ".adPause");
        }
        if (const auto* chaos = optional_member(object, "chaos")) {
            replay.chaos = require_number(*chaos, drill, path + ".chaos");
        }
        if (const auto* walk = optional_member(object, "walk")) {
            replay.walk = parse_walk_grid(*walk, drill, path + ".walk");
        }
        replay.extras = extras_of(object,
            {"kind", "hz", "playback", "hold", "fireWhen", "randomStart", "speed", "delay",
                "frames", "smokes", "live", "tx", "tz", "side", "depth", "lag", "reach",
                "maxSpeed", "solids", "bounds", "gridKey", "hv", "hid", "runSpeed", "holdRange",
                "closeRange", "jiggle", "fight", "leakRange", "leakBox", "peekFrom", "peekDir",
                "peekDist", "peekA", "peekB", "jigglePeek", "pose", "jumpHeight", "stopAt",
                "accel", "keep", "dots", "vias", "moves", "after", "fights", "adTurn", "adPause",
                "chaos", "walk"});
        if (!string_moves && object.contains("moves")) {
            replay.extras["moves"] = object.at("moves");
        }
        behavior.data = std::move(replay);
        break;
    }
    case BehaviorKind::path: {
        PathBehavior path_behavior;
        path_behavior.waypoints = parse_points(
            require_member(object, "waypoints", drill, path), drill, path + ".waypoints");
        path_behavior.speed = require_number(
            require_member(object, "speed", drill, path), drill, path + ".speed");
        if (const auto* loop = optional_member(object, "loop")) {
            path_behavior.loop = require_bool(*loop, drill, path + ".loop");
        }
        if (const auto* counterStrafe = optional_member(object, "counterStrafe")) {
            path_behavior.counterStrafe =
                require_bool(*counterStrafe, drill, path + ".counterStrafe");
        }
        if (const auto* pauses = optional_member(object, "pauses")) {
            path_behavior.pauses = parse_pauses(*pauses, drill, path + ".pauses");
        }
        path_behavior.extras = extras_of(
            object, {"kind", "waypoints", "speed", "loop", "counterStrafe", "pauses"});
        behavior.data = std::move(path_behavior);
        break;
    }
    case BehaviorKind::jump: {
        JumpBehavior jump;
        jump.height = require_number(
            require_member(object, "height", drill, path), drill, path + ".height");
        jump.interval = parse_range(
            require_member(object, "interval", drill, path), drill, path + ".interval");
        if (const auto* playerGravity = optional_member(object, "playerGravity")) {
            jump.playerGravity = require_bool(*playerGravity, drill, path + ".playerGravity");
        }
        jump.extras = extras_of(object, {"kind", "height", "interval", "playerGravity"});
        behavior.data = std::move(jump);
        break;
    }
    case BehaviorKind::sway: {
        SwayBehavior sway;
        const auto& ampObj = require_object(
            require_member(object, "amplitude", drill, path), drill, path + ".amplitude");
        sway.amplitude.x = require_number(
            require_member(ampObj, "x", drill, path + ".amplitude"), drill, path + ".amplitude.x");
        sway.amplitude.y = require_number(
            require_member(ampObj, "y", drill, path + ".amplitude"), drill, path + ".amplitude.y");
        sway.frequency = require_number(
            require_member(object, "frequency", drill, path), drill, path + ".frequency");
        if (const auto* unit = optional_member(object, "unit")) {
            sway.unit = require_string(*unit, drill, path + ".unit");
            if (*sway.unit != "hz") {
                fail(drill, path + ".unit", "unsupported sway unit (expected \"hz\")");
            }
        }
        sway.extras = extras_of(object, {"kind", "amplitude", "frequency", "unit"});
        behavior.data = std::move(sway);
        break;
    }
    case BehaviorKind::decay: {
        DecayBehavior decay;
        decay.lifetime = require_number(
            require_member(object, "lifetime", drill, path), drill, path + ".lifetime");
        if (const auto* growTime = optional_member(object, "growTime")) {
            decay.growTime = require_number(*growTime, drill, path + ".growTime");
        }
        if (const auto* minScale = optional_member(object, "minScale")) {
            decay.minScale = require_number(*minScale, drill, path + ".minScale");
        }
        decay.extras = extras_of(object, {"kind", "lifetime", "growTime", "minScale"});
        behavior.data = std::move(decay);
        break;
    }
    }
    return behavior;
}

ActorStudioCrouch parse_studio_crouch(const json& value, std::string_view drill,
    const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    ActorStudioCrouch crouch;
    crouch.duration = parse_range(
        require_member(object, "duration", drill, path), drill, path + ".duration");
    crouch.interval = parse_range(
        require_member(object, "interval", drill, path), drill, path + ".interval");
    if (const auto* still = optional_member(object, "still")) {
        crouch.still = require_bool(*still, drill, path + ".still");
    }
    return crouch;
}

SceneActor parse_actor(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    SceneActor actor;
    actor.id = require_string(require_member(object, "id", drill, path), drill, path + ".id");
    actor.name = require_string(require_member(object, "name", drill, path), drill, path + ".name");
    actor.body = parse_body(require_member(object, "body", drill, path), drill, path + ".body");
    actor.color =
        require_string(require_member(object, "color", drill, path), drill, path + ".color");
    if (const auto* health = optional_member(object, "health")) {
        actor.health = require_number(*health, drill, path + ".health");
    }
    if (const auto* armor = optional_member(object, "armor")) {
        actor.armor = require_number(*armor, drill, path + ".armor");
    }
    if (const auto* hitSlow = optional_member(object, "hitSlow")) {
        actor.hitSlow = require_bool(*hitSlow, drill, path + ".hitSlow");
    }
    if (const auto* leaveAfter = optional_member(object, "leaveAfter")) {
        actor.leaveAfter = require_number(*leaveAfter, drill, path + ".leaveAfter");
        if (*actor.leaveAfter < 0.0) {
            fail(drill, path + ".leaveAfter", "must be at least 0");
        }
    }
    if (const auto* dotBody = optional_member(object, "dotBody")) {
        actor.dotBody = require_bool(*dotBody, drill, path + ".dotBody");
    }
    if (const auto* studioCrouch = optional_member(object, "studioCrouch")) {
        actor.studioCrouch = parse_studio_crouch(*studioCrouch, drill, path + ".studioCrouch");
    }
    if (const auto* ct = optional_member(object, "crosshairTrigger")) {
        actor.crosshairTrigger = parse_crosshair_trigger(*ct, drill, path + ".crosshairTrigger");
    }
    actor.behaviors = [&] {
        const auto& array = require_array(
            require_member(object, "behaviors", drill, path), drill, path + ".behaviors");
        std::vector<Behavior> behaviors;
        behaviors.reserve(array.size());
        for (std::size_t i = 0; i < array.size(); ++i) {
            behaviors.push_back(
                parse_behavior(array[i], drill, indexed(path + ".behaviors", i)));
        }
        return behaviors;
    }();
    actor.extras = extras_of(
        object, {"id", "name", "body", "color", "health", "armor", "hitSlow", "leaveAfter",
                 "dotBody", "studioCrouch", "crosshairTrigger", "behaviors"});
    return actor;
}

SpawnerPick parse_spawner_pick(const json& value, std::string_view drill, const std::string& path)
{
    const auto& object = require_object(value, drill, path);
    SpawnerPick pick;
    pick.pool = parse_string_array(
        require_member(object, "pool", drill, path), drill, path + ".pool");
    pick.count =
        require_integer(require_member(object, "count", drill, path), drill, path + ".count");
    return pick;
}

SceneRules parse_rules(const json& value, std::string_view drill)
{
    const std::string path = std::string("scene.doc.rules");
    const auto& object = require_object(value, drill, path);
    SceneRules rules;
    rules.duration =
        require_number(require_member(object, "duration", drill, path), drill, path + ".duration");
    rules.scoring =
        require_string(require_member(object, "scoring", drill, path), drill, path + ".scoring");
    rules.weapon =
        require_string(require_member(object, "weapon", drill, path), drill, path + ".weapon");
    if (const auto* playerMovable = optional_member(object, "playerMovable")) {
        rules.playerMovable = require_bool(*playerMovable, drill, path + ".playerMovable");
    }
    rules.fireMode =
        require_string(require_member(object, "fireMode", drill, path), drill, path + ".fireMode");
    if (const auto* playerDeath = optional_member(object, "playerDeath")) {
        rules.playerDeath = require_string(*playerDeath, drill, path + ".playerDeath");
        if (*rules.playerDeath != "endRound") {
            fail(drill, path + ".playerDeath",
                "unknown player death rule (endRound is the only one)");
        }
    }
    if (const auto* spawnerPick = optional_member(object, "spawnerPick")) {
        rules.spawnerPick = parse_spawner_pick(*spawnerPick, drill, path + ".spawnerPick");
    }
    if (const auto* healOnKill = optional_member(object, "healOnKill")) {
        rules.healOnKill = require_bool(*healOnKill, drill, path + ".healOnKill");
    }
    if (const auto* shieldOnKill = optional_member(object, "shieldOnKill")) {
        rules.shieldOnKill = require_bool(*shieldOnKill, drill, path + ".shieldOnKill");
    }
    if (const auto* shieldAmount = optional_member(object, "shieldAmount")) {
        rules.shieldAmount = require_number(*shieldAmount, drill, path + ".shieldAmount");
        if (*rules.shieldAmount < 0.0) {
            fail(drill, path + ".shieldAmount", "must be at least 0");
        }
    }
    if (const auto* limitedAmmo = optional_member(object, "limitedAmmo")) {
        rules.limitedAmmo = require_bool(*limitedAmmo, drill, path + ".limitedAmmo");
    }
    if (const auto* moment = optional_member(object, "moment")) {
        const auto& momentObject = require_object(*moment, drill, path + ".moment");
        SceneMoment parsed;
        if (const auto* parSeconds = optional_member(momentObject, "parSeconds")) {
            parsed.parSeconds = require_number(*parSeconds, drill, path + ".moment.parSeconds");
        }
        rules.moment = parsed;
    }
    if (const auto* agent = optional_member(object, "agent")) {
        const auto value = require_string(*agent, drill, path + ".agent");
        if (agent_from_string(value) == AgentId::none && value != "none") {
            fail(drill, path + ".agent", "unknown agent");
        }
        rules.agent = value;
    }
    if (const auto* abilities = optional_member(object, "abilities")) {
        rules.abilities = require_bool(*abilities, drill, path + ".abilities");
    }
    rules.extras = extras_of(object,
        {"duration", "scoring", "weapon", "playerMovable", "fireMode", "playerDeath",
            "spawnerPick", "healOnKill", "shieldOnKill", "shieldAmount", "limitedAmmo",
            "moment", "agent", "abilities"});
    return rules;
}

DrillIdentity parse_item(const json& value, std::string_view drill)
{
    const std::string path = std::string("item");
    const auto& object = require_object(value, drill, path);
    DrillIdentity item;
    item.name = require_string(require_member(object, "name", drill, path), drill, path + ".name");
    item.description = require_string(
        require_member(object, "description", drill, path), drill, path + ".description");
    item.type = parse_drill_type(
        require_string(require_member(object, "type", drill, path), drill, path + ".type"), drill,
        path + ".type");
    if (const auto* mapId = optional_member(object, "mapId")) {
        item.mapId = require_string(*mapId, drill, path + ".mapId");
        if (!is_upstream_map(*item.mapId)) {
            fail(drill, path + ".mapId",
                "unknown map \"" + *item.mapId + "\" (expected one of the eleven map ids or null)");
        }
    }
    item.shareCode =
        require_string(require_member(object, "shareCode", drill, path), drill,
            path + ".shareCode");
    item.sceneKey = require_string(
        require_member(object, "sceneKey", drill, path), drill, path + ".sceneKey");
    item.sort = require_integer(
        require_member(object, "sort", drill, path), drill, path + ".sort");
    item.featured = require_bool(
        require_member(object, "featured", drill, path), drill, path + ".featured");
    item.status = require_integer(
        require_member(object, "status", drill, path), drill, path + ".status");
    item.playCount = require_integer(
        require_member(object, "playCount", drill, path), drill, path + ".playCount");
    if (const auto* parSeconds = optional_member(object, "parSeconds")) {
        item.parSeconds = require_number(*parSeconds, drill, path + ".parSeconds");
    }
    if (const auto* docBytes = optional_member(object, "docBytes")) {
        item.docBytes = require_integer(*docBytes, drill, path + ".docBytes");
    } else {
        item.docBytes = 0;
    }
    item.createTime = require_string(
        require_member(object, "createTime", drill, path), drill, path + ".createTime");
    item.updateTime = require_string(
        require_member(object, "updateTime", drill, path), drill, path + ".updateTime");
    return item;
}

DrillSceneIdentity parse_scene_identity(const json& value, std::string_view drill)
{
    const std::string path = std::string("scene");
    const auto& object = require_object(value, drill, path);
    DrillSceneIdentity scene;
    scene.authorNickname = require_string(
        require_member(object, "authorNickname", drill, path), drill, path + ".authorNickname");
    scene.authorUid = require_string(
        require_member(object, "authorUid", drill, path), drill, path + ".authorUid");
    scene.blockCount = require_integer(
        require_member(object, "blockCount", drill, path), drill, path + ".blockCount");
    scene.description = require_string(
        require_member(object, "description", drill, path), drill, path + ".description");
    return scene;
}

void require_unique_ids(const std::vector<std::string>& ids, std::string_view drill,
    const std::string& path, std::string_view what)
{
    std::set<std::string> seen;
    for (const auto& id : ids) {
        if (!seen.insert(id).second) {
            fail(drill, path, "duplicate " + std::string(what) + " id \"" + id + "\"");
        }
    }
}

} // namespace

std::string_view to_string(BlockShape shape)
{
    switch (shape) {
    case BlockShape::box:
        return "box";
    case BlockShape::plane:
        return "plane";
    case BlockShape::ramp:
        return "ramp";
    case BlockShape::cylinder:
        return "cylinder";
    case BlockShape::hollow:
        return "hollow";
    case BlockShape::opening:
        return "opening";
    case BlockShape::arch:
        return "arch";
    case BlockShape::stairs:
        return "stairs";
    }
    return "box";
}

std::string_view to_string(BodyShape shape)
{
    return shape == BodyShape::sphere ? "sphere" : "humanoid";
}

std::string_view to_string(SpawnerKind kind)
{
    return kind == SpawnerKind::area ? "area" : "fixed";
}

std::string_view to_string(BehaviorKind kind)
{
    switch (kind) {
    case BehaviorKind::replay:
        return "replay";
    case BehaviorKind::strafe:
        return "strafe";
    case BehaviorKind::jump:
        return "jump";
    case BehaviorKind::path:
        return "path";
    case BehaviorKind::cross:
        return "cross";
    case BehaviorKind::shooter:
        return "shooter";
    case BehaviorKind::respawn:
        return "respawn";
    case BehaviorKind::sway:
        return "sway";
    case BehaviorKind::decay:
        return "decay";
    }
    return "respawn";
}

std::string_view to_string(DrillType type)
{
    switch (type) {
    case DrillType::aim:
        return "aim";
    case DrillType::hold:
        return "hold";
    case DrillType::flash:
        return "flash";
    case DrillType::moment:
        return "moment";
    case DrillType::basic:
        return "basic";
    }
    return "aim";
}

std::vector<std::string_view> upstream_map_ids()
{
    return {kMapIds.begin(), kMapIds.end()};
}

bool is_upstream_map(std::string_view map_id)
{
    return std::find(kMapIds.begin(), kMapIds.end(), map_id) != kMapIds.end();
}

SceneDocError::SceneDocError(std::string drill, std::string field, std::string message)
    : std::runtime_error("drill \"" + drill + "\": field \"" + field + "\": " + message),
      drill_(std::move(drill)),
      field_(std::move(field))
{
}

SceneDoc parse_scene_doc(const json& doc, std::string_view drill)
{
    const std::string path = std::string("scene.doc");
    const auto& object = require_object(doc, drill, path);
    const auto version = require_integer(
        require_member(object, "schemaVersion", drill, path), drill, path + ".schemaVersion");
    if (version != 2) {
        fail(drill, path + ".schemaVersion",
            "unsupported scene version " + std::to_string(version) + " (2 required)");
    }
    SceneDoc parsed;
    parsed.schemaVersion = static_cast<int>(version);
    parsed.meta = parse_meta(
        require_member(object, "meta", drill, path), drill);
    parsed.environment = parse_environment(
        require_member(object, "environment", drill, path), drill);
    parsed.blocks = [&] {
        const auto& array = require_array(
            require_member(object, "blocks", drill, path), drill, path + ".blocks");
        std::vector<SceneBlock> blocks;
        blocks.reserve(array.size());
        for (std::size_t i = 0; i < array.size(); ++i) {
            blocks.push_back(parse_block(array[i], drill, indexed(path + ".blocks", i)));
        }
        return blocks;
    }();
    parsed.playerSpawn = parse_player_spawn(
        require_member(object, "playerSpawn", drill, path), drill, path + ".playerSpawn");
    if (const auto* playerSpawns = optional_member(object, "playerSpawns")) {
        const auto& array = require_array(*playerSpawns, drill, path + ".playerSpawns");
        parsed.playerSpawns.reserve(array.size());
        for (std::size_t i = 0; i < array.size(); ++i) {
            parsed.playerSpawns.push_back(
                parse_player_spawn(array[i], drill, indexed(path + ".playerSpawns", i)));
        }
    }
    parsed.spawners = [&] {
        const auto& array = require_array(
            require_member(object, "spawners", drill, path), drill, path + ".spawners");
        std::vector<SceneSpawner> spawners;
        spawners.reserve(array.size());
        for (std::size_t i = 0; i < array.size(); ++i) {
            spawners.push_back(parse_spawner(array[i], drill, indexed(path + ".spawners", i)));
        }
        return spawners;
    }();
    parsed.actors = [&] {
        const auto& array = require_array(
            require_member(object, "actors", drill, path), drill, path + ".actors");
        std::vector<SceneActor> actors;
        actors.reserve(array.size());
        for (std::size_t i = 0; i < array.size(); ++i) {
            actors.push_back(parse_actor(array[i], drill, indexed(path + ".actors", i)));
        }
        return actors;
    }();
    parsed.rules = parse_rules(require_member(object, "rules", drill, path), drill);
    parsed.extras = extras_of(object,
        {"schemaVersion", "meta", "environment", "blocks", "playerSpawn", "playerSpawns",
            "spawners", "actors", "rules"});
    return parsed;
}

SceneDoc parse_scene_doc_text(std::string_view text, std::string_view drill)
{
    json doc;
    try {
        doc = json::parse(text.begin(), text.end());
    } catch (const json::parse_error& error) {
        fail(drill, "scene.doc", std::string("is not valid JSON: ") + error.what());
    }
    return parse_scene_doc(doc, drill);
}

DrillFile parse_drill(const json& file, std::string source)
{
    const std::string drill = source;
    const auto& root = require_object(file, drill, "root");
    DrillFile parsed;
    parsed.source = std::move(source);
    parsed.item = parse_item(require_member(root, "item", drill, ""), drill);
    const auto& scene =
        require_object(require_member(root, "scene", drill, ""), drill, "scene");
    parsed.scene = parse_scene_identity(scene, drill);
    const auto& docValue = require_member(scene, "doc", drill, "scene");
    if (docValue.is_string()) {
        parsed.doc = parse_scene_doc_text(docValue.get<std::string>(), drill);
    } else if (docValue.is_object()) {
        parsed.doc = parse_scene_doc(docValue, drill);
    } else {
        fail(drill, "scene.doc", "expected an object or a JSON string");
    }
    parsed.warnings = validate_scene_doc(parsed.doc, drill);
    return parsed;
}

DrillFile load_drill(const std::filesystem::path& path)
{
    const auto file = read_json(path);
    return parse_drill(file, path.filename().string());
}

std::vector<SceneDocWarning> validate_scene_doc(const SceneDoc& doc, std::string_view drill)
{
    std::vector<SceneDocWarning> warnings;
    if (doc.environment.map && !is_upstream_map(*doc.environment.map)) {
        fail(drill, "scene.doc.environment.map",
            "unknown map \"" + *doc.environment.map
                + "\" (expected one of the eleven map ids or absent)");
    }
    if (!(doc.rules.duration > 0.0 && doc.rules.duration <= kMaxDurationSeconds)) {
        fail(drill, "scene.doc.rules.duration",
            "must be between 0 and " + std::to_string(static_cast<int>(kMaxDurationSeconds))
                + " seconds");
    }

    std::vector<std::string> blockIds;
    blockIds.reserve(doc.blocks.size());
    for (const auto& block : doc.blocks) {
        blockIds.push_back(block.id);
    }
    require_unique_ids(blockIds, drill, "scene.doc.blocks", "block");

    std::vector<std::string> actorIds;
    actorIds.reserve(doc.actors.size());
    for (const auto& actor : doc.actors) {
        actorIds.push_back(actor.id);
    }
    require_unique_ids(actorIds, drill, "scene.doc.actors", "actor");
    const std::set<std::string> actorSet(actorIds.begin(), actorIds.end());

    std::vector<std::string> spawnerIds;
    spawnerIds.reserve(doc.spawners.size());
    for (std::size_t i = 0; i < doc.spawners.size(); ++i) {
        const auto& spawner = doc.spawners[i];
        spawnerIds.push_back(spawner.id);
        if (!actorSet.contains(spawner.actorTemplateId)) {
            fail(drill, indexed("scene.doc.spawners", i) + ".actorTemplateId",
                "refers to actor \"" + spawner.actorTemplateId + "\", which does not exist");
        }
    }
    require_unique_ids(spawnerIds, drill, "scene.doc.spawners", "spawner");

    if (doc.rules.spawnerPick) {
        const auto& pick = *doc.rules.spawnerPick;
        if (pick.count < 0) {
            fail(drill, "scene.doc.rules.spawnerPick.count",
                "must be a whole number of at least 0");
        }
        const std::set<std::string> spawnerSet(spawnerIds.begin(), spawnerIds.end());
        for (std::size_t i = 0; i < pick.pool.size(); ++i) {
            if (!spawnerSet.contains(pick.pool[i])) {
                warnings.push_back(SceneDocWarning{indexed("scene.doc.rules.spawnerPick.pool", i),
                    "refers to spawner \"" + pick.pool[i]
                        + "\", which does not exist; upstream ignores stale pool ids"});
            }
        }
    }
    return warnings;
}

} // namespace av::sim
