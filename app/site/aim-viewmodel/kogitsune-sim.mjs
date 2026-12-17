// Kogitsune effects runtime: simulates the Cascade emitters packed by tools/import-kogitsune-fx.cjs, hooked into prime-kunai.mjs
// (tools/patch-kogitsune.cjs) for parts that carry `sim`. Each FXC entry is one system: its emitters step together at a fixed
// dt (so ember streams can spawn from their "Source" emitter's particles), restarting from zero when playback jumps back.
// Per particle: lifetime, start location/velocity, acceleration, drag, attractor, orbit, size/colour/alpha over life, mesh
// rotation and spin, sprite rotation, velocity alignment, flipbook frame and the material's dynamic parameters.
// Units are Unreal cm in the emitter's frame; Y is mirrored on output like the packed meshes.
// The Yokai material graphs are compiled away in the exports: the shader below combines their real inputs (shape textures
// panned by V_Offset/U offsets, a noise burn driven by the Dissolve parameter, distortion, the chroma row of the colour LUT,
// particle colour and alpha) the way those parameter names describe. That combination is a reconstruction.
import {
  CanvasTexture, ClampToEdgeWrapping, CustomBlending, DataTexture, DoubleSide, Group, LinearFilter, Mesh, NoColorSpace,
  OneFactor, OneMinusSrcAlphaFactor, PlaneGeometry, RepeatWrapping, ShaderMaterial, SRGBColorSpace, TextureLoader, Vector2, Vector3, Vector4,
  DepthTexture, MeshBasicMaterial, Scene, SkinnedMesh, WebGLRenderTarget
} from '/studio/vendor/three.module.js';

const DT = 1 / 60, WARMUP = 2, MAX_STEPS = 900;

// Distribution value: {c} constant, {r: [lo, hi]} per-particle random, {k: 33 samples over 0..1, kHi?} curve. R = randoms.
const OUT = [0, 0, 0];
function ev(d, t, R) {
  if (d.c) return d.c;
  if (d.r) { const [lo, hi] = d.r; for (let i = 0; i < lo.length; i++) OUT[i] = lo[i] + (hi[i] - lo[i]) * R[i % 3]; OUT.length = lo.length; return OUT; }
  const n = d.k.length - 1, x = Math.min(n, Math.max(0, t * n)), i = Math.min(n - 1, Math.floor(x)), f = x - i, A = d.k[i], B = d.k[i + 1];
  for (let c = 0; c < A.length; c++) {
    OUT[c] = A[c] + (B[c] - A[c]) * f;
    if (d.kHi) { const H = d.kHi[i][c] + (d.kHi[i + 1][c] - d.kHi[i][c]) * f; OUT[c] += (H - OUT[c]) * R[c % 3]; }
  }
  OUT.length = A.length;
  return OUT;
}
const vec3 = (d, t, R, def) => { if (!d) return def.slice(); const v = ev(d, t, R); return v.length === 1 ? [v[0], v[0], v[0]] : [v[0], v[1] ?? v[0], v[2] ?? v[0]]; };
const num = (d, t, R, def) => d ? ev(d, t, R)[0] : def;

// Unreal FRotator (degrees) -> quaternion in the packed (Y-mirrored) basis; same as tools/cascade.cjs rotatorQuat.
function rotatorQuat(roll, pitch, yaw, q) {
  const r = x => x * Math.PI / 180, SR = Math.sin(r(roll)), CR = Math.cos(r(roll)), SP = Math.sin(r(pitch)), CP = Math.cos(r(pitch)), SY = Math.sin(r(yaw)), CY = Math.cos(r(yaw));
  const m11 = CP * CY, m21 = CP * SY, m31 = SP, m12 = SR * SP * CY - CR * SY, m22 = SR * SP * SY + CR * CY, m32 = -SR * CP;
  const m13 = -(CR * SP * CY + SR * SY), m23 = CY * SR - CR * SP * SY, m33 = CR * CP, tr = m11 + m22 + m33;
  let x, y, z, w;
  if (tr > 0) { const s = 0.5 / Math.sqrt(tr + 1); x = (m32 - m23) * s; y = (m13 - m31) * s; z = (m21 - m12) * s; w = 0.25 / s; }
  else if (m11 > m22 && m11 > m33) { const s = 2 * Math.sqrt(1 + m11 - m22 - m33); x = 0.25 * s; y = (m12 + m21) / s; z = (m13 + m31) / s; w = (m32 - m23) / s; }
  else if (m22 > m33) { const s = 2 * Math.sqrt(1 + m22 - m11 - m33); x = (m12 + m21) / s; y = 0.25 * s; z = (m23 + m32) / s; w = (m13 - m31) / s; }
  else { const s = 2 * Math.sqrt(1 + m33 - m11 - m22); x = (m13 + m31) / s; y = (m23 + m32) / s; z = 0.25 * s; w = (m21 - m12) / s; }
  return q.set(-x, y, -z, w);
}
// rotate v by Euler angles (turns) about X, then Y, then Z (Cascade orbit rotation)
function turnXYZ(v, a) {
  let [x, y, z] = v, c = Math.cos(a[0] * 2 * Math.PI), s = Math.sin(a[0] * 2 * Math.PI);
  [y, z] = [y * c - z * s, y * s + z * c];
  c = Math.cos(a[1] * 2 * Math.PI); s = Math.sin(a[1] * 2 * Math.PI); [x, z] = [x * c + z * s, -x * s + z * c];
  c = Math.cos(a[2] * 2 * Math.PI); s = Math.sin(a[2] * 2 * Math.PI); [x, y] = [x * c - y * s, x * s + y * c];
  return [x, y, z];
}
const rng = seed => () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ seed >>> 15, 1 | seed); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };

const FRAGMENT = /* glsl */`
uniform sampler2D uShape, uShape2, uMask, uNoise, uDistort, uLut;
uniform float uShapeA;  // 1: the shape lives in the alpha channel
uniform vec4 uHas;      // shape, shape2, mask, noise
uniform vec2 uHas2;     // distort, lut
uniform float uLutRow, uSoft, uEdge, uAlphaI, uMaskPow, uGradPow, uDistortI, uColorPow, uAdd, uTime;
uniform vec2 uOffset, uOffset2, uTile, uShape2Pan, uDistortPan;
uniform vec4 uColor;    // particle rgb (HDR), alpha
uniform vec4 uDyn;      // dissolve, U offset, V offset, glow
uniform vec4 uSub;      // flipbook columns, rows, frame, on
uniform vec2 uFresnel;  // power, intensity (0 = none)
uniform vec2 uRamp;     // LUT range the shape picks from (default: the fire part of the ramp)
uniform float uDissInv, uTint; // 1: smoke burn (see below); 0: particle rgb not applied (LUT only)
uniform float uMaskBurn; // 1: equip/reload smoke, the noise burns into the shape (a soft window swept by the V offset)
uniform vec2 uNoisePan; // noise scroll per second (smoke burn)
uniform sampler2D uDepth; uniform vec2 uScreen; uniform vec3 uSoftZ; // weapon depth (soft particles): camera near, far, fade (0 = off)
float viewZ(float d) { return 2.0 * uSoftZ.x * uSoftZ.y / (uSoftZ.y + uSoftZ.x - (d * 2.0 - 1.0) * (uSoftZ.y - uSoftZ.x)); }
varying vec2 vUv;
varying vec3 vNormal, vView;
varying float vFade;
float win(vec2 p) { return smoothstep(0.0, 0.25, p.x) * smoothstep(0.0, 0.25, 1.0 - p.x) * smoothstep(0.0, 0.25, p.y) * smoothstep(0.0, 0.25, 1.0 - p.y); }
void main() {
  vec2 uv = vUv;
  if (uSub.w > 0.5) uv = (vec2(mod(uSub.z, uSub.x), floor(uSub.z / uSub.x)) + uv) / uSub.xy;
  if (uHas2.x > 0.5) uv += (texture2D(uDistort, vUv + uDistortPan * uTime).r - 0.5) * uDistortI;
  // no shape texture: fresnel-shaped graphs get their rim (FresnelPower/FresnelInt), others a soft UV window
  float rim = uFresnel.x > 0.0 ? clamp(pow(1.0 - abs(dot(normalize(vNormal), normalize(vView))), uFresnel.x) * max(uFresnel.y, 1.0), 0.0, 1.0) : win(vUv);
  vec4 st = texture2D(uShape, uv * uTile + uOffset + uDyn.yz);
  float shape = uHas.x > 0.5 ? mix(st.r, st.a, uShapeA) : rim;
  // second texture (Param_1, panned by EmissionTex2UV) is the emission gradient: it picks the colour, not the alpha
  float glow = uHas.y > 0.5 ? texture2D(uShape2, uv + uOffset2 + uShape2Pan * uTime).r : 1.0;
  if (uHas.z > 0.5) shape *= texture2D(uMask, uv).r;
  shape = pow(clamp(shape, 0.0, 1.0), max(uMaskPow, 0.05));
  float a = shape, edge = 0.0;
  if (uHas.w > 0.5) {
    // simple dissolve: the noise burns away where it exceeds the Dissolve parameter (1 = whole, < 0 = gone); the shape is the alpha
    float w = max(uSoft * 0.2, 0.02), x;
    if (uDissInv > 0.5) {
      // flame (Yokai fire graphs): the strips are short bands along the gun's spine, V = 1 at their base, 0 at the curved
      // top. A gradient falling toward the top minus the upward-scrolling noise: always solid at the base, tongues that
      // flicker only toward the top. Dissolve runs -1 (whole) .. 0 (idle) .. 1 (gone). Faded just in front of the weapon.
      // noise stretched up the strip, so its cells read as tongues rather than a honeycomb
      float n = texture2D(uNoise, uv * vec2(2.2, 0.45) + uNoisePan * uTime).r, h = 1.0 - clamp(uv.y, 0.0, 1.0);
      x = 0.85 * n + 0.75 - 2.1 * h - 1.6 * uDyn.x; w = 0.15;
      if (uSoftZ.z > 0.0) a *= clamp((viewZ(texture2D(uDepth, gl_FragCoord.xy / uScreen).r) - viewZ(gl_FragCoord.z)) / uSoftZ.z, 0.0, 1.0);
    } else if (uMaskBurn > 0.5) {
      // the window's soft sides become billowing smoke edges instead of straight ones
      x = shape * uDyn.x - 0.75 * texture2D(uNoise, uv * 1.5 + uNoisePan * uTime).r; a = 1.0; w = 0.08;
    } else x = uDyn.x - texture2D(uNoise, uv).r;
    a *= smoothstep(-w, w, x);
    edge = (1.0 - smoothstep(0.0, uDissInv > 0.5 ? 0.12 : w * max(uEdge, 0.1) * 2.0, abs(x))) * step(0.0, x);
  } else a *= clamp(uDyn.x, 0.0, 1.0);
  a *= vFade;
  // fire LUTs run black -> crimson -> hot; the shape picks within the fire part of the ramp (its black end reads as soot)
  // flames: dark silhouettes (as in game), only a dim rim along the tongue edges and tips; otherwise the shape picks within the ramp
  bool smoky = uDissInv > 0.5 || uMaskBurn > 0.5;
  float g = mix(uRamp.x, uRamp.y, smoky ? clamp(0.5 * edge + (uDissInv > 0.5 ? 0.3 * (1.0 - uv.y) : 0.15), 0.0, 1.0) : clamp(pow(shape * glow, max(uGradPow, 0.05)) + 0.35 * edge, 0.0, 1.0));
  vec3 hue = uHas2.y > 0.5 ? texture2D(uLut, vec2(g, (uLutRow + 0.5) / 4.0)).rgb : vec3(1.0);
  vec3 rgb = hue * mix(vec3(1.0), uColor.rgb, uTint) * uDyn.w * uColorPow;
  // HDR particle colours (e.g. 40, 2.5, 1.2): keep the hue and let brightness grow slowly, instead of clipping to white/pink
  float peak = max(rgb.r, max(rgb.g, rgb.b));
  if (peak > 1.0) rgb *= min(1.0 + 0.3 * log2(peak), 1.8) / peak;
  rgb = min(rgb, vec3(1.0));
  // Unreal's TranslucentGreyTransmittance is the classic translucent blend: emissive * opacity + scene * (1 - opacity)
  // flames: soft translucent smoke (its AlphaIntensity of 3-20 drives a graph we don't have)
  float opacity = uAdd > 0.5 ? 0.0 : clamp(a * uColor.a * (smoky ? 0.85 : uAlphaI), 0.0, smoky ? 0.85 : 1.0);
  // brightness is capped before coverage is applied, so high opacity/alpha params can't push a layer to white
  gl_FragColor = vec4(rgb * (uAdd > 0.5 ? clamp(a, 0.0, 1.0) : opacity), opacity);
  #include <colorspace_fragment>
}`;
const MESH_VERTEX = /* glsl */`
varying vec2 vUv;
varying vec3 vNormal, vView;
varying float vFade;
void main() {
  vUv = uv; vFade = 1.0;
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vNormal = normalMatrix * normal; vView = -mv.xyz;
  gl_Position = projectionMatrix * mv;
}`;
// camera-facing quad at the particle; velocity-aligned sprites stretch Y along the velocity on screen
const SPRITE_VERTEX = /* glsl */`
uniform vec2 uSize; uniform float uRot, uAlign, uCamOff, uSide; uniform vec3 uVel;
varying vec2 vUv;
varying vec3 vNormal, vView;
varying float vFade;
void main() {
  vUv = vec2(uv.x, 1.0 - uv.y); vNormal = vec3(0.0, 0.0, 1.0); vView = vec3(0.0, 0.0, 1.0);
  vec4 mv = modelViewMatrix * vec4(0.0, 0.0, 0.0, 1.0);
  // uSide (eye glows, +-1): shown only while that side of the face turns toward the camera; the far eye's glow would
  // otherwise spill past the snout as a disc
  vFade = uSide == 0.0 ? 1.0 : smoothstep(-0.1, 0.35, dot(normalize((modelViewMatrix * vec4(uSide, 0.0, 0.0, 0.0)).xyz), -normalize(mv.xyz)));
  float k = length(modelViewMatrix[0].xyz);
  vec2 q = position.xy * uSize * k;
  if (uAlign > 0.5) {
    vec3 ax = (modelViewMatrix * vec4(uVel, 0.0)).xyz;
    vec2 a = length(ax.xy) > 1e-6 ? normalize(ax.xy) : vec2(0.0, 1.0);
    mv.xy += vec2(a.y, -a.x) * q.x + a * q.y;
  } else { float c = cos(uRot), s = sin(uRot); mv.xy += vec2(c * q.x - s * q.y, s * q.x + c * q.y); }
  mv.xyz -= normalize(mv.xyz) * uCamOff * k; // Cascade CameraOffset: along the line to the camera, so the sprite stays over its spot
  gl_Position = projectionMatrix * mv;
}`;

