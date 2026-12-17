# Drills (scene doc v2)

The loader reads upstream's `scenarios/*.json` unchanged: the `item` and `scene`
identity objects plus `scene.doc` (an object or a JSON string), and turns them
into typed C++ structs. Parsing and validation only: no scene geometry, bots,
rendering or scoring. Plan item M5.1.

Source: `engine/sim/include/av/sim/scene_doc.hpp`, `engine/sim/src/scene_doc.cpp`
(parse and validate) and `engine/sim/src/scene_doc_json.cpp` (dump). Everything
lives in `av_sim` and builds for the Linux server; no Windows, D3D or RmlUi
headers, no file reads beyond the drill file passed in.

## Upstream citations

Upstream 1.4.3 (`unkwsr/open-aim@f74986c`). Numbers below are line numbers in the
beautified shipped bundles. Prettier 3 skips files under a git-ignored directory
when given a path, so pipe the file:

```powershell
Get-Content -Raw app/site/next/js/D_iGclxB.js |
  node <prettier>/bin/prettier.cjs --no-config --parser babel > build/tmp/D.lines.js
```

- `app/site/next/js/D_iGclxB.js`: scene doc validation `cs` 502-664, structure
  check `It` 358-383, environment check `Ot` 389-408, duplicate ids 353-356,
  size checks 340-341, duration limit 332-333, block shapes and expansion
  `mt` 302-326, behavior kind list 115-126, legacy lighting 56-67, map id check
  `Ct` 385-388, default scene 79-105.
- `app/site/next/js/CnrSARj_.js`: scene build `Yf` 6339-6377 (fog, actor
  templates), block build `So` 5922+, collision filter `hw` 514-522, bullet
  filter 555, spawner pick `pI` 581+, actor build `_Q` 5788+ (`headSize` scale
  5817).
- `app/site/next/js/BiMsX6Xn.js`: behavior table `ub` 47312-47323 and dispatch
  `pA` 47324, respawn `uN` 44931-44957, shooter `MN` 47007-47179 (resume default
  46993-47000, fire interval default 47176), cross `rN` 44679, path `lN` 44879,
  strafe `RN` 47276, jump `aN` 44818, replay `aimReplayInit` 48602 and
  `aimReplayPlace` 48680, motion default 8172, sphere radius 8201, weapon
  default 8198, spawner columns and rows 47792-47793, `slotCount` 47769.
- `app/studio/drill.js`: the Studio compiler that writes schema 2, readable
  source (map list 11-16, `compile()` 1157+, target behaviors 1135-1140).
- `app/site/local-api/maps`: the eleven map ids.

## Typed model

`DrillFile` holds `source`, `item` (`DrillIdentity`), `scene`
(`DrillSceneIdentity`), `doc` (`SceneDoc`) and `warnings`.

`SceneDoc`: `schemaVersion` (only 2), `meta`, `environment`, `blocks`,
`playerSpawn`, `playerSpawns` (Studio extra starts), `spawners`, `actors`,
`rules`, and `extras` for top level keys not typed yet (`dispatchers`, `props`,
`waves`). Extras are copied back by the dump, so nothing is silently dropped.

Points are metres in the game world space, exactly as the doc stores them. The
UE centimetre conversion and axis swap belong to the scene build port, not this
loader. Ranges stay `SceneRange{min, max}`: upstream draws uniformly between the
ends, it never averages them.

## Defaults for missing fields

Field types come from the validator at `D_iGclxB.js:502-664`; these are the
upstream fallbacks where a field may be absent.

