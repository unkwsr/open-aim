# Duels polish

Written 2026-12-03 after Ryan's first human Duel test with a friend on Dev `0.1.0-dev.354272c1da30`.
It extends [NETCODE_DUELS.md](NETCODE_DUELS.md) and the Duels entries in [DECISIONS.md](DECISIONS.md).
Where this file and those disagree, this file wins for Duels. Ryan's answers are in Decisions at the end.
The build order, the contracts that come first and the AimVal-wide items are in [OVERNIGHT_2026-12-03.md](OVERNIGHT_2026-12-03.md).

## Playtest findings

Each cause was checked against the code at `ecb3c46` or against the live hosts on 2026-12-03.

| What Ryan saw | Cause | Evidence |
|---|---|---|
| Host and lobby browser menus missing | The Dev build he played predates the lobby, and the deployed lobby service has no lobby routes | Dev is `354272c` (18:06); the lobby UI landed in `4f66c8d` (19:10). `build/github-dev/published.txt` does not exist, so `sync-dev.ps1` has not published since. `/opt/aimval/services/lobby/lobby.mjs` on `minecraft-server` is dated 16:48 UTC and has no `/aimval/lobby/party` route |
| Website scene positions not used | Nothing copies website scenes to the game server | The website stores 311 scenes in `/var/lib/bambooz-dashboard/duels/<map>.json` on `minecraft-server` (94 placed by Ryan, 217 agent drafts, 0 marked Approved). The Pelican volume on `noodleserver` has only the agent drafts `data/duels/<map>.draft.json` from 09:42, and `start.sh` runs `--dev-duel-drafts`, so `load_duel_setups` falls back to the drafts (`duel_setup.cpp:95`) |
| Opponent is a red blob facing backwards, holding no weapon | The Dev build draws the opponent as hitbox primitives | Agent models online (`4f66c8d`) and the facing fix (`5a5e045`) are on local and GitHub main but in no published build, and no human match has run them |
| Own first-person gun showed the default skin | Not proven yet | The own viewmodel reads the Collection for the lobby weapon (`frame_loop.cpp:846`, present since the first commit), so the code path exists. D1b reproduces it on the installed build |
| Opponent pops in after they are already peeking | Server visibility culling uses one eye-to-eye ray on the current tick, and the client snaps on reveal | `duels.cpp:72` and `:156` drop the opponent from the snapshot unless `duel_visible(eye, eye)` passes. A visible shoulder, legs or gun does not count. `client.cpp:79` has no previous sample after a reveal, so it draws the latest position with no interpolation. Riot's prototype had the same problem: one ray to the actor's center "was too pessimistic and caused pop-ins at corners and doors" ([Riot, Fog of War](https://www.riotgames.com/en/news/demolishing-wallhacks-valorants-fog-war)) |
| No audio | The online path plays only the local fire cue and map ambience | `frame_loop.cpp:1252` and `:866`. No footsteps, enemy gunfire, hits, kills, reload, equip or round cues. Snapshots carry movement only, so the client cannot know when the enemy fires |
| No first-person death, the view freezes until the next scene | Snapshots carry no health or death event, and the server stops moving both players in the result phase, then teleports them | `duels.cpp:43` starts the next round straight from the result deadline. The HUD hardcodes `h.health = 100` (`frame_loop.cpp:1281`) |
| Scenes do not loop endlessly | The match ends at first to 7 | `data/rulesets/duels.json` `targetScore: 7`. Selection is weighted random that skips the last two scenes |
| Armor missing from the HUD | The online HUD never sets armor | The server applies 25 or 50 armor from `duels.json`, but only the drill path writes `h.armor` |

Other gaps found in the same code:

- The online opponent passes `stand` as its base motion (`frame_loop.cpp:1315`), and the shared agent renderer turns that into walk, run and crouch walk blends from the speed between frames (`agent_renderer.cpp:117` to `:145`). It also draws the stock gun when `weapon-<id>.pack` exists (`agent_renderer.cpp:283` to `:295`, `:431`). The rig has only `stand`, `crouch`, `walk`, `run` and `crouchWalk` clips (four directions, armed and ADS variants) and no jump, fall, land, fire, reload, equip, switch, flinch or death clips.
- Opponent yaw comes from the latest snapshot without interpolation, and pitch is not used, so the body never aims up or down.
- Tracers, impact decals, hit bursts, the headshot sprite and the kill banner run only in drills (`frame_loop.cpp:1142` to `:1152`). `frame.hud.hit` (`:1139`) and the kill banner (`:967`) are never set or created online.
- Only the lobby weapon exists online. Drills have `1`, `2` and `3` for primary, Classic and knife.
- The server's `fire()` reports only the target ID, not the hit zone, so headshot feedback and a damage report are impossible today.
- Remote interpolation keeps two snapshots and a 1 tick buffer (`client.cpp:69` to `:90`), so one late packet causes a visible stutter.
- Duel results live on the server only. Drills write local history and show a Results screen.
- Escape ends the match at once (`frame_loop.cpp:1067` to `:1070` calls `online.reset()`). There is no in-match menu.
- The server strips the opponent from every snapshot outside the fight phase (`duels.cpp:156`), so the killer vanishes the moment the round result starts.
- The minimap marks the opponent whenever they are in the snapshot (`frame_loop.cpp:1297`). Once the server always sends the opponent (D6), that would show them through walls.
- Online sets the mixer volume only when the local player fires (`frame_loop.cpp:1251`). Ambience starts before any volume is applied. Whether this explains the silent test is not proven.
- The client predicts zoomed movement with the aim button times `zoomMoveRatio` (`online_session.cpp:288` to `:291`), while the server uses `weapon_movement_ratio` on the weapon state (`duels.cpp:67`). They can disagree during zoom transitions; a prediction test has to show it.
- The client spread seed is fixed at 0 (`online_session.hpp:66`) while the server seeds each round (`duels.cpp:216`), so local shot prediction never matches the server's spread.
- Freeze accepts only mouse look (`duels.cpp:59` to `:62`): no ADS, scope or alternate fire before the fight starts.
- The lobby service supports host, join, rename, ready, poll and leave (`lobby.mjs`). It has no host settings change and no kick, and its request body limit is 512 bytes (`lobby.mjs:13`).
- The enemy highlight setting offers red and yellow only (`agent_renderer.hpp:20`). Valorant also offers purple.

## Target session

1. Online shows Host duels, Solo duels and Browse lobbies. Host duels opens the lobby in the screenshot.
2. The lobby shows both players as KAY/O in their chosen colors, the host's settings and a Ready button. Any host setting change clears both ready flags.
3. When both are ready, both clients load the map once. A short countdown starts the first scene.
4. Each scene: both players spawn out of sight at the scene's positions, and the minimap pulses your own spot and the enemy's rough area. Movement stays locked during freeze while mouse look, ADS and scope work. The fight runs until a kill or the time limit.
5. On a kill the victim sees a first-person death with the killer's info, the killer sees the death animation and kill banner, then a fade hides the teleport. About 2 s from kill to the next freeze.
6. The next scene comes from a shuffled deck, so every scene plays once before any repeats. Website edits apply from the next scene on.
7. Escape opens an overlay; the host's version also has map change, pause and back to lobby.
8. The session ends at the host's scene count (50, 100, 200 or Unlimited) or from the overlay. The summary shows the record and per scene stats with Rematch and Back to lobby.

## Work items

Each item lists what done means. Item order is the build order.

### D1 Delivery and version check

- Publish Dev from GitHub main with the lobby, agent and facing commits.
- Deploy the lobby service to `/opt/aimval` on `minecraft-server` and restart only `aimval-lobby`.
- Three separate protocol versions: the lobby HTTP API, the game UDP protocol (`AV8` today) and the lobby to game server admin protocol (`AV2` today, `tools/server/rooms.mjs:4`). The lobby `health` route returns all three. The client checks them before it downloads a map or asks for a token, and a mismatch shows "Update AimVal to join" instead of a broken menu.
- Test every old and new combination of client, lobby and game server once, and confirm the signed Dev manifest names the commit the installed launcher actually starts.
- Done when an installed Dev client on a second PC (or a separate install root) can host, list, join and ready a lobby against the live service, checked through the installed launcher's Play.

### D1b Own skin in Duels

- Reproduce on the installed Dev build: equip a Collection skin and chroma for the lobby weapon, start a Duel, capture first person.
- Find the cause with a check that separates it from the alternatives (skin pack missing from the install, weapon ID mismatch between lobby and Collection, the online load path skipping chroma or skin audio).
- Done when the installed client shows the equipped skin, chroma, VFX and skin sounds in a Duel, for each weapon slot.

### D2 Website scenes reach the game server live

- Every website scene plays: Ryan's and the agent drafts. The Approved flag does not gate play.
- The game server fetches a map's scenes from the website when a session starts.
- Saving on the website applies at once: the save notifies the game server, which reloads that map's scenes. A running session swaps in the new list at the next scene draw: new scenes join the remaining deck, deleted scenes leave it, moved scenes use the new positions.
- The game server keeps the last valid copy of each map's scenes on disk and uses it when the website cannot be reached. The live server drops `--dev-duel-drafts`.
- A scene that fails validation is skipped and logged with its ID. It does not take down the map.
- `aimvalFormat` stops forcing `rifle-heavy`, since loadouts come from the lobby.
- Done when a scene Ryan moves on the website during a running session spawns both players at the new position the next time it is drawn, shown in a capture from each side.

### D3 Scene deck, sides and session length

- Shuffle every playable scene of the map into a deck, play it through with no repeats, then reshuffle. The first scene of a new cycle never equals the last of the previous one.
- Sides are random but balanced in pairs: the first scene of each pair picks the attacker at random and the second reverses it, so attacker counts never differ by more than one.
- Host setting Scenes: 50, 100, 200 or Unlimited. Default Unlimited. `targetScore` goes away for Duels. Draws and skipped scenes count as played. The score fields widen from 16 to 32 bits (`duel_state.hpp:26`).
- Scenes are tracked by their stable website ID, not by list index, in the deck, in results and in flags.
- Edge cases with a defined result: one playable scene (it repeats), every scene removed mid-session (the session keeps the last valid list), a cold start with no valid list (the host sees "No playable scenes on this map").
- The HUD shows the running record and `Scene 37 / 100` (or `Scene 37`).
- Done when the seeded `duel_round` test draws 300 scenes on a 14 scene map with exact deck membership per cycle, no back-to-back repeat, attacker counts within one, the single-scene case and an edit in the middle of a cycle. The UDP smoke stays short.

### D4 KAY/O colors on both models

- Every Duel player is KAY/O (`content/agents/kayo.pack`) with no utility.
- Each player picks one of 8 colors in the lobby, and both players may pick the same color. The set is Valorant's own Glitched (internal `Vulcan`) team tints: Purple, Blue, Cyan, Green, Yellow, Orange, Pink, Red. All eight share one set of textures and differ only in the `Color Tint A` vector of each team material, so the values come from the `Factions_Vulcan_VisualDataSet` export. 1P and 3P values differ for teams 2, 6 and 7, so both are stored.
- The color tints the emissive mask at runtime through a shader constant, with no texture copies.
- First person: KAY/O 1P arms with the same tint. `content/viewmodels` has only Chamber, Jett and Neon arms, so KAY/O arms need extraction from the paks (`FP_Grenadier_S0_Vulcan_T{n}` materials).
- Third person: the opponent's model in the color they picked. The outline fresnel uses the viewer's own Enemy highlight color setting with Valorant's four options: Red (default), Purple (Tritanopia), Yellow (Deuteranopia) and Yellow (Protanopia), with the values from the game files.
- You see your own model in your color in the lobby preview.
- The color is part of the lobby seat and reaches the other client with the join.
- Done when captures show each of the 8 colors on 1P arms and on the 3P model under each of the 4 highlight options, and two clients each see their own and the other's pick on the installed build.

### D5 Opponent rendering and third-person animation

The opponent plays a proper third-person animation for every action, not a sliding stand pose.

- Snapshot state for animation: grounded, vertical velocity, jump start tick, crouch amount, walk held, ADS, scoped, firing, reloading, equipping, active slot and weapon. Pitch is encoded so the body aims up and down.
- Lower body: idle, walk, run and crouch walk in at least four directions per weapon class (rifle, pistol, sniper, knife), crouch enter and exit, jump start, in air, fall and land (soft and hard), all blended from interpolated velocity.
- Upper body: aim offset from yaw and pitch, ADS and scoped stance, fire with recoil kick per weapon class, reload, equip and weapon switch, knife swing.
- Reactions: hit flinch by zone and direction, death by hit direction and headshot (D8).
- Keep the existing gait path and the stock gun attachment, and feed them the interpolated velocity, crouch, pitch and aiming state instead of frame-to-frame position deltas.
- Source: KAY/O (`Grenadier`) 3P animation sequences extracted from the installed paks with the existing CUE4Parse tooling. The first step is a separate feasibility check that exports one jump and one reload clip onto `kayo.pack`'s rig and proves the bones match. The current upstream clips stay as the fallback for anything not extracted.
- Audit the agent packs for a 3P gun for every weapon a Duel can hand out, and keep the stock mesh when a skin's 3P mesh is missing.
- The opponent always holds a visible 3P weapon, with fire animation, muzzle flash and shell ejection on each enemy shot (needs D7 events).
- Opponent weapon skin: send skin and chroma in the lobby seat. The 3P skin mesh is a separate extraction per skin, so the stock 3P gun is the fallback.
- Done when a scripted netbot run (walk, run, strafe, crouch, crouch walk, jump, fall off a ledge, ADS, fire, reload, switch weapons, die) produces one capture strip per action on the other client, each matching the action with the body facing and aiming at the camera.

### D6 Opponent sync and minimap

Ryan chose to always send the opponent (no server-side hiding) because Duels are for trusted friends. Hiding with an early reveal can return if Duels go public.

- The server stops stripping the opponent from snapshots in every phase after the first spawn, so there is no reveal and no snap.
- The client keeps a ring of 32 snapshots, renders at the buffer delay, interpolates position, yaw (with wrap), pitch and crouch, and extrapolates at most 50 ms when packets are late. Network buffering setting with Valorant's names: Minimum 1 tick (Riot's stated target of one buffered frame), Moderate 2 ticks, Maximum 4 ticks. Riot does not publish its Moderate and Maximum values, so 2 and 4 are ours.
- The render buffer and hit rewind are one contract: each shot carries the displayed snapshot pair and fraction, the server rewinds to that time, and the rewind window (32 ticks, 250 ms today, `rewind.hpp:8`) is an explicit limit that covers the largest buffer plus RTT. Today `HitboxHistory::sample` silently uses current hitboxes when the shot time is outside the pair or history (`rewind.cpp:20`); it rejects or clamps with a logged reason instead. Render, prediction and rewind samples flush at a scene or map change.
- Own movement corrections snap at once, as Riot states Valorant does, instead of the 8 tick blend (`client.hpp:12`). The blend stays behind a switch for an A/B test.
- Always sending both players removes the bot's sight gate, because the bot reads `client.remote_view()` (`duel_bot.cpp:125`). Bot acquisition, minimap marking and first-sight stats all use one per-viewer sight check: sample points on head, chest and feet, the vision cone, range, glass and a linger time, run on the server for the bot and stats and on the client for the minimap.
- Minimap: the enemy shows only while they are inside your vision cone and in direct line of sight, as in Valorant. Cone angle, range and linger time come from the Valorant reference section.
- Scene start pulse: the minimap pulses your own spawn and a rough circle around the enemy's spawn area, so neither player is lost after the teleport. The server picks the circle's random offset once per seat and scene, so repeated packets cannot narrow the spot.
- Done when the netbot peek test at 0, 40, 80 and 150 ms with 2 percent loss shows the opponent on the holder's screen in every frame of a wide and a jiggle peek, with no position jump over 5 cm, and the minimap marker appears only in frames where the line of sight test passes.

### D7 Combat events and drill feedback parity

- Snapshots carry each player's health and armor. The HUD shows both, using the same health and armor plates as Valorant's bottom HUD.
- Armor follows the weapon, as `data/rulesets/duels.json` already sets it: 25 for Early (Classic, Ghost, Sheriff) and Mid (Stinger, Spectre, Bulldog, Guardian), 50 for End (Vandal, Phantom, Operator). When the weapon is random from a tier, the armor follows the weapon drawn.
- Weapons: the host picks one weapon or Random from tier. Both players get the same weapon each scene.
- Weapon slots like drills: `1` primary, `2` Classic, `3` knife, with the slot shown to the opponent (D5).
- Early tier puts the lobby pistol in slot 2 and leaves slot 1 empty, the way `DrillLoadout` already does (`drill_session.cpp:171`), so a Ghost round has no Classic. Classic alternate fire needs a shared weapon rule, because its `altFire` is null in `upstream-weapons.json`. Predicted weapon state (reload, zoom lock, freeze, switches) reconciles with the server like movement.
- A reliable event channel with the wire rules of the overnight contract (A3): shot (shot ID, shooter, firing slot, origin, direction, impact point, contact normal, surface), hit (shot ID, zone, damage, armor absorbed), kill (killer, victim, weapon and skin, headshot, killer HP and armor left).
- The server keeps the resolver's per-pellet hit zones and wall contacts (`hitscan.hpp:67`) through armor and round settlement instead of returning only a target ID from `fire()` (`duels.cpp:114`).
- Feedback follows Riot's split: the client predicts its own muzzle flash, tracer and a small impact spark at once (Patch 1.07), and the hit-confirm effect, hit sounds, damage and kill feedback wait for the server's hit event ("shot results are entirely server authoritative", Riot, The State of Hit Registration). Predicted effects are deduped against the server's shot ID.
- Clients reuse the drill code (`DrillShotEffects`): tracers, impact decals, hit bursts, headshot sprite, kill banner with the killer's skin family, hit and headshot sounds, the damage direction indicator. The enemy's tracers and decals come from server shot events.
- The online loop fills `frame.hud.hit`, the crosshair movement and firing error, and creates the kill banner like the drill path.
- Client zoom movement prediction uses the same `weapon_movement_ratio` as the server.
- ADS, scope and alternate fire (Classic burst) work online, including ADS and scope during freeze.
- Done when a two-client capture shows tracers and decals on both screens, the armor plate at 25 and at 50, and a headshot kill banner on the killer's screen.

### D8 Death and scene transition

- Victim: the camera pulls back and up along a collision-clamped ease-out path with zero roll and full color, pitches slightly down toward the death spot while layering client-only mouse look, hides the viewmodel and bottom HUD while keeping the top score/timer wings and minimap, draws the victim's own KAY/O body falling, and keeps the killer highlighted until the black fade.
- Combat report on the right of the screen, 1:1 with Valorant's own death screen: the killer's name, agent, weapon and HP and armor left, then damage dealt and damage taken with the hits by head, body and legs shown on the body figure. Build it from the game's own HUD widget, found in the paks with FModel or the CUE4Parse tooling (search widget blueprints for names like `CombatReport`, `DeathRecap`, `KillerInfo` and `Damage`). Copy the widget's anchors, offsets, sizes, fonts, colors and textures from the export instead of eyeballing a screenshot. The same panel shows in every mode where the player can die (the all-modes rule in SPEC.md).
- The combat report is checked against a reference capture of Valorant's death screen at the same resolution with `tools/render/compare-shots.mjs` style SSIM plus a side by side image Ryan can judge.
- Killer: KAY/O death animation (or a fall and fade if no death clip can be extracted), kill banner and kill sound.
- The server keeps both players in the snapshot through the result phase, so the killer stays visible to the victim and the body stays visible to the killer.
- Timeout draw: both see Time.
- Timing: 1.2 s death view, then a 0.8 s fade to black. The next scene's freeze starts under the fade, and the fade lifts with the countdown. The server sends an authoritative death tick and a freeze tick 256 ticks (2.0 s) later. The last scene of a session plays its death presentation before the summary; today the score cap jumps straight to `complete` (`duels.cpp:237`).
- Done when captures show the victim's death frames and the fade, the gap from kill to next freeze measures 2.0 s plus or minus one tick, and the scene change is never visible as a teleport.

### D9 Audio

- Build in two slices: basic audio first (volume, own cues, enemy gunfire and footsteps), then the announcer and the spatial reference work.
- Apply the master and effects volume when the online session starts and whenever settings change, not only on the first shot. Apply it before ambience starts.
- Values that are not measured from the game files are marked provisional in `data/` next to the value. Checks use timestamped cue logs and the no-device mixer for gain, left and right and silence during walk and crouch; height, occlusion and announcer fit need a listening pass.
- Own: fire (with skin sounds), footsteps, landing, reload, equip, hit, headshot and kill cues, reusing `DrillAudio` and the `Cue` bank.
- Enemy: positioned gunfire, footsteps, jump, landing, reload and equip, with Valorant's audible ranges, which movement is silent, distance falloff, occlusion and above or below cues. Values come from the Valorant reference section.
- Round cues: countdown ticks during freeze, fight start, win and loss stingers, using the official Valorant sounds of the same modes below.
- Announcer: official Valorant announcer lines, so Duels feel like a mode Riot shipped. Sources are the Team Deathmatch and Glitch (internal `Vulcan`, `/Game/GameModes/AbilityDraftArena`) game modes in the installed paks. The first step lists every announcer event and its voice files for both modes with the existing CUE4Parse tooling. Each line is then mapped to a Duel event: session start, first scene, lead taken, lead lost, tied, scene milestones (for example 10 left), last scene, victory, defeat, pause and resume. Events with no fitting line stay silent rather than borrow a line meant for something else.
- Announcer lines play for both players from their own point of view (lead taken for one is lead lost for the other) and follow a separate announcer volume slider.
- Done when a two-client run logs each cue on the expected client with its position, walking and crouching produce no enemy footsteps, a listen pass confirms enemy footsteps come from the correct side and height, and each mapped announcer line plays once at its event on both clients.

### D10 Lobby and host settings

- Host settings editable inside the lobby: map (combo with the 11 maps and Random, which picks one map when the session starts), weapon (one weapon or Random from tier), scenes, freeze override (default: scene value), time limit override, solo bot rank.
- Seats: display name, KAY/O color, ready. Both players see each other's color in the 3P preview.
- Copy code and an `aimval://join/<code>` invite link. Browse lists open lobbies with map and player count.
- Rematch from the summary keeps the lobby and settings.
- Leave, host leave (the other player becomes host) and kick.
- The lobby service gains a host ticket, a settings update op and a kick op, and its body limit grows to fit the settings payload.
- Settings, ready, kick and launch requests carry the lobby revision. An accepted settings change bumps the revision and clears both ready flags, so a stale ready sent before the change is rejected. Tests: stale ready after a change, host expiry during launch, joining by invite link, rematch keeping settings.
- Done when two installed clients change every setting and the other client shows the change within one second.

### D11 In-match overlay and host tools

- Escape opens an overlay while the scene keeps running: Settings (sensitivity, crosshair, volume, video) and Leave for both players.
- The host's overlay adds Change map (same combo with Random; both clients load the new map and the session counters continue), Pause, Back to lobby and End session (both go to the summary).
- Pause freezes the scene at once for both players. Resume counts down 3 s for both before play continues.
- An accidental Escape never ends a session.
- Done when the host changes the map, pauses and resumes, and returns to the lobby during a running two-client session, with captures of each overlay state on both clients.

### D12 Scene feedback and skipping

- Flag scene: a key or overlay button that marks the current scene on the website with a reason (stuck spawn, seen at spawn, unfair angle, other), for Ryan's review.
- Skip vote: either player starts a vote, the scene ends with no result when both agree, and the next scene loads through the normal fade.
- Done when a flag appears on the website scene within one minute and a skip vote moves both clients to the next scene.

### D13 Stats and history

- Per scene: winner, damage both ways, hits by zone, time to kill, reaction time from first sight to first shot, first shot accuracy, counter strafe state on the first shot.
- Session summary screen and local history next to drill history, plus the server copy.
- Stats come from the same authoritative scene record as D8 and D12, with explicit timeout, skip and abandon outcomes, and are stored once per session and scene even when a reconnect delivers the summary twice.
- Later, not in the first pass: head-to-head record per friend across sessions, per scene win rate and reaction trends across sessions, spectators in a lobby.

### D14 Connection handling

- Network RTT and packet loss next to Client FPS, in every online mode (overnight item M2 defines the measurement).
- The server owns the session (overnight contract A2). The lobby ticket identifies a stable seat, and an active session keeps the lobby entry alive. Unlimited sessions and rematches retain the party.
- If a player drops, the room pauses for up to 60 s, shows "Waiting for <name>" and resumes with a new scene on reconnect, also when the drop happened during freeze. Reconnect uses a short-lived credential bound to the reserved seat and a new UDP connection. After 60 s the session ends with the summary.
- Leaving ends the session for both, with a summary both can still open.
- Tests: both players dropping, reconnect from a different endpoint, solo bot teardown, and a telemetry check with injected loss and reordering.

## Valorant reference

Researched 2026-12-03. Riot publishes few numbers, so most values come from the installed game files (Wwise attenuation sharesets, settings data and animation sequences) through the existing CUE4Parse tooling, with community figures only as a sanity check. Tags: Riot means Riot stated it, community means an unmeasured claim.

| Topic | Value | Source |
|---|---|---|
| Death sequence | 2.75 s from death to spectating; fade to black starts 1.5 s after death; 0.25 s of full black | [Patch 2.03](https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-2-03/), 2021-02-17, Riot (quotes checked) |
| Enemy highlight | Fresnel on grazing angles facing away from the viewer, favoring up-facing angles and the upper regions of the model; enemies red, allies a neutral blue | [Shaders and gameplay clarity](https://www.riotgames.com/en/news/valorant-shaders-and-gameplay-clarity), 2020-06-30, Riot (quotes checked) |
| Highlight options | Red, Purple (Tritanopia), Yellow (Deuteranopia), Yellow (Protanopia); no published color values | [Dot Esports](https://dotesports.com/valorant/news/how-to-change-enemy-highlight-color-in-valorant), 2022-02-12, community. Values from the game files |
| Footsteps | Running is audible and footsteps use surface-based Foley; walk and crouch walk are silent | [How the arsenal was built](https://playvalorant.com/en-us/news/dev/how-the-valorant-arsenal-was-built/), 2020-05-12, Riot for Foley; [r/VALORANT sound guide](https://www.reddit.com/r/VALORANT/comments/tpw1no/psa_sounds_enemies_can_hear/), 2022-04-01, community for silence |
| Footstep range | Riot gives none. A guide claims about 50 m running, 15 m walking and 12 m crouch walking with no method | [Turtle Beach](https://eu.turtlebeach.com/blog/best-valorant-audio-settings), community. Use Wwise attenuation data |
| Jump and land | Jumping and landing can make noise; walk suppresses the jump cue but not always the landing | [r/VALORANT](https://www.reddit.com/r/VALORANT/comments/110hza9/), 2023-02-08, community |
| Spatial audio | HRTF does not change distance attenuation or occlusion filtering | [Ask VALORANT](https://playvalorant.com/en-us/news/dev/ask-valorant-apr-12/), 2021-04-12, Riot |
| Gunfire | Third-person gunfire has separate sounds for shots fired toward, beside and away from the listener; silenced weapons attenuate sooner except toward the listener; no published ranges | [How the arsenal was built](https://playvalorant.com/en-us/news/dev/how-the-valorant-arsenal-was-built/), 2020-05-12, Riot |
| Reload, equip, scope | Reload is audible to nearby enemies; equip is silent to allies (Riot) and reported silent to enemies; scoping reported silent | [Patch 7.08](https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-7-08/), 2023-10-31, Riot for allies; community for the rest |
| Minimap | Enemies show when seen; cone angle, range and linger time are not published | [Patch 6.07](https://playvalorant.com/en-us/news/game-updates/valorant-patch-notes-6-07/), 2023-04-11, Riot bug fix only. Measure in game or read from the game files |
| 3P animations | Weapons have distinct reload and handling beats and third-person muzzle flashes; no full list published | Riot arsenal article. The animation set comes from the paks (D5) |
| Tick and buffering | Clients and servers update movement at exactly 128 Hz; target one buffered frame of movement data on clients and an average of half a frame on servers | [Peeking into VALORANT's Netcode](https://www.riotgames.com/en/news/peeking-valorants-netcode), 2020-07-28, Riot (quotes checked) |
| Corrections | The server corrects a player when it disagrees, which "usually means instantly adjusting" the mispredicted state | Same article, Riot (quote checked) |
| Peeker's advantage | About 141 ms baseline, about 40 ms less after 128 Hz and Riot Direct, about 71 ms at 144 FPS; in playtests 10 ms of advantage swung an Operator hold to 90 percent either way | Same article, Riot model and playtest, not live measurements |
| Rewind | The server rewinds to the client's rendered timestamp, "including rewinding player positions and animation poses"; no rewind limit published | [The State of Hit Registration](https://playvalorant.com/en-gb/news/dev/the-state-of-hit-registration/), 2020-08-06, Riot (quotes checked) |
| Hit confirm | Shot results are server authoritative; the client predicts muzzle flash and tracer, and waits for the server before the hit-confirm | Same article, Riot (quotes checked) |
| Impact spark | A client-predicted small spark spawns at once at the hit; the server hit effect then attaches to the character; the spark does not mean the shot registered | [Patch 1.07](https://playvalorant.com/en-gb/news/game-updates/valorant-patch-notes-1-07/), 2020-09-01, Riot (quotes checked) |
| Move queue | A backlog of 5 extra moves used to take up to 5 s to drain; after the 2022 update it takes under 1 s | [Gameplay Consistency Update 2](https://playvalorant.com/en-gb/news/game-updates/valorant-gameplay-consistency-update-2/), 2022-05-24, Riot (quotes checked) |
| Ping stat | "Network Round Trip Time (Network RTT)", with separate Network RTT Jitter and Network RTT + Processing Delays graphs | Same update, Riot. The overlay label next to Client FPS is not published |
| Trades | Same-tick ordering, trade guarantees and any damage window after death are not published | Not found. AimVal keeps same-tick trades (`duels.cpp:123` to `:142`) |

Consequences for this spec:

- D8 keeps Ryan's 2 s pace, which is shorter than Valorant's 2.75 s sequence. The 1.5 s fade start and 0.25 s of full black are the reference if he wants the official pace later.
- D4 offers all four highlight options, with both yellows, and copies the up-facing, upper-region fresnel weighting.
- D9 implements the toward, beside and away gunfire variants and reads ranges from the attenuation data. The community ranges are a sanity check only.

## Ideas from CS 1v1 plugins and Refrag

Read on 2026-12-03 from each project's README or blog page. Only features those pages state.

- Round types with per-player preferences: splewis `csgo-multi-1v1` has rifle, pistol and AWP rounds, each player can allow or ban pistol and AWP, and matching preferences are played. Pistol rounds remove helmets and sometimes armor.
- Ratings: the same plugin keeps ELO style ratings (default 1500), wins, losses and rounds played in MySQL.
- Ready-up and stop: `AIO-1v1-Plugin-CS2` plans `!ready` from both players before the match, an endless warmup until then, `!stop` back to warmup and `!map` with a short countdown.
- Score by kills within a round: `CS2-Multi-1v1` respawns both players after each kill and the most kills wins the round.
- Spawn editing in game: `cs2-retakes` has `!showspawns`, `!addspawn`, `!removespawn` and `!nearestspawn`. AimVal uses the website and Creator instead; Flag scene (D12) closes the loop.
- Announcer voice and center text at round start: `cs2-retakes` announces the bombsite with voice lines and screen text.
- Refrag Duels: "Pick a map, and get thrown straight into consecutive 1v1 fights" at different points of the map, played with a friend as a warm-up. The page states nothing more.

## Decisions

Ryan, 2026-12-03. The questionnaire was reviewed by a second model before it went to him.

| Topic | Decision | Item |
|---|---|---|
| Models | Every player is KAY/O in one of 8 Glitched colors on 1P arms and 3P model; both may pick the same color | D4 |
| Enemy look | Model in the color they picked; outline fresnel in the viewer's Enemy highlight color (red, purple or yellow) | D4 |
| Animation | Full third-person animation for every action, including jump and crouch | D5 |
| Armor | Shown on the HUD, follows the weapon: Guardian 25, Vandal and Phantom 50 | D7 |
| Skins | His own first-person gun showed the default skin; the enemy held no visible weapon | D1b, D5 |
| Scenes | Every website scene plays; a website save applies to the server at once | D2 |
| Sync | The server fetches scenes at session start, plus the live update on save | D2 |
| Map | Host map combo with a Random entry | D10 |
| Session length | Endless, or host-picked 50, 100, 200 or Unlimited | D3 |
| Death timing | About 2 s: 1.2 s death view, 0.8 s fade | D8 |
| Sides | Random each scene, balanced over the session | D3 |
| Weapons | Host picks one weapon or Random from tier, same for both | D7 |
| Hiding | Always send the opponent, no server-side hiding | D6 |
| Minimap | Enemy only in your vision cone and line of sight, like Valorant; scene start pulse shows your spot and the enemy's rough area | D6 |
| Audio | Enemy footsteps and all audio as in Valorant, values researched | D9 |
| Announcer | Official Valorant announcer lines from Team Deathmatch and Glitch, mapped to Duel events | D9 |
| Escape | Overlay while the scene runs; host tools for map change, pause and back to lobby | D11 |
| Pause | Immediate for both, 3 s resume countdown | D11 |
| First pass extras | Flag scene, skip vote, weapon slots, reconnect within 60 s | D7, D12, D14 |
| Later extras | Head-to-head record, scene trends, spectators | D13 |
| Combat report | On death, Valorant's combat report on the right: damage dealt and taken, hits by head, body and legs, 1:1 from the game's HUD assets | D8 |
| Netcode feel | Hit registration and server to client behavior match Valorant's published rules | D6, D7 |
| Not planned | Kill replay | |
