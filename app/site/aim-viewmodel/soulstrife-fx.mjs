// Soulstrife Scythe: material fix + a simple "alive" effect (2 Dec 2026, our own reconstruction, not the game's material).
//  - The body read black: full metalness reflected the viewmodel's dark built-in environment, and on maps the game's ACES
//    tone mapping crushed it further. Metalness is lowered and the scythe's materials skip tone mapping, so the grey
//    gunmetal albedo shows (as in the reference video).
//  - Alive: the existing edge-glow (emissive) mask breathes with slow scrolling smoke noise and a gentle pulse, plus a
//    faint pale rim where that smoke is. Kept dim on purpose (user: "not too shiny, just a bit").
// Loaded through aim-viewmodel/skin-fx.mjs from the manifest's "skinFx" entry.
import { RepeatWrapping, LinearFilter, TextureLoader, Color } from '/studio/vendor/three.module.js';

export function createSkinFx(gun, spec = {}) {
  const time = { value: 0 }, tint = { value: new Color(...(spec.tint ?? [.78, .86, 1])) };
  const noise = new TextureLoader().load('/aim-viewmodel/' + (spec.noise ?? 'solarstride-fx-t-noise-1-003.png'));
  noise.wrapS = noise.wrapT = RepeatWrapping; noise.minFilter = LinearFilter; noise.generateMipmaps = false;
  const strength = { value: spec.strength ?? 1 };
  const touched = [];
  for (const material of [].concat(gun?.material ?? [])) {
    if (!material?.isMeshStandardMaterial) continue;
    touched.push({ material, before: { metalness: material.metalness, roughness: material.roughness, toneMapped: material.toneMapped, onBeforeCompile: material.onBeforeCompile, key: material.customProgramCacheKey } });
    material.metalness = spec.metalness ?? .35;
    material.roughness = Math.max(material.roughness * .9, .35);
    material.toneMapped = false;
    if (!material.emissiveMap) { material.needsUpdate = true; continue; }
    const previous = material.onBeforeCompile;
    material.onBeforeCompile = (shader, renderer) => {
      previous?.call(material, shader, renderer);
      Object.assign(shader.uniforms, { soulTime: time, soulTint: tint, soulNoise: { value: noise }, soulStrength: strength });
      shader.fragmentShader = shader.fragmentShader
        .replace('#include <common>', '#include <common>\nuniform float soulTime, soulStrength; uniform vec3 soulTint; uniform sampler2D soulNoise;')
        .replace('#include <emissivemap_fragment>', `#include <emissivemap_fragment>
  {
    float n1 = texture2D(soulNoise, vEmissiveMapUv * 1.6 + vec2(0.0, -soulTime * 0.05)).r;
    float n2 = texture2D(soulNoise, vEmissiveMapUv * 3.2 + vec2(soulTime * 0.035, -soulTime * 0.09)).r;
    float smoke = smoothstep(0.4, 0.95, n1 * 0.6 + n2 * 0.4);
    float pulse = 0.85 + 0.15 * sin(soulTime * 1.6);
    float edge = dot(totalEmissiveRadiance, vec3(0.333));
    float rim = pow(1.0 - abs(dot(normalize(normal), normalize(vViewPosition))), 3.0);
    totalEmissiveRadiance = soulTint * soulStrength * (edge * (0.45 + 0.9 * smoke) * pulse + rim * (0.35 + smoke) * 0.18);
  }`);
    };
    const key = material.customProgramCacheKey;
    material.customProgramCacheKey = () => (key ? key.call(material) : '') + '|soulstrife-fx-v1';
    material.needsUpdate = true;
  }
  return {
    update(state) { const s = state?.seconds; if (Number.isFinite(s)) time.value = s; },
    dispose() {
      for (const { material, before } of touched) {
        Object.assign(material, { metalness: before.metalness, roughness: before.roughness, toneMapped: before.toneMapped, onBeforeCompile: before.onBeforeCompile, customProgramCacheKey: before.key });
        material.needsUpdate = true;
      }
      noise.dispose();
    },
  };
}
