# F4 Valorant ruleset calibration

## Summary

- AimVal has a recursive partial movement override loader, but no Valorant ruleset selection or weapon override loader.
- `upstream.json` and `upstream-weapons.json` are extracted openVaim data, not verified live Valorant measurements.
- The local VALTRAIN `IMPLEMENTATION_SPEC.md` is unavailable, so its section 10 method and values cannot be reconstructed here.
- Keep golden traces pinned to `upstream`. The default moved to `valorant` on 2026-12-04 with upstream still selectable offline; the measured movement, weapon and feel gates remain open.

## Upstream sources

| File | Line or beautified range | What it proves |
|---|---|---|
| `docs/SPEC.md` | 130-143 | Two rulesets, recursive fallback to upstream, simulation timing and golden trace isolation. |
| `docs/DECISIONS.md` | 28-34, 42-47 | Ryan selected upstream at the questionnaire; the default flipped to `valorant` on 2026-12-04 with upstream still selectable offline. Valorant movement and PvP use 128 Hz. |
| `docs/PLAN.md` | 147-152 | F4 creates `data/rulesets/valorant.json` from live measurements and gates the default flip. |
| `docs/INPUT_LATENCY.md` | 5-17, 21-52, 78-99 | Verified Valorant input facts, frame order, sensitivity equation, unresolved ADS scaling and latency method. |
| `data/rulesets/upstream.json` | 1-67 | Current movement schema, imported openVaim numbers, units and embedded upstream source ranges. |
| `data/rulesets/upstream-weapons.json` | 1-42, 86-148, 150-174, 551-579, 749-810, 970-998 | Weapon schema, simulation constants, first Vandal record, movement error, recoil stability, damage and spread fields. The generated file records bundle ranges and commit. |
| `engine/sim/include/av/sim/movement.hpp` | 64-80, 98-114 | MovementRules interface, supported runtime fields and override API. |
| `engine/sim/src/movement_rules.cpp` | 10-21, 24-110 | Loads upstream first, recursively updates supplied JSON keys, then requires and parses the full merged movement schema. |
| `engine/sim/src/movement.cpp` | 27-60, 62-109 | Ground acceleration, friction and speed cap; air control, boost and directional limits. |
| `engine/sim/src/weapon_rules.cpp` | 87-103, 127-203, 207-225 | Weapon error/recoil/damage data parsing and current requirement for a complete weapon document. |
| `apps/client/drill_session.cpp` | 139-145 | Offline DrillSession currently loads only upstream movement and weapon data. |
| `apps/client/online_session.cpp` | 20-23, 268-274 | Local Duel and online session currently construct upstream movement and weapon rules. |
| `engine/net/CMakeLists.txt` | 5-19 | Server embeds `upstream.json` at configure time. |
| `engine/net/src/map_assets.cpp` | 111-114 | Network rules are built from that embedded movement JSON. |
| `engine/net/src/duels.cpp` | 13-21, 55-68 | A DuelRoom receives one MovementRules instance and applies it to both player slots. |
| `docs/PLAN.md` | 125-131 | Jett, Neon and Chamber ability work is future M8 work with an ability trace gate. |

## Values and formats

### Current overlay status (2026-12-04)

`data/rulesets/valorant.json` is provisional. Its F4 targets (43 ticks from rest to 5.4 m/s, 21 released ticks to a stop, and 3.06 m/s at tick 16) have no cited source; the current values were fitted in simulation to those targets, not measured from a live VALORANT build. Ryan's morning pass needs to measure those movement targets in the game before the values can leave `provisional`.

### Proposed `valorant.json` format

Use a partial overlay with the same movement keys as `upstream.json`. Keep source and measurement metadata alongside them. Add weapon-specific patches in `weaponOverrides`, keyed by the exact `id` from `upstream-weapons.json`. Loader work must merge these patches into their respective upstream documents before parsing.

```json
{
  "schemaVersion": 1,
  "baseRuleset": "upstream",
  "measurement": { "status": "in-progress", "date": null, "notes": "" },
  "statusByKey": { "look.degreesPerCount": "verified" },
  "look": { "degreesPerCount": 0.07 },
  "weaponOverrides": {}
}
```

Omit unmeasured overrides. Use existing upstream object shapes and units; curve rows remain `[t, v, interpolation, arrive, leave]`. Add provenance for each measured key: method, sample count, date, game build if visible, operator, raw artifact path and uncertainty. Status values are exactly `verified`, `provisional` or `needs-live-measurement`.

