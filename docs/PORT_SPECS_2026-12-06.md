# openVaim 1.5.0 port specs, 2026-12-06

Worker specs for the queue in `docs/OVERNIGHT_2026-12-05.md`. Each section is one worker. All work lands on `sync/1.5.0`, never `main`.

## Setup for every worker

Your T3 worktree starts at `main`. Before any edit, in the worktree root (PowerShell):

```powershell
git fetch origin
git switch -c port/<id> origin/sync/1.5.0
cmd /c mklink /J .upstream C:\Users\Ryan\.t3\upstream-150
cmd /c mklink /J content C:\Users\Ryan\.t3\worktrees\AimVal\t3-12478e37-4ab97572115714df\content
$env:AIMVAL_TOOLS = 'C:\Users\Ryan\source\repos\AimVal\.tools'
$env:AIMVAL_UPSTREAM = 'C:\Users\Ryan\.t3\upstream-150\open-aim'
. .\tools\devshell.ps1
cmake --preset dev
cmake --build --preset dev
```

- `.upstream/open-aim` is upstream at v1.5.0 (`91eb5be`), read only. The 1.4.3 lock is `f74986c`; `git -C .upstream/open-aim diff f74986c 91eb5be -- <path>` shows what 1.5.0 changed. Changelog: `git -C .upstream/open-aim show 6afd32e:CHANGELOG.md`. Sync report: `docs/sync/2026-12-05-1.4.3-1.4.3.md` (125 KB, grep it).
- `content` is shared with the sync workspace and holds hardlinks to main's packs. Never reimport a map, agent or viewmodel that already has a folder there. Remove junctions with `cmd /c rmdir`, never `Remove-Item -Recurse`.
- Never pass `-D` flags to `cmake --preset dev` and never edit `CMakeCache.txt`.
- If the shell blocks `devshell.ps1` on execution policy, run the block in `powershell.exe -NoProfile -ExecutionPolicy Bypass`. Wait for a build to finish before editing its inputs. Doctest `-tc` names that contain commas need a wildcard (`-tc="*Hunter v1 and v2*"`). Leave no `aimval.exe` running: the installer test fails while one runs. Set `APPDATA` to a throwaway folder for every `aimval.exe` run, captures included; before every `aimval.exe` run, run `node C:/Users/Ryan/Documents/ai-brain/tools/game-guard.mjs` and, if it prints GAME RUNNING, launch nothing and commit the capture commands instead (the repo's `tools/game-guard.mjs` misses some games); build and test only in your own worktree, never in the sync checkout; never touch Ryan's `%APPDATA%\AimVal`.
- Run every command in the foreground. Grep files over 300 lines and read only the line ranges you need.
- Keep every AimVal addition: Duels and PvP, KAY/O and Grenadier face, map ambience and VFX, skins and skin VFX, HUD work, the `valorant` ruleset, launcher and Dev channel.
- Port upstream behavior line for line from the readable upstream source or the minified bundle (`app/site/next/js/*.js`); cite upstream file and line ranges in code comments only where the mapping is not obvious. Do not guess constants: find them.
- Never commit `assets-local/`, `content/`, `.upstream`, or anything Riot derived. No em dash or en dash anywhere, including comments and commit messages.
- Build, then run only the test cases you touched or added: `build/dev/apps/tests/aimval_tests.exe -tc="<name>"`. The lead runs the wider suites.
- Commit on `port/<id>` with plain messages. Do not merge, do not push, do not touch `main` or `sync/1.5.0`.
- Final report in under 30 lines: commits, files changed, tests run with pass counts, upstream line ranges you ported from, anything left open.

Known failing on `sync/1.5.0` before your work: map PVS (canyon and boxyard, S17), `aimval_shot_vandal` and `aimval_shot_phantom` and `aimval_drill_traces` (S18), `aimval_studio_upstream` and `aimval_studio_roundtrip`. Do not "fix" those unless your section owns them.

## S17: Boxyard and Fracture

Two parts in one branch.

Part A, Fracture (`canyon`). `aimval_import --map canyon` fails with `canyon.glb: image 0: invalid or unsupported 2D Basis KTX2`. Cause (checked by the lead): canyon's 250 textures are native BC1 and BC3, not Basis. KTX2 headers show `vkFormat` 133 and 134 (BC1 RGBA unorm and sRGB) and 137 and 138 (BC3 unorm and sRGB), all with Zstandard supercompression (scheme 2), sizes from 4x4 to 1024x1024. `engine/assets/src/basis.cpp` `decode_ktx2` only accepts native BC7 (145, 146) through `unpack_bc7`.

1. Generalize `unpack_bc7` to native BC1 (8 byte blocks) and BC3 (16 byte blocks) as well as BC7, keeping the authored mip chain and the size checks. Add `TextureFormat` values for BC1 and BC3 and carry them through every place that switches on `TextureFormat::bc7`: pack writer and reader, D3D11 upload (`DXGI_FORMAT_BC1_UNORM(_SRGB)`, `DXGI_FORMAT_BC3_UNORM(_SRGB)`), any CPU decode path. Grep `bc7` across `engine` and `apps` to find them. Keep the sRGB flag rule `usage == ImageUsage::color`.
2. Tests in `apps/tests/assets_image_tests.cpp`: one native BC1 and one native BC3 KTX2 built in the test (like the existing native BC7 case), mips and block bytes preserved, plus a wrong-size mip rejected.
3. Run `aimval_import --map canyon` with `AIMVAL_UPSTREAM` set. It writes the new `content/maps/canyon.pack` (new, so allowed). Fix whatever fails next the same way: find the cause in the data first.
4. `canyon.ropes.json` is out of scope (ropes are a later row); the import must ignore it.
5. Render poses: if render smoke tests need a pose for each map, add canyon the way `78c218e` added the other 1.5.0 maps.

Part B, Boxyard. Upstream has no `boxyard.glb`. Boxyard is a crate arena built from blocks: `scenarios/aim-rush-boxyard.json` has `mapId: null`, a `studioArenaSize` and 24 blocks, and `app/studio/boxyards.js` plus `boxyardDrill` in `app/studio/studio.js` (lines 681 to 750) make it a Creator place. S1 wrongly added `boxyard` to `data/maps.json` as a map.

6. Remove the `boxyard` entry from `data/maps.json` and from any map list or count that S1 or S1b grew for it (grep `boxyard`). Keep `net::is_duel_map("boxyard")` false.
7. Make `scenarios/aim-rush-boxyard.json` load and play as an empty arena drill: arena bounds, wall height, crate floor and wall surfaces, every block solid for movement and bullets, the five starts. Check how AimVal already plays `mapId: null` drills (`engine/sim/src/scene_doc.cpp`, `studio_export.cpp`) and reuse that path. If the drill needs arena fields AimVal does not parse yet (`arenaWallHeight`, `arenaTheme`, `floorSurface`, `wallSurface`, `floorTileScale`), port them from upstream `app/studio/arena.js` and `drill.js` and make them round trip.
8. Add Boxyard as a Creator place right after the Aim Rush layouts, built like `boxyardDrill`, if AimVal's Creator has a place picker; otherwise note it as open.
9. Tests: map list test without boxyard, the boxyard drill loads with 19 crates as solids and 5 starts, the canyon pack passes the map PVS test.

Acceptance: `aimval_import --map canyon` exits 0, map PVS test passes on the branch, new image and boxyard tests pass, a 300 frame smoke run on canyon and on the boxyard drill exits 0 (`tools/smoke-client.ps1`, throwaway APPDATA, second monitor, muted).

## S18: Re-record 1.5.0 traces

`aimval_shot_vandal` and `aimval_shot_phantom` fail on `sync/1.5.0` because 1.5.0 mirrored spray yaw (S2, `recoil-mirror-v1`), and `aimval_drill_traces` fails in `drill-shooter` (first divergence tick 95) because the 1.5.0 scenario `ascent-a-main-attack-pre-aim-easy.json` cut bot reaction from 0.9 to 1.1 s to 0.6 to 0.75 s. The 1.4.3 traces are not wrong; they are 1.4.3 truth. The sync branch needs 1.5.0 recordings.

1. Read `docs/TRACES.md` in full first. The recorder is `tools/trace/record.mjs` with `tools/trace/patch-trace.cjs` and `tools/trace/worker-trace.mjs`, applied to a scratch copy of the upstream app in `build/upstream-app`.
2. Point the recorder at the v1.5.0 app. Every patch anchor in `patch-trace.cjs` that no longer matches the 1.5.0 bundle must be re-anchored on the equivalent 1.5.0 code; each anchor must match exactly once. Do not loosen an anchor to a regex that could match elsewhere.
3. Re-record `shot-vandal`, `shot-phantom` and `drill-shooter` only, with the same inputs and settings as the 1.4.3 recordings (see TRACES.md and the trace headers).
4. Then check every other trace still passes on the branch with the new patches; if one fails, report its first divergence and do not re-record it without finding the cause.
5. The recorder runs Electron. Keep any window off Ryan's primary monitor, muted, and never send real mouse or keyboard input. Stop every process you start by exact PID.

Acceptance: the three traces pass, all other trace tests still pass, `tools/trace` diffs reviewed line by line in the report.

## S10: Warden and Bandit

1.5.0 adds two guns: Warden (a scoped battle rifle with its own ACOG overlay) and Bandit (a sidearm). Upstream sources: `app/site/aim-viewmodel/{warden,bandit}.json` and `.equip.json`, `app/site/aim-ads/warden/`, `app/site/media/{warden,bandit}/fire-*.wav`, `app/site/local/equipment-icons/{warden,bandit}.png`, `app/sniper-scopes.js` (`warden-bandit-v2`, the Warden overlay), `app/studio/drill.js` weapon list (line 22), `app/match-lobby.js`, `app/workshop-layout.js`, and the weapon table in the minified bundle.

1. Rerun `tools/upstream/weapons/extract.mjs` against v1.5.0 so `data/rulesets/upstream-weapons.json` gains both guns with every stat (damage by range and zone, fire rate, magazine, reload, spread, recoil, ADS zoom and its movement and spread rules). If the extractor misses fields for them, extend it; never hand-type stats.
2. Import viewmodels with `aimval_import --viewmodel warden` and `--viewmodel bandit` (new folders, allowed) and add them to `data/render/viewmodel-graphs.json` like the other guns.
3. Sim: both weapons fire, reload and ADS per the rules. Warden ADS uses the scope path like the Marshal and Outlaw, plus its own overlay per `sniper-scopes.js`.
4. Audio: fire sounds through the audio bank like other guns (`engine/audio/src/bank.cpp`), loaded at runtime from the upstream path, nothing committed.
5. Everywhere a weapon list exists, add them in upstream order: HUD (`apps/client/ingame_hud.cpp`), Creator weapon picker, loadout and buy lists, Duels weapon choice if Duels lists guns, `apps/tests/sim_movement.cpp` list.
6. Tests: weapon table values for both guns match the extracted upstream values, damage at three ranges and three zones, fire interval, magazine and reload, Warden ADS zoom.

Acceptance: build passes, new tests pass, a 300 frame smoke run holding each gun exits 0, and a second monitor capture of Warden ADS shows the overlay.

## S11a: Creator Mirror bot, Leaves after, HP and shield refill

1.5.0 Creator additions (read the 1.5.0 changelog entries for Creator first):

- Mirror bot (`move: "mirror"`, `mirror-bot-v1`, `app/studio/drill.js` lines 199 to 208 and 377 to 410): copies the player's movement live along the line from the bot to the player's start. Fields `mirrorSide` same or flip, `mirrorDepth` toward or away, `mirrorDelay` 0 to 1 s, `mirrorReach` 0.5 to 2, max speed 14 m/s, blocked by boxes and walls. The game side lives in the minified bundle; find it by the field names.
- Leaves after (`leave-after-v1`, `drill.js` 1964 to 1966, `studio.js` 3763 and 3849): a bot not killed within `leaveAfter` seconds (max 30, slider 0 to 15 step 0.5) of showing up leaves.
- Bot and dot HP range 1 to 1000, and shield refill: find both in the 1.5.0 changelog and the `drill.js` diff (`git -C .upstream/open-aim diff f74986c 91eb5be -- app/studio/drill.js`).
- The Dot target changes in 1.5.0 if any (same diff).

1. Scene doc: parse, validate and round trip every new field exactly as upstream exports them (`aimval_studio_roundtrip` style). Defaults per `drill.js` line 379.
2. Sim: Mirror movement, Leaves after, HP range and shield refill behave as upstream, on the sim tick.
3. Creator UI: the new bot kind and fields in the bot panel, with upstream labels.
4. Tests: round trip of each new field, Mirror moves same and flip with the right delay and reach and stops at a box, a bot with `leaveAfter` 2 leaves at 2 s, HP 1000 bot takes the right number of hits, shield refill.

Hunter (`rush-bot-v1`, `hunter-v2`) is S11b, a later spec. Do not start it.

Acceptance: build passes, new tests pass, a Creator drill with one Mirror bot and one Leaves after bot plays for 300 frames in a smoke run.

## S19: 1.5.0 native hitboxes from the animated skeleton

After S18 re-recorded `shot-vandal` and `shot-phantom` on 1.5.0, both fail only on frame 32 `hitPointMeters` (error 0.00265 and 0.00260 m against a 0.001 m tolerance). Worker finding, not yet checked by the lead: 1.5.0 `walk-hitbox-sync-v1` and `all-motion-native-hitboxes-v1` place bot hitboxes from the skeleton pose (`aimWalkDescriptor` and `aimWalkSkeletonPose`, `walkPose.time` 0.62 s for this bot), so the head sits about 2.65 mm forward of the 1.4.3 pose. The test builds the target from a hardcoded `standing_head` (`apps/tests/sim_weapon_trace.cpp` lines 49 and 149).

Upstream: `app/site/next/js/CnrSARj_.js` lines 96, 1060 to 1200 (`aimWalkDescriptor`, `aimWalkSkeletonPose` and their callers), plus the same tags in `BiMsX6Xn.js` line 4984. Compare with 1.4.3 at `f74986c` to see exactly what changed.

1. First confirm the cause: compute the 1.5.0 head shape for the trace's bot from the upstream code and show it matches the recorded frame 32 hit point within 0.001 m, and that the 1.4.3 shape does not. Report the numbers. If the cause is different, stop and report.
2. Port the 1.5.0 hitbox placement for every motion upstream covers (stand, crouch, walk, run, jump, fall, land) into the sim where AimVal builds bot hit shapes, so production and tests use the same path. Keep the agent bodies, Duels and skins behavior that AimVal added.
3. Update the shot trace tests to build their target through that path instead of the hardcoded head. `shot-sheriff` and `shot-operator` were recorded on 1.4.3: if they now fail, re-record them on 1.5.0 per `docs/TRACES.md` (patches already updated by S18) rather than keeping two hitbox models.

Acceptance: every `ctest --preset dev -R "trace|shot"` test passes on the branch, plus the hitbox and drill tests you touch.

## S11b: Creator Hunter bot

The Hunter (`move: "hunter"`) runs to the player around boxes and walls and peeks. Two versions exist and both must work: the old Hunter (`rush-bot-v1`, `rush-push-v5`, `rush-peek-v8` and `v9`, `rush-pose-v1` and `v2`, `hunter-jiggle-v1`; fields `hunterHold`, `hunterJiggle`, `hunterFight`, `hunterPeek`, `hunterLine`, `hunterPose`, `hunterJiggle2`, `hunterStop`) and the new Hunter (`hunter-v2`, `bot.hunterV === 2`; fields `hunterDots`, `hunterVias`, `hunterMoves`, `hunterAfter`, `hunterFights`, `hunterChaos`). New Hunters default to `shoots: "gold"` and `hunterV: 2`.

Upstream: `app/studio/drill.js` lines 198, 209 to 260 (ranges, `isHunter2`, `hunter2Parts`, `toHunter2`), 377 to 410 (defaults and exported fields), 1058 and on (the nav mesh: STEP_UP, DROP), 1349 and on (sight and peek line) plus every other `hunter` hit in `drill.js`; Creator panel in `app/studio/studio.js` (grep `hunter`, around 3703); game side in `app/site/next/js/BiMsX6Xn.js` lines 4406 to 4814 (every marker listed above) and `CnrSARj_.js` line 47. `app/aim-rush-bots-ui.js` may share pieces. S11a already ported the Mirror bot into `engine/sim/src/drill_behavior.cpp` and `drill_round.cpp`; follow its structure.

1. Scene doc: parse, validate, export and round trip every Hunter field for both versions, with upstream defaults and ranges, plus "Switch to the new Hunter" (`toHunter2`).
2. Navigation: port the upstream nav mesh build and path search exactly (step up, drop, walls), seeded the same way, so a Hunter picks the same route as upstream on the same scene.
3. Behavior: run in, stop at `hunterHold` metres on sight, peek, jiggle, poses, push or hold after, re-peek; v2 builds each appearance from the ticked parts with `hunterChaos` variation, drawing random numbers in upstream order.
4. Creator UI: Hunter bot kind and its fields for both versions, upstream labels.
5. S11a left one gap: a custom `dotColor` survives Creator drafts but `import_drill` from compiled scenario JSON loses it. Fix it here.
6. Tests: round trip of both versions, `toHunter2` mapping per upstream, a Hunter in a box arena reaches its hold distance without passing through a box, v2 with chaos 0 repeats the same run twice, and the dotColor import.

Acceptance: build passes, new tests pass, the Creator smoke run with one old and one new Hunter plays 300 frames.

## S20: 1.5.0 weapon follow-ups

Found while reviewing S10.

1. ADS camera follow. The 1.5.0 weapon table (already extracted by S10) gives the Vandal and Phantom `hipFire.cam.adsFollowPitch` and `adsFollowYaw` 0.8. Upstream `BiMsX6Xn.js` (grep `adsFollowPitch`): while zoomed, the camera recoil follow uses `adsFollowPitch` and `adsFollowYaw` when present, else `followPitch` and `followYaw`. Port that into the AimVal camera recoil code and its weapon model loader. Test: zoomed camera recoil for the Vandal uses 0.8, hip fire is unchanged, a weapon without the fields is unchanged.
2. Tour de Force ADS transition is 0.1 s in 1.5.0 (was 0.2). Confirm the sim reads it from the table and a test covers it.
3. Duels: `data/rulesets/duels.json` leaves out Warden and Bandit because no third person weapon packs exist (`render_agent_tests.cpp` checks packs). Import `content/agents/weapon-warden.pack` and `weapon-bandit.pack` the way the other third person weapons were imported (find the importer path with grep `weapon-vandal`), then add both guns to Duels in upstream order.

Acceptance: build passes, new tests pass, `render_agent_tests` passes with both guns in Duels.

## S13: VALORANT Training lobby

1.5.0 replaces the drill page with one lobby screen. Upstream: `app/match-lobby.js` (998 lines) and `app/match-lobby.css`, plus `app/site/local/training-arena-config.mjs`, `training-arena-style.mjs`, `app/site/local/loading/maps/*.cover.svg` and map banner art. Read the header comments of `match-lobby.js` first: left is the map banner and its drills, Change map opens the slanted map picker, right is a flat map of the picked drill (bots, your start) with one row for rank, bots, mirror and Start, plus tabs, per-drill weapon and tweaks, the hours played counter (`hours-played-v1`) and the Stats view.

1. Find AimVal's current drill selection screen (`game/screens/player_screens.cpp` and its RmlUi documents) and rebuild it as the lobby, keeping every existing function (favorites, stats, scores, start) working.
2. Port the lobby's behavior and data exactly: what each tab lists, map picker order, per-drill weapon and tweak choices and where they are stored, hours played (total, per day, per drill, rounds cut short not counted, 1800 s cap per round, seeded from saved runs the first time).
3. Look: match upstream layout and labels, built from AimVal's existing RmlUi theme tokens and styles. Ryan's UI rules apply and win where upstream differs: no em or en dash, no label above a title, no helper sentence under a title, no hardcoded colors. List any upstream element you dropped for these rules.
4. Leave a seam for Playlists: upstream shows Playlists as a map in the picker (`app/playlist.js`, S12). Add the picker entry only if S12 is in; otherwise leave a named hook.
5. Tests for the data side (hours played math, tweak storage round trip, drill list per tab). Captures: lobby, map picker and Stats at 1920x1080 through the existing offscreen screen capture path (grep `--shot` and `screen` in `apps/client/main.cpp`), inspected by you before reporting.

Acceptance: build passes, new tests pass, the three captures exist and show the screens, starting a drill from the lobby plays it.

## S21: first person weapon placement

Ryan reports the first person gun sits wrong, for example the Bandit hip capture draws too low (`aimval.exe --shot ascent 0 --viewmodel bandit --state idle`). Find out which weapons and states are affected and why, then fix it at the cause.

1. Get ground truth from upstream at 91eb5be. Upstream renders the viewmodel in the browser (`app/site/aim-viewmodel/`, `app/site/aim-ads/graph-runtime.mjs`, the bundle code that places the viewmodel camera and parents the gun to the hand bone). Capture upstream frames for the same weapon, state, FOV and resolution with the existing headless browser setup under `tools/trace/` (record.mjs launches the upstream site), and AimVal frames through `--shot`. Compare side by side for at least Bandit, Classic, Sheriff, Ghost, Vandal, Phantom, Operator, Warden and the knife, idle, ADS and fire.
2. Trace AimVal's chain: viewmodel camera FOV and projection, the per weapon offset and the hand or weapon socket the gun is parented to (`engine/render/viewmodel/`, fpgraph, the importer that writes `content/viewmodels/<id>.pack`), aspect handling. State the exact cause with a check that rules out the alternatives (for example dump the gun root world matrix in both and compare).
3. Fix the cause, not per weapon nudges, unless upstream itself uses per weapon offsets. Add a regression test on the computed transform for the affected weapons.
4. Captures before and after for every weapon above, upstream next to AimVal, inspected by you.

Branch from `origin/sync/1.5.0` (Bandit and Warden only exist there). Say in the report whether the same bug shows on `main` for the 1.4.3 guns, so the lead can carry the fix to main.

Acceptance: build passes, the regression test passes, `ctest --preset dev-fast` no worse than before, captures match upstream placement.

## S14: older parity rows (superseded by S14a and S14b)

Six rows open since 1.4.3: melee inspect, bullet tracers, the shooting error graph, angle aids, video settings and Collection sights. For each, find the upstream behavior at 91eb5be (grep the bundle and `app/`, and `docs/parity/` for the existing row) and what AimVal has today. Port what is missing, one commit per row, each with a test on the logic side and a port comment citing the upstream file. UI follows upstream layout and labels with AimVal theme tokens and Ryan's UI rules (no em or en dash, no label above a title, no helper sentence under a title, no hardcoded colors); list dropped upstream elements. Update the parity ledger rows. If a row is much bigger than the others, finish the rest and report it as open with what it needs.

Acceptance: build passes, new tests pass, `ctest --preset dev-fast` no worse than before, captures of each visible change through the offscreen path, inspected by you.

## S14a: tracers, shooting error and angle aids

A first S14 pass mapped these rows without porting them. Its findings: tracers upstream have player, enemy and per skin controls for look and frequency, AimVal draws one fixed gold tracer; the shooting error graph shows during rounds upstream with Off, Graph and Graph + numbers, while the AimVal ledger row describes a results screen graph; angle aids upstream are kill order pips, a height tick and head height wall lines, and AimVal has none. Port all three from 91eb5be (grep the bundle and `app/`), one commit each, settings included, with logic tests and offscreen captures. UI rules as in S13. Update the parity ledger rows.

## S14b: video settings, melee inspect and Collection sights

Same first pass: upstream split Potato mode into separate video controls; melee inspect upstream plays skin specific motion montages, and AimVal has an inspect input on the renderer that live sessions never set and no load of the melee motion manifest (it is one long JSON line: read it with a parser, not a text dump); Collection sights were not mapped. Port all three from 91eb5be, one commit each, with tests and captures. UI rules as in S13. Update the parity ledger rows.

## S11c: Hunter on map drills

S11b merged into `sync/1.5.0` at 215c406 with the Hunter walk grid (`StudioLevels`, `hunter_map_grid`, `pack_walk`) and tests, but no game call site passes `StudioLevels`, so Hunters on map drills get no walk grid and fall back to the crate solids.

1. Build `StudioLevels` from the loaded map collision (multi level floor heights at x, z and the chest and knee wall test that upstream `app/studio/drill.js` uses) and pass it everywhere a Creator drill compiles for play or export (grep `compile(` and `export_scenario(` in `game/` and `apps/client/`). Match upstream for what happens when the map is not loaded.
2. Creator canvas: upstream edits `hunterDots`, `hunterVias`, `hunterStop` and `hunterLine` by dragging handles on the 2D map. S11b used add, remove and reset buttons. Port the drag handles the way existing draggable Creator markers work.
3. Test: a map drill Hunter compiled through the game path has `walk` and a `:w` grid key. Smoke a Creator Hunter drill on a real map.

## S12: Playlists

Upstream `app/playlist.js` (539 lines, playlist-v1 to v4, notes at the top) and `app/playlist.css` at 91eb5be. Playlists is a map in the S13 lobby: Change map > Playlists shows your playlists on the left (search), the picked playlist's drills on the right, and a bottom row with name, facts, Edit, Share code, Delete, Auto next, Shuffle and START PLAYLIST. Edit uses the same stage with rounds minus and plus, remove, drag to reorder and add drill; nobody starts with ready made lists. Between rounds the normal results screen stays with one bottom card (score, next drill, 5 s ring). At the end the Playlists map opens on that playlist with the run's results. Storage keys: `es-playlists-v1`, `es-playlist-runs-v1`, `es-playlist-sel-v1`, and the live run (sessionStorage upstream; keep it in memory or a profile file).

AimVal seam: `LobbyPlaylistsHook` in `game/screens/player_screens.hpp` (disabled), the lobby in `game/screens/screen_lobby.cpp`, lobby data in `engine/sim/src/lobby_data.cpp`, drill history in `av::sim::DrillHistory`.

1. Port the data side first (playlist model, save and load in the profile folder, share code encode and decode, best per drill via run history, round minutes estimate, auto next and shuffle order) with doctest tests.
2. Port the lobby map, edit stage, between round card and end screen, enabling the hook. UI rules as in S13.
3. Captures: `--menu-screen` for the Playlists map and the edit stage (add screen ids if missing), with a throwaway APPDATA holding two sample playlists created by the test fixture, never by code in the client.

Acceptance: build passes, new tests pass, `ctest --preset dev-fast --timeout 600` no worse than sync, captures inspected.

## S22: Creator round trip on 1.5.0

`aimval_studio_roundtrip` fails on sync for 2 of 41 Creator scenarios. Find which two and why (run the test with `--output-on-failure`; they were linked to Fracture and the 1.5.0 Creator bots). Compare against upstream 91eb5be Creator save and load (`app/studio/`). Fix the port, not the expectation, unless upstream itself changed the scenario; then update the fixture and cite the upstream change. Acceptance: `ctest --preset dev -R studio --timeout 600` passes, plus `dev-fast` no worse.

## S23: Sheriff and knife fire placement

After S21 (see `docs/HANDOFF_S21.md` on sync), the first person fire sheet matches upstream for 7 of 9 guns; Sheriff and the knife still differ. The S21 sheets are in `C:/Users/Ryan/.t3/s21-captures/after/`. For Sheriff, find which step of the upstream `DXHU7cEs.js` fire path (burst punch, pistol specific recoil kick, native graph frame) AimVal handles differently, with numbers for the gun root at the first shot like S21 did for Bandit. For the knife, AimVal uses a synthetic fire clip: port upstream's melee attack clip selection instead (S14b melee inspect added montage loading in `engine/core/include/av/core/melee_motion.hpp`). Capture before and after with `--viewmodel <id> --state fire` and a throwaway APPDATA. Acceptance: Sheriff gun root within 1 mm of upstream at the first shot, knife plays the upstream attack clip, viewmodel tests pass.

## S24: Kuronami pack error and parity notes

1. `aimval.exe --shot ascent 0 --viewmodel kuronami-vandal-standard --state idle` fails with "Viewmodel clip bone outside rig" (`engine/render/viewmodel/rig.cpp:103`) on sync. Find which clip and bone, why the index is out of range (importer bone mapping or a clip from another rig), and fix the importer or loader. If the pack must be reimported, write it to a new file name and report it; never overwrite a shared pack in `content`. Capture Kuronami idle and ADS.
2. `node tools/parity/check.mjs` fails on the S14a rows `tracers` and `shooting-error` (notes lack a test or artifact reference). Add the real test names and capture script (`tools/ui/capture-round-aids.ps1`) to those rows.

Acceptance: Kuronami loads and its captures are inspected, `node tools/parity/check.mjs` passes, viewmodel tests pass.

## S25: Knife combo and heavy attacks

S23 made knife fire play the upstream `attack1` montage from the melee motion manifest. Upstream picks the clip per event: `app/site/next/js/DXHU7cEs.js:188` at 91eb5be, `event.inspect ? 'Inspect' : event.heavy ? 'Heavy' : (event.combo % 2 ? 'Attack2' : 'Attack1')`, and plays it while the elapsed time is below the clip duration. Find where upstream sets `combo` and `heavy` on the melee event (primary swing chain, alt fire heavy), port that into the sim melee event and `ViewmodelInput`, load `attack2` and `heavy` montages next to `attack1` in `engine/render/viewmodel/viewmodel.cpp`, and select them the same way. Skins with their own `*.motions.json` (`blackmarket-butterfly`, `champions-2021-karambit`, `champions-2024-blade` and others) must use their own clips.

Acceptance: render_viewmodel tests cover combo parity and heavy selection with root numbers against upstream for the base knife; captures `--viewmodel knife --state fire` for attack1, attack2 and heavy (add a state or flag if missing) inspected; dev-fast no worse than sync.

## S26: Scope 2x key only mode

Upstream `app/scope-zoom-setting.js` (54 lines) at 91eb5be adds Settings > General > Mouse "2x zoom (toggle scope)" under Scope mode: `click` (default) cycles 1x, 2x, off on scope click; `key` makes scope click toggle only 1x and off, and 2x comes only from the Scope 2x zoom key (`adsZoom2` keybind). The row shows only in toggle scope mode and falls back to `click` while `adsZoom2` is unbound. AimVal has no `adsZoom2` binding or setting (parity row `scopes`). Port the binding (keybinds screen and persistence), the setting row, and the sim scope cycle for Marshal, Outlaw and Operator.

Acceptance: sim_weapons tests for both modes and the unbound fallback, ui_settings_tests persistence, a `--menu-screen` capture of the settings row, parity row `scopes` updated with the test names, dev-fast no worse.

## S27: Jett and Neon ability sounds

Upstream `app/site/aim-audio/jett.mjs` and `neon.mjs` (87 lines each) with the wav files in `app/site/aim-audio/jett/` and `neon/` at 91eb5be. AimVal plays weapon cues in `drill_audio.cpp` but no ability sounds (parity row `sounds`). Port the cue table and trigger points (Tailwind equip and dash, Updraft, Blade Storm equip, throws and last knife, High Gear equip, sprint loop and slide) onto the existing ability state in `engine/sim/abilities.cpp`, importing the wav files into the ignored content layer the same way weapon audio is imported (new files only; never overwrite an existing file in `content`). Chamber has no upstream audio module; leave it and say so.

Acceptance: audio_tests cover the cue catalog and that each ability event plays its cue once at the upstream time; the parity row `sounds` lists what is done and what remains; dev-fast no worse.

## S28: Playlist countdown arc

On `port/s12` (not yet merged): the between round card shows the 5 s countdown as a round button with seconds, but upstream `app/playlist.js` and `app/playlist.css` at 91eb5be draw a progress arc around it. Port the arc (RmlUi decorator or a drawn ring) with the same timing and colors, and nothing else on the screen. Work on `port/s12` directly (`git switch port/s12`, no new branch). Captures need the brain game guard clear; if it reports a game, commit the capture command in `docs/S12_CAPTURE.md` instead.

Acceptance: build passes, playlist tests pass, a unit test for the arc progress value over time, capture or capture command.

## S29: Neon movement foley and online ability audio

S27 ported the Jett and Neon ability cues for local rounds. Still open from upstream `app/site/aim-audio/neon.mjs` at 91eb5be: the movement foley groups (`jump`, `land`, `run`, `sprint`, `air`; `GROUPS` and `LEVEL` at lines 10 to 14) on the game's footstep clock (accumulate while speed is at least 0.6 times run speed, one step per 0.29 s, line 12) while High Gear is active. Port the groups, levels and step clock onto the existing footstep generator in `apps/client/drill_audio.cpp`, importing any missing wav files as new files only. Then make online rounds (`apps/client/online_session.cpp`) play the same ability cues and foley for the local player and for remote players from their replicated ability state, using the same cue table.

Code and tests only; no aimval.exe launch needed. Acceptance: audio_tests cover the step clock, each foley group and online cue triggering from replicated state; parity row `sounds` updated; `ctest --preset dev-fast -E installer --timeout 600` passes.

## S30: Angle aids route planner and minimap order

S14a ported kill order pips, the height tick and head height wall lines. Still open (parity row `angle-aids`): upstream `app/site/next/js/OkAdunfX.js` at 91eb5be builds a bot order planner (`Vy(...)` assigned to `wt` when `botOrderWanted` is set, advanced each frame with `Ln.advance`, written to `t.botOrder.current` with `numbersOn` and `aim.deltaM` / `distH`) that the order overlay and the minimap numbers read. AimVal's guide picks visible targets by distance instead. Port the planner (route order over the drill's bots, advance on kill, the aim delta and horizontal distance it reports), feed the existing pips and height tick from it, and draw the order numbers on the minimap as upstream does. The next bot silhouette stays out of scope.

