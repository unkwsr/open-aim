# M9.2 openVaim data import

## Summary

Upstream's Electron userData is %APPDATA%\AimTrainer; Chromium localStorage is under Local Storage\leveldb.
This PC has that profile and LevelDB files, but no IndexedDB directory; the contents were not parsed.
No upstream source declares or opens an IndexedDB database. User data instead appears in localStorage and JSON files.
AimVal already has JSON settings, UI preferences, Creator JSON files, and SQLite run history.
Prefer a versioned, offline export from upstream's own runtime, then a validated AimVal import with a pre-import backup.

## Upstream sources

| file | line or beautified range | what it proves |
|---|---:|---|
| .upstream/open-aim/app/main.js | 27-34 | AIM_PROFILE override, otherwise Electron appData and userData resolve to the AimTrainer directory. |
| .upstream/open-aim/app/backups.js | 15-21, 131-136 | Upstream names Local Storage, IndexedDB, WebStorage, my-scenarios, and studio-drills as user data, and copies userData for backup. |
| .upstream/open-aim/app/preload.js | 12-26 | First-run defaults and skin defaults write localStorage keys. |
| .upstream/open-aim/app/valorant-import.js | 8 | The VALORANT import converter maps upstream display, audio, sensitivity, crosshair, and bindings keys. |
| .upstream/open-aim/app/agent-picker.js | 19, 60, 116 | Agent choice is aim-agent, default jett; binds also read al-keybinds-v1. |
| .upstream/open-aim/app/enemy-rank-cards.js | 97-106 | Run records live in al-workshop-runs-v1. |
| .upstream/open-aim/app/collection.js | 9-50, 81-85 | Equipped collection IDs use the listed es-*-skin keys. |
| .upstream/open-aim/app/community-workshop.js | 379-384 | Workshop review played-state key is workshop-review-played. |
| .upstream/open-aim/app/studio/studio.js | 29, 176-184, 3519, 3655-3694, 3936-3946 | Creator local/session keys include coach, active draft, recording/take, open saved items, and recent surface colors. |
| .upstream/open-aim/app/studio-store.js | 1-12, 110-115, 152-158 | Creator drills, takes, and saved bots are files under userData subdirectories. |
| .upstream/open-aim/app/player-tools.js | 144, 153-174, 201 | Sensitivity and DPI reads; DPI key is es-mouse-dpi. |
| .upstream/open-aim/app/language.js | 11-14, 157 | UI language key is aim-ui-lang, accepted values en, ko, ja, zh. |
| .upstream/open-aim/app/interface-mode.js | 11, 18-26 | es-ui-mode, with enhanced default and performance option. |
| .upstream/open-aim/app/hit-sound.js | 9, 14-15, 61 | aim-hit-sound choice and use of audio settings. |
| .upstream/open-aim/app/shooting-error.js | 15, 25-26 | es-shot-graph values off, graph, numbers. |
| .upstream/open-aim/app/site/aim-tracers/settings.mjs | 2, 12, 15 | Advanced tracer settings use es-advanced-tracers-v1 and JSON. |
| .upstream/open-aim/app/main.js | 258, 417, 476, 498, 722-734 | Additional userData files: workshop session, drill names, enemy ranks, shell settings, hidden lobby drills. |
| game/services/player_settings.hpp | 8-22 | AimVal settings fields and defaults. |
| game/services/player_settings.cpp | 46-58, 61-97 | Settings path %APPDATA%/AimVal/settings.json, accepted fields, ranges, and bind validation. |
| game/screens/ui_preferences.hpp | 10-21 | AimVal language, SFX volume, agent and equipped skin defaults. |
| game/screens/ui_preferences.cpp | 47-53, 97-105 | UI prefs path is settings.json with extension replaced by .ui.json; serialized preference shape. |
| engine/sim/include/av/sim/drill_history.hpp | 9-12; engine/sim/src/drill_history.cpp | AimVal drill history defaults to %APPDATA%/AimVal/drills.sqlite3. |
| docs/PLAN.md | 133-136; docs/parity/parity.json | M9.2 is unchecked; parity row data-migration is todo. |

## Values and formats

### Storage locations observed

