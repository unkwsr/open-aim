# M8 shared ability architecture

## Summary

- M6 already exposes Jett, Neon and Chamber in the collection and agent picker, but selection does not enter `DrillRound`.
- Keep one deterministic ability state per simulated player, beside movement and weapon state, and share the ability tick function between drill and PvP simulation.
- Convert bound ability actions into edge/held input in the client, then execute abilities before movement, weapon fire and damage resolution.
- Put tunable values and per-scene enablement in rules data; keep transient state and event output in `engine/sim` with no platform dependencies.
- M8 acceptance should replay seeded ability traces through the same sim path and compare state and events each tick.

## Upstream sources

| file | line or beautified range | what it proves |
|---|---:|---|
| `.upstream/open-aim/app/agent-picker.js` | 10-19, 54-56, 112-123 | Agent ids, ability actions, defaults, persistence key `aim-agent`, and selection restart behavior. |
| `.upstream/open-aim/app/site/local/jett-kit.mjs` | 3-5, 6-31, 40 | Jett deterministic primitive fields, per-round ability enablement and Updraft/glide state snapshot. |
| `.upstream/open-aim/app/site/local/neon-kit.mjs` | 1-15, 25-32, 41-72, 75-85 | Neon tuning, allowed scene conditions, edge driven sprint/slide state, weapon holster and snapshot fields. |
| `.upstream/open-aim/app/site/local/chamber-kit.mjs` | 1-18 | Chamber weapon swap semantics, independent magazines, unlimited uses in the upstream trainer and active weapon snapshot. |
| `.upstream/open-aim/app/site/local/chamber-hud.mjs` | 1-5, 15-18 | Chamber HUD is driven by simulation snapshot state, with two ability slots. |
| `docs/parity/parity.json` | 12, 59-63 | Existing parity ownership is `engine/sim/abilities`; the three kits are M8 rows and agent picker is already done. |
| `docs/PLAN.md` | M8 section | M8.1 Jett, M8.2 Neon, M8.3 Chamber; gate is `ability traces pass`. |

## Values and formats

- Upstream agent persistence uses localStorage key `aim-agent`; accepted ids are `jett`, `neon`, `chamber`, with Jett fallback (`agent-picker.js:19`). AimVal's equivalent is its `.ui.json` `agent` field, normalized to those three ids (`game/screens/ui_preferences.cpp:22-28, 76-78, 101-105`).
- Current AimVal bindings include `ability1`, `ability2`, `ability3`, `ultimate`; `ads` already serves weapon alternate fire / aim in the current settings vocabulary (`apps/client/menus.cpp:356-364`). Existing input sample has primary `fire`, `reload`, and `alternate` booleans (`engine/sim/include/av/sim/drill_round.hpp:76-83`).
- M8 input should retain semantic actions, not encode agent names in key codes: `ability1Pressed`, `ability2Pressed`, `ability3Pressed`, `ultimatePressed`, `alternateHeld` and ordinary `fireHeld`. Press edges matter for toggles and one shot abilities. AimVal's settings own configurable bindings.
- Suggested common snapshot: `agentId`, `activeSlot`, `charges[4]`, `cooldownTicks[4]`, `mode`, and kit-specific compact fields. A separate ordered `AbilityEvent` list records accepted/rejected activation, start/end, projectile/shot, hit, kill refill and weapon swap. Integers and enums only; no strings per frame except stable agent id at setup.
- Use integer simulation ticks as the canonical clock. Existing `av::sim::tick_seconds` drives 128 Hz online simulation, while drill frame advancement can call zero or multiple sim steps depending on elapsed time (`apps/client/online_session.cpp:354-355`; `apps/client/frame_loop.cpp:825-832`).
- Do not copy balance numbers from the JS examples into rules without reviewing the pinned upstream source and M8 parity scope. For reference only, the readable Neon module lists speed multiplier 1.35, equip 0.6 s, unequip 0.2 s, slide speed 12 m/s, slide duration 0.6 s, minimum speed 3 m/s and buffer 0.1 s (`neon-kit.mjs:2-10`). Jett and Chamber modules explicitly enable unlimited uses for this trainer (`jett-kit.mjs:5`; `chamber-kit.mjs:12-14`), so use those as trainer behavior evidence, not VALORANT competitive economy defaults.

