// Solarstride Vandal (LNY26) Lv3 effects for the first-person viewmodel. Marker solarstride-vandal-v1.
// Data: solarstride-fx.{json,bin} written by tools/import-solarstride-vandal.mjs from the exported Cascade systems.
//  - While-equipped flames (LNY26_AK_WhileEquipFireV1/V3 on Root): the exported flame sheet meshes with a scrolling-noise
//    shader that reproduces the material's three colour layers (Ceng_01..03 thresholds and colours, A at the flame base,
//    B toward the tip), its scroll speeds and masks. Firing raises the flame ("_change" parameters) for a moment.
//  - Muzzle flash (MFlash_AK_VFX_1P_BaseV1/V3 on Muzzle): flipbook flash sprites coloured through their LUTs + glows.
// Reconstruction for this renderer, not Cascade/Unreal parity.
import {
  AdditiveBlending, BufferAttribute, BufferGeometry, Color, DoubleSide, Group, LinearFilter, Mesh, MeshBasicMaterial,
  RepeatWrapping, ShaderMaterial, Sprite, SpriteMaterial, SRGBColorSpace, TextureLoader, Vector3, CanvasTexture,
  PlaneGeometry, ClampToEdgeWrapping, Vector2, Vector4
} from '/studio/vendor/three.module.js';

let packPromise = null;
function loadPack(stem) {
  packPromise ??= Promise.all([fetch('/aim-viewmodel/' + stem + '.json').then(r => r.json()),
    fetch('/aim-viewmodel/' + stem + '.bin').then(r => r.arrayBuffer())])
    .catch(error => { console.warn('Solarstride FX unavailable', error); packPromise = null; return null; });
  return packPromise;
}

const flameVertex = `varying vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`;
const flameFragment = `
uniform sampler2D noiseMap, maskMap, mask2Map; uniform float useMask2;
uniform float time, heat, mul, mul2, range, sub, glow;
uniform vec4 baseUV, maskUV, mask2UV;
uniform vec3 at, soft, tint; uniform vec3 colA0, colA1, colA2, colB0, colB1, colB2;
varying vec2 vUv;
vec3 tone(vec3 c){ return 1.0 - exp(-c); }
void main(){
  float speed = 1.0 + 0.8 * heat;
  vec2 nuv = vUv * baseUV.xy + time * speed * baseUV.zw;
  float n = texture2D(noiseMap, nuv).r;
  float n2 = texture2D(noiseMap, vUv * baseUV.xy * 0.63 + vec2(0.37, 0.11) + time * speed * baseUV.zw * 1.31).r;
  vec2 muv = vUv * maskUV.xy + time * maskUV.zw;
  float m = texture2D(maskMap, muv).r;
  if (useMask2 > 0.5) m *= texture2D(mask2Map, vUv * mask2UV.xy + time * mask2UV.zw).r;
  // Noise erodes the mask: the material's MUL / Range / Sub01 shape the burn-in (values from the MI, firing deltas added).
  float noise = mix(n, n2, 0.5);
  float v = clamp(m * (0.55 + 0.45 * noise * (mul / 2.0)) + (noise - 0.5) * 0.35 * (range / 3.0) + sub * 0.3, 0.0, 1.0);
  float d = 1.0 - v; // 0 at the hot core
  float l0 = 1.0 - smoothstep(at.x - soft.x, at.x + soft.x, d);
  float l1 = 1.0 - smoothstep(at.y - soft.y, at.y + soft.y, d);
  float l2 = 1.0 - smoothstep(at.z - soft.z, at.z + soft.z, d);
  float g = clamp(vUv.y, 0.0, 1.0);
  vec3 c0 = mix(colA0, colB0, g), c1 = mix(colA1, colB1, g), c2 = mix(colA2, colB2, g);
  vec3 col = c0 * (l0 - l1) + c1 * (l1 - l2) + c2 * l2;
  float edge = smoothstep(0.0, 0.06, vUv.x) * smoothstep(0.0, 0.06, 1.0 - vUv.x);
  col *= tint * (1.0 + 0.6 * heat) * edge;
  gl_FragColor = vec4(tone(col * (glow > 0.5 ? 0.9 : 1.2)), 1.0);
}`;

