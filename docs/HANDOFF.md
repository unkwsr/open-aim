# Handoff

## Overnight integration on 2026-12-04

- Integration checkout `dev`, baseline `a7e32f9`. `123b1e4` adds the shared Escape overlay and revisioned lobby settings. Party edits validate before mutation, roster changes clear stale ready state, and a stale asynchronous launch ends its unpublished room. Both menu backends expose host settings, kick and Copy invite. The lobby polls every 500 ms.
- The combined service contract is game UDP AV12, lobby HTTP v2 and admin UDP AV3. Freeze and fight limits carry 32-bit 128 Hz tick counts with an authored-default sentinel. Deploy the matching three parts together after approval.
- Reserved Duels use a bounded reconnect deadline and reissue credentials for the same seat. Leave and host end resolve through the existing session, with an idempotent close and a results lookup grace period. Game rooms retain authoritative scene records for both seats. Clients recover missing records and retry unsuccessful SQLite writes. History and post-match share the same aggregator, and a rematch retains party settings and gets a new session ID.
- Hosts use the match overlay for pause, resume, map change and end. The shared resume countdown preserves remaining phase time. Map switches load for both seats before committing, with a visible failure message when the previous map is retained. Scene flags and skip votes identify the map generation and scene. The local flag journal retries transient website errors by stable ID. Loopback delivery to the opt-in HQ Dashboard route applied one note after a dropped acknowledgement. The live route still requires its deployment and explicit enablement.
- The client keeps the collision-aware back-and-up death view, adds normal-path capture sizing and injected look, and keeps the room code at top right. Blob shadows retain map shadow reception. Remote active-slot skins use an available local third-person pack or the stock gun. The optional KAY/O pack falls back to stock and only draws the visor projection when the actual mesh fits the calibrated topology. Master, Effects and Announcer gains are independent, and unresolved announcer events stay silent.
- The rejected Bind and Plummet visual registrations are empty. Replacement steam, sand, normal and specular passes remain open. At the Ascent standing reproduction pose, 1920x1080 PVS on and off captures matched byte for byte. Four rays through the gap hit no triangles in the source or original pack, and neighboring control rays agreed. An isolated pack with an AimVal render-only floor closed the gap beneath the brick wall at yaw 99 and 120. The floor uses a baked sample from the adjoining pavement. The remaining sky is beyond the building edge. The repaired pack was 179,282,651 bytes, 779 bytes above the original. Collision and PVS source data are unchanged.
- Release Solo Duel captures at 1920x1080 and 2560x1440 show the death camera, body, highlighted killer and combat report in two loopback Ascent rooms. Captures used the original Ascent cache and different scenes. Camera timing, paired killer views and the full map matrix remain open. See `build/validation/overnight-integration` for the captures and Ascent source diagnostics.
- Signed local Dev build `49f601b05143` passed `tools/release/test-installed-duel.ps1`. The isolated installed host and guest reached Ascent room HB82DF through Play, captured fight phase at 1920x1080 and exited with code 0. The guest frame used the original local map pack. The corrected Ascent floor was verified separately with a rebuilt pack. See `build/validation/overnight-integration/signed-duel-49f601b.log` for both reports and captures.
- The lobby, flag delivery and map-sidecar Node checks passed 31 tests. The Dev netbot simulation at 128 Hz recorded zero disconnects with 2% packet loss at 0, 40, 80 and 150 ms one-way latency. Simulated input converged 23 to 63 ticks after it stopped. Evidence is in `build/validation/overnight-integration/node-49f601b.log` and `build/validation/overnight-integration/f1-net-49f601b.json`.
- At `96f8315`, `tools/server/smoke-duel.mjs build/release` passed PvP and Solo with two scenes each, and `tools/server/smoke-lobby.mjs build/release` passed with both netbots, 60 s empty-room close and HTTP 404 after close. Evidence: `duel-bots-release-96f8315.log` and `lobby-smoke-96f8315.log` in the same folder. The Release bot folder has no fastgltf or meshoptimizer DLL, so the Duel smoke ran with the Release vcpkg `bin` folder on `PATH`. Against `build/dev` both bots time out because the Debug server needs about 32 s to load Ascent collision. Five Ascent draft scenes are skipped by spawn validation. The Debug ctests left unfinished at `49f601b` passed at `96f8315`. `aimval_trace_strafe` and `aimval_drill_traces` failed once when run in parallel and passed when rerun alone (`dev-traces-96f8315.log`).
- PvP room creation reads `data/rulesets` from the server working folder. When it is missing, the create throws past the admin handler and the lobby request waits until its 45 s timeout instead of getting an error. The lobby smoke now stages the rulesets. A typed admin error for this case is open.
- The release gate still includes the installed two-seat lobby control matrix, timing and camera evidence across modes, the 3P skin and KAY/O pose/color matrices, replacement Bind and Plummet effects, sourced round-cue mappings, and audio listening checks. Live distribution and the matching protocol rollout remain pending.

## Connecting screen and map-ready gate

- Room joins now show `loading.rml` with only "Connecting to room..." and the room map cover. The online and duel lobby UI is hidden while the room and map load.
- The client starts the map pack load beside the lobby and terrain work, reuses a loaded `StaticMap` for a rematch on the same map, and logs `Room <code> ready in <ms> ms (map <id>)`.
- The in-game draw path keeps the loading screen until the server reports a round, so a player is not revealed before every seat has acknowledged its map load. The server's existing `mapReady_ == 3` gate remains the authority.
- Loopback Ascent on the same PC: Debug client room ready 74596 ms, server collision 34674 ms (1754374 triangles). Release client room ready 9888 ms. The Release client reached Scene 11 in the captured match.
- Captures: `build/validation/connecting/connecting-copy.png` and `flow-ready.png`. The generic `capture-menus.ps1` PrintWindow returned white for this D3D screen; the inspected capture used CopyFromScreen with a nonactivating raise.
- Audio research: `docs/AUDIO_LOAD_SPAWN.md`, extracted clips in `assets-local/media/audio/match-flow/`. `Set_State_Music_Spawn_Into_Map` media 468014303 starts with the loudest transient, the likely first-spawn sci-fi noise.

## Movement calibration toggle on 2026-12-04

Owner: Sim and settings. Branch `overnight/movement`, base `88305a1`.

- `data/rulesets/valorant.json` is an overlay on `upstream.json`. `MovementRules::load_ruleset` selects `valorant` (default) or `upstream`, and rejects any other name.
- The setting is `movementRuleset` in `%APPDATA%\AimVal\settings.json`, shown as Movement rules in both settings menus (Sensitivity tab), with the CLI flag `--movement-ruleset valorant|upstream`.
- Drills and Creator play pass the selected ruleset into `DrillSession`. The only `apps/client/frame_loop.cpp` change is the two-line pass at the drill start.
- Online choice: one fixed server ruleset, the permitted fallback. `engine/net` compiles `upstream.json` plus the `valorant.json` overlay into `network_movement_rules()`. The server room simulation (`apps/server/map_cache.cpp`) and every client (`OnlineSession`) call that function, so solo Duels, online Duels and PvP rooms stay on VALORANT and cannot disagree. The host room setting was not built tonight; the local setting does not change Duel movement.
- Tests: named ruleset selection (sim_movement), setting persistence and invalid value fallback (ui_settings), drill ruleset selection (playfix), embedded network rules match the calibration and differ from upstream (net_duel), drill and Duel sessions share the calibration (mode_presentation), and the existing net, mode and movement cases.
- Slow suites were not run: the change adds a named loader and moves app selection, and does not alter `MovementRules::step`.
- Open: no capture of the two settings menus; the settings UI was built, not opened.
- Audit fixes on 2026-12-04: the game UDP protocol is `AV8` and the game server status reply names `movementRuleset` (commit `8733381`); `--movement-ruleset` is a session override that is never saved (commit `1167dc8`) and opens the menu path only when no non-menu mode is selected (commit `42caafd`); drill bots read the selected ruleset instead of raw `upstream.json` (commit `50c7189`).
- The F4 targets in `data/rulesets/valorant.json` (43 ticks to 5.4 m/s, 21 released ticks to stop, 3.06 m/s at tick 16) have no cited source. The values are simulation-fitted to those targets and stay provisional until Ryan's morning pass measures them in VALORANT. The values were not changed.
- Open: the game server status carries the ruleset id, but the lobby HTTP `health` reply still forwards only the three versions; a room setup field with the ruleset id and content hash remains open.
- Commits: `a67a752` setting, loader and drill path; `723f52d` compiled network ruleset and net tests; `e8ee00f` both settings menus, CLI flag and docs; `5e54de7` keeps the menu path when the flag is the only argument; `8733381`, `1167dc8`, `50c7189` audit fixes.


## Visual parity sections 4 and 5 checks

- Audit on `b641eab`: both pass on code. Captures and scripts are outside the repo in the run's `captures\vp-check` folder.
- Section 5: Yellow (Deuteranopia) exact mode samples RGB (255, 236, 3) over 245 outline pixels at 1920x1080, matching `#FFEC03`. HDR mode samples (247, 232, 157). Not sampled: Protanopia and both 2560x1440 captures (no opponent in view).
- Section 4: measured at 1920x1080, pitch 113, slot 93, icon 45, charge 96x20, row left 734, icon center y 1018, charge top y 1042, key center y 1066; at 2560x1440 the same layout scaled by 4/3. All match the spec table, and the key labels do not overlap the charge bar.
- Open lows: `render.yellow_outline_hdr` and `hud.ability_layout` are environment switches only; HDR on applies ACES to the whole body.

## Visual parity section 1 shadow audit

- `c197170` gates drill and Creator agent instances on a loaded agent pack. Primitive targets keep their fallback geometry and no longer cast humanoid capsule shadows.
- `761facf` caches the far cascade and reuses its projection while the eye stays within 1 m and the current cascade fits inside the cached bounds. A sun direction change, an animated alpha cutout, or a change that invalidates the cached material state forces a refresh. Light-space batch bounds avoid per-frame oriented-box tests. `--no-far-shadow-cache` restores an every-frame far cascade for A/B runs.
- Agents receive the map's sun shadow in the shared mapped draw path for drills, Creator play, Duels and PvP. The existing capsule, blob and off settings still apply. Capsules cast onto sun-facing walls and floors. The 512 px per-agent PCF depth map remains open. The analytical capsule strength, penumbra bounds and minimum sun elevation are in `data/render/agent-shadow.json` and marked provisional.
- Visibility now attenuates the lit color before emission is added. The WARP fixture matched every RGBA8 pixel by hash against the static map renderer and shader at `b641eab` for baked and unbaked packs without a sidecar. The baked fixture includes a material texture and a separate emission texture. Panners, automatic PBR and textured emission on baked materials apply to authored visual variants. The fixture also checks that capsules darken the wall, the blob leaves it unchanged, and the far cascade refreshes after a camera move.
- The Debug build and `ctest --preset dev -R "^aimval_shadow_rendering$"` passed, with 7 cases and 283 assertions. All 2560x1440 captures in `captures/vp1-fix` were opened. `ascent-on.png` and `ascent-off.png` switch both cascades and SSAO. `agent-wall.png` and `agent-wall-off.png` isolate capsule shadow on the wall and paving. `agent-wall-off.png` and `agent-map-shadow-off.png` isolate the map shadow on the agent with capsules off.

The offscreen Ascent benchmark used the RTX 5070 at 2560x1440, 1x samples, PVS on and a Debug client. It held each authored pose for a block of frames, warmed up for 80 frames and took the median across three runs of 240 frames. The baseline used `88305a1` with the same held-pose timing harness. The current command is `aimval.exe --bench ascent --hold-bench-poses --out <report.json>`. Add `--no-shadows --no-ssao` for the off run. GPU timestamps bracket the whole map draw and can include gaps from CPU submission.

| Run | GPU frame ms | CPU draw ms | Shadow passes per frame |
| --- | ---: | ---: | ---: |
| Before, shadows and SSAO on | 14.940 | 14.649 | 3 |
| Before, both off | 0.424 | 3.567 | 0 |
| After, shadows and SSAO on | 4.217 | 4.076 | 2.038 |
| After, both off | 0.450 | 4.199 | 0 |
| After, far cascade cache off | 4.209 | 4.236 | 3 |
| After, SSAO off | 3.973 | 4.211 | 2.038 |
| After, sun shadows off | 4.126 | 4.280 | 0 |

The on/off GPU frame difference fell from 14.516 ms to 3.767 ms in the Debug runs. That pair tracked CPU submission and is superseded by the Release pass timings below. The far cache removed almost one pass per frame in this run. Its GPU timing difference from the cache-off run was under 0.01 ms. The half-resolution depth prepass remains because the forward map shader needs SSAO before it shades and tone maps the opaque surfaces. Sharing depth would require moving the AO composite after the opaque draw while preserving linear lighting, emission, transparency and MSAA. Bind, 1920x1080, the 10 m cascade walk, and live checks for acne and shadow detachment remain unverified.

### Per-pass GPU cost, Release, 2560x1440

The earlier 4.217 ms and 0.450 ms numbers came from one timestamp pair per frame in a Debug client, so the pair measured CPU submission as much as GPU work. The map draw now records a timestamp pair per pass and one disjoint query per frame, through a 240-slot query ring read without blocking (`engine/render/include/av/render/map_profiler.hpp`, `engine/render/src/static_map.cpp`). The profiler is only constructed by the offscreen bench, so normal play records nothing.

