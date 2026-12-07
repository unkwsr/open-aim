# S34 Duel ability state wire research

Research for openVaim 1.5.0 port task S34: how upstream at `91eb5be` handles Duel ability state, how AimVal's AV12 wire is structured, and the smallest wire change to populate `OnlineSession::ReplicatedAbilityState` online.

## 1. Upstream ability replication at 91eb5be

Upstream `open-aim` at `91eb5be` has **no multiplayer Duels, no room/relay server, and no remote ability replication**.

- **Architecture**: `app/main.js:1108-1112` and `docs/architecture.md:5-23` run a local HTTP server on `127.0.0.1:8000` inside Electron with all internet requests blocked. The only `WebSocket` usage (`ws://127.0.0.1:8146`) in `app/site/local/native-link.mjs:50-63` and `app/site/local/threaded-game-bridge.mjs:19-21` streams local frames/mouse events to an experimental local Godot renderer. `app/aim-rush-room.js:1-14` adjusts local Aim Rush bot counts and mirror flags, not networked rooms.
- **Upstream Duels**: What the lobby calls "Agent duels" (`app/match-lobby.js:66-67`) are single-player bot scenarios: `ISO ULT` (`app/site/local/iso-duel-bot.mjs:1-5`, `app/site/local/iso-duel-hud.mjs:1-6`) and `COUNTER RAZE ULT`. In `ISO ULT`, the opponent is a local deterministic bot stepped by `isoDuelUpdate` inside `app/site/next/js/BiMsX6Xn.js:4801,4814`, which reads/writes only `position`, `crouch`, `air`, and `isoShield` (`app/site/local/iso-duel-bot.mjs:104,125-128`).
- **Single-player ability state**: Jett, Neon, and Chamber abilities run strictly inside the local single-player simulation (`app/site/next/js/CnrSARj_.js:22-26`), which owns all state and builds local HUD/audio/viewmodel snapshots each tick:
  - Jett: `jettFields` and `jettExtraSnapshot` (`app/site/local/jett-kit.mjs:4,40`: `updraft{charges,at,active}`, `bladestorm{active,knives}`, `gliding`) plus `CP` and `fP` (`app/site/next/js/CnrSARj_.js:26`: `tailwind{phase,elapsedTicks,charges,kills,dirX,dirZ}`, `cloudburst`).
  - Neon: `neonFields` and `neonSnapshot` (`app/site/local/neon-kit.mjs:11,80-91`: `highGear`, `sprinting`, `sliding`, `holstered`, `slideAge`, `equipAt`, `awayAt`, `unequipSeconds`, `airborne`, `jumpAt`, `landAt`, `crouching`, `crouchAt`).
  - Chamber: `chamberFields` and `chamberSnapshot` (`app/site/local/chamber-kit.mjs:9,17-19`: `active`, `chAmmo_headhunter`, `chAmmo_tourdeforce`).
- **Fields, rate, authority**: None over the network. Local single-player simulation is the sole owner of all ability state.

## 2. AV12 protocol structure and gaps in AimVal

- **Versioning and framing**:
  - `engine/net/include/av/net/transport.hpp:14-30` and `rust/av_net_codec/src/transport.rs:6-41` define `gameUdpVersion = "AV12"`, `adminProtocolVersion = "AV3"`, `maxDatagram = 1024`, `sealedOverhead = 45`, and `maxSealedBody = 979`. Every game UDP datagram begins with the 4-byte `"AV12"` prefix (`transport.rs:152-155`).
  - `apps/server/status.hpp:42-44` reports `gameUdpVersion` and `adminProtocolVersion` in `AIMVAL_STATUS v1`. `services/lobby/lobby.mjs:632-641` and `services/lobby-rs/src/lobby.rs:635-651` expose them on `/aimval/lobby/health` (`lobbyApiVersion = 2`).
  - `apps/client/online_session.cpp:129-132,289,306,346` calls `av::net::require_lobby_protocols()` (`engine/net/include/av/net/lobby_protocol.hpp:13-28`), which rejects joins with `"Update AimVal to join"` if `gameUdpVersion != "AV12"`.
  - C++ wrappers in `engine/net/src/{transport,moves,snapshots,events}.cpp` marshal to Rust codecs in `rust/av_net_codec/src/{transport,moves,snapshots,events}.rs` via `rust/av_net_codec/include/av_net_codec.h`.
