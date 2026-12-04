# Visual parity spec

Scope: the six visual gaps Ryan listed after reviewing D4. Each section gives the current AimVal state with file and line, the VALORANT reference read from the installed paks or public Epic documentation, the root cause, the exact implementation plan, and a Done line with verification captures. This document does not change code.

Evidence labels:

- Verified: read from the installed paks with the CUE4Parse extractor, from upstream map source files, or from the pinned AimVal tree.
- Provisional: inferred from asset structure or Epic engine behavior, and needs one capture against the live game before it is called matched.

## Executive summary

| Priority | Area | User-visible gap | Root cause in one line |
|---|---|---|---|
| 1 | 5 Yellow outline | Enemy highlight renders olive | The linear olive `TeamColorCollection.Yellow` is used as a final post-tonemap color with no HDR gain |
| 2 | 1 World shadowing | Walls and floor edges look flat, players have no ground shadow | One full-map 4096 shadow map, no SSAO or contact AO, no agent shadow pass |
| 3 | 3 KAY/O 1P arms | Phoenix arms render | No KAY/O arms pack and the tint path tints the whole albedo |
| 4 | 2 KAY/O head | Blank dome, no face | The agent pack has no face mesh, material, or state machine |
| 5 | 6 Map materials and VFX | Diffuse-only maps, no crate glow, no Bind dust or steam | Upstream GLBs ship no normal, MRA, or emissive textures, and the map shader ignores emissive textures on baked maps and has no panners |
| 6 | 4 Ability bar | C, Q, E, X row sits high | `icon_cy` is 111 px above the bottom, the UMG reference is about 62 px |

Order of work: 5 then 4 then 1 then 2 then 3 then 6. Items 5 and 4 are small data/shader fixes that make every later capture easier to judge. Item 1 changes the lighting model that items 2 and 3 are graded in. Items 2 and 3 need new extraction and pack plumbing. Item 6 needs an importer and a new VFX path.

## 1. World shadowing 1:1 with VALORANT

### Current state

- The static map casts one sun shadow. `engine/render/src/static_map.cpp:813` to `:816` sets a 4096 by 4096 orthographic map for the whole map, margin 8 m, bias -5e-4, normal bias 0.05. It is drawn once when the map loads (`:1015`), so dynamic actors are never in it.
- The shader filters that map with a 3 by 3 comparison kernel and no cascades (`engine/render/src/map_shader.inc:179` to `:198`). Outside the single frustum, everything is lit.
- Ambient occlusion is baked into the lightmap irradiance and SH (`map_shader.inc:107` to `:113`), multiplied by a material AO texture when the material has one (`:338` to `:339`), and supplemented by `wall_detail`, a screen-gradient normal built from albedo luma (`:161` to `:175`). There is no SSAO, DFAO, or contact shadow pass in the renderer.
- The agent shader has no shadow term. It lights with hemisphere and sun only and adds no ground shadow (`engine/render/agents/agent_shader.inc:93` to `:123`). `engine/render/agents/agent_renderer.cpp:334` to `:438` draws only the body and optional outline, with no shadow map or capsule pass.
- The player capsule is radius 0.42 m and half height 0.98 m (`data/rulesets/upstream.json:67` to `:69`).

### VALORANT reference

- Environment material master `/Game/Environment/Materials/BaseMats/EnvBaseMat/BaseEnv_MAT_V4` exposes `AO`, `AO color`, `Min Light Brightness`, `Min Light Brightness Color`, `Lightmass-only Vertex Color`, `MRA`, `Normal`, `Roughness Min/Max`, `Specular`, and `Emissive Mult`. Its defaults are AO 1.0, roughness 0.6, roughness min 0.1, roughness max 0.75, specular 0.17, min light brightness 0.0, normal intensity 1.0. This is a Lightmass lightmap material with an MRA AO channel, not a screen-space AO material.
- No SSAO, DFAO, or screen-space AO material ships in the paks (search for `SSAO`, `AmbientOcclusion`, `DFAO`, `ScreenSpace` returns only VFX and scope assets). If VALORANT uses SSAO it is an engine post-process setting, not package content. Verified for the mapped assets, provisional for the engine setting.
- KAY/O's 3P physics asset is `/Game/Characters/Grenadier/S0/3P/Models/TP_Grenadier_S0_Skelmesh_Physics`. It carries Capsule (Sphyl) bodies on `R_Shoulder` (radius 9 cm, length 24 cm) and `R_Elbow` (radius 8.25 cm, length 19 cm), and boxes on the forearm plates. This is a ragdoll asset, not a full shadow capsule set.
- Epic's Capsule Shadows documentation describes the mechanism that matches VALORANT's soft player shadow: a capsule representation from the Physics Asset, `Capsule Direct Shadow` for soft directional shadows, `Capsule Indirect Shadow` from precomputed lighting, and a subtle soft blob in open sky. Direct softness is driven by the directional light `Source Angle`; indirect directionality interpolates volume lighting samples. Only Capsule and Sphere bodies are used. On a Radeon 7870 at 1080p, 10 capsules cost 0.29 ms for one character and 0.05 ms for each additional character.
- The 1P character material carries `Dynamic Shadow Intensity` 0.55 (`FP_Base_Skin_V5_Vulcan_S0_MI_adjustableTint`), which is a self-shadow term for the arms. The 3P master material has no such parameter.

### Root cause

Two separate misses:

1. The static shadow map is fitted to the whole map at 4096, so a 100 m map gets about 2.5 cm per texel before filtering, and the 3 by 3 kernel blurs edges further. VALORANT uses cascaded shadow maps near the camera plus baked Lightmass AO, so wall bases and prop contacts read much darker and sharper at 1 m to 10 m.
2. There is no dynamic shadow path for agents at all. The map shadow is baked once at load, so adding agents to it is not possible without a second pass. The soft capsule shadow that grounds a VALORANT agent is missing entirely.