Code and tests only; no aimval.exe launch needed. Acceptance: sim or hud tests that the planner order and advance match upstream on two shipped drills (cite the upstream lines you followed), the minimap number data is produced, parity row `angle-aids` updated, `ctest --preset dev-fast -E installer --timeout 600` passes. Captures come later from the lead.

## S31: Playlists layout 1:1

On port/s12. Match upstream `app/playlist.js` and `app/playlist.css` at 91eb5be: plural labels from `plural()` (playlist.js:23, 162, 233); edit rows as grip, number, 180 by 100 map thumbnail, name, round stepper and remove (playlist.js:225 to 245, playlist.css:6 to 24 and 121 to 128) with nothing clipped at 1920 wide; the add drill row (playlist.css:28 to 29); the between rounds card `#es-pl-card` at the bottom center of the result screen with the segment bar, score, a 58 px SVG stroke ring with the countdown centered and the next drill (playlist.css:60 to 87). Keep the S28 countdown timing.

Acceptance: tests for the plural labels and the ring arc fraction, `ctest --preset dev-fast -E installer --timeout 600` passes, captures of playlists, playlist-edit and playlist-result per docs/S12_CAPTURE.md checked against this list.

## S33: Naru Kami kunai form switch

S25 ported per skin swing counts, including 3 swings for the Naru kunai form (`swing_count("naru-kami", true)`), but nothing switches forms yet. Upstream at 91eb5be, `app/site/next/js/OkAdunfX.js:948` (`/^naru-kami/` block): the form starts as katana and resets to katana whenever melee is equipped; holding inspect after an inspect event for 1.65 s as katana or 1.03 s as kunai commits one transform event (`transform: true`, `from`, `form`) and flips the form, once per inspect press (`committed`). The swing count, the montage and the viewmodel follow the form (`app/site/aim-viewmodel/naru-kami.mjs`, 4.5 KB, and the naru-kami-v1 hooks at OkAdunfX.js:540 and DXHU7cEs.js:14). Port the state, the hold timings, the transform event, the form driven swing count and the viewmodel form switch. Import any missing assets as new files only.

