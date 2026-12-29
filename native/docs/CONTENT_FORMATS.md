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
- A Warden skin's own zoomed scope picture is `assets-local/aim-ads/scope/<id>.png` (1024 x 1024, the housing opaque, the lens see-through). Without it the plain Warden's is shown.
- Imported skins come as one `assets-local/content/viewmodels/<id>.pack` each (AIMVALPK plain, AIMVALZ1, or AIMVALZ2 stored against a base pack of its family, see `engine/assets/src/pack.cpp`). A level look (`<family>-lv<n>.pack`, the `look` of `data/skins/levels.json`) is an AIMVALZ2 pack against its family's first colour pack and opens only while that pack's content hash still fits, so a family converted again needs its looks shrunk again.
- `app/site/aim-ads/<gun>.fpgraph.*` holds the shared per-gun graphs; `app/site/aim-ads/reflex/` and `tour-de-force/` hold sight and ability graphs.

- `shotTurn` in a viewmodel json: parts that turn with every shot and add up (`{axis, bones: {name: sign}, zoomed, steps: [[meter below, [[seconds, degrees, degrees per second], ...]], ...]}`), from the gun's animation blueprint (`engine/render/viewmodel/shot_turn.hpp`).
- `partSpin` in a viewmodel json: parts that never stop turning (`[{bone, axis, space: "bone" | "gun", speed, fire: {times, most, gain, drop, hold, slowdown}}]`, degrees per second), faster after a shot and ever faster while firing (`engine/render/viewmodel/part_spin.hpp`).
- `partMoves` in a viewmodel json: parts that a skin's blueprints move by event curves (kill, equip, reload, inspect), idle parts on a clock of their own, and Syndra's crystals and spikes. Layout: the head of `engine/render/viewmodel/part_moves.hpp`.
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

### Kill banner: `data/ui/killbanner.json`

`data/ui/killbanner-game.json` has the same format and takes its place, together with the widget data below, once the banner pictures from the game are there (`ui/killbanner/default/headshot_x.png` marks them). Those are painted already; the older pictures are tinted and placed by `killbanner.json`.

`families.<id>` sets one banner family. Its art lives in the ignored `assets-local/ui/killbanner/<id>/` (`kill1..5.png` or `emblem.png`, `frame.png`, `ring.png`, `pip.png`); every file path in the json is relative to `ui/killbanner/`. Optional keys, all ignored when absent so older families draw as before:

