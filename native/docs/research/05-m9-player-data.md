# M9.1 player data backups and transfer

## Summary

M9.1 has no AimVal backup or restore service yet. `settings.json` and UI preferences use temporary-file replacement, while Creator and duel JSON writers truncate live files directly. Run history is SQLite and needs a consistent snapshot API while the client is open. The launcher writes an access key to install-side `launcher.json`; treat that as a credential and exclude it from player archives. Upstream makes a pre-window launch copy, keeps 10 launch backups, and provides restore, import, and export of its Chromium storage tree.

## Upstream sources

| file | line or beautified range | what it proves |
|---|---:|---|
| `.upstream/open-aim/app/backups.js` | 1-20 | Backup scope is `Local Storage`, `IndexedDB`, `WebStorage`, `my-scenarios`, and `studio-drills`; launch retention is 10; backup root is `AimTrainer-Backups` under appData. |
| `.upstream/open-aim/app/backups.js` | 31-68 | Timestamp naming, `backup.json` metadata, and launch-only pruning. Manual/imported copies are not pruned. |
| `.upstream/open-aim/app/backups.js` | 70-102 | Restore stages sibling copies, renames live folders aside, rolls back completed swaps on failure, then removes old copies. |
| `.upstream/open-aim/app/backups.js` | 104-136 | Pending restore is applied on startup before window storage opens; it snapshots current state before restore; startup errors are logged and swallowed. Active storage is flushed before a live copy. |
| `.upstream/open-aim/app/backups.js` | 139-165 | UI bridge supports list/create/restore/open/export/import; export copies a selected or fresh backup folder; import checks for `Local Storage` and schedules restore. |
| `.upstream/open-aim/app/main.js` | 25-40, 1072-1075, 1313-1315 | Production user data stays under `%APPDATA%\AimTrainer`; backup startup runs after ready and before window creation. |
| `.upstream/open-aim/app/studio-store.js` | 43-67 | Creator scenario documents require schemaVersion 2 and are written via temp file then rename. |

Upstream's backup is a raw storage-folder backup, not a defined cross-platform archive schema. It is not compatible with a proposed AimVal bundle unless a future converter explicitly understands Chromium storage files. Keep upstream drill JSON compatibility separate from AimVal full-profile export.

## Values and formats

### AimVal player and install state

