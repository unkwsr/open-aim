#pragma once

#include <cstdint>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace av::sim {

// Upstream scene doc v2 (schemaVersion 2) as written by the Studio compiler and
// stored in scenarios/*.json. Field names and defaults are documented in
// docs/DRILLS.md.

// Drill docs place objects in metres in the game's world space.
struct ScenePoint {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

struct ScenePoint2 {
    double x = 0.0;
    double z = 0.0;
};

struct HunterLeakBox {
    double x = 0.0;
    double z = 0.0;
    double h = 0.0;
};

// Compressed walkable floor grid emitted by Studio for map-aware Hunter bots.
struct HunterWalkGrid {
    double x0 = 0.0;
    double z0 = 0.0;
    double c = 0.5;
    int w = 0;
    int h = 0;
    double base = 0.0;
    double q = 0.02;
    std::string runs;
    std::string ys;
};

// Upstream writes random draws as a two element [min, max] array and samples
// uniformly between the ends (never a fixed value).
struct SceneRange {
    double min = 0.0;
    double max = 0.0;
};

enum class BlockShape { box, plane, ramp, cylinder, hollow, opening, arch, stairs };
enum class BodyShape { humanoid, sphere };
enum class SpawnerKind { fixed, area };
enum class BehaviorKind { replay, strafe, jump, path, cross, shooter, respawn, sway, decay };
enum class DrillType { aim, hold, flash, moment, basic };

[[nodiscard]] std::string_view to_string(BlockShape shape);
[[nodiscard]] std::string_view to_string(BodyShape shape);
[[nodiscard]] std::string_view to_string(SpawnerKind kind);
[[nodiscard]] std::string_view to_string(BehaviorKind kind);
[[nodiscard]] std::string_view to_string(DrillType type);

// The eleven map ids upstream ships (app/site/local-api/maps @f74986c). A null
// map id means AimVal's empty arena.
[[nodiscard]] std::vector<std::string_view> upstream_map_ids();
[[nodiscard]] bool is_upstream_map(std::string_view map_id);

// Raised for a malformed or unsupported drill. `field` is the JSON path inside
// the drill file, e.g. "scene.doc.actors[2].behaviors[0].kind".
class SceneDocError : public std::runtime_error {
public:
    SceneDocError(std::string drill, std::string field, std::string message);

    [[nodiscard]] const std::string& drill() const noexcept { return drill_; }
    [[nodiscard]] const std::string& field() const noexcept { return field_; }

private:
    std::string drill_;
    std::string field_;
};

// A tolerated upstream quirk, reported instead of rejected. The shipped corpus
// has pool ids left behind after a spawner was deleted; upstream ignores them.
struct SceneDocWarning {
    std::string field;
    std::string message;
};

// item and scene identity fields (docs/CONTENT_FORMATS.md "Drills").
struct DrillIdentity {
    std::string name;
    std::string description;
    DrillType type = DrillType::aim;
    std::optional<std::string> mapId; // null for the empty arena
    std::string shareCode;
    std::string sceneKey;
    std::int64_t sort = 0;
    bool featured = false;
    std::int64_t status = 0;
    std::int64_t playCount = 0;
    std::optional<double> parSeconds;
    std::int64_t docBytes = 0;
    std::string createTime;
    std::string updateTime;
};

struct DrillSceneIdentity {
    std::string authorNickname;
    std::string authorUid;
    std::int64_t blockCount = 0;
    std::string description;
};

struct SceneMeta {
    std::string id;
    std::string name;
    std::int64_t seed = 0;
    double createdAt = 0.0;
};

struct BlockHole {
    double width = 0.0;
    double height = 0.0;
    double offsetX = 0.0;
    double offsetY = 0.0;
};

struct SceneEnvironment {
    std::string skyColor;
    double fogNear = 0.0;
    double fogFar = 0.0;
    double ambientIntensity = 0.0;
    double keyLightIntensity = 0.0;
    // Missing means fog is on; only an explicit false disables it.
    std::optional<bool> fogEnabled;
    // Missing or null selects AimVal's empty arena.
    std::optional<std::string> map;
    // Missing means legacy lighting: the stored intensities are multiplied by
    // 1.55 (ambient) and 2.2 (key) before use. Upstream also accepts only 2.
    std::optional<std::int64_t> lightingVersion;
    std::optional<double> studioArenaSize;
    std::optional<bool> blockEdges;
    std::optional<ScenePoint> sunDirection;
    std::optional<std::string> sunColor;
    std::optional<std::string> skyLightColor;
    std::optional<double> bounceIntensity;
    std::optional<std::string> bounceColor;
    nlohmann::json extras = nlohmann::json::object();

