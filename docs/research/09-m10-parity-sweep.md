# M10 parity sweep research

Superseded 2026-12-03 by the M10 audit in `docs/HANDOFF.md`. The table below was a first pass before M8 and M9 landed; several rows (flash drills, backups, migration) have since moved. Use `docs/parity/parity.json` and the M10 section in the handoff as the current record.

## Summary

The parity ledger has 59 rows; 10 are `done`, 4 are `in-progress`, 44 are `todo`, and `port-flag` is deferred (parity.json:29-87).
Most M2-M6 rows marked todo have implementation evidence and appear to be stale ledger entries; the report recommends candidate ticks, subject to the listed acceptance traces and routine gate.
M7 has explicit known gaps in Detailed view, take capture, wave playback and upstream round-trip play (HANDOFF.md:117-125).
M9 backups, migration and Workshop are unimplemented in the handoff scope; updates are launcher-owned and the row needs a scope correction (parity.json:83-86; docs/DISTRIBUTION.md).
Inventory and sync classify changed upstream paths, but do not establish behavioral parity, detect every semantic change in unchanged paths, or provide a routine-use gate (tools/upstream/sync.mjs:31-161; docs/UPSTREAM_SYNC.md).

## Upstream sources

| File | Line or beautified range | What it proves |
|---|---:|---|
| `.upstream/open-aim/scenarios/*.json` | inventory record | Pinned packaged drill count and schema, not runtime equivalence. |
| `.upstream/open-aim/app/site/next/js/*.js` | beautify changed bundle before comparing | Runtime logic is minified; string deltas are clues, not proof. |
| `.upstream/open-aim/app/studio/drill.js` | readable source | Creator compile/normalize behavior and fixtures' expected output. |
| `.upstream/open-aim/app/site/aim-maps/*` | map sidecars | Map render, collision, surfaces, PVS, ropes and minimap source data. |
| `.upstream/open-aim/app/site/aim-viewmodel/*` | readable metadata plus binary pairs | Viewmodel assets, motion and optional ADS graphs. |
| `.upstream/open-aim/CHANGELOG.md` | 1.4.1-1.4.3 | Waves/Dot bots, Potato, agents, translations, Creator fixes and removals. |
| `docs/sync/example-1.4.0-to-1.4.3.md` | 1-20, 70-95 | Real sync report: 19 commits, 438 paths, grouped tasks, changed strings and 5 changed drills. |
| `tools/upstream/inventory.mjs` | 13-45, 79-130 | Reads pinned tree via git listing/show and summarizes drills, maps, viewmodels and modules. |
| `tools/upstream/sync.mjs` | 12-70, 74-151, 153-235 | Resolves remote by locked URL, diffs commit range, classifies paths, checks changed drills, pairs bundles by string similarity and writes report. |
| `tools/upstream/rules.mjs` | full rule table | First-match path classification into import, port, review or ignore buckets. |
| `docs/UPSTREAM_SYNC.md` | Sync steps 1-7; Rules; Traces | Human review, import/port, trace/check, lock and inventory procedure. |

## Values and formats

`parity.json` is a JSON object with `upstreamRef`, allowed statuses `todo`, `in-progress`, `done`, `blocked`, `deferred`, `removed-upstream`, area metadata, then rows with `id`, `area`, `feature`, `upstream`, `milestone`, `status`, optional `notes` (parity.json:1-27).

Current counts from the supplied working file: 59 rows, 10 done, 4 in-progress, 44 todo, 1 deferred. This is a row count, not a verified completion count.

Inventory drill entries record path, name, type, map id, share code, schema version, spawner/actor counts, behavior set and rule keys. Map entries group files by internal id and infer display name from drill titles. Viewmodels require paired `.json` and `.bin`; ADS graph presence is separately recorded (inventory.mjs:35-45, 52-77, 79-130).