- **Current Duel runtime gap**:
  - Online Duels currently hardcode KAY/O (`game/screens/combat_report.hpp:15`, `apps/client/frame_loop.cpp:1865,2103`, `apps/client/online_session.cpp:1402`) and `DuelRoom` (`engine/net/src/duels.cpp`) does not instantiate `av::sim::AbilityRules` or `AbilityState`.
  - S29 added `OnlineSession::ReplicatedAbilityState` (`apps/client/online_session.hpp:76-84,245`) and reads `replicated_abilities_` in `OnlineSession::step` (`apps/client/online_session.cpp:986-1010`) and `OnlineSession::combat_feedback` (`apps/client/online_session.cpp:1142-1153,1194-1215`) to drive `DrillAudio::ability_step`, `neon_foley`, and `remote_ability_step` (`apps/client/drill_audio.cpp:183-336`). Nothing in `engine/net` or `OnlineSession` populates `replicated_abilities_` outside unit tests (`apps/tests/mode_presentation_tests.cpp:1067-1230`).
- **Candidate transport paths**:
  1. **Client input (`Kind::input`, 128 Hz, 4-tick redundant `MoveBatch`)**: `av::sim::PlayerInput::buttons` (`engine/sim/include/av/sim/player_input.hpp:14`) is a `uint32_t` with bits `0..9` assigned (`engine/sim/include/av/sim/movement.hpp:20-24`, `engine/net/include/av/net/moves.hpp:10-15`) and bits `10..31` free. Note: `engine/sim/include/av/sim/abilities.hpp:276-281` currently assigns `abilityButtonC`/`abilityButtonQ` to `1u<<8`/`1u<<9`, colliding with `secondZoomButton`/`burstViewButton` in `moves.hpp:14-15`.
  2. **Snapshot (`Kind::snapshot`, 128 Hz, delta-compressed)**: `encode_snapshot` / `decode_snapshot` (`rust/av_net_codec/src/snapshots.rs:9,433-444,551-554`) pack delta bits for both seats into a single `uint64_t` (`PLAYER_FIELD_COUNT = 30`, `ROOM_CAPACITY = 2`, 60 of 64 bits used). Exactly **4 mask bits** (2 per player) remain before widening the mask, and `decode_snapshot` rejects any non-zero bits above bit 59 (`snapshots.rs:552`).
  3. **Event stream (`EventPayload` inside `Kind::snapshot`, reliable-ordered, up to 6 events/snapshot within 947 bytes)**: `WireEvent` (`events.hpp:86-87`, `events.rs:87-97`) uses kinds `0..8`, leaving `9..255` free. Short-lived cues (`effectLifetime = 32` ticks) like `ShotEvent` and `FoleyEvent` already share this stream (`rooms.cpp:114-121`), and `SkinsEvent` (`expiry = 0`) carries durable per-seat metadata.
  4. **New UDP `Kind`**: `Kind` (`transport.hpp:25-30`) uses `1..21`. A separate message would bypass snapshot ack/baseline, desync from `Client::remote_view()` interpolation (`client.cpp:195-297`) and `generation` resets, and increase packet rate.

## 3. Recommended AV13 change, compatibility, and test plan

Because upstream does not replicate Duels, AimVal should follow its existing server-authoritative Duel architecture (`DuelRoom` runs `av::sim::ability_before_movement`, `ability_after_movement`, and `ability_on_kill`; client runs the same deterministic sim in `OnlineSession::predict` for local seat reconciliation and `replicated_abilities_[local_seat]`, while `Snapshot` + `EventPayload` feed `replicated_abilities_[remote_seat]`).

### Smallest wire change

Ride inside `Kind::input` and `Kind::snapshot` (no new UDP `Kind`):

1. **Input (`MoveBatch` / `PlayerInput`, 0 extra bytes per move)**:
   - Shift `abilityButtonC`, `Q`, `E`, `X`, `Alternate`, `Fire` (`abilities.hpp:276-281`) to free `PlayerInput::buttons` bits `10..15`, and clear press-only ability bits on packet-loss hold fallback in `MoveQueue::take` (`moves.cpp:148-150`).
   - Carry each seat's `AgentId` (`uint8_t`) in `Kind::connect` and `MoveBatch` alongside `SlotSkins` (`client.cpp:339,382-383`), or in `DuelSetup`/room options if server-assigned.
2. **Continuous ability state (`PlayerState` in `Snapshot`, 1 delta bit per seat = 2 of 4 free `u64` mask bits)**:
   - Add one packed `uint32_t ability` field to `net::PlayerState` (`snapshots.hpp:19-29`, `PLAYER_FIELD_COUNT` `30 -> 31`, `62 <= 64` mask bits):
     - `agent` (3 bits) + `enabled` (1 bit)
     - Jett: `tailwindPhase` (2 bits: `0..3`, drives `tailwindPrimed`, `tailwindDashing`, and `drill_audio.cpp:224-225` `equip-dash` transition), `updraftActive` (1 bit), `gliding` (1 bit), `bladestormActive` (1 bit), `blades` (3 bits: `0..5`)
     - Neon: `highGear` (1 bit, gates `neon_foley` and suppresses standard `FoleyEvent` footsteps/jump/land at `online_session.cpp:1143-1148`), `sprinting` (1 bit), `sliding` (1 bit), `holstered` (1 bit)
     - Chamber: `chamberActive` (1 bit), `chamberSlot` (1 bit: Headhunter vs Tour de Force), `chamberAmmo` (4 bits: `0..8`)
     - Remaining 10 bits reserved for charges/cooldowns or later expansion.
   - Copy `ability` into `RemoteView` (`client.hpp:33-42`, `client.cpp:283-296`) using the midpoint sample (`alpha < 0.5 ? older : newer`) like `weapon`. Unchanged ticks emit 0 delta bytes.