Acceptance: sim tests for reset on equip, both hold thresholds, one transform per press and the swing count per form; parity row `collection` notes updated; `ctest --preset dev-fast -E installer --timeout 600` passes. Lead takes captures.

## S34: Duel ability state wire (research)

S29 added `OnlineSession::ReplicatedAbilityState` and remote ability cues, but the AV12 Duel wire does not carry ability state, so remote Jett and Neon sounds never play online. Research only, no code: find how upstream at 91eb5be replicates ability state in Duels (client and server, cite files and lines), compare with AV12 in `engine/net` and `apps/client/online_session.cpp`, and write `docs/S34_DUEL_ABILITY_WIRE.md` with the fields upstream sends, rates, which side is authoritative, the smallest AV12 change that carries them, version and compatibility impact, and a test plan. The lead takes the protocol decision to Ryan before any implementation.

## S35: Naru Kami effects and sounds

S33 ported the Naru Kami forms. Still open from upstream at 91eb5be: the water blade and inspect effects in `app/site/aim-viewmodel/naru-kami-fx.mjs` (17 KB, with `naru-kami-fx.json`, `naru-kami-fx.bin` and the `naru-fx-*.png` textures), and the `melee-naru-kami` sound set in `app/fan-audio.js` (line 22 picks it, line 56 picks the kunai variants from the event form). Port the effects onto the existing viewmodel effect path (the way other melee or skin effects are drawn today), driven by the form, inspect and transform events from S33, and the sounds onto the existing melee audio path with the kunai variants. Import assets as new files only through the importer.