- `wings`: `"ui/killbanner-wings/yokai.json"`, a data file (relative to `data/`, `data/overrides/` first) with the per-kill tail layers and their UMG animations. Format: `{ source, tiers: [ { tier, widget, layers, animations } ] }`, tier 1..6. Image layers with a `file` (relative to `ui/killbanner/`, e.g. `yokai/tails_4c.png`) are drawn; layers without one (the widget's own emblem and frame) and the `FantasySovereign_Wings` template layers are skipped. Offsets are CanvasPanelSlot point-anchor offsets (`Left`/`Top` position, `Right`/`Bottom` size, UMG defaults 0, 0, 100, 30 when absent); `renderTransform` is Translation, Scale and Angle (degrees, clockwise) about `pivot` (default 0.5, 0.5); container layers (`CanvasPanel`, `Overlay`, `HorizontalBox`) apply their transform about the frame center. The layer whose texture names a `Frame` (Yokai_Frame, 100 x 100 canvas units at 3x) sets the scale: its center is the banner center and its height maps to the family's `frame.png` height. `animations.<name> = { displayFps, start, end, tracks: [ { target, kind: "2DTransform" | "Color" | "Float" | "Byte", channels } ] }` with `Translation` (X), `Translation[1]` (Y), `Scale`, `Scale[1]`, `Rotation`, `RedCurve`..`AlphaCurve` as `[time, value, "constant" | "linear" | "cubic", [arrive, leave]]` keys: a segment takes its first key's mode, and cubic segments are Hermite splines over the arrive/leave tangents (value per second; zero tangents ease in and out). `apps/client/kill_banner_curve.hpp` evaluates them for the banner and the wings. `Yokai_Animation_Intro` plays from the kill; the outro (`Yokai_Blade_Animation_Outro` in tiers 1-4, `Yokai_Animation_Outro` in 5-6) plays backwards so it ends with the banner, because the export holds the intro keys under the outro name. Byte (Show/Hide) tracks are ignored. Stages 1-4 use widgets 1-4; the 5th kill uses the ace widget 6 (drills have no teammates, so a 5th kill is always an ace, like the ace kill sound), widget 5 only when 6 is missing. The wings draw right before the emblem, or where `"wings"` sits in `layerOrder`. A missing or unreadable wings file logs a warning and the family draws without wings; a missing texture skips that layer.
- `headshotEmblem`: `"seaofstars/emblem_headshot.png"`. Replaces the emblem on headshot kills. `headshotSkull: false` also hides the skull badge then (default `true`).

#### VALORANT widget data: `data/ui/killbanner-umg.json` and `data/ui/killbanner-families.json`

When `killbanner-umg.json` parses (it needs `widgets.base.animations.IntroAnimation`), the client draws the banner from VALORANT's own widgets (`apps/client/kill_banner_umg.hpp`, D3D-free and unit tested) instead of the hand-tuned `layout`/`timing` recreation, which stays as the fallback with a log line. `killbanner-umg.json` holds the KillBanner_Base, KillBanner_Wheel, KillPip, announcement and headshot widget trees, every animation track (same key format as the wings) with its timed events, and a `rules` block read from the blueprints. `killbanner-families.json` is every KillBannerData family with parents resolved (`primarySrgb`, `sliceRadius`, `headshotOffset` in px, asset names); a `killbanner.json` family finds its entry by name with case, `-` and `_` ignored (`default` = `Base`), else its own `pipRadiusFraction`, `headshotOffsetX/Y` and `primaryColor` are converted back.

- Placement: banner center at the BannerScaleBox anchor (50% x, 80% y of the HUD target), widget pixels times the BannerHolder scale (0.85) times height / 1080.
- Paint order: shadow vignette, frame, wheel (ring, then pips), badge (emblem, then headshot mark), wings. Frame, ring, pip and emblem draw at native texture size and are never tinted; PrimaryColor only tints the pip glow, as lerp(white, PrimaryColor, 0.25).
- IntroAnimation drives the GlobalHolder drop (-30 px) and fade, the shadow, the wheel scale/opacity and the badge squash. VALORANT plays kill 5 (the ace) at 0.3x (7 s on screen, the round is over); the client plays it at 1x so the ace leaves like every other kill.
- Pips: one lit pip per kill of the stage at angle -(i * 360 / min(kills, 6)) (+90 for 2 kills), 0 = up, clockwise, centered `sliceRadius / 2` from the center and rotated with their slice; each plays KillPip State2_CurrentlyLit from TriggerPieSliceFadeIn (moves in 15 px, 1.2x to 1x, glow up then to 0.6). At TriggerWheelSpin (0.75 s), with more than one kill, the whole pip group turns by FInterpTo from 0 to -360 / kills (speed 8), or to 720 (speed 5) for the ace, snapping within 0.1 degrees.
- Headshot: at TriggerFX (0.15 s) HeadshotFlicker plays at 1x: the emblem flickers red/white and ends white, the badge bounces, and the mark (`headshot`, default `default/headshot_x.png`, VALORANT's Base_headshot) sits on the emblem in a 128 px box at 0.3 scale moved by `headshotOffset`, scaling 2x to 1x (offset included) in 0.25 s and flickering white/red until it stays red. `headshotEmblem` replaces the emblem for that kill.
- One live banner: a kill while it is up re-triggers the same banner (new stage and headshot, intro restarted from 0, pips redistributed and spun again) instead of replacing it; a kill with another banner family, or after the banner ended, starts a fresh one.
- Dissolves: the frame dissolves in over 0.3 s once per shown banner, the ring over 0.5 s (top-down ramp), the badge in over 0.02 s per kill and out over 0.3 s from TriggerEmblemFadeout. Optional art in `ui/killbanner/`: `<family>/pip_glow.png`, `<family>/frame_dissolve.png`, `<family>/emblem_dissolve.png` (or the game asset's own file name in the family folder, then the default family's), `default/ring_dissolve.png` (or `T_Mask_Ramp_TopDown.png`), `default/shadow.png` (or `UI_Hud_Killbanner_VignetteFlat.png`). A missing one logs one line and skips only that effect.
- Not drawn yet: the flipbook FX (Tier1FireEffect, KillBanner_FX, Tier2Sparks, HeadShotParticles), whose atlases are not extracted.

Without the widget data, every headshot kill draws the older HeadshotFlicker recreation: the skull badge (`headshot`, default `default/headshot.png`, scale 2x to 1x over `headshotScaleSeconds`) over the banner, the white/red flicker of badge and emblem for `flickerSeconds` and the emblem bounce; body shots draw none of it. A missing badge texture logs one warning and the emblem still flickers. A missing or unreadable `headshotEmblem` logs a warning and keeps the normal emblem.

The banner stage is the kill sound's stage (`av/core/kill_stage.hpp`): the round's kill count wrapped to 1..5, so kill 5 is the ace, kill 6 shows stage 1 again and kill 10 the ace. The client logs one `Kill banner: kill N stage S headshot|body family F` line per kill.

Screen size: the banner is laid out at 1080p reference pixels times the HUD target height / 1080 (the legacy recreation: bottom-anchored, `pixelScale` and `bottomPx`). With a 4:3 Resolution in Settings > Video and Aspect ratio method Fill with Screen scaling Stretch (the defaults) or VALORANT, the HUD (and so the banner) is drawn into the 4:3 back buffer and stretched to the window like VALORANT's 4:3 stretched, so the banner is 1.33x wider on a 16:9 monitor. With Fit or Letterbox it draws unstretched inside the 4:3 frame between the black bars.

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
