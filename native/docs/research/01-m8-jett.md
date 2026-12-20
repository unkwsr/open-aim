# M8.1 Jett kit research

## Summary

Upstream Jett state and movement are partly readable in `jett-kit.mjs`; request handling, Tailwind, Cloudburst, shot resolution and tick ordering continue in minified `CnrSARj_.js` at pinned commit `f74986c`.
AimVal has no Jett ability state or ability inputs in `av_sim`; its weapon data already contains Blade Storm as an ordinary five round, 5.988 shots per second weapon.
Jett applies when the scene allows player movement and the selected weapon is not melee; `rules.jett` can override four ability booleans, while upstream forces `unlimited: true` for its trainer.
Port abilities as deterministic per tick state in `engine/sim`, driven by `DrillInput`, with a separate rules object loaded beside movement and weapon rules.
Include movement, weapon, smoke and charge state in golden ability traces, since the existing M8 gate requires ability traces to pass.

## Upstream sources

| File | Line or beautified range | What it proves |
|---|---:|---|
| `.upstream/open-aim/app/site/local/jett-kit.mjs` | 4-40 | Jett state fields, enable conditions, Updraft response curve, glide eligibility and extra snapshot. |
| `.upstream/open-aim/app/site/local/jett-movement-tuning.mjs` | 1-6 | Dash gain `.945`, Updraft recovery `.6 s`, dash state recovery `.45 s`, developer's reported 16.91 m simulation distance. |
| `.upstream/open-aim/app/site/local/jett-glide.mjs` | 1-28 | Gravity and speed modifiers, floor threshold, horizontal response and glide implementation assumptions. |
| `.upstream/open-aim/app/site/next/js/CnrSARj_.js` | line 2, byte offsets 11,500-15,500 | Tailwind constants, 4 phases, direction capture, acceleration, wall stop, charge refill and smoke constants. Minified source, byte offsets are local to the pinned file. |
| `.upstream/open-aim/app/site/next/js/CnrSARj_.js` | line 2, byte offsets 18,000-18,500 and 30,000-30,700 | Jett snapshot, smoke zones and the Jett smoke life/radius entry. |
| `.upstream/open-aim/app/site/next/js/CnrSARj_.js` | line 2, byte offsets 45,800-50,300 | Blade Storm firing, kill refill, request methods and Cloudburst press/release gates. |
| `.upstream/open-aim/app/site/next/js/CnrSARj_.js` | line 2, byte offsets 53,200-54,500 | Tick order for movement, Blade Storm firing, Tailwind, normal movement and Cloudburst. |
| `.upstream/open-aim/app/site/next/js/OkAdunfX.js` | line 2, byte offsets 253,700-255,200; 260,200-261,000 | Input edges call Jett requests; HUD state, ADS blocking and Blade Storm shot/tracer index. |
| `.upstream/open-aim/app/site/aim-tracers/bladestorm.mjs` | 4-12, 96-127, 130-153 | Visual trails use sim shot data, knife index, hit point, burst flag and `.4 s` display lifetime. |
| `.upstream/open-aim/app/site/aim-audio/jett.mjs` | 45-70 | Audio observes sim state and shot events; Cloudburst loops follow the snapshot's ball and zones. |
| `.upstream/open-aim/app/site/aim-viewmodel/bladestorm.json` and `bladestorm.bin` | JSON line 1; binary motion pack | Riot-derived Blade Storm viewmodel and animation data are upstream assets, not gameplay values. |
| `.upstream/open-aim/app/site/local/jett-smoke.mjs` | 1-49 | Smoke shader and texture presentation only, not gameplay collision or lifetime. |
| `.upstream/open-aim/app/site/local/dash-screen-rays.mjs` | 1-29 | Dash streak presentation only, not dash motion. |
| `data/rulesets/upstream.json` | 1-40 | Current AimVal movement speeds include `bladestorm: 6.5`; no Jett section exists. |
| `data/rulesets/upstream-weapons.json` | 4538-4565, 5080-5160 | Current Blade Storm weapon definition, fire rate, damage, secondary burst, equip timing and source provenance. |
| `engine/sim/include/av/sim/drill_round.hpp` | 78-109 | Current drill inputs and public round state expose no ability controls or trace. |
| `engine/sim/include/av/sim/scene_doc.hpp` | 376-399 | Current scene rules include movement and weapon selection but no agent or Jett flags. |
| `engine/sim/src/drill_round.cpp` | 124-141, 354-405 | Rule loading and current tick order: movement then weapon stepping and target scoring. |
| `engine/sim/src/scene_doc.cpp` | 924-967 | Scene rule parser accepts known fields and preserves other keys as extras. |
| `engine/sim/src/weapons.cpp` | 252-303 | Generic weapon fire input, interval rounding and shot creation. |
| `docs/parity/parity.json` | 60 | Existing single `jett` parity row currently names incomplete upstream sources and excludes Cloudburst and glide. |
| `docs/PLAN.md` | 125-131 | M8.1 scope and the ability trace acceptance gate. |

