# Overnight run 2026-12-03

The build plan for one unattended night on AimVal as a whole. Duels design details stay in [DUELS_POLISH.md](DUELS_POLISH.md) (items D1 to D14). This file sets the order, the contracts that come first, the AimVal-wide items, the checks and what waits for Ryan. Every item follows the all-modes rule in [SPEC.md](SPEC.md): a feature, content or presentation change lands in drills, Creator play, solo and online Duels and PvP rooms at once, unless it makes no sense in a mode and the change notes say why.

## Before the run

- Read DUELS_POLISH.md, [NETCODE_DUELS.md](NETCODE_DUELS.md), the Features section of SPEC.md and [HANDOFF.md](HANDOFF.md).
- Run `git status` and `git log -5`. Other agents commit to this checkout; never check out over their dirty files.
- Baseline: `cmake --build --preset dev` and `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1 -Fast`. Write any failure that predates the run into HANDOFF.md before changing code.
- Run `node tools\game-guard.mjs` before every app launch. Captures run on the secondary monitor with game audio muted and never use Ryan's mouse, keyboard or focus.

## Run rules

- One worktree per worker (`tools\worktree-setup.ps1`), split by the file owners below. Merge each verified worker into `main` as soon as it finishes, copy its captures out, then remove its worktree, folder and branch.
- `apps/client/frame_loop.cpp` is touched by several items. Only one worker edits it at a time, in run list order.
- Implementation workers build and run only the unit tests they touched. A test worker on a cheap model runs everything else: `tools\check.ps1 -Fast`, `ctest --preset dev -L slow` after a change to `engine/sim`, movement, collision, netcode or traces, smoke runs, netbot matrices, captures and the inspection report for each capture. The final full `tools\check.ps1` on the merged tree also goes to a test worker, and the lead reads its report.
- Every A/B choice sits behind a switch, and the lead picks from the measurement.
- Never push, publish Dev, deploy the lobby service or restart a service unless the run prompt says so. Without that, D1 stops at a local install check and the deploy steps go on the morning list.
- Never start VALORANT, the Riot Client or Vanguard.
- A blocked item gets its blocker and evidence in HANDOFF.md, and the worker moves to the next item. Nothing waits for Ryan overnight.
- This repo is public: no model or provider names, no private paths.

## File owners

| Worker | Items | Files |
|---|---|---|
| Net | A1 to A4, D3, D6, server side of D7, D14 | `engine/net`, `apps/server`, `apps/netbot`, `tools/server` |
| Lobby | Lobby side of A1, A2 and M1, D10 | `services/lobby` |
| Online client | P1, client side of D7, D8, D9, D11, M2 | `apps/client/online_session.*`, `apps/client/drill_session.*`, `apps/client/drill_audio.*`, `frame_loop.cpp`, `engine/audio`, `apps/client/overlay.*`, `docs/MODES.md` |
| Menus | Client side of M1, D10 and D11 screens, combat report screen | `game/screens`, `apps/client/menus.*` |
| Render | D4, D5, combat report assets | `engine/render`, `tools/skins`, `content-src` |
| Safety | V1 | `engine/platform`, `engine/input`, `engine/latency`, `apps/launcher`, `apps/setup`, `apps/installer_common`, `game/services/valorant_import.cpp`, `tools/check.ps1` |

## Workers and audits

- Worker models: the lead's private routing rule for overnight runs sets the order of models, from best to last. A worker moves down one step only when the current model's usage is out, never for speed or cost. Every new item starts again at the top of the order, and the lead checks the usage of the higher models before each launch, so the run goes back to the best model as soon as its usage returns. The same rule names the cheap test models, so implementation usage goes to code.
- Audit gate: after each numbered item merges, a separate reviewer at high effort, the strongest model the lead has and never the worker that built the item, audits the diff, the checks and the captures against the item's Done line, the D item it implements and the all-modes matrix from P1. The lead fixes or re-delegates every confirmed finding, and the next item in that track starts only after the audit passes. The audit result goes into HANDOFF.md under the item.
- A worker commits after each finished item, so a usage limit never loses work. Before re-delegating after a limit, the lead checks the stopped worker's worktree for commits and reports.

## Run list

Items run in this order within each track. Track 2 runs in parallel with track 1 because the files do not overlap.