// Soft particles for the flame strips: Valorant's fire graphs fade them where they pass just in front of the weapon, so
// only the parts that rise past its outline show. Before the first strip draws each frame, the weapon alone is drawn into a
// half-size depth texture from the same camera; the strips fade within FADE_CM in front of that depth (the side strips sit a few cm off the body but are seen at a grazing angle). Off on renderers with
// logarithmic or reversed depth.
const FADE_CM = 12;
function depthPrepass(surface) {
  const rt = new WebGLRenderTarget(2, 2); rt.depthTexture = new DepthTexture(2, 2);
  const mesh = new SkinnedMesh(surface.geometry, new MeshBasicMaterial({ colorWrite: false }));
  mesh.bindMode = surface.bindMode; mesh.bind(surface.skeleton, surface.bindMatrix); mesh.frustumCulled = false; mesh.matrixAutoUpdate = false;
  const scene = new Scene(), screen = new Vector2();
  scene.add(mesh);
  let stamp = -1, ok = true;
  return {
    texture: rt.depthTexture, screen,
    // returns whether the depth texture holds this frame's weapon
    run(renderer, camera) {
      if (!ok || renderer.capabilities.logarithmicDepthBuffer || renderer.capabilities.reversedDepthBuffer) return ok = false;
      if (stamp === renderer.info.render.frame) return true;
      const prev = renderer.getRenderTarget();
      if (prev) screen.set(prev.width, prev.height); else renderer.getDrawingBufferSize(screen);
      const w = Math.max(1, screen.x >> 1), h = Math.max(1, screen.y >> 1);
      if (rt.width !== w || rt.height !== h) rt.setSize(w, h);
      mesh.matrix.copy(surface.matrixWorld); mesh.layers.mask = surface.layers.mask; // viewmodel cameras draw their own layer
      renderer.setRenderTarget(rt); renderer.clear(); renderer.render(scene, camera); renderer.setRenderTarget(prev);
      stamp = renderer.info.render.frame;
      return true;
    },
    dispose() { rt.dispose(); mesh.material.dispose(); }
  };
}

