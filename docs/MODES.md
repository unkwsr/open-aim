# Mode parity

**Shared** means the listed behavior works in that mode. **Missing (item)** names the milestone or work item that tracks a gap, including any unfinished part named in the cell. **N/A** gives the reason the feature does not apply. Add a row when adding a player-facing feature or setting.

Creator play means playing a normal Creator drill document. Creator > Duel setups > Test against bot uses `OnlineSession` and an in-process room, so it counts as **Solo Duels** here. The preview shows Network RTT and optional Packet loss. Both stats are hidden in drills and normal Creator play. Menu and player-data controls are available from the common shell. In-match Settings access is tracked separately below.

## Feature inventory

IDs match [parity.json](parity/parity.json). M and F milestones refer to that inventory and [SPEC.md](SPEC.md). D items refer to [DUELS_POLISH.md](DUELS_POLISH.md).

| Feature | Drills | Creator play | Solo Duels | Online Duels | PvP rooms |
|---|---|---|---|---|---|
| `drill-loader` Scene doc v2, blocks, actors and empty arena | Shared | Shared | N/A (no drill scene) | N/A (no drill scene) | N/A (no drill scene) |
| `drill-list` Built-in catalog and extra training set | Missing (M5.1) | N/A (plays the open document) | N/A (no drill scene) | N/A (no drill scene) | N/A (no drill scene) |
| `drill-rules` Duration, scoring, fire mode, death and spawners | Shared | Shared | N/A (no drill scene) | N/A (no drill scene) | N/A (no drill scene) |
| `enemy-rank` Opponent rank and per-rank records | Shared | Shared | Missing (D13) | N/A (human opponent) | N/A (human opponent) |
| `drill-shuffle` Random player/target spawns | Shared | Shared | N/A (no drill scene) | N/A (no drill scene) | N/A (no drill scene) |
| `creator-scene-shuffle` Shuffle appearance, rifle and crouch at Start | Missing (M7.1) | Missing (M7.1) | N/A (no drill scene) | N/A (no drill scene) | N/A (no drill scene) |
| `flash-drills` Anti-flash, turn-away and whiteout | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| `bot-respawn` Drill target respawns | Shared | Shared | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `bot-shooter` Drill shooter behavior | Shared | Shared | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `bot-cross` Crossing targets | Shared | Shared | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `bot-strafe` Strafing targets | Shared | Shared | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `bot-replay` Scripted Copycat actors | Shared | Shared | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `bot-creator-kinds` Holder, peeker, runner, rusher, Dot, triggers and wave controller | Missing (M7.3, waves) | Missing (M7.3, waves) | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `bot-visibility` Actor occlusion | Shared | Shared | Shared | Shared | Shared |
| `bot-models` Third-person models and enemy outlines | Shared | Shared | Shared | Shared | Shared |
| `map-render` Map rendering | Shared | Shared | Shared | Shared | Shared |
| `map-lightmaps` Packed map lightmaps | Shared | Shared | Shared | Shared | Shared |
| `map-pvs` Map PVS and frustum culling | Shared | Shared | Shared | Shared | Shared |
| `map-collision` Pawn, projectile and kill collision | Shared | Shared | Shared | Shared | Shared |
| `map-surfaces` Surface penetration and surface-dependent footsteps | Missing (M4.1, surface footsteps) | Missing (M4.1, surface footsteps) | Missing (D9, surface footsteps) | Missing (D9, surface footsteps) | Missing (D9, surface footsteps) |
| `map-ropes` Rope traversal | Missing (M2.3) | Missing (M2.3) | Missing (M2.3) | Missing (M2.3) | Missing (M2.3) |
| `minimap` Rotating minimap and opponent markers | Shared | Shared | Shared | Shared | Shared |
| `movement-core` Run, walk, crouch, jump, acceleration, friction and step-up | Shared | Shared | Shared | Shared | Shared |
| `weapon-stats` Fire rate, magazines, equip, spread, recoil, damage and falloff | Shared | Shared | Shared | Shared | Shared |
| `hitscan` Hit zones, penetration and headshot sprite | Shared | Shared | Shared | Shared | Shared |
| `viewmodel` First-person equip, idle, walk, fire, reload, handedness and bob | Shared | Shared | Shared | Shared | Shared |
| `ads-graph` ADS blend graphs and hand IK | Missing (M4.3, hand IK outside WGO) | Missing (M4.3, hand IK outside WGO) | Missing (M4.3, hand IK outside WGO) | Missing (M4.3, hand IK outside WGO) | Missing (M4.3, hand IK outside WGO) |
| `scopes` Sniper scopes and optional 2x-only bind | Missing (M4.4, 2x-only bind) | Missing (M4.4, 2x-only bind) | Missing (M4.4, 2x-only bind) | Missing (M4.4, 2x-only bind) | Missing (M4.4, 2x-only bind) |
| `melee` Melee skins and inspect | Missing (M4.3, inspect) | Missing (M4.3, inspect) | Missing (M4.3, inspect) | Missing (M4.3, inspect) | Missing (M4.3, inspect) |
| `crosshair` Live crosshair profile, movement and firing error | Shared | Shared | Shared | Shared | Shared |
| `tracers` Tracers and advanced tracer settings | Missing (M4.2, advanced controls) | Missing (M4.2, advanced controls) | Missing (M4.2, advanced controls) | Missing (M4.2, advanced controls) | Missing (M4.2, advanced controls) |
| `kill-fx` Kill effects and skin-specific banner | Shared | Shared | Shared | Shared | Shared |
| `sounds` Fire, hit, kill, step, land, equip, reload and ability audio | Missing (M8, ability audio) | Missing (M8, ability audio) | Missing (M8, ability audio) | Missing (M8, ability audio) | Missing (M8, ability audio) |
| `jett` Tailwind, Updraft, Blade Storm and glide | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| `neon` High Gear and slide | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| `chamber` Headhunter and Tour de Force | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| `agent-picker` Agent picker on N | Shared | Shared | N/A (room uses fixed player rigs) | N/A (room uses fixed player rigs) | N/A (room uses fixed player rigs) |
| `results` Completed run or match summary | Shared | Shared | Missing (D13) | Missing (D13) | Missing (D13) |
| `shooting-error` Shooting-error graph | Missing (M5.5, graph) | Missing (M5.5, graph) | Missing (D13) | Missing (D13) | Missing (D13) |
| `round-replay` Round replay on map | Missing (M5.5) | Missing (M5.5) | Missing (D13, M5.5) | Missing (D13, M5.5) | Missing (D13, M5.5) |
| `history` Run or match history | Shared | Shared | Missing (D13) | Missing (D13) | Missing (D13) |
| `angle-aids` Pre-aim, kill order and head-height overlays | Missing (M5.4) | Missing (M5.4) | N/A (no aim aids in competitive rooms) | N/A (no aim aids in competitive rooms) | N/A (no aim aids in competitive rooms) |
| `target-workshop` Grid, multi-target and tracking modes | Missing (M5.4) | Missing (M5.4) | N/A (no drill targets) | N/A (no drill targets) | N/A (no drill targets) |
| `frame-meter` Client FPS and frame meter | Shared | Shared | Shared | Shared | Shared |
| `video-settings` Video controls, stretched 4:3 and renderer settings | Missing (M6.3) | Missing (M6.3) | Missing (M6.3) | Missing (M6.3) | Missing (M6.3) |
| `valorant-import` Import preview, backup and undo | Shared | Shared | Shared | Shared | Shared |
| `sens-tools` eDPI, cm/360 and sensitivity conversion | Shared | Shared | Shared | Shared | Shared |
| `lobby` Drill list, favorites and quick start | Shared | N/A (starts from editor) | N/A (starts from Duels menu) | N/A (starts from Duels menu) | N/A (starts from Online menu) |
| `collection` Equipped weapon skins, chromas, melee and sights | Missing (M6.4, sights) | Missing (M6.4, sights) | Missing (M6.4, sights) | Missing (M6.4, sights) | Missing (M6.4, sights) |
| `languages` English, Korean, Japanese and Chinese | Shared | Shared | Shared | Shared | Shared |
| `creator-core` Creator placement, routes, cover and 2D/3D/Detailed views | N/A (no Creator document) | Missing (M7.1, textured Detailed view) | N/A (no Creator document) | N/A (no Creator document) | N/A (no Creator document) |
| `creator-copycat` Copycat takes, live recording and Runs library | N/A (no Creator document) | Missing (M7.3, live capture) | N/A (no Creator document) | N/A (no Creator document) | N/A (no Creator document) |
| `creator-export` Import and export upstream drill documents | N/A (no Creator document) | Shared | N/A (no Creator document) | N/A (no Creator document) | N/A (no Creator document) |
| `pvp-rooms` Private PvP rooms and links | N/A (no room) | N/A (no room) | N/A (private bot session) | N/A (Duel join path) | Shared |
| `duel-rooms` Scored scenes, rank bot for solo, loadout tiers | N/A (no Duel scene) | N/A (no Duel scene) | Shared | Shared | N/A (no Duel scene) |
| `duel-setup-editor` Edit and approve Duel spawns; test against bot | N/A (no Creator document) | Shared | N/A (plays setups) | N/A (plays setups) | N/A (no Duel scene) |
| `workshop` Discord, publishing, codes, likes and leaderboards | Missing (M9.3, client Workshop) | Missing (M9.3, client Workshop) | N/A (no drill publishing) | N/A (no drill publishing) | N/A (no drill publishing) |
| `backups` Startup backups, restore, export and import | Shared | Shared | Shared | Shared | Shared |
| `data-migration` Existing openVaim player data import | Shared | Shared | Shared | Shared | Shared |
| `updater` Updates button and release notes | Shared | Shared | Shared | Shared | Shared |
| `port-flag` Upstream local web server port | N/A (native client has no web server) | N/A (native client has no web server) | N/A (native client has no web server) | N/A (native client has no web server) | N/A (native client has no web server) |