## Values and formats

### Rules and enablement

- Readable `jettRules(rules)` returns null unless `playerMovable` is true and `weapon !== 'melee'`. Otherwise defaults are `{tailwind:true,cloudburst:true,updraft:true,bladestorm:true}`, then `rules.jett` overrides them, and `unlimited:true` is applied after the override. (`jett-kit.mjs:5`)
- There is no separate `rules.jett` schema file found in upstream. It is an object with optional booleans `tailwind`, `cloudburst`, `updraft`, `bladestorm`; `unlimited` is an internal trainer flag. No Jett section exists in AimVal `upstream.json` today.
- Upstream state fields: `upCharges`, `upAt`, `upY`, `upZ`, `upUntil`, `bsActive`, `bsKnives`, `bsPrevWeapon`, `bsPrevKnife`, `bsBurst`, `bsLastBurst`, `bsLastThrow`, `gliding`, `glideForce`, `glideBlockedUntil`; Tailwind and Cloudburst fields are maintained by the minified sim. (`jett-kit.mjs:4`, `CnrSARj_.js` offset 13,000)

### Tailwind

- Press once to prime for `1 s`; press again after priming and before the `7.5 s` primed window expires to dash. One charge. Constants use `Math.round(seconds * tickRate)`: at 128 Hz this is 128 priming ticks, 960 primed ticks, and 26 bonus ticks for `.2 s`. (`CnrSARj_.js` offsets 11,500-12,300)
- The active dash state is `.45 s`, 58 ticks at 128 Hz. Force lasts `.45 s` by current code, while a comment describes the force module as `.25 s`; this is a source inconsistency to resolve from the pinned code and traces before implementing. Do not treat the `.25 s` comment as a proven duration. (`CnrSARj_.js` offsets 11,500-15,500; tuning file line 5)
- Base desired speed is `45` times curve `[(0,.6),(.7,.6),(1.3,.7)]` times `dashGain=.945`; evaluating the used normalized range 0 to 1 gives about `25.5 to 28.35` in source velocity units. Acceleration is `1000`, braking acceleration `270`, lateral braking `500`, braking begins at normalized `.85`, stop duration `.15`, and wall stop requires impact angle at least 50 degrees. (`CnrSARj_.js` offsets 11,500-14,700)
- Tuning comment reports a `16.91 m` simulated dash with gain `.945`; it is a comment-level measured result, not a derived guarantee for all starting velocities or collision geometry. Tailwind directional input is normalized and captured when the second press occurs; no direction input means forward. (`jett-movement-tuning.mjs:2-5`; `CnrSARj_.js` offset 13,600)
- One charge maximum; kills accumulate and refill at two kills, then the kill accumulator resets. Unlimited mode skips consumption and recharge. (`CnrSARj_.js` offset 14,600)
- Weapon/ability blocked helper includes the active Tailwind dash phase and Updraft recovery. The renderer marks these states as kit-blocked for ADS. Blade Storm has `hasAdsPose:false`, no zoomed fire profile, and its own shot origin path. (`CnrSARj_.js` offset 49,000; `OkAdunfX.js` offsets 260,000 and 253,700; weapon JSON lines 4538 onward)

### Updraft and glide