- Upstream sets app.getPath("userData") to path.join(app.getPath("appData"), "AimTrainer"), unless AIM_PROFILE supplies the profile root. With the default Windows appData this is %APPDATA%\AimTrainer (app/main.js:27-34).
- Chromium localStorage directory: %APPDATA%\AimTrainer\Local Storage\leveldb. This machine has 000005.ldb, 000006.log, 000007.ldb, CURRENT, LOCK, LOG, and MANIFEST-000001 there. Filenames only were inspected.
- Upstream backup code names IndexedDB as a profile directory, but source search found no indexedDB API use, database-open call, or database name. This PC has no %APPDATA%\AimTrainer\IndexedDB directory. No IndexedDB databases are evidenced for this profile.
- Creator durable files are under studio-drills, studio-runs, and studio-bots. The studio-active-draft-v1, studio-recording, and studio-take keys use sessionStorage, so they are transient and may not survive app exit.

### localStorage key inventory

Defaults below are upstream fallback values when visible in readable source. JSON shape examples are schematic and are not claims about Ryan's private profile values. Many keys are scalar strings because Web Storage stores strings; JSON keys are identified as JSON.

| key | type and meaning | default or example shape | source |
|---|---|---|---|
| al-display-settings-v1 | JSON display/video options | {} if absent; fields consumed include renderEveryNthFrame | frame-log.js:210; frame-meter.js:27 |
| al-audio-settings-v1 | JSON audio settings | {}; enabled, volume | hit-sound.js:61 |
| al-sensitivity-v1 | numeric string, sensitivity | no usable value falls through; positive number | player-tools.js:153 |
| al-crosshair-v1 | JSON crosshair configuration | VALORANT import key; object | valorant-import.js:8 |
| al-keybinds-v1 | JSON action-to-key arrays | { action: ["KeyE", null] } style; action arrays | agent-picker.js:60; valorant-import.js:8 |
| al-aim-aids-v1 | JSON aim-aid toggles, initialized when storage is empty | {easy:boolean, other:boolean} | preload.js:12-15 |
| al-preaim-assist-v1 | JSON pre-aim assist toggles | {line:false,easyLine:false,spots:false} | preload.js:12-15 |
| al-workshop-runs-v1 | JSON array of local workshop run records, including drill/rank data | [] when absent | enemy-rank-cards.js:97-106 |
| aim-agent | agent ID | jett; accepted neon or chamber plus fallback | agent-picker.js:19,116 |
| aim-ui-lang | locale string | en; en, ko, ja, zh | language.js:11-14 |
| aim-hit-sound | sound choice | porphyr; or custom | hit-sound.js:9,14-15 |
| aim-scope-zoom2-v1 | scope zoom input mode | click; or key | scope-zoom-setting.js:2,10-11,30 |
| aim-frame-meter-mode | frame meter mode | normalizes to on; details supported; code also checks off | frame-meter.js:30-33 |
| aim-frame-custom-fps-v1 | integer custom FPS string | accepted 30 to 1000 | video-settings.js:5,62 |
| aim-unlimited-v1 | unlimited frame cap choice | boolean-like string; exact default depends on settings branch | bundled app/site/next/js; direct literal extraction |
| aim-refresh-default-v1 | display refresh default preference | value not established in readable source | bundled app/site/next/js; direct literal extraction |
| aim-round-lab-bg | round lab background | map; light or dark | bundled app/site/next/js; direct literal extraction |
| aim-prep-key-changes | recent equipment-change diagnostics | JSON array capped at 20 entries, each has timestamp, attempt, diff | bundled app/site/next/js; direct literal extraction |
| aim-map-culling-v1 | map culling enabled state | on unless off | site/local/threaded-game-bridge.mjs:1-2 |
| aim-map-culling-method-v2 | culling strategy | ranges; chunks also supported | site/local/threaded-game-bridge.mjs:5-6 |
| aim-smooth-aim-v1 | smooth aim toggle | off unless on | site/local/threaded-game-bridge.mjs:25-26 |
| aim-potato-v1, aim-potato-prev-v1, aim-potato-by-preset-v1 | video potato preset and prior state | exact values depend on preset UI | video-settings.js:13 |
| es-fps-meter | legacy FPS meter state | migration fallback key; current setting key is dynamic | frame-meter.js:26-33 |
| es-player-model | player model ID | jett | local-customization.js:5 |
| es-vandal-skin, es-melee-skin, es-phantom-skin, es-sheriff-skin, es-operator-skin, es-guardian-skin, es-ghost-skin | equipped skin ID per weapon | collection-specific fallback IDs; first-run defaults can override on empty storage | collection.js:9-50; preload.js:21-26 |
| es-classic-skin | classic skin | forcibly set to default | local-customization.js:24 |
| es-mouse-dpi | integer DPI string | 800 | player-tools.js:144,174,201 |
| es-ui-mode | interface mode | enhanced; or performance | interface-mode.js:11,18-26 |
| es-shot-graph | shooting error display mode | off; graph or numbers | shooting-error.js:15,25-26 |
| es-advanced-tracers-v1 | JSON advanced tracer settings | sanitized object; exact fields are in aim-tracers/settings.mjs | settings.mjs:2,12,15 |
| es-discord-collapsed | boolean-like collapsed state | "1" means collapsed | lobby-bar.js:199-204 |
| es-startup-look | startup screen selection | empty string if absent; chosen look string | startup-screen.js:169-173 |
| studio-view | Creator view mode | 2d; 3d or detailed | studio/studio.js:1172-1178 |
| studio-saved-open | JSON array of saved drill IDs currently opened | [] | studio/studio.js:3655-3694 |
| studio-recent-surface-colors | JSON recent color list | [] | studio/studio.js:3936-3946 |
| studio-coach-done | onboarding completion marker | absent means show coach; "1" means done | studio/studio.js:29,4113-4138 |
| workshop-review-played | JSON object of reviewed/played workshop items | {} | community-workshop.js:379-384 |
| ov-skin-defaults-v1 | first-run skin-default marker | "1" after first-run defaults are written | preload.js:21-26 |
| aim-valorant-import-hide-startup-v1 | VALORANT import prompt preference | "1" hides startup prompt | valorant-import-ui.js:5,30-31 |
| aim-valorant-import-undo-v1 | temporary undo snapshot for the latest VALORANT import | JSON {values: object, vsync: ...} | valorant-import-ui.js:5,98-103,136 |