Acceptance: tests that the effect timeline and the sound pick follow form, inspect, attack and transform events; parity rows `collection` and `sounds` updated; `ctest --preset dev-fast -E installer --timeout 600` passes. Lead takes captures.

## S36: Remaining melee sound sets

S35 ported `Bank::melee_pack` and the Naru Kami set. Upstream at 91eb5be ships ten more sets in `app/site/media/melee-*/` (tactical, prime-axe, soulstrife, kuronami, prime-kunai, xenohunter, champions-2024, champions-2021, vct-2025, vct-2026), each with `actions.json` naming its clips (`app/fan-audio.js:14-33`). Import every set as new files through `aimval_import --audio` (add each `actions.json` to the importer references the way S35 did), and make `Bank` read the clip names from `actions.json` instead of a hard-coded list, so attack counts follow the file. Default melee keeps `melee-tactical`.

Acceptance: a test per set that equip, inspect, heavy and every attackN resolve and the combo wraps at that set's count; `sounds` parity row updated; dev-fast passes.

## S37: Scope reclick guard and Smooth aim

Two small settings gaps. Scope: `app/site/next/js/OkAdunfX.js:540` ignores a second zoom click within 200 ms of opening level 1 when the weapon has more than one level (`__aimScopeOpenedAt`). Port that guard onto AimVal's zoom cycle for mouse and key. Smooth aim: `app/video-settings.js:116` adds the Smooth aim row and `app/site/local/threaded-game-bridge.mjs` applies `smoothAim`; port the setting key, default, Video settings row and its effect.

