# PvP and Duels

F1 and F2 cover private online rooms and staged 1v1 Duels.

The headless deployment scaffold is documented in [Server hosting](SERVER_HOSTING.md).

## Rules `av_sim` follows from day one

- Inputs in, results out: a tick takes `PlayerInput { tick, buttons, moveAxes, yaw, pitch, shots[] }` per player and produces state. Nothing in the sim reads the platform, the clock or the renderer.
- Fixed 128 Hz tick for networked play, matching Riot's description of Valorant ("clients and servers always update movement, physics, and other related systems with a fixed timestep: exactly 128 times per second", [Peeking into VALORANT's Netcode](https://www.riotgames.com/en/news/peeking-valorants-netcode)).
- Seeded randomness owned by the room and the round, so client prediction and server agree on spread.
- A hitbox history ring buffer per player (32 ticks, 250 ms) exists in every build, even offline, so rewind code is exercised by tests early.

## Shape

```
client (Windows)                VPS
 aimval.exe  --UDP-->  aimval_server (Linux, one process, many rooms)
     |                         ^
     +--HTTPS--> lobby service (Node) -- creates rooms, issues join codes and room tokens
```

- Lobby service: `POST /rooms {map, mode}` returns a six-character code (no 0/O/1/I). `POST /join {code}` returns the map, mode, weapon, game endpoint and a short-lived room token. Rooms close when empty for 60 s.
- Game server: one Linux process hosts many rooms. Map collision is loaded once per map and shared read-only. AV12 uses authenticated UDP and signed join tokens. GameNetworkingSockets and encrypted game traffic remain open.
- Windows client: use Online to host a room or enter its code. The launcher forwards `aimval://join/<code>` to `aimval.exe --join <code>`. The HUD shows the code, phase, score and round results. Escape opens the match overlay with Resume, Settings and Leave.
- Identity: a display name at first; Discord sign-in later if the Workshop question settles on Discord.

## Netcode model

| Part | Choice | Valorant reference |
|---|---|---|
| Server tick | 128 Hz | Verified (Riot) |
| Client input | One input command per tick, sent redundantly (last 4 ticks per packet) | Riot describes a server move queue slotted by move number |
| Server move queue | Keep a small queue of upcoming moves, adjust the basis to stay healthy; if a move is missing, assume held keys continue | Riot: "we guess that they continued to hold down whatever keys were being held" |
| Own movement | Predicted on the client, reconciled on correction | Verified (Riot) |
| Remote players | Interpolated with a target of one buffered tick, user setting for more | Riot targets "one buffered frame of movement data for clients" and offers a buffering setting |
| Shots | Client sends shot with its tick and sub-tick fraction; server rewinds hitboxes to what the shooter saw (tick minus interpolation delay) and traces | Verified (Riot rewinds; no numeric limit published) |
| Rewind limit | 250 ms, a design choice, tunable | Riot says limits exist, no number |
| Snapshots | 128 Hz, delta compressed against the last acked snapshot | Design choice |

Duel snapshots carry player stance, active slot, ammo, zoom, weapon timers, health and armor.
The event stream shares the datagram and has its own cumulative acknowledgment. A room keeps up
to 64 events for up to five seconds and sends up to six pending events per snapshot, ordered by ID.
If the receiver falls behind retention, it gets a full snapshot and the remaining events.
Reconnect starts from a full snapshot and a fresh event cursor. Snapshots are authoritative for
the current scene, phase, scores and controls. Shot and Foley effects expire after 32 ticks and
are discarded after a scene change.

Tests before any human plays: a bot client with scripted inputs at 0, 40, 80 and 150 ms simulated latency and 2% loss; rewind tests that a shot at a strafing target registers with rewind and misses without it.

Network RTT appears below Client FPS in PvP rooms and in online and solo Duels.
Each new input acknowledgment measures the time from preparing its input packet for send to
receiving the server snapshot. A sample includes up to one server tick (7.8 ms) of waiting for that
snapshot. The overlay refreshes twice a second and shows the median of the last second of samples.
Packet loss estimates server-to-client loss from snapshot sequence gaps in the last five seconds,
with late arrivals filling gaps while they are in the window. Video > Stats defaults to Network RTT on
and Packet loss off. The two network stats are hidden in drills and Creator play because those modes
have no server.

## Duels

What Ryan described: pick a map, the server loads both players in and runs one realistic 1v1 situation after another, like Refrag's Duels ("Pick a map, and get thrown straight into consecutive 1v1 fights", [Refrag](https://refrag.gg/blog/refrag-modes-that-are-great-for-co-op-with-friends)). Refrag's exact rules are not public; the round flow below is AimVal's own.

Ryan's choices (2026-12-02): private rooms joined by code (no ladder); a duel bot that plays like a person and shoots back, with skill set by rank, for testing and solo play; setups drafted by agents and placed or pruned by Ryan in the Creator.

### Duel bot

The bot joins a room as a real client so it exercises the same netcode path as a friend would.

- Process: `aimval_bot --join <code> --rank <iron..radiant> [--seed N]`, headless, built on `av_sim` and `av_net`. The server can also spawn one itself for a solo room (`POST /rooms {map, mode: "duels", bot: "immortal"}`).
- It sends the same `PlayerInput` stream a player sends. It sees only what a client sees (snapshots after interpolation), so it is subject to peeker's advantage like a person.
- Skill profile per rank in `data/duels/bot-ranks.json`: reaction time (mean and spread from first visible pixel to first shot), flick model (time to target scaled by angle, overshoot chance and size), tracking error, first-shot accuracy, counter-strafe timing before shooting, spray control length, crouch and jiggle-peek habits, pre-aim quality (how close the crosshair sits to likely angles). Iron is slow and loose, Radiant is fast and tight; values are tunable data.
- Behaviors per setup role: hold an angle, peek wide, jiggle, swing late, reposition after a miss.
- Bot debug spectator view remains open.

Drills' `shooter` behavior keeps working for offline drills; the duel bot is a separate, player-shaped brain because it must move and peek, not stand and shoot.

### Setup data: `data/duels/<map>.json`

```json
{
  "map": "ascent",
  "setups": [
    {
      "id": "a-main-vs-site",
      "name": "A main push into site anchor",
      "sides": {
        "attacker": { "spawn": { "area": [[x,y,z],[x,y,z]], "yaw": [min,max] }, "loadout": "rifle-heavy" },
        "defender": { "spawn": { "area": [[x,y,z],[x,y,z]], "yaw": [min,max] }, "loadout": "rifle-heavy" }
      },
      "freezeSeconds": 1.5,
      "timeLimit": 15,
      "weight": 1,
      "tags": ["entry", "a-site"]
    }
  ]
}
```

### Round flow

AV12 carries the last settled scene with its own map, map generation, scene ID and round.
Reaction and active fight duration use 32-bit ticks, with `0xffffffff` reserved for a missing
reaction. The same scene records feed the server history and both seats' summaries.
The lobby can fetch missed records by session and seat, in pages of up to eight.
A reconnect abandons the interrupted scene and draws a fresh one. The initial
map grace is 90 seconds after the first peer joins. A later disconnected
seat has a separate 60-second reservation.

Pause and its three-second resume countdown hold the phase clock. At the end of
the countdown the same phase resumes with its remaining ticks. Death and fade
keep their shared origin. Host and guest use the same terminal summary.

1. Pick a setup by weight, skipping the last two used when possible, and randomly assign sides with the room seed.
2. Freeze: both players placed at random points in their areas with random yaw in range; movement locked for `freezeSeconds`, mouse look allowed.
3. Fight until one dies or `timeLimit` passes (draw).
4. Short result card (winner, damage, time to kill, reaction time), then the next setup. No buy phase.
5. The session ends at its scene limit or by leaving. Per-setup outcomes and reaction stats go to history.

Solo Duels: the same room flow with the duel bot as the opponent at the rank the player picks.

### Authoring setups

Both ways, per Ryan:

- Agent drafts: `tools/duels/draft-setups.mjs <map>` proposes setups from the map's minimap callouts, the spawner positions in that map's drills (pre-aim spots are real angles), and collision line-of-sight checks so both sides can actually meet. Drafts land in `data/duels/<map>.draft.json` with a reason per setup.
- Ryan's pass: Creator > Duel setups opens bundled drafts and local edits. Select a setup and side, click the map to move its spawn area, then use the height and yaw fields. Test against bot runs that setup in-process at the selected drill rank. Approve setup writes the map's approved set to `%APPDATA%/AimVal/duels/<map>.json`. Copy that file to `data/duels/` in the server's working directory and reload the cached map to publish it. Live rooms read approved setups only.

## Loadouts

The host chooses a weapon from the Early, Mid or End tier. Both players use the selected weapon and the tier's armor. The room data is in `data/rulesets/duels.json`. The current catalog has Classic, Ghost and Sheriff in Early, Stinger, Spectre, Bulldog and Guardian in Mid, and Vandal, Phantom and Operator in End. Bandit and the KAY/O emissive variants need content support.

### Code worth mining

| Project | Use | License |
|---|---|---|
| [j4asper/AIO-1v1-Plugin-CS2](https://www.github.com/j4asper/AIO-1v1-Plugin-CS2) | Ready-up flow and map switching for a two-player room | Check |
| [rockCityMath/CS2-Multi-1v1](https://github-users.yhajoa.workers.dev/rockCityMath/CS2-Multi-1v1) (successor of splewis csgo-multi-1v1) | Round reset and arena spawn handling (Ryan chose private rooms, not its ladder) | MIT (per search result, check before copying) |
| [dollannn/cs2-retakes](https://github.com/dollannn/cs2-retakes) | Spawn editing commands and per-site spawn data | Check |

These are CounterStrikeSharp (C#) plugins. Port ideas and data shapes, not code, unless the license allows it.

## Ruleset

Duels use the VALORANT movement calibration (`data/rulesets/valorant.json` over `upstream.json`), the same for both players in a room. `engine/net` compiles the calibration into `network_movement_rules()`, so the server simulation and every client share the same numbers. The game UDP version (`AV12`, `gameUdpVersion` in `engine/net/include/av/net/transport.hpp`) rejects clients and servers with earlier transport layouts. The client setting and `--movement-ruleset` select movement in drills and Creator play. The server status reply names the compiled ruleset (`movementRuleset`).