| Step | Item | Track | Owner |
|---|---|---|---|
| 1 | A1 Protocol versions | 1 | Net, Lobby |
| 2 | A2 Session lifecycle | 1 | Net, Lobby |
| 3 | A3 Event wire format and packet budget | 1 | Net |
| 4 | A4 Scene state machine and scene lists | 1 | Net |
| 5 | P1 All-modes parity: shared presentation, matrix and check | 1 | Online client |
| 6 | D1 local part (versions in the client, local install check) | 1 | Online client |
| 7 | D1b Own skin in Duels | 1 | Online client |
| 8 | D2 and D3 Website scenes, deck, sides, session length | 1 | Net |
| 9 | D4 KAY/O tints on the existing models | 1 | Render |
| 10 | D5 on the existing gait and gun path | 1 | Render |
| 11 | D6 Opponent sync, buffering, sight checks, minimap | 1 | Net, Online client |
| 12 | D7 Combat events and feedback | 1 | Net, Online client |
| 13 | D9 first slice: volume, own cues, enemy gunfire and footsteps | 1 | Online client |
| 14 | D8 Death and transition with combat report data | 1 | Online client |
| 15 | D11 basic overlay (Settings and Leave) | 1 | Menus |
| 16 | D10 Lobby and host settings | 1 | Lobby, Menus |
| 17 | D14 Reconnect and leave | 1 | Net |
| 18 | D12 Flag scene and skip vote | 1 | Net, Menus |
| 19 | D13 Stats and history | 1 | Net, Menus |
| 20 | D11 host tools: map change, pause, back to lobby, end session | 1 | Net, Menus |
| 21 | D9 announcer and spatial reference work | 1 | Online client |
| 22 | D5 extracted rigs and every tint capture of D4 | 1 | Render |
| 23 | M2 Network RTT next to Client FPS | 2 | Online client (overlay only) |
| 24 | V1 VALORANT coexistence | 2 | Safety |
| 25 | M1 Duels panel on the main menu | 2 | Menus, Lobby |
| 26 | D8 combat report screen, 1:1 from the game's HUD assets | 2 | Menus, Render |

Steps 1 to 15 plus M2 are the first friend test slice on one map. Steps 16 to 22 run if time is left.

## P1 All-modes parity

Ryan (2026-12-03): every mode feels the same in every feature that makes sense there, movement, sounds, HUD, viewmodel, effects and settings included. This also covers every feature added later.

- Shared presentation: drills and online sessions feed one presentation step (HUD values, crosshair movement and firing error, hit feedback, shot effects, kill banner, `DrillAudio` cues, weapon slots and per-slot skins, result recording) instead of the two copies in `frame_loop.cpp` (drill branch `:1113` to `:1236`, online branch `:1237` to `:1330`). A new feature lands there once and reaches every mode. D7, D9 and D13 build on this step instead of adding online-only code.
- Matrix: `docs/MODES.md` lists every player-facing feature (the rows of `docs/parity/parity.json` plus every Settings control) against drills, Creator play, solo Duels, online Duels and PvP rooms, each cell shared, missing (with the item that adds it) or not applicable with the reason. Every audit gate checks the item against it, and a new feature adds its row.
- Check: a ctest drives a drill and a solo Duel with the same short action script (walk, run, jump, land, crouch, reload, switch weapons, fire, hit) and compares their presentation logs. Both must show the same cue names, HUD fields and effect kinds, except the matrix's not-applicable rows.

State at `e3ce3bd`, checked in code:

| Feature | Drills | Online Duels and PvP | Item |
|---|---|---|---|
| Movement rules | `data/rulesets/upstream.json` | Same file, built in (`engine/net/CMakeLists.txt:7`) | Shared |
| Landing shake, viewmodel bob, sway and aim springs | Yes | Yes (`online_session.cpp:409`, `:466` to `:500`) | Shared |
| Map ambience | Yes (`frame_loop.cpp:961`) | Yes (`:943`) | Shared |
| Step, land, reload and equip sounds | `DrillAudio::step` (`drill_audio.cpp:66` to `:110`) | Own fire sound only (`frame_loop.cpp:1252`) | P1, D9 |
| Crosshair movement and firing error | `drill->crosshair` (`frame_loop.cpp:1138`) | ADS and scope only (`:1271`) | P1 |
| Hit feedback, tracers, decals, kill banner | `:1139` to `:1152` | None | P1, D7 |
| Health and armor | From the round | Health fixed at 100, no armor (`:1281`) | D7 |
| Weapon slots with per-slot skins | Three slots (`:962`, `:1129`) | The lobby weapon only | D7 |
| Results and history | Results screen and `drills.sqlite3` | None | D13 |
| Video settings, Valorant lighting, skybox, AA and AF, Client FPS | Renderer wide | Renderer wide; the matrix confirms 3P agent models follow the lighting toggle | P1 |
| Agent abilities and flash blindness | Jett, Neon, Chamber and flash drills | Not applicable: Duel players are KAY/O with no utility | |