| Field | When missing | Upstream |
|---|---|---|
| `environment.map` | empty arena (map check allows undefined) | D 385-388 |
| `environment.fogEnabled` | fog on; only an explicit `false` removes it | Cnr 6364-6371 |
| `environment.lightingVersion` | legacy: ambient is divided by 1.55 and key by 2.2 when used; only 2 is accepted when present | D 56-67, 389-408 |
| `environment.sunDirection`, `sunColor`, `skyLightColor`, `bounceIntensity`, `bounceColor`, `blockEdges`, `studioArenaSize` | unused | D 396-404 |
| `meta.createdAt` | 0 | Studio compiler writes 0 |
| `block.shape` | box (`mt` default branch) | D 302-326 |
| `block.collidable` | not collided | Cnr 514-515 |
| `block.bulletCollidable` | stops bullets (`=== false` is the only opt out) | Cnr 555 |
| `block.transparent` | false | Cnr `So` 5922+ |
| `block.thickness` | 0.3 for hollow blocks, clamped to min(size)/2.5 and at least 0.02 | D 157-167 |
| `block.steps` | 8 for stairs, 12 for arches, clamped 1 to 64 | D 157-170 |
| `block.openFaces` | no open faces | D 235-240 |
| `block.hole` | half the block size | D 141-172 |
| `block.rotationY` | required by upstream (`h(i.rotationY)`) | D 522 |
| `spawner.kind` | area: a point inside `size` (the position when size is 0); `fixed` uses the position exactly | Bim 47761-47790 |
| `spawner.faceTarget`, `spawner.groundSnap` | false | D 546-551 |
| `spawner.rotationY` | 0 | D 544 |
| `spawner.columns`, `spawner.rows` | 5 and 3 | Bim 47792-47793 |
| `spawner.slotCount` | 6 | Bim 47769 |
| `spawner.minShowGap` | 0 | Bim `eQ` |
| `spawner.afterKillFirst` | none; a truthy non-array means 0 seconds | Bim `afterKill` branch |
| `body.shape` | humanoid (anything but sphere is humanoid) | Bim `_S` |
| `body.headSize` | required; used as the hitbox scale, and a value at or below 0 counts as 1 | D 571, Bim 8454 |
| `body.bodyWidth`, `body.bodyHeight` | unused | D 571 |
| `body.radius` | 0.36 * headSize for spheres | Bim 8201 |
| `body.motion` | "stand" | Bim 8172 |
| `body.weapon` | "vandal" when the rig has it | Bim 8198 |
| `body.look` | the default model | Cnr `_Q` |
| `actor.health` | the ruleset default | OkAdunfX hit path |
| `actor.hitSlow` | off; when present it must be true | D 577 |
| `rules.playerMovable` | false (read as a flag) | Cnr 3168, 3177 |
| `rules.fireMode` | not "hold" (so single shots) | Cnr 3638-3644 |
| `rules.playerDeath` | no end round on death; `endRound` is the only other value | D 616-617 |
| `rules.spawnerPick` | every spawner is used | D 650-653 |
| `shooter.cadence` | not "weapon" | Bim 47028 |
| `shooter.engage` | stop unless `"move"` | Bim 47059 |
| `shooter.resumeDelay` | [0.4, 0.8] | Bim 46993-47000 |
| `shooter.fireInterval` | [0.35, 0.55] | Bim 47176 |
| `respawn.mode` | respawns (only `"never"` disables) | Bim 44943 |
| `strafe.dwell`, `strafe.tap` | absent | Bim `RN` 47276 |
| `path.loop` | false | Bim `lN` 44879 |
| `jump.playerGravity` | false: a fixed 18 m/s^2 | Bim 44818 |
| `replay.speed` | 1 | Bim 48602-48720 |
| `replay.delay` | 0 | Bim 48602-48720 |

AimVal is stricter in a few places, because a typed loader should not guess:
`meta.id`, `meta.name`, `block.color`, `actor.color`, `body.headSize`,
`spawner.spawnDelay`, `rules.scoring`, `rules.weapon` and `rules.fireMode` are
required, block sizes must be positive (D 340), spawner sizes may not be
negative (D 341), and unknown block shapes, body shapes, spawner kinds, drill
types and behavior kinds are errors instead of upstream's silent fallbacks.

## Behaviors

`BehaviorKind` covers the seven kinds present in the 104 drills: `respawn`,
`shooter`, `cross`, `strafe`, `replay`, `path`, `jump`. Upstream also accepts
`sway`, `blink` and `decay` (D 115-126) but no shipped drill uses them, so
AimVal rejects them with a message that names the kind. Behavior order is kept.

| Kind | Required | Optional | Upstream |
|---|---|---|---|
| respawn | `delay` range | `mode` (`never`, `inPlace`, `reSpawner`) | Bim 44931-44957 |
| shooter | `difficulty`, `reaction` range, `aimErrorDeg`, `maxRangeM` | `cadence`, `engage`, `resumeDelay`, `fireInterval`, `rePeekReaction` | Bim 47007-47179 |
| cross | `waypoints`, `speed`, `interval` range | `killDelay`, `killImmediate`, `respawn`, `counterStrafe`, `pauses`, `legSpeeds`, `flashStops` | Bim 44679 |
| strafe | `speed` range, `travel` range | `dwell`, `tap`, `counterStrafe` | Bim 47276 |
| replay | `hz`, `frames`, `playback`, `hold`, `fireWhen` | `speed`, `delay`, `randomStart`, `smokes` | Bim 48602-48720 |
| path | `waypoints`, `speed` | `loop`, `counterStrafe`, `pauses` | Bim 44879 |
| jump | `height`, `interval` range | `playerGravity` | Bim 44818 |

Replay `frames` are six numbers per sample: x, y, z, crouch amount, fire flag,
airborne flag (`AIM_REPLAY_STRIDE = 6`, Bim 48584-48720). `smokes` are four
numbers per smoke: seconds, x, y, z (Bim 48639-48660). Both counts are checked
when parsing.

