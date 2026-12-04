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

## Importer: `aimval_import --skin <export folder> --id <skin id>`

Inputs from an FModel export of one weapon skin:

- Meshes: `.psk`/`.pskx` or glTF (gun and, if needed, arms).
- Animations: `.psa` (equip, idle, fire, reload, inspect, ADS) as upstream reads them.
- Textures: PNG (color, normal, packed masks, emissive, flipbook sheets).
- Materials: FModel JSON property dumps (parameter values: emissive colors and strengths, panner speeds, mask channels, fresnel settings).
- Particle systems: FModel JSON dumps of the Niagara or Cascade systems. These are reference only: the systems cannot run outside Unreal, so their numbers (spawn rates, lifetimes, colors, sizes, socket names) are read by hand or by an agent and copied into AimVal's VFX file.

Outputs, next to upstream's files in the override layer: `<id>.json`/`.bin`, `<id>.equip.*`, textures, and a new `data/skins/<id>.vfx.json`.

## VFX system

One data format drives every effect. A skin's `vfx.json` lists effects bound to sockets on the gun skeleton and to weapon events.

```json
{
  "skin": "example-vandal",
  "levels": { "base": [], "vfx": ["barrel-arcs", "core-glow"], "finisher": ["kill-burst"] },
  "effects": {
    "barrel-arcs": {
      "type": "beam",
      "from": "socket:Barrel_Rear", "to": "socket:Muzzle",
      "segments": 24, "jitter": { "amplitude": 0.004, "frequency": 38 },
      "width": [0.0015, 0.0006], "texture": "arc-strip.png", "uvScroll": [3.5, 0],
      "color": [0.55, 0.75, 1.0], "intensity": 18,
      "flicker": { "curve": "noise", "rate": 22, "min": 0.2 },
      "spawn": { "count": [2, 4], "lifetime": [0.04, 0.09], "rate": 30 },
      "on": ["idle", "inspect"], "burstOn": { "fire": 3 }
    },
    "core-glow": {
      "type": "material", "target": "gun", "param": "emissiveIntensity",
      "curve": { "idle": [[0, 4], [0.5, 7], [1, 4]], "fire": [[0, 12], [0.15, 4]] }
    }
  }
}
```

Effect types to support: `beam` (jittered strip between two points, for electric arcs), `ribbon` (trail following a socket), `sprite` (GPU particles with velocity, drag, size and color over life), `mesh` (mesh particles with flipbook material), `material` (animate a material parameter: emissive, panner offset, dissolve), `light` (short dynamic point light for muzzle and kill bursts), `decal`.

Events: `equip`, `idle`, `walk`, `fire`, `reload`, `inspect`, `kill`, `finisher`, `ads-in`, `ads-out`, `level` and `chroma` switches. The loader draws `idle`, `fire`, `ads`, `equip`, `reload` and `inspect`; `equip`, `reload` and `inspect` use the same `lifetime` fade as `fire`. `noDepth` draws an effect over the gun, for a water orb held in front of it. Capture any of them with `aimval.exe --shot <map> <pose> --viewmodel <id> --state idle|fire|equip|reload|inspect|ads --out <png>`.

Renderer requirements this adds (planned in M2 and M4):

- HDR scene target and a bloom pass, since skin glow reads wrong without bloom.
- Additive and premultiplied blending, soft particles against depth, a separate viewmodel depth range so effects sit on the gun.
- Emissive texture and parameter slots in the standard material, driven by `material` effects.
- GPU particle buffers with a per-frame budget so effects never cost more than a fixed slice of frame time (measured in the dev overlay).

## Workflow for one skin

1. Pick an upstream skin that has VFX in the real game (upstream ships emissive textures for some, see `docs/parity/INVENTORY.md`).
2. Ryan exports that skin's material and particle JSON plus any effect textures from FModel into `AIMVAL_ASSETS/vfx/<skin id>/`.
3. Agent reads them and writes `data/skins/<id>.vfx.json`, starting from the closest existing effect.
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
- The equip and inspect water waves are Cascade mesh particles, not camera-facing cards. Their
  models are named in `FXC_AK_Ninja_Equip_Lv3` and `FXC_AK_Ninja_Inspect_Lv3` and include
  `Ninja_AK_Wave_Mesh2_G_01..05`, `Ninja_AK_WaveTrail_new_*` and
  `Ninja_AK_Inspect_Second_Wave_Mesh*`. `tools/skins/lib/mesh-vfx.cjs` reads
  `ParticleModuleTypeDataMesh`, resolves the exact `systemPath`, and packs those glTF meshes.
  Cascade stores mesh rotation in turns, so multiply it by 360 before writing the descriptor.
- A mesh extracted from the gun is in bind pose. Move its vertices into the effect bone's frame
  before packing (`boneLocal` in `tools/skins/lib/ninja-vfx.cjs`). Without that the skeleton root
  transform rotates the mesh away from the gun.

One-shot effects accept two timing fields from the cooked FXC timeline:

```json
{ "on": ["equip"], "lifetime": 1.35, "delay": 0.42,
  "fade": { "in": [0.42, 0.55], "out": [0.82, 0.98] } }
```

`delay` is seconds after the event. The fade windows are seconds relative to the delay and shape
the effect alpha with a smoothstep. `body-water` uses the equip `Water_Appear` and `Water_Dissolve`
keys from `FXC_AK_Ninja_Equip_Lv3.json`. The rest of that timeline (`Water_Scan_UV`,
`Water_Scan_Width`, `Water_Dir`, `Decal_Opacity`) is extracted but not sampled yet.

The old camera-facing water cards were removed from the level list. The inspect waves are mesh
particles with a first-pass 1.2 s delay; the exact inspect timeline keys are still to be wired.
Two things still separate the port from the reference: the FXC material timelines are only partly
sampled, and the parent `_Core/Materials/SpecialMaterials/Ninja` materials are needed for the exact
liquid and crystal math. The profile now extracts that folder and
`_Core/Materials/SpecialMaterials/Tiger`.

When iterating on a descriptor, remember that the client reads `data/skins` from its build output,
not from the repository root. Rebuild, or copy `data/skins/<family>.vfx.json` and `registry.json`
into `build/dev/apps/client/data/skins` before taking a capture.

## Performance gate

With the heaviest skin equipped and every VFX level on, the frame time p99 in the range rises by less than 0.15 ms on Ryan's PC versus the default skin.