    [[nodiscard]] bool fog_enabled() const { return fogEnabled.value_or(true); }
    [[nodiscard]] bool legacy_lighting() const { return lightingVersion != 2; }
};

struct SceneBlock {
    std::string id;
    BlockShape shape = BlockShape::box;
    ScenePoint position;
    double rotationY = 0.0;
    ScenePoint size;
    std::string color;
    // Upstream only collides blocks whose `collidable` is true, so a missing
    // flag means the block is visual only.
    bool collidable = false;
    // Missing means true: the block stops bullets.
    std::optional<bool> bulletCollidable;
    std::optional<bool> transparent;
    std::optional<std::string> surface;
    std::optional<std::string> surfaceSeam;
    std::optional<double> surfaceScale;
    std::optional<std::string> surfaceStyle;
    std::optional<double> thickness;
    std::optional<std::int64_t> steps;
    std::vector<std::string> openFaces;
    std::optional<BlockHole> hole;
    std::optional<double> archRise;
    nlohmann::json extras = nlohmann::json::object();

    [[nodiscard]] bool stops_bullets() const { return bulletCollidable.value_or(true); }
};

struct PlayerSpawn {
    ScenePoint position;
    double yaw = 0.0;
};

struct SpawnerTrigger {
    double ax = 0.0;
    double az = 0.0;
    double bx = 0.0;
    double bz = 0.0;
};

enum class CrosshairZone { any, head, body };

struct CrosshairTrigger {
    std::vector<std::string> targets; // template ids of holder/bait bots to watch
    CrosshairZone zone = CrosshairZone::any;
    double coneDeg = 0.0;             // 0 = exact hitbox raycast; >0 = angular cone (deg)
    bool requireSight = true;         // blocked by map geometry & smoke
    SceneRange dwell{0.0, 0.0};       // seconds crosshair must remain on target
    SceneRange delay{0.0, 0.0};       // reaction delay (seconds) after trigger before spawn/wake
    bool resetOnLeave = true;         // reset dwell timer if crosshair leaves target
    bool repeatable = true;           // allow re-triggering on subsequent cycles/respawns
    bool holdShooter = false;         // for pre-spawned hold-then-swing: suppress shooting while held
};

struct SceneSpawner {
    std::string id;
    // fixed places the actor exactly at position; area (and a missing kind)
    // picks a point inside the size box, which is the position when size is 0.
    SpawnerKind kind = SpawnerKind::area;
    std::string actorTemplateId;
    ScenePoint position;
    ScenePoint size;
    std::int64_t maxAlive = 1;
    SceneRange spawnDelay;
    std::optional<bool> faceTarget;
    std::optional<bool> groundSnap;
    std::optional<std::string> name;
    std::optional<double> rotationY;
    std::optional<std::string> pacing; // "fill" or "one"
    std::optional<std::int64_t> slotCount;
    std::optional<std::int64_t> columns;
    std::optional<std::int64_t> rows;
    std::optional<double> minShowGap;
    std::optional<double> minAngularGap;
    std::optional<double> minAngularGapFromPrevious;
    std::optional<SpawnerTrigger> trigger;
    std::vector<std::string> afterKill; // template ids that arm this spawner
    std::optional<SceneRange> afterKillFirst; // first delay after a kill, seconds
    std::optional<CrosshairTrigger> crosshairTrigger;
    nlohmann::json extras = nlohmann::json::object();
};

struct ActorBody {
    // Anything that is not "sphere" is drawn and simulated as a humanoid.
    BodyShape shape = BodyShape::humanoid;
    double headSize = 1.0;
    std::optional<double> bodyWidth;
    std::optional<double> bodyHeight;
    std::optional<std::string> weapon;
    std::optional<std::string> look; // agent model id
    std::optional<std::string> motion;
    std::optional<std::string> weaponPose;
    std::optional<double> radius; // spheres only
    std::optional<bool> dropWeapon;
    nlohmann::json extras = nlohmann::json::object();