Measured on 2026-12-04 with the Release preset on the RTX 5070 at 2560x1440, 1x samples, PVS on, three runs of 240 frames after 80 warmup frames. Command: `aimval.exe --bench ascent --hold-bench-poses --out <report.json>`, with `--no-shadows`, `--no-ssao` or `--no-far-shadow-cache` for the variants. Every run produced 720 of 720 samples with no skipped, disjoint or failed frames. Values are p50 / p99 ms per pass. The 4096 full-map shadow is drawn once at load, never during the measured frames, so it has no per-frame row. Cascade 2 with the far cache on redraws on 27 of 720 frames; its cell is per refresh, not per frame.

| Run | Cascade 0 | Cascade 1 | Cascade 2 | SSAO depth | SSAO AO | Main map draw | Median GPU frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Everything on | 0.047 / 0.301 | 0.112 / 0.998 | 0.109 / 0.509 (27 frames) | 0.124 / 0.570 | 0.101 / 0.105 | 0.799 / 2.682 | 1.218 |
| Shadows off | off | off | off | 0.093 / 0.669 | 0.101 / 0.106 | 0.439 / 1.560 | 0.708 |
| SSAO off | 0.047 / 0.221 | 0.111 / 0.750 | 0.108 / 0.315 (27 frames) | off | off | 0.725 / 1.826 | 0.864 |
| Shadow cascades and SSAO off | off | off | off | off | off | 0.366 / 1.280 | 0.360 |
| Far cache off | 0.047 / 0.241 | 0.112 / 0.617 | 0.160 / 0.738 | 0.126 / 0.424 | 0.101 / 0.105 | 0.791 / 1.628 | 1.328 |

Recommendation: keep `video.ssao` on by default. The half-resolution depth prepass is 0.124 ms p50, far under the 0.5 ms threshold, and the AO pass adds 0.101 ms. Keep the cascades on: the cascade depth passes cost 0.163 ms p50 per frame (0.159 ms from cascades 0 and 1 plus 0.004 ms amortized far cascade), and the whole shadow group is about 0.354 ms of median GPU frame. Keep `video.cache_far_shadow` on: cascade 2 costs 0.160 ms p50 every frame with the cache off and about 0.004 ms per frame amortized with it on. The 0.11 ms GPU frame difference is inside the 0.17 ms run-to-run spread. Shadows and SSAO together add about 0.86 ms over both off (1.218 against 0.360). That is over the 0.8 ms budget, and pairing the per-run medians gives 0.67 to 0.90 ms, so the budget is not met yet. Defaults stay on as a product choice. Per-pass p99 values come from different frames and cannot be summed; the frame span has no p99 yet. Most of the remaining shadow cost is in the main map draw (0.799 against 0.439 ms with shadows off), so the per-pixel shadow filter is the next target, not the cascade passes.

## D1 local Dev install

From the clean, committed worktree being tested, run the following command.
The check uses the secondary monitor and the pinned upstream mirror and cached
Ascent map pack prepared by the usual worktree setup and asset tools.

~~~powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/release/test-installed-duel.ps1
~~~

The local publisher signs Dev binaries with its test key and writes the site under
`build/tmp/install-test/duel-<id>`. Setup installs into two separate roots without
registering a shortcut or protocol handler. The signed test release omits content
downloads. Each install uses the local upstream and pack caches through junctions.
Warning: `build/tmp/install-test/duel-<id>` folders left by `tools/release/test-installed-duel.ps1`
contain junctions; remove them only with `cmd /c rmdir` on each junction first, never
Windows PowerShell 5.1 `Remove-Item -Recurse`.

The script starts the loopback stack with `tools/server/local-duel.ps1` and invokes
each installed launcher's `--headless --play` entry point. The host creates an
Ascent lobby. The guest lists it and joins by code. Both ready up through the
normal Duel menu actions and report after playing five seconds of a fight. The
script prints live client PIDs and executable paths for capture, then reports
the shared room code and log paths and stops the processes it started.

The commit in the signed version must match the worktree HEAD. The installer
verifies the signature, and the script checks the installed executable against
the signed hash and verifies the path and version selected by Play. Use the
two client reports under the install roots and the local stack logs for evidence.
The hosted Dev and lobby deployment checks remain on the morning list.

## Online captures

From the repository root, open `powershell -NoProfile -ExecutionPolicy Bypass`.
Build the Dev client and server with `.\tools\launch-aimval.ps1 -Preset dev -NoLaunch`.
Run the local stack and launch the built client using the same asset roots as the launcher.

```powershell
node tools/game-guard.mjs
if ($LASTEXITCODE -ne 0) { throw 'Game guard blocked the capture.' }
$stack = .\tools\server\local-duel.ps1
$env:AIMVAL_PACK_ROOT = Join-Path $PWD.Path 'assets-local/content'
$env:AIMVAL_UPSTREAM = Join-Path $PWD.Path '.upstream/open-aim'
$env:AIMVAL_ASSETS = Join-Path $PWD.Path 'assets-local'
$output = Join-Path $PWD.Path 'build/validation/solo-duel-rtt.png'
$client = Start-Process .\build\dev\apps\client\aimval.exe -PassThru -ArgumentList @(
    '--lobby', $stack.LobbyUrl, '--solo-duel', 'ascent', '--weapon', 'vandal',
    '--bot-rank', '0', '--monitor', 'secondary', '--no-capture',
    '--view-seconds', '2', '--out', ('"' + $output + '"')
)
"Client PID $($client.Id)"
```

The stack prints both service PIDs and log locations are available in `$stack.Logs`.
`--lobby` takes precedence over `AIMVAL_LOBBY_URL`. Omitting both uses the production lobby.
Solo starts with the lobby's default weapon and Iron unless you supply `--weapon` and
`--bot-rank` (0 for Iron through 8 for Radiant). With `--out`, the client is muted and
opens without taking focus, like the window in `tools\weapon-switch-capture.ps1`.
The delay starts once a round has a Network RTT sample. A cold Dev map can take over
a minute to load. If the client exits early, check `client-error.txt` beside the executable
and the logs in `$stack.Logs`. After the PNG appears, stop the three exact PIDs from this run.

```powershell
Stop-Process -Id $client.Id,$stack.LobbyPid,$stack.ServerPid
```

Verified on 2026-12-04 with the Dev client and server on loopback. The cold Ascent collision load
took 36.6 seconds, so loopback room creation uses the lobby's longer wait. The 1920 x 1080
secondary-monitor capture showed Round 1 with `Client FPS: 223` above `Network RTT: 8 ms`.

## Overnight run on 2026-12-03

Baseline at `5b16bb3`: dev build passed, `tools\check.ps1 -Fast` passed 14 of 14. Run prompt: no Dev publish and no lobby deploy, so every deploy step is on the morning list.

### Local skin pack import

- Landed the design in `docs/DISTRIBUTION.md` ("Local skin packs"), `apps/import/skin_plan.hpp` and `skin_plan.cpp` (`plan_registry_skins`), `aimval_import --skins` (with `--defer-for-valorant` and automatic inclusion in `--all`), and unit tests in `apps/tests/assets_pack_tests.cpp` and `apps/tests/installer_tests.cpp` covering the import plan, V1 coexistence deferral, and `CollectionCatalog` unlock.
- The no-hosting decision must name where the AES key and `.usmap` come from before the C++ port starts. Neither is present in any local Riot file, so the extractor cannot discover them from the install alone. The coexistence guard only scans `apps`, `engine`, `game` and `services`; the port must live under `apps/` or the guard must add `tools/skins`.
- Remaining for full clean-machine end-to-end skin extraction on installs:
  1. Discover the player's VALORANT `Paks` directory from Riot Client metadata (`%PROGRAMDATA%\Riot Games\Metadata\valorant.live\valorant.live.product_settings.yaml`) and resolve UE version, AES key, and `.usmap` in `Extract.csproj` without FModel's `AppSettings.json`.
  2. Port the `tools/skins/import-demonstone-vandal.cjs` transform to C++ inside `aimval_import` (or a self-contained helper) and decide how the CUE4Parse extractor is packaged or invoked on machines without Node.js or a `.NET 10` SDK.
  3. Wire `aimval_import --skins --defer-for-valorant` into `apps/installer_common/distribution.cpp` (or an explicit launcher action) and store locally built skin packs in a commit-independent layer if they should survive `upstreamCommit` updates.

### D9 first audio slice

- Master and Effects settings apply before ambience and during playback. Drills, Creator play, Duels and PvP use the same cue bank and local playback path. Online opponents use positioned D7 shot and Foley events. The room emits running footsteps from movement input and suppresses them during walk and crouch. Drill and Creator shooter actors use their sim pose and weapon state.
- `data/audio/duel-cues.json` marks the ranges, elevation pitch, occlusion gain and stock handling clips provisional. Compare occlusion with `spatial.occlusion_enabled`. Enemy equip defaults to silent and can be enabled with `spatial.enemy_equip_enabled`. Compare the stock equip and reload fallback with `fallback.stock_actions_enabled`.
- Freeze ticks, fight start, scene win and scene loss are routed. The bank had no official clips for these cues. Add the matching Team Deathmatch or Glitch files in step 21 and fill `round_clips`. Step 21 also owns Wwise range measurements, third-person directional gunfire variants and announcer lines.
- The build and the two audio ctests plus the mode presentation ctest passed. Both no-device Duel clients passed the D9 UDP loopback check. Set `AIMVAL_AUDIO_TRACE=1` and run `aimval_tests.exe --test-case=D9*` to append cue positions, listener positions and playback results to `build/validation/d9-loopback-audio.log`. The standalone netbot has no cue mixer. The loopback test used two actual online client sessions.
- Morning listening pass: move Master and Effects while a sound plays. Compare enemy equip with `spatial.enemy_equip_enabled` on and off. Check the 55 m suppressed range and the nearest audible reload at 15 m. Compare drill and Creator play gunfire with `spatial.drill_gunfire_linear_falloff` off (default, legacy curve) and on (90 m or 55 m cutoff). Listen to the new drill bot foley while it runs, walks, crouches, jumps, lands and reloads. Compare side and floor height on a real map and occlusion on and off behind a wall. Above or below is a pitch shift. True elevation remains open. Confirm skin fire and stock handling fallback. After adding official clips, check countdown, fight, win and loss timing and each side's result. Announcer selection and fit remain step 21.

### D2 Website scenes reach the game server live

- Commit `5d7acd4`. Game UDP protocol bumped to `AV5`, admin protocol bumped to `AV2`.
- `MapCache` (`apps/server/map_cache.cpp`) now uses `If-None-Match` / `ETag` (`data/duels/<map>.etag`) with HTTP 304 handling, fetches at session start (`MapCache::create`) and on save notification (`Kind::refreshScenes`), keeps `data/duels/<map>.cache.json` as the disk fallback (`net::load_duel_scene_lists`), and slows the background fallback poll from 5 s to 60 s.
- Random spawn sampling inside `[low, high]` with 32 validated retries (`engine/net/src/duels.cpp`), keeping `checkedSpawns` as fallback. Running `validate_duel_list` against all 143 draft scenes in `data/duels/*.draft.json` passed 99 / 143 (44 failed `Spawn fails collision or kill-volume validation`: `check_spawns` in `engine/net/src/duel_setup.cpp` requires all 27 lattice points of each spawn box to be grounded, clear of walls, and outside kill volumes; runtime skips and logs rejected scenes by ID).
- `aimval_netbot` (`apps/netbot/main.cpp`) now acknowledges any non-empty `duel->loadingMap` both before and after join.
- Website save notification contract: on scene save, the website backend must call `refreshDuelScenes({ host, port, secret, map })` from `tools/server/rooms.mjs` (admin protocol `AV2`, request kind `18`, payload `<len><map>`, authenticated with the shared lobby/server env secret `AIMVAL_LOBBY_SECRET`) against the game server's admin UDP port (default `7001`, override `AIMVAL_ADMIN_PORT`). The website's `aimvalFormat` change (stop forcing `rifle-heavy`) also stays in the website repo.
- Not verified tonight (morning check): live website save against a running server and two-client captures from each side. Morning steps:
  1. Deploy the updated `aimval_server` (without `--dev-duel-drafts`) and `services/lobby` (`AV5`/`AV2`), verify the website feed includes unapproved scenes, and ensure the website save handler calls `refreshDuelScenes({ host, port, secret, map })` on save (port `7001` by default, or `AIMVAL_ADMIN_PORT`, with `AIMVAL_LOBBY_SECRET`).
  2. Start a two-client Duel on a map (for example `ascent`) and note the current scene ID and spawn.
  3. Move that scene's spawn area on the website and save.
  4. With a shuffled deck, the edited scene can be up to a full cycle away (not necessarily the very next draw); play until that scene ID comes up again, and capture both clients showing both players spawning at the moved position.

### D3 Scene deck, sides and session length

