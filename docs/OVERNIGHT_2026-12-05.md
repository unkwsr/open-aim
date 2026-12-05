# Overnight 2026-12-05: openVaim 1.5.0 sync and parity

Ryan's goal: finish the 1:1 openVaim rewrite, cheap. Workers are local Qwen4 (OpenCode `llama-local/qwen4-35b-a3b`, variant none; low fails with "Conflicting thinking settings"), one at a time in the shared checkout. Opus orchestrates, reviews each diff and pushes.

## Rules for every worker

- Keep every AimVal addition: Duels and PvP, KAY/O and the Grenadier face, map ambience and map VFX, skins and their VFX, the HUD work, the `valorant` ruleset, the launcher and Dev channel. Never delete or weaken them to match upstream.
- Upstream clone: `.upstream/open-aim`, read only except `git checkout`. Lock is `f74986c` (1.4.3). Target is `v1.5.0` (`91eb5be`). Full 1.5.0 changelog: `git -C .upstream/open-aim show 6afd32e:CHANGELOG.md`. Sync report: `docs/sync/2026-12-05-1.4.3-1.4.3.md` (grep it, it is 125 KB).
- Read only the line ranges you need. Files over 300 lines: grep first.
- Build `cmake --build --preset dev`. Fast checks `powershell -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1 -Fast`. Run the test cases you touched with `build/dev/apps/tests/aimval_tests.exe -tc="<name>"` (find the exe with Glob if the path differs).
- Never commit `assets-local/` or Riot files. No em dash or en dash anywhere.
- Commit on `main` with one plain message. Do not push. Report in under 30 lines: files changed, checks run with pass counts, anything left open.

## Queue

| ID | Task | State |
|---|---|---|
| S1 | Content: check out v1.5.0 in the clone, `aimval_import --all`, add the six new map names to `data/maps.json`, run tests | queued |
| S2 | Spray pattern was mirrored left/right upstream; port the fix | queued |
| S3 | Toggle crouch control setting | queued |
| S4 | A bot cannot kill you right after you kill it | queued |
| S5 | Strafer "Duel" ADAD movement in Creator | queued |
| S6 | Gold+ bots hit less while the player A-D strafes | queued |
| S7 | Unlimited and Custom FPS cap applied at startup | queued |
| S8 | creator-scene-shuffle parity row | queued |
| S9 | Headshot effect setting and blood | queued |
| S10 | Warden and Bandit | queued |
| S11 | Creator bots Hunter, Mirror, Dot; bot and dot HP 1 to 1000, Leaves after, shield refill | queued |
| S12 | Playlists | queued |
| S13 | VALORANT Training one-screen lobby with tabs, per-drill weapon and tweaks | queued |
| S14 | Older parity rows: melee inspect, tracers, shooting-error graph, angle aids, video settings, collection sights | queued |

Hard rows (Jett, Neon, Chamber traces, Reyna, Iso, Raze, round replay, ropes and ziplines, Target Workshop, death animations) wait until the queue above shows how Qwen4 does.

## Log

- 2026-12-05: v1.5.0 (`91eb5be`) found. The shallow clone reported a forced update and `sync.mjs` said "not a descendant"; after `git fetch --unshallow` the merge base is the lock `f74986c`, so it is a normal descendant. Upstream removed the 1.5.0 notes from `main`'s CHANGELOG in `91eb5be`, so the report is named 1.4.3-1.4.3 and `--accept` will refuse until the version check reads `6afd32e:CHANGELOG.md` or the tag. 1291 files: 221 port, 1056 import, 14 review.
- S1 started on Qwen4.

