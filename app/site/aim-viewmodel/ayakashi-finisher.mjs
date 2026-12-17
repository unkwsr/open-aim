// Ayakashi Phantom finisher (Valorant's Yokai finisher), played on the kill that clears the map's last bot.
// In game the finisher draws a separate diorama through a scene capture onto a 2D card at the victim and grades the world
// dark. This rebuilds that look directly from the pack written by tools/import-ayakashi-finisher.cjs:
//   0.0-1.3 s  a black smoke streak with a hot core flies into the victim, dark tendrils sweep across the view
//   1.0-2.0 s  a dark cloud bursts at the victim, white rays flash and the fox mask appears
//   1.3 s on   the world goes dark and grey; the moon, its cloud wreath, the mask and the coloured mist hold, then fade
// Everything is sized from the victim's distance (the card keeps about the size it has in game footage) and depth-tested
// against the map, so walls in front of the victim still cover it.
import { AdditiveBlending, BufferAttribute, BufferGeometry, Color, FramebufferTexture, Group, Mesh, NoBlending, NormalBlending, PlaneGeometry, RepeatWrapping, Scene,
  ShaderMaterial, SRGBColorSpace, TextureLoader, Vector2, Vector3 } from '/studio/vendor/three.module.js';

export const FINISHER_SECONDS = 5.5;
const SKIN = /^ayakashi-phantom(-red|-pink|-blue)?$/;

// The selected Phantom skin's pack stem, or null when it isn't an Ayakashi.
export function ayakashiFinisherStem(skin) {
  const m = SKIN.exec(skin ?? '');
  return m ? 'ayakashi-finisher' + (m[1] ?? '') : null;
}

const clamp01 = x => Math.min(1, Math.max(0, x));
// 0 before a, 1 after b, smooth in between
export const ramp = (a, b, t) => { const x = clamp01((t - a) / (b - a)); return x * x * (3 - 2 * x); };
// rises over [a, b], holds, falls over [c, d]
const pulse = (a, b, c, d, t) => ramp(a, b, t) * (1 - ramp(c, d, t));

