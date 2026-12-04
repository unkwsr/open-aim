# Distribution

Ryan's requirement (2026-12-02): ship AimVal like a published game. A small setup exe runs once, installs to the user's PC and downloads what it needs during setup. A launcher has a Live and Dev channel combo box and keeps the chosen channel updated without reinstalling.

## Pieces

| Piece | What it is | Size target |
|---|---|---|
| `AimValSetup.exe` | Native C++ bootstrapper (Win32, WinHTTP, static CRT, no .NET or VC++ redist needed). Runs once | under 2 MB |
| `AimValLauncher.exe` | Native launcher window: channel combo box (Live, Dev), version, patch notes, Play, Repair. Updates the game and itself | under 3 MB |
| Game build | `aimval.exe`, `aimval_import.exe`, DLLs, `data/` for one version | measure at M6a |
| Content | Upstream map, agent, skin and sound files at the pinned upstream commit, imported into packs on the user's PC | about 1.1 GB download at 1.4.3 |

Both small exes share one library (`apps/installer_common`: HTTP download with resume, SHA-256, manifest parsing, Ed25519 signature check with Monocypher, atomic file swap).

## Install flow (`AimValSetup.exe`)

1. One window: install folder (default `%LOCALAPPDATA%\Programs\AimVal`, per user, no admin prompt), channel combo box (Live default, Dev), access key field while AimVal is friends only, desktop shortcut checkbox, Install.
2. Fetch and verify `channels.json` and the chosen channel's `manifest.json` (signature checked before anything else is read).
3. Download the launcher and the game build files listed in the manifest, verifying each SHA-256.
4. Download upstream content: for each file in the manifest's content list, fetch `https://raw.githubusercontent.com/unkwsr/open-aim/<commit>/<path>` and verify its Git blob hash (SHA-1 of `blob <size>\0<bytes>`, the same hash `git ls-tree` reports). Resume partial files. AimVal's servers never host Riot-derived files this way.
5. Run `aimval_import --all` with a progress bar to build packs.
6. Create Start menu and optional desktop shortcuts to the launcher, register the uninstaller under `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\AimVal`, and register the `aimval://` URL protocol under `HKCU\Software\Classes` so a Duels invite link like `aimval://join/K7QX2M` opens the launcher and joins the room.
7. Start the launcher.

## Install layout

```
%LOCALAPPDATA%\Programs\AimVal\
  AimValLauncher.exe
  launcher.json            channel, access key, last manifest versions
  versions\<version>\      one folder per installed game version (current plus one previous for rollback)
  current.json             which version Play starts
  content\packs\           imported packs, shared across versions, keyed by hash
  content\upstream\        downloaded upstream files at the pinned commit
  logs\
%APPDATA%\AimVal\          player data (settings, history, replays): never touched by updates or uninstall
```

## Update flow (`AimValLauncher.exe`)

