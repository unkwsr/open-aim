# Small decoration props should not lift the player

Ryan's report (8 Dec 2026): small props on the floor (rocks, debris) collide with the player and push them up. In VALORANT they do not.

## What the code does now

- Map collision loads from the map pack: `engine/net/src/map_assets.cpp` 125 `sim::CollisionWorld::load_map(path)`, built in `engine/sim/src/map_collision.cpp` and `collision.cpp`. Movement in `engine/sim/src/movement.cpp` steps up over low geometry, so a small prop under the capsule raises the camera.
- Since 8 Dec the upstream movement values apply (the valorant.json overlay was removed), so step height and capsule match upstream.

## Investigation

1. Find which meshes go into our collision (the pack's collision blobs and how the map importer chose them) and whether upstream uses the same set. Check upstream's map loader and collision build in the bundles (`app/site/next/js`, search for collision, BVH, `noCollision`, `Collision`, `BlockAll`, `NoCollision` profiles) and its 1.4.x "Less stutter from movement and collision" change in CHANGELOG.md.
2. Check how VALORANT marks decorative meshes in the local extraction (collision profile names such as NoCollision or OverlapAll, `bUseComplexAsSimple`, or no simple collision on the static mesh) through repo tooling only (tools/asset_index, the valorant-assets MCP). Never touch VALORANT, the Riot Client or Vanguard.
3. Reproduce: walk over three known props on Ascent and Sunset with the scripted walk on `--monitor secondary` and log the camera height per tick.

## Change

1. Exclude meshes VALORANT does not collide with from the player collision world, by the same rule VALORANT uses (collision profile or missing simple collision), when building or loading the collision world. Keep them for bullets only if VALORANT keeps them for bullets.
2. If upstream already filters them, port its rule exactly instead.
3. Same collision for drills, Duels and the game server (server and client must load the same filtered world, or prediction will fight the server). Bump the protocol or map data version if the server needs new data.
4. Re-run Duel scene validation after the change (docs/DUEL_SCENE_COVERAGE_SPEC.md), since spawns on props may now pass or fail differently.

## Verification

Camera height logs before and after over the same props, captures under build/validation/decor-collision/, and the movement and collision tests passing.