function radialTexture() {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = 64;
  const g = canvas.getContext('2d'), gradient = g.createRadialGradient(32, 32, 0, 32, 32, 32);
  gradient.addColorStop(0, 'rgba(255,255,255,1)'); gradient.addColorStop(0.35, 'rgba(255,255,255,.45)'); gradient.addColorStop(1, 'rgba(255,255,255,0)');
  g.fillStyle = gradient; g.fillRect(0, 0, 64, 64);
  const t = new CanvasTexture(canvas); t.flipY = false; t.userData.alpha = true; // falloff is in alpha (RGB is white)
  return t;
}

export function createKogitsuneSim() {
  const loader = new TextureLoader(), textures = new Map(), groups = new WeakMap(), owned = [], prepasses = new Map();
  const prepassOf = surface => { if (!prepasses.has(surface)) prepasses.set(surface, depthPrepass(surface)); return prepasses.get(surface); };
  const white = new DataTexture(new Uint8Array([255, 255, 255, 255]), 1, 1); white.needsUpdate = true;
  const radial = radialTexture(), quad = new PlaneGeometry(1, 1);
  const texture = (file, info) => {
    if (!file) return null;
    if (!textures.has(file)) {
      const [clampU, clampV, srgb] = info?.[file] ?? [false, false, true];
      // some masks keep the shape in alpha (smoke sheets; RGB there is junk under alpha 0): flag them so the shader reads .a instead of .r
      const t = loader.load('/aim-viewmodel/' + file, tx => {
        const c = document.createElement('canvas'); c.width = c.height = 16;
        const g = c.getContext('2d'); g.drawImage(tx.image, 0, 0, 16, 16);
        const d = g.getImageData(0, 0, 16, 16).data, spread = k => { let lo = 255, hi = 0; for (let i = k; i < d.length; i += 4) { lo = Math.min(lo, d[i]); hi = Math.max(hi, d[i]); } return hi - lo; };
        tx.userData.alpha = spread(3) > 64;
      });
      t.flipY = false; // UVs come straight from the Unreal export
      t.wrapS = clampU ? ClampToEdgeWrapping : RepeatWrapping; t.wrapT = clampV ? ClampToEdgeWrapping : RepeatWrapping;
      t.colorSpace = srgb ? SRGBColorSpace : NoColorSpace;
      if (/-lut-/.test(file)) { t.minFilter = t.magFilter = LinearFilter; t.generateMipmaps = false; }
      textures.set(file, t);
    }
    return textures.get(file);
  };
  const makeMaterial = (part, sprite, info) => {
    const m = part.mat, tex = key => texture(m[key], info);
    const uniforms = {
      uShape: { value: tex('shape') ?? (sprite ? radial : white) }, uShape2: { value: tex('shape2') ?? white }, uMask: { value: tex('mask') ?? white },
      uNoise: { value: tex('noise') ?? white }, uDistort: { value: tex('distort') ?? white }, uLut: { value: tex('lut') ?? white },
      uHas: { value: new Vector4(m.shape || sprite ? 1 : 0, m.shape2 ? 1 : 0, m.mask ? 1 : 0, m.noise ? 1 : 0) }, uHas2: { value: new Vector2(m.distort ? 1 : 0, m.lut ? 1 : 0) },
      uLutRow: { value: m.lutRow }, uSoft: { value: m.soft }, uEdge: { value: m.edge }, uAlphaI: { value: m.alpha }, uMaskPow: { value: m.maskPower },
      uGradPow: { value: m.gradPower }, uDistortI: { value: m.distortion }, uColorPow: { value: m.colorPower }, uAdd: { value: m.mode === 'add' ? 1 : 0 },
      uTime: { value: 0 }, uOffset: { value: new Vector2(...m.offset) }, uOffset2: { value: new Vector2(...(m.offset2 ?? [0, 0])) }, uTile: { value: new Vector2(...m.tile) }, uShape2Pan: { value: new Vector2(...m.shape2Pan) },
      uDistortPan: { value: new Vector2(...m.distortPan) }, uColor: { value: new Vector4(1, 1, 1, 1) }, uDyn: { value: new Vector4(1, 0, 0, 1) },
      uShapeA: { value: 0 }, uSub: { value: new Vector4(...(part.sim.sub ?? [1, 1]), 0, part.sim.sub ? 1 : 0) }, uFresnel: { value: new Vector2(...(m.fresnel ?? [0, 0])) },
      uRamp: { value: new Vector2(...(m.ramp ?? [0.45, 0.98])) }, uDissInv: { value: m.dissolveInv ? 1 : 0 }, uMaskBurn: { value: m.maskBurn ? 1 : 0 }, uTint: { value: m.tint ?? 1 }, uNoisePan: { value: new Vector2(...(m.noisePan ?? [0, 0])) },
      uSize: { value: new Vector2(1, 1) }, uRot: { value: 0 }, uAlign: { value: part.sim.align === 'PSA_Velocity' ? 1 : 0 }, uCamOff: { value: part.sim.cameraOffset }, uVel: { value: new Vector3() }, uSide: { value: 0 },
      uDepth: { value: white }, uScreen: { value: new Vector2(1, 1) }, uSoftZ: { value: new Vector3() }
    };
    const material = new ShaderMaterial({ uniforms, vertexShader: sprite ? SPRITE_VERTEX : MESH_VERTEX, fragmentShader: FRAGMENT, transparent: true, depthWrite: false,
      side: DoubleSide, blending: CustomBlending, blendSrc: OneFactor, blendDst: OneMinusSrcAlphaFactor, premultipliedAlpha: true, toneMapped: false });
    owned.push(material);
    return material;
  };

  // one simulated system per FXC entry of a set
  const groupOf = (all, part) => {
    if (!groups.has(all)) groups.set(all, new Map());
    const map = groups.get(all);
    if (!map.has(part.group)) map.set(part.group, { time: 0, at: -1, emitters: [] });
    return map.get(part.group);
  };
  function advance(G, t, loop) {
    if (G.at === t) return;
    G.at = t;
    if (t < G.time - 1e-6 || (loop && t - G.time > WARMUP * 2)) { // restart (looping sets warm up instead of replaying from 0)
      G.time = loop ? Math.max(0, t - WARMUP) : 0;
      for (const E of G.emitters) E.reset(!loop); // a replayed swing keeps the last one's particles fading out
    }
    for (let n = 0; G.time < t - 1e-9 && n < MAX_STEPS; n++) {
      const dt = Math.min(DT, t - G.time);
      for (const E of G.emitters) E.step(G.time, dt, loop);
      G.time += dt;
    }
  }

  return {
    // part: pack part with sim (and mat unless hidden); all: the set's part list (for LocationEmitter sources);
    // pivot: the part's attached pivot; geometry: the mesh for mesh emitters; info: pack textures (clamp/sRGB per file)
    // surface: the weapon's skinned mesh, for the flame strips' fade where they meet it
    emitter(part, all, pivot, geometry, info, surface) {
      const s = part.sim, G = groupOf(all, part), sprite = part.kind !== 'mesh', root = new Group();
      for (const key of ['shape', 'shape2', 'mask', 'noise', 'distort', 'lut']) texture(part.mat?.[key], info); // preload: no pop-in on the first swing
      if (part.shrink) { const [k, x, y, z] = part.shrink; root.scale.setScalar(k); root.position.set(x * (1 - k), y * (1 - k), z * (1 - k)); }
      pivot.add(root);
      if (geometry && !geometry.attributes.normal) geometry.computeVertexNormals(); // fresnel rims
      const pool = [], particles = [], seed = all.indexOf(part) * 7919 + 17;
      let random = rng(seed), acc = 0, old = 0;
      const soft = !sprite && geometry && part.mat?.softFade && surface?.isSkinnedMesh ? prepassOf(surface) : null;
      // Cascade: lifetime 0 = lives until the effect stops: for good in looping sets (the idle edge glow; it used to die and
      // respawn every 0.1 s, flickering), till the emitter's run ends in one-shot sets (it used to outlive them: the equip
      // set's forehead and eye glows stayed on beside the face for good after every equip). part.hold: the owner keeps the
      // component alive for its whole run (the finisher), so lifetime 0 lasts until that ends
      const immortal = s.life?.c?.[0] === 0;
      let looping = false;
      const E = {
        part, particles,
        reset(keep) { if (keep) old = particles.length; else particles.length = old = 0; acc = 0; random = rng(seed); },
        spawn(tau) {
          if (particles.length >= s.max) { if (!old) return; particles.shift(); old--; } // make room by dropping the previous run's oldest
          const R = () => [random(), random(), random()], et = Math.min(1, Math.max(0, tau / s.dur));
          const p = { age: 0, life: immortal ? (looping || part.hold ? Infinity : Math.max(DT, (s.loops || 1) * s.dur - tau)) : num(s.life, et, R(), 0) || s.dur, x: vec3(s.loc, et, R(), [0, 0, 0]).map((v, i) => v + s.origin[i]), v: vec3(s.vel, et, R(), [0, 0, 0]) };
          if (s.from) {
            const src = groupMember(s.from.index);
            if (!src?.particles.length) return;
            const q = src.particles[Math.floor(random() * src.particles.length)];
            for (let i = 0; i < 3; i++) { p.x[i] += q.x[i]; p.v[i] += q.v[i] * s.from.inherit; }
          }
          p.acc = vec3(s.accel, et, R(), [0, 0, 0]);
          p.size = vec3(s.size, et, R(), [1, 1, 1]);
          p.color = vec3(s.color, et, R(), [1, 1, 1]); p.alpha = num(s.alpha, et, R(), 1);
          p.R = R(); p.R2 = R();
          p.meshRot = vec3(s.meshRot, et, R(), [0, 0, 0]); p.meshSpin = vec3(s.meshRotRate, et, R(), [0, 0, 0]);
          p.rot = num(s.rot, et, R(), 0); p.spin = num(s.rotRate, et, R(), 0);
          if (s.orbit) { p.orbitOff = vec3(s.orbit.offset, et, R(), [0, 0, 0]); p.orbitRot = vec3(s.orbit.rot, et, R(), [0, 0, 0]); p.orbitRate = vec3(s.orbit.rate, et, R(), [0, 0, 0]); }
          if (s.attractor) { const r = R(); p.pull = [vec3(s.attractor.pos, et, r, [0, 0, 0]), num(s.attractor.range, et, r, 0), num(s.attractor.strength, et, r, 0)]; }
          p.frame = s.sub ? (s.subRandom ? Math.floor(random() * s.sub[0] * s.sub[1]) : -1) : 0;
          particles.push(p);
        },
        step(time, dt, loop) {
          looping = loop;
          const t0 = time - s.delay, t1 = t0 + dt;
          if (immortal && loop) { if (!particles.length) for (const [count] of s.bursts) for (let i = 0; i < count; i++) E.spawn(0); } // looping sets warm up mid-way, past the one burst
          else if (t1 >= 0) {
            const forever = s.loops === 0 || (loop && !immortal), end = forever ? Infinity : s.loops * s.dur, lo = t0 <= 0 ? -1e-9 : t0; // <= : a burst at 0 fires on the first step
            for (let c = Math.max(0, Math.floor(lo / s.dur)); c <= Math.floor(t1 / s.dur); c++) for (const [count, low, at] of s.bursts) {
              const T = c * s.dur + at * s.dur;
              if (T > lo && T <= t1 && T < end) { const n = low >= 0 ? low + Math.floor(random() * (count - low + 1)) : count; for (let i = 0; i < n; i++) E.spawn(T - c * s.dur); }
            }
            if (s.rate) {
              acc += s.rate * Math.max(0, Math.min(t1, end) - Math.max(t0, 0));
              for (; acc >= 1; acc--) E.spawn(t1 % s.dur);
            }
          }
          for (let i = particles.length - 1; i >= 0; i--) {
            const p = particles[i];
            p.age += dt;
            if (p.age >= p.life) { particles.splice(i, 1); if (i < old) old--; continue; }
            if (p.pull) {
              const [P, range, strength] = p.pull, d = [P[0] - p.x[0], P[1] - p.x[1], P[2] - p.x[2]], l = Math.hypot(...d) || 1;
              const k = range > 0 ? (l > range ? 0 : s.attractor.byDistance ? strength * (1 - l / range) : strength) : strength;
              for (let j = 0; j < 3; j++) p.v[j] += d[j] / l * k * dt;
            }
            const drag = Math.max(0, 1 - s.drag * dt);
            for (let j = 0; j < 3; j++) { p.v[j] = (p.v[j] + p.acc[j] * dt) * drag; p.x[j] += p.v[j] * dt; }
          }
        }
      };
      G.emitters.push(E);
      function groupMember(index) { return G.emitters.find(e => e.part === all[index]); }

      const take = i => {
        if (!pool[i]) {
          const o = new Mesh(sprite ? quad : geometry, makeMaterial(part, sprite, info));
          o.frustumCulled = false; o.renderOrder = all.indexOf(part); // Cascade draws later emitters on top
          if (soft) {
            const U = o.material.uniforms; U.uDepth.value = soft.texture; U.uScreen.value = soft.screen;
            o.onBeforeRender = (renderer, scene, camera) => U.uSoftZ.value.set(camera.near, camera.far, soft.run(renderer, camera) ? FADE_CM * Math.hypot(...pivot.matrixWorld.elements.slice(0, 3)) : 0);
          }
          root.add(o); pool[i] = o;
        }
        return pool[i];
      };
      // warm-up: one invisible particle renders on the first frames after load, so shader setup and texture uploads
      // happen then instead of as a hitch the first time this effect plays
      if (!part.hidden) {
        const o = take(0); o.material.uniforms.uColor.value.set(0, 0, 0, 0);
        const U = o.material.uniforms, maps = [U.uShape, U.uShape2, U.uMask, U.uNoise, U.uDistort, U.uLut].map(u => u.value);
        o.onAfterRender = () => { if (maps.every(t => t.image)) { o.visible = false; o.onAfterRender = () => {}; } }; // stays until its textures are uploaded
      }
      return {
        root,
        // t: seconds since the set started; returns whether this emitter has anything still to come or showing
        update(t, loop) {
          advance(G, t, loop);
          const waiting = t < s.delay, emitting = loop || s.loops === 0 || t - s.delay < s.loops * s.dur;
          root.visible = !part.hidden && particles.length > 0;
          if (part.hidden) return waiting || emitting || particles.length > 0;
          for (let i = 0; i < particles.length; i++) draw(take(i), particles[i]);
          for (let i = particles.length; i < pool.length; i++) pool[i].visible = false;
          return waiting || emitting || particles.length > 0;
        },
        dispose() { root.removeFromParent(); }
      };
      function draw(o, p) {
        const lt = Math.min(1, p.age / p.life), U = o.material.uniforms;
        o.visible = true;
        const size = p.size.slice();
        if (s.sizeLife) { const m = vec3(s.sizeLife, lt, p.R, [1, 1, 1]); for (let i = 0; i < 3; i++) size[i] *= m[i]; }
        if (s.sizeScale) { const m = vec3(s.sizeScale, lt, p.R, [1, 1, 1]); for (let i = 0; i < 3; i++) size[i] *= m[i]; }
        const color = s.colorOver ? vec3(s.colorOver, lt, p.R, [1, 1, 1]) : p.color.slice();
        let alpha = s.alphaOver ? num(s.alphaOver, lt, p.R, 1) : p.alpha;
        if (s.colorLife) { const m = vec3(s.colorLife, lt, p.R, [1, 1, 1]); for (let i = 0; i < 3; i++) color[i] *= m[i]; }
        if (s.variant) for (let i = 0; i < 3; i++) color[i] *= s.variant[i];
        if (s.alphaLife) alpha *= num(s.alphaLife, lt, p.R, 1);
        alpha *= Math.min(1, (1 - lt) / 0.15); // some curves end above zero (the swing trail at 0.4): fade instead of popping out
        let [x, y, z] = p.x;
        if (p.orbitOff) { const a = p.orbitRot.map((r, i) => r + p.orbitRate[i] * p.age), o2 = turnXYZ(p.orbitOff, a); x += o2[0]; y += o2[1]; z += o2[2]; }
        o.position.set(x, -y, z);
        const m = part.mat;
        U.uColor.value.set(color[0], color[1], color[2], alpha);
        const d = s.dyn, ch = i => m.dyn[i] >= 0 && d?.[m.dyn[i]] ? num(d[m.dyn[i]], lt, p.R2, 0) : null;
        U.uDyn.value.set(ch(0) ?? 1, ch(1) ?? 0, ch(2) ?? 0, ch(3) ?? 1);
        U.uTime.value = p.age; U.uShapeA.value = U.uShape.value.userData?.alpha ? 1 : 0;
        if (sprite) {
          U.uSize.value.set(size[0], size[1] || size[0]);
          U.uRot.value = (p.rot + p.spin * p.age) * 2 * Math.PI;
          U.uVel.value.set(p.v[0], -p.v[1], p.v[2]);
          U.uSide.value = s.facing ? Math.sign(p.x[0]) : 0;
          if (s.sub) U.uSub.value.z = p.frame >= 0 ? p.frame : Math.floor(num(s.subIndex, lt, p.R, lt * s.sub[0] * s.sub[1]));
        } else {
          const r = p.meshRot, w = p.meshSpin, a = p.age;
          rotatorQuat(s.rpy[0] + 360 * (r[0] + w[0] * a), s.rpy[1] + 360 * (r[1] + w[1] * a), s.rpy[2] + 360 * (r[2] + w[2] * a), o.quaternion);
          o.scale.set(size[0] || 1e-4, size[1] || 1e-4, size[2] || 1e-4);
        }
      }
    },
    dispose() {
      for (const m of owned) m.dispose();
      for (const d of prepasses.values()) d.dispose();
      for (const t of textures.values()) t.dispose();
      white.dispose(); radial.dispose(); quad.dispose();
    }
  };
}