// Middle glow (2 Dec, simple VFX of our own): the exported SM_Middleplane inside the gun's centre, seen through the side
// window and around the chamber. A soft beam across its height, faded at the ends, with slow scrolling noise; Blue uses the
// flame's violet outer layer colour, Purple its pink core colour.
const middleVertex = `varying vec3 vP; void main(){ vP = position; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`;
const middleFragment = `uniform sampler2D noiseMap; uniform float time, heat, gain; uniform vec3 color; varying vec3 vP;
void main(){
  float yc = (vP.y - 12.2) / 1.6, beam = exp(-yc * yc * 0.9);
  float zt = (vP.z + 16.7) / 49.3, env = smoothstep(0.45, 0.6, zt) * smoothstep(1.0, 0.85, zt); // window section only (Root Z ~6-32)
  float n = texture2D(noiseMap, vec2(vP.z * 0.035 - time * 0.22, vP.y * 0.09 + time * 0.05)).r;
  float pulse = 0.85 + 0.15 * sin(time * 2.4);
  vec3 c = color * beam * env * (0.6 + 0.9 * n) * pulse * gain * (1.0 + 0.8 * heat);
  gl_FragColor = vec4(c + vec3(0.25) * beam * beam * env * gain, 1.0);
}`;

const flashVertex = `uniform vec2 size; uniform float rot; varying vec2 vUv;
void main(){ vUv = uv; vec4 c = modelViewMatrix * vec4(0.0, 0.0, 0.0, 1.0);
  vec2 p = position.xy * size; float s = sin(rot), k = cos(rot); p = vec2(k * p.x - s * p.y, s * p.x + k * p.y);
  gl_Position = projectionMatrix * (c + vec4(p, 0.0, 0.0)); }`;
const flashFragment = `uniform sampler2D map, lut; uniform float frame, frames, alpha, intensity; varying vec2 vUv;
void main(){ vec2 uv = vec2(vUv.x, (vUv.y + frame) / frames); float lum = texture2D(map, uv).r;
  vec3 c = texture2D(lut, vec2(clamp(0.2 + lum * 0.8, 0.0, 1.0), 0.5)).rgb * lum * intensity;
  float soft = pow(max(0.0, 1.0 - length((vUv - 0.5) * 2.0)), 1.5); /* 2 Dec: no hard flipbook edges */
  gl_FragColor = vec4(c * alpha * soft, 1.0); }`;

function radialTexture() {
  const canvas = typeof OffscreenCanvas !== 'undefined' ? new OffscreenCanvas(64, 64) : Object.assign(document.createElement('canvas'), { width: 64, height: 64 });
  const g = canvas.getContext('2d'), gradient = g.createRadialGradient(32, 32, 0, 32, 32, 32);
  gradient.addColorStop(0, 'rgba(255,255,255,1)'); gradient.addColorStop(.3, 'rgba(255,255,255,.45)'); gradient.addColorStop(1, 'rgba(255,255,255,0)');
  g.fillStyle = gradient; g.fillRect(0, 0, 64, 64);
  return new CanvasTexture(canvas);
}