Sync computes `from..to` commits and name-status diffs with rename detection. It rejects a target older than the lock unless accepted, and fetches only when `--fetch` is requested. `--accept` writes the lock and exits; it does not prove a port (sync.mjs:20-48).

Changed drill JSON gets checks for name, 16 lowercase hex share code, `sceneKey`, scene doc, schema version 2, and known behavior names `respawn`, `shooter`, `cross`, `strafe`, `replay` (sync.mjs:75-97). It reports changed/new map ids. Added and removed minified bundles are paired by quoted-string Jaccard similarity above 0.3; only up to 60 new/gone strings are reported (sync.mjs:100-150).

The example reports 5 modified drills and no schema/behavior problems, but a passing structural check does not compare the compiled behavior or play the drill (example report: Drills table; sync.mjs:75-97).

## Current AimVal state

Evidence references below identify code presence or documented gaps. A file's presence alone is insufficient to mark `done`; the M10 sweep should attach a fixture, trace, screen flow, or a specific documented deferral.

| id | milestone | current status | verdict | evidence file:line | next action |
|---|---|---|---|---|---|
| drill-loader | M5.1 | todo | implemented, stale | `engine/sim/src/scene_doc.cpp`; HANDOFF.md:69; `docs/parity/parity.json`:29| Tick after all 104 scenario loads and malformed/empty doc tests. |
| drill-list | M5.1 | todo | implemented, stale | HANDOFF.md:69, 86; `docs/parity/parity.json`:30| Tick after built-in count and lobby list evidence. |
| drill-rules | M5.4 | todo | implemented, verify edges | `engine/sim/src/drill_round.cpp`; `apps/tests/sim_drill_tests.cpp`; `docs/parity/parity.json`:31| Trace duration, scoring, fire, death and spawner selection. |
| enemy-rank | M5.4 | todo | implemented, stale | `engine/sim/src/drill_rank.cpp`; `apps/tests/sim_drill_tests.cpp`; `docs/parity/parity.json`:32| Check every rank threshold, record and death-end condition. |
| drill-shuffle | M5.4 | todo | implemented, stale | `engine/sim/src/drill_spawn.cpp`; `apps/tests/sim_drill_tests.cpp`; `docs/parity/parity.json`:33| Seeded repeated-round trace proving spot variation and reproducibility. |
| flash-drills | M5.6 | todo | missing | `engine/sim/src` (no flash runtime identified); parity.json:34; `docs/parity/parity.json`:34| Ryan decision: confirm still wanted, then implement flash state, turn-away and duel behavior. |
| bot-respawn | M5.3 | todo | implemented, stale | `engine/sim/src/drill_spawn.cpp`; `apps/tests/sim_drill_tests.cpp`; `docs/parity/parity.json`:35| Trace respawn delay and spawn position. |
| bot-shooter | M5.3 | todo | implemented, verify scope | `engine/sim/src/drill_shooter.cpp`; `engine/sim/src/drill_behavior.cpp`; `docs/parity/parity.json`:36| Compare reaction, cadence, error, range, engage/resume against upstream fixtures. |
| bot-cross | M5.3 | todo | implemented, stale | `engine/sim/src/drill_behavior.cpp`; `apps/tests/sim_drill_tests.cpp`; `docs/parity/parity.json`:37| Trace crossing path and boundary cases. |
| bot-strafe | M5.3 | todo | implemented, stale | `engine/sim/src/drill_behavior.cpp`; `apps/tests/sim_drill_tests.cpp`; `docs/parity/parity.json`:38| Trace strafe direction, timing and wall bounds. |
| bot-replay | M5.3 | todo | partial / Ryan decision | `engine/sim/src/studio_compile.cpp`; parity.json:78; `docs/parity/parity.json`:39| Data conversion exists; runtime copycat take capture is unwired. Decide whether M10 includes runtime take recording. |
| bot-creator-kinds | M5.3 | todo | partial | `engine/sim/src/drill_behavior.cpp`; HANDOFF.md:102-116; `docs/parity/parity.json`:40| Confirm waves, Dot, triggers, jump/crouch, flashes and speed multiplier separately; wave runtime is open. |
| bot-visibility | M5.2 | todo | implemented, verify | `engine/render/agents/agent_renderer.cpp`; `apps/tests/render_agent_tests.cpp`; `docs/parity/parity.json`:41| Verify occlusion/visibility behavior on representative maps. |
| map-render | M2.3 | todo | implemented, stale | `engine/render/src/static_map.cpp`; HANDOFF.md:81-83; `docs/parity/parity.json`:42| Tick after reference renders remain within recorded SSIM gate. |
| map-lightmaps | M2.3 | todo | implemented, stale | `engine/render/src/map_samples.cpp`; `engine/render/src/map_shader.inc`; `docs/parity/parity.json`:43| Confirm imported SH data is sampled on all shipped maps. |
| map-pvs | M2.4 | todo | implemented, stale | `engine/render/src/map_pvs.cpp`; `apps/tests/render_pvs_tests.cpp`; `docs/parity/parity.json`:44| Tick after visibility and fallback cases pass. |
| map-collision | M3.2 | todo | implemented, stale | `engine/sim/src` collision module; `apps/tests/sim_collision.cpp`; `docs/parity/parity.json`:45| Cite collision-set loader and trace pawn/projectile/kill flags. |
| map-surfaces | M4.1 | todo | implemented, verify consumers | `engine/assets`; `engine/sim/src/weapon_rules.cpp`; `docs/parity/parity.json`:46| Confirm penetration and footsteps consume every surface code. |
| map-ropes | M2.3 | todo | missing or Ryan deferral | `docs/HANDOFF.md:81-83`; no rope system identified; `docs/parity/parity.json`:47| Decide whether ropes affect required play routes; otherwise defer explicitly. |
| minimap | M6.2 | todo | partial | `game/screens/creator_map.cpp`; HANDOFF.md:114-116; `docs/parity/parity.json`:48| Creator minimap exists but is stretched; check player-facing minimap/callout scope before tick. |
| movement-core | M3.3 | todo | implemented, stale | `engine/sim/src/movement_rules.cpp`; HANDOFF.md:75-77; `docs/parity/parity.json`:49| Tick; movement trace gate passed at <=4e-11 m. |
| weapon-stats | M4.1 | todo | implemented, verify full catalog | `engine/sim/src/weapon_rules.cpp`; HANDOFF.md:84; `docs/parity/parity.json`:50| Check every gun data row and shot trace, not only selected weapons. |
| hitscan | M4.2 | todo | implemented, stale | `engine/sim/src/weapons.cpp`; `apps/tests/sim_weapons.cpp`; `docs/parity/parity.json`:51| Cover zones, penetration and headshot effect against shot traces. |
| viewmodel | M4.3 | todo | implemented, broad but verify | `engine/render/viewmodel/viewmodel.cpp`; `apps/tests/render_viewmodel_tests.cpp`; `docs/parity/parity.json`:52| Check every state, hand and FOV setting with asset-backed reference. |
| ads-graph | M4.3 | todo | implemented, verify asset coverage | `engine/render/viewmodel/fpgraph.cpp`; parity.json:53; `docs/parity/parity.json`:53| Compare supported graph inventory to upstream and test transitions. |
| scopes | M4.4 | todo | partial / verify | `engine/render/viewmodel`; parity.json:54; `docs/parity/parity.json`:54| Confirm Marshal, Outlaw, Operator and zoom setting individually; document unsupported asset cases. |
| melee | M4.3 | todo | implemented, verify coverage | `engine/render/viewmodel`; HANDOFF.md:109; `docs/parity/parity.json`:55| Verify melee inspect for each imported skin family. |
| crosshair | M4.5 | todo | implemented, stale | `engine/render/crosshair.cpp`; `game/screens/screen_settings.cpp`; `docs/parity/parity.json`:56| Confirm settings persist and changes apply during active drill. |
| tracers | M4.2 | todo | implemented, verify advanced variants | `apps/client/drill_draw.cpp`; HANDOFF.md:109; `docs/parity/parity.json`:57| Compare tracer types and per-weapon settings in game. |
| kill-fx | M4.6 | todo | partial | `engine/render/vfx/system.cpp`; `apps/tests/render_vfx_tests.cpp`; `docs/parity/parity.json`:58| Skin VFX system is present; verify banners and each kill effect are wired to round kills. |
| sounds | M4.6 | todo | implemented, verify catalog | `apps/client/drill_audio.cpp`; `apps/tests/audio_tests.cpp`; `docs/parity/parity.json`:59| Test fire, hit, kill, footsteps and ability event dispatch. |
| jett | M8.1 | todo | missing | `engine/render/agents`; parity.json:60; `docs/parity/parity.json`:60| No port/runtime evidence found; implement only after M8 scope confirmation. |
| neon | M8.2 | todo | missing | `engine/render/agents`; parity.json:61; `docs/parity/parity.json`:61| No port/runtime evidence found; decide whether agent kit remains in parity target. |
| chamber | M8.3 | todo | missing | `engine/render/agents`; parity.json:62; `docs/parity/parity.json`:62| No port/runtime evidence found; decide whether agent kit remains in parity target. |
| agent-picker | M6.4 | done | partial wiring risk | `game/screens/screen_settings.cpp`; HANDOFF.md:110; `docs/parity/parity.json`:63| Verify N opens picker in-round, applies agent, and ability state persists. |
| results | M5.5 | todo | implemented, stale | `game/screens`; HANDOFF.md:98-100; `docs/parity/parity.json`:64| Check score/time/hit-rate math and Results route after timeout and death. |
| shooting-error | M5.5 | todo | missing or partial | `apps/tests/sim_weapons.cpp`; parity.json:65; `docs/parity/parity.json`:65| Confirm per-shot spray/movement error data and graph exist; add fixture if absent. |
| round-replay | M5.5 | todo | missing | `engine/sim/include/av/sim/drill_history.hpp`; parity.json:66; `docs/parity/parity.json`:66| History model is not proof of playback; locate playback controller or defer. |
| history | M5.5 | todo | implemented, verify persistence | `engine/sim/src/drill_history.cpp`; parity.json:67; `docs/parity/parity.json`:67| Verify every run writes, loads and renders history across restart. |
| angle-aids | M5.4 | todo | partial / verify | `game/screens`; parity.json:68; `docs/parity/parity.json`:68| Check next-bot-through-walls and each pre-aim overlay are available in session. |
| target-workshop | M5.4 | todo | missing or partial | `engine/sim/src/drill_behavior.cpp`; parity.json:69; `docs/parity/parity.json`:69| Identify grid, multi-target and tracking drill creation/runtime; split or defer unsupported modes. |
| frame-meter | M1.6 | done | implemented, verify routine | `apps/client/frame_loop.cpp`; HANDOFF.md:11; `docs/parity/parity.json`:70| Ensure FPS and frame timing are observable in supported mode. |
| video-settings | M6.3 | done | partial | `game/screens/screen_settings.cpp`; parity.json:71; `docs/parity/parity.json`:71| Verify every listed control, especially Potato, stretched 4:3, smooth aim and culling. |
| valorant-import | M6.3 | done | implemented, verify recovery | `game/services/valorant_import.cpp`; HANDOFF.md:95; `docs/parity/parity.json`:72| Exercise preview, backup, apply, undo and malformed settings. |
| sens-tools | M6.3 | done | partial / scope check | `game/screens/screen_settings.cpp`; parity.json:73; `docs/parity/parity.json`:73| Confirm eDPI, cm/360 and other-game converter all exist, with yaw table evidence. |
| lobby | M6.2 | done | partial | `game/screens`; HANDOFF.md:95; `docs/parity/parity.json`:74| Favorites and startup-screen parity need explicit check; tick only covered behavior. |
| collection | M6.4 | done | partial | `game/screens`; HANDOFF.md:95; `docs/parity/parity.json`:75| Verify melee and sights selection as well as skins; test equipped item reaches drill. |
| languages | M6.5 | done | implemented, verify catalog | `game/screens`; HANDOFF.md:95; `docs/parity/parity.json`:76| Compare EN/KO/JA/ZH key coverage and CJK fallback. |
| creator-core | M7.1 | in-progress | partial | `game/screens/screen_creator.cpp`; parity.json:77; HANDOFF.md:114-122; `docs/parity/parity.json`:77| Detailed textured map and minimap scale remain gaps; human upstream play gate pending. |
| creator-copycat | M7.3 | in-progress | partial | `engine/sim/src/studio_compile.cpp`; parity.json:78; `docs/parity/parity.json`:78| In-round recording is unwired and wave playback absent. |
| creator-export | M7.4 | in-progress | partial | `engine/sim/src/studio_export.cpp`; parity.json:79; HANDOFF.md:115-121; `docs/parity/parity.json`:79| Exact compile fixtures pass; upstream and reverse play passes remain open. |
| pvp-rooms | F1 | done | AimVal-only, documented | `apps/tests/net_rooms.cpp`; HANDOFF.md:86-93; `docs/parity/parity.json`:80| Exclude from upstream parity totals or label as extension. |
| duel-rooms | F2 | in-progress | AimVal-only, pending setup approval | `apps/tests/duel_round.cpp`; HANDOFF.md:89-93; `docs/parity/parity.json`:81| Track separately from M10 upstream parity. |
| duel-setup-editor | F2 | done | AimVal-only | `game/screens/screen_creator.cpp`; HANDOFF.md:88-90; `docs/parity/parity.json`:82| Track as extension, not upstream parity. |
| workshop | M9.3 | todo | Ryan deferral / external API question | parity.json:83; no client service evidence found; `docs/parity/parity.json`:83| Test upstream API acceptance per note; then implement or record decision to defer. |
| backups | M9.1 | todo | missing | parity.json:84; no backup service evidence found; `docs/parity/parity.json`:84| Implement last-10 startup snapshots, restore, export and import with failure-safe tests. |
| data-migration | M9.2 | todo | missing | parity.json:85; no AimTrainer migration importer identified; `docs/parity/parity.json`:85| Inventory legacy files read-only, define mapping, test idempotence and conflict handling. |
| updater | M9.4 | todo | obsolete location, launcher equivalent | `docs/DISTRIBUTION.md`; parity.json:86; `docs/parity/parity.json`:86| Rewrite row to launcher release updates/changelog, then verify current launcher behavior. |
| port-flag | - | deferred | obsolete upstream for native architecture | parity.json:87; `apps/client` native entry point; `docs/parity/parity.json`:87| Keep deferred with rationale: no local web server exists; no request for Ryan needed unless a local service is introduced. |

