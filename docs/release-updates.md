# Desktop releases, installation and removal

Installed Windows and Linux builds check `unkwsr/open-aim`'s latest published GitHub release ten seconds after launch, then every six hours while open. They never treat a commit or a merge into `main` as an update. Offline and rate-limit failures do not interrupt training. The notification appears in the lobby and does not take keyboard focus.

Players can update now, skip that version, or snooze automatic checks for seven days. These choices survive restarts. **Check for updates** in settings bypasses both preferences. Portable and source builds can check manually and open the official releases page; automatic installation is supported by installed Windows and Linux builds.

## Publishing a compatible release

1. Bump `app/package.json` and its lockfile to the new `major.minor.patch` version before building. The release tag must match that version, optionally prefixed with `v`.
2. Run the normal Windows build and publish a non-draft, non-prerelease GitHub release with `openVaim-Setup.exe` attached. The portable `openVaim.exe` can be attached too. Publishing starts `.github/workflows/linux-release.yml`, which builds and attaches `openVaim-<version>.AppImage` and `openVaim-<version>.deb`.
3. GitHub's release asset API must report its SHA-256 `digest`. The app requires this digest, the exact installer name and an official repository download URL. Missing or incomplete assets produce a recoverable error instead of executing an unverified download. No update server, token or `latest.yml` is needed.

To build in CI, run **Actions → Windows installer → Run workflow** on the release branch.
The workflow builds the x64 NSIS installer and attaches it to a draft using the app version.
The workflow summary links to the draft for review and manual publication.

Users on versions predating this feature must install a release containing it manually once.

For quick updates, generate the manifest and packs with `scripts/build-update-pack.mjs` and upload
them alongside `openVaim-Setup.exe`. Format 2 sends older updaters through the full installer once
so they receive the recovery code. Before switching `app.asar`, the helper records the transaction
on disk. If it is interrupted, the next launch restores the previous resources or keeps the new
release when the archive switch already completed.

## Installation behavior

The standalone NSIS installer is assisted and offers a destination folder. In-app updates show the current installation folder first and let the player choose another existing application folder or an empty folder. Unrelated nonempty folders and drive roots are rejected.

The download runs in the main process, is cancellable, has a ten-minute deadline and a bounded size, and is verified against the release's size and SHA-256 before execution. Chromium storage is flushed before handing off. NSIS receives `/S --updated --force-run /D=<selected folder>` with `/D` last and unquoted, as required by NSIS. No shell is used. The installer replaces the app, retains its AppData and relaunches it. Windows security/UAC prompts, if applicable, remain controlled by Windows. A successful installer handoff closes the app; later installer failures are handled by NSIS.

Linux AppImage updates replace the current AppImage in place after verification, then relaunch it. Debian package updates run `dpkg -i` through `pkexec`, so the desktop authentication prompt can request administrator access. Both formats keep the user's data in the Linux profile. The README install script installs the AppImage under `~/.local/opt/openvaim` and adds its desktop entry.

Installer downloads are kept in the profile's `update-downloads` folder. Failed and cancelled downloads are removed immediately; successful handoff folders older than a day are cleaned at a later app launch, so cleanup cannot interfere with the running installer.

## Uninstallation behavior

The custom uninstall page defaults to keeping settings and training data for a future reinstall. Choosing deletion removes the current user's `%APPDATA%\AimTrainer`, the legacy `%APPDATA%\aim-trainer` profile and `%APPDATA%\AimTrainer-Backups`. Exported backups elsewhere and VALORANT files are untouched. Silent upgrades skip this page and never run the custom deletion branch. Keep `deleteAppDataOnUninstall: false` so routine silent upgrades retain data.

## Checks

Run `npm test` from `app/` on Windows with Node.js 24 and the Electron runtime installed
(`node node_modules/electron/install.js` after `npm ci`). The suite checks scenarios and exercises
installer handoff and quick-update recovery using temporary installations. Run the normal Windows
NSIS build to compile the custom installer and uninstaller pages.
