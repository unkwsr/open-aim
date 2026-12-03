# Content formats

Upstream file formats AimVal reads unchanged. Shapes below were read from upstream 1.4.3 (`f74986c`) on 2026-12-02. Exact field semantics come from upstream's code while porting; when a port pins one down, add it here with the upstream file it came from.

## Drills: `scenarios/*.json`

```
{ item:  { name, description, type, mapId, shareCode, sceneKey, sort, featured, status,
           playCount, parSeconds, docBytes, createTime, updateTime },
  scene: { ...same identity fields..., authorNickname, authorUid, blockCount, doc } }
```

- `item.type`: `aim` (87 drills), `hold` (14), `flash` (2), `moment` (1).
- `item.mapId`: internal map id (`ascent`, `bonsai` Split, `duality` Bind, `jam` Lotus, `juliett` Sunset, `pitt` Pearl, `plummet` Summit, `port` Icebox, `rook` Corrode, `triad` Haven) or `null` for the empty arena. `docs/parity/INVENTORY.md` has the current table.
- `shareCode` is 16 lowercase hex characters; `sceneKey` is `set-` plus the share code. Upstream derives built-in codes from `sha1('aimlocal-set:' + name)`.
- `scene.doc` is an object or a JSON string. Schema version 2:

```
{ schemaVersion: 2,
  meta:        { id, name, seed, createdAt },
  environment: { skyColor, fogNear, fogFar, ambientIntensity, keyLightIntensity, fogEnabled, map },
  blocks:      [ { id, shape: plane|box|..., position, rotationY, size, color, collidable } ],
  playerSpawn: { position, yaw },
  spawners:    [ { id, kind: fixed|..., actorTemplateId, position, size, maxAlive, spawnDelay: [min,max],
                   faceTarget, name } ],
  actors:      [ { id, name, body: { shape: humanoid|..., headSize, bodyWidth, bodyHeight, weapon }, color,
                   behaviors: [ { kind: respawn|shooter|cross|strafe|replay, ... } ] } ],
  rules:       { duration, scoring, weapon, playerMovable, fireMode, playerDeath, agent?, abilities?,
                 spawnerPick: { pool: [spawnerId], count } } }
```

Example behavior parameters seen: `respawn { delay: [0.4,0.9], mode: "never" }`, `shooter { difficulty, reaction: [0.2,0.4], cadence: "weapon", aimErrorDeg, maxRangeM, engage: "stop", resumeDelay }`. Ranges written as `[min, max]` are uniform random draws from the round's seeded stream. Creator drills (waves, Dot cards, copycat runs, triggers) add fields; list them here as they are ported.

Creator output (ported from `app/studio/drill.js` and `tools/export-studio-drills.mjs` at `f74986c`, see `engine/sim/src/studio_compile.cpp`):

- `blocks` carry the Build tray shapes: `box`, `opening` (window and door, with `hole`), `hollow` (room, with `thickness` and `openFaces`), `ramp`, `stairs` (with `steps`), and `cylinder` (pillar).
- `props`: `[ { kind: "smoke", id, position, agent: "omen", at, life? } ]` places Studio smokes.
- `dispatchers`: `[ { id, name, routes: [ { templateId, at?, rotationY?, streak, group?, point? } ], order: sequence|shuffle|random, repeat?, maxAlive, interval, faceTarget, killDelay?, firstDelay?, trigger?, spawnDelay?, afterKill?, afterKillFirst?, tradeD?, total?, wave? } ]`. One route per bot spot, or one actor per spot for random-spot bots.
- Trades in a wave or from random spots put the trade delay in `spawnDelay` and spread `afterKillFirst` (true or `[min, max]`) at the top level; `tradeD` names the partner dispatcher. The same fields on a `spawner` mean the same gate.
- `waves`: `{ order: "sequence", first, gap: [min,max], count, endRound?, hp, hpAmount?, ammo, total, plans: [ { name, w, g, gs, pl, pls, weight, gap, refill, bots: [ { d, at, free?, first?, n? } ] } ] }`. `d` names the dispatcher for that bot.
- `rules.studioRecord: true` marks a copycat recording round; the game keeps the player's take.
- `rules.agent: "jett" | "neon" | "chamber"` picks the kit for the scene and overrides the player preference. An omitted agent inherits the player's Collection choice, defaulting to Jett.
- `rules.abilities: false` disables the selected kit for the scene. Movement and weapon behavior stay ordinary and every ability input is a no-op.
- Kit tuning lives under `abilities` in `data/rulesets/upstream.json` (Jett Tailwind, Updraft including its velocity curve control points, glide including the floor ray reach and offset, and Blade Storm; Neon sprint and slide; Chamber ability weapon ids). Every key is required: a missing value fails the load instead of using a compiled default. Do not put these numbers in code.
- `meta.seed` is the round seed. AimVal draws every compile choice from that seed, so a Creator drill recompiles to the same doc.
- A saved Creator draft is `{ item, drill }` (upstream may also store `saved` and `sel`); a shipped drill is `{ item, scene }`. AimVal's `--studio-import` reads both, and `--studio-draft` writes the saved-draft shape.