- Updraft consumes one charge unless unlimited, records current tick and height, and sets recovery to `tick + ceil(.6 / dt)`. At 128 Hz that is 77 ticks. Usable initial charge defaults to one in state. (`jett-kit.mjs:8-15`)
- Desired vertical velocity is captured once at activation: `11.5 m/s` on ground, linearly decreasing to `7 m/s` at or above 2 m above jump start. The force module lasts `.35 s`, starts applying after `.1 s`, caps upward impulse at `20 m/s`, and adds horizontal acceleration `10 m/s^2` along normalized move input. (`jett-kit.mjs:11-26`)
- Updraft velocity curve has cubic segment from `(0,0)` to `(.35,.1)` with tangents `.5681018` and `.6187686`, then linear to `(1,1)`. `upAt` drives the curve from tick difference times `dt`. (`jett-kit.mjs:16-22,33-39`)
- Glide eligibility: held jump/glide, falling, vertical velocity at most zero, no block timer and no disarm/suppress state in the source Blueprint comment. Gravity multiplier `.06` and max-speed multiplier `.8` apply whenever eligible. Force applies only at floor distance at least `.35 m`. (`jett-kit.mjs:28-31`; `jett-glide.mjs:3-8`)
- Glide target horizontal speed is `min(5.2, runSpeed * .8)`, downward limit `-2.1 m/s`, acceleration cap `5.5`, response `30`, integration step `min(dt,1/30)`. A wall collision blocks glide for `.1 s`. The source calls the acceleration model an assumption outside the Blueprint; retain that evidence boundary. (`jett-glide.mjs:9-28`)

### Cloudburst and Blade Storm

- Cloudburst has two charges, three retained smoke zone slots, `29 m/s` launch speed, gravity scale `.45`, 8 degree arc, `.08 m` upward and `.3 m` forward shift, `.65 m` surface normal offset, `.15 s` commit (19 ticks at 128 Hz), and `.4 s` input/cast block (51 ticks). Fuse is 2 ticks. (`CnrSARj_.js` offsets 11,500-12,800)
- Smoke radius is `3.35 m`, expansion `.6 s` (77 ticks), life `2.5 s` (320 ticks), telegraph `.75 s` (96 ticks). The Jett scene smoke lift is `.65 m`. Press edge starts a throw and spends a charge; holding steers the in-flight ball from view direction, release ends steering. The readable input path is `pressSmoke`/`releaseSmoke`; press is rejected during Tailwind dash and Updraft recovery. (`CnrSARj_.js` offsets 30,000-30,700 and 49,900-50,300; `.upstream/open-aim/app/studio/drill.js:168`)
- Blade Storm starts with five knives. Primary throw cadence is `5.988/s`, interval `round(128/5.988)=21 ticks` (about `.1641 s`, versus nominal `.167 s`). HUD/audio use `bsLastThrow` and `bsLastBurst`. (`upstream-weapons.json:4538-4565`; `OkAdunfX.js` offset 226,300)
- Primary throws have one projectile, zero spread, no penetration, unlimited blade ammo semantics in Jett sim. Damage per knife is head 150, body 50, legs 42.5 across all distances. A single throw that kills resets knives to five. (`upstream-weapons.json:4538-4565, 5080-5105`; `CnrSARj_.js` offsets 41,403 and 45,800-46,200)
- Secondary fire triggers a burst of the remaining knives, six degrees spread, then sets knife count to zero. The burst does not run the single-throw kill refill branch. Alt-fire request only succeeds while Blade Storm is active and ability actions are not blocked. (`upstream-weapons.json:5080-5105`; `CnrSARj_.js` offsets 49,200 and 45,800-46,200)
- Equip ready time is `1.02 s` (131 ticks at 128 Hz), animation clip `1.6667 s`. Upstream renders five static knives attached to the camera socket and carries animation clips for individual throws and burst; these are viewmodel assets, not necessary for first sim parity. (`upstream-weapons.json:5145-5160`; `bladestorm.json:1`; minified `OkAdunfX.js` offsets 25,000-29,000)

## Current AimVal state