### Implementation plan

Files: `engine/render/src/static_map.cpp`, `engine/render/src/map_shader.inc`, `engine/render/agents/agent_renderer.cpp`, `engine/render/agents/agent_shader.inc`, `engine/render/src/module.cpp`, `apps/client/frame_loop.cpp`, `apps/client/settings.*`.

1. Cascaded sun shadow, behind `video.shadow_cascades` (default on):
   - Three cascades at 2048 by 2048 with split distances 8 m, 24 m, 60 m and a 10 percent blend.
   - Fit each cascade to the camera frustum slice with a 2 m margin.
   - Keep the existing 4096 full-map shadow as cascade 3 fallback when the switch is off.
   - Replace the 3 by 3 kernel in `map_shader.inc` with a 5 by 5 Poisson kernel, slope-scaled bias, and normal offset 0.03.
2. Screen-space ambient occlusion, behind `video.ssao` (default on):
   - Depth prepass at half resolution, then a horizon-based AO pass with 8 directions and 4 steps.
   - Radius 0.6 m, thickness 0.3 m, intensity 0.7, power 1.5, fade 60 m.
   - Composite in linear space before the ACES call in `map_shader.inc:373`.
   - This is the term that darkens wall and floor junctions without relying on the lightmap.
3. Agent capsule shadow, behind `video.agent_shadows` (default on):
   - Build a capsule set per agent from the ruleset capsule: body capsule radius 0.42, half height 0.98, plus a head capsule radius 0.12 centred at 1.62 m and a lower leg capsule radius 0.16 centred at 0.35 m. These are visual capsules, not collision.
   - Render into a 512 by 512 orthographic depth map per agent, fitted to the capsule bounds with 0.5 m margin. Reuse the static map PCF path with a 5 by 5 kernel and normal bias 0.02.
   - Softness: convert the directional light source angle to a penumbra width, `soft = tan(sourceAngle) * distance`, with a default source angle of 0.53 degrees for the sun. Clamp the PCF radius to 3 texels.
   - Composite the shadow into the agent lighting before ACES, and ground it with an indirect term of 0.35 times the ambient occlusion at the feet.
   - Fallback when shadows are off: a soft blob decal projected at the feet, 1.1 m diameter, opacity 0.35, 35 percent soft edge. This is the only path that runs on low settings.
4. Data: put capsule values and the fallback decal in `data/rulesets/upstream.json` under `lighting.agent_shadow`. No compiled constants.
5. Switch: `video.agent_shadows` A/B off, blob only, capsules.

### Done line

Captures at 1920x1080 and 2560x1440 on Ascent and Bind, same pose, with the switch off and on:

- Wall base and floor junction darkening is visible in the SSAO on capture and absent in the off capture.
- The opponent casts a soft contact shadow under the feet and legs in the capsule capture.
- No shadow acne, no peter-panning over 0.5 m, no cascade seam visible in a 10 m walk.
- Frame time increase is under 0.8 ms at 2560x1440 on the test machine.

## 2. KAY/O 3P head shader

### Verified asset chain

Checked against the installed VALORANT 13.09 packages on 2026-12-04. The earlier plan and captures below predate this trace. The current AimVal face uses `tools/agents/generate-kayo-face-atlas.mjs` and a quad in `engine/render/agents/agent_renderer.cpp`. The old idle capture shows its rectangle below the visor.

- Helmet: `Characters/Grenadier/S0/3P/Models/TP_Grenadier_S0_Skelmesh`. The local Grenadier body importer exists at commit `b2d8e64` on `t3/d5-rig-tint-captures`.
- Placement: `Shared/Comp_Grenadier_FaceTracking` calls `SpawnEmitterAttached` on the 3P cosmetic mesh at `Head`, with zero relative translation and rotation and unit scale. Read Blueprint bytecode with CUE4Parse `provider.ReadScriptData = true` to see the arguments. The enabled idle Cascade LOD supplies the mesh offset `(0, -4.5, 11)` cm and rotation distribution `(0.255, 0.5, -0.5)` turns. Preserve that local transform and the baked mesh UVs when checking the fit.
- Face surface: `VFX/Meshes/geo_faceExpressionMesh_03` for idle, fidget, ADS, ADS fire, hip fire, hit react and melee. The idle dispatch is `3P/Anims/TP_Grenadier_S0_Face_Idle` -> `AnimNotifyState_Grenadier_PlayFace` -> `VFX/ps_Idle_faceExpression_02` -> `VFX/Materials/m_faceExpressions_12` -> `VFX/Textures/tex_CSfaceExpression_07`. The 10 by 10 texture contains the nested triangle from the reference image. The common material `m_faceExpressions_flipbook` combines the flipbook with `tex_pixels_01` and its own emissive color and opacity logic.
- `VFX/CS` contains the character-select sequences and shares the visor mesh. `ps_CS_faceExpression_01` uses materials 21, 22, 23 and 26, and `ps_CS_idle_faceExpression` uses 27, 28, 30, 31 and 32. The `CS` prefix on a texture is insufficient to identify where it plays.

| Gameplay state | Particle system under VFX | Material suffix | Flipbook suffix | Columns x rows |
| --- | --- | --- | --- | --- |
| Idle | `ps_Idle_faceExpression_02` | 12 | 07 | 10 x 10 |
| ADS | `ps_ADS_faceExpression` | 10 | 06 | 4 x 4 |
| ADS fire | `ps_ADSfiring_faceExpression` | 13 | 08 | 4 x 4 |
| Hip fire | `ps_hipFire_faceExpression` | 14 | 09 | 8 x 5 |
| Hit react | `ps_hitReaction_faceExpression` | 15 | 10 | 5 x 5 |
| Melee | `ps_Melee_faceExpression` | 16 | 11 | 7 x 7 |
| Fidget | `ps_fidget_faceExpression` | 25 | `tex_fidget_face` | 1 x 1 |
| Downed | `ps_downed_faceExpression` | 29 | 12 | 5 x 6 |