Positions in drill docs are meters in the game's world space; map geometry is UE centimeters (see Maps). The conversion and axis swap is part of the port of upstream's scene loader.

## Maps: `app/site/aim-maps/<id>.*`

| File | Content |
|---|---|
| `<id>.glb` | Render geometry. Uses `EXT_meshopt_compression`, `KHR_mesh_quantization`, `KHR_texture_basisu`. Ascent: 1686 meshes, 6833 nodes, 662 materials, 2210 primitives, 76 MB |
| `<id>.collision.json` | `{ map, space: "studio-m", note, prims: [{ name, verts, tris, pos, idx }], walkSets, sets: { pawn, projectile, kill, greybox, gameplay }, noCollision: [names] }`. The note says primitive vertices are in local UE centimeter space |
| `<id>.lightmaps.json` + `.lightmap.packed.irr.png` + `.lightmap.packed.sh.png` (or `.lightmap.0.*`) | Baked lighting, `encoding: "packed-exponent-alpha-v1"` with `K`, `displayScale`, `shRange`, `shL0`, `irrDiv`, `shDiv`, `atlases`, per instance `inst` placement. Port the decode from upstream's shader patch exactly |
| `<id>.lights.json` | `{ map, space: "ue-cm", lights: [{ kind, name, loc, rot, color, intensity, affectsWorld, visible, radius, innerCone, outerCone, indirect }], fogs, posts }` |
| `<id>.pvs.json` | Potentially visible sets: `{ map, cell: 4, layer: 3, eyeOffset: 1.75, batches: [...], cells: { "x,y,z": encoded batch list } }`, baked by upstream `tools/map-import/bake-pvs.cjs` |
| `<id>.surfaces.json` | `{ v: 1, map, codes: [penetration and material names], walk: { tris, runs }, cable, projectile: [code per triangle or prim] }` for wall penetration and footstep material |
| `<id>.ropes.json` | Ropes on some maps (Split, Lotus, Summit, Icebox) |
| `<id>.minimap.json` + `.minimap.png` | `{ map, image, transform: { scaleU, scaleV, offsetU, offsetV }, callouts: [{ id, name, x, z }] }` |
| `<id>.cover.webp`, `.slice.webp`, `.settings-preview.png` | Lobby art |
| `layer-*.png` | Extra material layers (Haven grass and normals) |
| `app/site/aim-occlusion/*` | Occlusion data used by bot visibility |

`base/aim-maps/<id>.json` also exists per map (including `infinity`, which is Abyss); read it while porting the map loader.

Rendering rules pinned while porting the static map renderer (upstream `f74986c`, `app/site/next/js/BiMsX6Xn.js` unless noted):

- Load removes small decorations first: `app/site/local/map-performance-detail.mjs` drops meshes whose name starts with `Grass_`, `Papers_`, `TrashGround_`, `Clothes_`, `Clothing_`, `Vegetation_`, `Plant_`, `Plants_`, `Foliage_`, `Plushie_`, `Book(s)_`, `Bottle(s)_` or `Scrolls_`, that match none of the keep words, and whose world bounding sphere radius is at most 2.5 m. This happens before merging, so it changes the batch counts in `pvs.json` names.
- The sun casts one static 4096 by 4096 orthographic shadow map fitted to the map bounds (margin 8 m, bias -0.0005, normal bias 0.05). Without it, floors in shadow render far too bright.
- Tone mapping is ACES with exposure 1 whenever a map is loaded. `posts` exposure in `lights.json` is not used by the map renderer.
- `pvs.json` names are `name|material|instances|triangles` for the merged draw objects. Two or more instances use an `al-batch:` prefix. Single instances that share material and atlas merge under `al-merged:`. The bake also lists `al-cluster:` objects for small props, whose members depend on upstream's texture array slots, so about half of the names match no group in AimVal. Unmatched batches are always drawn. The bake misses coplanar decals, cutouts, glass and small props, so AimVal always draws those too.
- Block compressed textures whose top mip is 1 or 2 pixels wide cannot be created by D3D11; the renderer decodes them to RGBA8 on the GPU.

## Viewmodels and skins: `app/site/aim-viewmodel/`

Per weapon or skin id (60 at 1.4.3):

- `<id>.json` + `<id>.bin`: `{ note, toViewQuat, camera, attach: { bone, q }, gun: { verts, tris, skeleton: { names, parents, t, q }, texture }, arms: {...}, anims: { armsIdle, armsFire, armsWalk, armsAds, armsReload, gunIdle, gunFire, gunReload, ... each { source, rig, frames, duration, bones } } }`. Geometry and animation tracks live in the `.bin`.
- `<id>.equip.json` + `.equip.bin`: equip animation `{ tScale, qScale, readySeconds, arms, gun, offsets }`.
- `<id>.fpgraph.<hash>.json` + `.bin`: first person animation graph (ADS): `{ altIdlePose, blendSpaces: { aimPrimary, aimPrimaryAlt, aimSecondary, aimSecondaryAlt: { asset, axes, grid, points, samples, weightSpeed } }, clips: { <clip>: { bones, duration, frames, hold, loop, rateScale, scaleBones } }, ... }`. The runtime that evaluates it is `app/site/aim-ads/graph-runtime.mjs` (minified, 93 KB): port it as `render/viewmodel/fpgraph.cpp`.
- `<id>.loco.<hash>.json` + `.bin`: additive locomotion clips (idle, walk, run, crouch) with `slots`, `idlePose`, `zoomable`.
- Textures: `<id>-color.png`, `-normal.png`, `-orm.png` (occlusion, roughness, metalness), optional `-emissive.png`, scope textures.
- `app/site/aim-ads/<gun>.fpgraph.*` holds the shared per-gun graphs; `app/site/aim-ads/reflex/` and `tour-de-force/` hold sight and ability graphs.

