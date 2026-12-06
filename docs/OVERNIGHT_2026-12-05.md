# Overnight 2026-12-05: openVaim 1.5.0 sync and parity

Ryan's goal: finish the 1:1 openVaim rewrite, cheap. Workers are local Qwen4 (OpenCode `llama-local/qwen4-35b-a3b`, variant none; low fails with "Conflicting thinking settings"), one at a time in the shared checkout. Opus orchestrates, reviews each diff and pushes.

## Rules for every worker

- Keep every AimVal addition: Duels and PvP, KAY/O and the Grenadier face, map ambience and map VFX, skins and their VFX, the HUD work, the `valorant` ruleset, the launcher and Dev channel. Never delete or weaken them to match upstream.
- Upstream clone: `.upstream/open-aim`, read only except `git checkout`. Lock is `f74986c` (1.4.3). Target is `v1.5.0` (`91eb5be`). Full 1.5.0 changelog: `git -C .upstream/open-aim show 6afd32e:CHANGELOG.md`. Sync report: `docs/sync/2026-12-05-1.4.3-1.4.3.md` (grep it, it is 125 KB).
- Read only the line ranges you need. Files over 300 lines: grep first.
- Build `cmake --build --preset dev`. Fast checks `powershell -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1 -Fast`. Run the test cases you touched with `build/dev/apps/tests/aimval_tests.exe -tc="<name>"` (find the exe with Glob if the path differs).
- Never pass `-D` flags to `cmake --preset dev` or edit `CMakeCache.txt`. S1 left `CMAKE_CXX_FLAGS` empty, which dropped `/EHsc` and broke `tools/check.ps1`. Fix with `cmake --preset dev -U "CMAKE_*_FLAGS*"` inside `tools/devshell.ps1`.
- Never commit `assets-local/` or Riot files. No em dash or en dash anywhere.
- A 1.5.0 behavior change that makes a 1.4.3 trace fail goes to `sync/1.5.0`, never `main` (main's traces are the 1.4.3 truth).
- Commit on `main` with one plain message. Do not push. Report in under 30 lines: files changed, checks run with pass counts, anything left open.

## Queue

| ID | Task | State |
|---|---|---|
| S1 | Content: check out v1.5.0 in the clone, `aimval_import --all`, add the six new map names to `data/maps.json`, run tests | queued |
| S2 | Spray pattern was mirrored left/right upstream; port the fix | done on sync |
| S3 | Toggle crouch control setting | done |
| S4 | A bot cannot kill you right after you kill it | done on sync |
| S5 | Strafer "Duel" ADAD movement in Creator | done |
| S6 | Gold+ bots hit less while the player A-D strafes | done on sync |
| S7 | Unlimited and Custom FPS cap applied at startup | not applicable |
| S8 | creator-scene-shuffle parity row | done |
| S9 | Headshot effect setting and blood: S9a emitter simulation (done on sync), S9b D3D11 batch, Flash or Blood setting, body and leg blood on agent bots only | done on sync |
| S10 | Warden and Bandit | done on sync; Duels wait on S20 |
| S11a | Creator Mirror bot, Leaves after, bot and dot HP 1 to 1000, shield refill | done on sync |
| S11b | Creator Hunter bot (rush-bot-v1, hunter-v2) | started (PORT_SPECS_2026-12-06.md) |
| S12 | Playlists | queued |
| S13 | VALORANT Training one-screen lobby with tabs, per-drill weapon and tweaks | started (PORT_SPECS_2026-12-06.md) |
| S18 | Re-record `traces/shot-vandal` and `shot-phantom` from 1.5.0 (spray yaw is mirrored); needs the recorder patches updated for 1.5.0. Also `traces/drill-shooter` (1.5.0 cut the scenario reaction from 0.9 to 1.1 s to 0.6 to 0.75 s) | done on sync; vandal and phantom wait on S19 |
| S19 | 1.5.0 native hitboxes from the animated skeleton (`all-motion-native-hitboxes-v1`) | started (PORT_SPECS_2026-12-06.md) |
| S15 | 1.5.0 drills: `item.docBytes` missing in 9 new drills, "All 119 upstream drills load" must pass on `sync/1.5.0` | done on sync |
| S16 | Port move-dodge (`__aimMoveDodge`, rules moveDodge, adadMiss) with 1.5.0 strafe-miss-v1; never ported and missing from the parity ledger | done on main (1.4.3 part); 1.5.0 strafe-miss-v1 still open |
| S17 | Boxyard arena drill and Fracture native BC1 and BC3 KTX2 | done on sync |
| S20 | ADS camera follow, Warden and Bandit third person packs for Duels | started (PORT_SPECS_2026-12-06.md) |
| S14 | Older parity rows: melee inspect, tracers, shooting-error graph, angle aids, video settings, collection sights | started, GPT-6.1 Terra (PORT_SPECS_2026-12-06.md) |
| S21 | First person weapon placement (Bandit sits too low) | started, GPT-6.1 Terra (PORT_SPECS_2026-12-06.md) |

Hard rows (Jett, Neon, Chamber traces, Reyna, Iso, Raze, round replay, ropes and ziplines, Target Workshop, death animations) wait until the queue above shows how Qwen4 does.

## Log

- 2026-12-05: v1.5.0 (`91eb5be`) found. The shallow clone reported a forced update and `sync.mjs` said "not a descendant"; after `git fetch --unshallow` the merge base is the lock `f74986c`, so it is a normal descendant. Upstream removed the 1.5.0 notes from `main`'s CHANGELOG in `91eb5be`, so the report is named 1.4.3-1.4.3 and `--accept` will refuse until the version check reads `6afd32e:CHANGELOG.md` or the tag. 1291 files: 221 port, 1056 import, 14 review.
- S1 started on Qwen4.

- S1 done as `6e50458`: five map entries (aimrush1, aimrush2, boxyard, canyon as Fracture, fastreflex). Packs fail: null lightmaps (aimrush1, aimrush2, fastreflex), 2D Basis KTX2 (canyon), no glb (boxyard, likely generated by `app/studio/boxyards.js`). `--all` stops at "Cannot locate agent table ,go=". The commit lives on `sync/1.5.0` (UPSTREAM_SYNC step 2), because map entries without packs fail the PVS test and would reach Dev through the five-minute sync. All 1.5.0 work merges into `sync/1.5.0`; `sync/1.5.0` merges into `main` when `tools/check.ps1 -Fast` passes with the clone at v1.5.0.
- With the clone at v1.5.0, `main` fails `sim_scene_doc_tests.cpp:414` (hardcoded 104 drills, 1.5.0 has 119) and `aimval_studio_upstream`/`aimval_studio_roundtrip`. Run `main` tests with the clone at `f74986c`.
- S1b (null lightmaps, agent table markers) started on Qwen4.
- S5 done as `d36bde7` plus lead fix `9a9c0e7` (the duel path discarded the leg-speed draw, so `strafeCap` was never set). Strafe tests 3 cases, 68 assertions. Merged into `sync/1.5.0` at `5b9eb62`.
- S3 (toggle crouch, copied from the `ads_toggle` plumbing) started on Qwen4.
- S3 done as `acd6699`, merged straight into `main` at `7f511c6` (independent of the content sync). 15 settings and crouch cases, 23 fast ctests.
- S8 (creator-scene-shuffle, `app/drill-shuffle.js`) started on Qwen4.
- Main restored from the shadow copy passes `check -Fast` 23/23. `AimVal Dev sync` re-enabled.
- S1b done: the worker's string-scanning glTF repair was replaced. A normal parse runs first; only on failure `av::glb_without_null_bounds` (new, `engine/core`) rebuilds the JSON chunk with nlohmann, dropping min/max arrays that hold null. The null bounds come from POSITION accessors that are entirely NaN (aimrush1 has two), so the render map builder and sim collision skip those primitives, as three.js draws nothing for them. Null `pvs.json` means no culling, like upstream's `.catch(() => null)`. Collision loads all 15 maps. Counts bumped to 1.5.0 (15 maps, 119 drills). Merged into `sync/1.5.0` at `e0e5225`. Remaining fails on `sync/1.5.0`: boxyard pack (S17), drill `docBytes` (S15), studio upstream and roundtrip.
- The S1b worktree (`C:/Users/Ryan/.t3/worktrees/AimVal/t3-12478e37-4ab97572115714df`) is kept as the `sync/1.5.0` workspace. Its `.upstream` is a junction to `C:/Users/Ryan/.t3/upstream-150` (a git worktree of the clone at v1.5.0), so main's clone stays at the lock. Its `content` holds hardlinks to main's packs: never reimport an existing map there. Remove junctions with `cmd /c rmdir` only.
- S7 not applicable: AimVal has no in-game Unlimited or Custom cap; the cap comes from launch settings.
- S2 (spray mirror, `recoil-mirror-v1`) and S4 (`post-kill-grace-v1`, `lethal-grace-v1`) started on Qwen4 in parallel worktrees.
- S2 done: the worker made both sign flips but reported it could not run commands; the lead built and tested. `aimval_shot_vandal` and `aimval_shot_phantom` then fail only on recoil yaw fields (first divergence frame 33, `recoilYawRadians`), which is the fix itself against 1.4.3 recordings. Merged into `sync/1.5.0` at `fb3c013` (this also brought `main` into the sync branch; one test file conflict, both cases kept), plus render poses for the new maps at `78c218e`. Re-recording is S18.
- `aimval_installer_tests` and `aimval_installer_coexistence` failed once while a worker built in parallel and passed when rerun alone.
- S15 (1.5.0 drill items) started on Qwen4, using `AIMVAL_UPSTREAM` pointed at the v1.5.0 checkout.
- S15 done: the worker made `docBytes` optional and grew the map list to 15 (aimrush1, aimrush2, fastreflex, canyon), but missed the map list test, which the lead fixed. That growth also let Duels draft maps without Duel spawns, because the Duel draft, lobby combo and match map picker all read the upstream list. New `net::duel_map_ids()` keeps Duels on the maps in the network catalog (the 11 with two spawn scenarios). Pushed to `sync/1.5.0` at `6e80e53`. Canyon is Fracture and has no pack yet (S17).
- S9 scoped: 1.5.0 adds a VALORANT emitter system (`valHeadshotRenderer`) with three live blood sets; the `val-headshot` spark set is dormant upstream (`__aimValHeadshot` is never set). Split into S9a (CPU simulation, Qwen4) and S9b (render batch and setting). It reads 1.5.0 assets, so it lands on `sync/1.5.0`.
- S4: the worker merged into `main` and pushed on its own, and its port had two faults: every hit inside the grace window missed (upstream only stops shots that would kill), and a held shot was logged twice. Reverted on main (`ddfdb96`, tree equal to the last verified main). The lead rewrote it on `sync/1.5.0` (`16d0e65`): a killing shot waits 19 ticks and lands unless its bot died, respawned or post-kill grace started (`traded` 1 or 2); inside 1 s after a kill a killing shot misses; rush mimic bots skip it; `postKillGrace` and `lethalGrace` read from rule extras so docs round-trip. New test: death comes exactly 19 ticks later with grace on, and nothing is counted twice.
- `aimval_drill_traces` fails on `sync/1.5.0` with or without S4 (first divergence tick 95 in `drill-shooter`). Cause: the 1.5.0 scenario `ascent-a-main-attack-pre-aim-easy.json` has a faster bot reaction. Re-record under S18.
- First S9a attempt dropped (no distance scale, no 160 particle recycling, JSON rebuilt per particle). S9a redo and S16 started on Qwen4; worker specs now say not to merge or push.
- S16 merged into `main` at `7ca4626` after lead fixes: the bot id is hashed as its decimal string like upstream `String(id)`, head shots that drift off the head become body shots with body damage, pellet counts are kept, aim error defaults to 2.8 and the bot offset is part of its aim origin. Jett Dash protection is not ported (the drill sim has no Dash state). `check -Fast` passes and all 12 shot, movement and drill traces pass on main.
- S9a second attempt rejected: vec3 curves copied component 0 into all three, `rot` never parsed, mode names guessed.
- llama-server retuned (thinking on by default, coding sampler, q8_0 KV, `-ncmoe 26`); verified with a 44K prompt and two at once. S9a third attempt started with thinking at medium as the comparison.
- S9a third attempt (Qwen4, thinking high) cancelled after about 2 hours with only the header written. Gemini 4 Hydrogen redid it in about 15 minutes; review found it matches upstream `pick`, `curve`, `spawn` and `update` line by line (per component ranges, `rot` parsed, exact strings, scaleDist, 160 cap, rnd order). Cherry picked onto `sync/1.5.0` at `9255e50`; 7 emitter cases and 927 assertions pass. One deviation: upstream skips particles whose texture has not loaded; the renderer (S9b) owns that.
- `sync/1.5.0` failing tests before and after S9a: map PVS (no canyon or boxyard pack, S17), shot vandal and phantom (S18), studio upstream and roundtrip.
- Local model server moved from llama.cpp to Strata 0.1.74 with UD-IQ4_XS and its MTP draft layer (`~/Scripts/start-qwen4.ps1`, preset `qwen4-iq4`). Same workload: 120 generated tokens/sec against 43, 44K prompt at 2,786 tokens/sec against 2,320, one request at a time. The llama.cpp launcher is `~/Scripts/start-qwen4-llama.ps1`.
- S6 (Gemini 4 Hydrogen on Agy Bambooz): 1.5.0 strafe-miss-v1 ported. Gold+ bots miss up to 13% more while the player moves sideways (32 tick average, teleports clamped at 0.1 m), pellets scale by `1 - smF`, single shots roll salt 7, `strafeMiss` and `adadMiss` rules follow upstream, and rush mimic bots skip move-dodge. Reviewed against upstream 12182 to 12305 and 3160 to 3170. Cherry picked onto `sync/1.5.0` at `790d418` (same tree as the tested commit): drill and dodge tests 34 of 34, check -Fast fails only shot vandal and phantom (S18).
- S9b first worker (Gemini on Agy Bambooz) stopped on quota half way; WIP `04cde62`. GPT-6.1 Terra (high) is finishing it.
- S9b (GPT-6.1 Terra high, from the Gemini WIP): D3D11 batch per blood set (160 quads, one draw each, premultiplied blend, depth test without write, mipmapped textures, particles with unloaded textures skipped), routing per upstream spawn (Blood head goes to blood headshot, else flipbook; Blood body or legs only on agent bots and Duel opponents; else the native flash), Headshot effect setting Flash or Blood in Video next to Kill banner. Every pellet and wallbang hit now spawns an effect, as upstream does, so drills also flash on body hits. Missing blood assets fall back to the flash. Assets load at runtime from `AIMVAL_UPSTREAM`; nothing Riot derived committed. On `sync/1.5.0` at `004872d` over S6: build passes, 56 emitter, blood, headshot, setting, dodge and drill cases (3,562 assertions) pass, and a 600 frame smoke run with Blood selected (throwaway APPDATA, second monitor) exited 0. Gap: upstream skips effects on grid dot targets; this port does not.
- 2026-12-06: specs for S17, S18, S10 and S11a written to `docs/PORT_SPECS_2026-12-06.md`; Gemini 4 Hydrogen workers started, one per spec, each on a `port/<id>` branch from `sync/1.5.0`. Canyon textures are native BC1 and BC3 KTX2 (vkFormat 133, 134, 137, 138, Zstandard), not Basis. Boxyard has no glb upstream: it is a `mapId: null` crate arena drill and a Creator place, so its `data/maps.json` entry from S1 goes. S11 split: Hunter is S11b.
- S18 (Gemini 4 Hydrogen on Agy Bambooz): recorder pinned to v1.5.0, two `patch-trace.cjs` anchors re-anchored on the 1.5.0 bundle (lead fix: damage is captured before the health check again, as in the 1.4.3 patch; patched bundle syntax checked), `shot-vandal`, `shot-phantom` and `drill-shooter` re-recorded. Recorder verify scripts pass; ctest trace and shot 11 of 13. `aimval_drill_traces` now passes. Vandal and phantom miss only frame 32 hit point by 2.6 mm (1.5.0 skeleton driven hitboxes), queued as S19. Fast-forwarded `sync/1.5.0` to `a54be06`.
- S11a (Gemini 4 Hydrogen on Agy Ryan): Mirror bot (live copy with side, depth, delay, reach, 14 m/s cap and box collision), Leaves after, bot and dot HP to 1000 with dot body damage, shield and heal refill flushed after enemy shots as upstream T5 and __aimKRFlush, Creator panel fields. Lead review against upstream aimMirrorUpdate and leave-after-v1: one fix, Leaves after now runs after flash resolution as upstream. Merged into sync/1.5.0 at 3619af5: drill, studio upstream, ability and seven movement traces pass; studio roundtrip fails only the two Fracture scenarios it failed before. The worker smoke run played the drill (11 hits, 2 kills) but rendered 0 frames because the second monitor was occluded; a 300 frame smoke is still owed. S11b (Hunter) started on Agy Ryan.
- S17 (Gemini 4 Hydrogen on Agy Bambooz): native KTX2 BC1, BC3 and BC7 unpacked (vkFormat 133, 134, 137, 138, 145, 146) with sRGB variants through the pack and D3D11 paths; canyon (Fracture) pack builds and the offscreen shot is textured. Boxyard left `data/maps.json` and is now an arena drill and Creator place. Merge conflict in `sim_studio_tests.cpp` resolved keeping both sides. Merged into sync/1.5.0 at dabca72; map PVS passes. 300 frame smoke still owed (display occluded).
- S10 (Gemini 4 Hydrogen on Agy Ryan): extractor prefers top level names when a name is ambiguous and is pinned to 91eb5be; weapon table regenerated. Warden (with ACOG scope overlay) and Bandit added to loadout, HUD and audio; captures inspected. Other table changes: Vandal and Phantom gain `adsFollowPitch` and `adsFollowYaw` 0.8 (not yet read by the camera), Tour de Force ADS transition 0.1 s. Duels leave both guns out until third person packs exist. Merged into sync/1.5.0 at 0a778bf. Follow ups are S20; S13 (Training lobby) started.
