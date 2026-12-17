---
name: valorant-ue-vfx
description: Code-verified pipeline for importing Valorant FModel skins, animations, materials, and UE Cascade/Niagara VFX into AimVal.
---

# Valorant Skin & UE VFX Porting

## Mandatory Pipeline

0. **Look the skin up in the asset index** (`docs/ASSET_INDEX.md`), never guess codenames or folders:
   `python tools/asset_index/assetdb.py skin <display name>` gives codename, levels, chromas, overrides and every
   FXC, particle system, mesh, montage and sound; `python tools/asset_index/fxsummary.py <package>` gives attach
   bones, offsets, notifies and emitter modules; `assetdb.py plan <skin> --out f.txt` gives the export regex.
1. **Inspect FModel JSONs first (never read raw multi-thousand-line JSONs):**
   ```powershell
   python tools/fmodel_inspect.py <json_or_skin_dir>
   ```
2. **Extract assets to `assets-local/_work/<name>/`** (never commit Riot assets to Git):
   Run `node tools/game-guard.mjs` first; stop if VALORANT is running. Use `tools/skins/extract/Extract.exe` (`list`, `json`, `export <regex> <dir> actorx|gltf|ue`, `sounds <regex> <dir>`).
3. **Map meshes, skeletons, and animations:**
   Run `node tools/skins/import-skin.cjs --profile <name>` (profiles in `tools/skins/profiles/`) or `tools/skins/import-demonstone-vandal.cjs`.
   - Skeleton positions mirror `Y` (`S = diag(1, -1, 1)`).
   - `Muzzle` falls back to `MuzzlePoint` via `av::vfx::find_effect_bone`.
   - `_Cosmetic` gun clips carry all gun bones; list looping idle-only bones (e.g. `DS_Orb`, `DS_Turbine_Inner`) in `idleBones`.
   - Static attachments (e.g. `Reflex`) bind in bone-local frame; pack `_UE_COLOR_0` (`vertexColor: true`) and `TEXCOORD_1` (`uv1: true`) when shaders read them.
4. **Map textures and material uniforms:**
   - `color` (`_DF`): sRGB.
   - `normal` (`_NM`): DirectX `-Y` normal map, set `normalScaleY: -1`.
   - `orm` (`_MRS` / `_AEM` / `_MA` channel packing): linear, no gamma! `R = AO (AEM.R)`, `G = Roughness (MRS.G)`, `B = Metalness (MRS.R)`.
   - Body emissives: `AEM.G` (Kuronami/Prelude body) or `AEM.B` (Kuronami crystal seams).
   - VFX masks ending in `-orm.png`: keep raw encoded bytes; set `"srgb": true` on a `Layer` or `distort` when Unreal's `Texture2D` has `SRGB = true`.
5. **Wire VFX in `data/skins/<family>.vfx.json` and register in `data/skins/registry.json`:**
   - Golden template: `data/skins/prelude-chaos-vandal.vfx.json` (plus `tools/skins/profiles/ninja.json`).
   - Rebuild or copy `data/skins/` into `build/dev/apps/client/data/skins/` before capturing (`aimval_import.exe --viewmodel <id>`).
6. **Compile, test, and capture:**
   ```powershell
   cmake --build --preset dev
   build/dev/apps/tests/aimval_tests.exe -tc="*vfx*,*registry*,*skin*,*Kuronami*,*Prelude ADS*"
   build/dev/apps/client/aimval-engine.exe --shot ascent 0 --viewmodel <id> --state idle|fire|ads|equip|reload|inspect --out <png>
   ```

## Unreal -> AimVal Math Conversions