Acceptance: tests for the 200 ms guard (inside and outside the window, single level weapons unaffected) and for Smooth aim persistence and effect; `scopes` and `video-settings` parity rows updated; dev-fast passes.

## S38: Next bot x-ray

Angle aids still miss `nextBotXray` (`app/site/next/js/OkAdunfX.js:841` default off, `:948` draws the next bot from `botOrder.current.nextId` through walls, `:950` adds it to the aid keys, the presets and the settings list). Port the setting, its preset values and the see-through silhouette of the next bot in kill order on top of S30's route planner order.

Acceptance: tests that the x-ray target follows the planner's next bot and is off by default and in the presets that keep it off; `angle-aids` parity row updated; dev-fast passes. Lead takes captures.

## S39: Drill waves

Shipped drills with `round.order === "waves"` load but play as one group: SceneDoc keeps `waves` in extras and DrillRound never reads them (`bot-creator-kinds` parity row). Port the wave controller and the wave HUD: `app/site/next/js/CnrSARj_.js:12-47` (studio waves runtime), `app/site/local/wave-hud.mjs`, and the rules in `app/studio/drill.js:674-796` (bots in no wave are live from the start, trades need targets in the same wave, a rusher in a wave walks its route once and is gone at the end, `waveOnce`). The next wave starts when the current one is cleared, as upstream decides.