    // Upstream scales every hitbox by headSize when it is positive and by 1 otherwise.
    [[nodiscard]] double hitbox_scale() const { return headSize > 0.0 ? headSize : 1.0; }
    [[nodiscard]] double sphere_radius() const { return radius.value_or(0.36 * headSize); }
    [[nodiscard]] std::string_view animation_motion() const
    {
        return motion ? std::string_view(*motion) : std::string_view("stand");
    }
};

struct BehaviorPause {
    double at = 0.0;
    double wait = 0.0;
};

struct BehaviorLegSpeed {
    double at = 0.0;
    double speed = 0.0;
};

struct BehaviorFlashStop {
    double at = 0.0;
    ScenePoint target;
    double wait = 0.0;
    std::optional<std::string> agent;
    std::optional<std::string> curve;
    std::optional<ScenePoint> normal;
    nlohmann::json extras = nlohmann::json::object();
};

// respawn: the bot comes back after `delay`. `mode` is "never", "inPlace" or
// "reSpawner"; missing behaves like a respawn (anything but "never").
struct RespawnBehavior {
    SceneRange delay;
    std::optional<std::string> mode;
    nlohmann::json extras = nlohmann::json::object();

    [[nodiscard]] bool respawns() const { return mode.value_or("inPlace") != "never"; }
};

// shooter: the bot aims at the player and fires. Times are seconds, angles degrees.
struct ShooterBehavior {
    std::string difficulty; // "easy" or "hard"
    // "weapon" fires with the gun's rate. Missing means it does not (upstream
    // compares cadence === "weapon").
    std::optional<std::string> cadence;
    SceneRange reaction;
    double aimErrorDeg = 0.0;
    double maxRangeM = 0.0;
    std::optional<std::string> engage; // "stop" or "move"
    std::optional<SceneRange> resumeDelay;
    std::optional<SceneRange> fireInterval;
    std::optional<SceneRange> rePeekReaction;
    nlohmann::json extras = nlohmann::json::object();
};

// cross: walks a crossing route, optionally pausing and throwing flashes.
struct CrossBehavior {
    std::vector<ScenePoint> waypoints;
    double speed = 0.0;
    SceneRange interval;
    std::optional<SceneRange> killDelay;
    bool killImmediate = false;
    bool respawn = false;
    bool counterStrafe = false;
    std::vector<BehaviorPause> pauses;
    std::vector<BehaviorLegSpeed> legSpeeds;
    std::vector<BehaviorFlashStop> flashStops;
    nlohmann::json extras = nlohmann::json::object();
};

// strafe: side to side around the spawn point.
struct StrafeBehavior {
    SceneRange speed;
    SceneRange travel;
    std::optional<SceneRange> dwell;
    std::optional<std::vector<double>> tap; // [chance, distance m, amount]
    std::optional<std::vector<double>> burst; // duel: chance, min/max taps, step range, pause range
    std::optional<std::vector<double>> hold; // duel: chance, min/max hold seconds
    std::optional<SceneRange> turn; // ad-custom-v1: seconds a direction is kept (distance = speed x time)
    bool counterStrafe = false;
    nlohmann::json extras = nlohmann::json::object();
};

// replay: a recorded run or live mirror behavior. frames hold six numbers per
// sample (x, y, z and three more), smokes hold four numbers per smoke (seconds, x, y, z).
struct ReplayBehavior {
    double hz = 0.0;
    std::string playback; // "loop", "pingpong" or "once"
    std::string hold; // "move" or "stop"
    std::string fireWhen; // "mine" or "sees"
    bool randomStart = false;
    std::optional<double> speed;
    std::optional<double> delay;
    std::vector<double> frames;
    std::vector<double> smokes;
    std::optional<int> live;
    std::optional<double> tx;
    std::optional<double> tz;
    std::optional<double> side;
    std::optional<double> depth;
    std::optional<double> lag;
    std::optional<double> reach;
    std::optional<double> maxSpeed;
    std::vector<double> solids; // [cx, cz, halfX, halfZ, cos, sin, ...]
    std::vector<double> bounds; // [x0, x1, z0, z1]
    std::optional<std::string> gridKey;
    // Hunter v1 / v2 fields (live == 2).
    std::optional<int> hv;
    std::optional<std::string> hid;
    std::optional<double> runSpeed;
    std::optional<double> holdRange;
    std::optional<double> closeRange;
    std::optional<double> jiggle;
    std::optional<int> fight; // 1 = A-D + push, 2 = wide peek once, 3 = run in
    std::optional<double> leakRange;
    std::optional<HunterLeakBox> leakBox;
    std::optional<ScenePoint2> peekFrom;
    std::optional<ScenePoint2> peekDir;
    std::optional<double> peekDist;
    std::optional<ScenePoint2> peekA;
    std::optional<ScenePoint2> peekB;
    std::optional<std::string> jigglePeek; // "jiggle" or "random"
    std::optional<std::string> pose; // "crouch", "jump" or "random"
    std::optional<double> jumpHeight;
    std::optional<ScenePoint2> stopAt;
    std::optional<double> accel;
    std::optional<double> keep;
    std::vector<ScenePoint2> dots;
    std::vector<ScenePoint2> vias;
    std::vector<std::string> moves;
    std::vector<std::string> after;
    std::vector<std::string> fights;
    std::optional<SceneRange> adTurn; // ad-custom-v1: Hunter A-D time per direction
    std::optional<SceneRange> adPause; // ad-custom-v1: Hunter A-D stop at each turn
    std::optional<double> chaos;
    std::optional<HunterWalkGrid> walk;
    nlohmann::json extras = nlohmann::json::object();
};

// path: walks a route, optionally looping.
struct PathBehavior {
    std::vector<ScenePoint> waypoints;
    double speed = 0.0;
    bool loop = false;
    bool counterStrafe = false;
    std::vector<BehaviorPause> pauses;
    nlohmann::json extras = nlohmann::json::object();
};

// jump: hops in place on a timer.
struct JumpBehavior {
    double height = 0.0;
    SceneRange interval;
    std::optional<bool> playerGravity;
    nlohmann::json extras = nlohmann::json::object();
};

// sway: sinusoidal target drift along local horizontal axis and vertical golden-ratio axis.
struct SwayBehavior {
    struct Amplitude {
        double x = 0.0;
        double y = 0.0;
    };
    Amplitude amplitude;
    double frequency = 0.0;
    std::optional<std::string> unit;
    nlohmann::json extras = nlohmann::json::object();
};

// decay: target grows in, then shrinks over lifetime and expires.
struct DecayBehavior {
    double lifetime = 0.0;
    double growTime = 0.0;
    double minScale = 0.0;
    nlohmann::json extras = nlohmann::json::object();
};

using BehaviorData = std::variant<ReplayBehavior,
    StrafeBehavior,
    JumpBehavior,
    PathBehavior,
    CrossBehavior,
    ShooterBehavior,
    RespawnBehavior,
    SwayBehavior,
    DecayBehavior>;

struct Behavior {
    BehaviorKind kind = BehaviorKind::respawn;
    BehaviorData data = RespawnBehavior{};

