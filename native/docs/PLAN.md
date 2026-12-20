# Plan

Milestones in build order. Each has tasks small enough for one agent session, the files it owns, and a gate that must pass before the next milestone starts. An agent picks the first unchecked task, reads the docs it names, builds, runs the gate, updates `docs/HANDOFF.md` and the matching `docs/parity/parity.json` rows, and commits. Implementation research for M8, M9, M10 and F4 is in `docs/research/`; read the matching report before starting those milestones.

Rules for every task:

- Build with `cmake --preset dev` then `cmake --build --preset dev`; run `ctest --preset dev`. A task is not done until it builds and its check ran.
- Never use Ryan's real mouse or keyboard to test. Window tests run on the secondary monitor with `--no-capture`. Check `node tools/game-guard.mjs` before launching the client; if a game runs, ask Ryan first.
- Gameplay numbers go in `data/rulesets/`, never in code.
- Port upstream behavior from upstream source at the commit in `upstream.lock.json`. Cite the upstream file (and beautified line range for minified code) in a comment above each ported function: `// port: app/site/next/js/BiMsX6Xn.js (beautified 10412-10530) @f74986c`.

## M0 Toolchain and skeleton

- [x] M0.1 `CMakeLists.txt`, `CMakePresets.json` (`dev` = MSVC + Ninja + vcpkg, Debug with asserts; `release`; `linux-server` for headless libraries), `vcpkg.json` with pinned baseline. Static libraries for every module in SPEC.md with the dependency rules enforced by `target_link_libraries`. Bootstrap installs pinned CMake, Ninja and vcpkg under `.tools/`.
- [x] M0.2 `av_core`: logging (to file and debug output), asserts, QPC clock, `Rng` (seeded, splittable, PCG32), JSON (simdjson for reading big files, nlohmann for small ones), file layers (SPEC.md Content model).
- [x] M0.3 `aimval_tests` with doctest, wired into `ctest`. First tests cover the clock, reproducible random streams, layer lookup and both JSON readers.
- [x] M0.4 `tools/check.ps1`: bootstrap, configure, build, test, verify the stable upstream inventory, and check for platform headers in simulation and forbidden dashes in source and docs.

Gate: `tools/check.ps1` passes from a clean clone.

## M1 Window, input and frame loop

Read INPUT_LATENCY.md first.

- [x] M1.1 `av_platform`: Win32 window (per-monitor DPI aware v2), borderless fullscreen on a chosen monitor, windowed, message pump, `timeBeginPeriod` not used (waitable timers instead), main thread priority above normal while in a round.
- [x] M1.2 `av_input`: raw input registration, `GetRawInputBuffer` drain, 64-bit count accumulators, key edges with QPC stamps, cursor clip and hide in rounds, bindings from `data/input/default-binds.json`.
- [x] M1.3 `av_render` minimum: D3D11 device, flip-discard swapchain with tearing and frame latency waitable object, clear and present, resize, stretched 4:3 path.
- [x] M1.4 `av_latency`: NVAPI fetched by CMake at a pinned commit, Reflex modes Off, On, On + Boost, `minimumIntervalUs` cap, markers in the INPUT_LATENCY.md order, `NvAPI_D3D_GetLatency` stats; fallback limiter.
- [x] M1.5 `apps/client` frame loop from INPUT_LATENCY.md, with both pipelines (`valorant` default with a render thread trailing by `lag` frames from `data/latency.json`, and `lowest`), a frame log ring buffer and `--smoke`, `--frames N`, `--monitor N|secondary`, `--no-capture`, `--pipeline`, `--reflex`, `--latency-report` flags writing `smoke-report.json` (frame time p50, p99, p99.9, Reflex status, marker order check per thread). The client resolves data from its own executable folder (`GetModuleFileNameW`). Gameplay hooks wait for the sim and weapons milestones.
- [x] M1.6 Dev overlay (ImGui, debug builds): FPS, frame time graph, Reflex PC latency, mouse counts per frame.

