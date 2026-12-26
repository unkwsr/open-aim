# Desktop releases, installation and removal

The installed Windows app checks `unkwsr/open-aim`'s latest published GitHub release ten seconds after launch, then every six hours while open. It never treats a commit or a merge into `main` as an update. Offline and rate-limit failures do not interrupt training. The notification appears in the lobby and does not take keyboard focus.

Players can update now, skip that version, or snooze automatic checks for seven days. These choices survive restarts. **Check for updates** in settings bypasses both preferences. Portable and source builds can check manually and open the official releases page; automatic replacement is limited to the installed Windows build.

## Publishing a compatible release

1. Bump `app/package.json` and its lockfile to the new `major.minor.patch` version before building. The release tag must match that version, optionally prefixed with `v`.
2. Run the normal Windows build and publish a non-draft, non-prerelease GitHub release with `openVaim-Setup.exe` attached. The portable `openVaim.exe` can be attached too.
3. GitHub's release asset API must report its SHA-256 `digest`. The app requires this digest, the exact installer name and an official repository download URL. Missing or incomplete assets produce a recoverable error instead of executing an unverified download. No update server, token or `latest.yml` is needed.

### Signed builds

SignPath only signs files that GitHub built from this repository, so a signed release must come from the
**Windows installer** workflow, not from a PC. It builds the engine and the app, has SignPath sign
`openVaim.exe`, `aimval-engine.exe` and `openVaim-Setup.exe`, and makes the quick-update files from the signed ones.

Run **Actions → Windows installer → Run workflow** on the release branch:

| Signing | Draft | Result |
| --- | --- | --- |
| `test-signing` | off | Signed with a test certificate. Only for checking the workflow; Windows does not trust it |
| `release-signing` | on | Draft release with trusted signatures. Approve **two** requests in SignPath (app files, then setup), each within two hours |
| `none` | off or on | Unsigned build |

Each run also keeps its files for seven days under **Artifacts**. Review the draft, then publish it by hand.

Once in SignPath (project `open-aim`): add the two artifact configurations from [.signpath](../.signpath/README.md).

**When game files changed.** GitHub does not have the engine packs (`native/assets-local`, about 16 GB), so the
workflow reuses the ones already published. It cannot notice changed engine packs by itself. If engine packs, or
files in `app/site/aim-maps` or `app/site/aim-viewmodel`, changed since the last release, do this first on the PC that has them:

1. `node scripts/build-update-pack.mjs --content-only --version X.Y.Z --out <folder>`
2. Make a draft release with tag `vX.Y.Z` and upload everything in that folder (`openVaim-content.json` and any packs).
3. Run the workflow. It adds its files to that draft.

Not signed: the uninstaller inside the setup, and the DLLs that come with Electron.

Users on versions predating this feature must install a release containing it manually once.

For quick updates, generate the manifest and packs with `scripts/build-update-pack.mjs` and upload
them alongside `openVaim-Setup.exe`. Format 2 sends older updaters through the full installer once
so they receive the recovery code. Before switching `app.asar`, the helper records the transaction
on disk. If it is interrupted, the next launch restores the previous resources or keeps the new
release when the archive switch already completed.

## Skins and maps on demand

The setup leaves out the big game files. The first start downloads the core only; skins and VALORANT maps wait until the
player picks them.

- `scripts/content-groups.mjs` gives each file its groups: `map:<id>` or `skin:<family>` (all colors and levels). A file
  that several skins use is in all of their groups. A file it does not recognise stays core, so nothing goes missing.
- The groups are in `content-list.json` and in `openVaim-manifest.json`. The packs keep their format.
- `app/content-store.js` downloads one group at a time in the background, only missing files, checked by SHA-256. During a
  round it uses 2 connections instead of 8. Updates only bring changed files for groups the player has.
- Players who already have all files keep them. A build with a `resources/local-build` file, or without a content list,
  has nothing optional and nothing can be deleted from it.
- Of `native/assets-local`, two things are listed and packed: what `scripts/content-published.json` names, and the files of
  the skins in `native/data/skins/collection.json` (packs, level looks, sounds, scope pictures) with what they share. A folder
  with a `skins.json` was filled by an import on that PC: from there only the published names count. The build prints what it left out.
- To add a skin: put its files in `native/assets-local`, its small pictures in `app/site/aim-ui/collection`, and a row in
  `collection.json` and `registry.json`. It becomes a download of its own with the next build. A listed skin without files is not shown.
- `scripts/compress-packs.mjs` makes smaller, lossless copies of the engine packs and pictures in a folder of their own. Run
  it before a release and set `AIMVAL_SMALL_ROOT` to that folder for the build and for `build-update-pack.mjs`. The copies
  need an engine with small-packs-v1, so ship both in the same release.