- On start and when the channel combo box changes: fetch `channels.json` and the channel manifest, verify the signature, compare with the installed version.
- Download only files whose hash changed into `versions\<new>\` (unchanged files are copied from the current version), verify everything, then switch `current.json` in one atomic rename. Keep the previous version for rollback; delete older ones.
- Content: if the manifest pins a new upstream commit, download only changed upstream files (Git blob hashes differ) and re-run the importer for what changed.
- Launcher self-update: download the new launcher next to itself, rename the running exe to `.old` (allowed on Windows), move the new one in place, restart, delete `.old` on the next start.
- Switching Live to Dev or back is the same flow; both channels can stay installed side by side so switching back is instant.

## Local skin packs

AimVal's servers never host Riot-derived files, and `tools/release/publish.mjs` only packages upstream `docs/parity/inventory.json` viewmodels. Registry skins listed in `data/skins/registry.json` (such as Prelude to Chaos Vandal) are built locally on the player's machine from the player's own VALORANT install:

1. `aimval_import --skins` (and `aimval_import --all`) reads `data/skins/registry.json` via `plan_registry_skins` and checks which variant packs exist under `AIMVAL_PACK_ROOT/viewmodels/<id>.pack`. Invalid registry entries are logged and skipped, so a bad registry file never stops `--all`.
2. The player-side extractor is not ready to ship. It is `tools/skins/extract/Extract.csproj`, a headless CUE4Parse program that still needs a local CUE4Parse checkout and the .NET 10 SDK. It reads the local VALORANT paks and stages the extracted viewmodel, VFX, UI, and audio inputs into the local assets layer (`AIMVAL_ASSETS`). `Extract.exe --dry-run` resolves the four inputs below and prints only their sources and versions.
   - Inputs (Ryan, 2026-12-04): FModel is optional, not required. Each input falls back in this order:
     - Game directory: `AIMVAL_VALORANT_DIR`, then FModel's `AppSettings.json`, then the Riot Client records (`C:\ProgramData\Riot Games\RiotClientInstalls.json` and `Metadata\valorant.live\*.yaml`, field `product_install_full_path`). The Riot records are read only and never written.
     - UE version: FModel's `UeVersion` for VALORANT, else the built-in `GAME_Valorant` value 84082691 (what FModel stores today).
     - AES key: `AIMVAL_AES_KEY`, then `https://uedb.dev/svc/api/v1/valorant/aes` (fields `version`, `mainKey`, `updated`, `dynamicKeys`), then the last-good response cached at `assets-local\valorant-cache\aes.json`, then FModel's `mainKey`. The key is never printed or logged, only the source and version string.
     - Mappings: `AIMVAL_USMAP`, then `https://uedb.dev/svc/api/v1/valorant/mappings` (fields `version`, `updated`, `mappings.ZStandard`, `mappings.Brotli`). The ZStandard `.usmap` is cached by version under `assets-local\valorant-cache\` and skipped when that version is already present. If the request fails, the newest cached `.usmap` is used, then FModel's mappings folder.
     - Requests time out after 15 seconds. When every source fails, the error names each one and the setting or folder that would fix it.
   - The endpoints are what FModel itself uses for VALORANT mappings. Checked 2026-12-04: version `VALORANT_13.09`, updated 2026-10-27, and `mainKey` matched the key in local FModel settings and the static key on `disturbo.me/versions`. The key has not changed across patches so far, so the cached last-good key covers an endpoint outage.
3. Under V1 coexistence, extraction and `aimval_import --skins --defer-for-valorant` run only while `VALORANT-Win64-Shipping.exe` is closed (deferring with exit code `3` if the game starts mid-run), open paks read-only with `FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE`, and never write to any Riot or VALORANT path.
4. `aimval_import` packs each available variant into `viewmodels/<id>.pack`. Audio is separate: `import_audio` copies the whole audio bank, including every referenced `media/` file and the `aim-audio` manifests, into `audio/`, not only the clips a variant uses. Variants whose local sources are not present are reported ready when their pack already exists and skipped otherwise, without failing the rest of the content import.
5. `CollectionCatalog::load` checks for `viewmodels/<id>.pack` via `av::pack_root`. Each registry skin variant appears in the Collection once its local pack exists, and stays hidden until then.

### Installer states

| State | What Play does |
|---|---|
| Idle | Starts the installed build. With the Dev Play check enabled, one click checks first and queues launch. |
| Checking | A direct click starts the installed build while signed manifests are fetched. |
| Downloading | A direct click starts the installed build while files are verified or downloaded. |
| Waiting for VALORANT | A direct click starts the installed build. Updates resume when VALORANT closes. Update now skips this wait for the rest of this attempt, including any later downloads and import. |
| Importing | Play stays available for new content. If the importer writes content used by an installed build, Play waits and the launcher explains why. If AimVal already runs, the update waits for it to close before writing. |
| Installing | Play starts the current build. The launcher switches versions only after verifying the build and preparing the content. |
| Done | Play starts the updated build. Any queued automatic launch runs after the update, including after a launcher restart. |
| Failed | Play uses the previous installed build. The launcher shows the error. |

Play requires an installed build. Automatic Play and join requests queued during an update wait until the worker finishes. Closing the window cancels the attempt at the next download or wait checkpoint, or after the current importer exits. A cancelled attempt, a 30 second headless wait or an import error preserves verified staged build files, partial downloads and completed content. On relaunch the installer checks the signed manifest again, verifies staged files and resumes work. Update now applies only to the current attempt.

## Server layout (Ryan's VPS, served by the existing site)

```
https://bambooz.dev/aimval/
  channels.json                  { "live": "0.3.0", "dev": "0.4.0-dev.17" } (signed)
  live/manifest.json             version, launcher, files[{ path, size, sha256 }], content{ upstreamCommit, files[{ path, size, gitBlob }] }, notes (signed)
  dev/manifest.json
  blobs/<sha256>                 content-addressed build files, immutable, cache forever
  setup/AimValSetup.exe
```

- Manifests are signed with an Ed25519 key that lives only on Ryan's PC; the public key is compiled into setup and launcher, so a compromised server cannot push code.
- Friends-only gate: the access key from setup is sent as a header; the server checks it against a key list before serving manifests and blobs. Going public later means dropping the check.
- Upload order: blobs first, manifest last, so a client never sees a manifest whose files are missing.

## Publishing

`tools/release/publish.ps1 -Channel dev` and `-Promote <version>` (dev to live), modeled on Bambooz Utility's `_Publish Release.ps1`:

1. Refuse a dirty tree. Run `node tools/game-guard.mjs` first.
2. Build the `release` preset, run the tests.
3. Collect build files, hash them, write the manifest with the pinned upstream commit and the content list from `docs/parity/inventory.json`, sign it.
4. Upload new blobs, then the manifest, with the existing `BAMBOOZ_DEPLOY_HOST`, `BAMBOOZ_DEPLOY_USER`, `BAMBOOZ_DEPLOY_KEY` user environment variables.
5. Read the live manifest back and check every hash.
6. Patch notes come from a "Next release" section in `PATCH_NOTES.md`, as in Bambooz Utility.

The Windows signing PC can run `tools/release/sync-dev.ps1` periodically. It builds
and tests the current GitHub `main` and publishes game updates through the signed
Dev feed. Players can check for updates on Play. Automatic game updates reuse
the installed launcher and the existing public setup.

## Acceptance

- `AimValSetup.exe` is under 2 MB and installs on a clean Windows user (Windows Sandbox) with no admin prompt and no prerequisites.
- Publishing a new Dev build makes an installed launcher on the Dev channel update in place and launch the new version, with no reinstall.
- Switching the combo box to Live installs or switches to the Live version; switching back is instant.
- Pulling the network cable mid-update leaves a working install; the next start resumes.
- A manifest edited on the server without re-signing is rejected.
- `aimval://join/<code>` from a browser opens the launcher and joins the room (after F1).

## Known costs

- Unsigned exes trigger SmartScreen and some antivirus heuristics, which download-and-run bootstrappers are prone to. A code signing certificate removes most of this; Bambooz Utility also ships unsigned today.
- Content depends on upstream's public GitHub repo staying up at the pinned commit. If it disappears, installs fail until Ryan decides whether to host a friends-only mirror.