Acceptance: sim tests for wave start, advance, clear and the waveOnce rusher, a test that every shipped waves drill runs all its waves, the HUD count, and `bot-creator-kinds` parity row updated; dev-fast passes. Lead takes captures.

## S40: Jett Cloudburst

Jett's ability1 (Cloudburst) is only an enum today. Port it 1:1: the ability rules in `app/site/local/jett-kit.mjs` (`cloudburst` in `jettRules`, throw, curve, flight ball and smoke zones), the smoke rendering through AimVal's existing smoke path (Creator smokes already render), and the audio in `app/site/aim-audio/jett.mjs:15,65,74-77` (equip-smoke, smoke-throw, smoke-flight loop, smoke-form, smoke-loop at rate 128). Smokes block bot sight and shots as other smokes do.

Acceptance: sim tests for the throw, curve, zone lifetime and sight blocking, audio tests for each cue, `jett` and `sounds` parity rows updated; dev-fast passes. Lead takes captures.

## S41: Route grid head lines

Angle aids still draw head-height wall lines from AimVal's own pass. Upstream builds them from the route planner grid as a resumable job: `app/site/next/js/OkAdunfX.js:841` (`As` cache with `headLines` and `lineJob`, `R(g)` starts `_y(grid, t)` and runs `lineJob.next()` inside the frame budget, merged wall segments in `headLines`). Port `_y` and the job onto S30's `RouteSession` and its per-frame budget, and draw the merged lines through the existing wall line renderer.