    template <typename T>
    [[nodiscard]] const T* as() const
    {
        return std::get_if<T>(&data);
    }
};

struct ActorStudioCrouch {
    SceneRange duration;
    SceneRange interval;
    bool still = false;
};

struct SceneActor {
    std::string id;
    std::string name;
    ActorBody body;
    std::string color;
    std::optional<double> health;
    std::optional<double> armor;
    std::optional<bool> hitSlow;
    std::optional<double> leaveAfter;
    std::optional<bool> dotBody;
    std::optional<ActorStudioCrouch> studioCrouch;
    std::optional<CrosshairTrigger> crosshairTrigger;
    std::vector<Behavior> behaviors;
    nlohmann::json extras = nlohmann::json::object();
};

struct SpawnerPick {
    std::vector<std::string> pool;
    std::int64_t count = 0;
};

struct SceneMoment {
    std::optional<double> parSeconds;
};

struct SceneRules {
    double duration = 0.0;
    std::string scoring; // "clicking" or "tracking"
    std::string weapon;
    bool playerMovable = false;
    std::string fireMode; // "hold" or "single"
    std::optional<std::string> playerDeath; // "endRound"
    std::optional<SpawnerPick> spawnerPick;
    std::optional<bool> healOnKill;
    std::optional<bool> shieldOnKill;
    std::optional<double> shieldAmount;
    std::optional<bool> limitedAmmo;
    std::optional<SceneMoment> moment;
    std::optional<std::string> agent; // Native roster ID or "none".
    std::optional<bool> abilities; // false disables the selected kit in this scene.
    nlohmann::json extras = nlohmann::json::object();
};

struct SceneDoc {
    int schemaVersion = 2;
    SceneMeta meta;
    SceneEnvironment environment;
    std::vector<SceneBlock> blocks;
    PlayerSpawn playerSpawn;
    std::vector<PlayerSpawn> playerSpawns;
    std::vector<SceneSpawner> spawners;
    std::vector<SceneActor> actors;
    SceneRules rules;
    // Top level keys this milestone does not type yet (dispatchers, props, waves).
    nlohmann::json extras = nlohmann::json::object();