- `DrillInput` only carries movement, fire, reload, alternate and zoom. `MovementInput` has forward, strafe, view, jump, crouch and walk. Add explicit edge/held fields for Tailwind, Updraft, Cloudburst, Blade Storm, burst and glide rather than overloading `alternate`. (`drill_round.hpp:78-84`; `movement.hpp:30-37`)
- `PlayerState` has position, velocity, grounded and jump start, but no ability clocks, charges, smoke, blade state or glide force state. (`movement.hpp:39-62`)
- `SceneRules` accepts weapon and player movement but no agent/Jett rule object. `parse_rules` includes known fields and preserves unknowns as extras, so adding only JSON data without a typed parse would silently leave it unused. (`scene_doc.hpp:376-399`; `scene_doc.cpp:924-967`)
- `DrillRound::State` reads drill rules JSON and upstream movement fallback; it loads the selected weapon through `WeaponRules`. Current tick increments, steps movement, handles fall, then calls generic `step_weapon`, then target/score work. Abilities need to run before movement and firing, with kills fed back into recharge after shots resolve. (`drill_round.cpp:124-141,354-405`)
- `MovementRules` owns movement tuning and `WeaponRules` owns weapon definitions. Neither has Jett fields. `upstream.json` contains `weaponRunSpeeds.bladestorm=6.5`; `upstream-weapons.json` contains Blade Storm fire cadence, damage, burst and equip data already. (`movement.hpp:64-98`; `weapons.hpp:32-45`; data locations above)
- Current weapon generic state models magazine and firing cadence; weapon stepping has no Blade Storm-specific kill refill or burst spread policy. (`weapons.hpp:105-146`; `weapons.cpp:252-303`)
- There is no Jett ability HUD module in readable `app/site/local`; the player HUD is assembled in minified `OkAdunfX.js` and observes `jett` snapshot fields. Keep the HUD out of `av_sim` and expose a compact snapshot to the client. (`OkAdunfX.js` offset 226,300; `jett-kit.mjs:40`)
- Current `DrillRound` accessors expose player, weapon, result, bots and spawns only; there is no per-tick event queue to feed an ability trace. Add a stable trace-facing event record instead of scraping rendered state. (`drill_round.hpp:102-110`)
- Generic input already distinguishes `alternate` as an edge and movement jump as a boolean, but no press/release lifetime is retained for smoke steering. That makes explicit held input necessary for the Cloudburst curve. (`drill_round.hpp:78-84`; `movement.hpp:30-37`)
- `movement.step` receives `weapon.runSpeed` and the weapon movement ratio each tick; switching to Blade Storm can reuse the existing `6.5 m/s` run speed, while ability impulses must modify player velocity before this call. (`drill_round.cpp:368-369`; `upstream.json:18-40`)
- AimVal's weapon rules loader reads shared simulation data and each weapon definition from JSON. Blade Storm can stay in this table, but Jett-specific action timings do not fit the `WeaponDefinition` surface. (`weapon_rules.cpp:207-225`; `weapons.hpp:32-45`)
- Scene rule parsing currently maps `playerMovable` to a boolean and `weapon` to a string. An agent choice belongs beside those scene flags or drill options; ability values belong in the ruleset data. (`scene_doc.cpp:924-939`; `scene_doc.hpp:376-399`)
- Existing parity provenance for Blade Storm is the old motion import path, but the actual viewmodel pack is available in upstream under `app/site/aim-viewmodel`. The source JSON is minified one line, so use its `anims`, `timing` and `offsets` keys rather than hand-copying arrays. (`docs/parity/parity.json:60`; upstream `bladestorm.json:1`)
- The `jett` parity row says dash, Updraft and Blade Storm only, and points at old motion import scripts plus audio. Expand its source list to the local kit/tuning/glide modules, minified sim bundle and viewmodel pack references. (`docs/parity/parity.json:60`)

## Implementation plan for a smaller model

1. Add `JettRules` and `JettState` to `engine/sim/include/av/sim/abilities.hpp` or existing sim state headers. Keep only behavior state: Tailwind phases/ticks/charges/kills/direction/brake state; Updraft tick/charge/desired velocity; Cloudburst charge, held/phase/ball/zone slots; Blade Storm active/knives/last throw/burst; glide flags and wall block tick. Cite each ported function with pinned upstream path and commit as required by `docs/PLAN.md`.
2. Put actual values in `data/rulesets/upstream.json` under `jett`: booleans for enabled actions and numeric timings/curves for all gameplay parameters. Extend existing rules load with backward compatible defaults. Keep data units explicit in key names or comments. Blade Storm's existing weapon data remains the canonical damage/cadence source; avoid duplicate keys.
3. Extend `SceneRules` typed parsing with an `agent` selector or `jett` object, retaining the current default behavior for non-agent scenes. Resolve enablement from both `playerMovable` and weapon choice. Do not depend on opaque extras. Add validation for booleans, positive tick frequencies, curve points and limits.
4. Extend `DrillInput` with one-shot action edges and a held glide/smoke-steer signal; include view angles and movement for direction. Extend `DrillRound` observable state and `DrillResult` events with ability transitions and launched smoke/knife shot data. Preserve deterministic integer tick state.
5. Tick order: increment tick; apply equipment/action edges; resolve Tailwind prime/second press and Updraft activation; run ability force or glide modifiers; perform collision movement; update wall stop and timers; process Cloudburst steering/fuse/zone; run primary or burst Blade Storm firing through hitscan; resolve kills and recharge; then update targets/scoring and snapshot. Confirm exact source order against minified bundle before relying on this proposed order.
6. Use the normal collision and hitscan worlds for dash stopping, smoke ball collision, smoke occlusion if aim visibility needs it, and knives. Keep rendering smoke, dash rays, tracers and viewmodel in renderer layers; they consume sim state/events and never decide gameplay.
7. Extend the planned ability trace schema with input edges/held state, tick, player position/velocity/grounded, ability phases/charges/timers, smoke flight and zones, equipped weapon, knife count/index, shot direction/spread/targets, damage, kills and charge refill. Seeded inputs must compare full traces, including tick boundaries.