3. **One-shot transition and Blade Storm cues (`EventPayload`, `WireEvent::Ability = 9`, `expiry = now + effectLifetime`)**:
   - Add `AbilityCueEvent { uint8_t seat; uint8_t cue; uint8_t pellets; }` (`3` payload bytes) for discrete transitions consumed by `DrillAudio::step_abilities` (`drill_audio.cpp:210-239`): `jettPrime`, `jettDash`, `jettUpdraft`, `jettBladeEquip`, `jettBladeThrow`, `jettBladeBurst`, `neonHighGear`, plus optional `chamberEquip`.
   - `ShotEvent` (`events.hpp:24-32`) continues carrying tracers and wall decals; when `bladestormActive` is set, suppress duplicate stock `enemy_fire` or route Blade Storm audio from `AbilityCueEvent` / `ShotEvent` cleanly. (Chamber and Blade Storm weapon shots also require `CombatLoadout` / `DuelRoom` support for `AbilityWeaponRequest`.)

### Protocol version and compatibility impact

- **Version bump required**: `gameUdpVersion` must bump from `"AV12"` to `"AV13"` (`transport.hpp:17`, `transport.rs:9`), because `decode_snapshot` (`snapshots.rs:552`) rejects bit 60+ in the `u64` mask and `read_payload` (`events.rs:333`) rejects unknown `WireEvent` tags.
- **Existing AV12 clients**: Blocked cleanly at join preflight with `"Update AimVal to join"` (`lobby_protocol.hpp:24-26`) and dropped on raw UDP (`transport.rs:152-155`).
- **Game server (`aimval_server`, `apps/server/`)**: Must roll out `"AV13"` together with the client (`status.hpp:42`).
- **Lobby / relay (`services/lobby/lobby.mjs:632-638`, `services/lobby-rs/src/lobby.rs:635-651`)**: Does not inspect game UDP bodies and proxies `gameUdpVersion` dynamically from `AIMVAL_STATUS v1`, so `lobbyApiVersion = 2` and `adminProtocolVersion = "AV3"` require no protocol change (only `services/lobby/test/lobby.test.js:97-106` fixtures reference `'AV12'`).

### Test plan

1. **Codec tests (`rust/av_net_codec/tests/codec_tests.rs`, `apps/tests/net_transport.cpp`)**: Verify `"AV13"` header acceptance and `"AV12"` rejection; round-trip `MoveBatch` with ability bits `10..15` (no zoom/burst collision) and `MoveQueue::take` edge clearing; round-trip `Snapshot` delta encoding for `PlayerState::ability` (unchanged = 0 delta bytes, `generation` reset = full baseline); round-trip `WireEvent::Ability` with `effectLifetime` validation.
2. **Prediction and authority (`apps/tests/duel_round.cpp`)**: Verify Jett (Tailwind, Updraft, Blade Storm), Neon (High Gear, slide, fire-cancel), and Chamber (Headhunter, Tour de Force) match between `OnlineSession::predict` and `DuelRoom::step` with zero mispredictions and clean death/round-reset behavior.
3. **Loopback positioned audio (`apps/tests/mode_presentation_tests.cpp`, matching `"D9 both Duel clients route positioned audio over loopback"` at line 925)**: Run two `OnlineSession` + `DrillAudio` clients over `Rooms` + `UdpSocket` loopback without calling `set_replicated_ability` directly:
   - Jett: seat 0 primes/dashes, updrafts, equips and throws/bursts Blade Storm; verify seat 1 records positioned `remote_ability_requested` for `jett/prime`, `jett/dash`, `jett/updraft`, `jett/equip`, `jett/equip-dash`, `jett/throw`, and `jett/burst-*`.
   - Neon: seat 0 activates High Gear, runs, jumps, lands, and slides; verify seat 1 records positioned `neon/equip`, `neon/bar-*`, `neon/run-*`/`neon/sprint-*`, `neon/jump-*`, `neon/air-*`, `neon/land-*`, `neon/slide-*` and suppresses standard `Cue::step`/`Cue::jump`/`Cue::land`.
   - Death silencing: kill seat 0 during High Gear / Blade Storm and verify seat 1 fades looping/slide/air voices and emits zero post-death ability cues.
