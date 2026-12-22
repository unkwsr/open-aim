# Skins and VFX

Future track F3. The renderer's material and particle systems are built data-driven in M2 and M4 so this track adds data, not engine rewrites.

Scope (Ryan, 2026-12-02): VFX for the 60 skins upstream already ships. No new skins for now. FModel exports are used only as reference for those skins' effects (material and particle numbers, extra textures such as arc strips and flipbooks). The FModel importer below stays documented for later but is not built in F3.

## Where skins come from

1. Upstream skins: 60 viewmodels in `app/site/aim-viewmodel/` (CONTENT_FORMATS.md). They sync for free.
2. Ryan's FModel exports: FModel 4.4.4 with the VALORANT mappings endpoint is set up and verified. Upstream builds its own skins the same way: `tools/import-kuronami-vandal.cjs` rebuilds a skin's animation assets from local FModel `.psa` exports. AimVal's skin importer follows upstream's output format exactly, so a skin Ryan imports can also be given back to upstream if he wants.
3. Skins from other openVaim forks: none of the 44 GitHub forks of `unkwsr/open-aim` checked on 2026-12-02 advertises a skin pack (the forks with their own commits add analytics, crosshair error, sensitivity profiles, translations and performance flags). Ryan chose upstream's skins only.

Extracted files stay on Ryan's PC under `AIMVAL_ASSETS` and never enter Git.

Prelude muzzle masks pack source alpha into red and source grayscale RGB into green.
`textureEmission` reads that green detail in linear space and blends `lowRgb` into the peak
color. Reimport the Prelude VFX textures and rebuild the content pack after changing this layout.

## Importer (`tools/skins/import-skin.cjs`)

Active CLI: `node tools/skins/import-skin.cjs --profile <name>` (with profiles in `tools/skins/profiles/`, or `tools/skins/import-demonstone-vandal.cjs` for Prelude). `aimval_import --skin <export folder> --id <skin id>` is an unbuilt future CLI; today `aimval_import.exe --viewmodel <id>` packs an already-converted viewmodel into `AIMVAL_PACK_ROOT`.

Inputs from an FModel export of one weapon skin:

- Meshes: `.psk`/`.pskx` or glTF (gun and, if needed, arms).
- Animations: `.psa` (equip, idle, fire, reload, inspect, ADS) as upstream reads them.
- Textures: PNG (color, normal, packed masks, emissive, flipbook sheets).
- Materials: FModel JSON property dumps (parameter values: emissive colors and strengths, panner speeds, mask channels, fresnel settings).
- Particle systems: FModel JSON dumps of the Niagara or Cascade systems. These are reference only: the systems cannot run outside Unreal, so their numbers (spawn rates, lifetimes, colors, sizes, socket names) are read by hand or by an agent and copied into AimVal's VFX file.

Outputs, next to upstream's files in the override layer: `<id>.json`/`.bin`, `<id>.equip.*`, textures, and a new `data/skins/<id>.vfx.json`.

## VFX system

One data format drives every effect (`engine/render/vfx/descriptor.hpp`). A skin's `<family>.vfx.json` lists effects bound to bones on the gun skeleton and to weapon events.

```json
{
  "skin": "example-vandal",
  "idleBones": ["DS_Orb", "DS_Turbine_Inner"],
  "bloom": { "threshold": 1.0, "strength": 0.4, "smoothness": 0.1, "size": 0.4 },
  "levels": { "base": [], "vfx": ["idle-arc", "muzzle-flash"] },
  "effects": {
    "idle-arc": {
      "type": "beam",
      "bone": "Root",
      "location": [0, -10, 22],
      "axis": "z",
      "extent": [4, 55],
      "pivot": 0,
      "jitter": 0.4,
      "alpha": 1.0,
      "layers": [
        { "texture": "example-vfx-dissolve-orm.png", "scale": [0.5, 1], "scroll": [-0.3, 0], "power": 3, "srgb": true }
      ],
      "color": { "standard": [8, 0.89, 0.58] },
      "on": ["idle"]
    }
  }
}
```

Implemented effect types in `av::vfx::Kind`: `mesh` (static glTF mesh particle), `sprite` (camera-facing or axis-locked quad), and `beam` (jittered strip pivoting at `pivot` along `axis`). `material`, `ribbon`, `light`, and `decal` are not implemented in `av::vfx::Kind`.