| Key group | Existing key names and units | Valorant status and source |
|---|---|---|
| Global fixed step | No movement-rate field in either rules JSON; scheduler is 128 Hz. | `verified`: Riot's fixed 128 Hz statement, cited in `docs/INPUT_LATENCY.md:13-14`; use the existing scheduler, do not copy it into a movement override. |
| Look | `look.degreesPerCount`, `look.pitchLimitDeg`; degrees per count and degrees. | `look.degreesPerCount = 0.07` is `verified` from the converter sources in brain `minecraft/omnisens-planning.md:10` and `docs/INPUT_LATENCY.md:80`. Pitch clamp and ADS/scoped scaling are `needs-live-measurement`; see `docs/INPUT_LATENCY.md:17, 81`. |
| Base movement | `base.accel`, `friction`, `frictionMin`, `braking`, `maxSpeed`; metres, seconds implicit in tick math. | Upstream values `36.75, 4.75, 9, 30, 6.75` are `provisional` for Valorant. They are verified only as openVaim data at `upstream.json:8` and `movement.cpp:27-60`. |
| Stances | `modes.walk|run|air|crouch.{accel,friction,frictionMin,braking,maxSpeed}`; stance values are multipliers on base fields. | Walk, run and crouch speed and acceleration are `needs-live-measurement`. Current openVaim multipliers at `upstream.json:9-14` are `provisional` for Valorant. |
| Weapon movement | `weaponRunSpeeds.<weaponId>` in metres per second; upstream weapon record also has `baseRunSpeedMetersPerSecond`. | Per-weapon Valorant movement caps are `needs-live-measurement`; current values in `upstream.json:16-38` and weapon records are only upstream extracts. Keep source values unmodified. |
| Air movement | `jump.height`, `duration`, `crouchHop`, `speedLimit`, `angleThresholdDeg`, `counterSteerMult`, `counterSteerStartDeg`, `airControl`, `airBoostMult`, `airBoostThreshold`, `diagonalAxisMin`. | Jump height/time, air control, air strafe, boost and diagonal behavior are `needs-live-measurement`. Upstream fallback values at `upstream.json:40-61` are `provisional` for Valorant. |
| Landing slow | `minFallForSlow`, `landSlowDuration`, `landSlowIntensity`, `landSlowCurve`; scalar values and time/value curves. | These are openVaim landing behavior, not weapon tagging. `provisional` for Valorant, values at `upstream.json:52-61`; live landing behavior needs measurement if F4 includes it. |
| Crouch and collision | `crouch.transitionSeconds`, `minTransitionSeconds`; `eye.stand|crouch`; capsule dimensions and slope. | Timing, eye heights and capsule are `needs-live-measurement` if F4 promises movement parity. Current values at `upstream.json:63-65` remain `provisional`. |
| Weapon fire and ADS | `fireRatePerSecond`, `magazineSize`, `reloadSeconds`, `adsFireRateMultiplier`, `ads` transition/zoom fields. | Fields exist in `upstream-weapons.json:150-174` and per weapon entries, but values are openVaim extracts. For Valorant, mark `provisional` until cross-checked or `needs-live-measurement` when the property is in the feel gate. |
| Spread and movement error | `hipFire.error`, `zoomedFire`, `movementError.move|tag|tagMin|land|walkDelay|runTrigger|zoomed`, `spreadPreviewDegrees`. | All are present in the upstream schema (`upstream-weapons.json:551-579, 970-998`); Valorant distributions and state curves are `needs-live-measurement`. Do not treat preview spread as a measured bullet distribution. |
| Recoil | `hipFire.pitch`, `yaw`, decay/recovery and camera curves; `primaryStability` curves. Curve time is seconds or shot index, values are degrees or multipliers (`upstream-weapons.json:23-24, 749-810`). | Per weapon and ADS recoil shape are `needs-live-measurement`; upstream tables are `provisional` for Valorant. |
| Tagging | `movementError.tag`, `tagMin`; note `upstream-weapons.json:551-579`. | These fields are error-on-hit curves in the upstream weapon model, not proof of Valorant's player slowdown. Tag slowdown is `needs-live-measurement`; the current runtime has no general opponent-hit movement slowdown field. |
| Damage | `damageByDistance[]` with `startMeters`, `endMeters`, `head`, `body`, `legs`; `penetration` fields. | Upstream extraction is present at `upstream-weapons.json:970-982`; Valorant damage bands per weapon and armor case are `needs-live-measurement` or sourced from a version-matched official observation. No damage values are asserted here. |
| Ability timings | No ability timing group exists in these ruleset files. | `needs-live-measurement` and implementation is out of F4's current schema; M8 owns agent abilities (`docs/PLAN.md:125-131`). Do not let absence silently count as calibrated. |

