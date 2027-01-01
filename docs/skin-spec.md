# Community skin pack spec (v1)

openVaim reads community skin folders from `CustomSkins/<skin-id>/`.
The **Skin Workshop** tab lists skins from the GitHub `CustomSkins/` folder and `catalog.json`.
The checks live in `app/custom-skins.js`, `app/skin-files.js`, `app/skin-updates.js`, and
`app/community-skins.js`. If this file and the code disagree, the code wins.

## 1. Rules

- A pack is **data only**. No `.exe`, `.dll`, `.bat`, `.cmd`, `.ps1`, `.js`, `.py` or other programs.
- Only the file paths listed in section 4 are accepted. Any other path rejects the whole skin.
- No links (symlinks). No `..` in paths. No Windows device names (`con`, `nul`, `com1`...).
- Total size per skin: at most 256 MiB. At most 2048 files. Path length: at most 180 characters.
- Folder name = skin ID: `^[a-z0-9][a-z0-9_-]{0,63}$`, no `--`, does not start with `default-`,
  and it must not be an ID already used by a stock weapon skin.
- File and folder names: letters, digits, `_`, `-`, `.`; must start with letter, digit, `_` or `-`.

## 2. `manifest.json` (required, max 256 KiB)

```json
{
  "id": "my-skin-id",
  "version": 1,
  "weapon": "vandal",
  "name": "My Skin Name",
  "minAppVersion": "1.6.0",
  "files": {
    "viewmodel/my-skin-id.pack": { "bytes": 123, "sha256": "..." }
  }
}
```

- `id` must equal the folder name. `version` must be `1`.
- `weapon` must be one of: `vandal`, `phantom`, `operator`, `guardian`, `sheriff`, `ghost`, `melee`.
- `name`: 1 to 80 characters, no `<`, `>`, `&`, `"`, `\` or control characters.
- `minAppVersion` is optional. A skin that needs a newer app is skipped, not shown as broken.
- `files`: optional map of path -> `{ bytes, sha256 }`. Each entry is checked against the real file
  on download and on every scan.
- A skin needs `viewmodel/<id>.pack`. The pack must contain `aim-viewmodel/<id>.json` and
  `aim-viewmodel/<id>.bin`.

## 3. Variants (colorways)

A skin can add colorways under `variants/<key>/`:

- `<key>` follows the ID rules, has no `--`, and is not `standard`.
- `variants/<key>/variant.json` (required for that folder, max 64 KiB):

```json
{ "version": 1, "name": "Blue", "swatch": "#2f7bff" }
```

- `name`: 1 to 48 characters, same character rules as the skin name. `swatch` is optional `#rrggbb`.
- A variant folder may override `viewmodel/override.pack`, `audio/`, `sight/`, `effects/`,
  `ui/thumbnail.png` and add `variants/<key>/variant.json`'s own `files` checksums.
- If one variant is broken, it is skipped with a warning. The base skin still loads.

## 4. Accepted paths and limits

| Path | Format | Limit | Notes |
| --- | --- | --- | --- |
| `manifest.json` | JSON | 256 KiB | required |
| `viewmodel/<id>.pack` | `AIMVALPK` v1 or `AIMVALZ1` | 512 MiB | required, native model pack |
| `variants/<key>/viewmodel/override.pack` | pack | 512 MiB | optional per variant |
| `ui/thumbnail.png` | PNG, sides <= 4096 | 8 MiB | preview in Collection and Skin Workshop |
| `audio/*.wav` | WAV | 64 MiB each | fixed cue names only (section 5) |
| `audio/profile.json` | JSON | 16 KiB | layered audio settings for those cues |
| `sight/sight.json` + `sight/sight.bin` | JSON + bin | 2 MiB + 16 MiB | optional custom sight |
| `sight/{color,normal,orm,scope}.png` | PNG, sides <= 4096 | 16 MiB each | sight textures |
| `vfx.json` | JSON | 4 MiB | names effects; needs `aim-viewmodel/<id>.vfx.json/.vfx.bin` in the pack |
| `effects/controller.json` | JSON | 512 KiB | effect timing, flash, banner |
| `effects/surface.hlsl`, `vertex.hlsl`, `flash.hlsl` | fixed-name shaders | 256 KiB each | ships with the reviewed repo skin only |
| `effects/meshes.json` + `effects/<name>.*` | JSON + `AVFX` v1 bin + hlsl + tint | 16 KiB JSON, 32 MiB bin, 64 MiB total | up to 16 effect meshes |

- Media files are checked by content, not only by name: PNGs must start with the PNG signature and
  report sides <= 4096. Packs must pass the native header check.
- Audio cue names for guns: `fire`, `alternate`, `reload`, `inspect`, `equip`, `intro`, `kill1`..`kill5`,
  `Trn1`..`Trn5`, `Tail1`..`Tail5`, `inspectintro`, `inspectloop`, `inspectend` + `.wav`.
- Audio cue names for melee: `attack1`..`attack7`, `heavy` + `.wav`.

## 5. Packing and checking a skin (`.ovskin`)

`tools/skin-packer/pack.cjs` checks a skin folder with the same validators as the app and writes a
data-only `.ovskin` archive. It needs only Node.js (no packages).

```bash
node tools/skin-packer/pack.cjs CustomSkins/my-skin-id
node tools/skin-packer/pack.cjs --check my-skin-id.ovskin
```

Archive rules:

- It is a standard zip with UTF-8 names and only stored or deflated entries.
- Only paths accepted by section 4 can be inside. Any other file stops the packer.
- `manifest.json` comes first, the rest is sorted by path. The timestamp is fixed (2026-01-01), so the
  same folder always gives the same archive bytes and SHA-256.
- `--check` rejects trailing bytes, name or method changes between the central and local header,
  CRC mismatches, duplicate paths, bad paths, more than 2048 files, more than 256 MiB, a manifest
  that does not match the folder/weapon/name rules, missing `viewmodel/<id>.pack`, a bad thumbnail,
  and any `files` size or SHA-256 mismatch.

## 6. Downloads and updates

- The installed app syncs `CustomSkins/<id>/` from the pinned GitHub snapshot at startup. It never
  replaces or deletes folders that it did not install.
- A source checkout (`Start openVaim.bat`) skips the startup sync. Collection and Skin Workshop can
  download one offered skin at a time.
- Each download is staged, checked (file list, sizes, checksums, manifests, full scan), and moved into
  `CustomSkins/`. A `.openvaim-managed.json` receipt records ownership, so Delete in Collection removes
  only skins the app installed.
- Local `.ovskin` files and catalog downloads use the same strict importer. A `.openvaim-local.json`
  marker protects them from GitHub sync and updates.
- Skin Workshop lists GitHub `CustomSkins/` skins (cached 5 minutes) and the remote `catalog.json`.
  It shows name, weapon, size, variants, author, preview, and installed state. All creator text is
  shown as plain text, never HTML.