## Validation

`load_drill` and `parse_drill` parse and validate. `parse_scene_doc` checks the
doc shape, types, ranges, schema version and behavior kinds. Errors are
`SceneDocError` and read:

```
drill "creator-ascent-drill.json": field "scene.doc.actors[0].behaviors[2].kind":
unknown behavior kind "dance" (AimVal reads replay, strafe, jump, path, cross,
shooter and respawn)
```

`validate_scene_doc` checks:

- `item.mapId` (when not null) and `environment.map` are one of the eleven ids,
  or `environment.map` is absent for the empty arena.
- duplicate block, actor and spawner ids (D 353-356).
- every `spawner.actorTemplateId` names an actor (D 640-643).
- `rules.duration` is above 0 and at most 86400 seconds (D 332-333, 516-517).
- `rules.spawnerPick.count` is a whole number of at least 0 (D 650-653).

A `spawnerPick.pool` id with no matching spawner is a warning, not an error.
Upstream ignores stale pool ids (`pI`, Cnr 581-589) and two shipped drills
(`ascent-b-retake-from-mid-pre-aim-easy.json` and the hard variant) carry a pool
entry for a deleted `spawner-13`. Warnings are in `DrillFile::warnings`.

## Corpus status

All 104 upstream drills load: 87 aim, 14 hold, 2 flash, 1 moment; 1722 spawners
and 929 actors. Every behavior kind count matches `docs/parity/INVENTORY.md`.
Map ids: ascent, bonsai, duality, jam, juliett, pitt, plummet, port, rook,
triad, and infinity for the six Abyss drills (its map pack is under
`base/aim-maps`, so the inventory has no map row for it).

## Tools

`aimval_drills` (built in `apps/tests`) drives the loader:

```
aimval_drills --summary <scenarios dir>   # per drill identity and counts
aimval_drills --dump <drill file>...      # parsed item, scene and doc as JSON
```

`node tools/drills/summary.mjs` runs `--summary` on the clone (default
`.upstream/open-aim`, override with `--upstream`), prints counts per type, map
and behavior kind, and fails when they differ from
`docs/parity/INVENTORY.md`. Missing map rows are only accepted when the drill
total still adds up, which is how the Abyss drills are covered.

The test `apps/tests/sim_scene_doc_tests.cpp` loads the whole corpus when the
clone is present (env `AIMVAL_UPSTREAM`, else `<repo>/.upstream/open-aim`),
prints a skip message when it is not, and covers the synthetic fixtures,
including the malformed cases above.

## Runtime (M5.2 to M5.6)

`DrillRound` (`av/sim/drill_round.hpp`, `engine/sim/src/drill_*.cpp`) plays one
round at upstream's fixed 128 Hz. `step(DrillInput)` runs movement, bots,
the player's weapon, enemy shots and the end checks in upstream's order and
exposes bots, spawns, enemy shots and hits per tick. Every gameplay number is in
`data/rulesets/upstream-drills.json`, written by `node tools/drills/extract-rules.mjs`
from the pinned bundles; each ported function cites its bundle lines.

| Area | Files | Upstream |
|---|---|---|
| Hit shapes and poses (sphere, humanoid, stand and crouch, weapon poses) | `drill_body.cpp` | Bim 8266-8478 |
| Spawners: `maxAlive`, `spawnDelay`, `faceTarget`, `groundSnap`, `minShowGap`, `afterKill`, triggers, dispatchers, `spawnerPick` from the round's seeded stream | `drill_spawn.cpp` | Cnr 580-600, 3298-3459, Bim 47651-47840 |
| Behaviors: respawn, shooter, cross, strafe, replay, path, jump, `studioCrouch`, `hitSlow` tag slowdown, replay smokes | `drill_behavior.cpp`, `drill_shooter.cpp`, `drill_bot_effects.cpp` | Bim 44679-47276, 48465-48680, Cnr 600-785 |
| Round loop, scoring (clicking, tracking), fire mode, player health and armor, player death, kill volumes | `drill_round.cpp` | Cnr 2183-2208, 2653-2795, Ok 421-467, 9565-9627 |
| Enemy rank Iron to Radiant | `drill_rank.cpp` | `app/enemy-rank.js` |
| History per rank in SQLite (`%APPDATA%/AimVal/drills.sqlite3`) | `drill_history.cpp` | AimVal |
| Flash drills: curveball throw, blind curves, turn-away check, occlusion, results counters | `drill_flash.cpp`, `drill_behavior.cpp`, `drill_round.cpp` | Bim 1063921-1065350, 245773-245800, 249570-249900, 249877 |

Rules that came from the corpus rather than the milestone list:

- The round ends when the clock runs out, the player dies (`playerDeath: endRound`),
  or no spawner or dispatcher can produce another target (`targetsExhausted`,
  Cnr 2812-2846, Bim 47826-47840). `DrillResult::endReason` is `time`, `cleared` or `died`.
- `rules.moment` drills get 0 to 3 stars from the time against `parSeconds`
  (`BPUvDycd.js` 8-42, `DrillResult::stars`).
- `playerSpawns` (Studio extra starts): the round seed picks one of them or
  `playerSpawn` (Ok 12893-12905), so a replay gets the same start.
- `props` smokes (7 drills, all Omen): a smoke between a shooter and the player's eye
  stops the shooter from seeing the player (Cnr 1806-1859, spec table 1684-1805).
  Replay smokes (copycat) use the same test.
- `DrillResult` keeps score, time, kills, shots, hits (hit rate), humanoid hits and
  headshots, enemy shots faced and hit, damage taken, expired targets, the kill log
  (misses before each kill, reaction ticks in the empty arena) and one shooting
  error sample per shot (movement and firing degrees). History stores score, time,
  kills, shots, hits, death and the error samples; the extra counters are not persisted.

Tests: `apps/tests/sim_drill_tests.cpp` (bodies, seeded picks, early end, spawn
choice, smoke props, ranks, flash blind and turn-away, history) and
`apps/tests/sim_drill_trace.cpp` replays the five drill traces
(`aimval_tests --trace`, no tolerance changes).

### Flash drills (M5.6)

Both shipped flash drills (`ascent-dock-hold-vs-flashes-hard`,
`haven-a-site-hold-vs-flashes-easy`) are ordinary clicking drills whose cross bots
carry `flashStops`. The port in `drill_flash.cpp` and `drill_behavior.cpp` keeps
upstream's numbers, all read from the `flash` block of
`data/rulesets/upstream-drills.json`:

- A cross bot that reaches a flash stop first waits out its `pauses` entry, then
  throws a Phoenix curveball at `target` and waits `flash.wait`. The throw pops
  `popSeconds` (0.6 s) after it leaves the hand.
- At the pop, the eye-to-boom line is tested against walls (0.05 m margin) and
  smokes. A blocked line is `occluded` and does not blind.
- The blind angle is measured from the player's view at the pop. Past
  `turnAwayDegrees` (120) the check reports `turned-away` and nothing is applied.
- Otherwise the duration is `maxBlindSeconds` (1.1 s) times the product of the
  yaw curve (full to 50 degrees, floor at 65) and the pitch curve (full to 34,
  floor at 54), with a floor of 0.0675. A fraction under 0.05 is
  `below-threshold`. Phoenix flashes ignore distance, as upstream does.
- `DrillResult::flashesFaced`, `flashesBlinded` and `flashBlindSeconds` follow
  upstream's stats rule: a flash counts as blinding the player when it lasts over
  0.07425 s and the player looked within 70 degrees (`cos yaw * cos pitch`).
- The client draws the whiteout with a hole toward the pop and fades it over the
  last 0.35 s of the blind, plus the curveball and its burst in the scene.
  `tools/ui/capture-flash.ps1` captures that frame through `--play-test`.

Only the Phoenix curve is thrown: no shipped drill uses the other agents
(`kayo`, `breach`, `skye`, `yoru`, `vyse`).

### Corpus run

`aimval_drills --run-all [--only <name part>]` loads every scenario in
`<upstream>/scenarios`, plays each with a scripted player through the real
`DrillRound` and writes `build/validation/m5-run-all.json`: per drill the score,
rank, time, kills, shots, hits, shooting error samples, enemy shots, load and
simulation milliseconds, plus `zeroHitRounds`, `earlyPlayerDeaths` and
`noShotRounds`. Every zero-hit round and early death carries a `notes` entry
with the measured cause. A partial run (`--only`) writes `build/tmp/m5-run-partial.json`.
Results go to a SQLite file under `build/tmp/m5-history`.

The scripted player (`apps/tests/sim_drill_player.hpp`) is a heuristic, not a
reference player: it aims at the chest of the nearest bot that has a clear line,
settles to a stop before each tap, and otherwise alternates between an authored
start sweep and walking straight toward the nearest live bot. It has no
pathfinding and never takes cover.

## Not done in M5.2 to M5.6

- Bot animation: hit shapes use the stationary upper and lower pose
  (`drill_body.cpp` shortcut), so bot limbs do not move during run or shoot.
  The client skeleton from `aim-agents` is a rendering task.
- Creator waves and Dot targets are not ported: no shipped drill uses `waves`.
  Non smoke props (`lockdown`) are ignored; no shipped drill uses them.
- Mouse path and smoothness, tracking coverage graph and the round replay
  recorder and viewer (M5.5 viewer) belong to the client. The results screen
  does not show the flash counters yet; the headless report does.