### Fallback and selection

- Movement fallback is already implementable: `MovementRules::load(upstream.json, valorant.json)` recursively replaces only keys present in the overlay, then validates the merged required schema (`movement_rules.cpp:10-21, 60-110`).
- Weapon fallback is not implemented. Add a `WeaponRules::load(upstream-weapons.json, movement, valorant.json)` overload or equivalent that deep-merges each `weaponOverrides.<id>` entry into the matching upstream weapon before `read_weapon`; omitted weapon ids and properties inherit upstream. Reject unknown weapon ids and invalid curve data.
- Do not use `null` to mean inherit. Omission means inherit; explicit null should only be accepted where the upstream weapon schema already defines nullable fields.
- Add a user-visible or launch-config A/B selector `upstream|valorant`. The default is `valorant` since 2026-12-04; `upstream` remains the A/B choice for drills and Creator play and the golden trace baseline. Keep the chosen ruleset id in local session metadata and online room setup.
- The server must select one ruleset per room and supply that same ruleset to both players. Publish a ruleset id plus content hash during room setup; reject mismatched client prediction rules or fall back to server snapshots. As of 2026-12-04 the server embeds `upstream.json` plus the `valorant.json` overlay in `network_movement_rules()`, and its status reply names the ruleset.
- Golden trace fixtures and replay tests must explicitly load `upstream.json` and `upstream-weapons.json`, independent of the player default. This preserves the comparison baseline defined in `docs/SPEC.md:134, 172`.

## Current AimVal state

These rows describe the tree when this research was written, before the movement toggle landed. The current overlay status is above, and the movement section in `docs/HANDOFF.md` records the shipped selection path.

| State | Evidence |
|---|---|
| Movement has full required keys and a recursive partial override API. | `engine/sim/include/av/sim/movement.hpp:64-80`; parser and merge at `engine/sim/src/movement_rules.cpp:10-21, 60-110`. |
| No `valorant.json` exists. | Repo data folder currently has `upstream.json`, `upstream-weapons.json`, `upstream-drills.json` and `duels.json`; direct path check found no `data/rulesets/valorant.json`. |
| DrillSession always loads upstream movement and weapons. | `apps/client/drill_session.cpp:139-145`. |
| Online and local Duel weapons load upstream data; `LocalDuel` gets network movement defaults. | `apps/client/online_session.cpp:20-23, 268-274`. |
| Server uses embedded upstream movement; a DuelRoom passes one rules object to both players. | `engine/net/CMakeLists.txt:7-19`, `engine/net/src/map_assets.cpp:111-114`, `engine/net/src/duels.cpp:13-21, 55-68`. |
| No Valorant weapon override merge or ruleset negotiation exists in the inspected loader/call paths. | `engine/sim/src/weapon_rules.cpp:207-225`; current callers above. |
| `hitSlow` in scene docs slows drill actors, not general PvP players hit by bullets. | `engine/sim/src/scene_doc.cpp:891-909`, `engine/sim/src/drill_round.cpp:254`; treat it separately from Valorant tagging. |
| Agent ability timing is a later milestone. | `docs/PLAN.md:125-131`. |

## Implementation plan for a smaller model