## Duels panel

| Feature | Drills | Creator play | Solo Duels | Online Duels | PvP rooms |
|---|---|---|---|---|---|
| Main menu Duels panel, map and weapon selection | Shared | N/A (starts from the editor) | Shared | Shared | N/A (starts from the Online menu) |
| Open Duel lobbies list | N/A (no room) | N/A (no room list for Creator play) | N/A (solo room uses a bot) | Shared | N/A (PvP rooms use the Online menu) |
| Duel scene stats | N/A (uses drill stats) | N/A (uses drill stats) | Shared | Shared | N/A (no Duel scenes) |
| Duel leaderboard standings | N/A (no online match) | N/A (no online match) | N/A (bot matches do not rank) | Shared | N/A (no Duel results) |
| Local Duel scene history and session summary | N/A (uses drill history) | N/A (uses drill history) | Shared | Shared, with seat-scoped result recovery | N/A (no Duel scenes) |

## In-match presentation

The same HUD field can display different rules. The arena drill keeps a full magazine while a Duel consumes ammo, and a timed drill and a Duel scene read different clocks. The local Duel parity test compares common HUD fields, cue and effect output. It checks each mode's source values for the map, minimap positions, timer and scores, and verifies confirmed Duel hit feedback against authoritative damage.

| Feature | Drills | Creator play | Solo Duels | Online Duels | PvP rooms |
|---|---|---|---|---|---|
| Local fire, footsteps, landing, reload and equip cues | Shared | Shared | Shared | Shared | Shared |
| Skin fire audio, map ambience and master/SFX gain | Shared | Shared | Shared | Shared | Shared |
| Landing camera shake, aim sway and viewmodel springs | Shared | Shared | Shared | Shared | Shared |
| Local muzzle flash, muzzle tracer and predicted map impact | Shared | Shared | Shared | Shared | Shared |
| Opponent shot and impact effects | Shared | Shared | Shared | Shared | Shared |
| Confirmed hit marker, hit burst, hit/headshot/kill sounds and banner | Shared | Shared | Shared | Shared | Shared |
| Health readout | Shared | Shared | Shared | Shared | Shared |
| Armor readout | Shared (when the drill has armor) | Shared (when the drill has armor) | Shared | Shared | Shared |
| Weapon slots and per-slot Collection skins | Shared | Shared | Shared | Shared | Shared |
| Active weapon skin from Collection | Shared | Shared | Shared | Shared | Shared |
| Ammo, timer, score and minimap HUD fields | Shared | Shared | Shared | Shared | Shared |
| Confirmed damage-direction and death presentation | Shared (end-round deaths) | Shared (end-round deaths) | Shared | Shared | Shared |
| Death combat report panel | Shared (end-round deaths) | Shared (end-round deaths) | Shared | Shared | Shared |
| Positioned enemy gunfire, movement, land and reload | Shared (provisional values, shooter actors) | Shared (provisional values, shooter actors) | Shared (provisional values) | Shared (provisional values) | Shared (provisional values) |
| Duel countdown, fight, win and loss cues | N/A (no Duel scene) | N/A (no Duel scene) | Routed (official clips pending) | Routed (official clips pending) | N/A (no Duel scene) |
| Duel announcer | N/A (no Duel scene) | N/A (no Duel scene) | Optional local clips | Optional local clips | N/A (no Duel scene) |
| Duel opponent animations and visible third-person weapons | N/A (no Duel scene) | N/A (no Duel scene) | Shared, source clip coverage pending | Shared, local skin with stock fallback | Shared, local skin with stock fallback |
| Duel minimap sight filter and scene spawn pulses | N/A (no Duel scene) | N/A (no Duel scene) | Shared | Shared | N/A (no Duel scene) |
| Duel host overlay, change map, pause/resume and end session | N/A (no Duel scene) | N/A (no Duel scene) | Shared | Shared | N/A (no Duel scene) |
| Duel scene flags and skip vote | N/A (no Duel scene) | N/A (no Duel scene) | Shared in server rooms | Shared, website rollout pending | N/A (no Duel scene) |
| Duel reconnect and leave summary | N/A (no Duel scene) | N/A (no Duel scene) | Reserved seats in party rooms | Shared | Connection timeout and leave |
| In-match Settings access | Shared | Shared | Shared Escape overlay | Shared Escape overlay | Shared Escape overlay |
| Network buffering | N/A (no server) | N/A (no server) | Shared | Shared | Shared |
| Valorant lighting for maps and first-person models | Shared | Shared | Shared | Shared | Shared |
| Valorant lighting toggle for third-person models | Missing (M2.3, agent renderer uses map environment) | Missing (M2.3, agent renderer uses map environment) | Missing (M2.3, agent renderer uses map environment) | Missing (M2.3, agent renderer uses map environment) | Missing (M2.3, agent renderer uses map environment) |
| Resolution, render scale, smooth aim, Potato mode and map culling controls | Missing (M6.3) | Missing (M6.3) | Missing (M6.3) | Missing (M6.3) | Missing (M6.3) |
| Stretched 4:3 launch mode | Shared | Shared | Shared | Shared | Shared |