const SCREEN_VERTEX = `varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position.xy, 0.0, 1.0); }`;
// the world behind the finisher: desaturated, darkened, darker toward the edges. Without the frame copy it only darkens.
const GRADE_FRAGMENT = `uniform sampler2D uGrab; uniform float uAmount, uHasGrab; varying vec2 vUv;
void main() {
  float edge = smoothstep(0.25, 1.15, length(vUv * 2.0 - 1.0));
  float k = mix(1.0, 0.42 - 0.22 * edge, uAmount);
  if (uHasGrab < 0.5) { gl_FragColor = vec4(vec3(0.0), 1.0 - k); return; }
  vec3 c = texture2D(uGrab, vUv).rgb; float l = dot(c, vec3(0.299, 0.587, 0.114));
  gl_FragColor = vec4(mix(c, vec3(l), 0.75 * uAmount) * k, 1.0);
}`;
const CARD_VERTEX = `varying vec2 vUv; void main() { vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`;
// one textured card. uLumA: the texture has no alpha (its brightness is the coverage). uRemap: brightness picks between
// uDark and uLight (the Yokai smoke graphs) instead of tinting by uColor
const CARD_FRAGMENT = `uniform sampler2D uTex; uniform vec3 uColor, uDark, uLight; uniform float uAlpha, uLumA, uRemap, uFlipX, uWin; varying vec2 vUv;
void main() {
  vec4 t = texture2D(uTex, vec2(mix(vUv.x, 1.0 - vUv.x, uFlipX), vUv.y));
  float l = dot(t.rgb, vec3(0.299, 0.587, 0.114)), a = mix(t.a, l, uLumA) * uAlpha;
  // uWin: fade the card's sides and bottom (cloud bands are cut flat at their texture edges)
  a *= mix(1.0, smoothstep(0.0, 0.3, vUv.x) * smoothstep(0.0, 0.3, 1.0 - vUv.x) * smoothstep(0.0, 0.45, vUv.y) * smoothstep(0.0, 0.1, 1.0 - vUv.y), uWin);
  vec3 c = mix(t.rgb * uColor, mix(uDark, uLight, l), uRemap);
  gl_FragColor = vec4(c, a);
}`;
// the moon: the disc's brightness remapped between the chroma's dark and light colours, soft-clipped so bright chromas
// keep their crater detail, plus the glow ring
const MOON_FRAGMENT = `uniform sampler2D uDisc, uRing; uniform vec3 uDark, uLight, uGlow; uniform float uAlpha; varying vec2 vUv;
void main() {
  vec4 d = texture2D(uDisc, vUv); float l = dot(d.rgb, vec3(0.299, 0.587, 0.114));
  vec3 c = 1.0 - exp(-1.6 * mix(uDark, uLight, l));
  float r = texture2D(uRing, vUv).r;
  gl_FragColor = vec4(c * d.a + uGlow * r * 0.6, clamp(d.a + r * 0.6, 0.0, 1.0) * uAlpha);
}`;
// the fox mask: Finisher_Yokai_Mask_DF picks the chroma's body colour (pale areas), accent (the tan areas) or stays dark
// (the tribal marks); a key light from above-front, MRS metal/roughness speculars and a rim in the moon's glow colour
const MASK_VERTEX = `varying vec2 vUv; varying vec3 vN, vV;
void main() { vUv = uv; vec4 mv = modelViewMatrix * vec4(position, 1.0); vN = normalize(normalMatrix * normal); vV = -mv.xyz; gl_Position = projectionMatrix * mv; }`;
const MASK_FRAGMENT = `uniform sampler2D uDF, uMRS; uniform vec3 uBody, uAccent, uRim; uniform float uAlpha; varying vec2 vUv; varying vec3 vN, vV;
void main() {
  vec3 df = texture2D(uDF, vUv).rgb, mrs = texture2D(uMRS, vUv).rgb;
  float l = dot(df, vec3(0.299, 0.587, 0.114)), warm = smoothstep(0.07, 0.16, df.r - df.b) * smoothstep(0.08, 0.2, l);
  vec3 base = mix(uBody * (0.14 + 1.05 * pow(l, 1.1)), uAccent * (0.25 + 0.6 * l), warm);
  vec3 n = normalize(vN) * (gl_FrontFacing ? 1.0 : -1.0), v = normalize(vV), L = normalize(vec3(0.25, 0.8, 0.55));
  float diff = 0.45 + 0.75 * max(dot(n, L), 0.0), rough = clamp(mrs.g, 0.1, 1.0);
  float spec = pow(max(dot(reflect(-L, n), v), 0.0), mix(64.0, 6.0, rough)) * mix(0.15, 0.9, mrs.r);
  float rim = pow(1.0 - abs(dot(n, v)), 3.0);
  // underglow from the mist below
  vec3 c = base * diff + spec * mix(vec3(1.0), uBody, 0.4) + uRim * rim * 0.35 + uAccent * (warm * 0.15 + max(-n.y, 0.0) * 0.25);
  gl_FragColor = vec4(c, uAlpha);
}`;