## Implementation plan for a smaller model

1. Parse the locked parity file and create one checklist row per id; do not edit feature code in M10. This report's table is the row-level disposition draft.
2. For each stale todo proposed as implemented, inspect the exact named source and existing test, run the narrow fixture/trace when authorized, then change status to `done` and add concise evidence notes. Split mixed rows where only part is present.
3. For partial rows, record the missing slice and either leave `in-progress` with file-level task or ask Ryan only for scope choices explicitly marked above. Do not convert code presence into parity.
4. Remove AimVal-only F1/F2 rows from upstream parity or mark their feature metadata as extensions. Keep them in a separate product ledger if useful.
5. Correct `updater` to launcher ownership. Keep `port-flag` deferred unless a local HTTP service is added. Record any genuinely removed upstream item as `removed-upstream` with release evidence.
6. Add a one-week routine gate: use the normal launcher, play the planned daily session, and capture date, build id, selected drill/map/weapon/settings, completion/result, errors and an opt-in screenshot or trace. Keep evidence under `build/validation/m10/` with a privacy check before sharing.
   Record the baseline build and settings once, then note every change during the week so regressions are attributable.
   Include at least one quick-start session, one Creator-imported drill, one map change, and one Results/history review in ordinary use.
   Record session start/end and whether the client was closed normally; a screenshot alone cannot establish a full session pass.
   Preserve the raw trace or log next to a short index entry, and name the parity ids that evidence covers.
   Never record account secrets, access keys, or unrelated desktop content in screenshots.