## Current AimVal state

- Collection catalog lists all three agents and their shown kit names (`game/screens/collection_catalog.cpp:182-193`). UI preference load/save persists agent id, with Jett default (`game/screens/ui_preferences.cpp:22-28, 76-78, 101-105`).
- The in-round `N` handler opens the picker only outside online, play-test and menu-flow modes (`apps/client/frame_loop.cpp:788-799`). Selecting a menu entry updates UI preferences and returns `MenuAction::start` (`apps/client/menus.cpp:644-655`). The agent id is not passed into round construction in these hooks.
- `DrillRound::State` owns one `PlayerState`, `WeaponState`, rules JSON, weapon and tick; `DrillInput` lacks ability fields (`engine/sim/src/drill_round.cpp:91-122`; `engine/sim/include/av/sim/drill_round.hpp:76-103`).
- Current drill tick order is movement, kill-volume handling, actor spawn/update and weapon step, with damage handled by shot resolution (`engine/sim/src/drill_round.cpp:354-402`, damage path 234-267). Abilities must be inserted before movement when changing movement, and before `step_weapon` for weapon-state abilities.
- Scene doc v2 rules type duration, scoring, weapon, player movement, fire mode, death, ammo, and preserves other rule keys as `extras` (`engine/sim/src/scene_doc.cpp:924-967`; `engine/sim/include/av/sim/scene_doc.hpp:399-401`). That provides a compatibility seam for optional `agent` and `abilities` rules, but typed validation is preferable before relying on extras.
- Keybind UI exposes ability1/2/3/ultimate (`apps/client/menus.cpp:354-364`), but drill input conversion and online input conversion currently only map movement, fire, reload, aim, and shot count (`apps/client/online_session.cpp:310-374`; drill input application is called at `apps/client/frame_loop.cpp:801-807`).
- Drill render receives camera, weapon view, crosshair/HUD and actor models from `DrillSession` (`apps/client/frame_loop.cpp:832-856`). The sim currently exposes pose, weapon, bots, effects and result, but no ability view (`engine/sim/include/av/sim/drill_round.hpp:102-110`). `DrillAudio` derives cues from round state and deltas, making ability events a natural audio seam (`apps/client/drill_audio.cpp:28-45, 83-124`).
- PvP `PlayerState` currently contains id plus movement only, and snapshot contains tick, two players and optional duel state (`engine/net/include/av/net/snapshots.hpp:12-29`). OnlineSession sends `PlayerInput` and locally steps a separate weapon state; it has no ability actions or ability simulation (`apps/client/online_session.cpp:344-374`).
- Viewmodel data currently projects weapon motion state, including ADS, movement, fire and reload, from `OnlineSession` (`apps/client/online_session.cpp:400-414`); drill equivalent is populated from the drill session (`apps/client/frame_loop.cpp:832-835`). Add kit presentation through a sim view object, not renderer-owned gameplay state.

## Implementation plan for a smaller model