1. Create `data/rulesets/valorant.json` with `schemaVersion`, `baseRuleset`, measurement metadata and status map. Start with only verified `look.degreesPerCount: 0.07`; omit all unmeasured overrides. Cite the converter source and measurement artifact in metadata.
2. Keep the top-level movement shape identical to `upstream.json`. Add optional `weaponOverrides` keyed by upstream weapon `id`. Define each patch field to have the same structure and units as its upstream counterpart. Do not duplicate the full upstream weapon catalog.
3. Extend `WeaponRules::load` to merge weapon patches into upstream JSON before parsing. Validate schema version, known weapon ids, finite values, curve row length/order and supported status names. Keep `MovementRules::load` as the movement merge path.
4. Add one ruleset selector at session construction. Thread the selected movement and weapon rules through DrillSession, local Duel, online room setup and server room construction. The A/B choice must not mutate the two upstream golden-trace fixture helpers.
5. Add the server's selected ruleset to room configuration and handshake. Use one shared ruleset hash for both players because movement and weapon damage are authoritative room behavior.
6. Add a calibration capture mode to AimVal that logs tick, input edges, player position/velocity, stance, active weapon, shot index, aim angles, spread draw, recoil state and damage result. Record deterministic seed and ruleset hash. Keep file output opt-in and separate from normal traces.
7. After each live capture, update only keys supported by the data model; mark them `verified` only when repeat samples and raw artifact paths are recorded. Leave uncaptured weapons and abilities inherited and explicitly provisional.
8. The default selector moved to `valorant` on 2026-12-04 before the gates closed; `upstream` stays selectable and golden trace commands remain pinned to it. Closing the measured gates is still open work.

### Short live measurement session

Ryan's earlier VALTRAIN spec is in a private repo absent from this PC. The following is a proposed reconstruction from local verified requirements, not a claim about that spec. Target one short session for one reference weapon plus movement, then expand weapon coverage only where AimVal exposes those weapons.

1. Record Valorant build/date, map or Range location, resolution/FOV, DPI, sensitivity, scoped sensitivity, FPS cap, Reflex mode, weapon, armor and game mode. Use AimVal's trace logger for its side. Keep the same input device and display settings in each A/B pair.
2. Measure 360: use a marked mousepad distance and AimVal raw-count recorder. In Valorant, make 3 slow full horizontal turns from a fixed mark and record travelled centimetres per turn; repeat in AimVal at identical sensitivity. Capture start/end crosshair alignment and raw counts. Compare median cm/360 and angular residual. Compute theory from `cm/360 = 360 / (0.07 * sens * DPI) * 2.54` (`INPUT_LATENCY.md:83`); theory validates the configured conversion, while the paired physical result checks the live path.
3. Measure movement per tick: use a flat, unobstructed lane with two visible distance marks and fixed start. Capture a 2 second run, walk, crouch and jump/air pass per state, 3 repetitions each. In Valorant, use video frames and known lane spacing to estimate displacement and stance transition; in AimVal, log position each 128 Hz tick. Compare total distance over the same elapsed interval and per-tick displacement distribution, not one noisy tick. Repeat a measured sequence in both products.
4. Measure spread: for Vandal as the baseline, use a fixed wall distance, fixed aim point, reset weapon accuracy by waiting still, then fire 10 single shots per state: standing still, walk, run, crouch still, crouch move, and ADS if present. Repeat each state 3 times. Capture wall groups and convert impact offsets to angle from target scale and distance. Store all impact coordinates; compare radial median, 90th percentile and state ordering. If Valorant lacks a visible target scale, record that run as provisional instead of inventing degrees.
5. Measure recoil: fire 3 full magazines from the same fixed position with no mouse correction, then repeat while ADS where applicable. Save one screenshot per magazine, log shot timestamps and aim point, and convert the center of each bullet group to angle using the same distance calibration. Fit pitch/yaw curves from per-shot medians; keep the measured groups as fixtures. Do not infer hidden random recoil from one magazine.
6. Measure tagging: in a custom game with a consenting second player, capture target velocity for an unhit baseline, then repeat while one weapon hits body shots during constant movement. Record hit timestamps, velocity before/after and recovery. Use 3 runs per direction and stance. If a second player is unavailable, leave player tagging unmeasured; drill actor `hitSlow` is not a substitute.
7. Feel check: alternate five short blocks of the same movement and firing drill, upstream then Valorant rules, with the order reversed for the second half. Ryan records which felt closer to Valorant and any specific discrepancy. No mouse or keyboard automation. Keep a short written note and do not tune the rules from an unrecorded impression.
8. Ability timings are outside this session unless the ability implementation is in scope and a repeatable ability-specific capture fixture exists. M8's ability traces remain a separate gate.

## Tests and evidence

### Trace and fixture plan