- Players who update keep the files they have. The manifest still lists the original of a file as the last release had it,
  with the smaller copy next to it (`small`), so older versions see no change and new downloads get the small one.
- The full setup used to delete the maps and skins with the old version. It now moves them aside and back
  (`keep-content-v1` in `app/build/installer.nsh`).
- Another host: set `openVaimContentSource` in `app/package.json` to an https address with the release layout
  (`<source>/v1.6.2/openVaim-manifest.json`, `<source>/v1.6.2/openVaim-pack-1.bin`) that answers range requests.
- Test with made-up files: `node --test scripts/test-content-store.cjs`. To see the screens, run from source with
  `AIM_CONTENT_TEST=<folder with content-list.json>` and `OPENVAIM_UPDATE_TEST_SERVER=http://127.0.0.1:<port>`.

## What is downloaded when

| Section | Size | When | Files |
| --- | --- | --- | --- |
| Core | about 1.1 GB plus the setup | First start | Everything without a group in `content-list.json` |
| A skin | about 11.6 GB for all | Download in Collection | Group `skin:<family>` |
| A map | about 4.3 GB for all | A drill, a playlist or a replay on that map | Group `map:<id>` |
| Replays | 17 MB, and 58 MB with the first replay | Download on the Replays screen, or the first import | `openVaim-coach.bin`, then the parser pack |
| AI coach | The same 17 MB, once for both | The switch in Settings > General | `openVaim-coach.bin` |
| Creator | 1.5 MB | Comes with the app | `app/studio` |

The Creator is not a download: it is 1.5 MB of its own. The rest of `app/studio` (three.js, the rank icons, the card pictures)
is used by the lobby and the game too.

## AI coach

The AI coach is not in the setup. A player who switches it on in Settings > General downloads `openVaim-coach.bin` (about
17 MB) once; it is unpacked to `%APPDATA%\VaimCoach\app`.
The Replays screen uses the same file as its replay reader and has its own switch, so replays work while the AI coach is off.

- `npm run build` makes the file from `coach/`: `app/build/coach-package/openVaim-coach.bin`. Its size and SHA-256 go into
  the app (`coach-package.json`), so upload **the file of that same build** to the `vX.Y.Z` release, in every release. The
  Windows installer workflow does this. When the coach did not change, players download nothing again.
- It comes from the same place as skins and maps: this version's release, or `openVaimContentSource`. The address must be
  readable without signing in, so releases of a private repository do not work.
- Until the file is there, the switch says that the AI coach isn't online yet and stays off.
- On a PC that made the build, the game takes the file from `app/build/coach-package` and downloads nothing.
- A build without `app/build/coach-package` has no AI coach and shows no trace of it.

## Installation behavior

The standalone NSIS installer is assisted and offers a destination folder. In-app updates show the current installation folder first and let the player choose another existing application folder or an empty folder. Unrelated nonempty folders and drive roots are rejected.

The download runs in the main process, is cancellable, has a ten-minute deadline and a bounded size, and is verified against the release's size and SHA-256 before execution. Chromium storage is flushed before handing off. NSIS receives `/S --updated --force-run /D=<selected folder>` with `/D` last and unquoted, as required by NSIS. No shell is used. The installer replaces the app, retains its AppData and relaunches it. Windows security/UAC prompts, if applicable, remain controlled by Windows. A successful installer handoff closes the app; later installer failures are handled by NSIS.

Installer downloads are kept in the profile's `update-downloads` folder. Failed and cancelled downloads are removed immediately; successful handoff folders older than a day are cleaned at a later app launch, so cleanup cannot interfere with the running installer.

## Uninstallation behavior

The custom uninstall page defaults to keeping settings and training data for a future reinstall. Choosing deletion removes the current user's `%APPDATA%\AimTrainer`, the legacy `%APPDATA%\aim-trainer` profile and `%APPDATA%\AimTrainer-Backups`. It also removes the downloaded AI coach (`%APPDATA%\VaimCoach\app`), not its replays and statistics. Exported backups elsewhere and VALORANT files are untouched. Silent upgrades skip this page and never run the custom deletion branch. Keep `deleteAppDataOnUninstall: false` so routine silent upgrades retain data.

## Checks

Run `npm test` from `app/` on Windows with Node.js 24 and the Electron runtime installed
(`node node_modules/electron/install.js` after `npm ci`). The suite checks scenarios and exercises
installer handoff and quick-update recovery using temporary installations. Run the normal Windows
NSIS build to compile the custom installer and uninstaller pages.