7. A failure is a crash/hang, invalid or missing result/history, wrong drill content/rules, visible broken render/audio/input, unrequested settings loss, import corruption, or reproducible parity divergence beyond the existing trace tolerances. Record skipped days separately; do not call missing observation a pass.
   Severity one means a normal session cannot start or complete, or player data is lost/corrupted; other defects still get a row and repro details.
   A day with no play is missing evidence, not a pass or a product failure. State the number of completed sessions in the final gate result.
8. At week's end, reproduce every failure once with a deterministic fixture where possible, link each evidence artifact to parity ids, and summarize coverage. One clean week is routine confidence, not proof of every row; automated tests and reference comparison remain required.
9. Keep parity honest on every upstream sync: classify each changed path; explicitly inspect removals, new readable modules, unclassified paths and bundle pairs with weak/no similarity; compare inventory deltas; update affected row evidence; rerun tests/traces; only then advance lock. Add a gate script that rejects unknown row status/id, stale `upstreamRef`, and `done` rows without evidence references.

## Tests and evidence

The task was research-only. No builds, tests, ctest, client launch, or network fetch were run.

For the sweep, first use the repo's approved check workflow (`tools/check.ps1`) and existing CTest suite as specified by `docs/PLAN.md`, then run narrow evidence: scene-doc tests, drill traces, weapon traces, render reference comparisons, Creator upstream fixtures, settings import recovery tests and relevant UI tests. Capture command, exit code, commit/ref and artifact paths in the M10 evidence index.

