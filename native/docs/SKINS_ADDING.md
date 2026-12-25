# Adding a skin

How the Prelude to Chaos Vandal (VALORANT name DemonStone, weapon AK) was added, as steps for the
next skin. The output follows upstream's skin layout (`tools/import-kuronami-vandal*.cjs`,
`import-gaia-vandal-blue.cjs` at f74986c), so the skin loads like the shipped Vandal skins. Riot
files are only ever written to the git-ignored assets layer (`AIMVAL_ASSETS`, here
`<repo>/assets-local`) and never to Git.

For the optional BC7 cache of local agent atlases, see [BC7 texture cook](BC7_TEXTURE_COOK.md).

## Files

| Path | Role |
|---|---|
| `tools/asset_index/` | Asset index: display name to codename, levels, chromas, every reached package, effect facts, export plan (`docs/ASSET_INDEX.md`) |
| `tools/fmodel_inspect.py` | Deterministic `<100`-line CLI summary for FModel JSONs (MICs, VFX, skeletons/anims) |
| `tools/skins/import-skin.cjs` | One-pass skin importer driven by `tools/skins/profiles/<name>.json` |
| `tools/skins/profiles/` | Per-family importer profiles (`ninja.json`, `gaia.json`) |
| `tools/skins/extract/` | Headless CUE4Parse extractor (C#). `list`, `json`, `export <regex> <dir> actorx\|gltf\|ue`, `sounds <regex> <dir>`, `index <dir>`; `<regex>` may be `@file`. Reads the paks, never writes them |
| `tools/skins/extract-demonstone.ps1` | Runs game-guard, builds the extractor and exports one skin into `<assets>/_work/demonstone/` |
| `tools/skins/import-demonstone-vandal.cjs` | Builds the viewmodel files and sounds from that export |
| `tools/skins/lib/` | PSA, PSK, GLB and PNG readers, sound mixer, VFX asset packer |
| `data/skins/registry.json` | Registers skins (family, variants, swatch, chroma key, descriptor path) |
| `data/skins/<family>.vfx.json` | The effect descriptor |
| `engine/render/vfx/` | Descriptor parser, placement math and the D3D11 effect renderer |
| `apps/tests/render_vfx_tests.cpp` | Descriptor and placement tests |

Use CUE4Parse commit `099b91b3b673d59f83026abeb1a4a10746513d3b` with `tools/skins/extract`.
Its `FRandomAccessFileStreamArchive` reopens clones with read access and read, write and
delete sharing. Keep that behavior when moving to a newer commit.

## Steps

1. **Find the internal name.** The skin folder under `ShooterGame/Content/Equippables/Guns/<class>/<gun>/<Name>`
   and its chromas under `Chromas/vN`. Search the whole bundle name with `Extract.exe list <regex>`,
   then follow material references for assets outside the weapon folder (shared decals, VFX textures,
   the iridescence gradient under another gun). Display names for chromas come from the
   `*_UIData` json (`Extract.exe json`), not from the folder numbers.
2. **Extract.** Copy `extract-demonstone.ps1`, change the regexes (weapon folder, core skeleton,
   shared material folders, VFX textures and meshes, Wwise event names) and run it. It exports
   `actorx` (psk, psa, png, material json), `gltf` (glb meshes) and `sounds` (wem). Run
   `node tools/game-guard.mjs` first and stop if VALORANT runs.
3. **Viewmodel.** Copy `import-demonstone-vandal.cjs`. It starts from upstream's `default-vandal` for the
   arms, camera, attachment bone and the stock arms clips (idle, fire, walk, ADS), then adds:
   - gun skeleton from the Lv3 skelmesh PSK (parents before children, positions Y mirrored)
   - gun mesh from the glb (`addGlb`), material groups by glTF material name
   - magazine mesh bound to `Magazine_Main`; the spare is the same mesh moved by the world offset
     between `Magazine_Extra` and `Magazine_Main`
   - clips as `trs32` (10 floats per bone), mapped by bone name with parent checks: equip, reload,
     fire, inspect, idle; `_Cosmetic` gun clips carry every gun bone, the plain ones do not
   - `<id>.json`, `<id>.bin`, `<id>.equip.json`, `<id>.equip.bin` per chroma
   The converters were checked against upstream's stock Vandal: the PSA reader reproduces
   `gunFire.anim` within 8e-6, the glb path reproduces the gun mesh bounding box and UVs, and the
   spare magazine offset equals upstream's.
4. **Textures.** Per chroma and part, from the material instance json (`Textures` keys `Albedo`,
   `Normal`, `MRS`, `AEM`): `color` (DF), `normal` (NM, with `normalScaleY: -1`), `orm`
   (R occlusion from AEM.R, G roughness from MRS.G, B metalness from MRS.R) and `emissive`
   (see Gaps). Names `<id>-<part>-<map>.png`; the importer decodes `-orm` as linear and `-normal` as a
   normal map.
5. **Register.** Add the family and variants to `data/skins/registry.json`. The importer asserts the
   registry matches its chroma list. `aimval_import --all` finds the ids through the `.bin` files in the
   assets layer, and `aimval.exe --viewmodel <id>` selects the skin like any shipped one.
6. **Sounds.** `media/<family>/fire1..N.wav` and `kill1..5.mp3`, the layout `media/kuronami-vandal-white/`
   has. Decode wem with `vgmstream-cli` (FModel's copy) and encode mp3 with ffmpeg. Kill banner events
   `Play_UI_KillBanner_<Name>_1..5` map to `kill1..5` (5 is the ace sound). Sound wiring is data, not a
   row in `engine/audio/src/bank.cpp`: the skin entry in `data/skins/registry.json` carries an `audio`
   object (`fire` stem, `fireVariants`, `fireGain`, `killExtension`, `killGain`) and `media` names the
   directory. For this skin: `"audio": { "fire": "fire", "fireVariants": 5, "fireGain": 0.8,
   "killExtension": ".mp3", "killGain": 0.65 }`. The bank adds the row at run time only when every fire
   and kill file resolves through the content layers, so installs without the assets layer skip it and
   the audio reference test still passes. `aimval_audio_local_skin_tests` covers both cases and, with
   `AIMVAL_ASSETS` set, decodes and plays the fire, kill and ace (stage 5) sounds offline.
   Never play them through speakers.
   Optional `audio.actions` adds a draw sound and a reload timeline:
   `"equip": { "gain": 0.5, "clips": ["equip1.wav", ...] }` plays one clip per draw, and
   `"reload": [ { "at": 1000, "gain": 0.5, "clips": ["reload-magout1.wav", ...] }, ... ]` plays one
   clip from every row at its millisecond offset, like the Primordium timeline. A skin without
   `actions` loads unchanged. The importer copies the Prelude action layers from
   `_work/demonstone/wav/` and the registry offsets follow the DemonStone reload animation (see the
   comment in `tools/skins/lib/demonstone-sounds.cjs`).
   `actions` may carry `equipLevels`, `reloadLevels` and `inspectLevels` (`{ "<level>": rows }`): a level whose clip is
   not the top level's plays these rows. A skin entry may carry `colorSounds` (`[{ ids, media, audio }]`) for colors
   that sound different.
   Lower levels with a look of their own keep their sounds in `data/skins/looks.json`; without an entry there they play their skin's.
   Clips may be `.flac` (lossless); shots name theirs with `fireExtension` (default `.wav`).
7. **VFX.** Run `python tools/fmodel_inspect.py <json_or_dir>` first instead of opening raw FModel JSONs. Read enabled emitter modules:
   required material, mesh, location, rotation (`MeshRotation` in turns), size, color and alpha,
   `ColorScaleOverLife`. Write the effects in `data/skins/<family>.vfx.json` (schema below). Map each
   texture and mesh to its game asset in `tools/skins/lib/demonstone-vfx.cjs`; masks keep their
   channel in red and end in `-orm`, LUTs and gradients stay color.
8. **Build and import.**
   ```
   powershell -NoProfile -ExecutionPolicy Bypass -File tools/skins/extract-demonstone.ps1
   node tools/skins/import-demonstone-vandal.cjs
   $env:AIMVAL_ASSETS = '<assets>'; $env:AIMVAL_PACK_ROOT = '<assets>/content'
   build/dev/apps/import/aimval_import.exe --viewmodel <id>
   ```
   A rerun of the importer writes identical files (checked by hashing all 62 outputs).
9. **Capture.** `aimval.exe --shot ascent 0 --viewmodel <id> --state idle|fire|ads --out <png>` with
   the same `AIMVAL_*` variables (`AIMVAL_PACK_ROOT` needs a `maps` folder, here a junction to the main
   checkout's maps). `AIMVAL_VFX_ONLY=name,name` keeps only the named effects. For a video, add
   `--sequence <json>` with `{"fps", "seconds", "out", "events": [{"t", "viewmodel", "melee",
   "held", "inspect", "fire", "heavy"}]}`; it writes numbered PNG frames for ffmpeg. From a
   worktree the skybox renders black unless `AIMVAL_CONTENT` holds both `maps` and
   `local/skies` (junction them from the main checkout's `content` and `assets-local`). Look at every image
   at full size and compare with the Blender showcase.

## Reusable importer (Kuronami pass)

`tools/skins/import-skin.cjs --profile <name>` is the one-pass entry point. A profile in
`tools/skins/profiles/` names the family, viewmodel ids and extraction work folder:

```json
{ "family": "kuronami-vandal", "ids": ["kuronami-vandal-standard", "..."],
  "work": "_work/ninja", "generator": "lib/ninja-vfx.cjs",
  "meshFrom": { "kuronami-vandal-standard": "kuronami-vandal-white" } }
```

- `generator` can be a tuned module (`build`) or the generic first-pass module
  `lib/auto-vfx.cjs` (`generate`). The generic module reads FXC component arrays and Cascade
  emitters from the `Extract.exe json` output and uses the material's `TrailTex`/`MainTex`,
  color and LUT parameters. It is a starting point, not a replacement for a shader port.
- `meshFrom` copies `<source>.bin` and the equip files when an upstream variant has no bin of its
  own. The importer deletes the old pack before rebuilding, so a cached pack cannot hide a new
  descriptor.
- The script refuses to overwrite a descriptor without a `generatedBy` marker unless `--force`
  is passed, and it merges an existing registry entry so `audio` and `killBanner` survive.
- `--no-import --no-register` still writes the descriptor, packs textures and fills `meshFrom`
  targets; it only skips the viewmodel pack build and registry edit. The focused check is
  `build/dev/apps/tests/aimval_tests.exe -tc="*vfx*,*registry*,*skin*,*Kuronami*,*Prelude ADS*"`.

Kuronami uses the AEM green channel as the body and water emissive mask, and the albedo alpha
for the decal material. Those rules live in `viewmodel.cpp` (`kuronamiMaps` + `aoMap`, decal
alpha) and are documented in `SKINS_VFX.md`.

A profile can also carry the assets that VFX import misses:

```json
{ "killBannerKey": "ninja",
  "sounds": { "kill": "UI_KillBanner_Ninja", "fireLayers": ["Wp_AK47_Fire_LFE_1"] },
  "reticle": { "source": "Ninja_ADS_Tex03.png" },
  "attachment": { "part": "redDot", "bone": "Reflex", "glb": "...", "materials": {} } }
```

`tools/skins/lib/skin-extras.cjs` copies the Base and family kill banner art, decodes Wwise WEMs
with vgmstream and encodes `kill1..5.mp3` and a peak normalized `fire1.wav`, copies the ADS
reticle PNG to `ui/ads/<family>/` and `aim-viewmodel/<family>-vfx-reticle.png`, and can add a
static attachment mesh to every viewmodel. The attachment path needs a rail-centered Reflex bone;
Kuronami's Reflex bone sits off the top rail, so that profile currently imports the red dot
textures but does not equip the mesh. Add an `offset` only after checking the view placement with
`AIMVAL_VFX_DIAG`.

Known limits of this pass: the inspect water orb is gone because that sphere is the kill finisher;
the water shader is not a bytecode port; variant colors are derived from the standard palette, not
read per chroma material; inspect is capture-only until a gameplay key is bound. Those are visual
tuning items, not loader gaps.

## VFX descriptor

```json
{ "skin": "<family>",
  "levels": { "base": [], "vfx": ["idle-arc", "..."] },
  "effects": { "idle-arc": { "type": "beam", "bone": "Root", "location": [0, -10, 22], "axis": "z",
      "extent": [4, 55], "alpha": 0.5, "layers": [ { "texture": "...-orm.png", "scale": [0.5, 1],
      "scroll": [-0.3, 0], "power": 3 } ], "color": { "standard": [8, 0.89, 0.58],
      "white": { "rgb": [8, 8, 8], "lut": "....png", "exponent": 2 } }, "on": ["idle"] } } }
```

- `type`: `mesh` (static mesh particle), `sprite` (camera facing, or axis locked with `axis`), `beam`
  (jittered strip pivoting at one end, turning about its axis to face the camera). `material`, `ribbon`,
  `light` and `decal` from SKINS_VFX.md are not built.
- `bone`, `location` (cm), `rotation` (roll, pitch, yaw degrees), `size`: Unreal values. The renderer
  places them as `T(S*loc) * (S R S) * diag(size)` in the bone frame, S mirroring Y, on top of the bone
  world matrix. Take values from the emitter modules, not from a screenshot. Muzzle effects use
  `"bone": "Muzzle"` (`MuzzlePoint` on rigs that only have that) with a small `location` offset, so
  they follow the fire animation, ADS and handedness; for a flash that points down the barrel use
  `"axis": "x"`, which the sprite keeps in the plane facing the camera.
- `layers`: up to three alpha masks multiplied (or added) with scale, offset, scroll per second, rotate in
  turns and power, like the material parameters. `center: false` scales from the texture origin
  (VALORANT's `UVScale Scale Center = false`); the default scales about `(0.5, 0.5)`. `polar: true`
  maps planar UVs with Riot's `UVPolar` (`4 * dist` radius, `ddx_coarse`/`ddy_coarse` derivatives for
  mip-seam-free `atan2`). `srgb: true` linearizes the sample (and `distort.srgb: true` linearizes
  the distort texture) for a `Texture2D` whose `SRGB` is true in Unreal, because AimVal `-orm` masks
  keep the encoded bytes. `fresnel` is `[multiplier, power]`, a negative power is strongest facing the viewer (`fresnelSchlick: true` uses Riot's
  Schlick `0.96 * facing^5 + 0.04` form) and `gradient` is Riot's `[GradientMult, GradientPower]`,
  applied as `pow(max(0, uv.y * mult), power)`. `flipbook` is `[columns, rows]`, advanced by effect
  age. `turbine` evaluates `DStone_IdleTurbine_MAT`'s radial equation over packed secondary UVs
  (`"uv1": true` from glTF `TEXCOORD_1`).
- `cull`: `back` or `front` for a single sided effect material. Omitted draws both faces.
- `vertexColor: true` multiplies opacity by the packed mesh vertex color alpha (glTF `_UE_COLOR_0`).
  A mesh without the attribute reads as 1.
- `color` is one value or an object keyed by chroma (`default` allowed). A value is `[r, g, b]` (HDR peak),
  or an object with `rgb` and either `lut` and `exponent` (ramp read at the layer opacity) or `gradient`
  (iridescence ramp read at a coordinate that follows the camera heading). Both LUT and iridescence
  specs can set `exponent`, `saturation`, `saturationMultiplier` and (for LUTs) `rampFloor: false` to
  match Riot's compiled pixel shaders.
- `on`: `idle` effects always draw; `fire` effects draw for `lifetime` seconds after a shot and fade
  linearly. Idle bob and turbine spin come from the baked looping `gunIdle` clip.

## Pass 4 DXBC parity notes (2026-12-03)

- Audited all 4 idle FXCs (`FXC_AK_WhileEquipped_1P_DemonStone_Smoke*`), 4 fire FXCs
  (`FXC_AK_DemonStone_Fire_Lv3*`), meshes (`_UE_COLOR_0` and `TEXCOORD_1`), and cooked SM5 DXBC
  pixel shaders (`UniformPreshaders` + `fxc /dumpbin`).
- Engine additions (`descriptor.hpp/.cpp`, `system.cpp`, `shader.inc`, `glb.cjs`, `demonstone-vfx.cjs`):
  - `radial_gradient` now divides by `Radius` (`UniformPreshader` opcode `0x16` is `Rcp`, `t = 1 - dist / R`),
    `polar_uv` scales `(uv - 0.5)` by `4.0` with `SampleGrad`, and `radial` multiplies both Fresnel
    and final opacity by `VertexColor.a`.
  - Optional `TEXCOORD_1` (`uv1`) packs into `<id>.vfx.bin` for `DStone_IdleTurbine_MAT` (`turbine` block,
    squared on Standard vs `tint.a` on v1/v2/v3, multiplied by `VertexColor.a`).
  - Added `layer.polar`, `distort.srgb`, `fresnelSchlick`, `mode.w == 2` (`IridescenceVFX`)
    `exponent`/`saturation`/`saturationMultiplier` with `raw_op = raw * outer_alpha * outer_vc`, and
    mip-seam-free `SampleGrad` derivative handling for `UVPolar`.
  - `prelude-chaos-vandal.vfx.json` updates all 12 Prelude effects across all 4 chromas (including
    `LUT_DStonev2_BlueSpectrum_TEX_04` for v3 muzzle flash, `cull: "back"` + vertex color on rear
    dome/fakelight/orb/turbine effects, and muzzle flash barrel rotation/UV orientation + position).

## Pass 2 notes (VFX and body materials)

- Blend and tone map: gun emissives (`viewmodel.cpp`) and `BLEND_TranslucentGreyTransmittance` effects
  draw into an HDR layer, then a bloom pyramid (threshold, smoothness, strength and Glare `size` = 0.4
  upsample weights from `PreludeToChaos_Vandal.blend`) and an AgX Base Rec.1886 tone map composite over
  the scene. Only skins with effects pay for it; the map and stock skins are untouched.
- Material ports from `PreludeToChaos_Vandal.blend`: TipHit domes (circle mask, fire shape and gradient
  4x2 layers), godrays (gradient mult and power per chroma), fake light (`radial` block,
  `RadialGradientExponential` with polar fire streaks), turbine (`blades` block using 3D `Generated`
  coordinates `(p - bounds_min) / bounds_span - 0.5`), barrel beam (`waveX`/`waveY` sine distortion,
  post-power `bias` and clamped LUT), holo rune (`XClouds_TEX` RG distortion, `clip` addressing,
  per-chroma rune texture, drawn after `fakelight`), and orb (`fresnel` per chroma). Every `lut` uses
  clamped X sampling of post-alpha `saturate(a)`, while `v1` uses `DStone_VFX_Iridescence_Grad3` with
  camera-facing `U`, `clamp(raw * opacityOffset)` `V`, and `(1 + glowIntensity * raw)` gain. Per-chroma
  overrides live in each effect's `chroma` block.
- Godray silhouette: the cone follows Riot's `DStone_IdleRune_Godrays_MAT` chain on all four chromas.
  See the godray section below; the earlier `grazingFade` and `rimFade` terms are gone.
- `idleBones` lists the bones that keep the looping idle motion (orb, turbine) while equip, reload and
  fire clips replace the rest of the gun pose.
- Static attachment meshes (magazine, red dot) are authored in their bone's frame, so the importer moves
  them into model space by the bone bind transform. The red dot sits on the `Reflex` bone.
- Body and decal materials match `.blend`: `v1` uses `LayerWeight.Facing` mapped `[0.77, 0.83]` into
  `Demonstone_Iridescence_Grad` (`mode=2` sheen plus emissive modulation), all chromas read the linear
  `AEM` green channel for body emissives paired with `Demonstone_Emissive_*` color/strength, and decal
  materials colorize `Demonstone_Decals_Color_Mask` (`Color 01/02/03/Base`).
- Validation against the .blend: render `Cam_FP` headless from `PreludeToChaos_Vandal.blend` (read-only,
  never saved) and compare with a `--shot` capture in `build/validation/demonstone-v2/report.md`.

## Prelude rear godray (Riot port, 2026-12-03)

The `godrays` effect (`Demonstone_Logo_Godrays_SM`, `CoreRay` in each chroma's idle rune system) is a
direct port of Riot's material chain, not the `.blend` approximation. Parent material per chroma:
`AK/DemonStone/VFX/DStone_IdleRune_Godrays_MAT` (standard),
`SniperRifles/Boltsniper/.../Chromas/v1/DStone_IdleRune_Godrays_v1_MAT` (green),
`AK/DemonStone/Chromas/v3/VFX/DStone_v3_IdleRune_Godrays_MAT` (white and blue, each through its own
`DStone_v3_IdleRune_Godrays_MI`).

Exact math from the cooked SM5 pixel shaders:

```hlsl
uv1 = float2(1 - uv.y, uv.x);                       // UVRotate90
uv2 = uv1 * float2(0.15, 1.0) + time * float2(-0.25, 0.1);
fire = Z_FireShapeTile_TFX.Sample(wrap, uv2).r;     // SRGB true: linearize the sample
grad = pow(max(0, uv.y * GradientMult), GradientPower);
op   = fire * grad * ParticleColor.a * VertexColor.a;
out.a = saturate(op);
```

Descriptor per chroma:

| Field | Standard | Green (v1) | White (v2) | Blue (v3) |
| --- | --- | --- | --- | --- |
| `alpha` (StartAlpha) | 0.2 | 2.0 | 0.7 | 1.0 |
| `gradient` | `[1, 4]` | `[0.75, 3]` | `[1, 2]` | `[0.683901, 1.5]` |
| color | `[8, 0.894264, 0.575847]` | iridescence, `gradientV` 4.0 | LUT green-yellow, `saturation` -1 | LUT blue spectrum, `saturation` 0 |

All four use `cull: "back"` (the godray MIs set `bOverride_TwoSided` and leave `TwoSided` false) and
`vertexColor: true`. `layer.center` is false, `layer.srgb` is true, and `rampFloor` is false on the two
LUT chromas because Riot samples `LUT.Sample(op)` and applies `Desaturation(lut, Saturation) *
SaturationMultiplier` without the left-edge subtraction or a `ParticleColor.rgb` multiply.

AimVal gaps this closed (numbers are the shader mismatch list in `aimval-mapping.md`):
2. `gradient` now puts `GradientMult` inside the `pow`, so descriptor values are Riot's raw pair.
3. `layer.center: false` scales `uv1` from the origin after the centered quarter turn, matching
   `UVScale` with `Scale Center = false` (`uv * scale + scroll * time`).
5. LUT chromas read the unpowered `opacity` and support `saturation` / `saturationMultiplier`.
7. `gradientV` on green is `StartAlpha * Opacity Offset` = 4.0 and `glowIntensity` is 0, because
   AimVal's `raw` excludes the particle alpha that Riot's ramp offset includes.

Vertex color: `addGlb` packs glTF `_UE_COLOR_0` and `packStatic` appends it as RGBA8 after the uvs
with `"color": true` in the mesh table. `read_mesh` reads it and a mesh without the flag reads alpha 1.
On `Demonstone_Logo_Godrays_SM` both rims (`v = 0` and `v = 1`) are alpha 0 and the interior is 255,
which is Riot's edge fade. `cull` and `vertexColor` stay off for the other Prelude effects: their
meshes also carry `_UE_COLOR_0` (fake light and turbine have painted alpha) but their ports come from
the `.blend`, so multiplying it there would change them.

Validation: `build/validation/godray/round3/sheet.png` (rows standard, green, white, blue; columns
round 1 pose before, round 3 pose, close crop with rune, close crop without rune).

## Gaps in this skin

- Muzzle flash flipbook orientation and left/right flame sprites remain UE/hand-ported (`muzzle-flash`,
  `muzzle-light`, `muzzle-arc`) alongside the `.blend` idle VFX, since `.blend` only carries a simple
  `FP_MuzzleStreak` mesh.
- Fire sound: the first person Wwise layers are summed at equal gain, peak normalized. The Wwise
  hierarchy gains were not read.