Transient sessionStorage keys found in source are aim-from-studio, review-play, studio-active-draft-v1, studio-recording, and studio-take. The first two are navigation handoffs; the Creator draft and recording/take pair carry in-progress state (startup-screen.js:86-92; studio/studio.js:176-184,3519-3530,4161).

Other localStorage keys are written in bundled/minified app/site/next/js modules and may be constructed through constants or adapters. A static literal scan across 185 app and scripts JS-family files found additional direct keys, but variable-key calls and indirect storage adapters mean it does not prove a complete key list. M9.2 should export the entire storage map and preserve unknown keys in the export manifest rather than silently dropping them. al- does not mean every key is persistent user data: some are defaults, caches, import undo, or diagnostics.

## Current AimVal state

- Settings are %APPDATA%/AimVal/settings.json. Existing fields include sensitivity, ADS/scope multipliers, DPI, monitor, cap, Reflex, borderless, threaded, master volume, rank, favorites, crosshair object, and binds (player_settings.hpp:8-22; player_settings.cpp:46-97).
- Settings reader validates numeric ranges and accepts only known bind action names from its existing defaults. A raw upstream keybind map cannot be copied as-is without translating actions and KeyboardEvent.code names (player_settings.cpp:61-97).
- UI prefs are settings.ui.json, with language, SFX volume, agent, and equipped skin IDs (ui_preferences.cpp:47-53,97-105).
- Run history is SQLite at %APPDATA%/AimVal/drills.sqlite3; the current API stores per-drill best completed result per rank, not every upstream run record (drill_history.cpp:48-62,84-109; apps/tests/sim_drill_tests.cpp:238-272).
- Creator import/export already accepts upstream {item, drill} drafts and {item, scene} scenarios. AimVal Creator drafts are files in %APPDATA%/AimVal/creator (docs/HANDOFF.md Creator section; engine/sim/src/scene_doc.cpp; engine/sim/src/studio_export.cpp).
- AimVal had no M9.2 importer when this research was written. The implemented importer and
  its deviations are recorded below and in `docs/HANDOFF.md`.

## Implementation plan for a smaller model

