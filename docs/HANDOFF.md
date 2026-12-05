# Handoff

## HUD loadout, armor icon and kill banner tier

- H1 (weapon inventory column): `tools/skins/extract-hud.ps1` now extracts the 19 weapon HUD silhouettes (`assets-local/ui/hud/weapons/<id>.png`) and `weapon_ornament.png`. `IngameHudData::weapons` carries non-empty slots (melee, secondary, primary) with display name, equipped skin name, player keybind label (`hud_keybind_label`), and slot-change timing for the brief highlight and idle fade (`3.0` to `3.6 s`), with text-only fallback when an icon is missing. Captures inspected in `build/validation/h1/` (`switch-1-1080p.png`, `switch-2-1080p.png`, `switch-3-1080p.png`, `idle-fade-1080p.png`, `switch-1-1440p.png`, `missing-icon-1080p.png`, `drill-1080p.png`).
- H2 (in-game armor shield icon): `tools/skins/extract-hud.ps1` now extracts `TX_UI_HUD_Shield_ChannelPack` into `ui/hud/frames/armor_shield_outline.png` and `armor_shield_fill.png`. `IngameHudData` carries `ArmorType` (`none`, `light`, `heavy`) from `DrillRound::armor_max()` and `OnlineSession` `duels.json` `loadoutArmor`, keeping heavy shield damaged to 20 green (`#22FFC5` / `#2F8871` from `ArmorHUDElement_CharacterHUD_Standard`) and centering the armor value inside the shield at 1080p and 1440p. Captures inspected in `build/validation/h2/` (`heavy-50-1080p.png`, `heavy-20-1080p.png`, `light-25-1080p.png`, `none-0-1080p.png`, `heavy-50-1440p.png`).
- H3 (per-round kill banner tier in online modes): `OnlineSession` now resets `kill_streak_` on snapshot `generation` changes and counts kills per round instead of using a 3 s window, covering all banner families and kill sounds. Checks: Debug build, `aimval_tests.exe -tc="Online kill banner tier*"` (1 test case, 26 assertions passed), and `tools/check.ps1 -Fast` (23/23 fast ctests passed).
- H4 (top bar layout, team score boxes and portraits): Implemented the symmetric top-center HUD bar in `apps/client/ingame_hud.cpp` and `apps/client/ingame_hud.hpp` using UMG coordinates from `GameInfoHUD_Content_v2`, `TimerHUDElement_v2`, `TeamScoreHUDElement_v2`, `TeamParticipantsWidget_v2`, and `PlayerParticipantWidget_v2`: center timer plate, ally green and enemy red translucent angled score boxes, team portrait bars with white/dark status lines, center ornaments, and wing lines. Extracted `ui/hud/frames/healthbar.png` and `ui/hud/portraits/{jett,neon,chamber,kayo,bot}.png` via `tools/skins/extract-hud.ps1` into `assets-local/`. Wired `ally_portraits` and `enemy_portraits` in `DrillSession::presentation()` and `OnlineSession::presentation()`, including `drill_enemy_portrait_count()`. Checks: Debug build (`aimval`, `aimval_tests`), `aimval_tests.exe -tc="*H4*,*ability bar*,*D8*"` (13/13 passed, 307 assertions), `node tools/parity/check.mjs` (pass). Captures inspected in `build/validation/h4/`: `solo-duel-1080.png`, `solo-duel-1440.png`, `drill-bots-6.png`, `drill-bots-4.png`, `drill-bots-1.png`.
- H6 (server `maxLoadedMaps` and `mapBusy`, lobby retry and ready preservation): `smoke-net.mjs build/dev` measured Ascent (1,754,374 triangles) at `440056 KiB` (~430 MiB) server peak RSS. Raised default `maxLoadedMaps` in `apps/server/main.cpp` from 1 to 6 (~2.58 GiB, ~3.01 GiB with 1 staging slot, under the 4 GB cap). `MapCache::load` now throws `net::MapBusy` (non-staging) when all slots are held by open rooms; `Rooms::admin` returns `RoomError::mapBusy` (2); `tools/server/rooms.mjs` maps it to `MAP_BUSY`; `services/lobby/lobby.mjs` retries `create` once after `launchRetryMs` (250 ms), maps `MAP_BUSY` to HTTP 503 `"Another match is using the server's map slots. Try again in a moment."`, and preserves both players' `ready` state on server errors (only revision bumps clear ready). Checks: `aimval_tests.exe -tc="*mapBusy*,*server*"` (7/7 cases, 10160 assertions), `node --test "services/lobby/test/*.test.js"` (22/22 passed), `node tools/server/smoke-lobby.mjs build/dev` passed, `tools/check.ps1 -Fast` (23/23 fast ctests passed).
- H6 deploy steps (lead runs after Ryan approves; live server and lobby were not modified): (1) run `powershell -NoProfile -ExecutionPolicy Bypass -File tools/server/build-linux.ps1` and `tools/server/deploy.ps1 -ServerId <id> -Uuid <uuid> -Port <port>` to deploy the new `aimval_server` binary; (2) add `"maxLoadedMaps": 6` to `aimval-server.json` in Pelican Files and restart if needed; (3) deploy updated `services/lobby/lobby.mjs` and `tools/server/rooms.mjs` to `/opt/aimval` on `minecraft-server` and restart the lobby systemd unit.
- H7 (lobby roster names): proved with `build/validation/h7/before-fix.png` that `.duel-seat-name` (`display: flex; min-width: 0; overflow: hidden;` without `flex: 1`) hid the bare text node beside `.duel-swatch` in RmlUi 6.1. Wrapped the name and `" (you)"` in `<span class='duel-seat-label'>` in `game/screens/player_screens.cpp` and gave `.duel-seat-name` `flex: 1` and `.duel-seat-label` `flex: 1; min-width: 0; overflow: hidden; white-space: nowrap; text-overflow: ellipsis;` in `game/screens/documents/duel_lobby.rcss`. Inspected `build/validation/h7/before-fix.png`, `after-fix.png` (`HostAlice` and `Player (you)` visible), and `after-fix-rename.png` (`AliceRenamed` updated on lobby poll).