| path | format and current schema | write and failure behavior |
|---|---|---|
| `%APPDATA%\AimVal\settings.json` | JSON keys: `sensitivity`, `ads`, `scope`, `dpi`, `monitor`, `cap`, `reflex`, `borderless`, `threaded`, `volume`, `rank`, `favorites`, `crosshair`, `binds`. No top-level schema version. | `save_player_settings` delegates to `save_player_json`, which writes a PID-suffixed temp file, checks stream status, then `MoveFileExW(REPLACE_EXISTING | WRITE_THROUGH)`. Failure removes temp and throws, preserving the old file. Load parse errors propagate; wrong or out-of-range values retain defaults. See `game/services/player_settings.cpp:40-120`. |
| `%APPDATA%\AimVal\settings.ui.json` | JSON keys: `language`, `sfxVolume`, `agent`, `skins`; no schema version. | Path is derived by replacing `settings.json` extension with `.ui.json` (`game/screens/ui_preferences.cpp:47-54`). Writes use PID temp and `MoveFileExW` replacement; errors throw, then screen catches and shows save error. Malformed JSON returns default preferences (`ui_preferences.cpp:56-90`). |
| `%APPDATA%\AimVal\settings.import-backup.json` | JSON snapshot of the previous `PlayerSettings` object before VALORANT settings import. | `game/screens/valorant_preview.cpp:85-97,199-218` writes through `save_player_settings`; undo restores and removes this single file. Include in normal profile backup; include in portable export only if preserving undo history is desired. |
| `%APPDATA%\AimVal\drills.sqlite3` | SQLite. Table `runs` stores id, played_at, drill id, rank, score, time, kills, shots, hits, death flag, and JSON error details. No `user_version` migration/schema version is currently set. | `DrillHistory` opens read-write/create, sets 5 second busy timeout, creates table/index with `CREATE TABLE/INDEX IF NOT EXISTS`, and throws SQLite errors. Rows are appended; this is not a portable live-file copy contract. See `engine/sim/src/drill_history.cpp:48-82,84-107`. |
| `%APPDATA%\AimVal\creator\draft.json` | Current Creator draft JSON in upstream-like `{ item, drill }` form. No outer version is evident; drill scene docs have their own schemaVersion. | `screen_creator.cpp:143-173` reads and normalizes. Invalid JSON/schema silently starts a new blank drill with a status message. Save uses `ofstream` with truncation through `write_text`; directory creation errors are ignored and stream status is not checked. |
| `%APPDATA%\AimVal\creator\<export name>.json` | Exported drill scenario JSON, compatible with upstream drill format, not the editable draft. `export_scenario` chooses the filename. | Written with the same direct truncate helper in `screen_creator.cpp:176-187`. Menus enumerate regular files in the Creator folder. |
| `%APPDATA%\AimVal\creator\runs\<name>.json` | JSON `{ name, track }` for imported movement takes. | Written directly/truncated by Creator import at `screen_creator.cpp:218-239`; no version field. These runs are user data and should be included. |
| `%APPDATA%\AimVal\duels\<map>.draft.json` | JSON `{ map, setups }`, per-map local draft. | Loaded from APPDATA first, falling back to shipped `data/duels`; save uses `save_player_json` at `screen_duel_setups.cpp:47-65,152-155`. Verify helper atomicity before implementation. |
| `%APPDATA%\AimVal\duels\<map>.json` | Same setup JSON shape, containing the player's local approved setups. | APPDATA takes precedence over shipped approvals. Save occurs only after `parse_duel_setups` validation at `screen_duel_setups.cpp:47-65,166-177`; `save_player_json` writes a sibling temp file then replaces the destination (`game/services/player_settings.cpp:102-121`). |
| `%LOCALAPPDATA%\Programs\AimVal\launcher.json` | JSON fields include `channel` and `key`; test builds also write `testBuild`. No schema version. `key` is the friends-only access key. | `distribution.cpp:17-32,315-346` writes a sibling `.tmp` and calls `replace_file`; launcher reads it in `entry.cpp:192-200`, client may read it in `online_session.cpp:42-57`. Do not copy the key into portable backup/export bundles. |
| `%LOCALAPPDATA%\Programs\AimVal\current.json` | Install state JSON: version, slot, content, previous slot, channel. No schema version. | Read validates path components and reports repair guidance on invalid JSON; written by installer update code. It is derived install state, not player data. `distribution.cpp:210-218,339-343`. |
| `%LOCALAPPDATA%\Programs\AimVal\versions\...`, `content\...`, `downloads\...`, `logs\...` | Executables, immutable version files, imported content, partial downloads and logs. | Install/update state. Installer uninstaller removes these owned paths and `launcher.json` but intentionally leaves `%APPDATA%\AimVal` untouched (`entry.cpp:248-258`; `DISTRIBUTION.md:26-38`). Exclude from player-data export. |
| `%APPDATA%\AimVal\creator\<map>.png` | Generated minimap cache derived from installed content, not authored player data. | Generated from pack if missing/stale (`game/screens/creator_map.cpp:135-143,150-190`). Can be regenerated, so omit from portable bundle. |

The implementation may have additional diagnostic files when CLI/smoke modes are used. Those are output-path controlled (`apps/client/main.cpp:377-397`) and are not durable profile state. Runtime frame/overlay histories are in memory only. Repo `data/duels/*.json`, rulesets, defaults, and game assets are shipped content, not player-owned files.

### State that must remain out of player archives

Do not back up/export `launcher.json` or any access key. It is a credential tied to the local install. Do not include registry uninstall/protocol entries, shortcuts, current install slot, downloaded content, or binaries. They are reconstructed by Setup/Launcher. Export Creator authored drafts and Runs, local duel drafts and approvals, settings, UI preferences, and drill history.

### Proposed bundle and restore rules

Use a single versioned directory bundle so SQLite stays a database file and no new compression dependency is required. Proposed layout:

```text
AimVal-export-YYYYMMDD-HHMMSS/
  manifest.json
  settings.json
  settings.ui.json
  drills.sqlite3
  creator/draft.json
  creator/runs/*.json
  creator/exports/*.json
  duels/*.json
```

`manifest.json` exact fields: `format: "aimval-player-data"`, `formatVersion: 1`, `createdUtc` (RFC 3339 UTC), `appVersion`, and `files` mapping each relative path to byte length and SHA-256. No absolute paths, launcher key, cache PNGs, install files, or unknown path traversal entries. Include only present optional files. Keep upstream-compatible drill exports available as separate `.json` files, as today.

