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

## Installation behavior

The standalone NSIS installer is assisted and offers a destination folder. In-app updates show the current installation folder first and let the player choose another existing application folder or an empty folder. Unrelated nonempty folders and drive roots are rejected.

The download runs in the main process, is cancellable, has a ten-minute deadline and a bounded size, and is verified against the release's size and SHA-256 before execution. Chromium storage is flushed before handing off. NSIS receives `/S --updated --force-run /D=<selected folder>` with `/D` last and unquoted, as required by NSIS. No shell is used. The installer replaces the app, retains its AppData and relaunches it. Windows security/UAC prompts, if applicable, remain controlled by Windows. A successful installer handoff closes the app; later installer failures are handled by NSIS.

Installer downloads are kept in the profile's `update-downloads` folder. Failed and cancelled downloads are removed immediately; successful handoff folders older than a day are cleaned at a later app launch, so cleanup cannot interfere with the running installer.

## Uninstallation behavior

The custom uninstall page defaults to keeping settings and training data for a future reinstall. Choosing deletion removes the current user's `%APPDATA%\AimTrainer`, the legacy `%APPDATA%\aim-trainer` profile and `%APPDATA%\AimTrainer-Backups`. Exported backups elsewhere and VALORANT files are untouched. Silent upgrades skip this page and never run the custom deletion branch. Keep `deleteAppDataOnUninstall: false` so routine silent upgrades retain data.

## Checks

Run `npm test` from `app/` on Windows with Node.js 24 and the Electron runtime installed
(`node node_modules/electron/install.js` after `npm ci`). The suite checks scenarios and exercises
installer handoff and quick-update recovery using temporary installations. Run the normal Windows
NSIS build to compile the custom installer and uninstaller pages.
