# Champions 2024 Jade Sword

A new melee skin: Ryan's stand-in jade sword on the Champions 2024 Blade animations, with green
effects, an inspect glow, idle glow pulses and a glowing blue gem. Built and reviewed by Ryan in
Blender first (`source\repos\Champions2024-Work`, blend `Champions2024_Yoru1P.blend`, scripts
`tools/s2_build.py` to `tools/s6_export_aimval.py`). Every number below was exported from that
scene, so this spec needs no Blender work.

Skin id `champions-2024-jade-sword`, display name `Champions 2024 Jade Sword`, weapon `melee`.
It sits next to the existing `champions-2024-blade` and does not replace it.

## Inputs

All in `assets-local/_work/champions-2024-jade/` (git-ignored; the sword is a downloaded model and
the effect textures are game files, so none of it enters Git).

| File | Content |
|---|---|
| `sword.glb` | The sword split into nodes `Blade` (rides the blade's Root bone) and `Float_1` to `Float_4` (each rides its own new bone). Ryan's 2x scale is baked in |
| `reference.glb` | The official Champions 2024 Blade mesh exported the same way. Solve the transform from this file onto the gun mesh inside `content/viewmodels/champions-2024-blade.pack`, then apply the same transform to `sword.glb` and every anchor below |
| `textures/` | Sword PNGs: `T_jade_*`, `T_Gold_*`, `T_Ball_*`, `T_Handle_*` (BC, MRAo, NRM, and E for Gold and Ball) |
| `fx_*.glb` | Swipe meshes in their own local space |
| `fx_textures/` | Effect textures (EdgeShape, TopoGrayB, JellyMaskGrad, Shine_D_2, Lead_Gradient, Grad2x2, LUT_EdgeTest, Glow, AlphaGrad_CenterBeam, LUT_Champions2024) |
| `jade.json` | Every placement, curve and timing: `floats`, `materials`, `materialNotes`, `glow`, `anchors`, `swipes`, `clipStarts`, `swipeMaterials`, `idleEffects` |

Frames: `jade.json` positions are Blender metres in the UEFormat frame, UE `(x, y, z)` cm to
`(x, -y, z) * 0.01`, in the game blade's root space. The glb files are glTF Y up (`+Y` is Blender
`+Z`, `+Z` is Blender `-Y`). Frame numbers are a 30 fps timeline where equip starts at 0, idle at
38, inspect at 98, attack 1 at 258 and the alt attack at 309.

## J1 Viewmodel and catalog

1. New importer `tools/skins/import-champions-2024-jade.cjs`. Start from the
   `champions-2024-blade` viewmodel (arms, camera, attachment, gun skeleton, every clip including its
   own `*.motions.json`), the way `import-demonstone-vandal.cjs` starts from `default-vandal`.
2. Add bones `Float_1` to `Float_4` as children of the blade root, rest heads from `jade.json floats[].head`.
3. Replace the gun mesh with `sword.glb`: `Blade` weighted 100% to the root bone, each `Float_N`
   node 100% to its bone. Material groups by glTF material name (`M_Jade`, `M_Gold`, `M_Ball`,
   `M_Handle`) with the textures from `jade.json materials`. NRM is DirectX (flip green), MRAo is
   R metal, G roughness, B AO multiplied into base color.
4. Float bob: bake `jade.json floats[].drivers` (Blender driver expressions over `frame` at 30 fps,
   loop 60 frames) into a 2 s looping clip on the Float bones and list them in the descriptor's
   `idleBones`, the way Prelude's orb and turbine bob. They keep bobbing in every state.
5. Run `viewmodel-pack.cjs` validation, register the skin in `game/screens/collection_catalog.cpp`
   (melee list) and wherever `champions-2024-blade` is wired for melee motions.
6. Check: `aimval.exe --shot <map> <pose> --viewmodel champions-2024-jade-sword --state idle|equip|inspect|fire`
   captures show the sword in the right hand at the blade's grip, tip where the game blade's tip is
   (scaled 2x by design), no z-fighting or flipped normals.

## J2 Effects descriptor

`data/skins/champions-2024-jade-sword.vfx.json`, registered in `data/skins/registry.json`. Effects
from `jade.json idleEffects` and `swipes`. All effect color is green
(`swipeMaterials.greenRamp`, peak `(0.12, 1, 0.25)`) except the gem halo, which is blue.

1. Idle (`on: idle`, all states keep them): laser `beam` along `anchors.laserCentreLine`, tip glow
   `sprite` at `anchors.tipGlowBladeRoot`, blue gem halo `sprite` at `anchors.gemCentre` with its
   0.5 s pulse, and the 40 drifting motes. Motes need crisp procedural dots, not a soft texture
   (Ryan called the soft version blurry). If `sprite` cannot spawn many looping points, add the
   smallest option that can (count, seed, loop, offset curve from `idleEffects.motes`).
2. Swipes: one `mesh` effect per `swipes[]` row, with `delay` and `lifetime` from
   `(startFrame - clipStart) / 30` and `(endFrame - startFrame) / 30`, on `equip`, `inspect` and
   `fire`. Attack 1 rows go on the primary swing, Alt rows on the heavy (alt fire) swing; use the
   per-event `heavy` flag from the melee port (PORT_SPECS S23). `attach` names the arms `Root`
   bone, the arms `CameraSocket` bone or the weapon; if the descriptor only attaches to gun bones,
   add arms bone attachment. `matrix` is the swipe's full local transform in that frame. Attack 1
   uses a fitted roll (the game value did not line up with the swing), already inside its matrix.
3. Swipe materials per `swipeMaterials`: `FX_Edge` additive scrolling edge, `FX_Jelly` alpha blended
   fill that fades over life, `FX_EdgeHighlight` for the alt highlight.
4. Check with `--shot` at idle, mid inspect, attack 1 and alt fire. Compare against Ryan's Blender
   renders in `Champions2024-Work` (`tools/render_frames.py`).

## J3 Material glow

`material` effects are not in `av::vfx::Kind` yet. Add the smallest version that drives the
emission of one gun material group from the weapon state:

1. `M_Jade`: emission color `T_jade_BC x (0.15, 1.0, 0.3)`, strength
   `0.3 + 2.5 x idlePulse + 4.0 x smoothstep(inspectTriangle)`.
2. `M_Ball` (the blue gem): emission `T_Ball_E`, strength `2.0 + 3.0 x idlePulse + 4.0 x inspectTriangle`.
3. `M_Gold`: emission `T_Gold_E`, constant strength 1.4. `M_Handle` has none.
4. `inspectTriangle = max(0, 1 - |u - 0.54375| / 0.1875)` where `u` is inspect clip time over its
   length (peak 2.9 s into the 5.333 s inspect, tied to the clip, not a fixed time).
5. `idlePulse`: random smooth pulses while idling only, rise 0.17 to 0.27 s, fall 0.3 to 0.5 s,
   amplitude 0.55 to 1.0, gap 0.13 to 0.47 s (`glow.idlePulses`).
6. Check: `--shot` mid idle pulse, inspect at 2.9 s and at 0.5 s show the jade bright green only at the peak.

## Done means

Built in Debug and Release, focused tests pass (`*vfx*,*registry*,*skin*`), captures for each J item
inspected, no game or downloaded files in Git, merged to `main` and pushed per `AGENTS.md`.
