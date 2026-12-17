// Effect material for prime-kunai.mjs parts that carry `part.fx` (tools/import-reaver-karambit-fx.cjs, reaver-karambit-v3).
// Rebuilds the Reaver Karambit Cascade materials from their parameters: an alpha mask swept along U by the particle's
// scroll curve, panned noise for wisps, edge fades, a dark->bright colour by mask strength, over-life alpha and colour.
// Premultiplied output with ONE / ONE_MINUS_SRC_ALPHA: `darken` dims what is behind (grey transmittance) while the colour
// adds light, so one pass gives both dark smoke and glow.
import {
  CustomBlending, DoubleSide, OneFactor, OneMinusSrcAlphaFactor, RepeatWrapping, ShaderMaterial, TextureLoader, Vector2, Vector3, Vector4
} from '/studio/vendor/three.module.js';

const vertexShader = `varying vec2 vUv;
void main() { vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`;

const fragmentShader = `uniform sampler2D uMask, uMask2, uNoise;
uniform float uHasMask2, uHasNoise, uGain, uDarken, uAlpha, uScroll, uScroll2, uTime, uNoisePower, uRotate;
uniform vec3 uBase, uBright, uAdd, uTint;
uniform vec2 uNoiseTile, uNoisePan, uMaskTile;
uniform vec4 uEdge;
uniform float uDissolve, uHasMask, uFade; /* kogitsune-v7 */
varying vec2 vUv;
// masks are single shapes: nothing outside 0..1 (no wrap, no clamped edge smear)
float shape(sampler2D t, vec2 p) {
  if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0) return 0.0;
  vec4 c = texture2D(t, p);
  return c.r * c.a;
}
float fade(float w, float x) { return w > 0.0 ? smoothstep(0.0, w, x) : 1.0; }
void main() {
  float edge = fade(uEdge.x, vUv.x) * fade(uEdge.y, 1.0 - vUv.x) * fade(uEdge.z, vUv.y) * fade(uEdge.w, 1.0 - vUv.y);
  float n = 1.0;
  if (uHasNoise > 0.5) {
    float c = cos(uRotate), s = sin(uRotate);
    vec2 r = mat2(c, -s, s, c) * (vUv - 0.5) + 0.5;
    n = pow(texture2D(uNoise, r * uNoiseTile + uNoisePan * uTime).r, max(uNoisePower, 0.35));
  }
  float m = shape(uMask, vUv * uMaskTile + vec2(uScroll, 0.0));
  if (uDissolve > 0.5) {
    float g = uHasMask > 0.5 ? m : smoothstep(0.0, 0.2, vUv.x) * smoothstep(0.0, 0.2, 1.0 - vUv.x) * smoothstep(0.0, 0.3, vUv.y) * smoothstep(0.0, 0.3, 1.0 - vUv.y);
    // the shape mask leads; the (cellular) noise only roughens it, or the ribbons break into blotches
    float v = g * edge * mix(1.0, n, 0.3), th = 1.0 - 0.8 * uFade;
    float body = smoothstep(th, th + 0.35, v), hot = smoothstep(th + 0.25, th + 0.75, v);
    gl_FragColor = vec4((uBase * 0.6 + uBright * hot * 0.8) * uTint * body, body * uDarken);
    #include <colorspace_fragment>
    return;
  }
  // soft response: strong masks stay see-through, so the sweep and noise keep their shape instead of clipping to a band
  float a = 0.8 * (1.0 - exp(-1.4 * m * edge * n * uAlpha));
  vec3 color = mix(uBase, uBright, m) * uGain * uTint * a;
  if (uHasMask2 > 0.5) color += uAdd * uTint * 0.8 * (1.0 - exp(-1.4 * shape(uMask2, vUv + vec2(uScroll2, 0.0)) * edge * n * uAlpha));
  gl_FragColor = vec4(color, a * uDarken);
  #include <colorspace_fragment>
}`;

// Linear sample of an evenly spaced curve (width values per step); a single step is a constant.
export function curveAt(curve, u, width = 1) {
  if (!curve) return null;
  const steps = curve.length / width;
  if (steps <= 1) return curve.slice(0, width);
  const x = Math.min(1, Math.max(0, u)) * (steps - 1), i = Math.min(steps - 2, Math.floor(x)), w = x - i;
  return Array.from({ length: width }, (_, k) => curve[i * width + k] + (curve[(i + 1) * width + k] - curve[i * width + k]) * w);
}

const loader = new TextureLoader();
export function createReaverFx(fallbackMask) {
  const textures = new Map();
  const texture = file => {
    if (!file) return null;
    if (!textures.has(file)) {
      const t = loader.load('/aim-viewmodel/' + file);
      t.flipY = false; // UVs come straight from the Unreal export
      t.wrapS = t.wrapT = RepeatWrapping;
      textures.set(file, t);
    }
    return textures.get(file);
  };
  return {
    material(part) {
      const f = part.fx, mask2 = texture(f.mask2), noise = texture(f.noise);
      return new ShaderMaterial({
        uniforms: {
          uMask: { value: texture(f.mask ?? part.texture) ?? fallbackMask }, uMask2: { value: mask2 ?? fallbackMask },
          uNoise: { value: noise ?? fallbackMask }, uHasMask2: { value: mask2 ? 1 : 0 }, uHasNoise: { value: noise ? 1 : 0 },
          uBase: { value: new Vector3(...f.base) }, uBright: { value: new Vector3(...f.bright) },
          uAdd: { value: new Vector3(...(f.add ?? [0, 0, 0])) }, uTint: { value: new Vector3(1, 1, 1) },
          uGain: { value: f.gain }, uDarken: { value: f.darken }, uAlpha: { value: 0 }, uScroll: { value: 0 }, uScroll2: { value: 0 },
          uTime: { value: 0 }, uNoisePower: { value: f.noisePower || 1 }, uRotate: { value: f.rotate * Math.PI / 180 },
          uNoiseTile: { value: new Vector2(...f.noiseTile) }, uNoisePan: { value: new Vector2(...f.noisePan) },
          uMaskTile: { value: new Vector2(...f.maskTile) }, uEdge: { value: new Vector4(...f.edge) }, uDissolve: { value: f.dissolve ? 1 : 0 }, uHasMask: { value: texture(f.mask ?? part.texture) ? 1 : 0 }, uFade: { value: 0 }
        },
        vertexShader, fragmentShader, transparent: true, depthWrite: false, side: DoubleSide,
        blending: CustomBlending, blendSrc: OneFactor, blendDst: OneMinusSrcAlphaFactor, premultipliedAlpha: true, toneMapped: false
      });
    },
    // u: 0..1 through the particle's life, seconds: time since it spawned
    update(material, part, u, seconds) {
      const f = part.fx, U = material.uniforms;
      const alpha = curveAt(f.alpha, u)?.[0] ?? 1, color = curveAt(f.color, u, 3) ?? [1, 1, 1];
      U.uAlpha.value = Math.max(0, alpha) * Math.min(f.strength, 2) * f.alphaScale;
      if (U.uFade) U.uFade.value = Math.min(1, Math.max(0, alpha) * Math.min(f.strength, 1.5));
      U.uTint.value.set(...color.map((c, i) => Math.min(c * f.tint[i], 3)));
      const pan = curveAt(f.pan, u)?.[0];
      U.uScroll.value = (pan == null ? 0 : pan - f.panRest) + (f.offset ?? 0);
      U.uScroll2.value = (pan == null ? 0 : pan - f.panRest) + (f.offset2 ?? 0);
      U.uTime.value = seconds;
    },
    dispose() { for (const t of textures.values()) t.dispose(); }
  };
}