export function createSolarstrideFx(gun, spec) {
  const bones = gun?.skeleton?.bones ?? [];
  const root = bones.find(b => b.name === 'Root'), muzzle = bones.find(b => b.name === 'Muzzle');
  if (!spec || !root) return null;
  const flames = new Group(), flash = new Group();
  flames.name = 'solarstride-flames'; flash.name = 'solarstride-muzzle';
  root.add(flames); (muzzle ?? root).add(flash);
  flash.visible = false;
  const owned = { geometries: [], materials: [], textures: [] }, uniforms = { time: { value: 0 }, heat: { value: 0 } };
  const flashParts = [];
  let disposed = false, radial = null, chamberGlow = null, untoned = 0;
  const loader = new TextureLoader(), textures = new Map();
  const texture = (file, repeat = true, srgb = false) => {
    const key = file + repeat + srgb;
    if (!textures.has(key)) {
      const t = loader.load('/aim-viewmodel/' + file);
      if (repeat) t.wrapS = t.wrapT = RepeatWrapping; else t.wrapS = t.wrapT = ClampToEdgeWrapping;
      if (srgb) t.colorSpace = SRGBColorSpace;
      t.minFilter = LinearFilter; t.generateMipmaps = false;
      textures.set(key, t); owned.textures.push(t);
    }
    return textures.get(key);
  };
  const geometryOf = (bin, part) => {
    const g = new BufferGeometry();
    g.setAttribute('position', new BufferAttribute(new Float32Array(bin, part.offset, part.verts * 3), 3));
    g.setAttribute('uv', new BufferAttribute(new Float32Array(bin, part.offset + part.verts * 12, part.verts * 2), 2));
    g.setIndex(new BufferAttribute(new Uint16Array(bin, part.offset + part.verts * 20, part.indices), 1));
    owned.geometries.push(g); return g;
  };
  function build([data, bin]) {
    const set = data.variants[spec.variant]; if (!set) return;
    radial = radialTexture(); owned.textures.push(radial);
    const middle = set.flames.find(p => p.kind === 'plane'), L = set.flames.find(p => p.kind === 'flame')?.layers;
    if (middle && L) {
      const blue = spec.variant.endsWith('-blue'), src = blue ? L[0].color : L[2].color, k = blue ? 1.4 : .55;
      const material = new ShaderMaterial({ vertexShader: middleVertex, fragmentShader: middleFragment,
        uniforms: { time: uniforms.time, heat: uniforms.heat, gain: { value: 3.2 }, noiseMap: { value: texture(set.flames.find(p => p.kind === 'flame').noise) },
          color: { value: new Vector3(...src.map(v => 1 - Math.exp(-v * k))) } },
        transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
      owned.materials.push(material);
      const mesh = new Mesh(geometryOf(bin, middle), material); mesh.name = 'solarstride-middle'; mesh.frustumCulled = false; flames.add(mesh);
      // Chamber glow: a soft camera-facing disc just outside the camera-side chamber cylinder (Root -4, 6.5, 24; found
      // with test dots). Uses the muzzle glow's billboard shader; alpha is driven in update().
      const quad = new PlaneGeometry(1, 1); owned.geometries.push(quad);
      const chamberMaterial = new ShaderMaterial({ vertexShader: flashVertex.replace('vec4 c = modelViewMatrix * vec4(0.0, 0.0, 0.0, 1.0);', 'vec4 c = modelViewMatrix * vec4(0.0, 0.0, 0.0, 1.0); c.xyz *= 1.0 - 0.02 / length(c.xyz);'),
        fragmentShader: `uniform vec3 color; uniform float alpha; varying vec2 vUv; void main(){ float r = length(vUv - 0.5) * 2.0; float a = pow(max(0.0, 1.0 - r), 1.6); gl_FragColor = vec4(color * a * alpha, 1.0); }`,
        uniforms: { color: { value: material.uniforms.color.value.clone() }, alpha: { value: .9 }, size: { value: new Vector2(.07, .07) }, rot: { value: 0 } }, // view-space metres
        transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false, depthTest: false }); // drawn over the gun (it sits inside the chamber); hidden in ADS
      owned.materials.push(chamberMaterial);
      const chamber = new Mesh(quad, chamberMaterial); chamber.position.set(-6, 5.3, 34);
      chamber.name = 'solarstride-chamber'; chamber.frustumCulled = false; chamber.renderOrder = 3; flames.add(chamber);
      chamberGlow = chamberMaterial.uniforms.alpha;
    }
    // 2 Dec: idle flames turned off at the user's request (no flame VFX); muzzle flash below is unchanged.
    for (const part of []) {
      if (part.kind === 'flame') {
        const L = part.layers, v3 = c => new Vector3(...c);
        const material = new ShaderMaterial({ vertexShader: flameVertex, fragmentShader: flameFragment,
          uniforms: { time: uniforms.time, heat: uniforms.heat, noiseMap: { value: texture(part.noise) }, maskMap: { value: texture(part.mask) },
            mask2Map: { value: part.mask2 ? texture(part.mask2) : null }, useMask2: { value: part.mask2 ? 1 : 0 },
            mul: { value: part.mul }, mul2: { value: part.mul2 }, range: { value: part.range }, sub: { value: part.sub }, glow: { value: part.glow ? 1 : 0 },
            baseUV: { value: new Vector4(...part.base01UV) }, maskUV: { value: new Vector4(...part.maskUV) }, mask2UV: { value: new Vector4(...(part.mask2UV ?? [1, 1, 0, 0])) },
            at: { value: v3(L.map(l => l.at)) }, soft: { value: v3(L.map(l => Math.max(.02, l.soft * .25))) }, tint: { value: v3(part.tint) },
            colA0: { value: v3(L[0].color) }, colA1: { value: v3(L[1].color) }, colA2: { value: v3(L[2].color) },
            colB0: { value: v3(L[0].colorB) }, colB1: { value: v3(L[1].colorB) }, colB2: { value: v3(L[2].colorB) } },
          transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
        owned.materials.push(material);
        const mesh = new Mesh(geometryOf(bin, part), material);
        mesh.name = 'solarstride-flame:' + part.name; mesh.frustumCulled = false; mesh.renderOrder = part.glow ? 1 : 2;
        flames.add(mesh);
      } else if (part.kind === 'plane') {
        const material = new MeshBasicMaterial({ color: new Color().setRGB(...part.tint.map(c => 1 - Math.exp(-c))), map: texture(part.texture, false),
          transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false, opacity: .5 });
        owned.materials.push(material);
        const mesh = new Mesh(geometryOf(bin, part), material); mesh.name = 'solarstride-plane'; mesh.frustumCulled = false; flames.add(mesh);
      } else if (part.kind === 'sprite') {
        const material = new SpriteMaterial({ map: radial, color: new Color().setRGB(...part.tint.map(c => 1 - Math.exp(-c * .8))), transparent: true,
          depthWrite: false, blending: AdditiveBlending, toneMapped: false, opacity: .55 });
        owned.materials.push(material);
        const sprite = new Sprite(material); sprite.position.fromArray(part.position); sprite.scale.set(part.size, part.size, 1);
        sprite.name = 'solarstride-glow'; sprite.frustumCulled = false; flames.add(sprite);
      }
    }
    // Muzzle: 1P sizes are in cm in front of the camera; scaled down so the flash reads like the game's short burst.
    const quad = new PlaneGeometry(1, 1); owned.geometries.push(quad);
    // 2 Dec: user wants the normal Vandal muzzle flash, so the skin's own flash is not built.
    for (const part of []) {
      let material;
      if (part.kind === 'flash') {
        material = new ShaderMaterial({ vertexShader: flashVertex, fragmentShader: flashFragment,
          uniforms: { map: { value: texture(part.texture, false) }, lut: { value: texture(part.lut, false) }, frame: { value: 0 }, frames: { value: part.frames },
            alpha: { value: 0 }, intensity: { value: 1.6 * Math.max(.5, part.intensity) }, size: { value: new Vector2(part.size[0] * .01, part.size[1] * .01) } /* cm -> view-space m (2 Dec: x.22 filled the screen) */, rot: { value: 0 } },
          transparent: true, depthWrite: false, depthTest: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
      } else {
        material = new ShaderMaterial({ vertexShader: flashVertex,
          fragmentShader: `uniform vec3 color; uniform float alpha; varying vec2 vUv; void main(){ float r = length(vUv - 0.5) * 2.0; float a = pow(max(0.0, 1.0 - r), 2.0); gl_FragColor = vec4((1.0 - exp(-color)) * a * alpha, 1.0); }`,
          uniforms: { color: { value: new Vector3(...part.color) }, alpha: { value: 0 }, size: { value: new Vector2(part.size[0] * .005, part.size[1] * .005) }, rot: { value: 0 } },
          transparent: true, depthWrite: false, depthTest: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
      }
      owned.materials.push(material);
      const mesh = new Mesh(quad, material); mesh.frustumCulled = false; mesh.renderOrder = 5; mesh.name = 'solarstride-muzzle:' + part.name;
      flash.add(mesh); flashParts.push({ part, mesh, material });
    }
  }
  loadPack(spec.pack).then(pack => { if (pack && !disposed) build(pack); });
  let shotCount = -1;
  return {
    flames, flash,
    update(state, visible) {
      if (disposed) return;
      // 2 Dec: on maps the game renders with ACES tone mapping, which crushed this dark body to black; the gun checker
      // has none. The skin's own gun + magazine materials skip tone mapping so the game matches the checker look.
      if (untoned < 3) {
        untoned = 0;
        (gun.parent ?? gun).traverse(o => {
          if (!o.isMesh || !/^gun:(vandal|magazine|magazineSpare)$/.test(o.name)) return;
          const list = [].concat(o.material);
          if (!list.some(m => /LNY26/.test(m?.name || ''))) return;
          untoned++;
          for (const m of list) if (m && m.toneMapped !== false) { m.toneMapped = false; m.needsUpdate = true; }
        });
      }
      const seconds = Number.isFinite(state?.seconds) ? state.seconds : 0;
      uniforms.time.value = seconds;
      const shots = state?.shots ?? [], last = shots.length ? shots[shots.length - 1] : -Infinity, age = seconds - last;
      uniforms.heat.value = age >= 0 ? Math.exp(-age / .35) : 0;
      if (chamberGlow) chamberGlow.value = (.75 + .15 * Math.sin(seconds * 2.4) + .3 * uniforms.heat.value) * (1 - Math.min(1, Math.max(0, state?.adsBlend || 0) * 2));
      flames.visible = !!visible;
      let any = false;
      if (shots.length !== shotCount) shotCount = shots.length;
      for (const { part, material } of flashParts) {
        const life = part.life ?? .065, on = visible && age >= 0 && age < life;
        material.uniforms.alpha.value = on ? 1 - age / life : 0;
        if (material.uniforms.frame) material.uniforms.frame.value = shotCount % (part.frames || 1);
        material.uniforms.rot.value = (shotCount * 2.399) % 6.283;
        any ||= on;
      }
      flash.visible = any;
    },
    dispose() {
      disposed = true;
      flames.removeFromParent(); flash.removeFromParent();
      for (const g of owned.geometries) g.dispose();
      for (const m of owned.materials) m.dispose();
      for (const t of owned.textures) t.dispose();
    }
  };
}
