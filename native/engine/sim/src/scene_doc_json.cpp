#include "av/sim/scene_doc.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

// Serialises the typed scene doc back to JSON for tools/drills/summary.mjs and
// for debugging. Field names are upstream's; untyped extras are copied back
// verbatim so nothing is lost.

namespace av::sim {

namespace {

using json = nlohmann::json;

json point_json(const ScenePoint& point)
{
    return json{{"x", point.x}, {"y", point.y}, {"z", point.z}};
}

json point2_json(const ScenePoint2& point)
{
    return json{{"x", point.x}, {"z", point.z}};
}

json points2_json(const std::vector<ScenePoint2>& points)
{
    json array = json::array();
    for (const auto& point : points) {
        array.push_back(point2_json(point));
    }
    return array;
}

json range_json(const SceneRange& range)
{
    return json::array({range.min, range.max});
}

json merge_extras(json object, const json& extras)
{
    for (const auto& [key, value] : extras.items()) {
        if (!object.contains(key)) {
            object[key] = value;
        }
    }
    return object;
}

json behavior_json(const Behavior& behavior)
{
    json object = json::object();
    object["kind"] = to_string(behavior.kind);
    switch (behavior.kind) {
    case BehaviorKind::respawn: {
        const auto& respawn = std::get<RespawnBehavior>(behavior.data);
        object["delay"] = range_json(respawn.delay);
        if (respawn.mode) {
            object["mode"] = *respawn.mode;
        }
        return merge_extras(std::move(object), respawn.extras);
    }
    case BehaviorKind::shooter: {
        const auto& shooter = std::get<ShooterBehavior>(behavior.data);
        object["difficulty"] = shooter.difficulty;
        if (shooter.cadence) {
            object["cadence"] = *shooter.cadence;
        }
        object["reaction"] = range_json(shooter.reaction);
        object["aimErrorDeg"] = shooter.aimErrorDeg;
        object["maxRangeM"] = shooter.maxRangeM;
        if (shooter.engage) {
            object["engage"] = *shooter.engage;
        }
        if (shooter.resumeDelay) {
            object["resumeDelay"] = range_json(*shooter.resumeDelay);
        }
        if (shooter.fireInterval) {
            object["fireInterval"] = range_json(*shooter.fireInterval);
        }
        if (shooter.rePeekReaction) {
            object["rePeekReaction"] = range_json(*shooter.rePeekReaction);
        }
        return merge_extras(std::move(object), shooter.extras);
    }
    case BehaviorKind::cross: {
        const auto& cross = std::get<CrossBehavior>(behavior.data);
        json waypoints = json::array();
        for (const auto& point : cross.waypoints) {
            waypoints.push_back(point_json(point));
        }
        object["waypoints"] = std::move(waypoints);
        object["speed"] = cross.speed;
        object["interval"] = range_json(cross.interval);
        if (cross.killDelay) {
            object["killDelay"] = range_json(*cross.killDelay);
        }
        object["killImmediate"] = cross.killImmediate;
        object["respawn"] = cross.respawn;
        object["counterStrafe"] = cross.counterStrafe;
        if (!cross.pauses.empty()) {
            json pauses = json::array();
            for (const auto& pause : cross.pauses) {
                pauses.push_back(json{{"at", pause.at}, {"wait", pause.wait}});
            }
            object["pauses"] = std::move(pauses);
        }
        if (!cross.legSpeeds.empty()) {
            json speeds = json::array();
            for (const auto& speed : cross.legSpeeds) {
                speeds.push_back(json{{"at", speed.at}, {"speed", speed.speed}});
            }
            object["legSpeeds"] = std::move(speeds);
        }
        if (!cross.flashStops.empty()) {
            json stops = json::array();
            for (const auto& stop : cross.flashStops) {
                json item = json{{"at", stop.at}, {"target", point_json(stop.target)},
                    {"wait", stop.wait}};
                if (stop.agent) {
                    item["agent"] = *stop.agent;
                }
                if (stop.curve) {
                    item["curve"] = *stop.curve;
                }
                if (stop.normal) {
                    item["normal"] = point_json(*stop.normal);
                }
                stops.push_back(merge_extras(std::move(item), stop.extras));
            }
            object["flashStops"] = std::move(stops);
        }
        return merge_extras(std::move(object), cross.extras);
    }
    case BehaviorKind::strafe: {
        const auto& strafe = std::get<StrafeBehavior>(behavior.data);
        object["speed"] = range_json(strafe.speed);
        object["travel"] = range_json(strafe.travel);
        if (strafe.dwell) {
            object["dwell"] = range_json(*strafe.dwell);
        }
        if (strafe.tap) {
            object["tap"] = *strafe.tap;
        }
        if (strafe.burst) {
            object["burst"] = *strafe.burst;
        }
        if (strafe.hold) {
            object["hold"] = *strafe.hold;
        }
        if (strafe.turn) {
            object["turn"] = range_json(*strafe.turn);
        }
        object["counterStrafe"] = strafe.counterStrafe;
        return merge_extras(std::move(object), strafe.extras);
    }
    case BehaviorKind::replay: {
        const auto& replay = std::get<ReplayBehavior>(behavior.data);
        object["hz"] = replay.hz;
        object["playback"] = replay.playback;
        object["hold"] = replay.hold;
        object["fireWhen"] = replay.fireWhen;
        object["randomStart"] = replay.randomStart;
        if (replay.speed) {
            object["speed"] = *replay.speed;
        }
        if (replay.delay) {
            object["delay"] = *replay.delay;
        }
        object["frames"] = replay.frames;
        if (!replay.smokes.empty()) {
            object["smokes"] = replay.smokes;
        }
        if (replay.live) {
            object["live"] = *replay.live;
        }
        if (replay.tx) {
            object["tx"] = *replay.tx;
        }
        if (replay.tz) {
            object["tz"] = *replay.tz;
        }
        if (replay.side) {
            object["side"] = *replay.side;
        }
        if (replay.depth) {
            object["depth"] = *replay.depth;
        }
        if (replay.lag) {
            object["lag"] = *replay.lag;
        }
        if (replay.reach) {
            object["reach"] = *replay.reach;
        }
        if (replay.maxSpeed) {
            object["maxSpeed"] = *replay.maxSpeed;
        }
        if (!replay.solids.empty()) {
            object["solids"] = replay.solids;
        }
        if (!replay.bounds.empty()) {
            object["bounds"] = replay.bounds;
        }
        if (replay.gridKey) {
            object["gridKey"] = *replay.gridKey;
        }
        if (replay.hv) {
            object["hv"] = *replay.hv;
        }
        if (replay.hid) {
            object["hid"] = *replay.hid;
        }
        if (replay.runSpeed) {
            object["runSpeed"] = *replay.runSpeed;
        }
        if (replay.holdRange) {
            object["holdRange"] = *replay.holdRange;
        }
        if (replay.closeRange) {
            object["closeRange"] = *replay.closeRange;
        }
        if (replay.jiggle) {
            object["jiggle"] = *replay.jiggle;
        }
        if (replay.fight) {
            object["fight"] = *replay.fight;
        }
        if (replay.leakRange) {
            object["leakRange"] = *replay.leakRange;
        }
        if (replay.leakBox) {
            object["leakBox"] = json{
                {"x", replay.leakBox->x}, {"z", replay.leakBox->z}, {"h", replay.leakBox->h}};
        }
        if (replay.peekFrom) {
            object["peekFrom"] = point2_json(*replay.peekFrom);
        }
        if (replay.peekDir) {
            object["peekDir"] = point2_json(*replay.peekDir);
        }
        if (replay.peekDist) {
            object["peekDist"] = *replay.peekDist;
        }
        if (replay.peekA) {
            object["peekA"] = point2_json(*replay.peekA);
        }
        if (replay.peekB) {
            object["peekB"] = point2_json(*replay.peekB);
        }
        if (replay.jigglePeek) {
            object["jigglePeek"] = *replay.jigglePeek;
        }
        if (replay.pose) {
            object["pose"] = *replay.pose;
        }
        if (replay.jumpHeight) {
            object["jumpHeight"] = *replay.jumpHeight;
        }
        if (replay.stopAt) {
            object["stopAt"] = point2_json(*replay.stopAt);
        }
        if (replay.accel) {
            object["accel"] = *replay.accel;
        }
        if (replay.keep) {
            object["keep"] = *replay.keep;
        }
        if (!replay.dots.empty() || replay.hv == 2) {
            object["dots"] = points2_json(replay.dots);
        }
        if (!replay.vias.empty() || replay.hv == 2) {
            object["vias"] = points2_json(replay.vias);
        }
        if (!replay.moves.empty()) {
            object["moves"] = replay.moves;
        }
        if (!replay.after.empty()) {
            object["after"] = replay.after;
        }
        if (!replay.fights.empty()) {
            object["fights"] = replay.fights;
        }
        if (replay.adTurn) {
            object["adTurn"] = range_json(*replay.adTurn);
        }
        if (replay.adPause) {
            object["adPause"] = range_json(*replay.adPause);
        }
        if (replay.chaos) {
            object["chaos"] = *replay.chaos;
        }
        if (replay.walk) {
            object["walk"] = json{{"x0", replay.walk->x0}, {"z0", replay.walk->z0},
                {"c", replay.walk->c}, {"w", replay.walk->w}, {"h", replay.walk->h},
                {"base", replay.walk->base}, {"q", replay.walk->q},
                {"runs", replay.walk->runs}, {"ys", replay.walk->ys}};
        }
        return merge_extras(std::move(object), replay.extras);
    }
    case BehaviorKind::path: {
        const auto& path = std::get<PathBehavior>(behavior.data);
        json waypoints = json::array();
        for (const auto& point : path.waypoints) {
            waypoints.push_back(point_json(point));
        }
        object["waypoints"] = std::move(waypoints);
        object["speed"] = path.speed;
        object["loop"] = path.loop;
        object["counterStrafe"] = path.counterStrafe;
        if (!path.pauses.empty()) {
            json pauses = json::array();
            for (const auto& pause : path.pauses) {
                pauses.push_back(json{{"at", pause.at}, {"wait", pause.wait}});
            }
            object["pauses"] = std::move(pauses);
        }
        return merge_extras(std::move(object), path.extras);
    }
    case BehaviorKind::jump: {
        const auto& jump = std::get<JumpBehavior>(behavior.data);
        object["height"] = jump.height;
        object["interval"] = range_json(jump.interval);
        if (jump.playerGravity) {
            object["playerGravity"] = *jump.playerGravity;
        }
        return merge_extras(std::move(object), jump.extras);
    }
    case BehaviorKind::sway: {
        const auto& sway = std::get<SwayBehavior>(behavior.data);
        object["amplitude"] = json{{"x", sway.amplitude.x}, {"y", sway.amplitude.y}};
        object["frequency"] = sway.frequency;
        if (sway.unit) {
            object["unit"] = *sway.unit;
        }
        return merge_extras(std::move(object), sway.extras);
    }
    case BehaviorKind::decay: {
        const auto& decay = std::get<DecayBehavior>(behavior.data);
        object["lifetime"] = decay.lifetime;
        object["growTime"] = decay.growTime;
        object["minScale"] = decay.minScale;
        return merge_extras(std::move(object), decay.extras);
    }
    }
    return object;
}

json block_json(const SceneBlock& block)
{
    json object = json{{"id", block.id}, {"shape", to_string(block.shape)},
        {"position", point_json(block.position)}, {"rotationY", block.rotationY},
        {"size", point_json(block.size)}, {"color", block.color},
        {"collidable", block.collidable}};
    if (block.bulletCollidable) {
        object["bulletCollidable"] = *block.bulletCollidable;
    }
    if (block.transparent) {
        object["transparent"] = *block.transparent;
    }
    if (block.surface) {
        object["surface"] = *block.surface;
    }
    if (block.surfaceSeam) {
        object["surfaceSeam"] = *block.surfaceSeam;
    }
    if (block.surfaceScale) {
        object["surfaceScale"] = *block.surfaceScale;
    }
    if (block.surfaceStyle) {
        object["surfaceStyle"] = *block.surfaceStyle;
    }
    if (block.thickness) {
        object["thickness"] = *block.thickness;
    }
    if (block.steps) {
        object["steps"] = *block.steps;
    }
    if (!block.openFaces.empty()) {
        object["openFaces"] = block.openFaces;
    }
    if (block.hole) {
        object["hole"] = json{{"width", block.hole->width}, {"height", block.hole->height},
            {"offsetX", block.hole->offsetX}, {"offsetY", block.hole->offsetY}};
    }
    if (block.archRise) {
        object["archRise"] = *block.archRise;
    }
    return merge_extras(std::move(object), block.extras);
}

json spawner_json(const SceneSpawner& spawner)
{
    json object = json{{"id", spawner.id}, {"kind", to_string(spawner.kind)},
        {"actorTemplateId", spawner.actorTemplateId},
        {"position", point_json(spawner.position)}, {"size", point_json(spawner.size)},
        {"maxAlive", spawner.maxAlive}, {"spawnDelay", range_json(spawner.spawnDelay)}};
    if (spawner.faceTarget) {
        object["faceTarget"] = *spawner.faceTarget;
    }
    if (spawner.groundSnap) {
        object["groundSnap"] = *spawner.groundSnap;
    }
    if (spawner.name) {
        object["name"] = *spawner.name;
    }
    if (spawner.rotationY) {
        object["rotationY"] = *spawner.rotationY;
    }
    if (spawner.pacing) {
        object["pacing"] = *spawner.pacing;
    }
    if (spawner.slotCount) {
        object["slotCount"] = *spawner.slotCount;
    }
    if (spawner.columns) {
        object["columns"] = *spawner.columns;
    }
    if (spawner.rows) {
        object["rows"] = *spawner.rows;
    }
    if (spawner.minShowGap) {
        object["minShowGap"] = *spawner.minShowGap;
    }
    if (spawner.minAngularGap) {
        object["minAngularGap"] = *spawner.minAngularGap;
    }
    if (spawner.minAngularGapFromPrevious) {
        object["minAngularGapFromPrevious"] = *spawner.minAngularGapFromPrevious;
    }
    if (spawner.trigger) {
        object["trigger"] = json{
            {"a", json{{"x", spawner.trigger->ax}, {"z", spawner.trigger->az}}},
            {"b", json{{"x", spawner.trigger->bx}, {"z", spawner.trigger->bz}}}};
    }
    if (!spawner.afterKill.empty()) {
        object["afterKill"] = spawner.afterKill;
    }
    if (spawner.afterKillFirst) {
        // `true` is the immediate first appearance (studio-trade-start-v1); a
        // [0, 0] pair means the same and came from it.
        if (spawner.afterKillFirst->min == 0.0 && spawner.afterKillFirst->max == 0.0) {
            object["afterKillFirst"] = true;
        } else {
            object["afterKillFirst"] = range_json(*spawner.afterKillFirst);
        }
    }
    if (spawner.crosshairTrigger) {
        const auto& ct = *spawner.crosshairTrigger;
        const char* zoneStr = ct.zone == CrosshairZone::head ? "head"
            : ct.zone == CrosshairZone::body ? "body" : "any";
        object["crosshairTrigger"] = json{
            {"targets", ct.targets},
            {"zone", zoneStr},
            {"coneDeg", ct.coneDeg},
            {"requireSight", ct.requireSight},
            {"dwell", range_json(ct.dwell)},
            {"delay", range_json(ct.delay)},
            {"resetOnLeave", ct.resetOnLeave},
            {"repeatable", ct.repeatable},
            {"holdShooter", ct.holdShooter}};
    }
    return merge_extras(std::move(object), spawner.extras);
}

json body_json(const ActorBody& body)
{
    json object = json{{"shape", to_string(body.shape)}, {"headSize", body.headSize}};
    if (body.bodyWidth) {
        object["bodyWidth"] = *body.bodyWidth;
    }
    if (body.bodyHeight) {
        object["bodyHeight"] = *body.bodyHeight;
    }
    if (body.weapon) {
        object["weapon"] = *body.weapon;
    }
    if (body.look) {
        object["look"] = *body.look;
    }
    if (body.motion) {
        object["motion"] = *body.motion;
    }
    if (body.weaponPose) {
        object["weaponPose"] = *body.weaponPose;
    }
    if (body.radius) {
        object["radius"] = *body.radius;
    }
    if (body.dropWeapon) {
        object["dropWeapon"] = *body.dropWeapon;
    }
    return merge_extras(std::move(object), body.extras);
}

json actor_json(const SceneActor& actor)
{
    json behaviors = json::array();
    for (const auto& behavior : actor.behaviors) {
        behaviors.push_back(behavior_json(behavior));
    }
    json object = json{{"id", actor.id}, {"name", actor.name}, {"body", body_json(actor.body)},
        {"color", actor.color}, {"behaviors", std::move(behaviors)}};
    if (actor.health) {
        object["health"] = *actor.health;
    }
    if (actor.armor) {
        object["armor"] = *actor.armor;
    }
    if (actor.hitSlow) {
        object["hitSlow"] = *actor.hitSlow;
    }
    if (actor.leaveAfter) {
        object["leaveAfter"] = *actor.leaveAfter;
    }
    if (actor.dotBody) {
        object["dotBody"] = *actor.dotBody;
    }
    if (actor.studioCrouch) {
        object["studioCrouch"] = json{{"duration", range_json(actor.studioCrouch->duration)},
            {"interval", range_json(actor.studioCrouch->interval)},
            {"still", actor.studioCrouch->still}};
    }
    if (actor.crosshairTrigger) {
        const auto& ct = *actor.crosshairTrigger;
        const char* zoneStr = ct.zone == CrosshairZone::head ? "head"
            : ct.zone == CrosshairZone::body ? "body" : "any";
        object["crosshairTrigger"] = json{
            {"targets", ct.targets},
            {"zone", zoneStr},
            {"coneDeg", ct.coneDeg},
            {"requireSight", ct.requireSight},
            {"dwell", range_json(ct.dwell)},
            {"delay", range_json(ct.delay)},
            {"resetOnLeave", ct.resetOnLeave},
            {"repeatable", ct.repeatable},
            {"holdShooter", ct.holdShooter}};
    }
    return merge_extras(std::move(object), actor.extras);
}

json environment_json(const SceneEnvironment& environment)
{
    json object = json{{"skyColor", environment.skyColor}, {"fogNear", environment.fogNear},
        {"fogFar", environment.fogFar}, {"ambientIntensity", environment.ambientIntensity},
        {"keyLightIntensity", environment.keyLightIntensity}};
    if (environment.fogEnabled) {
        object["fogEnabled"] = *environment.fogEnabled;
    }
    if (environment.map) {
        object["map"] = *environment.map;
    }
    if (environment.lightingVersion) {
        object["lightingVersion"] = *environment.lightingVersion;
    }
    if (environment.studioArenaSize) {
        object["studioArenaSize"] = *environment.studioArenaSize;
    }
    if (environment.blockEdges) {
        object["blockEdges"] = *environment.blockEdges;
    }
    if (environment.sunDirection) {
        object["sunDirection"] = point_json(*environment.sunDirection);
    }
    if (environment.sunColor) {
        object["sunColor"] = *environment.sunColor;
    }
    if (environment.skyLightColor) {
        object["skyLightColor"] = *environment.skyLightColor;
    }
    if (environment.bounceIntensity) {
        object["bounceIntensity"] = *environment.bounceIntensity;
    }
    if (environment.bounceColor) {
        object["bounceColor"] = *environment.bounceColor;
    }
    return merge_extras(std::move(object), environment.extras);
}

json rules_json(const SceneRules& rules)
{
    json object = json{{"duration", rules.duration}, {"scoring", rules.scoring},
        {"weapon", rules.weapon}, {"playerMovable", rules.playerMovable},
        {"fireMode", rules.fireMode}};
    if (rules.playerDeath) {
        object["playerDeath"] = *rules.playerDeath;
    }
    if (rules.spawnerPick) {
        object["spawnerPick"] = json{
            {"pool", rules.spawnerPick->pool}, {"count", rules.spawnerPick->count}};
    }
    if (rules.healOnKill) {
        object["healOnKill"] = *rules.healOnKill;
    }
    if (rules.shieldOnKill) {
        object["shieldOnKill"] = *rules.shieldOnKill;
    }
    if (rules.shieldAmount) {
        object["shieldAmount"] = *rules.shieldAmount;
    }
    if (rules.limitedAmmo) {
        object["limitedAmmo"] = *rules.limitedAmmo;
    }
    if (rules.moment) {
        json moment = json::object();
        if (rules.moment->parSeconds) {
            moment["parSeconds"] = *rules.moment->parSeconds;
        }
        object["moment"] = std::move(moment);
    }
    if (rules.agent) {
        object["agent"] = *rules.agent;
    }
    if (rules.abilities) {
        object["abilities"] = *rules.abilities;
    }
    return merge_extras(std::move(object), rules.extras);
}

json player_spawn_json(const PlayerSpawn& spawn)
{
    return json{{"position", point_json(spawn.position)}, {"yaw", spawn.yaw}};
}

} // namespace

nlohmann::json to_json(const SceneDoc& doc)
{
    json blocks = json::array();
    for (const auto& block : doc.blocks) {
        blocks.push_back(block_json(block));
    }
    json spawners = json::array();
    for (const auto& spawner : doc.spawners) {
        spawners.push_back(spawner_json(spawner));
    }
    json actors = json::array();
    for (const auto& actor : doc.actors) {
        actors.push_back(actor_json(actor));
    }
    json playerSpawns = json::array();
    for (const auto& spawn : doc.playerSpawns) {
        playerSpawns.push_back(player_spawn_json(spawn));
    }
    json object = json{{"schemaVersion", doc.schemaVersion},
        {"meta", json{{"id", doc.meta.id}, {"name", doc.meta.name}, {"seed", doc.meta.seed},
                     {"createdAt", doc.meta.createdAt}}},
        {"environment", environment_json(doc.environment)}, {"blocks", std::move(blocks)},
        {"playerSpawn", player_spawn_json(doc.playerSpawn)}, {"spawners", std::move(spawners)},
        {"actors", std::move(actors)}, {"rules", rules_json(doc.rules)}};
    if (!doc.playerSpawns.empty()) {
        object["playerSpawns"] = std::move(playerSpawns);
    }
    return merge_extras(std::move(object), doc.extras);
}

nlohmann::json to_json(const DrillFile& drill)
{
    json item = json{{"name", drill.item.name}, {"description", drill.item.description},
        {"type", to_string(drill.item.type)},
        {"mapId", drill.item.mapId ? json(*drill.item.mapId) : json(nullptr)},
        {"shareCode", drill.item.shareCode}, {"sceneKey", drill.item.sceneKey},
        {"sort", drill.item.sort}, {"featured", drill.item.featured},
        {"status", drill.item.status}, {"playCount", drill.item.playCount},
        {"docBytes", drill.item.docBytes}, {"createTime", drill.item.createTime},
        {"updateTime", drill.item.updateTime}};
    if (drill.item.parSeconds) {
        item["parSeconds"] = *drill.item.parSeconds;
    }
    json scene = json::object();
    scene["authorNickname"] = drill.scene.authorNickname;
    scene["authorUid"] = drill.scene.authorUid;
    scene["blockCount"] = drill.scene.blockCount;
    scene["description"] = drill.scene.description;
    scene["doc"] = to_json(drill.doc);
    json result = json::object();
    result["source"] = drill.source;
    result["item"] = std::move(item);
    result["scene"] = std::move(scene);
    return result;
}

nlohmann::json summary_json(const DrillFile& drill)
{
    std::set<std::string_view> kinds;
    for (const auto& actor : drill.doc.actors) {
        for (const auto& behavior : actor.behaviors) {
            kinds.insert(to_string(behavior.kind));
        }
    }
    json behaviorKinds = json::array();
    for (const auto kind : kinds) {
        behaviorKinds.push_back(std::string(kind));
    }
    return json{{"source", drill.source}, {"name", drill.item.name},
        {"type", to_string(drill.item.type)},
        {"mapId", drill.item.mapId ? json(*drill.item.mapId) : json(nullptr)},
        {"environmentMap",
            drill.doc.environment.map ? json(*drill.doc.environment.map) : json(nullptr)},
        {"schemaVersion", drill.doc.schemaVersion}, {"blocks", drill.doc.blocks.size()},
        {"spawners", drill.doc.spawners.size()}, {"actors", drill.doc.actors.size()},
        {"behaviorKinds", std::move(behaviorKinds)},
        {"spawnerPick", drill.doc.rules.spawnerPick.has_value()},
        {"warnings", drill.warnings.size()},
        {"dispatchers", drill.doc.extras.contains("dispatchers")},
        {"rules",
            json{{"duration", drill.doc.rules.duration}, {"scoring", drill.doc.rules.scoring},
                {"weapon", drill.doc.rules.weapon},
                {"playerMovable", drill.doc.rules.playerMovable},
                {"fireMode", drill.doc.rules.fireMode}}}};
}

} // namespace av::sim
