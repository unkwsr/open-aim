# M8.2 Neon kit

## Summary
openVaim implements Neon as a player-side High Gear sprint and one reusable slide, not a full VALORANT kit (`.upstream/open-aim/app/site/local/neon-kit.mjs:1-10`).
High Gear and slide are unlimited; there is no charge, energy, depletion, or cooldown counter in the kit state (`neon-kit.mjs:8,11,31-72`).
The slide is triggered by alternate fire while High Gear is out, after sprint activation, with a 0.1 second input buffer (`neon-kit.mjs:48-59`).
Fast Lane and Relay Bolt have no Neon implementation in this code path; Neon ultimate audio samples do not establish gameplay (`app/site/aim-audio/neon.mjs:1-14`).
AimVal's current drill tick has no agent input/state path and applies movement before weapons (`engine/sim/src/drill_round.cpp:354-401`).

## Upstream sources

| file | line or beautified range | what it proves |
|---|---:|---|
| `app/site/local/neon-kit.mjs` | 1-16 | Kit scope, tuning, player state keys, eligibility, unlimited policy. |
| `app/site/local/neon-kit.mjs` | 25-72 | Tick ordering, inputs, sprint/equip, slide gate, forced movement, holster/fire behavior. |
| `app/site/local/neon-kit.mjs` | 75-85 | Snapshot fields consumed by HUD, camera/arms, and audio observer. |
| `app/site/local/neon-hud.mjs` | 19-32, 34-75 | 128 Hz display timing, key label fallback, one slide pip and activation ring. |
| `app/site/aim-audio/neon.mjs` | 1-14, 16 onward | Events and sample categories; comments identify Wwise mixing as approximation. |
| `app/site/next/js/CnrSARj_.js` | line 14 and line 37 | Bundle imports Neon kit and invokes it during input/sim processing; second range includes speed and forced movement application. |
| `app/site/next/js/CnrSARj_.js` | line 21 | Large one-line chunk includes request hooks for sim inputs; use readable kit as behavior authority. |
| `app/site/local/neon-kit.mjs` | 2-10 | Values cite export identifiers and `previews/neon/NEON-EXPORT.md`; source comments state origin. |

## Values and formats

Tuning is declared in centimeters converted to meters in source: `sprintSpeed=1.35`, `unarmedRunSpeed=6.75`, `equipSeconds=0.6`, `unequipSeconds=0.2`, `slideSpeed=12`, `slideSeconds=0.6`, `slideMinSpeed=3`, `slideBufferSeconds=0.1` (`neon-kit.mjs:2-10`). The comments map the values to 135 percent run boost, 675 cm/s unarmed speed, 1200 cm/s slide, and 300 cm/s minimum.

High Gear E press sets `neOn=1`, `neAt=tick`, and clears `neOff`; it does not boost speed until elapsed ticks reach `round(0.6/dt)` (`neon-kit.mjs:41-48,70-72`). Pressing E while active calls `putAway`, setting `neOn=0`, `neOff=tick+round(.2/dt)`, and `neAwayAt=tick` (`neon-kit.mjs:41-45`). Firing while High Gear is active also puts it away; fire is blocked while active or until `neOff` expires (`neon-kit.mjs:46-48,67-69`).

Slide input is `edges.neonSlide`, documented as alternate fire/right mouse, while `neOn===1`; it stores `neBuf=tick`. To start, slide must be enabled, no slide may be active, sprint must be primed, player must be grounded, buffer age must be at most `round(.1/dt)`, and horizontal velocity magnitude must be at least 3 m/s (`neon-kit.mjs:48-55`). The buffer is consumed on activation or expires after the window (`neon-kit.mjs:55-59`).

Slide direction is the normalized current horizontal velocity. For ticks with age `< round(.6/dt)`, it overwrites horizontal velocity with direction times 12 m/s, forces crouch and suppresses jump; at expiration it deletes `neSlide` (`neon-kit.mjs:60-66`). No separate cooldown exists. After slide, High Gear is immediately off and the weapon is available, because slide activation deletes `neOff` (`neon-kit.mjs:54-57`).

