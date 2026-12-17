# VALORANT asset index

A SQLite index of the game files so a script or agent can go from a skin's display name to every
file it needs without guessing codenames or reading raw FModel JSON. "Kuronami Vandal" resolves to
codename `Ninja`, folder `/Game/Equippables/Guns/Rifles/AK/Ninja`, its 4 levels, 4 chromas with
material and effect overrides, and the 1,557 packages it reaches (70 FXC blueprints, 149 particle
systems, 185 meshes, montages, Wwise events, shared `SpecialMaterials/Ninja` and `Tiger` textures,
the `RedDot/Ninja` reticle, the finisher).

Everything is derived from the paks by `tools/skins/extract` (CUE4Parse) and lives in the
git-ignored `assets-local/index/`. Nothing is hand written, so a new patch only needs a refresh.

## Refresh after a patch

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools/asset_index/refresh.ps1
```

Builds the extractor, runs `Extract.exe index` at below normal priority (about 70 seconds for all
1,443 skins on 13.09), then `assetdb.py build`. `-Skins <regex>` limits the walk to codenames or
display names matching the regex. VALORANT must be closed.

## Query

```powershell
python tools/asset_index/assetdb.py find kuronami vandal          # display, codename, weapon, folder
python tools/asset_index/assetdb.py skin kuronami vandal          # levels, chromas, overrides, FXC, particles, meshes, montages, sounds
python tools/asset_index/assetdb.py assets kuronami vandal --kind particle --own
python tools/asset_index/assetdb.py deps <package> --depth 2      # what it references
python tools/asset_index/assetdb.py rdeps <package>               # what references it
python tools/asset_index/assetdb.py search "RedDot/Ninja"         # regex over all 293k package names
python tools/asset_index/assetdb.py plan kuronami vandal --out plan.txt
build/tmp/skin-extract/bin/Release/net10.0/Extract.exe export "@plan.txt" <dir> gltf
```

Export notes for a plan (checked 2026-12-04 with Prelude to Chaos):

- Pass Windows paths (`C:/...`) to `Extract.exe`. A Git Bash `/c/...` path is written under `C:\c\`.
- `CUE4Parse-Natives.dll` must sit next to `Extract.exe` or every animation fails with
  "Unable to load DLL". FModel unpacks one under `%TEMP%\.net\FModel\<id>\`.
- Keep the work folder name short (`_work/dsauto`): deep Wwise paths pass 260 characters and
  `vgmstream-cli` then reports the file as missing.
- For sounds, match whole event names (`/(Play_A|Play_B)\.uasset$`). An empty pattern matches every
  sound in the game.

`--json` gives machine output. Kinds: `fxc`, `particle`, `mesh`, `skeleton`, `anim`, `material`,
`texture`, `curve`, `sound`, `blueprint`, `other`. In Git Bash, set `MSYS_NO_PATHCONV=1` before passing
`/Game/...` arguments; the tools also undo the `C:/Program Files/Git/Game/...` rewrite.

## Effect facts

```powershell
python tools/asset_index/fxsummary.py <package> [<package> ...]
```

Exports the packages with `Extract.exe json` (cached in `assets-local/index/json/<version>/`) and
prints only non-default properties, with Blueprint struct keys stripped of their GUID suffixes:

- FXC blueprints: each `Weapon Particle Info` entry with particle system, `VFXAttachPoint` bone,
  spawn location and rotation offsets and the `HideOn*` flags; the montages the FXC plays (1P,
  1P cosmetic gun, character); timeline tracks and their float curves as `[time, value]` keys.
- Skin blueprints (`*_Lv*_Skin`): cosmetic skeletal mesh, magazine, material overrides,
  `EffectContainerOverrides` (base FXC to skin FXC per action), `VFX Meshes` with socket and offset.
- Montages: notifies sorted by time with notify class and the notify object's own properties
  (Wwise event, socket, particle template), plus the slot segments and base sequences.
- Particle systems: one tree per system, LOD 0 only, every module inlined. Baked distributions
  become a constant or `{samples, timeScale, timeBias}`.
- Material instances: the `tools/fmodel_inspect.py` summary (parent, scalars, vectors, textures).

Units stay Unreal's (cm, rotators in degrees, Cascade `MeshRotation` in turns). Convert with the rules
in `.agents/skills/valorant-ue-vfx/SKILL.md`.

## Agents (MCP)

`tools/asset_index/mcp_server.py` serves the same queries over MCP stdio with no dependencies:
`find_skin`, `skin_card`, `skin_assets`, `package_deps`, `package_rdeps`, `search_packages`,
`export_plan`, `fx_summary`. `.mcp.json` registers it for Claude Code; for another client use
command `python`, args `["tools/asset_index/mcp_server.py"]`, working directory the repo root.

## How the walk works

`Extract.exe index <outdir> [skin-regex]` (`tools/skins/extract/AssetIndex.cs`) treats every
`/Game/Equippables/{Guns,Melee}/**/*_PrimaryAsset` with `Levels` and `Chromas` as a skin. It reads the
UIData display names, each level's and chroma's primary asset, and the chroma blueprints. The walk
starts at every package under the skin folder plus everything those assets reference, then follows
hard imports (IoStore imported package ids) and soft paths (`/Game/...` entries in the name map).

Expansion rules keep a skin from pulling in the whole game: same codename folders outside other
weapons' skin folders (finishers, buddies, `Attachments/RedDot/<Codename>`, streamed movies) and
`/Game/UI/InGame/KillBanner/<Codename>` (kill sounds) expand fully; elsewhere only render assets expand (materials, textures, meshes, particle systems, Niagara,
anim sequences, curves, physics assets). Blueprints, Wwise events, skeletons and maps outside those
folders are recorded as reached but not followed. `reach` rows keep depth and the parent package, so
`assets` output shows why each file is included.