1. Create a read-only upstream export path. Best option: add an export command to upstream's own Electron app, running in its renderer so Chromium returns Object.entries(localStorage) and enumerates each indexedDB.databases() result if supported. Also copy the known JSON userData directories and files. Emit a versioned JSON manifest plus separate payload files. Do not make AimVal decode Chromium's live LevelDB itself.
2. Include metadata: schema version, upstream app version, export timestamp, source profile path, per-file relative path, byte size, SHA-256, and storage kind. Unknown localStorage keys and IndexedDB database/store records must remain available in the export, with an explicit unsupported-data report.
3. AimVal detects %APPDATA%\AimTrainer and the Local Storage\leveldb directory. Detection only offers import; it does not read or modify the profile. Preview reports recognized keys, files, record counts, invalid values, conflicts with existing AimVal data, and lossy/unmapped items.
4. Require upstream closed before any offline file copy. For export, the upstream renderer should flush storage and produce a snapshot. Do not read a live LevelDB directory concurrently because recent changes can remain in process memory (app/backups.js:131-136).
5. Before applying any selected import, copy AimVal settings, UI prefs, Creator files, and drills.sqlite3 plus SQLite WAL/SHM sidecars if present into a timestamped backup directory. Write backup first, verify hashes, then import into temporary files or a SQLite transaction. Replace settings atomically only after all selected data validates.
6. Idempotency: write migration.json with import schema, source manifest hash, completed section IDs, and timestamp under %APPDATA%\AimVal. Same hash becomes a no-op unless user explicitly chooses re-import. Reimport merges only explicitly selected sections; do not replace newly edited AimVal settings by default.
7. Partial import: independent sections for settings, UI/skins, favorites, run records, Creator drills/runs/bots, and workshop local state. Validate each section before application and show accepted/rejected counts. Preserve unsupported source payloads inside the verified backup/export, not active AimVal data.
8. Failure recovery: do not mark a section done until its writes and read-back pass. On failure restore files from the pre-import backup and roll back SQLite transaction. Keep migration marker absent or list failed sections so retry is safe.
9. Unknown-format fallback: if no compatible exporter can run, use a one-shot helper built against LevelDB and Chromium's storage encoding, not handwritten SSTable/WAL decoding. The helper should consume a copied, closed profile and write the same export format. Avoid a permanent heavy LevelDB dependency in the game executable.
10. Existing upstream JSON files to consider: studio-drills, studio-runs, studio-bots, enemy-ranks.json, drill-names.json, lobby-hidden.json, shell-settings.json, and workshop-session.json. Inspect schemas before mapping; session credentials or transient workshop state should not be imported without a documented need.

### Mapping and loss

| upstream data | AimVal destination | loss or constraint |
|---|---|---|
| al-sensitivity-v1, import-related display/audio keys | settings.json fields | Display fields without AimVal equivalents are dropped or reported. Avoid importing video settings unless their meaning matches current AimVal fields. |
| al-crosshair-v1 | settings.json crosshair | Map every supported field; preserve unknown fields in JSON if renderer tolerates them. |
| al-keybinds-v1 | settings.json binds | Translate action IDs and key codes. Unrecognized actions or invalid/more-than-two keys are lossy and must be reported. |
| es-mouse-dpi | settings.json dpi | Direct scalar mapping after range validation. |
| aim-ui-lang, aim-agent, es-*-skin, al-audio-settings-v1 | settings.ui.json; master audio may map to settings.json volume | Skin IDs absent from AimVal catalog need a visible fallback and warning; SFX volume differs from master volume. |
| al-workshop-runs-v1 | drills.sqlite3 history | AimVal currently stores best result per rank, so import can lose run chronology and fields not represented by DrillResult. Better add an explicit history importer only if preserving every run is required. |
| upstream Creator studio-drills | %APPDATA%\AimVal\creator | Supported schema can use current Creator importer; unsupported blocks, dispatchers or wave playback remain rejected or lossy per existing importer behavior. |
| upstream studio-runs, studio-bots | Creator run/bot files if equivalent AimVal formats exist | Current support and filename/schema parity needs checking before claiming lossless mapping. |
| local favorites in core game storage | settings.json favorites | Source key/shape is in the bundled app. Validate against AimVal drill IDs and report unknown workshop codes. |
| IndexedDB | No evidenced database; hold in export archive | No upstream DB names or active use found, and local profile directory is absent. Do not invent a mapping. |
| transient/session keys, import undo, diagnostics, view state | Usually no destination | Skip by default; keep only in source backup/export. |