Gate: unit tests for sensitivity math (INPUT_LATENCY.md Acceptance); smoke report shows correct marker order and Reflex frames on Ryan's RTX 5070; PresentMon reads Hardware: Independent Flip in fullscreen.

## M2 Content import and map rendering

Read CONTENT_FORMATS.md.

- [x] M2.1 `av_assets`: fastgltf load with meshopt decode and quantized attributes; basisu transcode to BC7 (color), BC5 (normal), BC4 (single channel); stb and libwebp for PNG and WebP; pack writer and reader keyed by source hashes.
- [x] M2.2 `apps/import`: `aimval_import --all | --map <id> | --viewmodel <id>`; reads the layers; writes `content/`.
- [x] M2.3 Static map renderer: batched draws per material, the upstream lightmap decode (`packed-exponent-alpha-v1`) ported from upstream's shader patch, lights from `lights.json`, sky and fog from the drill environment, MSAA option, render scale.
- [x] M2.4 PVS culling from `pvs.json`, plus frustum culling.
- [x] M2.5 Free camera mode and `--shot <map> <pose>` that renders a fixed pose to PNG.
- [x] M2.6 `tools/trace/` image compare: patched upstream renders the same poses; `compare-shots.mjs` reports SSIM per pose.

Gate: all 11 maps load; Ascent SSIM against upstream at 10 poses is at least 0.9; Ascent runs above 1000 FPS at 1440p on Ryan's PC with Reflex off and no cap (measured, not assumed).

## M3 Movement, collision and traces

- [x] M3.1 `tools/trace/patch-trace.cjs` and recorder (UPSTREAM_SYNC.md Traces), applied to a scratch copy of the upstream app. Record traces for: walking a route on Ascent, jumping, crouching, strafing, one drill per behavior kind.
- [x] M3.2 `av_sim` collision: build a BVH from `collision.json` `pawn` set; capsule sweep and slide; step up; ground detection; `kill` volumes.
- [x] M3.3 Movement ported from upstream (speeds, acceleration, friction, jump, crouch, walk) under `data/rulesets/upstream.json`; scheduler supports upstream's step and fixed 128 Hz with interpolation.
- [x] M3.4 `aimval_tests --trace` replays movement traces and passes within tolerance.

Gate: every movement trace passes.

## M4 Weapons, viewmodel and ADS

- [x] M4.1 Weapon data for every upstream gun in the ruleset: fire rate, magazine, reload, equip, spread, movement error, recoil pattern, damage and falloff, penetration from `surfaces.json`.
- [x] M4.2 Hitscan against bots (head, body, legs) and world (`projectile` set), decals, tracers, impacts.
- [x] M4.3 Viewmodel: skinned meshes from `aim-viewmodel`, equip, idle, walk, fire, reload clips; `fpgraph` runtime ported from `graph-runtime.mjs`; loco additive clips; viewmodel FOV and hand side.
- [x] M4.4 Scopes for Marshal, Outlaw, Operator; ADS zoom and the ADS and scope sensitivity multipliers.
- [x] M4.5 Crosshair renderer with every Valorant crosshair option upstream imports, including movement and firing error.
- [x] M4.6 Audio: miniaudio voices, per-skin fire, kill and hit sounds from `aim-audio` and `media`.

Gate: shot traces (direction, spread, hit zone, damage) pass for every gun; viewmodel image compares pass at 5 poses per gun.

## M5 Drills and bots

- [x] M5.1 Scene doc v2 loader: blocks, spawn, spawners, actors, rules; the empty arena.
- [x] M5.2 Bot body and hitboxes per `body` shape; bot animation from `aim-agents`.
- [ ] M5.3 Behaviors: respawn, shooter, cross, strafe, replay (copycat), Dot targets, triggers, jump and crouch and speed scale. Wave playback is still open and tracked by M7.3 and `bot-creator-kinds`.
- [x] M5.4 Rules and scoring: duration, scoring modes, fire mode, player death, spawner pick; enemy rank Iron to Radiant with records per rank.
- [ ] M5.5 Results: score, time, hit rate and history in SQLite are done. The shooting-error graph and the round replay recorder and viewer are still open and tracked by their parity rows.
- [x] M5.6 Flash drills (flash effect and turn-away check).