The numbered textures use the prefix `tex_CSfaceExpression_`. `TP_Grenadier_S0_Face_Death` has no face notify. The downed particle is a separate state. The enabled idle emitter has a three-second particle life and sends the `Frames` and `GltichIntensity` distributions to the material. The clip duration, particle life and shader frame clock are separate values.

### Local renderer

AimVal loads the optional local body pack from `assets-local/content/agents/kayo.pack` and the face descriptor from `assets-local/agent-effects/kayo-face.json`. With no local assets it uses the stock body and leaves the old generated face out. The curved mesh uses UV1 for the flipbooks. The source visor offset and rotation go through the same Unreal coordinate conversion as weapon effects, followed by the retargeted head attachment. Idle, hip fire, ADS, ADS fire and hit reactions have independent textures and grids. Death hides the LED layer. The overlay uses the texture channels and source colors with a simplified pixel shader and frame clock.

Build the local pack with `node tools/agents/import-kayo-rig.cjs --work <body-exports> --out <staging>` and run `aimval_import --agent-rig <staging>` from the repo. The body importer uses the PSK and the three team textures in `actorx`, and the body GLB in `gltf`. Use `node tools/agents/stage-kayo-face.cjs <face-exports> assets-local` for the face. It resolves the animation, Cascade and material links from `json`, then stages the linked textures and mesh from `gltf`.

The third-person body samples the imported panel mask for its steady glow. First-person Duel arms keep their existing masked emission. Animated ability nanogel needs KAY/O ability events, which no-utility Duels do not emit.

### State before the placeholder

- `content/agents/kayo.pack` is the upstream AimLab-style agent, not the VALORANT Grenadier mesh. Its manifest has albedo and ORM JPGs, 8078 vertices, 7749 triangles, and 7 layout parts. It has no face mesh, no expression atlas, no head material, and no face animation.
- The 3P renderer draws the body only (`engine/render/agents/agent_renderer.cpp:334` to `:438`). The head is part of the single body material, so it renders as a smooth dark dome with no visor or expression.
- The pack format documents only `mesh.json` and `mesh.bin` for agents (`apps/import/agent_sources.cpp:179` to `:198`). There is no face attachment and no expression state in the renderer data.

### VALORANT reference

- Skeletal mesh `/Game/Characters/Grenadier/S0/3P/Models/TP_Grenadier_S0_Skelmesh` has 17355 vertices, 63468 indices, 130 joints, one material, and a `Head` bone.
- The face is a separate mesh particle, not a body material slot. The idle system `ps_Idle_faceExpression_02` uses `MaterialInstanceConstant m_faceExpressions_12` on `StaticMesh geo_faceExpressionMesh_03`, lifetime 3 s, and a dynamic parameter `GltichIntensity` (spelled that way in the asset) driven from 0 to 0.5 at 10 Hz.
- The hip fire system `ps_hipFire_faceExpression` uses `m_faceExpressions_14` on the same mesh, lifetime 1 s, glitch 0 to 0.2 at 10 Hz.
- The face atlas family is 1024 by 1024 `PF_DXT1`, one texture per expression:
  - `m_faceExpressions_10`: 4 by 4 atlas `tex_CSfaceExpression_06`, ColorA (2, 0, 10), ColorB (0, 3, 3), Fresnel (0, 0, 0.9), radial (0.3455, 0, 0.8).
  - `m_faceExpressions_12`: 10 by 10 atlas `tex_CSfaceExpression_07`, radius 0.3, radius gradient 0.4, ScaleUVByCenterA 0.6, OffsetU -0.015.
  - `m_faceExpressions_13`: 4 by 4 `tex_CSfaceExpression_08`.
  - `m_faceExpressions_14`: 5 by 8 `tex_CSfaceExpression_09`.
  - `m_faceExpressions_15`: 5 by 5 `tex_CSfaceExpression_10`.
  - `m_faceExpressions_16`: 7 by 7 `tex_CSfaceExpression_11`.
  - Single-frame ability faces: `m_faceExpressions_17` E, `_18` C, `_19` Q, `_20` X, each 1 by 1 with ColorA (1.5, 0, 50).
  - Idle variants: `m_faceExpressions_21` to `_23`, `_26` to `_28`, `_30` to `_32`, using 6 by 6 to 8 by 8 atlases and ColorA (5, 0, 10), ColorB (0, 2, 2), `GlitchShader` true.
- Material parent parameters (`m_faceExpressions_flipbook`): blend mode translucent, unlit, Rows 4, Columns 4, Radius 0.27, Hardness 0.5, GlitchAlpha 0.03, Fake Roughness 5, Fake Specular 0.1, RotateTime 0.25, Time 25, Distance 500, and an emissive intensity of 1.0 in the CS variant.
- Face animation clips also ship per state: `TP_Grenadier_S0_Face_Idle`, `_Fidget`, `_Firing`, `_ADS`, `_ADS_Firing`, `_HitReact`, `_Melee`, `_Death`.
- The team tint does not drive the face. The face colors are fixed magenta and cyan. The Glitched team color drives the body material through `Color Tint A` and `Emissive Brightness` 20 on 1P and 20/22 on 3P T2 (see section 5). Any team-colored head emission would be new behavior, not parity.

### Root cause

The face is a second renderable with its own unlit translucent material and a per-state flipbook. AimVal has no face mesh, no expression atlas, no state machine, and no second pass. The head cannot be turned on by a parameter because there is nothing to turn on.

### Implementation plan