## Implemented deviations (2026-12-03)

The M9.2 implementation differs from the plan above in these ways:

- LevelDB is decoded directly in `game/services/migration.cpp` with a hand-written reader for
  `.log` WriteBatches, `.ldb` tables and raw snappy blocks. The planned upstream-side exporter
  or a separate LevelDB helper was not added. The reader opens files read-only, but Electron
  keeps recent writes in memory, so the preview warns when a process named `openVaim.exe` or
  `AimTrainer.exe` appears to be running. Closing openVaim before import remains a user step.
- There is no first-run detection or prompt. `aimval_data_tool migrate-preview` and
  `migrate-apply` are the only triggers, and the in-game client does not offer the import.
  Whether to prompt on first run stays open for Ryan.
- The source hash lives only in `migration.json`. A rerun with the same hash is a no-op, but
  `--force` and a changed source hash both repeat the whole merge. There is no per-field merge,
  so a later run can replace newer AimVal values. The preview now reports a conflict when the
  existing AimVal sensitivity or DPI differs, but the policy is not chosen: keep AimVal, take
  openVaim, or prompt per field remains Ryan's decision.
- `shell-settings.json` (vsync and shell settings) is reported as unsupported instead of being
  ignored silently. Crosshair, keybinds, Workshop run history and IndexedDB remain unsupported
  for the reasons recorded above.
- Backup folders now validate and restore through the same path as an export. A corrupt live
  `drills.sqlite3` is recorded in the launch backup manifest and skipped rather than stopping
  the backup of settings.

## Tests and evidence

- Add synthetic LevelDB/export fixtures only if a direct LevelDB helper is selected. Prefer hermetic JSON export fixtures for all user-facing import tests, including unknown keys, malformed JSON, invalid numeric ranges, duplicate IDs, and large arrays.
- Test detection with missing profile, profile with only LevelDB, profile with IndexedDB, and a completed migration marker. Acceptance: detection is read-only and no profile files change.
- Test preview with every recognized key and each durable Creator directory; assert exact section counts and lossy warnings.
- Test applying each section independently, then all sections together. Re-run the same source hash and assert no duplicate favorites or history and no settings rewrite.
- Inject failures at backup, settings temp write, SQLite transaction, Creator copy, and final marker. Acceptance: prior AimVal files/database are restored or transaction rolled back; retry succeeds.
- Test an existing AimVal profile with conflicts. Acceptance: preview names conflicts and default import does not silently overwrite changed settings.
- Readback checks: parse resulting JSON, reopen SQLite, open imported Creator drafts with the existing aimval_drills --studio-import path, and verify byte hashes for source backup.
- Research performed read-only on 2026-12-03: profile directory listing, LevelDB directory listing, source searches under upstream app/scripts, and reads of AimVal settings/history/Creator paths. No build, ctest, application launch, or profile value parsing was performed.

## Risks and open questions

- The upstream code has both old/readable modules and bundled minified modules. The literal key inventory above is useful but not guaranteed exhaustive; finish a static key extraction against every shipped renderer bundle at pinned commit f74986c before implementation.
- IndexedDB is listed in upstream backup folders, but neither database names nor stores are declared in searched app code. Confirm whether an optional dependency or remotely loaded module writes it before treating the absence as proof for all versions.
- Is the exporter permitted to be a small upstream-side patch, or must AimVal import directly from the installed profile without launching upstream?
- Does Ryan want all-time run chronology, or is AimVal's best-per-rank record sufficient?
- Are workshop favorites and authentication/session state in remote APIs, localStorage, or IndexedDB in the pinned build? Keep credentials out of the default import until confirmed.
- The current profile has no IndexedDB directory, but a user may have another Electron profile path via AIM_PROFILE or a different installation channel.

## Parity rows to update

- docs/parity/parity.json, row data-migration: keep status todo during research; when implemented, describe the importer's detected sources, supported mappings, backup and idempotency behavior, and unsupported-data report.
- docs/PLAN.md, M9.2: retain unchecked until import fixtures and recovery acceptance pass.
- docs/HANDOFF.md: record the export format version, importable sections, evidence, and any unmapped/lossy values after implementation.