- Widened `DuelState::score` from 16 to 32 bits (`duel_state.hpp`), added `sceneLimit` (50, 100, 200, or 0 for Unlimited; default Unlimited), removed `targetScore` from `DuelRules` and `data/rulesets/duels.json`, and updated `OnlineSession::status()` (`apps/client/online_session.cpp`) to display `Scene 37 / 100 | W - L` (or `Scene 37 | W - L`).
- Added `scenes` (`0`, `50`, `100`, `200`) to `services/lobby/lobby.mjs`, `tools/server/rooms.mjs`, and `MapCache::create` (`duels-<weapon>-<scenes>`).
- Fixed audit findings: pausing during `death` shifts `deathTick` alongside `nextFreeze` to preserve the 256-tick gap (`duels.cpp`); solo rooms commit a skip on seat 0's vote (`DuelRoom::set_solo`); `Rooms::step` keeps a room open past `emptyRoomTimeout` (60 s) up to `duelLoadTimeout` (90 s) while a joined client is in `DuelPhase::loading`.
- Checks: `aimval_tests.exe -tc="*Duel*,*UDP*,*lobby*,*server*,*OnlineSession*,*mode_presentation*"` passed 42 of 42 (196,922 assertions), including 300-draw 14-scene deck/sides/single-scene/mid-cycle-edit, disk fallback, invalid scene skip by ID, 32-bit score snapshot roundtrip, death pause 256-tick gap, solo skip, and >60 s loading room retention. `node --test services/lobby/test/lobby.test.js` passed 10 of 10.
- Audit: round 1 failed on cold-start error propagation (`"No playable scenes on this map"`), an ETag nit when `cache.json` is deleted while `.etag` remains, and three deck/edit test assertions. Fixed in `1326ab2` (`NoPlayableScenes` -> `Kind::roomError` -> `NO_PLAYABLE_SCENES` -> HTTP 503 `"No playable scenes on this map"`, ETag gated on both `cache` and `.etag` existing, final 6-draw membership, moved-scene coordinates, and empty-revision retention; 44/44 C++ tests and 11/11 lobby tests pass). Round 2 audit: pass.

### D4 KAY/O colors on both models (step 9)

- Step 9 applies the 8 Glitched (`Vulcan`) team tints from `Factions_Vulcan_VisualDataSet` (`data/render/kayo-tints.json`) and the 4 Enemy Highlight options from `SDA_Int_ColorBlindMode` / `TeamColorCollection` to the existing 3P `content/agents/kayo.pack` model and the existing 1P viewmodel arms through shader constants.
- Step 22 work: extract KAY/O 1P arms (`ShooterGame/Content/Characters/Grenadier/S0/1P/Models/FP_Grenadier_S0_Skelmesh` with `FP_Grenadier_S0_Vulcan_T{1..8}_P{1,2}_MI` materials and `FP_Grenadier_S0_Team_Mask`), retarget weapon viewmodel arm animations onto the KAY/O 1P skeleton, and capture all 8 team colors on both 1P arms and 3P model under all 4 Enemy Highlight options plus two-client installed checks.
- Audit: round 1 failed on unguarded `<img>` in the Duel lobby preview, missing `armTint` in `ps_emissive`, and uninitialized `duel_own_color` / ImGui picker parity (`03565f5`). Round 2 passed the preview fallback and `ps_emissive`, and caught a member init-order bug on `duel_own_color` (`menus.cpp:156`), fixed in the constructor body. Passed by lead after verifying the build and 36/36 touched C++ tests plus 12/12 lobby tests.

### D5 Opponent rendering and third-person animation (step 10)

- Snapshot state: `av::net::RemoteView` (`engine/net/include/av/net/client.hpp`, `engine/net/src/client.cpp`) now interpolates `velocity`, wrap-aware `yaw`, `pitch`, `grounded`, and `weapon.ads` (and forwards `weapon.zoom`, `weapon.reload`, `weapon.equip`). `apps/client/frame_loop.cpp` passes these into `av::agents::Instance` for online opponents.
- Gait and aim offset: `advance_gait` (`engine/render/agents/agent_data.cpp`) drives `stand`, `walk*`, `run*`, `crouch`, `crouchWalk*`, `jump`, `crouchJump`, `fall`, `crouchFall`, and `land` (with `:vandal` and `:vandal:ads` variants in `rig.pack`) from snapshot horizontal velocity, vertical velocity, grounded, crouch, and ADS/scope state. `Rig::pose` fixes crouch-air blending for `jump`/`fall`, and `Rig::apply_pitch` tilts `Spine2`..`Head` (and `R_WeaponPoint` with the 3P gun) before `align_head` while keeping feet stationary. Drills continue using position deltas when `has_velocity` is false.
- A/B switches on `av::agents::Instance`: `snapshot_gait` (default `true`, `false` uses legacy position-delta gait) and `aim_pitch_enabled` (default `true`).
- 3P weapon audit and fallback: all 10 Duel loadout weapons in `data/rulesets/duels.json` (`classic`, `ghost`, `sheriff`, `stinger`, `spectre`, `bulldog`, `guardian`, `vandal`, `phantom`, `operator`) have `weapon-<id>.pack` in `content/agents/` and decode cleanly. Missing 3P weapon packs: `melee` (no `weapon-melee.pack`) and per-skin 3P weapon meshes (step 22). `resolve_weapon_pack` (`engine/render/agents/agent_data.cpp`) falls back from skin ID or `melee` to `stock_weapon` / inferred base weapon / `vandal` / `classic` so online opponents always hold a visible 3P weapon.
- Step 22 feasibility check (CUE4Parse against installed paks, `node tools/game-guard.mjs` clear):
  - `TP_Grenadier_S0_Skelmesh.psk` (`ShooterGame/Content/Characters/Grenadier/S0/3P/Models/TP_Grenadier_S0_Skelmesh.uasset`) has 130 bones, matching all core `rig.pack` (117-bone) humanoid and weapon bones by name (`Skeleton`, `Root`, `Splitter`, `Spine1`..`Spine4`, `Neck`, `Head`, `Collar`, `L_Clavicle`..`L_Hand`, `L_WeaponPoint`, `R_Clavicle`..`R_Hand`, `R_WeaponPoint`, `Pelvis`, `L_Hip`..`L_Toe`, `R_Hip`..`R_Toe`, `MasterWeaponAim`, `MasterWeapon`), plus Grenadier piston/plate bones.
  - Because `TP_Grenadier_S0_Skelmesh` has 130 bones and `agent_data.hpp` sets `max_bones = 128`, step 22 must either raise `max_bones` (e.g. to 160) or retarget onto `rig.pack`'s 117 bones.
  - Shared 3P jump and AK reload sequences (`Characters/_Core/3P/Anims/TP_Core_Jump_LB.uasset`, `Equippables/Guns/Rifles/AK/S0/3P/Anims/TP_Core_AK_S0_Reload_UB.uasset`) target `Skeleton'Core_Skeleton'`. `Extract.exe export ... actorx` on those `UAnimSequence` assets alone exited 0 without writing `.psa` files, so step 22 should export with `Core_Skeleton` / `ueanim` or check ActorX animation export wiring.
- Open for later steps: per-weapon-class clips, 3P reload/equip/fire/flinch/death clips, and 3P skin meshes wait for step 22; 3P muzzle flash/shell ejection and online slot switching wait for D7; scripted netbot capture strips wait for the test worker / step 22.
- Audit: pass (`948d415`, 42/42 touched tests, 152,618 assertions). Four non-blocking low notes logged for later steps (round-change pose snap on `born` change, decoupling `aim_pitch_enabled` from `snapshot_gait`, direct `Client::remote_view` interpolation unit test in D6, and `melee` clip/weapon parity in D7).

### D6 Opponent sync, buffering, sight checks, minimap (step 11)

- Commits `1158f40`, `af3efbc`, `e1b05b6`, `724cdd5`, audit fixes `02a8c7f` (merged at `2280b33`). UDP protocol bumped to `AV6`.
- Server always sends opponent after first spawn; client keeps a 32-snapshot ring with `Network buffering` (Minimum 1, Moderate 2, Maximum 4 ticks) and 50 ms max extrapolation cap; `HitboxHistory::sample` logs explicit rewind rejections and flushes on scene/map change; own corrections default to `CorrectionMode::snap` (`blend` behind A/B switch).
- Shared `duel_can_see` + `SightTracker` (head/chest/feet, cone, range, glass, linger) drives `DuelBot`, server `firstSight_`, standalone `aimval_bot`, and client minimap enemy visibility. Server picks one-shot per-seat/scene `enemyPulse` offset.
- Audit: round 1 failed on `AV5` refs in `smoke-lobby.mjs`/`lobby.test.js`/`rooms.md`, `remote_view` `elapsedTicks` timing bug, missing wide/jiggle peek test at 0/40/80/150 ms 2% loss, standalone `aimval_bot` wall occlusion, vacuous staged-map load-failure test, and ImGui/MODES `Network buffering` parity. All six fixed in `02a8c7f` (58/58 touched C++ tests, 12/12 lobby tests, `aimval_netbot --simulate` pass with max peek jump `0.042 m`). Round 2 audit: pass.

### D7 Combat events and feedback (step 12)

- Audit round 1 fixes lobby validation for all three random-tier loadouts, clears pending slot requests when confirmed or on local death and PvP respawn, and honors the last slot key pressed before an input tick.
- Server shot events keep wallbang tracers pointed at the player impact and send wall contacts as decal-only events. This applies to online and solo Duels and PvP rooms. Drills and Creator play already use the same tracer endpoint through the local shot resolver.
- Focused tests cover lobby validation, slot commands with PvP snapshots, and wallbang tracer, hit, and decal events. Two-client captures of tracers, decals, both armor values, and the headshot banner remain the live acceptance check.

### D1b Own skin in Duels