Restore should default to **replace** the selected portable categories after an explicit summary/confirmation; do not silently merge history or approvals. Support category checkboxes for settings, history, Creator, and Duel setups. Validate the entire manifest, version, paths, hashes, JSON structures, scene document versions, duel maps/setup ids, and a staged SQLite `PRAGMA integrity_check` before touching live state. Reject unknown future `formatVersion`; permit a versioned migrator for older formats. On any validation error, leave live profile unchanged and report the file and reason.

Stage all files under `%APPDATA%\AimVal\restore-staging\<id>`. Create a pre-restore backup first. Close the history connection before swapping SQLite. For JSON/profile paths, rename current files/directories to an `.old` staging sibling, move staged replacements into place, and roll back all completed moves on failure. Preserve excluded categories. A missing optional category in the bundle means no change, not deletion. Do not merge records by drill/rank: run rows need identity/order and merge semantics have not been designed.

## Current AimVal state

- `settings.json` and `settings.ui.json` already use temp-write/rename replacement. They do not have an explicit data schema version; settings serializer definitions are in `game/services/player_settings.cpp:14-120`, UI pref IO is `game/screens/ui_preferences.cpp:47-120`.
- `creator_folder()` falls back to `%TEMP%\AimVal\creator` if `APPDATA` is missing, so that unusual fallback profile would also need to be included in startup backup root resolution (`game/screens/creator_map.cpp:150-157`).
- Drill history is a single SQLite file. Its schema is created on open, writes append one row, and no backup/export/restore interface exists (`engine/sim/src/drill_history.cpp:48-132`; `engine/sim/include/av/sim/drill_history.hpp:9-22`).
- Creator draft, exported drills and imported Runs live in `creator/`; current generic Creator JSON writer truncates the destination and does not check errors (`game/screens/screen_creator.cpp:106-118,143-187,218-239`).
- Duel drafts and approved setups are separate per-map APPDATA files, overlaying shipped defaults. Both are part of authored player state (`game/screens/screen_duel_setups.cpp:22-65,152-177`).
- The launcher has no backup/import/export UI. It owns `launcher.json` and access key; Setup/Launcher distribution UI is in `apps/installer_common/window.cpp`, while profile persistence belongs in a new game service, not installer code (`apps/installer_common/entry.cpp:192-200`; `apps/installer_common/distribution.cpp:315-346`).
- M9.1 is explicitly planned as launch backups, last 10, export and import. M9.2 is the one-time `%APPDATA%\AimTrainer` importer (`docs/PLAN.md:133-145`). Current parity row `backups` is todo (`docs/parity/parity.json:84`).
- No current profile-level schema/version marker, unified inventory, startup backup, backup retention, validated bundle, restore transaction, or recovery UI exists.

## Implementation plan for a smaller model

