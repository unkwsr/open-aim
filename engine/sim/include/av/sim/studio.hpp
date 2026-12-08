#pragma once

#include "av/sim/scene_doc.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The Creator (Studio) data model and its scene doc compiler. Upstream keeps the
// Creator drill as a plain JavaScript object that app/studio/drill.js compiles
// into the scene doc the game plays (schemaVersion 2). AimVal keeps the same
// object shape as JSON, reads it the way drill.js does, and writes a typed
// SceneDoc that the existing loader and sim already understand.
//
// The one deliberate difference from upstream: compile() is deterministic.
// Upstream draws Math.random() for the round seed and for random spot and zone
// picks, so a drill recompiles differently each time. AimVal draws those from a
// seeded stream (the drill's own seed, default 1), so a Creator drill recompiles
// to the same scene doc and round trips. The seed written to the doc becomes the
// round seed the game uses.

namespace av::sim {

// The Creator's drill object. Shape (port: app/studio/drill.js newDrill @f74986c):
// { v, name, note, place, rangeSize, arenaTheme, floorSurface, wallSurface,
//   arena?, arenaSize, arenaWallHeight, arenaColors?, seed,
//   start: { x, y, z, facing, spots? },
//   round: { goal, time, par, weapon, auto, move, die, ammo, order, atOnce, gap,
//            heal?, healHp?, dodge?, dodgeAdad?, adad*?, dash*?, dodgeDash?, waves? },
//   items: [ bot | wall | block | targets | smoke ] }
using StudioDrill = nlohmann::json;

// Constructors ported from app/studio/drill.js @f74986c and boxyards.js @91eb5be.
[[nodiscard]] std::string studio_new_id(std::string_view prefix);
[[nodiscard]] StudioDrill new_drill(std::string_view place = "range");
[[nodiscard]] StudioDrill boxyard_drill();
[[nodiscard]] StudioDrill new_bot(std::string_view move, const ScenePoint& at);
[[nodiscard]] StudioDrill new_dot(const ScenePoint& at);
[[nodiscard]] StudioDrill new_wall(const ScenePoint& at);
[[nodiscard]] StudioDrill new_block(std::string_view shape, const ScenePoint& at);
[[nodiscard]] StudioDrill new_targets(const ScenePoint& at);
[[nodiscard]] StudioDrill new_smoke(const ScenePoint& at);
[[nodiscard]] StudioDrill new_trigger(const StudioDrill& bot, const ScenePoint& start);

// Fills in options added after a drill was saved (port: normalize @f74986c).
void normalize(StudioDrill& drill);

// "Holder 2", "Box 1", "Dot 1", "Wall 1", "Targets 1", "Smoke 1" (port: itemName).
[[nodiscard]] std::string item_name(const StudioDrill& drill, const StudioDrill& item);
[[nodiscard]] bool is_dot(const StudioDrill& bot);
[[nodiscard]] bool is_hunter2(const StudioDrill& bot);
void to_hunter2(StudioDrill& bot);
[[nodiscard]] std::array<ScenePoint, 2> hunter_peek_segment(
    const StudioDrill& bot, const StudioDrill& drill);

// Result of compiling a Creator drill. `type` is upstream's lobby category
// string ("basic", "aim", "hold", "moment"), not the shipped DrillType enum.
struct StudioCompiled {
    SceneDoc doc;
    std::string type;
};

// Map floor lookup for a map drill (port: the `floorAt` argument of
// app/studio/drill.js compile @f74986c). It returns the floor height at (x, z)
// near near_y, or nothing when the point is off the map's floor. Without it the
// Studio's stored heights are used, as upstream does when floorAt is null.
using StudioFloor = std::function<std::optional<double>(double x, double z, double near_y)>;

// Multi-level floor and chest/knee wall queries for Hunter walk-grid packing.
struct StudioLevels {
    std::function<std::vector<double>(double x, double z)> at;
    std::function<bool(double ax, double ay, double az, double bx, double by, double bz)> wall;
};

struct DecodedWalkGrid {
    double x0 = 0.0;
    double z0 = 0.0;
    double c = 0.5;
    int w = 0;
    int h = 0;
    std::vector<std::uint8_t> block;
    std::vector<double> hgt; // NaN when blocked
    std::size_t cells = 0;
};

[[nodiscard]] bool walk_applies(const StudioDrill& drill);
[[nodiscard]] std::optional<DecodedWalkGrid> hunter_map_grid(
    const StudioDrill& drill, const StudioDrill& bot, const StudioLevels& levels);
[[nodiscard]] HunterWalkGrid pack_walk(const DecodedWalkGrid& grid);
[[nodiscard]] DecodedWalkGrid unpack_walk(const HunterWalkGrid& packed);
[[nodiscard]] std::optional<double> walk_floor(const DecodedWalkGrid& grid, double x, double z);

// Port: app/studio/drill.js compile @f74986c. `seed` seeds the random draws.
[[nodiscard]] StudioCompiled compile(const StudioDrill& drill, std::uint64_t seed = 1);
[[nodiscard]] StudioCompiled compile(const StudioDrill& drill, std::uint64_t seed,
                                     const StudioFloor& floor_at);
[[nodiscard]] StudioCompiled compile(const StudioDrill& drill, std::uint64_t seed,
                                     const StudioFloor& floor_at,
                                     const StudioLevels& levels);

// The full export { item, scene } for one Creator drill, matching
// tools/export-studio-drills.mjs @f74986c, ready to drop into scenarios/*.json.
[[nodiscard]] nlohmann::json export_scenario(const StudioDrill& drill, std::uint64_t seed = 1);
[[nodiscard]] nlohmann::json export_scenario(const StudioDrill& drill, std::uint64_t seed,
                                              const StudioFloor& floor_at,
                                              const StudioLevels& levels);

// The scenarios/ file name the export uses (creator-<map>-<name>.json).
[[nodiscard]] std::string export_file_name(const StudioDrill& drill);

// Imports a shipped drill back into the Creator model (the reverse of compile).
// `drill` is a parsed scenarios/*.json DrillFile; the scene doc is decompiled to
// a best effort Creator drill so it can be edited and re-exported.
[[nodiscard]] StudioDrill import_drill(const DrillFile& drill);

// Upstream saves a Creator draft as { item, drill } (optionally with saved and
// sel beside them). These accept that shape as well as a bare drill object.
[[nodiscard]] bool is_creator_draft(const nlohmann::json& file);
[[nodiscard]] StudioDrill import_creator_draft(const nlohmann::json& draft);
// The saved draft shape { item, drill }, the reverse of import_creator_draft.
[[nodiscard]] nlohmann::json export_creator_draft(const StudioDrill& drill);

// Copycat runs (port: app/studio/drill.js trackFromTake/copycatFrames @f74986c).
// take: { ticks: [[x,y,z,crouch,firing,in-air]...], dt, smokes?: {tick:[x,y,z]}, last }.
[[nodiscard]] StudioDrill track_from_take(const nlohmann::json& take,
                                          const StudioDrill& bot, const ScenePoint& start);
[[nodiscard]] std::vector<double> copycat_frames(const StudioDrill& bot, const ScenePoint& start);
[[nodiscard]] std::vector<double> copycat_smokes(const StudioDrill& bot, const ScenePoint& start);
// The recording scene for one copycat bot, and its compiled doc with studioRecord.
[[nodiscard]] StudioDrill recording_drill(const StudioDrill& drill, const StudioDrill& bot);
[[nodiscard]] StudioCompiled compile_recording(const StudioDrill& drill, const StudioDrill& bot,
                                               std::uint64_t seed = 1,
                                               const StudioFloor& floor_at = {});

} // namespace av::sim