Files: `tools/skins/extract/Program.cs`, a new `tools/agents/extract-kayo-face.ps1`, `tools/agents/import-kayo-face.cjs`, `engine/render/agents/agent_data.*`, `engine/render/agents/agent_renderer.cpp`, `engine/render/agents/agent_shader.inc`, `data/render/agents/kayo-face.json`.

1. Extract with the existing CUE4Parse tool:
   - `TP_Grenadier_S0_Skelmesh`, `geo_faceExpressionMesh_01` and `_03`.
   - `tex_CSfaceExpression_06` to `_12`, `tex_idle_faceExpression`, `tex_fidget_face`, `tex_C_face`, `tex_Q_face`, `tex_E_face`, `tex_X_face_new`, `tex_faceExpressions_pulse`.
   - Face materials `m_faceExpressions_10` to `_32` and the two parent materials.
2. Extend the agent pack with a `face` blob pair:
   - `face.json`: mesh offsets, atlas name, rows, columns, frame count, lifetime, glitch curve, material colors.
   - `face.bin`: the face quad vertices and UVs, in the Head bone space.
   - Atlas images as pack images, 1024 by 1024 BC1 with an alpha source if the pack supports it.
3. Add a face pass in `agent_renderer.cpp` after the body draw:
   - Bind the face mesh to the `Head` bone, offset from the head joint by the exported local transform.
   - Draw unlit, two-sided, alpha blended, depth test on, depth write off.
   - Sample the atlas with `uv = (frameUV + localUV / float2(columns, rows))`, where `frameUV = float2(frame % columns, frame / columns) / float2(columns, rows)`.
   - Drive the frame from a state clock: idle 10 by 10 at 12 frames per second, firing 4 by 4 at 24 fps, ADS 4 by 4 at 12 fps, hit react one shot at 24 fps, death one shot at 12 fps.
4. State machine in `agent_data.cpp`, keyed off the existing gait and weapon state:
   - Idle, walk and run use the idle atlas.
   - Fire and ADS firing use the fire atlas for 0.35 s.
   - ADS uses the ADS atlas while scoped.
   - Hit react triggers on a hit event and holds 0.2 s.
   - Death holds the death frame.
   - Ability faces (C, Q, E, X) are single frame overrides when the corresponding ability is active.
5. Glitch: add `GltichIntensity` as a shader constant driven by a 10 Hz noise curve in the range 0 to 0.5 for idle and 0 to 0.2 for fire. Apply as a UV jitter of `glitch * 0.015` on U and V.
6. Switch: `agents.face_vfx` A/B off and on.

### Done line

Captures at 2560x1440 of the opponent at 3 m under each of the four states: idle, firing, ADS, death. The face is visible, changes between states, and does not z-fight with the head. An A/B capture with `agents.face_vfx` off shows the blank dome for comparison.

## 3. Proper 1P KAY/O arms model

### Forearm glow and nanogel

AimVal's optional 1P Duel arms already emit through a UV0 mask derived from the team texture. The 3P agent shader on the current checkout derives the glow mask from albedo green. Use the imported Grenadier material inputs for the baseline panels on both views. The source T2 Vulcan materials set `Emissive Brightness` to 20 in both 1P variants and 20 and 22 in the 3P variants. The exact source mask composition still needs a parent-material check.

The moving nanogel is an additional mesh effect. In VALORANT 13.09, `FXC_CharacterSelect_Grenadier` attaches `VFX/CS/ps_nanogel_L_3P` to `L_Elbow` and `ps_nanogel_R_3P` to `R_Elbow`. Both have a `geo_R_forearmGel_03` mesh and use `mi_nanogel_forearm_R`, which inherits `m_nanogel_01`. Read each effect's own local transform.

For gameplay, start with the ability's FXC. `FXC_Grenadier_E_Equip_MaterialSwap` references four distinct nanogel systems in `VFX/Ability_E`, with the left and right systems on the matching elbow for each perspective. The Q equip FXC uses `L_Elbow_Gren_Twst2` in 1P and `L_Elbow` in 3P. Preserve these view-specific attachments and event timing. For a no-utility Duel, the baseline panels cover the ordinary arm glow.

### Current state

- `content/viewmodels` has Chamber, Jett, and Neon arm packs. The default `viewmodel.pack` uses `aim-viewmodel/arms.png` and the shared 104-bone arm rig. The D4 capture shows the red and pink Phoenix arms (`captures/d4/kayo-red-yellow.png`).
- The 1P tint path is generic. `engine/render/viewmodel/shader.inc:159` to `:163` lerps the entire arm albedo toward `color.rgb * armTint.rgb * 1.4` at 0.45 weight, and `:234` to `:236` adds a rim tint. `engine/render/viewmodel/viewmodel.cpp:1229` to `:1232` and `:1277` to `:1280` feed the KAY/O team color into `arm_tint`. On KAY/O arms this would tint the hand and sleeve albedo as well as the emissive panels.
- The viewmodel pack format has no team mask texture and no per-material UV mask.

### VALORANT reference