Gate: all 104 drills load and complete in a scripted headless run; drill traces pass.

## M6a Quick menus (first playable)

Ryan wants plain working menus first so he can test feel early (2026-12-02). Dear ImGui, styled only with the theme colors, no layout polish.

- [x] M6a.1 Drill list with map and type filters, favorites, enemy rank picker, play.
- [x] M6a.2 Settings: sensitivity, ADS and scope multipliers, DPI note, FOV readout, crosshair basics, keybinds, video (display mode, monitor, FPS cap, Reflex, pipeline), audio volume.
- [x] M6a.3 Pause menu and a results panel (score, time, hit rate, records per rank).
- [x] M6a.4 VALORANT settings import (sensitivity, multipliers, crosshair, keybinds) without the preview screen.

Gate: Ryan installs a build, imports his VALORANT settings, plays drills on three maps, and the latency calibration table (INPUT_LATENCY.md) is filled in. This is the first build Ryan plays.

## MD Setup, launcher and channels

Read DISTRIBUTION.md. Built alongside M6a, because the M6a gate is installed through it.

- [x] MD.1 `apps/installer_common`: WinHTTP download with resume, SHA-256, Git blob hash, manifest parsing, Ed25519 verify (Monocypher), atomic swap. Unit tests with local fixture files.
- [x] MD.2 `tools/release/publish.ps1` (`-Channel dev`, `-Promote <version>`), manifest signing key handling (private key outside the repo), VPS layout under `bambooz.dev/aimval/` with the friends-only key check.
- [x] MD.3 `AimValLauncher.exe`: Live and Dev combo box, version and notes, Play, Repair, in-place updates, rollback, self-update.
- [x] MD.4 `AimValSetup.exe`: per-user install, channel pick, access key, game and upstream content download with verification, local import with progress, shortcuts, uninstaller, `aimval://` protocol.

Gate: DISTRIBUTION.md Acceptance, run in Windows Sandbox (check game-guard first; Sandbox opens a window).

## Order after M6a (Ryan, 2026-12-02)

1. F1 PvP server and join codes, then F2 Duels with the duel bot (NETCODE_DUELS.md).
2. M6b to M10 for full 1:1 parity, alongside F4 Valorant calibration.
3. F3 VFX for upstream's 60 skins (SKINS_VFX.md).

## M6b UI 1:1

- [x] M6b.1 RmlUi on D3D11 with the theme tokens ported from `app/theme-esports.css`.
- [x] M6b.2 Lobby (drill list, favorites, filters, quick start, map cards), loading screen, pause menu, results.
- [x] M6b.3 Settings: video, audio, crosshair, keybinds, sensitivity, language; VALORANT settings import with preview, backup and undo; Sens tools.
- [x] M6b.4 Collection (skins, melee, agents) and agent picker (N in a round).
- [x] M6b.5 Translations from `base/i18n` and upstream's translation scripts.