Acceptance: tests that the job resumes across budgets and gives the same merged lines as one full run, and that lines come from the planner grid; a Debug timing of the job on two maps; `angle-aids` parity row updated; dev-fast passes. Lead takes captures.

## S42: Performance counter

Upstream 1.5.0 has a Performance counter row (`app/video-settings.js:84`: Off, On for a small FPS in the top-left corner, On + details for frame time, 1% low and worst frame) driven by `app/site/local/performance-meter.mjs` (11 KB, read all of it for the windows, percentiles and layout). Port the setting, its key and default, and the in-round counter onto AimVal's HUD.

Acceptance: tests for the FPS, frame time, 1% low and worst frame math against fixed frame time series, and for the setting persistence; `video-settings` parity row updated; dev-fast passes. Lead takes captures.

## S43: 3D render scale

Upstream 1.5.0 has a 3D render scale choice (`app/site/next/js/Dc2Dm9E6.js:2`: `renderScale` with its options, the `renderSize` helper, the hint "Lower means more FPS but a blurrier image" and the "Render N%" sub label; `app/frame-log.js` logs it). Port the setting with upstream's values and default, render the 3D scene at the scaled size and upscale it to the back buffer before the HUD and menus, so 2D stays sharp.

Acceptance: tests for the scaled size math, setting persistence and that the HUD pass uses full size; `video-settings` parity row updated; dev-fast passes. Lead takes captures.