export function createAyakashiFinisher() {
  const loader = new TextureLoader(), packs = new Map();
  let run = null, grab = null;

  // cards show images upright (flipY); the mask's glTF UVs don't flip, and its mirrored half needs repeat
  const loadTexture = (file, srgb = true, mesh = false) => loader.loadAsync('/aim-viewmodel/' + file).then(t => {
    t.flipY = !mesh; if (srgb) t.colorSpace = SRGBColorSpace; if (mesh) t.wrapS = t.wrapT = RepeatWrapping; return t; });
  const loadPack = stem => {
    if (!packs.has(stem)) packs.set(stem, (async () => {
      const r = await fetch('/aim-viewmodel/' + stem + '.json');
      if (!r.ok) throw Error(stem + '.json ' + r.status);
      const data = await r.json(), m = data.mask, x = data.textures;
      const [bin, disc, ring, df, mrs, soft, ...clouds] = await Promise.all([
        fetch('/aim-viewmodel/' + m.bin).then(r => { if (!r.ok) throw Error(m.bin + ' ' + r.status); return r.arrayBuffer(); }),
        loadTexture(data.moon.disc), loadTexture(data.moon.ring), loadTexture(m.df, true, true), loadTexture(m.mrs, false, true), // the mask's mirrored half has U in -1..0 loadTexture(x.soft, false),
        ...x.band.map(f => loadTexture(f)), ...x.puff.map(f => loadTexture(f))]);
      const g = new BufferGeometry();
      g.setAttribute('position', new BufferAttribute(new Float32Array(bin, 0, m.verts * 3), 3));
      g.setAttribute('normal', new BufferAttribute(new Float32Array(bin, m.verts * 12, m.verts * 3), 3));
      g.setAttribute('uv', new BufferAttribute(new Float32Array(bin, m.verts * 24, m.verts * 2), 2));
      g.setIndex(new BufferAttribute(new Uint16Array(bin, m.verts * 32, m.indices), 1));
      return { data, maskGeometry: g, tex: { disc, ring, df, mrs, soft, band: clouds.slice(0, x.band.length), puff: clouds.slice(x.band.length) } };
    })().catch(error => { console.warn('Ayakashi finisher unavailable', error); packs.delete(stem); return null; }));
    return packs.get(stem);
  };

  function card(tex, { color = [1, 1, 1], dark, light, lumA = 0, additive = false, order = 0, flip = 0, win = 0, w = 1, h = 1 } = {}) {
    const mesh = new Mesh(new PlaneGeometry(w, h), new ShaderMaterial({ vertexShader: CARD_VERTEX, fragmentShader: CARD_FRAGMENT, transparent: true, depthWrite: false,
      blending: additive ? AdditiveBlending : NormalBlending,
      uniforms: { uTex: { value: tex }, uColor: { value: new Color().fromArray(color) }, uDark: { value: new Color().fromArray(dark ?? [0, 0, 0]) },
        uLight: { value: new Color().fromArray(light ?? [1, 1, 1]) }, uRemap: { value: dark ? 1 : 0 }, uLumA: { value: lumA }, uAlpha: { value: 0 }, uFlipX: { value: flip }, uWin: { value: win } } }));
    mesh.renderOrder = order; mesh.frustumCulled = false;
    return mesh;
  }

  // the card's pieces, in its own frame: x right, y up, z toward the camera, metres from the victim's feet; D = moon size
  function build(pack, D) {
    const { data, tex } = pack, cloud = data.clouds, mist = data.mist, accent = data.mask.accent;
    const cardGroup = new Group(), parts = [];
    const add = (mesh, update) => { cardGroup.add(mesh); parts.push({ mesh, update }); return mesh; };
    const moonY = 0.62 * D, glow = data.moon.glow;
    // night sky behind the moon: the portal's dark window
    add(card(tex.soft, { color: [0.01, 0.012, 0.02], lumA: 1, order: 1, w: 3.4 * D, h: 2.4 * D }), (m, t, s) => { m.position.set(0, moonY, -0.05); m.material.uniforms.uAlpha.value = 0.92 * s.card; });
    const moon = new Mesh(new PlaneGeometry(D, D), new ShaderMaterial({ vertexShader: CARD_VERTEX, fragmentShader: MOON_FRAGMENT, transparent: true, depthWrite: false,
      uniforms: { uDisc: { value: tex.disc }, uRing: { value: tex.ring }, uDark: { value: new Color().fromArray(data.moon.dark).multiplyScalar(data.moon.emissive) },
        uLight: { value: new Color().fromArray(data.moon.light).multiplyScalar(data.moon.emissive) }, uGlow: { value: new Color().fromArray(glow) }, uAlpha: { value: 0 } } }));
    moon.renderOrder = 2; moon.frustumCulled = false;
    add(moon, (m, t, s) => { m.position.set(0, moonY, 0); m.material.uniforms.uAlpha.value = s.card; });
    add(card(tex.soft, { color: glow, lumA: 1, additive: true, order: 3, w: 1.9 * D, h: 1.9 * D }), (m, t, s) => { m.position.set(0, moonY, 0.01); m.material.uniforms.uAlpha.value = 0.22 * s.card; });
    // the cloud wreath: bands drifting outward either side of the moon, puffs over its lower edge
    // (behind the moon, overlapping only its rim)
    for (const [k, x, y, w, h, flip, a] of [[0, -1.1, 0.74, 1.8, 0.7, 0, 1], [1, 1.1, 0.68, 1.8, 0.65, 1, 1], [0, -0.9, 0.42, 1.4, 0.5, 1, 0.7], [1, 0.95, 0.46, 1.3, 0.45, 0, 0.7]])
      add(card(tex.band[k], { dark: cloud.dark, light: cloud.light.map(v => Math.min(v, 1) * 0.75), order: 1.5, flip, win: 1, w: w * D, h: h * D }),
        (m, t, s) => { m.position.set((x + Math.sign(x) * 0.03 * t) * D, y * D, -0.02); m.material.uniforms.uAlpha.value = a * s.card; });
    for (const [k, x, y, w, a] of [[0, -0.42, 0.22, 0.8, 0.55], [1, 0.45, 0.26, 0.75, 0.5]])
      add(card(tex.puff[k], { dark: cloud.dark, light: cloud.light.map(v => Math.min(v, 1) * 0.7), order: 7, w: w * D, h: w * 0.75 * D }),
        (m, t, s) => { m.position.set((x - Math.sign(x) * 0.02 * t) * D, y * D, 0.35); m.material.uniforms.uAlpha.value = a * s.card; });
    // the mask: bind-pose mesh centred, scaled to 0.8 D tall, facing the camera; it floats gently
    const mn = data.mask.min, mx = data.mask.max, maskScale = 0.66 * D / (mx[1] - mn[1]); // about 0.6 of the moon across, as in game
    const mask = new Mesh(pack.maskGeometry, new ShaderMaterial({ vertexShader: MASK_VERTEX, fragmentShader: MASK_FRAGMENT, transparent: true,
      uniforms: { uDF: { value: tex.df }, uMRS: { value: tex.mrs }, uBody: { value: new Color().fromArray(data.mask.body) }, uAccent: { value: new Color().fromArray(accent) },
        uRim: { value: new Color().fromArray(glow) }, uAlpha: { value: 0 } } }));
    mask.renderOrder = 6; mask.frustumCulled = false;
    const maskPivot = new Group(); maskPivot.add(mask); mask.position.set(-(mn[0] + mx[0]) / 2, -(mn[1] + mx[1]) / 2, -(mn[2] + mx[2]) / 2);
    maskPivot.rotation.y = -Math.PI / 2; // the mesh faces +X
    add(maskPivot, (m, t, s) => {
      m.scale.setScalar(maskScale * (0.85 + 0.15 * ramp(1.3, 1.75, t)));
      m.position.set(0, 0.5 * D + 0.015 * D * Math.sin(t * 1.6), 0.6);
      mask.material.uniforms.uAlpha.value = s.mask; mask.visible = s.mask > 0.01;
      mask.material.depthWrite = s.mask > 0.98;
    });
    // coloured mist and fire glow at the mask's base
    add(card(tex.soft, { color: accent, lumA: 1, additive: true, order: 5, w: 1.0 * D, h: 0.5 * D }), (m, t, s) => {
      m.position.set(0, 0.2 * D, 0.7); m.material.uniforms.uAlpha.value = (1.3 + 0.25 * Math.sin(t * 9) * Math.sin(t * 5.3)) * s.card; });
    for (let i = 0; i < 6; i++) {
      const x = (i / 5 - 0.5) * 0.7;
      add(card(tex.puff[i % 2], { color: mist, order: 8, flip: i % 2, w: 0.42 * D, h: 0.32 * D }), (m, t, s) => {
        const life = (t * 0.35 + i / 6) % 1;
        m.position.set((x + 0.05 * Math.sin(t + i)) * D, (0.1 + 0.25 * life) * D, 0.8);
        m.material.uniforms.uAlpha.value = 0.7 * Math.sin(Math.PI * life) * s.card; });
    }

    // intro, in the same frame: chest point C; the streak arrives from up-left, nearer the camera
    const C = new Vector3(0, 1.1, 0.3), S = new Vector3(-0.9 * D, 1.0 * D, 2.2), K = new Vector3(-0.2 * D, 1.25 * D, 1.4);
    const bez = (u, out) => out.set(0, 0, 0).addScaledVector(S, (1 - u) * (1 - u)).addScaledVector(K, 2 * u * (1 - u)).addScaledVector(C, u * u);
    for (let i = 0; i < 14; i++) add(card(tex.puff[i % 2], { color: i < 3 ? [0.35, 0.02, 0.03] : [0.05, 0.005, 0.01], order: 9, flip: i % 2, w: 0.85 * D, h: 0.65 * D }), (m, t) => {
      const u = clamp01(ramp(0.0, 1.05, t) - i * 0.045);
      bez(u, m.position); m.scale.setScalar((1 - i / 16) * (0.7 + 0.5 * u)); m.rotation.z = t * 2 + i;
      m.material.uniforms.uAlpha.value = 0.85 * pulse(0.0, 0.12, 0.95, 1.35, t) * (1 - i / 15); });
    add(card(tex.soft, { color: accent, lumA: 1, additive: true, order: 10, w: 0.7 * D, h: 0.7 * D }), (m, t) => {
      bez(ramp(0.0, 1.05, t), m.position); m.position.z += 0.05; m.material.uniforms.uAlpha.value = 3 * pulse(0.05, 0.2, 1.0, 1.3, t); });
    // dark tendrils sweeping out from the chest
    for (let i = 0; i < 7; i++) {
      const a0 = i / 7 * Math.PI * 2 + 0.4, len = (1.4 + (i % 3) * 0.5) * D;
      const pivot = new Group(), m = card(tex.soft, { color: [0.015, 0.01, 0.012], lumA: 1, order: 9, w: len, h: 0.05 * D });
      pivot.add(m); m.position.x = len / 2;
      add(pivot, (p, t) => { p.position.copy(C); p.rotation.z = a0 + 1.4 * ramp(0.3, 1.5, t) * (i % 2 ? 1 : -1);
        p.scale.set(ramp(0.35, 1.0, t) + 0.001, 1, 1); m.material.uniforms.uAlpha.value = 0.9 * pulse(0.35, 0.6, 1.1, 1.6, t); });
    }
    // the burst: dark cloud with a hot centre, then white rays from the mask
    for (let i = 0; i < 9; i++) {
      const a = i / 9 * Math.PI * 2, dir = new Vector3(Math.cos(a), Math.sin(a) * 0.8 + 0.25, 0);
      add(card(tex.puff[i % 2], { color: [0.03, 0.01, 0.012], order: 11, flip: i % 2, w: 0.6 * D, h: 0.5 * D }), (m, t) => {
        const e = ramp(1.0, 1.6, t); m.position.copy(C).addScaledVector(dir, 0.45 * D * e); m.position.y += 0.25 * D * e; m.position.z += 0.4;
        m.scale.setScalar(0.6 + 0.8 * e); m.material.uniforms.uAlpha.value = 0.95 * pulse(1.0, 1.15, 1.5, 2.0, t); });
    }
    add(card(tex.soft, { color: accent, lumA: 1, additive: true, order: 12, w: 0.9 * D, h: 0.9 * D }), (m, t) => {
      m.position.set(0, 0.5 * D, 0.55); m.material.uniforms.uAlpha.value = 0.55 * pulse(1.05, 1.25, 1.35, 1.8, t); });
    for (let i = 0; i < 14; i++) {
      const a = i / 14 * Math.PI * 2 + (i % 2) * 0.1, len = (0.7 + 0.35 * ((i * 7) % 5) / 4) * D;
      const pivot = new Group(), m = card(tex.soft, { color: [1, 0.97, 0.95], lumA: 1, additive: true, order: 13, w: len, h: 0.06 * D });
      pivot.add(m); m.position.x = len * 0.55;
      add(pivot, (p, t) => { p.position.set(0, 0.5 * D, 0.65); p.rotation.z = a; p.scale.set(0.2 + 0.8 * ramp(1.3, 1.55, t), 1, 1);
        m.material.uniforms.uAlpha.value = 4 * pulse(1.3, 1.4, 1.6, 2.1, t); });
    }
    return { cardGroup, parts };
  }

  function stop() {
    if (!run) return;
    run.overlay.traverse(o => { if (o.isMesh) { if (o.geometry !== run.maskGeometry) o.geometry.dispose(); o.material.dispose(); } });
    run = null;
  }

  return {
    get active() { return !!run; },
    get scene() { return run?.overlay ?? null; }, // inspection (tests)
    // victim: feet position (game metres); killer: the camera position. Resolves once the effect is set up.
    async start(stem, victim, killer) {
      stop();
      const pack = await loadPack(stem);
      if (!pack) return false;
      const at = new Vector3(victim.x, victim.y, victim.z), dist = Math.hypot(killer.x - victim.x, killer.z - victim.z);
      const D = Math.min(10, Math.max(3, 0.6 * dist)); // the moon's size: about a quarter of the view across, as in game
      const overlay = new Scene(), { cardGroup, parts } = build(pack, D);
      cardGroup.position.copy(at);
      overlay.add(cardGroup);
      const grade = new Mesh(new PlaneGeometry(2, 2), new ShaderMaterial({ vertexShader: SCREEN_VERTEX, fragmentShader: GRADE_FRAGMENT, depthTest: false, depthWrite: false,
        uniforms: { uGrab: { value: null }, uHasGrab: { value: 0 }, uAmount: { value: 0 } } }));
      grade.frustumCulled = false; grade.renderOrder = -10;
      overlay.add(grade);
      run = { start: performance.now(), overlay, cardGroup, parts, grade, at, maskGeometry: pack.maskGeometry };
      return true;
    },
    // after the game's world pass
    render(renderer, camera) {
      if (!run) return;
      const t = (performance.now() - run.start) / 1000;
      if (t > FINISHER_SECONDS) { stop(); return; }
      const out = 1 - ramp(FINISHER_SECONDS - 0.6, FINISHER_SECONDS, t);
      const s = { card: ramp(1.3, 1.85, t) * out, mask: ramp(1.3, 1.6, t) * out };
      // the card turns about Y to face the camera
      run.cardGroup.rotation.y = Math.atan2(camera.position.x - run.at.x, camera.position.z - run.at.z);
      for (const p of run.parts) p.update(p.mesh, t, s);
      // the grade replaces the frame with a graded copy of it; without the copy it blends a darkening layer
      const g = run.grade.material, amount = ramp(1.2, 1.75, t) * out;
      let copied = false;
      if (amount > 0) try {
        const target = renderer.getRenderTarget(), size = target ? new Vector2(target.width, target.height) : renderer.getDrawingBufferSize(new Vector2());
        if (!grab || grab.image.width !== size.x || grab.image.height !== size.y) { grab?.dispose(); grab = new FramebufferTexture(size.x, size.y); }
        renderer.copyFramebufferToTexture(grab);
        copied = true;
      } catch (error) { console.warn('Ayakashi finisher: no frame copy', error); }
      g.uniforms.uAmount.value = amount; g.uniforms.uHasGrab.value = copied ? 1 : 0; g.uniforms.uGrab.value = copied ? grab : null;
      g.transparent = !copied; g.blending = copied ? NoBlending : NormalBlending;
      run.grade.visible = amount > 0;
      const autoClear = renderer.autoClear;
      try { renderer.autoClear = false; renderer.render(run.overlay, camera); } finally { renderer.autoClear = autoClear; }
    },
    stop,
    dispose() { stop(); grab?.dispose(); grab = null; }
  };
}

// self-check: the timing helpers and the skin -> pack mapping
console.assert(ramp(1, 2, 0.5) === 0 && ramp(1, 2, 3) === 1 && Math.abs(ramp(1, 2, 1.5) - 0.5) < 1e-9, 'ayakashi finisher ramp');
console.assert(ayakashiFinisherStem('ayakashi-phantom-red') === 'ayakashi-finisher-red' && ayakashiFinisherStem('ayakashi-phantom') === 'ayakashi-finisher'
  && ayakashiFinisherStem('oni-phantom') === null, 'ayakashi finisher stems');