- `/Game/Characters/Grenadier/S0/1P/Models/FP_Grenadier_S0_Skelmesh` has 12522 vertices, 55374 indices (18458 triangles), 128 joints, 8 UV sets, and one material.
- The skeleton contains every one of AimVal's 104 arm bones by name. The extra 24 bones are KAY/O hardware: `R/L_ShoulderPiston`, `R/L_Elbow_Gren_Twst2`, `R/L_Elbow_Gren_Twst3`, `R/L_Inner_ForearmPlate_Base`, `R/L_Inner_ForearmPlate_Elbow`, `R/L_Inner_ForearmPlate`, `R/L_Outer_ForearmPlate_Base`, `R/L_Outer_ForearmPlate_Elbow`, `R/L_Outer_ForearmPlate`, `R/L_ElbowPlate`, `R/L_Inner_ForearmPiston`, `R/L_Outer_ForearmPiston`, and `R_KnifeCartridge`.
- Textures: `FP_Grenadier_S0_DF`, `_MRAE`, `_NM` (2048), and `FP_Grenadier_S0_Team_Mask` (2048, non-sRGB, BC3). The team mask is a flat RGB region ID, not a soft gradient.
- Team material: `/Game/Characters/Grenadier/S0/1P/Materials/TeamColors/FP_Grenadier_S0_Vulcan_T2_P1_MI` and `_P2_MI`. Yellow uses T2. 1P T2 values: `Color Tint A` (0.72549, 0.592157, 0.039216), `Emissive Brightness` 20.0, `Skin Intensity` 0.1, `Color ID Tint` = `FP_Grenadier_S0_Team_Mask`, Albedo = `FP_Grenadier_S0_Team01_P1_DF`, MRAE = `_P1_MRAE`, Normal = `_P1_NM`.
- The 1P material has `Fresnel Intensity` 0.0 and `Dynamic Shadow Intensity` 0.55. Team tint is not an albedo multiply.

### Root cause

AimVal has no KAY/O arms pack, so the fallback is the default Phoenix arms. When the KAY/O tint is applied, the only tint path available is the albedo multiply built for a generic team rim. There is no mask texture and no shader branch that tints only the emissive mask.

### Implementation plan

Files: `tools/agents/extract-kayo-arms.ps1`, `tools/agents/import-kayo-arms.cjs`, `engine/render/viewmodel/shader.inc`, `engine/render/viewmodel/viewmodel.cpp`, `engine/render/viewmodel/viewmodel.hpp`, `data/render/viewmodel-graphs.json`.

1. Extract the FP mesh, the three 2048 textures, and the team mask. Convert the FP mesh with the existing glTF to pack path used by `chamber-player-arms.pack`.
2. Build `content/viewmodels/kayo-player-arms.pack` with:
   - `aim-viewmodel/kayo-player-arms.json`: the same shape as `chamber-player-arms.json`, with `arms` geometry, 128-bone skeleton, bind pose, and `texture`.
   - `kayo-player-arms.bin`, `kayo-player-arms.png` (DF atlas), `kayo-player-arms-normal.png`, `kayo-player-arms-orm.png`, `kayo-player-arms-mask.png`.
   - `armMask` uses UV0. Front and top mask renders use varying coordinates on UV0 and constant coordinates on UV1 through UV7.
3. Retarget: load the 128-bone skeleton, map the 104 shared names to the existing animation clips by name, and hold the 24 hardware bones at bind pose. If the elbow pistons need motion, add a one-bone look-at from the forearm plate to the elbow twist, but do not retarget the gun clips.
4. Shader:
   - Add `Texture2D armMask : register(t7);` and `float4 armMaskInfo;` (x = mask channel, y = mask strength, z/w unused).
   - Sample the packed mask on UV0 and apply the team color only to the emissive contribution. The packed red channel carries the inverse alpha of the source Team Mask.
   - Keep `emitTint` for the emissive texture path (`:231`, `:265`) but multiply it by `mask` as well.
   - Remove the generic `armRim` tint at `:234` to `:236` when `armMaskInfo.y > 0`, or gate it behind a separate switch.
5. Data: add `teamMask` and `teamMaskChannel` to the arms material spec in the pack, and a `kayo_arms` entry in `data/render/viewmodel-graphs.json` that points at the new pack.
6. Switch: `viewmodel.kayo_arms` A/B default arms and KAY/O arms.

### Done line

Captures at 2560x1440 of the 1P arms with all 8 tints, idle, fire, and reload. The hand and sleeve albedo keep the KAY/O dark base and only the intended panels change color. A mask-off capture shows the same arms with no team tint. The 24 hardware bones do not collapse or stretch.

## 4. Bottom middle HUD ability bar

### Current state

- `apps/client/ingame_hud.cpp:491` to `:501`: the row uses a 108 px slot pitch, 96 by 20 charge bars, `charge_top = height - 86`, `icon_cy = height - 111`, and `bar_bottom = height - 30`.
- The ability icon is 45 px (`:562`), the key label is 10 pt at `height - 49` (`:703`), and the ultimate pips are at `height - 64` (`:689`).
- At 1920x1080 that puts the icon centre at y = 969 and the key label at y = 1031, with 49 px of empty space below the label.

### VALORANT reference

From the shipped UMG widgets at 1920x1080:

- `Widget_AbilityHUD_Default` root slot: anchor (0.5, 1.0), alignment (0.5, 1.0), offsets Left 13, Top 3.111, width 821.6, height 152.386. The container bottom bleeds 3.111 px below the screen.
- `SizeBox_4` is 512 by 128, bottom aligned inside the container. The backing images are 512 by 128.
- `Widget_Ability_Standard`: `SizeBox_1` is 93 by 166, anchor (0.5, 1.0), alignment (0.5, 1.0), with a 20 px separator spacer. Effective pitch is 113 px, not 108.
- `Widget_Ability_Element_Icon`: `IconSizeBox` is 45 by 45, `AbilityIcon` brush image size 64 by 64, progress bar 128 by 128.
- `Widget_Ability_Element_ChargeStandard`: background image 96 by 20, plus a 12 px ultimate pip box, so the charge block is 20 px visible plus 12 px pips.
- `Widget_Ability_Element_Key`: `KeyText` font 10 pt, centred, with 2 px padding on all sides.
- Derived vertical stack with the icon above the charge bar and the key label below it: icon centre about 62 px above the bottom (y = 1018), charge top about 38 px above (y = 1042), key label centre about 14 px above (y = 1066). This is derived from the widget sizes and the 3.111 px container bleed, so it is provisional to one capture, but the icon and charge values are fixed by the widget sizes.

Current AimVal against that reference:

| Item | AimVal 1080 | VALORANT 1080 | Delta |
|---|---|---|---|
| Icon centre | 969 | 1018 | 49 too high |
| Charge top | 994 | 1042 | 48 too high |
| Key label centre | 1031 | 1066 | 35 too high |
| Slot pitch | 108 | 113 | 5 too narrow |
| Slot width | 108 | 93 | 15 too wide |
| Icon size | 45 | 45 | match |
| Charge bar | 96 by 20 | 96 by 20 | match |

### Root cause

The row was laid out from a hand-tuned 108 px pitch and a 111 px icon lift instead of the shipped widget offsets. The icon size and charge size already match, so only the vertical offsets, pitch, and slot width are wrong.

### Implementation plan

File: `apps/client/ingame_hud.cpp`.

Replace the constants at `:494` to `:501` and `:683` with a single layout block:

```
const float hud_scale = height / 1080.f;
const float ability_pitch = 113.f * hud_scale;
const float ability_slot = 93.f * hud_scale;
const float ability_icon = 45.f * hud_scale;
const float charge_w = 96.f * hud_scale;
const float charge_h = 20.f * hud_scale;
const float icon_cy = height - 62.f * hud_scale;
const float charge_top = height - 38.f * hud_scale;
const float key_cy = height - 14.f * hud_scale;
const float row_left = width * 0.5f - 226.f * hud_scale;
```

- Use `ability_pitch` for `slot_cx` in both the icon pass (`:552`) and the label pass (`:683`).
- Use `ability_slot` for the separator width and charge ornament width.
- Draw the icon at `icon_cy`, the charge bar at `charge_top`, and the key label at `key_cy`.
- Keep the current `scale = height / 1080` for all HUD elements; this is the same factor.
- At 2560x1440 the derived values are: pitch 150.67, slot 124, icon 60, charge 128 by 26.67, icon centre 1357.3, charge top 1389.3, key centre 1421.3.

### Done line

Captures at 1920x1080 and 2560x1440 with a KAY/O ability set visible. The icon centre, charge top, and key label measure within 2 px of the table above. A pixel ruler overlay in the capture tool records the four y values. A/B switch `hud.ability_layout` keeps the old constants for one capture.

## 5. Yellow enemy outline color

### Current state

- `data/render/kayo-tints.json:137` to `:153` stores Yellow (Deuteranopia) and Yellow (Protanopia) as linear `[0.348958, 0.19019, 0.011042]` with hex `#A0791B`, taken from `TeamColorCollection.Yellow`.
- `engine/render/agents/agent_renderer.cpp:413` to `:423` copies that linear value into `outline_rgb` for the selected highlight. The same code passes the team tint into `team_tint` for the body.
- `engine/render/agents/agent_shader.inc:136` to `:138` selects `outlineRgb.rgb` when it is non-zero and does `color = lerp(color, highlight, alpha)` after the ACES call (`:125`) and before the sRGB encode (`:140`). There is no HDR gain and no pre-tonemap addition.
- In `captures/d4/kayo-red-yellow.png` the outline is a dark olive, which is the direct sRGB of (0.349, 0.190, 0.011).

### VALORANT reference

- `/Game/VFX/ShaderPreset_Function/TeamColorCollection` stores linear vectors and displays them through an sRGB hex: Red (1.0, 0.1, 0.1) `#FF5959`, Green (0.036827, 0.135417, 0.043264) `#36673A`, Yellow (0.348958, 0.19019, 0.011042) `#A0791B`, Purple (0.42, 0.07, 0.7) `#AE4BDA`. The stored floats are linear, and the hex is the sRGB display. Verified.
- The character master material `/Game/Characters/_Core/3P/Materials/3P_Character_Mat_V5` exposes `Fresnel Enemy Tint`, `Fresnel Ally Tint`, `Fresnel Tint`, `Fresnel Intensity`, `Fresnel Close/Far Distance`, `Fresnel Close/Far Brightness Adjustment`, `Fresnel Blend Intensity`, and `Fresnel Enemy/Ally Offset`. The base instance `TP_Base_V5_S0_MI` sets `Fresnel Far Brightness Adjustment` 6.0 and `Brightness Max Value` 2.75. The tint is a material fresnel input with a gain, not a final UI color.
- KAY/O body materials use `Emissive Brightness` 20 on 1P and 20/22 on 3P T2. The team tint is applied through `Color Tint A` on the emissive mask.
- The shader already has a bright yellow fallback at `agent_shader.inc:137`: `float3(1, .838799, .00091)`, which is `#FFEC03` after the sRGB encode. That value is the visual target the tint path replaced.

### Root cause

The yellow value is a linear olive tint meant to be multiplied by a material fresnel gain and tonemapped. AimVal uses it as the final linear color after ACES, so the output is exactly sRGB of the olive, with no intensity. There is no double-gamma bug: the source floats are linear and the final encode is correct. The bug is the missing gain and the wrong stage.

### Exact math

For a linear tint `c` and fresnel alpha `a`, the VALORANT-like result is:

```
out_linear = tonemap(scene_linear + c * gain * a)
out_srgb = srgb(out_linear)
```

With `c = (0.348958, 0.19019, 0.011042)` and the base material gain 6.0, the expected sRGB at full alpha is `#F7E795` (0.969, 0.906, 0.583). At gain 4 it is `#F0DA73`; at gain 8 it is `#FAEEAB`. The ACES curve desaturates the bright olive toward pastel, which is why the gain alone does not produce a vivid lemon.

The vivid yellow the shader fallback uses is the linear value `(1.0, 0.838799, 0.00091)`, which encodes to `#FFEC03` at full alpha. Use that as the Yellow (Deuteranopia) and Yellow (Protanopia) final color, and keep `#A0791B` only as the source tint for the body material.

### Implementation plan