Gate: screenshot compare of every screen against upstream (layout match by Ryan's eye, no ui-ux.md violations in AimVal-added UI).

## M7 Creator

- [ ] M7.1 2D map view with outlines and minimap, bot placement, routes, cover blocks.
- [ ] M7.2 3D and Detailed views using the game renderer.
- [ ] M7.3 Copycat recording and the Runs library; waves; Dot cards; triggers.
- [ ] M7.4 Export and import in upstream's drill format so drills move both ways.

Gate: a drill built in AimVal's Creator plays in upstream openVaim and the reverse.

## M8 Agents and abilities

Read `docs/research/04-m8-ability-architecture.md` first, then the kit report for the task: `01-m8-jett.md`, `02-m8-neon.md` or `03-m8-chamber.md`. Build the shared ability state and tick contract before any kit.

- [ ] M8.1 Jett: dash, Updraft, Blade Storm (port upstream motion data).
- [ ] M8.2 Neon kit as upstream ships it.
- [ ] M8.3 Chamber: Headhunter, Tour de Force.

Gate: ability traces pass against a captured upstream ability trace. The fixtures in `traces/` are
self-recorded drift checks until `tools/trace` captures real upstream ability state, so M8 stays open.

## M9 Services and migration

Read `docs/research/05-m9-player-data.md`, `06-m9-migration.md`, `07-m9-workshop.md` and `08-m9-updates-and-integration.md` first. Land M9.1 before M9.2; M9.3 has a stop-and-ask gate on upstream access.

- [x] M9.1 Player data: backups at start (last 10), export and import. Done: `player_data` service, `aimval_data_tool`, startup backup, SQLite snapshot, bundle validation and rollback tests.
- [x] M9.2 One-time import of upstream's `%APPDATA%\AimTrainer` (LevelDB localStorage and IndexedDB) into AimVal's data. Done for the stored data: LevelDB reader and mapping tests; IndexedDB is detected and reported, and openVaim has no IndexedDB database.
- [ ] M9.3 Community Workshop, both ways (Ryan, 2026-12-02): browse and play upstream's Workshop drills through a read-only client (first check that upstream's API accepts outside clients, and stop and ask Ryan if it does not); publish, likes and leaderboards go to AimVal's own Workshop service on the VPS with Discord sign-in. The 2026-12-04 00:01:53 UTC retest returned 200 JSON for health, catalog and scene with no CORS header and 404 for the legacy prod-api path, so the quota block is gone; the read path is still undocumented with no terms, and Ryan decides whether to use it. AimVal service and tests landed, deployment waits on a Discord application.
- [ ] M9.4 Port upstream's in-game "Updates" button as a link to the launcher's patch notes (updates themselves are the launcher's job, MD.3). Code and parser tests landed, and a second plain launch now hands off to the open window; the live launcher foreground check on the secondary monitor remains.

## M10 Parity sweep

Read `docs/research/09-m10-parity-sweep.md` first; it audits every row and lists which todos are already implemented.

- [ ] M10.1 Every `parity.json` row is `done`, `removed-upstream` or explicitly deferred by Ryan. 2026-12-03 audit: 61 rows, 36 done, 1 existing deferral (`port-flag`), 0 removed-upstream, 24 open for Ryan. The open rows are listed in HANDOFF.md with the missing slice. `node tools/parity/check.mjs --complete` stays red until Ryan decides them.
- [x] M10.2 Run a full upstream sync against the newest upstream release using UPSTREAM_SYNC.md and fix what the playbook got wrong. 2026-12-03: `main` is `f74986c` (1.4.3) and the newest tag is `v1.4.3`, so there is no newer release; the lock stays at `f74986c`. The run found and fixed stale commands, path rules, removed and unclassified path reporting, lock rollback protection and the no-op case (see HANDOFF.md).

Gate: Ryan plays a week of his normal routine in AimVal without opening openVaim.

## Tracks after M6a

- F1 PvP server and join codes: NETCODE_DUELS.md.
- F2 Duels mode with the rank-based duel bot: NETCODE_DUELS.md.
- F3 VFX for upstream's 60 skins: SKINS_VFX.md.
- F4 Valorant ruleset calibration: `data/rulesets/valorant.json` measured in the live game (Ryan's VALTRAIN spec section 10 method). Read `docs/research/10-f4-valorant-calibration.md` first; its proposed tolerances need Ryan's approval. `valorant` became the default on 2026-12-04, before the gate; `upstream` remains selectable for drills and Creator play and stays the golden trace baseline. The provisional targets still need a live VALORANT measurement.
