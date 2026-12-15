# Releasing a new version

Windows releases ship the installer (`AimTrainer-Setup.exe`) and portable app
(`AimTrainer.exe`). Releases are built on the maintainer's PC, because the Windows build needs
the game files in `base/` and `app/site/`.

## Linux packages

When a GitHub release is published, `.github/workflows/linux-release.yml` builds an AppImage and
a Debian package on Ubuntu and attaches both to that release. The build needs the checked-out
`base/` and `app/site/` directories and the release tag must match `app/package.json`'s version.
The Linux installer and in-app updater require the AppImage named
`openVaim-<version>.AppImage` and the Debian package named `openVaim-<version>.deb`, with
GitHub's SHA-256 asset digest present. If the build or upload fails, publish the missing assets
before directing Linux users to that release.

## Steps

1. **Update the changelog.** In `CHANGELOG.md`, add a section at the top:

   ```markdown
   ## [1.1.0] - 2026-11-02

   ### Added
   - 6 jiggle-peek drills on Bind (#41, thanks @tapfrag)

   ### Fixed
   - FPS meter 1% low no longer resets when the menu opens (#38)
   ```

2. **Bump the version** in `app/package.json` (`"version": "1.1.0"`).
3. **Build:**

   ```bash
   cd app
   npm run build
   ```

4. **Test the installer** from `app/dist/` on your PC: install, start, play one round,
   and check that your history is still there.
5. **Commit and tag:**

   ```bash
   git commit -am "chore: release 1.1.0"
   git tag v1.1.0
   git push --follow-tags
   ```

6. **Publish on GitHub:** Releases → Draft a new release → choose tag `v1.1.0`.
   Paste the changelog section as the notes, and attach `AimTrainer-Setup.exe` and
   `AimTrainer.exe` from `app/dist/`.

The **Download** links in the README always point to the newest release, so they update
on their own.

## Version numbers

`MAJOR.MINOR.PATCH`:
- **PATCH** (1.0.**1**): bug fixes only.
- **MINOR** (1.**1**.0): new drills, tools or features.
- **MAJOR** (**2**.0.0): something that changes how players' saved data works.