## Tests and evidence

- Capture golden cases from the pinned upstream build or checked source-level fixtures: Tailwind prime expiry, second press timing, no-direction forward dash, diagonal direction normalization, wall stop angle, brake timing and two-kill refill.
- Updraft cases: grounded 11.5 m/s target, 2 m height 7 m/s target, `.1 s` start delay, `.35 s` end, `.6 s` recovery boundary, charge spending and movement horizontal force.
- Glide cases: start only while descending, zero gravity scale path, `.35 m` floor threshold, speed cap, down speed clamp, wall `.1 s` block and dash-to-glide unblock boundary.
- Cloudburst cases: two charges, press/release steering, tick-rounded commit and cast lock, collision and 2 tick fuse, exact `.6 s` expansion, `.75 s` telegraph and `2.5 s` lifetime, radius `3.35 m`, maximum three active zones.
- Blade Storm cases: equip lock, 21 tick firing interval, five primary knives, head/body/leg damage, wall obstruction policy, single-throw kill refill, no burst refill, remaining-knife burst spread and ADS blocking.
- Add deterministic fixture inputs and expected ability trace under `apps/tests/fixtures` and assertion tests under `apps/tests`; run focused `aimval_tests` trace case, then repo `tools/check.ps1`, CMake build and `ctest --preset dev` per repo rules. This research worker did not run commands that build, test or launch.
- Acceptance: trace equality at every tick for all enabled actions, movement and shot outcomes; no hidden nondeterministic state; parity row becomes done only after the `docs/PLAN.md` M8 gate passes.

## Risks and open questions

- Tailwind timing has contradictory evidence: the tuning says `.45 s` state and source uses `.45 s` force ticks, while the code comment says the force module runs `.25 s`. Verify with a recorded upstream trace before porting the force duration.
- The `16.91 m` dash distance is reported by a developer comment only. Starting velocity, direction, collision and tick rate change distance; use it as a fixture only with its original conditions recovered.
- Glide's acceleration interpretation is explicitly assumed by upstream outside the Blueprint. A sim port can be deterministic and still differ from native VALORANT.
- Blade Storm's sim permits knives through surfaces by setting stopping/power to zero; confirm whether that disables all wall interaction or only penetration stopping in the exact hit resolver before matching it.
- `rules.jett.unlimited` is always overwritten true by current upstream `jettRules`, despite the ordinary charges and refill code. AimVal should make limited versus unlimited semantics explicit and reproduce the upstream drill ruleset behavior.
- Smoke gameplay data is partly in minified JS, while `jett-smoke.mjs` is visual-only. Record the exact source offsets and trace scenarios in implementation comments so a future upstream update is reviewable.
- Verify whether Blade Storm activation restores the previous gun/knife, how repeated activation toggles, and whether an active burst observes current or pre-burst knife count. These transitions are hidden in the same minified sim and need trace coverage.

## Parity rows to update

- Update `docs/parity/parity.json` row `id: jett` at line 60: feature text should include Tailwind, Updraft, Blade Storm, Cloudburst and glide. Sources should include `app/site/local/jett-kit.mjs`, `jett-movement-tuning.mjs`, `jett-glide.mjs`, `dash-screen-rays.mjs`, `app/site/aim-tracers/bladestorm.mjs`, `app/site/aim-audio/jett.mjs`, `app/site/next/js/CnrSARj_.js`, `app/site/next/js/OkAdunfX.js`, `app/site/aim-viewmodel/bladestorm.json` and `bladestorm.bin`. Keep milestone M8.1 and status todo until ability traces pass.