Grounding transitions are tracked for first person animation timestamps. `neGround`, `neJumpAt`, `neLandAt`, `neCrouch`, and `neCrouchAt` are visual state, not sprint fuel or abilities (`neon-kit.mjs:34-40,80-85`). Jump is allowed during High Gear; only active slide forces jump false (`neon-kit.mjs:60-65`).

Player checkpoint fields are exactly `neOn`, `neAt`, `neOff`, `neAwayAt`, `neSlide`, `neSx`, `neSz`, `neCrouch`, `neBuf`, `neGround`, `neJumpAt`, `neLandAt`, `neCrouchAt` (`neon-kit.mjs:11`). Snapshot has `highGear`, `sprinting`, `sliding`, `holstered`, `slideAge`, `equipAt`, `awayAt`, `unequipSeconds`, `airborne`, `jumpAt`, `landAt`, `crouching`, `crouchAt` (`neon-kit.mjs:75-85`). No Neon scene rules fields are introduced here; `neonRules` reads generic `playerMovable`, `weapon`, and optional `rules.neon`, and returns `sprint`, `slide`, `unlimited` (`neon-kit.mjs:13-16`).

Ability key is stored/read as `highGear` with default `KeyE`; HUD label uses saved keybinds or `__aimKeybinds`, refreshed every 32 ticks (`neon-hud.mjs:21-32,63-65`). HUD draws one pip representing slide, dimmed only while sliding, plus a 0.6 second equip ring (`neon-hud.mjs:19,45,61-72`).

There are no Neon-specific rules keys for energy/charges, `Fast Lane`, or `Relay Bolt` in the readable kit. No projectile or wall creation is present. Audio comments name equip cast, bar loop, slide, airborne loop, jump/land and footsteps, while labeling mix/levels as trainer approximations (`aim-audio/neon.mjs:1-14`). Those are cosmetic audio/animation paths.

## Current AimVal state

`PlayerInput` carries a generic `buttons` bitfield and movement axes, with no declared ability/alternate-fire members (`engine/sim/include/av/sim/player_input.hpp:12-20`). Default bindings already assign `ability1=C`, `ability2=Q`, `ability3=E`, `ultimate=X`; mouse button 2 is `ads`, and no separate alternate fire bind exists (`data/input/default-binds.json:10-21`).

Drill movement calls `movement.step` before weapon processing, supplying only weapon run speed and movement ratio (`engine/sim/src/drill_round.cpp:354-401`). There is no Neon reference in that flow. The shared movement implementation and rules are generic (`engine/sim/src/movement.cpp`, `engine/sim/src/movement_rules.cpp`, `engine/sim/include/av/sim/movement.hpp`).

Parity row `neon` is M8.2, todo, with upstream sources only `app/site/aim-audio/neon.mjs` and `app/site/next/js` (`docs/parity/parity.json:61`). `docs/PLAN.md` identifies agents as Jett, Neon and Chamber in the feature inventory, but does not imply implementation is present (`docs/PLAN.md`, Features section).

Missing: per-agent rules/config, ability edge extraction, state persistence/replay representation, speed override, forced slide velocity/crouch/jump behavior, weapon holster/fire suppression, Neon snapshot, HUD and audio observation. Existing generic movement and weapon code can remain the integration points.

## Implementation plan for a smaller model