Supported `on` triggers: `idle`, `fire`, `ads`, `equip`, `reload`, `inspect`. `fire`, `equip`, `reload`, and `inspect` fade over `lifetime` seconds (with optional `delay` and `fade: { "in": [a, b], "out": [c, d] }`). `noDepth: true` draws an effect over the gun. Capture any state with `aimval.exe --shot <map> <pose> --viewmodel <id> --state idle|fire|equip|reload|inspect|ads --out <png>`.

Renderer requirements this adds (planned in M2 and M4):

- HDR effect layer. No bloom pass: it never worked and was removed (no-bloom-v1, system.cpp); `bloom` values are ignored.
- Additive and premultiplied blending, soft particles against depth, a separate viewmodel depth range so effects sit on the gun.
- Emissive texture and parameter slots in the standard material, driven by `material` effects.
- GPU particle buffers with a per-frame budget so effects never cost more than a fixed slice of frame time (measured in the dev overlay).

## Effect translator (`tools/skins/fx-translate.cjs`)

Builds a first `<family>.vfx.json` straight from the extracted Cascade systems, FXC event sets and material instances, so step 3 below starts from game data instead of a blank file. Usage is in the file header. Output goes to `<work>/fx/` unless `--descriptor` is given, so a hand descriptor in `data/skins` is never overwritten. `--report` lists the material parameters it could not map.

Rules it applies, checked against `data/skins/prelude-chaos-vandal.vfx.json` (2026-12-04, Prelude to Chaos only, so treat them as provisional on other skins):

- `MuzzlePoint` attach names become the `Muzzle` bone; the Vandal rig has no `MuzzlePoint`.
- Mesh rotation is `MeshRotation` turns times 360 plus the `TypeDataMesh` `RollPitchYawRange` table in degrees.
- Disabled modules (`bEnabled: false`) are skipped.
- LUT, iridescence and normal map textures never become opacity layers.
- Sprite orientation: angle is the mean `StartRotation` times 2 pi. For a `ROTATE_X` lock the on-axis vector is `[cos, -sin]`, for `ROTATE_Z` it is `[-sin, cos]`. The pivot component along that axis, signed, is the forward offset. An offset of 0.45 or more makes a `beam` with pivot `0.5 - offset`, otherwise a sprite with that pivot. Facing locks (`NEGATIVE_X` and similar) stay camera facing.
- `SizeMultiplyLife` first key scales the start size.

The cosmetic idle clip (`*_IdleAdd_Cosmetic`) supplies orb bob and turbine spin. The importer finds the moving bones from the key spans instead of a fixed list; IdleAdd scale keys of 2.0 are dropped.

## Workflow for one skin

1. Pick an upstream skin that has VFX in the real game (upstream ships emissive textures for some, see `docs/parity/INVENTORY.md`).
2. Ryan exports that skin's material and particle JSON plus any effect textures from FModel into `AIMVAL_ASSETS/vfx/<skin id>/`.
3. Run `python tools/fmodel_inspect.py <path>` on the exported JSONs (never read raw multi-thousand-line FModel JSONs directly) and write `data/skins/<family>.vfx.json` starting from `data/skins/prelude-chaos-vandal.vfx.json`.
4. Ryan compares AimVal's inspect view against a recording of the in-game collection at the same pose and frame rate and notes what is off; the agent tunes numbers. This is a human judgment gate.

## Kuronami body water

The inner flow on the Kuronami Vandal is not a particle. It is the gun's crystal material, and the
parameters come from the cooked instances in the paks:

- `AK_Ninja_Water_MI`: `Crystal Inner = Ninja_Crystal_Smoke_MSK`, `Emissive Gradient = Ninja_Grad`,
  `Texture Tiling = 1.3`, `Panner X = 0.02`, `Panner Y = 0.06`, `Emissive Crack Intensity = 1.75`,
  `Smoke Emissive Intensity = 6.6`, `Mask Value 01 = 0.5`, `Mask Value 02 = 0.002`.
- `AK_Ninja_MI`: `VFX_Tex = Wraith_Strand_Mask_Grayscale`, `Layer_tiling_panner = 1,1,0.05,0.35`,
  `Emissive Color = 0,0.8,1`.
- The crystal seams are the blue channel of `AK_Ninja_AEM`; the green channel drives the normal
  body emissive mask.

AimVal binds the crystal mask to texture slot 4 and the gradient to slot 5 for materials whose
`kuronamiMaps` is `standard-water` or `black-water`, then scrolls the mask by the instance panner
and adds the gradient at the smoke intensity. This is the flowing seam paths in
`build/validation/kuronami-water4`. The exact parent shader math is still an approximation: the
smoke/mask contrast and the bounding-box mapping are not read from bytecode yet.