## Contracts

### A1 Protocol versions

As D1 in DUELS_POLISH.md: separate versions for the lobby HTTP API, the game UDP protocol (`AV2`) and the admin protocol (`AV1`, `tools/server/rooms.mjs:4`), returned by `health` and checked by the client before a map download or token request. Test each old and new pairing once.

### A2 Session lifecycle

- The game server owns the session. Seats are the lobby tickets, so a seat survives a reconnect. A map generation counter changes on every map load.
- The lobby entry stays alive for the whole session, Unlimited and rematch included. The lobby renews it from the game server's status instead of the fixed 180 s lease (`lobby.mjs:18`).
- The admin `exists` probe becomes `status`: active, map generation and per seat wins, losses and draws. The M1 leaderboard reads these counters, so results never come from a client.
- Reconnect, leave and host transfer as D14. Host transfer happens only in the lobby.
- Tests: both players dropping, reconnect from a different endpoint, solo bot teardown, lobby renewal past 180 s.

### A3 Event wire format and packet budget

- New stance and weapon fields go into the existing acked snapshot deltas. Grounded, vertical velocity, crouch and pitch already ship.
- Outcome and control events (shot, hit, kill, phase change, pause, vote, flag) carry a monotonic ID, tick and scene generation, with their own ack, bounded resend, dedupe and a full state resume. Short-lived shot and Foley events carry an expiry, so a late resend does not replay an old sound.
- Budget per room at 128 Hz: `seal` throws above 1,024 bytes (`transport.cpp:135`), and the movement delta mask has 64 bits shared by both seats. A test encodes the worst case (both seats, full deltas, a burst of events) and asserts it fits.
- Tests: dropped baselines, event loss, reordering and duplicates.

### A4 Scene state machine and scene lists

- One server transition table: waiting, loading, freeze, fight, death, result, paused, complete. Loading waits for map-ready acks from both clients with a capped wait and keeps the previous map on failure. A map change commits only after both clients loaded it.
- Death to the next freeze is 256 ticks (D8). Pause stops the fight, freeze and death deadlines. A simultaneous kill is a draw, and an environmental death counts for the other player.
- Skip votes belong to one scene and close at its result. A committed skip has the reason skipped, no score change and counts as one played scene.
- Scene lists are revisioned and keyed by stable website ID. They are fetched off the 128 Hz loop, the last valid revision is kept, and the swap happens at the next draw. The active scene stays pinned through its result and any flag. One invalid scene is skipped and logged instead of failing the whole list, and each scene is validated against the loaded map (spawn capsules, kill volumes, separation).

## AimVal-wide items

### M1 Duels panel on the main menu

Ryan wants Duels to have its own spot on the main menu instead of only the Online toolbar button.

Layout (`game/screens/documents/lobby.rml`, `player.rcss`):

- `.content` becomes a row: the existing library column (error banner, maps, filters, drill grid) on the left and a `#duels` panel on the right, 420 px wide at 2560x1440, full content height, `es-panel` with an `es-line` left border and its own vertical scroll.
- The drill grid keeps four columns at 2560 and equal left and right gaps (UI hard ban 14).
- Panel sections from top to bottom, each with one short sentence-case title and nothing under it:
  - Duels: Map select (the 11 maps plus Random), Weapon select (each weapon plus Random from tier, as D7), Bot rank select for solo. Buttons Host duel (primary) and Solo duel in one row at the same height. Code input (6 characters, uppercased) with a Join button at the same height.
  - Open lobbies: a Refresh button on the title row, then up to 8 rows with map thumbnail, map, weapon, player count and Join, scrolling inside the list. Empty state "No open duel lobbies". On failure "Lobby service unavailable" inside the panel, never in the global error banner.
  - Stats: two columns, Players and Bots, with rows Scenes, Won, Win rate, Reaction and Time to kill (ms).
  - Leaderboard: top 10 by wins with rank, name, wins, losses and win rate. Your own name has the `es-red-wash` row. "Leaderboard unavailable" when the lobby response has no leaderboard.