1. Add an upstream Neon rules object and validation/loading for the exact generic keys `sprint`, `slide`, `unlimited`; preserve default off behavior. Put gameplay constants in `data/rulesets/upstream.json` per repo rule. The upstream values are listed above; do not add live Valorant revisions.
2. Add Neon state fields to the simulation player checkpoint/replay state using the exact `ne*` names or a typed equivalent. Include snapshot data needed by presentation. Keep the sim platform independent.
3. Add ability edge and alternate-fire edge to the existing input translation. Map Neon E behavior through the selected agent ability binding and slide through the existing ADS/right mouse edge, as upstream does. Do not reinterpret `ability3` as a generic Neon-only hardcoded key.
4. In `DrillRound::step`, process Neon input/state before movement, then pass speed override and forced slide velocity/input to movement, then process weapon input after applying holster fire suppression. Ensure movement and weapon continue to share one tick ordering.
5. Expose Neon snapshot to client HUD/audio; the smallest gameplay milestone can omit audio and HUD, but then parity must say so. HUD's only gameplay indicator is the 0.6 second activation ring and one slide pip.
6. Add deterministic trace cases for equip delay, sprint speed, firing cancel/holster, slide buffer, minimum speed, fixed slide direction/speed/duration, and jump suppression. Don't implement Fast Lane or Relay Bolt absent upstream behavior.

## Tests and evidence

Create an assert-based sim fixture or extend the existing drill sim tests, using a movable scene and controlled input ticks. For `dt=1/128`, assert speed factor remains 1 through tick 76 after activation and becomes 1.35 at 77 (rounding depends on whether activation tick increments before this step; assert against function's explicit tick convention). Confirm effective unarmed speed is 9.1125 m/s from `6.75*1.35`.

Trace slide at horizontal velocity 3 m/s and just below 3 m/s; assert successful activation only at threshold, direction is fixed at input velocity, horizontal speed remains 12 m/s while age is below 77 ticks and returns to ordinary movement after. Assert jump is suppressed and crouch true only while sliding. Assert buffer before sprint threshold activates within 13 ticks and expires beyond it. Test movement integration with scene collision to ensure wall contact clips displacement without rotating slide direction.

Test High Gear fire cancellation: fire causes `.2s` holster window, and weapon fire is false through that interval. Test E toggle and slide end holster behavior. Test snapshot fields and replay determinism from identical input stream. There is no projectile behavior to test for this Neon implementation; explicitly assert no projectile spawn on slide or ability activation.

Planned local commands after implementation: `cmake --build --preset dev`, `ctest --preset dev`, and repository `tools/check.ps1` as required by project instructions. These were not run for this research-only task.

Evidence for exact values is the pinned upstream working tree at f74986c, `neon-kit.mjs:2-10,31-72`. The minified sim caller at `CnrSARj_.js:37` invokes `stepNeon`, applies its returned input/speed/forced output; source is a single minified line and should be beautified for any port comment.

## Risks and open questions

The explicit task asks about Fast Lane and Relay Bolt, but the pinned implementation describes Overdrive as “comes later” and implements only sprint/slide (`neon-kit.mjs:1`). Treat those two as absent, not as hidden mechanics. The inspected readable files and Neon call site do not establish their rules, projectiles, or walls.

The 1/128 HUD constant is hardcoded while kit accepts arbitrary `dt`; the ring display therefore assumes 128 Hz (`neon-hud.mjs:19,61-62`). Sim implementation should use the active tick duration for state and can give HUD seconds in snapshot.

The source comments label asset-derived tuning and animation state as FModel/export evidence, while Wwise selection/mixing is approximate (`neon-kit.mjs:2-10`, `aim-audio/neon.mjs:1-3`). Keep provenance and approximation separate from gameplay behavior.

The task asked for every rules key and scene field. Neon adds no dedicated scene schema field in the readable kit; optional `rules.neon` is a runtime object and expected shape is only inferred from accesses to `.sprint` and `.slide`. Verify any wider schema against the bundle before implementation.

## Parity rows to update

Update `docs/parity/parity.json:61` row `neon` after implementation. The row currently says M8.2 and `todo`. Scope should explicitly list sprint/slide state and clarify whether HUD/audio are included. Do not claim Fast Lane, Relay Bolt, energy accounting, or wall/projectile parity for this upstream commit.