## Kuronami skin VFX meshes

The body water above is only the crystal material on the gun mesh. The skin also declares separate
meshes in `Levels/AK_Ninja_Lv3_Skin.json` under `VFX Meshes`:

- `AK_Ninja_VFXWater` with `AK_Ninja_Liquid_MI`, attached to `Root`, offset 0, rotation
  Pitch 90 / Yaw -90 / Roll -180, scale 1. The extracted asset lives at
  `Materials/Ninja_Water/AK_Ninja_VFXWater.glb`. It is a gun-length water volume, not a particle.
  In AimVal it is packed as the `water-shell` VFX mesh and drawn on equip. The component rotation
  from the skin JSON is not used because the glTF vertices are already in the gun's axes.
- The equip, inspect and reload water waves are Cascade mesh particles, not camera-facing cards.
  Their models are named in `FXC_AK_Ninja_Equip_Lv3`, `FXC_AK_Ninja_Inspect_Lv3` and
  `FXC_AK_Ninja_Reload_Lv3` and include `Ninja_AK_Wave_Mesh2_G_01..05`,
  `Ninja_AK_WaveTrail_new_*`, `Ninja_AK_Inspect_Second_Wave_Mesh*` and
  `Ninja_AK_reload_mesh_Ring3`. `tools/skins/lib/mesh-vfx.cjs` reads
  `ParticleModuleTypeDataMesh`, resolves the exact `systemPath`, skips disabled LODs, uses the
  cooked `EmitterDelay`, and packs those glTF meshes. Cascade stores mesh rotation in turns, so
  multiply it by 360 before writing the descriptor. Effect names include the emitter index so
  systems with repeated or blank emitter names do not overwrite each other.
- A mesh extracted from the gun is in bind pose. Move its vertices into the effect bone's frame
  before packing (`boneLocal` in `tools/skins/lib/ninja-vfx.cjs`). Without that the skeleton root
  transform rotates the mesh away from the gun.
- `ParticleModuleParameterDynamic` tables become two descriptor curves. `MaskUOffset` is an
  `offsetCurve` on the layer, sampled by normalized particle age. `Dissolve` is a `dissolve` curve
  on the effect. The renderer subtracts the dissolve threshold from the layer alpha, which turns a
  full water dome into the moving band seen in game.

One-shot effects accept two timing fields from the cooked FXC timeline:

```json
{ "on": ["equip"], "lifetime": 1.35, "delay": 0.42,
  "fade": { "in": [0.42, 0.55], "out": [0.82, 0.98] } }
```

`delay` is seconds after the event. The fade windows are seconds relative to the delay and shape
the effect alpha with a smoothstep. `body-water` uses the equip `Water_Appear` and `Water_Dissolve`
keys from `FXC_AK_Ninja_Equip_Lv3.json`. The rest of that timeline (`Water_Scan_UV`,
`Water_Scan_Width`, `Water_Dir`, `Decal_Opacity`) is extracted but not sampled yet.

The old camera-facing water cards and the `idle-shimmer` sprite were removed. The Japanese decal
uses the cooked masked material values: `alphaMode` MASK, `alphaCutoff` 0.3333 and
`emissiveFactor` `[0.25, 5.76, 25]`. That puts it in the HDR emissive pass so the glyph blooms,
instead of relying on the albedo alpha blend.

For captures, `--state equip|inspect|reload` uses `--view-seconds` for both the animation clock and
the event clock. Earlier captures that passed a time but left the event at 0.35 s were testing the
wrong moment.

The FXC material timelines are only partly sampled: `Water_Appear`, `Water_Dissolve`,
`Water_Scan_UV`, `Water_Scan_Width` and `Water_Dir` are extracted but not all wired, and the
character-attached reload trails are not implemented because the VFX frame carries gun bones only.
The parent `_Core/Materials/SpecialMaterials/Ninja` materials are extracted but the exact liquid
and crystal shader math still needs a bytecode pass.

When iterating on a descriptor, remember that the client reads `data/skins` from its build output,
not from the repository root. Rebuild, or copy `data/skins/<family>.vfx.json` and `registry.json`
into `build/dev/apps/client/data/skins` before taking a capture.

## Performance gate

With the heaviest skin equipped and every VFX level on, the frame time p99 in the range rises by less than 0.15 ms on Ryan's PC versus the default skin.