Files: `data/render/kayo-tints.json`, `engine/render/agents/kayo_tints.hpp`, `engine/render/agents/kayo_tints.cpp`, `engine/render/agents/agent_renderer.cpp`, `engine/render/agents/agent_shader.inc`.

1. Add a `highlightLinear` field to each enemy highlight entry. For Red use `[1, 0.1, 0.1]`, Purple `[0.42, 0.07, 0.7]`, Yellow `[1.0, 0.838799, 0.00091]`. Keep `sourceLinear` with the TeamColorCollection value for traceability.
2. Change `EnemyHighlightOption` to load `highlightLinear` and set `outline_rgb` from it. Keep a switch `render.yellow_outline_hdr` that selects the source olive with gain 6.0 for an A/B capture.
3. In `agent_shader.inc`, move the highlight add before ACES when the HDR switch is on:
   ```
   if (outlineRgb.w > 0) {
       color += outlineRgb.rgb * saturate(alpha) * outlineGain; // pre-ACES
   }
   ```
   and keep the post-ACES lerp for the exact-color path. `outlineGain` goes in `actorOptions.w` or a new constant.
4. Add a `highlightGain` field to the JSON, default 1.0 for the exact path and 6.0 for the HDR path.
5. Do not change the team tint path. The body tint stays `Color Tint A` with `Emissive Brightness` 20/22.

### Done line

A capture of `kayo-red-yellow.png` and the Yellow (Protanopia) variant at 2560x1440. The outline samples at full alpha are within 8/255 per channel of `#FFEC03` in the exact path, and the HDR path is visually yellow without olive. A colour picker log in the capture folder records the sampled RGB at three outline pixels.

## 6. In-map VFX and missing map material channels

### Current state

- The rejected Bind sand and steam and Plummet emissive registrations are disabled for repacked maps. The sidecar parser and Map effects control remain available. The replacement pass and packaged motion and material checks are open.
- The map importer reads base color, normal, metallic-roughness, occlusion, and emissive from glTF (`engine/assets/src/gltf.cpp:440` to `:469`), and `apps/import/sources.cpp:168` to `:208` packs every map image it finds. The channels are not stripped by the importer in principle.
- The upstream map GLBs do not ship normal, metallic-roughness, or emissive textures. Measured across all 11 maps:

| Map | Materials | Base colour | Occlusion | Normal | Metallic-roughness | Emissive texture | Emissive factor |
|---|---|---|---|---|---|---|---|
| ascent | 662 | 656 | 630 | 0 | 0 | 0 | 3 |
| bonsai | 707 | 691 | 663 | 0 | 0 | 0 | 5 |
| duality (Bind) | 560 | 556 | 514 | 0 | 0 | 0 | 96 |
| jam | 369 | 366 | 251 | 0 | 0 | 0 | 90 |
| juliett | 862 | 860 | 802 | 0 | 0 | 0 | 99 |
| pitt | 557 | 556 | 0 | 0 | 0 | 0 | 0 |
| plummet | 464 | 418 | 375 | 0 | 0 | 0 | 11 |
| port | 422 | 416 | 0 | 0 | 0 | 0 | 0 |
| rook | 446 | 431 | 381 | 0 | 0 | 0 | 7 |
| triad | 520 | 519 | 496 | 0 | 0 | 0 | 0 |

- The map shader adds only the material emissive factor on baked maps: `rgb += color.rgb * emissive.rgb` at `engine/render/src/map_shader.inc:344`. It never samples the emission texture when a lightmap atlas exists. The emission texture path at `:366` to `:371` only runs when `lightmap.x <= 0`, which is never true for a shipped map.
- The map shader has no UV scroll, panner, flipbook, or particle path. `engine/render/vfx` is a viewmodel/world VFX system for weapon skins, not a map ambience system.
- The map pack format has no VFX manifest and no per-material panner state.

### VALORANT reference

Radianite crate, Plummet:

- `/Game/Environment/Plummet/Props/Crates/Radianite_01/PLUM_Props_Crates_Radianite_01_MI` has parent `M_Master_V5`, textures `_DF` 1024 BC1, `_DFLow` 1024, `_MRA` 1024 BC1 masks (sRGB false), `_NM` 1024, and the switch `Use Alternative Diffuse on Low` true.
- The crystal `/Game/Environment/Plummet/Props/Crates/Radianite_01/PLUM_Props_Crates_RadianiteCrystal_01_MI` has parent `M_Radianite_Emerald_01` with Metallic 0.5, Roughness 0.4, Specular 5.0, Sparkle UV Scale 2.4, Sparkle Intensity 0.8, Normal Intensity 0.0, cloud colors `(0, 0.237776, 0.24)` and `(0.209088, 0.829452, 1.0)`, specular highlight color `(0, 2.0, 1.5)`, and sparkle color `(0, 1.0, 0.281819)`. The cloud and highlight values exceed 1.0, so the glow is an HDR emissive and specular response, not a diffuse color.
- Other maps use the same family: `/Game/Environment/Asset/Props/Pipe/7/Pipe_7_RadianiteTube*`, `/Game/Environment/Duality/VFX/Reactor/Materials/Radianite_Rock*`, and `/Game/Environment/Infinity/WorldMaterials/Lighting/MAT_RadianiteEmissive`.

Bind ambience:

- Blowing sand: `/Game/Environment/Duality/VFX/BlowingSand/MI_BlowingSand_BSite` has parent `0_BlowingSand`, unlit, two-sided, translucent grey transmittance, mesh particles. Parameters: Emissive Intensity 1.116712, Fresnel Power 0.587029, ScaleX 2.194225, ScaleY 0.637189, Sand Base Opacity 0.1, Sand1 Scale (0.544611, 0.78975), Sand1 Speed (0.0, 0.35), Sand2 Scale (0.35, 2.015345), Sand2 Speed (0.1, 0.65), World Position Offset from -30 to 2, WPO damping -0.65, dark color `(0.698, 0.321798, 0.149372)`, light color `(0.18, 0.1332, 0.0936)`, texture `T_SandPuffs`.
- The 24 placement instances `MI_BlowingSand_AttackerSpawn*`, `_BSite*`, `_BLong*`, `_Fountain*`, `_DefSpawn*` and the 11 systems `PS_Sand_*` define where the cards sit and how they move.
- Vent steam: `/Game/Environment/Duality/VFX/VentSmoke/Mats/0_SmallTrails` is unlit, two-sided, translucent, with two scrolling alpha layers: Alpha1 U speed 0.09, V speed 0.0, scales (0.1, 0.7); Alpha2 U speed 0.0, V speed 0.2, scales (0.42, 0.5); VMaskStrength 15, VMaskPower 0.45, Second Color Multiply 2.8, depth fade 10, dissolve speed U -0.2 and V 0.4, dissolve scale U 0.95 and V 0.8, dissolve low 0.0 and high 0.1. Textures `SmokeGradient_TFX`, `VentSmoke_Mask`, `Wraith_Dissolve`.
- Refinery trails: `/Game/Environment/Duality/VFX/RefineryTrails/Mats/0_TowerTrails` and `TowerSmallTrail_1..6`, with 7 meshes and a trail texture.

### Root cause

Three separate gaps:

1. The source is diffuse and AO only. The normal, MRA, and emissive channels are absent from the upstream GLBs, so the importer cannot pack them. This is a content gap, not a bug in `sources.cpp`.
2. The map shader ignores emissive textures on any baked map, so even a future emissive atlas would not show.
3. There is no map VFX format or renderer. Bind's sand and steam are particle systems with scrolling textures and world position offset; AimVal has no equivalent.

### Implementation plan

Files: `tools/map/extract-valorant-materials.cjs` (new), `tools/map/build-map-sidecar.cjs` (new), `engine/assets/include/av/assets/scene.hpp`, `engine/assets/src/gltf.cpp`, `engine/assets/src/pack.cpp`, `engine/render/src/static_map.cpp`, `engine/render/src/map_shader.inc`, `engine/render/src/map_vfx.*` (new), `apps/import/sources.cpp`.

1. Add an optional map sidecar `<map>.visual.json` with:
   ```
   { "materials": [ { "name": "Crate_0_Wood_MI",
                      "normal": "ascent.normal.0.png",
                      "mra": "ascent.mra.0.png",
                      "emissive": "ascent.emissive.0.png",
                      "emissiveGain": 2.0,
                      "roughness": 0.6, "metallic": 0.0,
                      "panner": [ { "map": "emissive", "u": 0.02, "v": 0.0 } ] } ],
     "vfx": [ { "kind": "particle", "system": "duality.sand.bsite",
                "position": [0, 0, 0], "size": [8, 0, 20], "rate": 40 } ] }
   ```
   The importer merges the sidecar into the material extras and copies the images.
2. Shader:
   - Always sample the emission texture when `flags.x & 16`, regardless of `lightmap.x`, and add it before ACES with `emissiveGain`.
   - Add a `panner` constant: `float4 scroll[4]` with U and V speed, and add `scroll[index].xy * time` to the UV before sampling.
   - Add `time` to the frame constant.
   - Do not flatten normal or MRA when present: the `valorant_light` path already samples `properties.gb` and normals. Force `flags[2]` PBR on for materials with a normal or MRA texture instead of requiring the `aimvalPbr` extra.
3. Map VFX:
   - Load the `vfx` array from the sidecar into a `MapVfxSystem`.
   - Support two primitives first: a scrolling card quad and a mesh particle with WPO, both unlit, two-sided, depth-faded, sorted after the map.
   - Port the two Bind systems as data: sand cards with the speeds and scales above, vent steam with the two alpha layers and depth fade.
   - Add `video.map_vfx` and a density slider in Video settings.
4. Content:
   - Extract the Bind sand and steam textures and the Radianite crate DF/MRA/NM/emissive from the paks.
   - Add the sidecar entries for Bind first, then Radianite crates on Plummet, then the emissive monitors on Bonsai and Duality.
5. Tests: a pack round trip with a panner, a shader compile test, and a capture A/B with `video.map_vfx` off and on.

### Done line

Captures at 2560x1440 on Bind (B site and vent corridor) and Plummet (radianite crate area):

- The crate crystal shows an HDR glow and a specular highlight that reads brighter than the diffuse.
- Sand cards and vent steam are visible and move over a 3 s capture strip.
- Normal response on a wall shows brick relief under the sun at a grazing angle.
- `video.map_vfx` off shows the old flat frame for comparison.
- The map pack grows by less than 8 MB for Bind and less than 4 MB for Plummet.

## Verification and open items

- All pak paths and numeric values in sections 2, 3, 5, and 6 were read from the installed VALORANT paks on 2026-12-04 with `tools/skins/extract` and the FModel mappings `VALORANT_13.09_zs.usmap`.
- The UMG numbers in section 4 come from the shipped widget exports `Widget_AbilityHUD_Default`, `Widget_Ability_Standard`, `Widget_Ability_Element_Icon`, `Widget_Ability_Element_ChargeStandard`, and `Widget_Ability_Element_Key`.
- The exact yellow target `#FFEC03` is provisional to one live capture. The HDR gain 6.0 comes from the shipped base material and is the fallback if the flat target looks too lemon.
- The capsule shadow model is provisional. The paks confirm the physics capsules and the absence of a blob decal, but only a live capture can confirm whether VALORANT uses capsule direct, capsule indirect, or both on agents.
- The ability label y = 1066 is derived from the widget stack and the container bleed. Confirm it with one 1920x1080 capture before locking it.