1. Create `engine/sim/include/av/sim/abilities.hpp` and `engine/sim/src/abilities.cpp`. Define `AgentId`, `AbilityInput`, `AbilityRules`, `AbilityState`, `AbilityView`, and `AbilityEvent`. State belongs to each simulated player instance, not UI preferences, shared static storage, or renderer state. Keep it trivially copyable and deterministic.
2. Extend `DrillInput` with action edges/held values and extend `DrillRound::State` with the selected agent, loaded ability rules and `AbilityState`. Pass the selected agent from the UI preference when creating a drill. Existing `DrillOptions` is the likely construction seam; inspect its call sites before implementation (`engine/sim/include/av/sim/drill_round.hpp`; `game/modes/drill_session.cpp`).
3. Add typed optional scene rules: an `agent` default and per-scene `abilities` enable mask or override object. Suggested precedence: explicit scene agent overrides player preference; otherwise player preference selects kit. Scene ability mask can disable abilities or opt a drill into a named subset. Ruleset files provide shared default tuning; scene values override only supplied keys, matching recursive ruleset conventions (`engine/sim/include/av/sim/movement.hpp:64-69`).
4. Define one sim tick pipeline and call it from both drill and authoritative PvP: collect normalized input edges; start/end kit modes and cooldowns; apply ability movement modifiers/forces; run movement/collision; spawn/update bots; resolve primary and ability weapons in deterministic order; apply damage and kills; apply kill-triggered refills; finalize event list and view snapshot. For abilities that depend on post-movement ground contact, use prior tick contact for activation and current contact for next state, as existing movement state is updated in `MovementRules::step` (`engine/sim/include/av/sim/movement.hpp:39-50, 75-80`).
5. Keep shared resource and cooldown primitives generic, with one small handler per kit. Charges decrement only after activation validation succeeds. Cooldowns are absolute ready ticks. Refills happen after the kill is confirmed by authoritative damage, clamp to configured maximum and emit an event. Unlimited trainer mode is an explicit rules flag. Jett dash/Updraft/Blade Storm, Neon sprint/slide/Overdrive, and Chamber Headhunter/Tour de Force must each specify which slot uses charges, cooldown, ammo, kill refill, weapon swap and movement override. Do not make the three M8 tasks define these shared conventions independently.
6. Bot agents use the same state and tick code, but the bot decision layer emits `AbilityInput` from its policy; it does not call renderer or platform input APIs. Missing bot policy means abilities remain unused, not auto-cast. Scene actors' existing `body.look` describes a rendered agent model and is not the human player selection field (`engine/sim/include/av/sim/scene_doc.hpp:210`).
7. Return `AbilityView` and events from sim. Drill HUD/render reads the view for charges, cooldowns, active mode and active weapon. Audio consumes events after each tick, analogous to existing fire/hit/kill delta processing. Viewmodel presentation consumes selected kit/mode/action timestamps beside existing `ViewmodelInput` values. All assets remain looked up by the client through asset/audio/render layers.
8. For PvP, normalize ability buttons and alternate-fire edges into `PlayerInput`; replicate selected agent and authoritative ability view in `net::PlayerState`/snapshot. Server owns cooldown, charges, movement effects, weapon state, damage and kill refills. Client may predict the same pure sim transitions and reconcile from authoritative snapshot, following existing movement prediction. Extend snapshot encoding, equality, history and tests together (`engine/net/include/av/net/snapshots.hpp:12-29`; `engine/net/src/snapshots.cpp:42-159`).
9. Preserve the module boundary: `engine/sim` depends on `core` only (`docs/SPEC.md`, Architecture / Modules); input bindings, audio playback, HUD drawing, asset loading and network transport stay outside sim. Sim emits values/events, never platform handles or headers.

## Tests and evidence

- Add one `aimval_ability_traces` ctest target to `apps/tests/CMakeLists.txt`, backed by a small `aimval_tests --ability-trace <file>` or named fixture dispatch. Existing `aimval_drill_traces` shows the local trace registration pattern (`apps/tests/CMakeLists.txt:73-85`).
- Extend the readable upstream trace patch/recorder under `tools/trace`: capture agent id, normalized action edges/held buttons, ability state before/after each tick, accepted ability events, movement pose/velocity, equipped weapon/ammo, shots/hits/damage, kills and refill/cooldown transitions. Current recorder validates fixed 128 Hz, inputs, camera and player finite values (`tools/trace/record.mjs:104-120`); current patch captures per-shot damage (`tools/trace/patch-trace.cjs:27-35`).
- Use deterministic fixtures that isolate activation edge vs held input, blocked activation, cooldown boundary, charge exhaustion/refill, kill refill ordering, movement ability collision, switching weapon during active kit weapon, death/reset, disabled scene kit, bot input and two-player snapshot round-trip.
- Compare integer state and event ordering exactly. Compare floating pose, velocity and damage using existing trace tolerances in `apps/tests/sim_drill_trace.cpp` as the baseline; choose no looser tolerance than movement/combat traces. Require exact tick, agent, charge, cooldown, mode, weapon, event type/slot and kill/refill fields. Record any float tolerance explicitly in the fixture metadata.
- Trace origin must be the pinned upstream 1.4.3 at `f74986c`; the trace tool uses the local upstream clone and outputs only to `traces/` or `build/tmp` (`tools/trace/record.mjs:97-100`). For FModel-derived mechanics, traces must state the matching export version and evidence file rather than treating the JS-only trainer as the game authority.
- Acceptance: all three kits execute the same shared tick pipeline; every input to output state transition replays deterministically; disabled abilities are no-ops; server snapshot round-trip retains visible authoritative ability state; `ctest -R ability` passes with upstream traces available. The M8 gate phrase is `ability traces pass` (`docs/PLAN.md`, M8).

