# Upstream sync

How one agent brings a new openVaim release into AimVal. Upstream is `unkwsr/open-aim` `main`; the commit AimVal matches is in `upstream.lock.json`.

## Why this is cheap

AimVal reads upstream content in its own formats (drill JSON, map glb and sidecars, viewmodels, sounds, translations). A release that only adds drills or maps needs no code: re-run the importer and its checks. Only logic changes need porting, and the tools below find them, pair the renamed minified chunks, and turn them into a task list.

## One-time setup

```powershell
git clone --no-checkout https://github.com/unkwsr/open-aim.git .upstream/open-aim
git -C .upstream/open-aim config core.longpaths true
git -C .upstream/open-aim checkout <commit from upstream.lock.json>
```

`.upstream/` is git-ignored. Point the tools elsewhere with `AIMVAL_UPSTREAM=<dir>` or `--upstream <dir>`. `tools/upstream/sync.mjs` makes the clone itself if it is missing.

## The sync, step by step

0. Target. `git -C .upstream/open-aim ls-remote --tags --heads https://github.com/unkwsr/open-aim.git` lists
   `main` and every release tag. AimVal tracks `main`, so a newer tag that is not on `main` needs Ryan's
   decision before the sync starts. Record the tag and commit you are targeting.
1. Report. `node tools/upstream/sync.mjs --fetch` fetches `main` and tags, then writes
   `docs/sync/<date>-<from-version>-<to-version>.md` (and a `.json` twin) with the new changelog sections,
   commits, drill checks, touched maps, paired minified chunks with their new and removed strings, removed
   paths, unclassified paths, and every changed file sorted into `import`, `port`, `review` or `ignore` by
   `tools/upstream/rules.mjs`. If it prints `Up to date at <commit>`, `main` equals the lock, no report is
   written and the sync stops there. Record the checked commit, the newest tag and that the playbook was
   exercised. Do not move the lock.
2. Branch. `git switch -c sync/<to-version>`.
3. Content. Check out the target commit in the clone and run `aimval_import --all`. Then run `aimval_tests`
   (all 104 drills parse and reference known behaviors and maps) and `ctest --preset dev` (map packs, collision
   and PVS against the glb). New map: add its display name to `data/maps.json` (the report names it) and run the
   map smoke shot. A drill with an unknown `schemaVersion` or a new bot behavior blocks the import; port that
   format change first (step 4).
4. Logic. For each `port` area in the report:
   - Read the new changelog section first. It says in plain words what changed.
   - Readable sources (`app/*.js`, `app/studio/*`, `tools/patch-*.cjs`, `app/site/aim-ads/*.mjs`, `app/site/aim-audio/*.mjs`): read the diff with `git -C .upstream/open-aim diff <from> <to> -- <path>`.
   - Minified chunks: the report pairs each new chunk with the old chunk it replaces. Beautify both (`npx --yes prettier@3.3.3 --parser babel <file>`) and diff. The new and removed strings in the report point at the changed functions; search for them.
   - Port the behavior into the AimVal module that owns the area (see `docs/parity/parity.json`). Do not port Electron or browser plumbing; port what the player sees and what the sim computes.
   - Update the parity row: `upstreamRef` to the new commit, `status`, and notes.
5. Prove it. `aimval_tests` (unit and content), then golden traces for every drill the change touches
   (`aimval_tests --trace traces/<name>.jsonl`; use `--ability-trace` for the ability fixtures). Record new
   traces from the patched upstream build when a drill or behavior is new (see Traces below).
6. Lock. `node tools/upstream/sync.mjs --accept --to <commit>` updates `upstream.lock.json`. It refuses a
   target that is not a descendant of the current lock and a target with no `CHANGELOG.md` version. Regenerate
   the inventory with `node tools/upstream/inventory.mjs` and commit everything on the branch.
7. Report back in about 20 lines: version range, what was imported, what was ported, what was deferred and why, checks run.

## Lock handling

`--accept` moves the lock forward only. It does not prove a port, run tests, or check that a `port` task was
read. That proof is step 5, and it must happen before step 6. A failed or partial sync leaves the lock where
it is and the parity rows open. A new upstream release is never adopted without recording its version, commit,
changelog summary and the reason in the sync report.

## Rules for the sync agent

- Never edit the upstream clone except to check out commits.
- Never commit Riot-derived files (maps, viewmodels, sounds, agent models) into AimVal.
- Never change AimVal-only behavior (rulesets, input chain, UI rules) to match upstream. Upstream wins for drill content and game rules under the `upstream` ruleset; AimVal wins for the frame loop and anything under `data/overrides`.
- When upstream removes something, mark the parity row `removed-upstream` and keep AimVal's copy unless Ryan says otherwise.
- If a logic change cannot be understood from the diff and changelog, leave the parity row `blocked` with the reason and continue with the rest.

## Traces

Upstream already patches its minified game with small scripts (`tools/patch-*.cjs`). AimVal adds one more, kept in `tools/trace/patch-trace.cjs` (to be written in milestone M3), applied to a scratch copy of the upstream app, never to the clone:

- fixes the random seed and the frame time (a fixed `dt` per frame) so a run is reproducible,
- records per frame: input (mouse counts, keys, buttons), dt, camera yaw, pitch and position, player velocity and state, every shot (origin, direction, spread, hit target, hit zone, damage), bot states and spawns,
- writes one JSON lines file per run.

`aimval_tests --trace` feeds the same inputs and dts through `av_sim` with the `upstream` ruleset and reports the first frame and field that drift past tolerance (position 1 mm, angles 1e-4 degrees, shot directions 1e-3 degrees, identical hits and spawns).

## Tool reference

| Command | What it does |
|---|---|
| `node tools/upstream/inventory.mjs [--ref <commit>]` | Writes `docs/parity/inventory.json` and `INVENTORY.md`: maps with display names, drills, behaviors, viewmodels, readable modules, minified bundles, file counts per sync bucket |
| `node tools/upstream/sync.mjs [--fetch] [--from <ref>] [--to <ref>]` | Fetches `main` and tags with `--fetch`, then writes the sync report for a range. Prints `Up to date` and writes nothing when the range is empty |
| `node tools/upstream/sync.mjs --accept --to <ref>` | Moves the lock after a finished sync. Refuses a target that is not a descendant of the lock or has no changelog version |

Both tools only read the clone through `git ls-tree`, `git show` and `git diff`, so they work on any commit without a checkout. `docs/sync/example-1.4.0-to-1.4.3.md` is a real report for upstream 1.4.0 to 1.4.3 (19 commits, 438 files), generated on 2026-12-02. It predates the 2026-12-03 path fix: it names `content/maps.json` where the map table is `data/maps.json`.
