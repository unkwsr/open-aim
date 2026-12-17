# AimVal spec

AimVal is a native rewrite of openVaim ([unkwsr/open-aim](https://github.com/unkwsr/open-aim), MIT), the Valorant aim trainer that runs as an Electron shell around a minified three.js web game. AimVal keeps every upstream feature, reads upstream content files unchanged so one agent can pull new drills and maps in minutes, and replaces the browser input and frame path with the chain Valorant uses: raw input drained once per frame, NVIDIA Reflex, flip-model presentation.

Read with:

- [PLAN.md](PLAN.md): milestones, tasks and acceptance gates in build order
- [INPUT_LATENCY.md](INPUT_LATENCY.md): the frame loop, raw input, Reflex and sensitivity math
- [UPSTREAM_SYNC.md](UPSTREAM_SYNC.md): the one-agent upstream sync playbook
- [CONTENT_FORMATS.md](CONTENT_FORMATS.md): every upstream file format the engine reads
- [NETCODE_DUELS.md](NETCODE_DUELS.md): PvP server, join codes and Duels (future, shapes the sim now)
- [SKINS_VFX.md](SKINS_VFX.md): skins, FModel exports and VFX (future)
- [DISTRIBUTION.md](DISTRIBUTION.md): setup exe, launcher with Live and Dev channels, in-place updates, publishing
- [DECISIONS.md](DECISIONS.md): why each choice was made, open questions
- [parity/parity.json](parity/parity.json): every upstream feature, who owns it, and its status

## Lineage

Ryan named `anderpru/open-aim`. On 2026-12-02 it was a fork of `unkwsr/open-aim` with 0 commits ahead and 19 behind, so AimVal tracks `unkwsr/open-aim` `main` directly. `upstream.lock.json` pins the commit the port matches (1.4.3, `f74986c`).

## Decisions

| Topic | Choice | Short reason |
|---|---|---|
| Engine | Custom C++20 engine, no third-party game engine | Full control of the input and present path; all text source an agent can build and test headless |
| Graphics | Direct3D 11 on Windows (flip model, tearing) | Valorant ships on D3D11; NVAPI Reflex for D3D11 is the simplest Reflex path; plenty for these maps |
| Input | Win32 Raw Input, drained with `GetRawInputBuffer` once per frame | Same sampling model as Valorant (UE4) |
| Latency | NVIDIA Reflex through NVAPI (`NvAPI_D3D_SetSleepMode`, `NvAPI_D3D_Sleep`, latency markers), with a high resolution waitable timer limiter as fallback | Valorant offers Reflex On and On + Boost |
| UI | Dear ImGui menus first so feel can be tested early, then RmlUi (HTML/CSS-like documents) for the 1:1 openVaim look | Ryan's pick (2026-12-02); upstream UI is HTML/CSS, so RmlUi screens port almost line for line |
| Dev tools | Dear ImGui | Fast to write |
| Maps and models | fastgltf + meshoptimizer + Basis Universal transcoder | Upstream glb files use EXT_meshopt_compression, KHR_mesh_quantization and KHR_texture_basisu |
| Collision | Own capsule sweep against upstream `collision.json` primitives, Jolt only if needed for abilities | The movement code must match upstream math, not a physics engine's |
| Audio | miniaudio | Small, no license fee, 3D panning; Steam Audio HRTF later if wanted |
| Networking (future) | GameNetworkingSockets, authoritative 128 Hz server sharing `av_sim` | Linux build for the VPS, encryption and reliable lanes included |
| Persistence | SQLite for history and records, JSON for settings | Easy to inspect and back up |
| Build | CMake presets + vcpkg manifest, MSVC 2022 (Build Tools installed), Ninja | One command builds everything |
| Distribution | Under 2 MB setup exe that downloads during install, launcher with Live and Dev channels that updates in place ([DISTRIBUTION.md](DISTRIBUTION.md)) | Ryan's requirement (2026-12-02) |
| Tests | doctest unit tests, golden traces against an instrumented upstream build, image compares | An agent can prove parity without a human |

Rejected options and the reasoning live in [DECISIONS.md](DECISIONS.md).

## Architecture

### Modules

Each module is a CMake static library. The arrow means "may depend on".

```
apps/client  -> game, ui, render, audio, input, latency, platform, net, assets, sim, core
apps/server  -> game (headless parts), net, sim, assets (collision only), core
apps/import  -> assets, core
apps/tests   -> sim, assets, core (+ any module under test)

game     -> sim, ui, render, audio, input, net, assets, core
ui       -> render, input, core
render   -> assets, platform, core
latency  -> render (device handle), core
input    -> platform, core
audio    -> assets, core
net      -> sim, core
sim      -> core            (no Win32, no D3D, no RmlUi: it must build on Linux)
assets   -> core
platform -> core
core     -> nothing
```

`av_sim` is the gameplay heart: movement, weapons, bots, abilities, scoring and replays. Keeping it free of platform code lets the same code run in the client, the Linux server, the trace replayer and unit tests.

### Repository layout

```
AimVal/
  README.md
  CMakeLists.txt  CMakePresets.json  vcpkg.json
  upstream.lock.json          commit of unkwsr/open-aim the port matches
  engine/
    core/      log, assert, math (glm), QPC clock, file system, JSON, job system
    platform/  Win32 window, message pump, display modes, DPI, timer resolution, thread priority
    input/     raw input, key state, bindings, sensitivity math
    latency/   Reflex, fallback limiter, latency markers and stats
    render/    D3D11 device, swapchain, passes, lightmaps, viewmodel, particles, decals, debug draw
    assets/    glTF loader, meshopt decode, basisu transcode, image decode, pack cache
    audio/     miniaudio wrapper, sound banks, 3D voices
    sim/       world, collision, movement, weapons, bots, abilities, scoring, replay
    net/       transport, snapshots, prediction, rewind (future)
    ui/        RmlUi glue: D3D11 render interface, system interface, data models
  game/
    modes/     drill runner (scene doc v2), range, duels (future)
    screens/   .rml/.rcss documents and their C++ controllers
    studio/    the Creator
    services/  settings, history, backups, workshop client, VALORANT settings import
  apps/
    client/    aimval.exe
    server/    aimval_server (Linux and Windows, headless)
    import/    aimval_import (content importer CLI)
    tests/     aimval_tests
    installer_common/  download, hashes, manifests, signatures (shared by setup and launcher)
    launcher/  AimValLauncher.exe
    setup/     AimValSetup.exe
  data/        our tracked data: rulesets, default keybinds, UI theme tokens, overrides
  content/     git-ignored importer output (packs)
  tools/
    upstream/  inventory.mjs, sync.mjs, rules.mjs (working today)
    trace/     upstream trace recorder patch and trace compare (planned)
    release/   publish.ps1 for the Live and Dev channels (planned)
  docs/
```

### Threads

Ryan wants AimVal's input delay to match Valorant's exactly, not to beat it (2026-12-02). The default pipeline is therefore `valorant`: a game thread runs message pump, input and sim, and a render thread submits and presents, trailing by the number of frames calibration finds (UE4's default is one; Valorant's real value is unverified). A `lowest` pipeline runs everything on one thread for A/B tests and dev use. Both use the same frame order and Reflex markers ([INPUT_LATENCY.md](INPUT_LATENCY.md)). Worker threads only do asset streaming, audio mixing (miniaudio's own thread) and network I/O.

## Content model

AimVal never converts upstream content into a private format that must be edited by hand. It reads upstream files where they are, layered like upstream's own `app/site` over `base`:

1. `data/overrides/` (tracked AimVal fixes and additions)
2. local FModel export root, `AIMVAL_ASSETS` (skins and VFX Ryan extracts, never committed)
3. upstream clone `app/site/`
4. upstream clone `base/`

The first layer that has a path wins. `aimval_import` walks the layers, decodes glb and textures into GPU-ready packs under `content/` (BC7/BC5/BC4 textures, vertex and index blobs, collision BVH), and keys each pack by the source file hashes, so a re-run only rebuilds what changed. The client can also load the original files directly in debug builds, which is how the importer's output is checked.

Riot-derived files (maps, viewmodels, sounds, agent models) stay out of AimVal's Git history. They come from the upstream clone or the local FModel export. AimVal's repo holds source, our data, tools and docs only.

Audience (Ryan, 2026-12-02): Ryan and friends through private builds for now, maybe public later. So nothing in the engine may assume Riot files exist: every map, model and sound is reached through the layers, and a build must start and run the empty arena with no Riot layer at all. That keeps a later public build possible with original or open-licensed content, which is also upstream's stated long-term goal.

Formats are documented in [CONTENT_FORMATS.md](CONTENT_FORMATS.md).

## Simulation and rulesets

All gameplay numbers live in data, never as literals in code. A ruleset is a JSON file in `data/rulesets/`:

- `upstream.json`: values ported from openVaim's code. The golden trace tests always run with this ruleset so parity is provable.
- `valorant.json`: values calibrated against the live game (run speeds, walk and crouch speeds, spread and movement error, tagging, recoil tables). Ryan's earlier VALTRAIN spec (`xBambooz/Valorant-Refrag-Practice`, `IMPLEMENTATION_SPEC.md`) has the starting table of verified and to-calibrate values.

A ruleset may override only some keys; missing keys fall back to `upstream.json`. Players get `valorant` by default (Ryan, 2026-12-04), with `upstream` still selectable in Settings and with `--movement-ruleset upstream` for drills and Creator play. Solo and online Duels and PvP rooms always use the compiled `valorant` overlay. The F4 targets in `valorant.json` are provisional and need a live VALORANT measurement (see [research/10-f4-valorant-calibration.md](research/10-f4-valorant-calibration.md)).

Sim time:

- View rotation is applied every rendered frame, straight from the drained mouse counts. It is never tied to a fixed tick.
- Movement, firing cadence, bots and abilities step in the sim. For parity with upstream the sim first runs with upstream's step model (per-frame variable step, to be confirmed while porting). The networked build uses a fixed 128 Hz step with render interpolation, because the server runs at 128 Hz. Both step models share the same movement functions; only the scheduler differs.
- Every random draw comes from a seeded stream owned by the round (spread, bot reaction jitter, random spawns), so a recorded input stream replays to the same result.

## Features

Every upstream feature has a row in [parity/parity.json](parity/parity.json) with the upstream source that implements it, the AimVal module that owns it, the milestone, and status. `docs/parity/INVENTORY.md` is generated from the upstream tree and is the checklist the parity file is reviewed against. The headline areas:

- Drills: 104 built-in drills on 11 maps plus the empty arena; scene doc v2 (blocks, player spawn, spawners, actors and behaviors such as respawn, shooter, cross, strafe and replay, rules); enemy rank Iron to Radiant with records per rank; waves, Dot targets and copycat bots from the Creator.
- Weapons: every gun upstream ships, ADS with its animation graphs, sniper scopes, spray, movement error, kill effects, sounds, 60 viewmodels.
- Agents: Jett (dash, Updraft, Blade Storm), Neon, Chamber (Headhunter, Tour de Force).
- Creator: 2D, 3D and Detailed map views, bot placement and routes, cover building, copycat recording and the Runs library.
- Community Workshop: Discord sign-in, publish, share codes, likes and leaderboards. Ryan's pick: browse and play upstream's Workshop, publish to AimVal's own Workshop on the VPS.
- Results and history: score, time, hit rate, shooting-error graph, round replay on the map, history of every run.
- Settings: VALORANT settings import (sensitivity, ADS and scope multipliers, crosshair, keybinds), Sens tools, video (resolution, stretched 4:3, render scale, FPS cap, Potato mode, map culling), languages (English, Korean, Japanese, Chinese), backups and export.

Every feature, content or presentation change (map ambience, skins, HUD, audio, lighting, hit feedback and the like) applies to every mode at once: drills, Creator play, solo and online Duels, PvP rooms and any later mode. Skip a mode only where the change makes no sense there, and say so in the change's notes. (Ryan, 2026-12-03)

## UI

First pass (M6a): plain Dear ImGui menus with every function the lobby, settings and results need, so Ryan can test feel as early as possible. Second pass (M6b): screens become RmlUi documents ported from upstream's DOM and CSS. The esports look in `app/theme-esports.css` becomes `data/ui/theme.rcss` with named color, type and spacing tokens; screens never hardcode colors. Ryan's interface rules apply to anything AimVal adds: no eyebrow labels, no subtitles under titles, sentence case, no em or en dashes in copy. Text upstream already ships is ported as is, then fixed only where it breaks those rules.

In-round HUD (crosshair, ammo, score, wave counter, FPS meter, hit markers) is drawn by the renderer directly, not by RmlUi, so a round never pays for layout.

## Player data

AimVal keeps its own data in `%APPDATA%\AimVal` (settings JSON, history SQLite, replays, Creator drills, backups). A one-time importer reads upstream's `%APPDATA%\AimTrainer` browser storage (Chromium localStorage and IndexedDB, LevelDB on disk) so an openVaim player keeps history, records, drills and settings. Upstream data is only read, never written.

## Verification

Work is proven with checks that run headless:

- Unit tests (`aimval_tests`) for math, sensitivity, scene doc parsing, movement, spread, scoring.
- Golden traces: a patched upstream build records the input stream, frame times, camera, player state, shots, hits and bot states for a seeded round. `aimval_tests --trace <file>` replays the same inputs through `av_sim` with the `upstream` ruleset and compares within stated tolerances. This is how "1:1" is measured.
- Image compares: the client renders fixed camera poses per map (`aimval --shot <map> <pose>`); the patched upstream renders the same poses; a script reports SSIM per pose.
- Smoke run: `aimval --smoke` opens a window on the secondary monitor without capturing the mouse, runs a scripted drill for N frames and writes a JSON report (frame time percentiles, Reflex status, sim checks).
- Latency check: the latency module reports Reflex PC latency stats when the driver supports them; the trigger flash marker lets a Reflex Analyzer or LDAT measure click to photon.

Never test with Ryan's real mouse and keyboard, never launch the client while a game runs without asking (`tools/game-guard.mjs`), and keep long matrices out of quick checks.

## Future work that shapes today's code

- PvP and Duels ([NETCODE_DUELS.md](NETCODE_DUELS.md)): `av_sim` must stay deterministic given inputs and seeds, keep per-tick hitbox history, and separate "intent" (inputs) from "authority" (results) from day one.
- Skins and VFX ([SKINS_VFX.md](SKINS_VFX.md)): the renderer's material and particle systems must be data driven from the start, so a skin can add emissive layers, beams and ribbons without code.

## Risks

| Risk | Mitigation |
|---|---|
| Upstream logic lives in minified bundles whose names change every build | Pair chunks by shared strings, beautify, read the changelog first, prove with golden traces ([UPSTREAM_SYNC.md](UPSTREAM_SYNC.md)) |
| A custom engine means building a renderer, UI and tools ourselves | Each piece has a narrow, testable scope; the content is already baked (lightmaps, PVS, collision), so the renderer is mostly a decoder |
| Upstream maps and skins are extracted Riot assets | Never commit them, keep the repo private, share builds only with Ryan's friends, keep the engine runnable without them |
| Reflex only exists on NVIDIA | The fallback limiter and the same frame order run on every GPU; the UI hides Reflex when unsupported |
| Upstream's Workshop API may refuse outside clients | Reading it sits behind an interface; if it refuses, AimVal's own Workshop on the VPS still works |
