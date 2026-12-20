# Optional skin downloads and updates

Players use a single `CustomSkins` folder. The desktop app checks the public GitHub repository configured for that build at startup. A merged skin PR becomes available on the next successful check. GitHub may briefly cache the previous revision.

| Environment | Folder | Behavior |
| --- | --- | --- |
| Installed app | `%APPDATA%\AimTrainer\CustomSkins` | Auto-update downloaded skins and offer new ones in Collection |
| Source checkout | `CustomSkins` in the repo root | Scan local files directly, never sync over authoring work |

## Player controls

Open **Collection** in the desktop lobby and choose a weapon. The store reads the available skin names and sizes from the pinned GitHub snapshot. It fetches preview images when their tiles are visible. Selecting a tile previews the skin. **Download** installs the complete folder, including all variants, with progress and a **Cancel** button. Select a variant and use **Equip** after the download finishes.

**Delete skin** asks for confirmation and removes the downloaded family from this PC. Deleting an equipped variant switches that weapon to its default. The skin stays available to download again while it is listed. Startup never reinstalls deleted skins. Installed skins work offline, including deletion. Use **Retry** after reconnecting.

Built-in and manually installed skins have no delete button. Local edits also block replacement or deletion. The pause menu remains limited to installed skins. Changes refresh the lobby and the next native round uses the updated catalog. A previously warmed engine may need to start again.

## Submitting a skin

1. Put the complete skin in `CustomSkins/<id>/`. Keep the folder ID, manifest ID and base pack ID identical. The loader expects `manifest.json` and `viewmodel/<id>.pack`. Optional audio, UI, sights, effects and variants belong in the same skin folder. Variants use `variants/<key>/variant.json` and may override individual files.
2. Rebuild changed files and their manifest checksums. Use the optional `minAppVersion` field in the base manifest for content that requires a newer app. The preflight below reads local files and reports problems. Run it from the checkout root.
3. Stage the exact folder you intend to share, inspect the staged files and open a PR. The examples use a placeholder ID.

```powershell
node scripts/check-skins.cjs example-vandal
git add -- CustomSkins/example-vandal
git diff --cached --stat
```

Run `node scripts/check-skins.cjs` without an ID to validate the entire local collection. Git preserves byte-for-byte contents under `CustomSkins` to keep shader and JSON hashes intact. Keep editor output and unrelated content outside the folder. Use ordinary Git files. Git LFS pointers, shortcuts, links and archives cannot substitute for the actual contents.

## Maintainer workflow

Review the author, distribution permissions, assets and shader code before merging to `main`. Only include folders meant for all players. Anyone able to write to that branch can distribute skin files. Restrict write access accordingly. The app relies on GitHub repository control and HTTPS. It checks Git blob IDs, declared SHA-256 hashes and loader compatibility. It does not authenticate individual PR authors or use a separate signing key.

The first application release needs the updated Electron code and rebuilt native engine. After that, compatible skin updates need only a merge. There is no skin archive, generated catalog, release upload or additional Actions job. The normal application updater keeps its own release process.

Set the build's `openVaimReleaseRepository` metadata to the intended public `owner/repository`. The fallback is `unkwsr/open-aim`. For a fork test use the fork metadata when building. Installed clients use `main`. No Git installation or player GitHub credentials are required.

## Startup behavior

- Read the latest commit touching `CustomSkins`. Pin the directory listing and all raw files to that commit. A first launch before any skin PR can have an empty catalog.
- Leave new skins available until a player downloads them. Only update installed folders with a matching ownership receipt. Skip unchanged managed folders. For changed folders reuse unchanged files and download the remaining files individually. A changed pack downloads as one complete file.
- Verify a staged copy before switching directories. On failure keep the previous copy. Interrupted swaps recover on startup. A removed file disappears on the next successful revision of a managed skin. Removing a whole skin from the repository leaves installed copies in place.
- Skip existing manual folders on ID conflicts. A managed skin changed by the player is preserved at update time. Loading a manual skin still requires a valid local manifest.
- Users can select **Skip for now**. Offline startup, GitHub rate limits and network failures leave local skins available. The next launch retries. Look beside the skin folder for `skin-update-report.json` and `skin-loader-report.json`.
- The update report includes the repository, commit, downloaded file count, reused file count and transferred asset bytes. It excludes API metadata. Leave the local `.skin-updates` state and `.openvaim-managed.json` receipts out of Git.
- Maximum supported skin size is 256 MiB including its index, with up to 2,048 files. The Collection limit is 256 entries including variants. Updates use a two-minute startup budget. Additional skins can finish on subsequent launches.

## Regression tests

```powershell
node --test scripts/test-custom-skins.cjs scripts/test-skin-updates.cjs
```

Tests simulate GitHub with temporary profiles. For a live test, use an isolated player profile and a branch containing synthetic assets. Verify no automatic installs, a manual download, an unchanged launch and a revision changing only one variant file. Check the report and confirm the player receives only that file. Confirm deletion survives a restart. Test a real skin locally before shipping.