## S44: Interface mode and Compatibility preset

Upstream 1.5.0 `app/video-settings.js:8-48` has Interface (Enhanced or Performance), a Compatibility preset that sets the weak PC choices (same resolution, sun shadows off, anti-aliasing off, 2 nearest map lamps and no spot lamps, map culling on, Interface Performance) and restores the previous choices when another preset is picked, and notes which choices need a restart. Port Interface mode and the Compatibility preset onto AimVal's Video settings, keeping AimVal's anti-aliasing choices.

Acceptance: tests that the preset sets and restores the listed choices, Interface persistence, and the restart flags; `video-settings` parity row updated; dev-fast passes. Lead takes captures.

## S45: Creator Detailed view and minimap aspect

The Creator's Detailed view is a route and trigger overlay, and its minimap is stretched to the stage (`creator-core` parity row). Upstream draws the real map with textures and baked lighting in `app/studio/detailed-map.js` (`loadDetailedMap`), with character models from `app/studio/agent-models.js`, and keeps the minimap at the map's aspect (`app/studio/studio.js`, `app/studio/view3d.js`). Port both onto the RmlUi Creator using AimVal's existing map renderer and agent packs.

Acceptance: tests that the Detailed view loads the map pack and agent models, and that the minimap keeps the map aspect at several stage sizes; `creator-core` parity row updated; dev-fast passes. Lead takes captures.

## S46: Sky background

AimVal has a Skybox toggle. Upstream 1.5.0 `app/site/local/sky-background.mjs` (key `aim-sky-background-v1`, display only panorama; map lights, reflections and fog keep their own settings) with the Sky row in `app/video-settings.js:101`. Port the key, choices, default and the display only behavior 1:1, migrating the existing Skybox value once.

Acceptance: tests for the migration, persistence and that lighting inputs do not change with the choice; `video-settings` parity row updated; dev-fast passes. Lead takes captures.