- Cause: there is no Duels-only cause, and the report "my skin shows default in Duels" came from the install packaging gap (`tools/release/publish.mjs` only packages upstream `inventory.json` viewmodels into release `content`, while `game/screens/collection_catalog.cpp` previously listed `data/skins/registry.json` entries such as `prelude-chaos-vandal-*` without checking for a local `.pack`, so an installed build let players equip `prelude-chaos-vandal-blue` and fell back to `default-vandal.pack`). Evidence: running `--solo-duel ascent --weapon vandal` without `--no-capture` (so `apps/client/main.cpp` loads `settings_file` and `settings.ui.json`) against a temp copy of the profile with `"vandal": "prelude-chaos-vandal-blue"` and `AIMVAL_PACK_ROOT` set to `assets-local/content` shows Prelude to Chaos Vandal (Blue chroma) in first person on both the pre-fix parent `ceffe7a` (`pre-fix-solo-duel.png`) and the fixed branch (`post-fix-solo-duel.png`, which also shows HUD health). Earlier "default in Duels" captures used `--solo-duel` with `--no-capture` or `--out`, which skips `settings_file` in `apps/client/main.cpp` and loads empty `UiPreferences`.
- Fix: `apps/client/frame_loop.cpp` shares `preload_slot_viewmodels` between drills and online sessions with per-slot fallback to the default viewmodel in normal runs (rethrowing when `options.play_test` or `--viewmodel` is set) and records per-slot `slot_skins` and `slot_status` (`skin`, `fallback`, `error`) in the report JSON; restores `UiPreferences{}` fallback when `<out>.ui.json` is absent in play tests; `engine/render/viewmodel/viewmodel.cpp` treats `null` material map entries and `null` `iridescence.mode` as absent; `game/screens/collection_catalog.cpp` hides registry skins whose own `.pack` is missing (matching `select_drill_skin`, which does not fall back to `family`); `apps/client/online_session.cpp` sets HUD `health` from the local player snapshot; and `engine/sim/src/drill_history.cpp` documents legacy skipped row normalization.
- Checks: `aimval_tests.exe` passed for `*null materialMaps*` (1/1, 2 assertions), `*Collection catalog*` (2/2, 17 assertions), `*mode_presentation*,*OnlineSession*` (2/2, 34,344 assertions), and `*Duel history*` (2/2, 26 assertions). Drill switch-test capture on `overnight/d1b-fix` with `prelude-chaos-vandal-blue`, `smite-ghost` and `kuronami` in `<out>.ui.json` produced `drill-switch-report.json` proving `slot_skins` `["prelude-chaos-vandal-blue", "classic", "kuronami"]` (all `fallback: false`, `error: ""`) and captures `drill-primary.png` (Prelude to Chaos Vandal Blue), `drill-secondary.png` (Classic), and `drill-melee.png` (Kuronami). `smite-ghost` did not load in slot 1 because `data/rulesets/player-loadout.json` sets `"secondaryWeapon": "classic"`, even though `content/viewmodels/smite-ghost.pack` exists.
- Installed build: a signed local install of `4a06dd5` (`tools/release/test-installed-duel.ps1`) played a two-client Duel with `kuronami-vandal-black-red` equipped; the host report names that pack from the install's own content with no fallback, and the capture shows the Kuronami Vandal in the Black chroma in round 1.
- Open (cannot be done tonight): Prelude in an installed build needs its pack shipped (packaging decision on Ryan's morning list); Duel secondary and melee need slot switching online (D7); skin sounds and chroma VFX on the installed build need a live look and listen (morning audio pass). The installed Kuronami Vandal looks flat red with little shading; compare with the game.
- Audit: three rounds failed (Kuronami null maps crash, unproven cause, hidden load errors, a cleared drill fallback status, no installed capture). Round 3's two required items are done: the cleared status fix in `4a06dd5` and the installed capture above. Passed by the lead on that evidence.

### P1 All-modes parity

- Shared presentation for drills, solo Duels and online Duels, the modes matrix in [MODES.md](MODES.md) and its check; audit fixes in `4c20ab4`. Audit: pass after fixes.
- Open: live drill versus solo Duel HUD and audio captures were not taken; they go to a later test pass.

### D1 local part

- Commit `0bb79fd`. Client and server versions are checked on join; `tools/release/test-installed-duel.ps1` installs a signed local build and plays a two-client Duel through a local lobby.
- Checks on `0bb79fd`: build passed, fast 19 of 19, slow 10 of 10, lobby 10 of 10, installer tests pass. Local install run: signed manifest and installed `aimval.exe` hash match HEAD; both clients reached round 1.
- Open: 2 of 5 cold runs timed out one client because the room closes at 60 s while a cold second map load can take longer; queued in D2 and D3. The guest never shows both seats ready because its ready response already starts the session.
- Morning: deploy the game server, then the lobby, then publish Dev.

### Test stand-in processes

- Commit `36f74c4`. Tests that need a watched process now use `aimval-coexistence-stand-in.exe` and `aimval-installer-test-client.exe` through test-only overrides (`AIMVAL_TEST_WATCH_OVERRIDES`, `AIMVAL_COEXISTENCE_WATCH`, `AIMVAL_CLIENT_WATCH`). No test starts a process named like VALORANT. The installer tests no longer fail while another `aimval.exe` runs.

### M1 Duels panel

- Main menu Duels panel with lobby list, history and leaderboard; audit fixes in `7ad5ad5`, merged in `224226f`. Audit: pass after fixes. Build check and captures are in progress.

### A1 Protocol versions

- Commit `e349fe8`, merged in `557ff85`. Lobby `health` returns `lobbyApiVersion 1`, `gameUdpVersion AV2`, `adminProtocolVersion AV1`. The client checks before map download, token request and party ops, and shows "Update AimVal to join" on a missing or mismatched version.
- Checks on `557ff85`: build passed, fast 14 of 14, slow 10 of 10, lobby node tests 6 of 6, local `health` returned the JSON above.
- Audit: pass. Open: the client HTTP layer (404 and 503 paths, poll and leave skip) has no unit test; D1's local install check covers it. `health` probes the public address, so hairpin NAT on the host would fail every join; check at deploy.
- Morning: deploy the game server first, then the lobby, then publish Dev. A client from this main is refused by the current live lobby.

### M2 Network RTT

- Commit `fb6e19e`. `Network RTT: N ms` under Client FPS in online sessions, optional `Packet loss`, Settings Video Stats (RTT on, loss off), hidden in drills and Creator play.
- Checks: fast 14 of 14 at `fb6e19e`, slow 10 of 10 at `557ff85`. Captures: solo Duel at 8 ms (`solo-duel-rtt.png`) and a drill with no RTT line, copied out of the run's capture folder.
- Audit: pass. Open: the Creator duel preview takes the online branch and shows RTT; P1 adds the Network RTT and Packet loss rows to `docs/MODES.md`; a D14 reconnect that reuses a `Client` must reset the RTT ring and loss baseline.

### A2 Session lifecycle

- Commit `1c8b546`, merged in `7b9e688`; follow-ups `1cfa356`. Seats are lobby tickets and survive a reconnect from a new endpoint for 60 s; the lobby renews from the game server `status` (active, map generation, per seat wins, losses, draws) instead of the 180 s lease; rooms where only one seat ever connects close after 60 s; a leave after close returns that seat's summary.
- Checks on `7b9e688`: build passed, fast 15 of 15, slow 10 of 10, lobby 8 of 8. Captures: a solo Duel in progress; after killing and relaunching the client, the server kept the session active, but the relaunched client still showed "Connecting to room..." at 12 s (a cold Ascent load took 36 s earlier, so this is not proven a hang).
- Audit: pass. Client rejoin and "Waiting for" are D14; a reconnect is refused until the old session times out (up to 5 s), so the D14 client must retry.

### A3 Event wire format

- Commit `668ed6c`; follow-ups `ea6338c`. AV3, then AV4 with A4. Stance and weapon in snapshot deltas; shot, hit, kill, phase, pause, vote and flag events with IDs, acks, bounded resend, dedupe, 32 tick expiry for shot and Foley, full state resume. Event packing is byte aware with carry-over; worst case leaves 32 bytes of headroom.
- Checks on `7977e6e`: fast 18 of 18, slow 10 of 10, lobby 8 of 8, netbot simulator at 0, 40, 80 and 150 ms one way with 2 percent loss. Live capture skipped because VALORANT was running; it moved to the A4 pass.
- Audit: pass.

### V1 VALORANT coexistence

- Commits `997b1a2`, `8819ef9`, `8224968`, `531ff0c` (redesign of the update wait; states in [DISTRIBUTION.md](DISTRIBUTION.md)). Three audit rounds failed on the launcher wait before the redesign passed.
- Checks: fast 18 of 18 and slow 10 of 10 on `749408c`; fast 18 of 18 on `cebb41d`; background cap 30 FPS unfocused, p50 33.7 ms, p99 33.9 ms; launcher idle with Play enabled and the waiting line with Update now against a stand-in process.
- Open (minor): a content-only update holds the files lock for the whole import, so Play waits although the doc says it stays available; a join or auto Play queued during the VALORANT wait now waits for it to close or Update now (documented); the guard does not match `std::basic_fstream` opened for writing; a Play click in the short gap before `shared_import` is set shows the import message as an error.
- Morning: the real VALORANT side by side check from the morning list.

### A4 Duel scene state

- Game UDP is AV4. The server owns scene phases, map acknowledgments and skipped
  results. Same-map elimination goes to the next freeze after 256 unpaused ticks.
  A staged map changes the session generation after both seats acknowledge.
- The scene feed format and authenticated refresh helper are in
  [Lobby room API](../tools/server/rooms.md#duel-scene-feed). The website must
  expose that feed and call the helper on save. The live server's current
  draft-only configuration predates this feed. The worker did not deploy it
  or verify a live website edit, two-client map capture or death fade.

### Capture harness

- Commit `437a725`: `--lobby`, `--solo-duel`, `--weapon`, `--bot-rank` and `tools\server\local-duel.ps1` (section above).
- Seen in its capture, not investigated: ragged black edges on the wall left of the Ascent spawn.

### Visual parity section 3

- Video saves KAY/O arms in Duels at `viewmodel.kayo_arms`. `--kayo-arms` and `--no-kayo-arms` override the saved choice for that launch. The existing online session passes the choice to the viewmodel. Drills and Creator have no Duel team tint and keep their regular arms.
- The first enabled Duel draw loads the arms pack. Viewmodels on the same device and pack path reuse the rig, mesh and textures. Each weapon maps its own animation rig.
- The T2 P1 material export sets Emissive Brightness to 20.0. The importer uses 20.0. On the direct viewmodel pass, the shader fits masked emission into display range by dividing RGB by one plus its peak channel before applying the mask. The HDR emissive pass retains the exported gain.
- Front and top renders of UV0 through UV7 are in `captures/vp3-fix/mask-uv-front.png` and `mask-uv-top.png` in the overnight capture folder. UV1 through UV7 in the extracted GLB are all (0, 0), so each samples a single texel. On UV0, RGB labels group the shell surfaces and inverse alpha isolates the emissive insets at the forearms and knuckles. Inverse alpha above 0.5 covered 6.33% of the front view and 6.55% of the top view. The pack keeps inverse alpha on UV0.
- The default Vandal and KAY/O bind offsets agree to within 0.0002 cm across all 104 shared bones. The idle clip moves the left clavicle 32.8 cm from bind. Dropping that translation lifts the arm across the screen, as shown in `solo-duel-idle-rotation-only.png`. Retargeting preserves clip translation deltas where the bind offsets agree within 0.001 cm. Other matched bones keep the target bind translation and scale, and the 24 added hardware bones stay at their local bind transforms.
- The solo Duel PNG harness supports `--state idle`, `--state fire` and `--state reload`. Fire and reload hold the corresponding weapon poses for capture without sending gameplay inputs.
- Inspected the 1920 x 1080 Ascent solo Duel idle, firing, reload and switch-off PNGs in `captures/vp3-fix/`. The purple panels remain localized, the visible arms show no stretching, and the off capture shows the stock arms. The full eight-color 2560 x 1440 matrix and a mask-off PNG remain open.
- The Dev build and the three focused settings, retarget and GPU cache tests passed, with 41 assertions including manifest checks against the regenerated local pack. The test used a worktree-local output from `tools/agents/import-kayo-arms.cjs` and `aimval_import --viewmodel kayo-player-arms`. Regenerate the shared pack during integration to pick up the new gain.

### VP section 6 map visuals

- Optional `aim-maps/<map>.visual.json` files add material variants and effects to the existing map pack. The original material stays available for comparisons. Map visuals run in the common static map draw, including drills, Creator, Duels and PvP.
- For authored channels, use the GLB material's exact name. Supply tangent-space normals in glTF convention, MRA images with roughness in green and metallic in blue, and sRGB emissive images. `panner` accepts `baseColor`, `normal`, `mra` and `emissive`, in UV units per second. Place each referenced image beside the sidecar in the content layer.
- A `vfx` entry uses `kind: "card"` or `kind: "particle"`, a world-space `position` and `size` in metres, `color` as linear RGBA, and one or two `layers` with `texture`, `scale` and `speed`. Masks use red times alpha. `depthFade` is in metres. Particles reference a unique uninstanced GLB `mesh` and accept `rate`, `lifetime`, `velocity`, `displacement` and `frequency`. `node tools/map/build-map-sidecar.cjs <map>.visual.json <part.json> ...` combines authored sidecar parts.
- Applied in `88305a1`: `apps/client/frame_loop.cpp` copies the Map effects settings into `video` next to `video.ssao`:

  ```cpp
  video.map_vfx &= menus->settings().map_vfx; video.map_vfx_density = menus->settings().map_vfx_density;
  ```

- The official Bind sand, vent steam and Plummet crate assets were outside the implementation scope available to this worker. The tests use an original fixture. Those map captures, material and motion comparisons, and pack growth measurements require authorized or original map content.

### D8 combat report screen (step 26)

- Extracted the VALORANT combat report widget layout and textures from the paks (`CombatReportHUDElement_Desktop`, `CombatReportWidget_Desktop`, `KilledBy_Desktop`, `ParticipantCombatInteractionWidget_Desktop`) into `data/ui/combat_report.json` and `assets-local/ui/hud/combat_report/` (reproducible via `tools/skins/extract-combat-report.ps1`).
- Implemented the RmlUi panel (`game/screens/documents/combat_report.rml`, `Screen::combat_report`, `PlayerScreens::update_combat_report()`) driven by `CombatReport` and `CombatParticipantReport` (`game/screens/combat_report.hpp`), plus `--menu-screen combat-report` fixture capture support in `apps/client/main.cpp`.
- Verified: `combat_report_fixture` and `combat_report_layout_matches_export` ctests pass, and `build/validation/combat-report-2560x1440.png` renders the fixture at 2560x1440 on the secondary monitor.
- Audit: pass on round 3 (`1360650`) after two failed rounds. Colors and sizes cannot be traced to a raw widget export because none is saved. Shipped installs have no Riot-derived textures, so the panel shows text only there.

### D8 death presentation and combat data (step 14)

- Commits `d889d4b`, `e9f329f`, `41eca2c`, `1baa4fc`, `5489baf`. The victim camera settles on the killer's eye line, and the fade holds through a timeout or skip load and lifts at the next freeze.
- Drills and Creator play use sim hits and the lethal shooter on end-round death. Solo and online Duels use confirmed hits for hit zones, authoritative scene totals for damage and the kill event for killer HP, armor and weapon. PvP uses confirmed hits from the current life and retains the corpse for 256 ticks before respawn. The Duel lobby supplies the opponent name when present. Legacy rooms without a name use Opponent. Per-zone counts rely on the existing event history and can be incomplete after reconnect or event retirement.
- The victim camera drops and rolls while the weapon lowers. The killer stays highlighted. The third-person death falls back to a fall under the scene fade while matching clips are pending. The Duel client uses the server's death and freeze ticks. The final scene reaches completion after the death and result phases, and timeouts display Time.
- The report icon uses its intrinsic aspect at 28 px high. The paper doll parameters live in `data/ui/combat_report.json`, and the layout test checks later declarations.
- Checks: `cmake --preset dev` and `cmake --build --preset dev` passed. Focused `aimval_tests.exe -tc="*D8*,*combat_report*,*Scene AA*,*lethal hits*"` passed 9 of 9 cases (1,429 assertions). `aimval_tests.exe -tc=mode_presentation` passed 1 of 1 case (35,452 assertions). `ctest --preset dev-fast` passed 19 of 19 tests (142.70 s).
- Open: live captures belong to the overnight test worker under the run rules. After `node tools/game-guard.mjs` before each launch, pass `--death-shot <png> --view-seconds <seconds>` to the dev client. Use `--solo-duel ascent --bot-rank 8` or a `--duel-preview <setup.json>` with early line of sight. Use 0.15, 0.8 and 1.6 seconds for the drop, report and fade. For the drill report, use `--play-test ascent-a-main-attack-pre-aim-hard.json --out <report.json>` with the death capture flag. Save the images under `captures/d8data` and open each one. The visual teleport check remains open until that pass.
- Open: SSIM and a side-by-side comparison wait for Ryan's 2560x1440 Valorant reference capture. None exists in the repo.

#### Step 14 audit fixes (2026-12-04)

- Commits `8a6128d`, `a7a7058`, `dbd7255`, `b7568a7`, `96eae7f`, `296034d`, `277cfc5`, `7d733dc`. Stale hit events are dropped by generation, and Duel hit totals use the same current-life filter as PvP. The reconnect test replays retained hit history from the previous scene.
- The last scene keeps its fade through `complete` until the D13 summary replaces the world. Tests cover the fade through `DuelEnd::skipped`, a map change, a load timeout and the final complete snapshot.
- Drill actors accept an optional `armor` value. The drill report reads the bot health and armor and asserts both hit totals. Environmental deaths show `Environment` in the killer footer instead of hiding the block.
- Duel tests assert the killed-by health and armor from the kill event plus head, body and leg zones. A PvP test covers the current-life filter and clearing the report when the opponent changes. Killer health rounds to the nearest point and a simultaneous kill shows 1 HP, never 0. The Duel opponent agent id comes from `duel_agent_id`, shared with the renderer.
- Checks: `cmake --build --preset dev` passed. Focused `aimval_tests.exe -tc="*D8*,*combat_report*,*Scene AA*,*lethal hits*"` passed 17 of 17 cases (1,609 assertions). `aimval_tests.exe -tc=mode_presentation` passed 1 of 1 case (35,452 assertions). `aimval_tests` passed 269 of 269 cases (225,354 assertions, 1 asset-gated skip) inside `ctest --preset dev-fast`. `ctest --preset dev-fast` passed 19 of 19 tests in 149.41 s.
- Open: the complete-phase fade needs the D13 summary path to release it. Live death captures remain with the test worker.

## M10 parity sweep on 2026-12-03

Audit result: `docs/parity/parity.json` has 61 rows, 36 `done`, 16 `in-progress`, 5 `todo`,
3 `provisional`, 1 existing `deferred` (`port-flag`) and 0 `removed-upstream`. The 24 rows that
are not terminal are listed below. No row was deferred in this session; each open row names its
missing slice and needs Ryan's decision or follow-up work.

Rows left for Ryan:

- Missing player-facing features: `drill-list` (upstream's generated `training-set.json` and a
  Workshop scene feed), `map-ropes`, `round-replay`, `angle-aids`, `target-workshop`,
  `shooting-error` graph, `collection` sights, `tracers` advanced panel, `scopes` 2x key only mode,
  `creator-scene-shuffle`, and the missing `video-settings` controls (resolution, render scale,
  Potato, smooth aim, culling toggle, interface mode).
- Partial features with a named gap: `bot-creator-kinds` wave playback, `melee` inspect playback,
  `sounds` ability audio, `ads-graph` hand IK outside the WGO rig, `creator-core` textured Detailed
  view and minimap scale, `creator-copycat` recording rounds, `creator-export` upstream and reverse
  play pass, `updater` live foreground check, `workshop` deployment and read-client decision, and
  `duel-rooms` (AimVal extension) setup approvals and KAYO variants.
- Provisional: `jett`, `neon` and `chamber` still need an upstream ability trace before their
  self-recorded drift fixtures can become parity evidence.

The audit also corrected rows that were overstated: `viewmodel` no longer claims inspect playback,
`video-settings`, `collection`, `tracers`, `scopes` and `sounds` are no longer marked done with
missing slices, and `docs/PLAN.md` M5.3 and M5.5 are unchecked for wave playback, round replay and
the shooting-error graph.

A new `tools/parity/check.mjs` validates the ledger on every `tools/check.ps1` run: unique ids,
known areas and statuses, a `upstreamRef` that matches `upstream.lock.json`, notes on every row,
and a test, trace or artifact reference on every `done` row. `--complete` fails while any row is
open and is the M10.1 gate command.

Upstream sync: `node tools/upstream/sync.mjs --fetch` printed `Up to date at f74986c5b7`.
`main` is `f74986c` (1.4.3) and the newest tag is `v1.4.3`, so there is no newer release and
`upstream.lock.json` was not changed. The playbook run found these problems, now fixed:

- Step 1 promised a report even when the clone is already at the lock. The playbook now records
  the no-op and stops; the tool writes nothing for an empty range.
- Step 3 ran `aimval_tests --content`, which does not exist. It now runs `aimval_tests` and
  `ctest --preset dev` for the content, map, collision and PVS tests.
- Step 5 used a `.trace` extension. The fixtures are `.jsonl` and the flag is `--trace`
  (`--ability-trace` for abilities).
- The report task named `content/maps.json`; the map table is `data/maps.json`.
- The path rules sent readable logic to `ui` by default. `enemy-rank`, `drill-shuffle`,
  `angle-aids`, `shooting-error`, `target-workshop`, `advanced-tracers`, `frame-meter`,
  `frame-log`, `sniper-scopes`, the agent kits and local HUDs, map modules, local audio and
  weapon preparation now go to their owning parity areas. The inventory was regenerated.
- The drill checker treated `jump` and `path` as unknown bot behaviors and produced false
  blockers. Both are known schema behaviors.
- The report now has removed paths, unclassified paths and weak bundle pairs sections, plus tasks
  for them. `--accept` refuses a target that is not a descendant of the lock or has no changelog
  version, `--fetch` also fetches tags, report names use versions, and the playbook has a lock
  handling section that says proof comes before `--accept`.

Commands and results:

- `node tools/upstream/sync.mjs --fetch`: `Up to date at f74986c5b7`.
- `node tools/upstream/sync.mjs --from 673db92 --to f74986c`: 19 commits, 438 files,
  5 drills (0 problems), 3 maps and 8 bundle changes. The new removed path section rendered,
  the unclassified and weak pair sections stayed empty, and the temporary report was deleted
  after the read so `docs/sync` keeps only the real 1.4.0 to 1.4.3 example.
- `node tools/upstream/sync.mjs --accept --to 6892af2`: exit 1, `not a descendant of the lock`;
  `upstream.lock.json` unchanged.
- `node tools/parity/check.mjs`: 61 rows (36 done, 16 in-progress, 5 todo, 3 provisional,
  1 deferred), 24 open, ledger structurally valid.
- `node tools/upstream/inventory.mjs`: regenerated after the rule changes; only area and bucket
  summaries moved.
- `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1`: 24 of 24 tests passed
  (552.27 s), the inventory was stable, the parity ledger was structurally valid and
  `AimVal checks passed`. The first run after the rule change stopped at the inventory comparison
  because the regenerated inventory was not committed; the committed rerun passed.
- `node tools/check-slop.mjs` and `node tools/check-gotchas.mjs` on every edited file: clean.

Reviewer checks:

- Run `node tools/parity/check.mjs --complete`. It must stay red until every open row is done,
  removed-upstream or explicitly deferred by Ryan.
- Review the 24 open rows and the corrected `video-settings`, `collection`, `tracers`, `scopes`,
  `sounds` and `viewmodel` notes. Do not tick a row only because code exists.
- Review `tools/upstream/rules.mjs` and the regenerated inventory side by side; the area moves are
  the only inventory change.
- Review `tools/upstream/sync.mjs` lock handling and the no-op path, then run `--accept` against a
  deliberately older commit to confirm it refuses.
- The M10 gate is still open: Ryan plays a week of his normal routine in AimVal without opening
  openVaim, with the build, sessions and any failure recorded under `build/validation/m10/`.

## M9 defect closeout on 2026-12-03

A second plain launch, with no invite and no notes request, now forwards an empty
request file to the open window instead of returning false and falling through to
`run_window`. The receiving window raises itself and changes no state, so the second process
opens no second window and runs no `apply_release`. A join that arrives during the update
check is remembered and started after the worker releases the window, including when the
update check failed. `apps/tests/installer_tests.cpp` covers the plain-launch handoff.

A failed import now removes any settings file that did not exist before it, including when the
pre-import backup holds other categories and no settings files. `restore_player_bundle`
returns early in that case, so the old cleanup in the no-backup branch never ran. The new
regression test sets up no `settings.json`, a `creator/a.json`, and a directory at
`settings.ui.json`.

A skipped backup member is now listed by `aimval_data_tool backups` and written to the client
startup log, not only to `backup.json`.

The M9.3 retest and the plain-launch behavior are recorded in `docs/research/07-m9-workshop.md`
and the parity notes. Checks: `tools\check.ps1` 23/23, workshop node tests 14/14, the new
targeted doctest cases pass, check-slop and check-gotchas clean.

## Duel lobbies and HUD on 2026-12-03

Host duels opens a two-seat lobby with an editable display name, copyable match code
and ready controls. Servers lists open lobbies with player counts. The lobby service
allocates the game room once both players are ready. The online renderer uses the
same agent packs as Drills, with hitbox geometry as the missing-pack fallback.
The result phase now lasts one second, then the map's ready time runs on the loaded
scene. The round strip clears the timer and score plates, and the bottom HUD has no
ability backing overlay.

The client and service changes are local. A live test needs the updated Node lobby
and the game server's updated `data/rulesets/duels.json`. A development client can
target a loopback lobby through `AIMVAL_LOBBY_URL`.

## M9 review fixes on 2026-12-03

Closed the independent review findings without marking M9.3 or M9.4 done. M9.4 resolves the
running version from `av::executable_folder()`, skips `start()` for a notes-only launch, and
forwards join and notes requests in write-time order. M9.1 import restores backup folders,
compares duplicate paths without case, preserves a file after a double move failure, backs up
the other members around a corrupt live database, sanitizes reasons, and leaves no empty
staging folder. M9.2 previews sensitivity and DPI conflicts, warns when openVaim is running,
reports `shell-settings.json`, and restores pre-import settings after a failed UI write. M9.3
records the `error code: 1027` quota body, adds a moderator pending list and ban/unban,
assigns share codes server-side with collision retry, matches `mapId` to the scene map and
times out Discord calls. Open for Ryan: the conflict policy, the first-run import trigger and
the upstream retest after 00:00 UTC. Checks: `tools\check.ps1` 23/23; workshop node tests
14/14; check-slop and check-gotchas clean.

## Prelude VFX DXBC parity pass and muzzle flash alignment on 2026-12-03

- Backup branch pinned at `ac2247f` (`backup/prelude-vfx-20261203`), and worktree changes kept on
  `t3/prelude-vfx-pass4` (while `main` has dirty changes from another session).
- Audited all Prelude idle/fire FXCs, meshes (`_UE_COLOR_0`, `TEXCOORD_1`), and SM5 DXBC shaders
  (`UniformPreshaders` + `fxc`), closing the shader/packer gaps in `engine/render/vfx/` and
  `tools/skins/lib/`: `polar` (`4 * dist` + `SampleGrad`), `distort.srgb`, `fresnelSchlick`,
  `radial` (`1 - dist / R` from `0x16` `Rcp` + `VertexColor.a`), `uv1` mesh packing + `turbine`,
  `IridescenceVFX` `exponent`/`saturation`/`saturationMultiplier`, and `lut-v3-mflash`.
- Updated `data/skins/prelude-chaos-vandal.vfx.json` across all 12 effects / 4 chromas and aligned
  the Prelude muzzle flash (`rotate: 0.5` UV orientation, `rotation: [0, -4, 0]`, `location: [2, 0, -0.8]`,
  `extent: [8, 26]`, `pivot: 0.45`, `lifetime: 0.14`) plus bore-centered `muzzle-light` and `muzzle-arc`
  against `Prelude_to_Chaos_Finisher_EP_5_Showcase.mp4` frames 1-15.
- Repacked all 4 viewmodels (`import-demonstone-vandal.cjs` + `aimval_import --viewmodel`) into
  `assets-local` and `content`. Fast VFX unit/D3D11 tests passed (`aimval_tests --test-case="*vfx*,*Prelude*"`);
  full `tools/check.ps1` and live `--shot` visual captures were left for Ryan.

## Valorant lighting and wall texture quality on 2026-12-03

`PlayerSettings::valorant_lighting` (default `false`) adds a toggleable **Valorant lighting**
setting under Settings > Video (RmlUi `vid-valorant-lighting`, ImGui checkbox, CLI
`--valorant-lighting`), serialized as `"valorant_lighting"` in `settings.json`. When OFF,
`StaticMap` and `map_shader.inc` preserve the legacy openVaim rendering unchanged. When ON,
`StaticMap` generates thread-safe CPU mip chains for single-mip `rgba8` material textures
(keeping lightmaps single-mip), upgrades material samplers to 16x anisotropy with `-0.5` LOD
bias, and `map_shader.inc` enables normal-mapped `baked_diffuse`, micro-clarity and subtle
luminance-gradient normals on opaque walls without authored normal maps, safe GGX direct
specular (ignoring omitted glTF `metallicFactor` when no MR texture is present),
lightmap-modulated SkyLight IBL with `EnvBRDFApprox`, and highlight-desaturated ACES.
Built `dev` (`aimval` and `aimval_tests`) and verified `map_shader.inc` with `fxc`; runtime
visual testing and captures left for Ryan.

## M9 services and migration on 2026-12-03

M9.1 is done. `game/services/player_data.{hpp,cpp}` owns one inventory of `settings.json`,
`settings.ui.json`, `settings.import-backup.json`, `drills.sqlite3`, `creator/**/*.json` and
`duels/*.json`. `create_player_backup` snapshots into
`%APPDATA%/AimVal/backups/<reason>-<UTC>/` with a manifest written last, uses the SQLite
backup API for history, and prunes only launch backups to the newest 10. Manual, pre-restore
and pre-import copies are never pruned. The client calls the launch backup from `main.cpp`
before settings and history open; a failure logs a warning and startup continues.
`export_player_bundle` writes a versioned directory bundle (`manifest.json` plus the files,
SHA-256 and byte sizes), `validate_player_bundle` rejects unsafe paths, duplicates, unknown
versions, bad hashes, invalid JSON and a corrupt SQLite database, and `restore_player_bundle`
takes a pre-restore backup, moves each live file aside, and reverses every completed move on
failure. Import now also accepts a timestamped `aimval-backup` folder, so a pre-restore backup
can be restored with the same command. Duplicate paths compare without case (NTFS), backup
reasons and stamps stay one safe path segment, and a double move failure keeps the moved-aside
file under `restore-staging` instead of deleting the stage. A corrupt live `drills.sqlite3` is
listed in the backup manifest and skipped, so a launch backup still contains settings; the
empty `restore-staging` folder is removed after a rollback. The launcher access key, install
files and generated Creator PNGs are never included.
`apps/data_tool` exposes backup, backups, export, import, migrate-preview and migrate-apply
without a window. There is no in-game data panel yet.

M9.2 is done for the data openVaim stores. `game/services/migration.{hpp,cpp}` reads the
Chromium Local Storage LevelDB directory read-only: `.log` WriteBatches, `.ldb` tables with
snappy blocks, newest sequence wins, deletes are honored, keys are split on the Chromium
origin separator and values decode from UTF-16LE or Latin-1. It maps `al-sensitivity-v1`,
`es-mouse-dpi`, `aim-ui-lang`, `aim-agent` and the `es-*-skin` keys into `settings.json` and
`settings.ui.json`, takes a pre-import backup, and writes `migration.json` only after the
writes succeed. A rerun with the same source hash is a no-op unless `--force` is passed. On
this PC the preview found 41 keys and mapped 6: sensitivity 0.15, DPI 1600 and the vandal,
phantom, sheriff and melee skins. Crosshair (a code string), keybinds (different action ids)
and openVaim Workshop run history (Workshop ids AimVal does not store) are reported as
skipped. IndexedDB is detected and reported; openVaim source has no IndexedDB use and this
profile has no IndexedDB directory, so no mapping was invented. Detection is read-only and
the source file hash was compared before and after in the test.
The implementation deviates from `docs/research/06-m9-migration.md`: AimVal hand-decodes the
LevelDB files instead of using an upstream-side exporter, the trigger is the CLI only with no
first-run prompt, and `migration.json` stores one source hash. `--force` and a changed source
hash both repeat the whole merge and can replace newer AimVal values. `migrate-preview`
reports sensitivity and DPI conflicts with the current values and warns; the conflict policy
and the first-run trigger are still open for Ryan. The preview also warns when openVaim
appears to be running, reports `shell-settings.json` (vsync) as unsupported, and a failed
`settings.ui.json` write restores the pre-import settings instead of leaving a half import.

M9.3 has no remaining runtime blocker, but no permission either. On 2026-12-04 at 00:01:53 UTC,
plain GETs to `https://aimtrainer-workshop.aimtw-hub.workers.dev/v1/health` returned 200
`application/json` `{"ok":true,"mode":"auth-gated"}`, `/v1/workshop?page=1` returned 200
`application/json` (56778 bytes, `Cache-Control: public, max-age=30`) and
`/v1/scenes/917bd0f85b908064` returned 200 (4890 bytes). The legacy
`/prod-api/api/v1/public/val/aimlab/pw/items` path on the same host returned 404
`{"error":"Not found."}`. None had Retry-After or CORS headers. The `error code: 1027` quota
block from 22:16 UTC the day before is gone, so an anonymous read client is technically
viable, but the path is undocumented, has no terms and shares a quota that ran out the day
before. Ryan decides whether to use it; this record does not approve it. A research pass over
the upstream README and GitHub issues at f74986c found no documented or authorized third-party
client access, so do not add a scraper or mirror.
The AimVal half is built in `services/workshop`: SQLite storage, Discord PKCE authorize URL
and code exchange, opaque session tokens stored as SHA-256 hashes, pending publish with a
100 KB schema 2 document limit, a map allowlist that must match `doc.environment.map`, ten
uploads per account per day, a moderator token for approve, reject and hide, a moderator
pending list, ban and unban by public id, idempotent likes and top five plus own best
leaderboards. Share codes are assigned server-side and retry a collision, so a client cannot
squat an upstream code. Discord token and profile calls time out after 10 seconds. Scene
authors are shown by display name and a random public id, never the Discord id. Banned
accounts cannot publish, like or score, and the rate limit keys on the nginx client address.
Fourteen node tests pass. It is not deployed because no AimVal Workshop Discord application
exists, so there is no client id, secret or redirect URI. Deploy files and runbook are in
`services/workshop`. The C++ browse screen is not written.

M9.4 code is landed. The lobby (RmlUi and ImGui) has an Updates button that calls
`running_build_version(av::executable_folder())`, reads
`<install root>/versions/<slot>/version.json` with a `current.json` fallback for the same slot,
and opens `aimval://updates/<version>`. The launcher parses `aimval://join/<code>`,
`aimval://updates` and `aimval://updates/<version>` with a bounded version token, saves signed
notes per version under `<install root>/notes/<version>.json` at install time, and shows that
exact version's notes. A notes-only request skips `window.start()`, so it does not check for
updates, write install files, use the network or restart; a bare `aimval://updates` shows the
installed version's notes. A second protocol launch forwards both join and updates requests to
the open window through a named mutex, a registered window message and request files named
`.request-<write time>-<pid>-<n>.txt`, so requests apply in arrival order and a join invite
starts the game. A second plain launch with no invite or notes also forwards, and the open
window only raises itself, so it never opens a second window or repeats the update check. A
join that arrives during the update check starts after the worker finishes. The live
foreground handoff on the secondary monitor is not verified yet.

Review fixes on the same day: a failed SQLite snapshot no longer copies a database with a live
WAL; export still fails, while a launch backup records the corrupt member in `errors` and keeps
the rest. An incomplete restore rollback keeps its staging folder and names it in the error,
including when the old file cannot be moved back. Protocol launches write time-ordered unique
request files so concurrent or reordered requests cannot overwrite each other; each version
slot keeps a `version.json` so a running older build reports its own version after
`current.json` moves on; the launcher dispatch accepts any scheme case; the workshop service
rejects banned accounts on likes and scores, shows scene authors by a random public id, keys
its rate limit on the nginx client address, exposes a moderator pending list, bans and unbans
by public id, assigns share codes server-side and enforces `mapId` against the document. The
workshop tests grew to 14.

Commands and results:

- `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1 -Fast`: 13 of 13
  tests passed, `AimVal checks passed`.
- `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1` (full, after the M9
  verification fixes): 23 of 23 tests passed, `AimVal checks passed` (597 s).
- `node --test services/workshop/test/workshop.test.js`: 14 passed. The same test runs as
  ctest `aimval_workshop_service`.
- `aimval_data_tool migrate-preview` against this PC's `%APPDATA%\AimTrainer`: 41 keys, 6
  mapped, 0 IndexedDB databases, three unsupported warnings.
- `aimval_data_tool backup`, `export` and `import` on a scratch profile restored both files
  byte for byte and left a `launch-<UTC>` backup in the source profile. Import also restored a
  `pre-restore` backup folder through the backup.json path.
- Added tests: `apps/tests/player_data_tests.cpp` (backup inventory and hashes, launch
  retention with manual and pre-restore copies, export/import round trip, restore from a
  timestamped backup, case-insensitive duplicate rejection, zero-byte member rejection,
  corrupt live database per-file backup, double move failure preservation, reason and stamp
  traversal rejection, corrupt bundle rejection before mutation, restore rollback, SQLite
  snapshot while history is open, snappy, LevelDB log and table decode, migration preview,
  conflict and shell-settings warnings, UI write failure restore, removal of a half import
  whose pre-import backup has no settings category, process detection, one-time
  apply, Updates URI and running version from the executable folder).
  `apps/tests/installer_tests.cpp` checks the join and updates URI grammar, the forwarded
  launcher request encoding for join, notes, both and invalid payloads, and the plain-launch
  handoff to an open window.
- `tools/release/test-install.ps1` was not completed. The publisher refuses a dirty tree,
  and another agent was editing `PATCH_NOTES.md`, `engine/render/viewmodel/viewmodel.cpp` and
  a new viewmodel test script during both attempts. Its Release configure still ran the full
  23 of 23 tests green. Rerun the harness on a quiet merged tree.

Reviewer checks:

- Run the full `ctest --preset dev` (slow traces included) on the merged tree.
- Read `player_data.cpp` restore rollback and retention, then rerun the corrupt bundle and
  double move failure cases.
- Decide whether M9.1 needs an in-game panel; export and import are CLI only today.
- Decide the M9.3 upstream question after the 2026-12-04 00:01:53 UTC retest (200 JSON, 404 on
  the legacy path) and create the AimVal Workshop Discord application before deploying
  `services/workshop`.
- Decide the M9.2 conflict policy (keep AimVal, take openVaim, or prompt per field) and whether
  a first-run import prompt is wanted. Neither is chosen.
- Verify M9.4 live with `node tools\game-guard.mjs` first: install two Dev versions, click
  Updates from the lobby with the launcher open, closed and offline, and confirm the notes
  match the running build. The currently installed launcher rejects `aimval://updates` until
  the new launcher is published.

## In-game HUD and minimap on 2026-12-03

`apps/client/ingame_hud.hpp` and `ingame_hud.cpp` add the Valorant-style in-game HUD and
rotating circular minimap for both Drills and Online Duels, using the exported FModel HUD
textures (`tools/skins/extract-hud.ps1` -> `assets-local/ui/hud/`) and the packed
`<map>.minimap.png` / `<map>.minimap.json` transforms from `content/maps/<id>.pack`.

The layout is taken from the shipped UMG widgets at the 1920x1080 reference size instead of
hand-tuned offsets: `Widget_BottomHUD` (844 px content row, 206x56 side outlines, 432 px
ability strip), `HealthHUDElement_CharacterHUD` (36 pt health, 14 pt shield), the
`AmmoHUDElement_CharacterHUD` readouts (36 pt loaded, 16 pt reserve, 24 px fire-mode glyph), the
`GameInfoHUD_Content_v2` timer and score plates (124x45 timer, 88x38 score chevrons, 441 px
wing lines) and the `AresMinimap_V2` backing (280 px circle at 12,12). Ability elements use
45 px icons on a 108 px pitch with 96x20 charge bars and 10 pt key labels. Verified in a live
Release capture on Ascent (`build/validation/hud/hud-vandal-5.png`) and with
`ctest --preset dev -LE slow` (13/13 passed). Debug `aimval.exe` link was skipped because an
existing `--menu-flow` process held `build/dev/apps/client/aimval.exe` open.

## M8 agents and abilities on 2026-12-03

M8.1 to M8.3 are implemented for the simulation. `engine/sim/abilities.hpp` and
`abilities.cpp` add the shared state, normalized input, ordered event list and view; each
player owns `AbilityState` beside movement and weapon state. Values live under `abilities`
in `data/rulesets/upstream.json` with no compiled fallbacks, and the scene keys
`rules.agent` and `rules.abilities` select or disable a kit and now round trip through
`to_json`. `DrillOptions::agent` carries the Collection choice, and `DrillSession` passes it
and maps the ability1/2/3/ultimate and held jump edges.

- Jett (M8.1): Tailwind prime, 7.5 s primed window, 0.45 s dash with the 45 m/s curve times
  the 0.945 gain, acceleration, 0.85 braking start, 0.15 s stop and the 50 degree wall stop.
  Every push tick is forced movement, so ground acceleration and friction do not run and the
  held speed is 25.515 m/s. Updraft 11.5 m/s on the ground down to 7 m/s two metres up,
  0.1 to 0.35 s force and 0.6 s recovery. Glide force is applied inside the movement step
  after gravity against the pawn collision, the 0.36 m ray returns `max(0, hit - 0.01)` and
  air acceleration is skipped while gliding. Blade Storm keeps five knives because upstream
  forces the kit unlimited and restores all five after every throw. Cloudburst is outside
  M8.1.
- Neon (M8.2): High Gear on E with the 0.6 s equip delay, 1.35x on 6.75 m/s unarmed speed,
  0.2 s holster on toggle or fire, alt-fire slide after the 0.1 s buffer at 3 m/s minimum,
  fixed 12 m/s for 0.6 s with forced crouch, no jump and sprint end. Fast Lane and Relay Bolt
  do not exist in the pinned upstream kit and were not invented.
- Chamber (M8.3): Headhunter on ability2 and Tour de Force on ultimate, temporary over the
  held gun, same or other ability key or a weapon slot returns it, independent magazines
  across swaps. Any round with a non-melee gun enables Chamber, including static drills.
  Uses are unlimited as upstream ships them. No kill refill was added because the readable
  kit defines none.
- Kit gating matches upstream again: Jett and Neon need a movable non-melee round or their
  own `rules.jett` / `rules.neon` scene object, and Chamber needs a non-melee weapon. The
  previous `playerMovable || staticChamber` check enabled every kit in a movable melee drill.
- A fall respawn resets position, velocity, grounded false, stationaryTicks 0, the jump
  start and peak to the spawn height, and clears the land slow, matching upstream b5. The
  initial spawn still starts grounded, matching upstream v5. A respawn no longer puts away
  an ability weapon or clears Tailwind, Updraft and glide state. A weapon-key cancel keeps
  its end event for the next tick instead of losing it to the event clear.
- The glide floor ray runs only while glide is held, the player is airborne and vertical
  velocity is below zero, so the first tick after walking off a ledge stays unlimited. Its
  0.5 minimum normal now lives in `data/rulesets/upstream.json` as `floorRayMinNormal`.
- `AbilityRules::load` throws when the `abilities` object is missing instead of silently
  disabling every kit. The unused `ability_reset` was removed; a fall respawn does not reset
  ability state.

Tick order is ability weapon toggle, Updraft and glide flags, Neon, the Tailwind push,
movement and collision, ability post-movement timers and wall stops, weapon fire, damage and
kill recharge. Damage and ammo reuse the existing weapon rules, so Blade Storm and both
Chamber guns keep their extracted cadence, damage, ADS and penetration values.

Verified: `apps/tests/sim_abilities.cpp` covers the data timings, the missing-`abilities`
error, per-agent melee gating, Tailwind phases and forced movement flag, Updraft charge and
height curve, glide force handoff and floor gate, Neon equip/slide/holster, Chamber requests
and disabled state, and the fall respawn movement fields. `apps/tests/sim_scene_doc_tests.cpp`
checks the agent and abilities scene round trip. All eight `traces/ability-*.jsonl` fixtures
replay through `DrillRound` with exact ability state and event comparison, and ctest reports
22/22. The dash fixture holds 25.515 m/s and the Blade Storm fixture stays at five knives.

Self-recorded: the ability fixtures are drift traces generated with
`aimval_tests --ability-record`. Missing upstream capture: `tools/trace` still records only
movement, weapon and drill state, with no ability state or normalized ability inputs, so no
upstream golden ability trace exists. For that reason the M8 boxes in `docs/PLAN.md` stay
open and the jett, neon and chamber rows in `docs/parity/parity.json` are provisional.

Not wired yet: ability HUD, ability audio, the Blade Storm and Chamber viewmodel swap in the
client, and net snapshot or server authority for abilities in PvP. `ability_input_from_buttons`
lets the Duel bot emit ability edges, but `PlayerInput`, snapshot encoding and the server have
not been extended. Existing movement and drill traces still pass because a tick with no
ability input changes no velocity or weapon state.

## Muzzle flash patch on 2026-12-03

Branch `t3/fix-muzzle-flash-appearance-1`, baseline `c7e456d`. The importer previously discarded
the flash atlas RGB shading and retained only alpha, producing a filled silhouette. It now keeps
alpha in R and shading in G, and the shader uses the shading to blend the extracted low and peak
colors. The main sprite uses the extracted size after SizeScale (3.75 by 23.8 cm), a 0.4 pivot,
zero muzzle offset and a 0.1 second lifetime. The muzzle glow is smaller and less opaque.
All Prelude chromas share this path. The default Vandal has no descriptor in this renderer.
Builds, tests, captures and fast checks are intentionally skipped at Ryan's request. Regression
assertions were added but not run. Rebuild content and the client, then compare firing, ADS and
left handed firing in game. No claim of verified visual parity. Integration belongs to the lead.

## State on 2026-12-02

M0 adds portable Windows tools, CMake module targets, core utilities and the test runner.
M1 adds the Win32 client, buffered raw input, D3D11 flip-model presentation, native NVAPI
Reflex, two frame pipelines and a Debug performance overlay.

Done:

- Specs: SPEC, PLAN, INPUT_LATENCY, UPSTREAM_SYNC, CONTENT_FORMATS, NETCODE_DUELS, SKINS_VFX, DECISIONS. Ryan's questionnaire answers are in DECISIONS.md and already applied to the other docs.
- `tools/upstream/inventory.mjs`, `sync.mjs`, `rules.mjs`: ran against upstream 1.4.3; inventory written to `docs/parity/`; a real 1.4.0 to 1.4.3 sync report is kept as `docs/sync/example-1.4.0-to-1.4.3.md`. `sync.mjs` finds the upstream remote by URL and refuses a target older than the lock.
- `docs/parity/parity.json`: 56 feature rows mapped to milestones.
- `upstream.lock.json` pins `unkwsr/open-aim` `f74986c` (1.4.3).
- `tools/bootstrap.ps1` installs CMake 3.31.10, Ninja 1.13.1 and the pinned vcpkg in `.tools/`.
  `tools/devshell.ps1` loads MSVC and adds the tools to the current shell.
- The 11 static library targets follow SPEC.md. `av_core` implements logging, assertions,
  the monotonic clock, PCG32, JSON readers and file layers. M1 implements `av_platform`,
  `av_input`, `av_render` and `av_latency`.
- `aimval.exe` reads data beside the executable. `data/latency.json` sets the game-to-render
  lag, cap and mouse-look parameters. The current render scene is one fixed world point.
- CMake fetches NVIDIA NVAPI at `51e5aae4bc40c3ccd3fb7d4dfd94256e7bfc496e`.
  The headers and `nvapi64.lib` use MIT. The installed driver supplies the runtime.
  Keep NVAPI loaded until the D3D11 device is released.
- Run `powershell -NoProfile -ExecutionPolicy Bypass -File tools\smoke-client.ps1` after
  the repository check. It runs both pipelines on the secondary monitor without activation,
  and saves JSON and PNG evidence under `build/validation/m1/`.
- Run `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1` from the repo root.
  It builds and runs `aimval_tests`, checks inventory stability when upstream is available,
  and scans simulation includes and repo text. `tools\check.ps1 -Fast` skips bootstrap and the
  tests labelled `slow` (map collision, movement and drill traces, network simulator), about
  340 s of serialized map loading.
- Parallel workers: each checkout is its own git worktree. Run `tools\worktree-setup.ps1` inside
  it first: it links `.tools`, `.upstream`, `assets-local` and `content` from the main checkout and
  configures the dev preset. Verify with `cmake --build --preset dev`, the test executables for the
  touched code, and `tools\check.ps1 -Fast` once before committing. A change to `engine/sim`,
  movement, collision, netcode or traces also runs `ctest --preset dev -L slow`. Run the full
  `tools\check.ps1` once on the merged tree, not once per worktree. One inspected client capture
  per fix; long matrices and release checks wait for the merged build.
- Server hosting scaffold (F1.0, see `docs/SERVER_HOSTING.md`): headless `aimval_server`
  (128 Hz tick loop, UDP status query, console `status`, `stop`, `help`), ARM64 Linux build in
  Docker on `noodleserver` (manylinux glibc 2.28 to match the Pelican yolk, static libstdc++),
  custom Pelican egg, `create-server.php` and `deploy.ps1`. The `linux-server` preset is
  verified through that build.
- Live since 2026-12-02: Pelican server 38 "AimVal", UUID
  `<server-uuid>`, node 5 (`noodleserver`, <server-ip>), UDP 7000,
  512 MB RAM, one core. The deployed build is `723529c` (2026-12-03). `node tools/server/status.mjs
  <server-ip>:7000` from Ryan's PC returns the status JSON, so UDP reaches it from outside.
  Update it with `tools\server\build-linux.ps1` then
  `tools\server\deploy.ps1 -ServerId 38 -Uuid <server-uuid> -Port 7000`.

- Content import (M2.1, M2.2): `aimval_import --all` builds 11 map packs and 68 viewmodel packs
  (about 5 GB) and `--verify` checks them against the sources. The client and server catalog include
  Abyss from `base/aim-maps`; the server validates it against the pinned upstream digests.
- Upstream traces (M3.1): 16 repeatable traces in `traces/`, recorder and movement map in
  `docs/TRACES.md`. Upstream simulates at a fixed 128 Hz.
- F1 PvP uses Online to host and join code rooms in the Windows client. The launcher forwards
  invite links. Rooms use 128 Hz movement, client prediction, delta snapshots and rewind against
  the rendered opponent. The client and server use AV4 authenticated UDP. The encrypted transport
  and a two-human playtest remain open. See `tools/server/rooms.md`.
- Lobby: systemd unit `aimval-lobby` on `minecraft-server` (`/opt/aimval`, port 7410), public at
  `https://bambooz.dev/aimval/lobby/`. Its secret is in `/etc/aimval/lobby.env` and in
  `lobby-secret.txt` in the Pelican server's folder. A Pelican reinstall rewrites
  `aimval-server.json`, so add `adminOnGamePort` and `lobbySecretFile` again afterwards.
- Distribution (MD): setup, launcher and `tools/release/publish.ps1`. The signing key is
  `%USERPROFILE%.secretsaimval-release-ed25519.key` (set `AIMVAL_SIGNING_KEY` to that path to
  publish) and the friends access key is `aimval-access-key.txt` beside it. Server files are in
  `/var/www/aimval`, nginx in `snippets/bambooz-aimval.conf` and `conf.d/aimval-map.conf`.
  Access keys must be at most 32 hex characters (nginx map bucket size).

- Renderer (M2, gate passed 2026-12-03): Ascent SSIM against upstream at 10 poses mean 0.985, min
  0.972 (`tools/render/compare-shots.mjs`, upstream references from `tools/trace/shots`). Offscreen
  `--bench` at 2560x1440, Reflex off: 1386 (Abyss) to 2746 (Ascent) FPS. The D3D debug layer is not
  installed (Windows optional feature Graphics Tools), so `--d3d-debug` is unverified.
- Coplanar wall fix (2026-12-03): the pack carries legacy and current copies of some meshes at
  the same bounds with different lightmaps and vertex tints, which z-fought into a dotted lattice
  on flat walls. `--shot ascent 0 --eye -60 5.0 -49 --yaw 72 --pitch 12` reproduces it, and the
  pattern survived `--no-shadows` but vanished with a 2.0 near plane, so it was main pass depth.
  `map_data.cpp` now drops a legacy `__c` copy when a current copy of the same material occupies
  the same bounds. Ascent SSIM mean 0.9851 to 0.9874, min 0.9721 to 0.9738.
- Movement (M3, gate passed): all seven `traces/ascent-*.jsonl` replay with error at most 4e-11 m.
  `MovementRules::step` is the per-player tick for the netcode. Collision loads from the upstream clone
  in 1.6 to 3.1 s per map. sin and cos come from each platform's libm, so the server must stay
  authoritative rather than assume bit-equal client results.
- Weapons data (M4.1): `data/rulesets/upstream-weapons.json` from `tools/upstream/weapons/extract.mjs`,
  checked against the shot traces. Drills (M5.1): `scene_doc.hpp` loads all 104 drills.
- F2 has 143 draft setups in `data/duels/*.draft.json`, checked by
  `tools/duels/validate-setups.mjs`. Creator > Duel setups edits and duplicates spawn areas,
  runs one setup against the rank bot locally and saves Ryan's approvals to
  `%APPDATA%/AimVal/duels/<map>.json`.

- First playable (M4 to M6a, 2026-12-03): Play in the quick menus runs DrillRound with agents,
  viewmodel, crosshair and audio. Dev build `0.1.0-dev.dd5179a08695` predates agents and audio.
- F2 Duels includes human and solo rooms, seeded spawn swaps, live room loadout tiers, weapon controls,
  score, damage, time and reaction HUD, ranked bots and server results history. The matching lobby
  and server are deployed. The Windows changes are in the local Dev build. Live rooms need
  approved `data/duels/<map>.json`; Pelican's `deploy.ps1` copies the binary only. KAY/O emissive
  customization and the bot spectator debug view remain open.
- F1/F2 validation on 2026-12-03 passed all 19 `tools/check.ps1` tests. The Windows
  `smoke-duel.mjs --client-only` run joined PvP and solo Ghost rooms and ran a Creator preview.
  The headless Duel smoke finished a scored two-peer match and a scored solo match.
  The PvP smoke matched both scripted movement endpoints and shared one Ascent collision load.
  The draft validator checked all 143 setups. The Abyss Creator preview reached a fight.
  The production Abyss PvP join received 758 snapshots with valid marker order. The screenshots
  and the live join report are under `build/validation/f1-f2/`. Production rejected an Abyss
  Duel room because the map has no approved setup file.
- Skins: `docs/SKINS_ADDING.md`, first local skin Prelude to Chaos Vandal in `assets-local` (pass 2 and pass 3 merged 2026-12-03: Blender node-graph shader port, red dot on rail, rear hologram godray cone edge faded cleanly across all 4 chromas, DemonStone holographic ADS sight ring, 4 chroma Collection thumbnails, AgX + EEVEE bloom, runtime fire/kill sound wiring, idle orb/turbine motion preserved during equip/reload/fire, Ascent SSIM unchanged at 0.9851). 2026-12-03 follow-up: the godray flame layer turns a quarter turn so its cells run up the cone as rays instead of stacked rings, and `FileLayers` falls back to `<repo>/assets-local` when `AIMVAL_ASSETS` is unset, so a directly started client still shows the Prelude Collection art.
- Godrays (2026-12-03): the Prelude rear godray is an exact port of Riot's `DStone_IdleRune_Godrays_MAT` chain on all four chromas: UVRotate90 then non centered `(0.15, 1)` scale and `(-0.25, 0.1)` scroll into the sRGB `Z_FireShapeTile_TFX`, `pow(max(0, v * GradientMult), GradientPower)`, opacity `fire * gradient * StartAlpha * VertexColor.a`, LUT desaturation on v2/v3 and single sided rendering. The custom `grazingFade` and `rimFade` are removed; `addGlb`/`packStatic` now carry `_UE_COLOR_0` alpha and the mesh table marks it. Sheet: `build/validation/godray/round3/sheet.png`.
- Skin action audio (2026-12-03): registry skins may declare optional `audio.actions` (equip clips and reload rows with clip variants and millisecond offsets). Prelude to Chaos now draws and reloads with its DemonStone layers, with reload offsets measured from the reload animation; `DrillAudio::reset_equip` lets a weapon swap replay the draw cue.- Playtest fixes (2026-12-03): Collection equipped weapon skin/chroma wired into `DrillSession` (resolving `content/` and `AIMVAL_ASSETS/content/`), bullet tracers and surface-aligned persistent wall impact decals rendered in `drill_draw.cpp`, Pro Crosshair presets (TenZ, Demon1, Aspas, Yay, Classic) in RmlUi Settings, and multi-size AimVal `.ico` embedded in `aimval.exe`, `AimValLauncher.exe`, and `AimValSetup.exe`.
- Drill bot models (2026-12-03): `aimval_import --agents` writes `rig.pack`, `default.pack` and the agent packs to `content/agents`; the agent renderer finds them through `pack_root` and the `FileLayers` asset layer, and logs the expected path when they are absent. The enemy rim keeps upstream's ramp and defaults to the game's red `#ff1b00`, with upstream's colorblind yellow `#ffec03` selectable under Settings > Video > Enemy highlight color. Sphere actors stay primitives.
- Weapon switch (2026-12-03): `1`, `2` and `3` now draw primary, Classic and melee in a drill. `DrillSession` keeps the loadout (primary from the drill weapon, Classic secondary, melee overlay), reads edge-triggered `equipPrimary`/`equipSecondary`/`equipMelee` from `player.binds`, and swaps at the tick boundary with per-slot magazines. `data/rulesets/player-loadout.json` holds the slot rules and ready times; `upstream-weapons.json` `viewmodelEquip.readySeconds` gates fire and reload (melee 0.6 s). The viewmodel pack follows the Collection skin of the active slot with the draw clip starting at the switch, and `DrillAudio` sends one equip cue per switch. `--switch-test` with `tools/weapon-switch-capture.ps1` captures Classic, knife and Vandal on the secondary monitor.
- Hit feedback (2026-12-03): the red crosshair hit marker is gone; body and head hits keep upstream's separate sound pools, headshots play upstream's `aim-impact/headshots` 18-frame 0.18 s camera-facing sprite at the head hit point, and a bottom center kill banner (Settings > Video, default on, timings in `data/render/hit-fx.json`) uses the default or skin-family icon with a headshot skull. Icon textures come from `tools/skins/extract-killbanners.ps1` into the ignored `assets-local/ui/killbanner/<family>/`.
- Kill banner materials (2026-12-03): the banner composites FrameBG, RingBG, the family emblem and kill pips in UMG order. Frame and ring masks use the material's PrimaryColor (#47FFBF default, #FF1BFF DemonStone); the emblem and pips keep their baked texture colors, matching `AnimatedUMG_Mat` (dissolve only). The headshot badge uses the mature skull from `Kill_Counter_Icons/Icon_HUD_one_kill` instead of the crossed-out `Base_headshot`, and `data/ui/killbanner.json` holds the UMG IntroAnimation and HeadshotFlicker keys (global fade, 30 px settle, ring fade and scale, emblem squash, badge bounce, reticle shrink and the 0.05 s white/red flicker).
- Viewmodel motion and muzzle (2026-12-03): skin muzzle effects bind to the animated `Muzzle` bone (`MuzzlePoint` fallback) so the Prelude flash sits on the barrel tip and follows fire recoil, ADS and left handed mode, and axis locked sprites keep their axis in the camera plane so the flash aligns down the barrel. The procedural 1P motion (lean, lower, recoil, melee airborne, landing shake) and the graph's idle, walk, run, crouch, jump and land additive layers carry the locomotion; this branch's second authored locomotion track set was not applied because it would double apply the same clip weights. Upstream has no first person muzzle flash, so the stock Vandal still has none. Captures: `--state walk|run|jump`, measurement: `AIMVAL_VFX_DIAG=<path>`.
- RmlUi player screens (M6b.1 to M6b.5, 2026-12-03): D3D11 RmlUi backend with upstream `theme-esports.css` tokens (`data/ui/theme.rcss`), Lobby, Loading, Pause, Results, Settings (Sens tools, live crosshair preview, VALORANT import with preview/backup/undo), Collection (skins, melee, agents), in-round `N` Agent Picker, and EN/KO/JA/ZH translations with CJK font fallback. ImGui fallback remains selectable in Settings > Video (`--imgui-ui` / `AIMVAL_RML_UI=0`).
- Flash drills (M5.6, 2026-12-03): cross flash stops throw the Phoenix curveball (0.6 s pop) and the blind matches upstream (`drill_flash.cpp`): 1.1 s max scaled by the 50/65 yaw and 34/54 pitch curves, a 0.0675 floor, the 120 degree turn-away check and wall/smoke occlusion. The client draws the curveball, its burst and the whiteout with a hole toward the pop (`drill_draw.cpp`, `frame_loop.cpp`); `tools/ui/capture-flash.ps1` captures it through `--play-test`. Results carry `flashesFaced`, `flashesBlinded` and `flashBlindSeconds`. The two shipped flash drills complete in the headless run.
- Creator (M7, 2026-12-03): `engine/sim/src/studio_*.cpp` ports app/studio/drill.js and arena.js at `f74986c`
  (constructors, normalize, item names, compile, Dot cards, zones, trades, triggers, waves, copycat tracks,
  export/import). `aimval_tests --test-case="*Creator*"` compares 24 compiled range fixtures with docs generated
  by upstream `drill.js`: zones, random spots, start trades, trades with spots and wave trades are included, plus a
  peeker with a Phoenix flash and one with a flash, a zone and a spot. The curveball reach uses upstream's speed keys
  on normalized flight time f / 0.6, so the slowdown starts at 0.3 s and reaches x0.7 at the 0.6 s pop; the no-zone
  star lands at x -0.24, z 6.38. Zones are
  covered for a zone plus extra spots (with and without turn, far from the wall) and for a dot on a wall. The
  comparison is exact, random picks included, because `tools/studio/verify-upstream.mjs` pins Math.random to the
  same mt19937_64 stream AimVal uses. ctest runs it as `aimval_studio_upstream` against `aimval_drills
  --studio-compile`. `--studio-export`, `--studio-draft` and `--studio-import` are the tool entry points.
  Trades compile as an `afterKill` gate with `spawnDelay` and a top-level `afterKillFirst` (true or a window);
  trades with spots and trades in waves use the dispatcher form, which the runtime reads.
  Import accepts shipped `{item, scene}` scenarios and upstream's `{item, drill}` Creator drafts. It keeps one
  bot per per-bot dispatcher (spots merged back) and keeps independent spawners. All 104 shipped scenarios
  import without errors, and the checked counts match: the four Pearl peekers keep 4 dispatchers and 41 routes,
  and a 19-spawner pre-aim drill keeps 19 spawners plus its 3-route dispatcher. Wave dispatchers are rejected
  with an error instead of being merged.
  Import and export are stable from the first import: ctest `aimval_studio_roundtrip`
  (`tools/studio/roundtrip.mjs`) imports every shipped creator scenario, then exports and re-imports it four times,
  and compares the first import with every re-import, not only the later passes. It requires the same spawners,
  dispatchers, routes and actors as the shipped scene and every Creator field unchanged (generated item ids and the
  fields pointing at them are new on each import by design). A regression there fails the check, and it caught the
  first export moving data: peekers that do not respawn picked up route points and a back flag, a 49 point peek route
  shrank to 4, copycat tracks rose 0.3 m, a note grew when the generated summary differed from the shipped text, and
  an industrial block colour fell back from #48606d to #202024. Peek spots keep their spot instead of the end of the
  A-D strafe, speedScale keeps the Creator default as null, note/shareCode no longer grow or rehash, and a peeker's
  random strafe-or-hold stays random instead of doubling its spots; a Runner keeps the route on its extra spots.
  Zones sample hidden points at least 0.6 m apart (0.4 m on a wall, counting height) and follow the map floor
  when a floor lookup is passed, dropping points off the floor. The Creator screen and its export pass no floor
  lookup (null), the same as upstream's `tools/export-studio-drills.mjs`, so zone points on a map are not floor
  snapped until a caller passes a lookup.
  Wave drills now export too (actor names in wave dispatchers are "Holder 0" upstream, so the exporter matches
  them through the dispatcher id).
  RmlUi Creator screen (`game/screens/screen_creator.cpp`, `creator.rml`): packed minimap (a real PNG in
  `data/ui/creator/<map>.png`, regenerated when the map pack is newer or the file is not a PNG), start/item markers,
  cursor placement, bots, walls, every block shape, targets, smokes, routes and trigger lines, round settings,
  Runs library, save draft as `{item, drill}` in `%APPDATA%/AimVal/creator`, export and Play. `tools/ui/capture-menus.ps1
  -Only creator` writes `build/validation/m7/creator.png` (range and map variants kept as `creator-range.png`,
  `creator-map.png`). `drill_blocks` ports upstream `mt()`: openings default to half-size holes, rooms have six
  walls with the upstream thickness clamp, pillars are 16-sided cylinders, stairs default to 8 steps and arches
  use half of min(hole width, block width) as their rise.
  Play evidence: exporting the `range-holder` fixture and running `--play-test` completed a 60 s round with
  30 kills and score 32412 (`build/validation/m7/creator-play.json`).
  Gate state: compile is automated and exact against upstream's compiler, export is accepted by upstream's
  scenario checker, and import and export keep all 35 shipped scenarios identical from the first import. The M7 gate
  is still not passed. The missing gate piece is the human play pass in upstream openVaim (and its reverse),
  which needs a real mouse. Wave playback, in-game copycat take capture and the textured Detailed view are still
  M7.2/M7.3 work; the minimap is also still stretched to the stage. Repro steps for the play pass are under
  Next action.
- Online screen dropdowns and load hang (2026-12-03): RmlUi draws `selectbox` with no background unless the theme
  styles it, so the list showed through the fields below. `data/ui/theme.rcss` now styles `select.es-control selectbox`
  and its options (panel fill, red border, hover and checked rows). Map and drill loads used to run on the window
  thread, which stopped message dispatch: a probe pinging the window (WM_NULL, 200 ms timeout) saw it unresponsive
  for 6.5 s in Release and 58 s in Debug, and Windows logged an AppHangB1. `frame_loop.cpp` now runs the map,
  viewmodel, crosshair, drill session and draw setup in `load_off_window_thread` (a worker while the window thread
  pumps messages and drains input); audio stays on the window thread. Probe after the change: 0.26 s stall in Release
  (startup only), both pipelines exit 0. Open issue, not from this change (same result with synchronous loading): the
  Debug `--menu-flow --pipeline lowest` run exits with code -1 after a few seconds while Release passes.

Build order (Ryan): M0 to M5, then M6a quick menus together with MD (setup exe, launcher with Live and Dev channels; the first build Ryan plays is installed through it, plus the latency calibration), then PvP and Duels with the duel bot, then full parity (M6b to M10) and Valorant calibration, then skin VFX.

## Next action

Overnight run: follow [OVERNIGHT_2026-12-03.md](OVERNIGHT_2026-12-03.md), its run list and its audit gate. It orders [DUELS_POLISH.md](DUELS_POLISH.md) items D1 to D14 behind the contracts A1 to A4 and adds the main menu Duels panel (M1), Network RTT (M2) and VALORANT coexistence (V1). Publishing Dev and deploying the lobby service (D1) still need Ryan's go.

M10: Ryan decides the 24 open parity rows listed in the M10 section, then plays the one-week
routine gate. `node tools/parity/check.mjs --complete` is the M10.1 check. The M10.2 sync is
complete at `f74986c` (1.4.3, newest tag `v1.4.3`).

M9: Ryan decides the M9.3 upstream read client after the 2026-12-04 00:01:53 UTC retest (200
JSON for health, catalog and scene; 404 on the legacy path; no CORS header; no published
terms) and creates an AimVal Workshop Discord application before `services/workshop` is
deployed. M9.2 needs a decision on the sensitivity/DPI conflict policy and whether to add a
first-run import prompt. A live M9.4 check needs `node tools\game-guard.mjs`, a published
launcher with the new protocol parser, and two installed Dev versions so the Updates button
can be compared against the running version.

M8 follow-ups: capture upstream ability traces by extending `tools/trace` (ability state and
normalized ability inputs) and then replace the self-check fixtures; wire the Jett, Neon and
Chamber HUD, audio and ability viewmodels in the client; and extend PvP input, snapshot and
server authority before abilities are usable in Duels.

M7.2 and M7.3 still need the copied take recording in a recording round, the wave playback controller
in `DrillRound`, the textured Detailed view, and the manual upstream play pass for the M7 gate.
Online rooms and the Duel setup editor are ready in the local Dev build. Ryan reviews and approves
Duel drafts before they are copied to Pelican. M1 fullscreen independent flip and the Valorant
latency and feel calibration remain open for Ryan. See INPUT_LATENCY.md.

M7 gate play pass (manual, needs Ryan's real mouse and a window; run
`node tools\game-guard.mjs` first):

1. Build with `cmake --build --preset dev`, open Creator in `aimval.exe`, open one drill from
   `apps/tests/fixtures/studio/drills` with Import drill, and click Export. The file lands at
   `%APPDATA%\AimVal\creator\creator-range-<name>.json`.
2. Copy that file into `.upstream\open-aim\scenarios\`. `node scripts/build-scenarios.mjs --check`
   already accepts AimVal exports (2026-12-03: 4 scenarios OK, including a start trade and a wave trade),
   but that is only the schema check, not a play.
3. In `.upstream\open-aim\app` run `npm install` once, then `npm start` (prestart rebuilds the lobby
   scenarios). Play the copied drill in upstream openVaim and confirm bot spots, the start trade, the
   trade swings, respawns and score.
4. Reverse: take an upstream Creator saved draft (`{item, drill}`), use Creator > Import drill in
   AimVal, then Play. Confirm the same spots and trades.
5. Record the result here with date, screenshots under `build/validation/m7/`, and then tick M7.1 and M7.4.

Before building anything heavy or launching a window, run
`node tools\game-guard.mjs`.

## Upstream clone

`.upstream/open-aim` (git-ignored, about 1.4 GB) is already cloned on Ryan's PC, `origin` = `unkwsr/open-aim`, shallow history checked out at the lock commit. The tools use it by default and create it on a fresh machine.