Acceptance: every row has a valid terminal or active status; every `done` row links a test/trace or observed flow covering its full feature wording; every partial has named gap; every deferral has owner and reason; removed-upstream cites release changelog/source; one-week log contains no unresolved severity-one failure; all failures have a reproduced issue or explicit disposition.

## Risks and open questions

- The current parity ledger is modified by another active agent; this report cites the visible working version and does not change it.
- Several code references are module-level pointers because row wording spans many behaviors. The implementation agent must pin exact functions and test lines before ticking.
- Can the newest upstream release be identified from the local clone without fetching? No: the clone is pinned shallow at `f74986c`, and the assignment forbids network access. The next sync must first fetch/resolve the newest release tag and commit, record changelog/version range, and regenerate this report against that actual target.
- Sync currently misses semantic changes with no changed path, behavior changes hidden behind unchanged bundle strings, removed features whose parity rows are not mapped to the changed path, incomplete import/runtime compatibility, weak bundle pairings, source changes outside current path globs, and whether a feature works in AimVal. Add explicit coverage for path-rule fallthrough, commit/changelog review, missing/renamed row detection and behavioral fixture gaps.
- `--accept` updates lock without enforcing tests itself. The playbook requires proof before lock, but tooling does not technically gate it (sync.mjs:40-48; UPSTREAM_SYNC.md steps 5-6).
- Confirm Ryan's desired M8 agent scope, Workshop API policy, ropes, and Target Workshop feature boundary before scheduling implementation.

## Parity rows to update

Update all 56 rows after evidence review. Candidate status updates are listed row by row above. Specifically retain `in-progress` for creator rows until the human gate passes; correct the updater wording; retain port-flag as deferred; separate F1/F2 extensions; and create explicit deferrals only after Ryan's decisions for Workshop and optional upstream features. Do not mark the sweep complete based solely on changed status strings.