## Risks and open questions

- Scope lists Jett dash, Updraft and Blade Storm, but collection catalog also shows Cloudburst; determine whether Cloudburst is intentionally excluded from M8.1 or a parity row omission (`docs/PLAN.md`, M8.1; `game/screens/collection_catalog.cpp:183-185`).
- Catalog maps Neon `ability3` to High Gear and `ads` to Slide (`game/screens/collection_catalog.cpp:187-189`), while upstream `neon-kit.mjs` wires sprint and slide through E and right-click (`neon-kit.mjs:41-50`). Reconcile AimVal action-slot mapping with imported VALORANT keybind semantics before implementation.
- Collection maps Chamber Headhunter to `ability2` and Tour de Force to ultimate (`game/screens/collection_catalog.cpp:190-192`); upstream trainer documents Q and X custom action names (`chamber-kit.mjs:1-9`). Define the stable semantic mapping once.
- Existing PvP movement sim is shared, but weapon fire is currently client-local while server validates shot views and damage in room code (`apps/client/online_session.cpp:363-374`; `engine/net/src/rooms.cpp:424-464`). Ability weapons need explicit server authority and snapshot ownership before any Chamber implementation.
- The upstream modules describe a trainer subset and unlimited uses, not necessarily all current competitive rules. Verify mechanics against the pinned trace/runtime and version-matched asset exports before claiming parity.
- Existing `N` picker is explicitly disabled online, so PvP agent selection needs a lobby/session choice and join/setup serialization, not a live menu-only preference change (`apps/client/frame_loop.cpp:788-799`; `apps/client/online_session.cpp:175-207`).

## Parity rows to update

- `agents` row: status and implementation owner for common state/input/event/snapshot architecture (`docs/parity/parity.json:12`).
- `jett`, `neon`, `chamber` rows: source provenance and done status only after their fixtures and trace evidence pass (`docs/parity/parity.json:59-62`).
- `sounds` row: ability cue coverage if the M8 implementation ports ability audio (`docs/parity/parity.json:59`).
- `agent-picker` is already done; update it only if the online picker/session behavior changes (`docs/parity/parity.json:63`).

Dependency order: shared ability types, state and tick contract first; normalized input and scene rules second; Jett movement hooks plus trace fixture third; shared HUD/audio/viewmodel projection fourth; Neon handler and fixture fifth; Chamber weapon/ammo handler plus server authority and snapshot extension sixth; combined three-agent trace suite and parity closure last.
Shared contract details

- `AbilityInput` should carry action edges separately from held state. A held key may sustain a mode such as sprint or channeling; a press edge must occur once even if the render frame spans multiple simulation ticks. The current online loop consumes jump/reload edges once and then clears those bits (`apps/client/online_session.cpp:354-375`), which is a model for one-shot ability presses.
- Ability handlers should return movement modifiers, weapon overrides and events rather than mutating renderer objects. `MovementModifiers` already carries weapon run speed and zoom movement ratio into sim (`engine/sim/include/av/sim/movement.hpp:59-62`). Extend this conceptual seam only where abilities need force, speed cap, forced crouch or blocked jump.
- Keep `AbilityView` a read-only projection. It can be copied into render frames and snapshots without making presentation timing authoritative. The client may format cooldown display from `readyTick - snapshotTick`; no sim float countdown is needed.
- Add an explicit reset policy for round restart, player death and agent change. Existing drill reset paths reset movement and weapon state, while online duel round reset reconstructs weapon state (`engine/sim/src/drill_round.cpp:160-166`; `apps/client/online_session.cpp:335-342`). Ability state must join the same lifecycle.
- Rules need independent flags for `enabled`, `unlimited`, and per-slot availability. A scene's `agent` chooses a kit; an omitted `agent` can inherit the player's saved choice. A scene with abilities disabled must retain ordinary movement and firing byte-for-byte where possible.
- Input normalization should preserve the distinction between alternate fire and ADS. Neon slide uses alternate fire while sprinting upstream (`neon-kit.mjs:49-50`), but AimVal currently records `alternate` in the drill path and maps online `ads` to aim (`apps/client/online_session.cpp:351-353`; `engine/sim/src/drill_round.cpp:393-401`). Resolve that distinction before binding `alternateHeld` to slide.
- Primary and ability shots need one deterministic ordering. Define whether a same-tick kill can refill a shot consumed earlier in that tick; recommended order is consume ability ammo, resolve all damage, then apply kill refills for the next tick. Record this order in trace rows.
- For online movement abilities, prediction requires the same ability handler and rules on client and server. For projectile, hitscan or damage-producing ultimates, the server must be authoritative, and client predicted damage must not be accepted as authority.