## Settings controls

Cascaded sun shadows and Ambient occlusion start on. Imported maps use the full-map sun
shadow when cascades are off. Unlit arenas use ambient occlusion and agent shadows.
Agent shadows default to Capsules. Blob draws a soft ground shadow, and Off disables
agent shadows. Use `--no-shadow-cascades`, `--no-ssao` and
`--agent-shadows off|blob|capsules` for A/B captures.

Keybind rows cover both binding slots. Primary, ADS and sniper controls are evaluated for a weapon with the relevant mode or scope. Ability bind behavior depends on the selected agent's kit.

| Feature | Drills | Creator play | Solo Duels | Online Duels | PvP rooms |
|---|---|---|---|---|---|
| Sensitivity | Shared | Shared | Shared | Shared | Shared |
| Mouse DPI / DPI note | Shared | Shared | Shared | Shared | Shared |
| Horizontal FOV readout | Shared | Shared | Shared | Shared | Shared |
| Sensitivity tools readouts (eDPI, cm/360, in/360) | Shared | Shared | Shared | Shared | Shared |
| Sensitivity conversion game | Shared | Shared | Shared | Shared | Shared |
| Sensitivity in that game | Shared | Shared | Shared | Shared | Shared |
| VALORANT equivalent and Use in trainer | Shared | Shared | Shared | Shared | Shared |
| Other games' sensitivity readouts | Shared | Shared | Shared | Shared | Shared |
| ADS multiplier | Shared | Shared | Shared | Shared | Shared |
| Scope multiplier | Shared | Shared | Shared | Shared | Shared |
| ADS mode (Toggle or Hold) | Shared | Shared | Shared | Shared | Shared |
| Movement rules (VALORANT or Upstream) | Shared (VALORANT default, Upstream A/B) | Shared (same setting) | Fixed VALORANT (server rules) | Fixed VALORANT (server rules) | Fixed VALORANT (server rules) |
| Preview background (Dark, Mid, Light) | Shared | Shared | Shared | Shared | Shared |
| Error preview | Shared | Shared | Shared | Shared | Shared |
| Edit Primary, ADS or Sniper crosshair | Shared | Shared | Shared | Shared | Shared |
| Use advanced options | Shared | Shared | Shared | Shared | Shared |
| Copy primary crosshair for ADS | Shared | Shared | Shared | Shared | Shared |
| Fade crosshair with firing error | Shared | Shared | Shared | Shared | Shared |
| Crosshair presets | Shared | Shared | Shared | Shared | Shared |
| Primary and ADS color | Shared | Shared | Shared | Shared | Shared |
| Primary and ADS custom hex | Shared | Shared | Shared | Shared | Shared |
| Sniper color | Shared | Shared | Shared | Shared | Shared |
| Sniper custom hex | Shared | Shared | Shared | Shared | Shared |
| Sniper center dot | Shared | Shared | Shared | Shared | Shared |
| Sniper center dot thickness | Shared | Shared | Shared | Shared | Shared |
| Sniper center dot opacity | Shared | Shared | Shared | Shared | Shared |
| Outlines | Shared | Shared | Shared | Shared | Shared |
| Outline thickness | Shared | Shared | Shared | Shared | Shared |
| Outline opacity | Shared | Shared | Shared | Shared | Shared |
| Center dot | Shared | Shared | Shared | Shared | Shared |
| Center dot thickness | Shared | Shared | Shared | Shared | Shared |
| Center dot opacity | Shared | Shared | Shared | Shared | Shared |
| Override firing error offset | Shared | Shared | Shared | Shared | Shared |
| Use primary crosshair on shotguns | Missing (M4.5, sessions do not set the shotgun predicate) | Missing (M4.5, sessions do not set the shotgun predicate) | Missing (M4.5, sessions do not set the shotgun predicate) | Missing (M4.5, sessions do not set the shotgun predicate) | Missing (M4.5, sessions do not set the shotgun predicate) |
| Show spectated crosshair | N/A (no spectator) | N/A (no spectator) | N/A (no spectator) | N/A (no spectator) | N/A (no spectator) |
| Inner lines: Show lines | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Show lines | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Opacity | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Opacity | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Line length | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Line length | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Independent vertical length | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Independent vertical length | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Vertical length | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Vertical length | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Line thickness | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Line thickness | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Line offset | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Line offset | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Movement error | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Movement error | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Movement error multiplier | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Movement error multiplier | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Firing error | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Firing error | Shared | Shared | Shared | Shared | Shared |
| Inner lines: Firing error multiplier | Shared | Shared | Shared | Shared | Shared |
| Outer lines: Firing error multiplier | Shared | Shared | Shared | Shared | Shared |
| Bind Forward | Shared | Shared | Shared | Shared | Shared |
| Bind Backward | Shared | Shared | Shared | Shared | Shared |
| Bind Left | Shared | Shared | Shared | Shared | Shared |
| Bind Right | Shared | Shared | Shared | Shared | Shared |
| Bind Jump | Shared | Shared | Shared | Shared | Shared |
| Bind Walk | Shared | Shared | Shared | Shared | Shared |
| Bind Crouch | Shared | Shared | Shared | Shared | Shared |
| Bind Fire | Shared | Shared | Shared | Shared | Shared |
| Bind Reload | Shared | Shared | Shared | Shared | Shared |
| Bind Aim down sights | Shared | Shared | Shared | Shared | Shared |
| Bind Primary weapon | Shared | Shared | Shared | Shared | Shared |
| Bind Secondary weapon | Shared | Shared | Shared | Shared | Shared |
| Bind Melee | Shared | Shared | Shared | Shared | Shared |
| Bind Use | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) |
| Bind Map | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) | Missing (M6.3, binding saved but no action) |
| Bind Inspect | Missing (M4.3) | Missing (M4.3) | Missing (M4.3) | Missing (M4.3) | Missing (M4.3) |
| Bind Spike | N/A (no bomb objective) | N/A (no bomb objective) | N/A (no bomb objective) | N/A (no bomb objective) | N/A (no bomb objective) |
| Bind Buy menu | N/A (no buy phase) | N/A (no buy phase) | N/A (no buy phase) | N/A (no buy phase) | N/A (no buy phase) |
| Bind Ability 1 | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| Bind Ability 2 | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| Bind Ability 3 | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| Bind Ultimate | Shared | Shared | N/A (no utility) | N/A (no utility) | N/A (no utility) |
| Menu interface (RmlUi or ImGui) | Shared | Shared | Shared | Shared | Shared |
| Display mode | Shared | Shared | Shared | Shared | Shared |
| Anti-Aliasing | Shared | Shared | Shared | Shared | Shared |
| Anisotropic Filtering | Shared | Shared | Shared | Shared | Shared |
| Monitor | Shared | Shared | Shared | Shared | Shared |
| FPS cap (0 for unlimited) | Shared | Shared | Shared | Shared | Shared |
| FPS presets | Shared | Shared | Shared | Shared | Shared |
| Limit FPS in background | Shared | Shared | Shared | Shared | Shared |
| Max FPS in background | Shared | Shared | Shared | Shared | Shared |
| Enemy highlight color (Red, Purple, Yellow Deuteranopia, Yellow Protanopia) | Shared | Shared | Shared | Shared | Shared |
| KAY/O Glitched team color (lobby seat, 1P arms, 3P opponent) | N/A (drills use agent picker) | N/A (Creator uses agent picker) | Shared (1P arms use current rig until step 22) | Shared (1P arms use current rig until step 22) | N/A (PvP rooms use default rig) |
| NVIDIA Reflex (supported GPUs) | Shared | Shared | Shared | Shared | Shared |
| Pipeline | Shared | Shared | Shared | Shared | Shared |
| Valorant lighting | Shared for maps and first-person models | Shared for maps and first-person models | Shared for maps and first-person models | Shared for maps and first-person models | Shared for maps and first-person models |
| Skybox | Shared | Shared | Shared | Shared | Shared |
| Cascaded sun shadows | Map geometry | Map geometry | Shared | Shared | Shared |
| Ambient occlusion | Shared | Shared | Shared | Shared | Shared |
| Agent shadows (Off, Blob, Capsules) | Shared for humanoid targets | Shared for humanoid targets | Shared | Shared | Shared |
| Kill banner | Shared | Shared | Shared | Shared | Shared |
| Network RTT | N/A (no server) | N/A (no server) | Shared | Shared | Shared |
| Packet loss | N/A (no server) | N/A (no server) | Shared | Shared | Shared |
| Network buffering | N/A (no server) | N/A (no server) | Shared | Shared | Shared |
| Master volume | Shared | Shared | Shared | Shared | Shared |
| SFX volume | Shared | Shared | Shared | Shared | Shared |
| Interface language | Shared | Shared | Shared | Shared | Shared |
| Import VALORANT settings / Add files | Shared | Shared | Shared | Shared | Shared |
| Detect VALORANT config | Shared | Shared | Shared | Shared | Shared |
| Detected accounts | Shared | Shared | Shared | Shared | Shared |
| Clear selected files | Shared | Shared | Shared | Shared | Shared |
| Review and apply import | Shared | Shared | Shared | Shared | Shared |
| Undo last import | Shared | Shared | Shared | Shared | Shared |
| Settings tabs | Shared | Shared | Shared | Shared | Shared |
| Back, Drills and Collection navigation | Shared | Shared | Shared | Shared | Shared |