## Agents: `base/aim-agents/`

Per agent: `<agent>.<hash>.bin` with `.albedo.jpg` and `.orm.jpg` textures, used for third person bots and agent selection. The rig, bind pose, clips and the default/bot meshes come from `app/site/next/js/CnrSARj_.js` and its `.models.bin`. `aimval_import --agents` writes `rig.pack`, `default.pack`, one pack per agent look and `weapon-<id>.pack` for third person guns into `pack_root(content)/agents`, which is `<data root>/content/agents` from a checkout and `content/packs/agents` in an installed build.

## Audio

- `app/site/aim-audio/<set>/` sound files plus `<set>.mjs` scripts that wire them (logic: port).
- `app/site/media/<skin>/` per-skin fire, kill and inspect sounds (OGG).
- Hit sounds, kill banners and headshot effects: `app/site/aim-audio/hit-feedback`, `app/site/aim-impact/headshots`.

## FX

- `app/site/aim-tracers/`, `aim-sprays/`, `aim-impact/`: tracer, spray decal and impact data.
- Flash effects come from upstream `tools/flashfx/` output.

## UI and text

- `app/site/aim-ui/`: UI art and small runtime modules (`bot-visibility.mjs`, `frame-metrics.mjs`, the collection screen).
- `base/i18n/`: translation tables (English, Korean, Japanese, Chinese since 1.4.2).
- Injected UI and styles: `app/*.js`, `app/*.css`; game screens and styles inside the minified bundles under `app/site/next/`.

## AimVal's own data: `data/`

| Path | Content |
|---|---|
| `data/rulesets/upstream.json`, `valorant.json` | Gameplay numbers (speeds, spread, recoil, tagging, timings) |
| `data/maps.json` | Map id to display name, default spawn, pack version |
| `data/input/default-binds.json` | Valorant default keybinds |
| `data/ui/theme.rcss` | Color, type and spacing tokens |
| `data/overrides/` | AimVal fixes layered over upstream files, same relative paths |
| `data/duels/<map>.json` (future) | Duel setups, see NETCODE_DUELS.md |
| `data/skins/<id>.vfx.json` (future) | Skin VFX descriptors, see SKINS_VFX.md |

## AimVal player data: `aimval-player-data` bundle

`aimval_data_tool export <folder>` writes a directory bundle with a `manifest.json` written last:

```
{ format: "aimval-player-data", formatVersion: 1, createdUtc, appVersion,
  files: [ { path, bytes, sha256 } ] }
```

- Members are the selected categories only: `settings.json`, `settings.ui.json`,
  `settings.import-backup.json`, `drills.sqlite3`, `creator/**/*.json` and `duels/*.json`.
  Paths are relative and use forward slashes. The launcher key, install files and generated
  Creator PNGs are never members.
- Zero-byte members, unknown formats or versions, unsafe paths, duplicates, missing or
  truncated files, bad hashes, invalid JSON and a corrupt `drills.sqlite3` are rejected before
  any live file changes. Duplicate paths compare without case because NTFS does.
- `aimval_data_tool import <folder>` restores every selected category after taking a
  `pre-restore` backup, moving each live file aside and reversing completed moves on failure.

## AimVal backups: `aimval-backup` folders

`%APPDATA%/AimVal/backups/<reason>-<UTC>/` holds `backup.json` written last with the same
`files` array as an export, plus `format: "aimval-backup"`, `reason`, `createdUtc` and an
optional `errors` array. Import accepts a backup folder as well as an export. A member that
cannot be copied is listed in `errors` and skipped, so a corrupt live `drills.sqlite3` no
longer stops the launch backup of settings and the other files. `launch` backups keep the
newest 10; `manual`, `pre-restore` and `pre-import` folders are never pruned.

## AimVal migration marker: `migration.json`

`%APPDATA%/AimVal/migration.json` records a completed openVaim import:

```
{ format: "aimval-migration", formatVersion: 1, source, sourceHash,
  sections: ["settings", "ui"], skipped, appliedUtc }
```

`sourceHash` is the FNV-1a 64-bit hash of each decoded origin, key and value, in hex. A preview
for the same hash reports `applied`, and `migrate-apply` is a no-op unless `--force` is passed.
`--force` repeats the whole merge and can replace newer AimVal values; it does not merge per
field. The CLI is the only trigger today; there is no first-run prompt.