## Dev install content on 2026-12-04

- The signed Dev release includes the Duel HUD, all eight Prelude and Kuronami Vandal variants, eleven map skyboxes and 300 configured ambience clips. Publish reads the generated runtime assets from the signing PC and encodes ambience as deterministic Ogg Vorbis. Installed launchers include signed overrides in the import cache key and the importer builds skin packs inside the installed content root.
- The installed Duel smoke uses a pinned Git archive, performs two clean signed installs, verifies skin packs and HUD hashes, joins a PvP match through the launcher and captures a Gold bot Solo Duel with the installed Prelude skin and an ambience trace. Pelican deploys the tracked rulesets beside the server binary, including the loadout rules needed by Solo Duel.

## Overnight integration on 2026-12-04

- Integration checkout `dev`, baseline `a7e32f9`. `123b1e4` adds the shared Escape overlay and revisioned lobby settings. Party edits validate before mutation, roster changes clear stale ready state, and a stale asynchronous launch ends its unpublished room. Both menu backends expose host settings, kick and Copy invite. The lobby polls every 500 ms.
- The combined service contract is game UDP AV12, lobby HTTP v2 and admin UDP AV3. Freeze and fight limits carry 32-bit 128 Hz tick counts with an authored-default sentinel. Deployed together on 2026-12-04: game server `807e531` through `tools/server/deploy.ps1` (Linux smoke passed with 0 late ticks), lobby files, `StateDirectory` and the 2048 byte nginx body limit on `minecraft-server` (backup in `/home/ubuntu/backups/aimval/`), and Dev `0.1.0-dev.c4a58b3fa7c9`. A two-client hosted Duel on that stack is still untested.
- Dev publishing: the `AimVal Dev sync` scheduled task (S4U, every five minutes) runs `tools/release/sync-dev.ps1` from this checkout and skips while a game runs. `AIMVAL_IGNORE_GAME=1` lets an owner-approved publish run with a game open. Shipping launchers accept only `--play` and `aimval://` links, so an installed copy updates by opening the launcher window.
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

