#pragma once

#include <av/sim/scene_doc.hpp>

#include <cstdint>

namespace av::sim {
namespace drill_detail {

struct Random;

// port: app/drill-shuffle.js (v1.5.0) Creator-to-lobby scene shuffle @f74986c
// Applies the parsed `aimShuffle` block (stored in SceneDoc.extras) to the
// drill's actors before spawn: per-group agent look, Vandal/Phantom weapon and
// crouch assignments. Changes only bot look, weapon and crouch; spawn spots,
// timing and rules are untouched. Uses the drill's seeded RNG so a fixed seed
// gives a fixed assignment. `shareCode` feeds the multi-agent pool draw when
// non-null (upstream falls back to it for the fixedKey path).
void apply_scene_shuffle(SceneDoc& doc, Random& rng, const std::string* shareCode);

} // namespace drill_detail
} // namespace av::sim