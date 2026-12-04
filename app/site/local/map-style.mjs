// map-style-v1 (23 Nov 2026): "Map textures" graphics setting, Normal | Flat. Saved per PC as
// localStorage 'aim-map-textures-v1' = 'flat' (anything else = Normal, the default: nothing changes).
//
// Flat: every solid map surface is drawn with its texture's average colour (the texture's last, 1x1 mip level),
// so no texture detail is read per pixel. Baked lighting, shadows, lamps, the gun, agents and bots are unchanged.
// See-through map materials (foliage, fences, decals: alphaTest or transparent) keep their textures so their
// shapes stay. Used by BiMsX6Xn.js: eF() (single-texture map materials) and tF()/gv() (texture-array batches).
// Read once per game start (map shaders are built once and cached), so a change applies after a restart.
export const MAP_TEXTURES_KEY = 'aim-map-textures-v1';
const FLAT_KEY_SUFFIX = '|aim-flat-map-v1';
const FLAT_MAP_FRAGMENT = '#ifdef USE_MAP\n\tdiffuseColor *= textureLod( map, vMapUv, 16.0 );\n#endif';
let flat = null;

export function readFlatMap(storage = globalThis.localStorage) {
  if (flat === null) { try { flat = storage?.getItem(MAP_TEXTURES_KEY) === 'flat'; } catch { flat = false; } }
  return flat;
}

// For a single-texture map material: sample only the 1x1 mip in Flat. The program cache key keeps the material's
// own key (computed with its own onBeforeCompile, as three.js does) plus a Flat suffix.
export function flattenMapMaterial(material) {
  if (!readFlatMap() || !material || !material.map || material.transparent || material.alphaTest > 0) return material;
  const inner = material.onBeforeCompile, innerKey = material.customProgramCacheKey;
  material.onBeforeCompile = function (shader, renderer) {
    inner?.call(this, shader, renderer);
    if (!shader.fragmentShader.includes('#include <map_fragment>')) throw new Error('flat map: map_fragment anchor missing');
    shader.fragmentShader = shader.fragmentShader.replace('#include <map_fragment>', FLAT_MAP_FRAGMENT);
  };
  material.customProgramCacheKey = function () {
    const wrapper = this.onBeforeCompile; this.onBeforeCompile = inner || (() => {});
    try { return innerKey.call(this) + FLAT_KEY_SUFFIX; } finally { this.onBeforeCompile = wrapper; }
  };
  material.needsUpdate = true;
  return material;
}

// For a texture-array batch material (its template's alpha decides): true when it should be drawn flat.
export function flatArrayMaterial(material) {
  return readFlatMap() && !(material.alphaTest > 0) && !material.transparent;
}