- **Coordinates & scale:** Unreal uses left-handed centimeters (`X` forward, `Y` right, `Z` up). AimVal's gun skeleton mirrors `Y` (`S = diag(1, -1, 1)`). Placement in bone frame (`av::vfx::local_matrix`): `T(S * location) * (S * unreal_rotator(roll, pitch, yaw) * S) * diag(size)`.
- **Rotations:** `location` is cm; `rotation` is `[roll, pitch, yaw]` degrees; Cascade `MeshRotation` is stored in **turns** (multiply by `360` for descriptor degrees). `Layer.rotate` is in **turns** about `(0.5, 0.5)`.
- **UVs & Addressing:** `UVScale` with `Scale Center = false` maps to `"center": false`. `UVPolar` maps planar UVs with `4 * dist` radius and mip-seam-free `SampleGrad` (`"polar": true`). `clamp: true` = Extend; `clip: true` = zero outside `[0, 1]`.
- **Gradients & Fresnel:** `gradient: [Mult, Power]` computes `pow(max(0, uv.y * Mult), Power)`. `fresnel: [Mult, Power]` with `fresnelSchlick: true` uses `0.96 * facing^5 + 0.04`.
- **LUTs & Iridescence:** `rampFloor: false` samples LUT directly (`Desaturation(lut, Saturation) * SaturationMultiplier`) without subtracting left-edge color.

## Verified C++ Structs & Shader Uniforms

From `engine/render/vfx/descriptor.hpp`:

```cpp
enum class Kind { mesh, sprite, beam };

struct ColorSpec {
    glm::vec3 rgb{1}; glm::vec3 low_rgb{0}; std::string lut; float exponent{1};
    std::string gradient; float gradient_scale{1}; float gradient_offset{0};
    float gradient_v{.5f}; float glow_intensity{0};
    float saturation{0}; float saturation_multiplier{1}; bool ramp_floor{true};
};

struct Layer {
    std::string texture; glm::vec2 scale{1}; glm::vec2 offset{0}; glm::vec2 scroll{0};
    float rotate{0}; float power{1}; float bias{0};
    bool multiply{true}; bool clamp{false}; bool clip{false}; bool center{true};
    bool srgb{false}; bool polar{false};
    glm::vec3 wave_x{0}; glm::vec3 wave_y{0};
    std::vector<glm::vec2> offset_curve;
};

struct Effect {
    std::string name; Kind kind{Kind::mesh}; std::string bone; std::string mesh;
    glm::vec3 location{0}; glm::vec3 rotation{0}; glm::vec3 size{1}; float alpha{1};
    bool texture_emission{}; std::vector<Layer> layers; DistortSpec distort;
    glm::vec2 fresnel{0}; bool fresnel_schlick{false}; glm::vec2 gradient{0};
    bool vertex_color{}; std::string cull;
    glm::vec4 radial{0}; glm::vec2 radial_shape{1, 1};
    glm::vec4 blades{0}; float blade_base{1}; TurbineSpec turbine; ColorSpec color;
    bool on_idle{}; bool on_fire{}; bool on_ads{}; bool on_equip{}; bool on_reload{}; bool on_inspect{};
    bool no_depth{}; float lifetime{}; float delay{};
    glm::vec2 fade_in{0}; glm::vec2 fade_out{0}; std::vector<glm::vec2> dissolve;
    glm::vec2 extent{1}; float pivot{0}; std::string axis; float jitter{0}; glm::vec2 flipbook{0};
};
```

Shader constant buffers:
- `engine/render/vfx/shader.inc` (`cbuffer Effect : register(b0)`): `world`, `projection`, `tint`, `mode` (`time, kind, layer_count, color_mode`), `shape`, `extent`, `axis`, `color_info`, `color_extra`, `camera`, `layer_a[3]`, `layer_b[3]`, `layer_op`, `layer_flags`, `layer_srgb`, `layer_polar`, `radial`, `radial_shape`, `layer_clamp`, `blades`, `turbine_a/b/c`, `layer_bias`, `wave_x`, `wave_y`, `distort`, `distort_info`, `bounds_min`, `bounds_span`, `emission`, `dissolve`. Textures: `layer0..2(t0..2)`, `ramp(t3)`, `distortMap(t4)`.
- `engine/render/viewmodel/shader.inc` (`cbuffer Model : register(b0)`): `bones[256]`, `projection`, `tint`, `material`, `emissive`, `glowMask`, `kuronami`, `viewTime`, `surface`, `iridescence`, `lightingFlags`, `armTint`, `armMaskInfo`. Textures: `colorMap(t0)`, `normalMap(t1)`, `ormMap(t2)`, `glowMap(t3)`, `iridescenceMask(t4)`, `iridescenceGradient(t5)`, `shadowMap(t6)`, `armMask(t7)`.

## Learned UE / VFX Rules

