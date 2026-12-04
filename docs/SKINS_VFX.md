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

## Performance gate

With the heaviest skin equipped and every VFX level on, the frame time p99 in the range rises by less than 0.15 ms on Ryan's PC versus the default skin.