    [[nodiscard]] bool empty_arena() const { return !environment.map.has_value(); }
};

struct DrillFile {
    std::string source; // file name, e.g. "abyss-a-main-pre-aim-easy.json"
    DrillIdentity item;
    DrillSceneIdentity scene;
    SceneDoc doc;
    std::vector<SceneDocWarning> warnings;
};

// Parses a scene doc object (schemaVersion 2), checking shape, field types,
// unknown behavior kinds and range forms. Cross references (spawner templates,
// spawner pick pool, map ids) are checked by validate_scene_doc.
[[nodiscard]] SceneDoc parse_scene_doc(const nlohmann::json& doc, std::string_view drill);

// Same, for scene.doc stored as a JSON string.
[[nodiscard]] SceneDoc parse_scene_doc_text(std::string_view text, std::string_view drill);

// Parses item, scene identity and scene.doc (object or string) and validates.
[[nodiscard]] DrillFile parse_drill(const nlohmann::json& file, std::string source);

// Reads and parses one scenarios/*.json file.
[[nodiscard]] DrillFile load_drill(const std::filesystem::path& path);

// Checks map ids, duplicate ids and spawner template references. A spawner pick
// pool entry with no matching spawner is reported as a warning, not an error,
// because upstream ignores those and two shipped drills carry one.
[[nodiscard]] std::vector<SceneDocWarning> validate_scene_doc(
    const SceneDoc& doc, std::string_view drill);

// Round trips the typed part of the doc, plus untyped extras, for tooling.
[[nodiscard]] nlohmann::json to_json(const SceneDoc& doc);
[[nodiscard]] nlohmann::json to_json(const DrillFile& drill);

// Compact per drill record: identity plus actor, spawner, block and behavior
// kind counts. Used by tools/drills/summary.mjs.
[[nodiscard]] nlohmann::json summary_json(const DrillFile& drill);

} // namespace av::sim