1. Add `game/services/player_data.hpp/.cpp` with `player_data_root()`, `create_startup_backup()`, `list_backups()`, `export_bundle(destination, categories)`, `validate_bundle(path)`, and `restore_bundle(validated, categories)`. Keep it Win32/game-service specific; do not add APPDATA access to `engine/sim`.
2. At startup, call `create_startup_backup()` after resolving the profile root but before opening settings/history/Creator state. Store snapshots at `%APPDATA%\AimVal\backups\launch-YYYYMMDDTHHMMSSZ\`. Snapshot with temp directory then rename to final; write manifest last. Keep newest 10 launch backups only; never prune manual exports or pre-restore snapshots. If the current profile is empty, skip. If snapshot fails, preserve existing backups, log/display a recoverable warning, and continue startup. A corrupt older backup remains listed as corrupt and is never selected for restore; prune only after successful new snapshot.
3. Make SQLite snapshots through SQLite's backup API or an equivalent connection-safe snapshot, not `copy_file` while open. Add `DrillHistory::backup_to(path)` and `validate_database(path)` with SQLite integrity check; close/reopen on restore.
4. Change Creator `write_text` to use the existing checked atomic `save_player_json` helper (or equivalent byte writer). It currently truncates the live file and does not check stream status. Duel JSON already uses `save_player_json`, which writes a PID temp file and atomically replaces the destination (`game/services/player_settings.cpp:102-121`).
5. Add manifest validation before any write. Bound file count/size, normalize every relative path and reject absolute paths, `..`, symlinks/reparse points, duplicate names, unknown format versions, bad hashes, malformed JSON, invalid duel map ownership, and invalid SQLite. Stage only allowed player categories. Require full validation to succeed before showing the replace confirmation.
6. Restore with a rollback journal: save a `pre-restore` snapshot; stage validated files; move old selected categories aside; move staged replacements into place; rollback moves on the first error; remove `.old` only after all replacements succeed. Missing optional bundle files do not clear a live category.
7. Add a Creator/settings or dedicated Data panel for export/import and backup list/restore. Setup does not need profile controls. Launcher can link to the in-game panel, but should not parse or rewrite player data. Do not add player data functionality to `launcher.json`.
8. Sequence with M9.2: M9.1 backup must be available before migration changes AimVal data. M9.2 should stage and validate imported upstream values, make a pre-migration snapshot, then atomically apply and write its idempotency marker only after successful apply. Keep the upstream `%APPDATA%\AimTrainer` tree read-only. Never replace a newer profile on rerun.
9. Update M9.1 plan checklist and parity `backups` row to done only after retention, manual restore, export/import and real startup ordering are verified. Add a separate parity note only if the bundle format introduces a feature distinct from upstream `app/backups.js`.

## Tests and evidence

Add focused `apps/tests` coverage for service helpers and temp directories. The project-required commands after implementation are `cmake --build --preset dev`, `ctest --preset dev`, and `powershell -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1`; none were run for this research task.

| case | fixture/action | acceptance |
|---|---|---|
| Startup backup | Seed settings, UI preferences, 2 history rows, Creator draft/run and duel files; invoke startup snapshot. | Manifest contains the exact expected relative files and hashes; source profile remains unchanged. |
| Retention | Create 12 launch snapshots plus manual and pre-restore snapshots with deterministic timestamps. | Newest 10 launch snapshots remain; manual and pre-restore remain; a failed new snapshot prunes nothing. |
| Round trip | Export populated profile, restore into empty profile, reopen DB and parse all JSON. | Settings, rows/details, Creator files and Duel files match; no launcher key or absolute path appears. |
| Corrupt bundle | Corrupt hash, truncate JSON/SQLite, add `../escape`, duplicate path, unknown format version, oversized member. | Validation rejects before mutation; live files and hashes unchanged. |
| Restore failure | Inject move/rename failure after first replacement. | Rollback restores every previous selected category; staged evidence remains diagnosable. |
| Version upgrade | Load an older supported manifest through migration; submit an unknown newer version. | Older bundle migrates to v1 model; unknown future version is rejected without mutation. |
| SQLite snapshot | Keep history connection open, add rows around snapshot, validate result. | Snapshot passes `PRAGMA integrity_check` and reflects one consistent committed state. |
| M9.2 overlap | Seed AimTrainer source and an existing AimVal profile, simulate failed and successful migration. | Source stays unchanged; failure preserves current profile and marker; success has a pre-migration backup and rerun is idempotent. |

Evidence inspected: current writers/readers in the cited AimVal files; upstream backup lifecycle and UI handlers in `.upstream/open-aim/app/backups.js`; distribution install/uninstall layout in `docs/DISTRIBUTION.md` and `apps/installer_common/entry.cpp`. This was read-only research; no build, test, or app launch was performed.

## Risks and open questions

- Should backups include all `.json` files in `creator/` or only draft, Runs and exported drills? The recommendation includes user-created exports and Runs, excludes generated PNG cache.
- Current Creator write errors are mostly swallowed or not detected. Atomic writer repair should land before promising restore safety.
- `save_player_json` uses `MoveFileExW` with replace and write-through flags; confirm behavior on supported filesystems in the implementation tests.
- SQLite history has no explicit schema version or current migration framework; add `PRAGMA user_version` before future table migrations, or version backup manifest independently and migrate databases at restore time.
- Bundle directory format avoids a compression dependency but produces a folder, not a single attachment. If a single file is required, choose an archive library already present in vcpkg before implementation; none was confirmed in this research.
- `launcher.json` currently contains an access key in plaintext. Do not make a player export a credential transfer mechanism. A separate key rotation/storage task may be warranted, but is outside M9.1.
- Settings currently have no schema version, so a future export migrator cannot infer historical shapes reliably without versioning current serialized settings now.
- Startup backup cannot guarantee a complete cross-file point-in-time state while profile writers remain active. Call it before profile services open, and ensure no second AimVal process writes the same profile concurrently or add a per-profile lock.

## Parity rows to update

- `docs/parity/parity.json`: row `id: "backups"`, feature `Backups at start (last 10), restore, export, import`, upstream `app/backups.js`, milestone `M9.1`, currently `todo`. Set `done` only when the plan gate and tests above pass; notes should describe AimVal's versioned bundle and excluded install credential.
- `docs/PLAN.md`: M9.1 line 135 checklist item; no other parity row currently claims player export/import.