## Branch cleanup and KAY/O face merge on 2026-12-04

- `main` is the only branch. Every worktree and old branch was removed after its work was merged or integrated (the D9 to D14, opponent skin and Duel polish tips landed through `123b1e4` and `b27dadf`; the VP map effect retry was rejected).
- `work/grenadier-effects` merged at `783dd71` with fix `71749cd`. With `assets-local/content/agents/kayo.pack` and `assets-local/agent-effects/kayo-face.json`, KAY/O draws the local Grenadier body and the source visor mesh with per-state flipbooks (idle, fire, ADS, ADS fire, hit react; hidden on death). Without them, the stock KAY/O keeps the face projected onto its visor triangles. `aimval_import --agent-rig` writes the local body to `assets-local/content/agents/kayo.pack`.
- Checks: Dev build, 20 agent and KAY/O test cases (647 assertions), and offscreen captures of every face state on both paths in `build/validation/merge-kayo-fix2`.
- Open: `vfx Kuronami Vandal exposes equip, reload, fire and inspect effects` fails at `apps/tests/render_vfx_tests.cpp:286` because `228aff1` and `3844876` hand-tuned the Kuronami `muzzle-flash` without `axis`, while `tools/skins/lib/ninja-vfx.cjs` and the test still expect `axis: x`. Pick one and align the other two.

## Connecting screen and map-ready gate

- Room joins now show `loading.rml` with only "Connecting to room..." and the room map cover. The online and duel lobby UI is hidden while the room and map load.
- The client starts the map pack load beside the lobby and terrain work, reuses a loaded `StaticMap` for a rematch on the same map, and logs `Room <code> ready in <ms> ms (map <id>)`.
- The in-game draw path keeps the loading screen until the server reports a round, so a player is not revealed before every seat has acknowledged its map load. The server's existing `mapReady_ == 3` gate remains the authority.
- Loopback Ascent on the same PC: Debug client room ready 74596 ms, server collision 34674 ms (1754374 triangles). Release client room ready 9888 ms. The Release client reached Scene 11 in the captured match.
- Captures: `build/validation/connecting/connecting-copy.png` and `flow-ready.png`. The generic `capture-menus.ps1` PrintWindow returned white for this D3D screen; the inspected capture used CopyFromScreen with a nonactivating raise.
- Audio research: `docs/AUDIO_LOAD_SPAWN.md`, extracted clips in `assets-local/media/audio/match-flow/`. `Set_State_Music_Spawn_Into_Map` media 468014303 starts with the loudest transient, the likely first-spawn sci-fi noise.

## H5 survivor movement after Duel kill on 2026-12-04

- `DuelRoom::step`, `fire`, `finish_tick` and `continuing_burst` (`engine/net/src/duels.cpp`) now keep the living player moving, looking, switching weapons, reloading and firing tracers (with no hit or damage processing) through `death` and post-elimination `result`. The dead player stays still, and `timeout`, `skipped` and `paused` keep their existing freeze behavior.
- `OnlineSession::predict` and `OnlineSession::step` (`apps/client/online_session.cpp`) match server movement and weapon gating across every `DuelPhase`, so client prediction agrees with the server until the next `freeze` spawn. `DuelBot::input` (`engine/net/src/duel_bot.cpp`) keeps moving while alive after an elimination.
- Checks: Debug `duel_round.cpp` (29 test cases, 4855 assertions, including `Duel survivor keeps moving through death and result until next freeze`), `tools/check.ps1 -Fast`, Release `tools/server/smoke-duel.mjs` (PvP and Solo, 2 rounds each), and a two-client loopback Solo Duel capture sequence at `0.2 s`, `0.6 s` and `1.0 s` into the death camera (`build/validation/h5/death-0.png`, `death-1.png`, `death.png`) showing the KAY/O survivor walking forward during the victim's death camera.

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

## History

Dated records (movement, visual parity, D1 to D14, M8 to M10, services, state on 2026-12-02) are in [HANDOFF_HISTORY.md](HANDOFF_HISTORY.md).