- Jade Sword (2026-12-07): its Blender export bakes weapon scale into blade-root anchor positions.
  Multiply camera-facing card extents, ribbon width and lift by the exported weapon-frame scale
  separately, since the shader expands those in view space.
- `ParticleModulePivotOffset` is baked by Cascade even when `bEnabled == false`; all other disabled modules are skipped (`tools/skins/lib/cascade.cjs`).
- Axis-locked sprites pointing down the barrel (`"axis": "x"`) must project `along` onto the camera plane in `vs_main` to avoid foreshortening (`engine/render/vfx/shader.inc`).
- FXC `ParticleSpawnRotationOffset` (`[-90, 0, 0]`) and `2.54` inch-to-cm `StartSize` on bind-pose glTF meshes can rotate/scale inspect ribbons off-screen; normalize per-system when `boneLocal` already puts vertices in gun space (`tools/skins/lib/ninja-mesh-vfx.cjs`).
- Ports of three.js meshes to D3D11 must set `FrontCounterClockwise = TRUE` on cull states: with the D3D default, "back cull" drops the front faces, and fresnel shaders then show the full rim on every pixel (Reyna orb solid pink, Iso orb white) (`apps/client/agent_world_fx.cpp`).
- three.js ShaderMaterials without `colorspace_fragment` write raw values; native targets are R8G8B8A8_UNORM, so port the colors as-is (no sRGB conversion).
- Sub-parts (`magazine`) with `groups` indexing into `skinMaterials` (`materialIndex >= 1`) and no `<part>Materials` must keep `gun_materials` even if `spec.texture` is present (`engine/render/viewmodel/viewmodel.cpp`).
- Studio drills (no map) call world effects with `depth == nullptr`; DrillDraw keeps its own depth buffer, so pass `drill_draw->depth_view()` or effects draw through walls (Iso shield through Kill Contract covers) (`apps/client/frame_loop.cpp`).
- three.js textures loaded with `imageOrientation: 'flipY'` have uv (0, 0) at the image's bottom-left: sample at `(u, 1 - v)` in D3D11, also for world-space tiled lookups and `gl_PointCoord` sprites (`apps/client/iso_arena_vfx.cpp`).
- Reflex sights (`engine/render/viewmodel/reflex_sight.cpp`): the device JSON uses `-1` as a "no value" sentinel, and a missing `dyn` means 1. The glow tonemaps after blending in an HDR layer, not per sprite. Housings need the 0.45 albedo lift and no sky reflection. Every reflex file must exist in `assets-local`, or the sight silently drops.
- Measure ADS alignment in the static ADS pose (`--shot ... --state ads`), never mid-transition. The Kuronami reticle samples `i.uv` unflipped (web uses flipY=false + repeat.y=-1).
- ADS gun kick and crosshair follow come from web adsMeshQ/adsKickCm and adsReticleQ (`Viewmodel::ads_reticle_direction()` -> `CrosshairInput::offset_x/y`), not from the hip recoil path.
- Skins whose gun mesh carries its own sight (Champions 2021) must hide the shared reflex housing, or it smears over the sight. Frameless skins (housing hidden) keep only the `Lens` hexagon; the wing/center rays float in the air without a housing.
- Non-MVP Champions packs still ship `championsOutline` materials; web shows the hull outline only on MVP, so zero their opacity by id (`viewmodel.cpp`).
- ADS during a draw (web OkAdunfX setEquipZoomBlocked + DXHU7cEs equipAdsWeight): block zoom only for the weapon's `readySeconds`, keep a held ADS, then cut the draw clip and ease the frozen draw pose out over 0.15 s with the ADS weight on the same smoothstep. Never wait for the skin's full draw clip (feels delayed).
- Map HD texture swaps (tools/map/hd-map-textures.mjs): the shipped FModel-map textures have the material's DiffuseColor / Layer Tint baked in (often exactly 2x-4x). A raw game texture needs a `tint` (old mean / new mean, linear) in the textureFixes entry, or metal pipes and trims go black.
- `<material>__VB` materials on `VLayer_*` meshes are layer B of a UE blend material (masked by vertex alpha). Upgrade them with that material's `Diffuse B`; its alpha (height) then breaks up the mask edge like UE does. Plaster `__VB` layers are flat colour (Blend To Flat), so their blotchy edges are a shader limit, not texture size.