- The Online toolbar button stays for PvP rooms and Servers.

Behavior (`game/screens/player_screens.cpp`, `apps/client/menus.*`, `apps/client/frame_loop.cpp` party polling at about lines 754 to 826):

- While the main menu is shown and the window is focused, the client sends one `{op:list}` every 5 s. Refresh sends at once and restarts the timer. One request is in flight at a time.
- A refresh rewrites only the panel's list, stats and leaderboard elements. It never rebuilds the drill grid and keeps the select values, the code input and the scroll position.
- The Map, Weapon and Bot rank choices live in Menus state, survive the `update_lobby` rebuild and are saved with the player settings.
- Host duel opens the existing duel lobby screen. Leaving that lobby returns to the main menu when it was opened from the panel.

Lobby service (`services/lobby/lobby.mjs`):

- `list` adds `leaderboard`, so one request every 5 s covers both. 12 requests a minute stay well under the party route's 120 per minute.
- Totals are kept per display name from the A2 `status` counters and written atomically to `leaderboard.json` in `$STATE_DIRECTORY`. The systemd unit gains `StateDirectory=aimval-lobby`, since `ProtectSystem=strict` blocks other paths. Solo bot rooms do not count.
- Node tests cover the leaderboard, persistence across a restart and the `list` shape.

Local stats: a `duel_rounds` table in `%APPDATA%\AimVal\drills.sqlite3` through `DrillHistory` (`engine/sim/src/drill_history.cpp`), one row per session and scene (D13), with the opponent kind.

Done when captures at 2560x1440 and 1920x1080 show the panel with listed lobbies (local lobby service with test entries), the empty state and the unavailable state, with equal gaps and equal button heights, and a 30 s run shows the list updating without the drill grid or selects resetting.

### M2 Network RTT next to Client FPS

- The label is `Network RTT`, Riot's name for the stat ("Network Round Trip Time (Network RTT)", Gameplay Consistency Update 2). Riot does not publish the overlay text, so the line copies the Client FPS style: `Network RTT: 24 ms` under `Client FPS: 240` in `apps/client/overlay.cpp`.
- Shown in every online session (online and solo Duels, PvP rooms). Drills and Creator play have no server, so the line is hidden there.
- Measurement: each input packet has a sequence (`client.cpp:153`), and each snapshot header's `ack` is the newest input sequence the server received (`rooms.cpp:466`). The client stores the steady clock send time of each sequence in a 256 entry ring, and each snapshot with a newer ack gives one sample. The display is the median of the last second, updated twice a second. A sample includes up to one server tick (7.8 ms) of waiting, which the docs state.
- Packet loss from snapshot sequence gaps over the last 5 s, shown as `Packet loss: 0.4%` when the setting is on.
- Settings, Video, Stats: Network RTT (default on) and Packet loss (default off).
- Tests: a net test with a fake clock and scripted acks gives the expected RTT and loss.

### V1 VALORANT coexistence

Ryan wants players to never worry about AimVal next to VALORANT: open at the same time, or setup downloading while VALORANT runs. Riot publishes no allowlist, so no check can prove Vanguard safety. The bar is that AimVal behaves like an ordinary user-mode game and never touches Riot's files, processes or drivers.

Code audit on 2026-12-03:

| Finding | Evidence | Change |
|---|---|---|
| Setup and launcher never read or write the VALORANT install; content comes from the open-aim mirror | `apps/installer_common`, [DISTRIBUTION.md](DISTRIBUTION.md) step 4 | Keep. The static guard below locks it in |
| No drivers, DLL injection, process memory access, global hooks, `SendInput`, timer resolution or power plan calls | Repo search of `apps`, `engine`, `game`, `services` | Keep. Static guard |
| Window title and executables say AimVal | `engine/platform/src/module.cpp:80` | Keep |
| Settings import reads `%LOCALAPPDATA%\VALORANT\Saved\Config` with `std::ifstream`, after a process snapshot check that VALORANT is not running | `game/services/valorant_import.cpp:252` to `:320` | Open each file with `CreateFileW`, `GENERIC_READ` and `FILE_SHARE_READ \| FILE_SHARE_WRITE \| FILE_SHARE_DELETE`, read into memory, close at once. Never write under a Riot path |
| Raw mouse uses `RIDEV_NOLEGACY` and the cursor is clipped only while AimVal is focused, released on focus loss | `engine/input/src/module.cpp:13`, `:88` | Keep. Add a test that focus loss and minimize release both |
| The game thread runs at `THREAD_PRIORITY_ABOVE_NORMAL` for the whole session, focused or not | `apps/client/frame_loop.cpp:357`, `engine/platform/src/module.cpp:160` | Drop to normal while AimVal is not the foreground window |
| Rendering runs at full rate when AimVal is visible but not focused; it only sleeps 50 ms per frame when minimized | `apps/client/frame_loop.cpp:1340` | Background cap below |
| Reflex sets NVAPI sleep mode on AimVal's own D3D device; no driver profile writes | `engine/latency/src/module.cpp:29`, `:55` | Turn the sleep mode off while unfocused |
| Developer extraction scripts read the paks on Ryan's PC and check for a running game only at the start | `tools/skins/extract-demonstone.ps1:5`, `tools/audio/extract-map-ambience.ps1:1`, `tools/render/extract-map-skyboxes.ps1:1` | Open paks with read sharing that allows write and delete, stop if the game starts mid-run, and keep these tools out of the shipped manifest |

Work:

- Background mode, using Valorant's setting names: Limit FPS in background (default on) and Max FPS in background (default 30). While AimVal is not the foreground window it renders at that cap, drops thread priority to normal and turns the Reflex sleep mode off. An online session keeps its 128 Hz network tick while rendering is capped.
- Launcher and setup: while `VALORANT-Win64-Shipping.exe` runs, automatic update downloads and `aimval_import` wait until it closes, with one line "VALORANT is running. Updates wait until it closes." and an Update now button. Downloads and the import always run in Windows background mode (`THREAD_MODE_BACKGROUND_BEGIN` for download threads, `PROCESS_MODE_BACKGROUND_BEGIN` for the import process).
- Static guard in `tools/check.ps1` over `apps`, `engine`, `game` and `services`: fail on `OpenProcess`, `ReadProcessMemory`, `WriteProcessMemory`, `VirtualAllocEx`, `CreateRemoteThread`, `SetWindowsHookEx`, `SendInput`, `keybd_event`, `mouse_event`, `timeBeginPeriod`, `NtSetTimerResolution`, `PowerSetActiveScheme`, `NvAPI_DRS_`, `RIDEV_INPUTSINK`, and a write to any path containing `Riot Games` or `VALORANT`. The only allowed process API is the `CreateToolhelp32Snapshot` check in `valorant_running`. The release manifest check fails on any `.sys` file or developer extraction tool.
- File share tests: a ctest proves the import's handle does not block another process from renaming or deleting the file, and that a file held with exclusive sharing fails the import with a clear message.
- Done when the guard and tests pass, a capture shows the background cap (frame time log with AimVal unfocused on the secondary monitor), and the launcher shows the waiting line against a neutral stand-in process (such as `aimval-coexistence-stand-in.exe` via `AIMVAL_COEXISTENCE_WATCH` in test or distribution-test builds) built from a copy of a harmless test executable.

## Morning list for Ryan

- Publish Dev and deploy the lobby service (D1), unless the run prompt allowed the run to do it.
- The friend test on the first slice (steps 1 to 15 and M2), with the Done lines of those items as the checklist.
- VALORANT next to AimVal: AimVal open in the background on the second monitor while VALORANT is in the Range, comparing VALORANT's Client FPS and Network RTT with AimVal closed and open, then the same during an AimVal update.
- The combat report against Valorant's own death screen. If no reference capture was found, a 2560x1440 capture of a Valorant death screen.
- The audio listening pass for footstep side and height and announcer fit.

## Report

For each item the lead writes into HANDOFF.md: the commit, the checks run and their result, capture paths, and anything left open with its evidence. The run ends with the full `tools\check.ps1` on the merged tree.