- Keep the current upstream movement and weapon golden trace suite byte-for-byte anchored to `upstream.json` and `upstream-weapons.json`; record the exact paths in each fixture loader. Evidence anchor: `docs/SPEC.md:134, 172` and `apps/tests/sim_trace.cpp:226`.
- Add a ruleset merge fixture with one partial movement leaf and one weapon leaf. Assert supplied values override, omitted sibling values equal upstream, unknown keys/weapon ids fail, and `statusByKey` metadata does not alter simulation values.
- Add recorded live calibration fixtures with source metadata, fixed capture setup, raw points and derived metrics. Replay the AimVal half from its deterministic seed and compare logged values within declared measurement resolution.
- Add a PvP setup test that gives the room two players and confirms both use the same ruleset id/hash and same movement/weapon rules. Reject or resync a client advertising a different hash.
- Add a ruleset selector test that starts offline and online sessions in each mode, confirms A/B selection, and confirms the default is `valorant` with `upstream` still selectable.

### Commands for implementation follow-up

Commands below are planned checks, not run in this research task:

```powershell
cmake --preset dev
cmake --build --preset dev
ctest --preset dev
powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1
```

### Proposed acceptance gate for default flip

The repo names a live calibration and default flip but does not specify numeric tolerances (`docs/PLAN.md:152`). Treat these thresholds as a proposal for Ryan to accept before execution:

- Mouse look: 3 paired 360 measurements; median physical distance differs by at most 0.5%, and AimVal raw-count yaw differs from the formula by at most one count-equivalent.
- Movement: all measured stance totals differ by at most 2% over the fixed two-second route; stance transitions and per-tick samples stay within the capture's spatial resolution and no systematic state mismatch appears.
- Spread/recoil: at least 3 independent groups per weapon/state. Compare median and 90th-percentile angular error; both must be within 10% of Valorant's sample statistic, and state ordering must match. If sample uncertainty exceeds 10%, collect more samples instead of passing.
- Tagging: hit-induced velocity change and recovery duration match the measured median within 10% over 3 repetitions per tested stance. If not measured in Valorant, keep this gate open as a named follow-up; the default already moved to `valorant` on 2026-12-04.
- Feel: Ryan reports no consistent preference for the Valorant reference in the reversed-order A/B, or names and resolves the remaining discrepancy. A subjective pass cannot override a failed numerical gate.
- Scope: each feature AimVal exposes in default play must be either measured and marked verified or explicitly declared out of F4 scope. Ability timings cannot be silently claimed as calibrated while M8 remains unimplemented.
- Regression: upstream golden traces remain unchanged and pass under the explicit upstream ruleset. The ruleset hash in PvP room setup is identical for both peers.

## Risks and open questions

- The requested VALTRAIN spec section 10 is unavailable locally. Its intended measurement rig, sample sizes and acceptance tolerances remain unknown; this report reconstructs a proposal only.
- Valorant player positions, shot outcomes and spread samples may not be directly exportable. Screen-derived measurements need a known scale and uncertainty; do not call them verified if the scale is unavailable.
- Live damage behavior depends on weapon, range, body zone, armor and possibly game version. F4 needs a declared weapon/armor coverage list before the default gate.
- The upstream weapon file records openVaim approximations, not a Riot-authoritative data feed. Values may change by game patch and should be dated.
- Tagging in this runtime is currently weapon movement error state, while scene `hitSlow` is a bot/drill option. Conflating either with Valorant PvP player slow would produce the wrong model.
- A single shared PvP ruleset is required because the same authoritative simulation updates both players. Per-player ruleset selection can create prediction and damage disagreement.
- Ability timing belongs to M8 and its ability-specific traces; adding partial ability values to F4 could blur the milestone boundary.
- Proposed percentage thresholds are not in existing project docs and need Ryan's approval before they become the official gate.

## Parity rows to update

- Add a new `valorant-ruleset` row in `docs/parity/parity.json`, area `meta` or `movement`, milestone `F4`, covering live calibration, override loading, A/B selection, PvP shared hash and explicit upstream golden-trace isolation.
- Keep `movement-core` (`M3.3`) as openVaim movement parity. Link the F4 row rather than marking upstream parity complete as evidence of Valorant calibration.
- Keep `weapon-stats` (`M4.1`) and `hitscan` (`M4.2`) status tied to their existing upstream work. Add measured Valorant coverage to the F4 row with the tested weapon ids and states.
- Leave Jett, Neon and Chamber ability rows (`M8.1` to `M8.3`) unchanged until their ability implementation and trace gate pass.