Trace row schema proposal

- Header row: `schema`, `sourceCommit`, `sourceVersion`, `rulesHash`, `seed`, `tickRate`, `agentId`, `scenario`, `fixtureVersion`.
- Per-tick identity/input: `tick`, `input.abilityPressed`, `input.abilityHeld`, `input.alternatePressed`, `input.alternateHeld`, `input.firePressed`, and `input.fireHeld`.
- Per-tick pre/post state: `position`, `velocity`, `grounded`, `agentId`, `activeMode`, `activeSlot`, `charges`, `readyTicks`, `activeWeapon`, `weaponAmmo`, and `weaponHolstered`.
- Per-tick events: ordered array of `{type, slot, accepted, reason, targetId, amount, ammoDelta}`. Use stable enums serialized to strings by the trace tool, while sim stores compact enum values.
- Per-tick outputs: movement pose, shot records, impact records, damage, kill target ids, refill changes and resulting snapshot hash. The trace should distinguish an ability shot from a primary weapon shot.
- Keep the upstream recorder patch narrow and anchored like the existing replacements in `tools/trace/patch-trace.cjs:17-35`; add readable helper logic in `tools/trace/worker-trace.mjs`, not minified bundle edits beyond the existing patch seam.
- Record both raw action edges and normalized ability actions. This distinguishes an input binding error from a sim transition error and lets a fixture prove one activation per physical press.
- The trace comparator should fail on missing or extra events even if final positions happen to match. State-only endpoint comparison can hide a one-tick order difference that affects cooldown or damage.

Suggested fixture matrix

| fixture | required assertions |
|---|---|
| `jett-updraft-edge` | one activation on press, no repeat while held, charge spent once, movement starts at defined tick |
| `jett-dash-wall` | blocked or truncated dash follows collision contract; final position and event match upstream |
| `jett-bladestorm-hit` | equip, fire, ammo decrement and kill refill order are exact |
| `neon-sprint-slide` | equip delay, alt-fire edge, minimum speed, forced crouch and slide end ticks match |
| `neon-fire-holster` | firing exits sprint and weapon returns after configured delay |
| `chamber-swap-ammo` | each ability weapon retains its magazine across swaps and preserves underlying loadout |
| `scene-disabled-kit` | ability inputs emit no events and do not change movement or weapon state |
| `bot-and-snapshot` | bot uses same transition code; network state survives encode/decode and prediction replay |

- For each fixture, include at least one tick before activation, the activation tick, one transition boundary and one tick after the boundary. Boundary coverage catches off-by-one errors in integer cooldown and duration comparisons.
- Tolerance proposal: compare `tick`, inputs, agent, enum state, charge counts, cooldown-ready ticks, weapon/ammo, event order, damage, kill and refill exactly. Compare positions and velocities using the strictest tolerance already used by corresponding upstream movement/combat trace fields. Do not introduce a blanket percentage tolerance.
- Suggested command after the implementation exists: `cmake --build --preset dev` followed by `ctest --preset dev -R ability --output-on-failure`. This research task did not run either command, and currently there is no ability target or ability trace fixture.
- If recorder output is unavailable for a specific mechanic, label the fixture as a self-check with provisional upstream parity. Do not represent a synthetic expected trace as an upstream golden trace.