// Prelude to Chaos Vandal: one simple effect of our own (2 Dec 2026), loaded through skin-fx.mjs from the manifest's
// "skinFx". User: "just simple purple line like the solarstride" -> a soft purple beam with slow scrolling noise and a
// gentle pulse, lying in the open slot along the top of the front handguard (between the DS foregrip rails), like the
// Solarstride middle beam; plus soft glows in the two round rings (below). Firing brightens it for a moment. (Lightning, turbine ring and strip glow tried and removed.)
// Also: gun + magazine materials skip the game's ACES tone mapping (it crushed the dark body to black).
// Position in the gun Root frame (cm; X side, Y up, Z forward), from the valofy GLB: slot open at up ~10.2, fwd ~30-66.
import { AdditiveBlending, Color, DoubleSide, LinearFilter, Mesh, PlaneGeometry, RepeatWrapping, ShaderMaterial, TextureLoader } from '/studio/vendor/three.module.js';

const vertex = `varying vec2 vUv; void main(){ vUv = uv; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`;
const fragment = `uniform sampler2D noiseMap; uniform float time, heat, gain; uniform vec3 color; varying vec2 vUv;
void main(){
  float yc = (vUv.y - 0.5) / 0.16, beam = exp(-yc * yc * 0.9);
  float ends = smoothstep(0.0, 0.12, vUv.x) * smoothstep(1.0, 0.88, vUv.x);
  float n = texture2D(noiseMap, vec2(vUv.x * 1.2 - time * 0.22, vUv.y * 0.3 + time * 0.05)).r;
  float pulse = 0.85 + 0.15 * sin(time * 2.4);
  float k = beam * ends * pulse * gain * (1.0 + 0.8 * heat);
  gl_FragColor = vec4(color * k * (0.6 + 0.9 * n) + vec3(0.25) * beam * beam * ends * gain, 1.0);
}`;

// Ring glows (2 Dec, user circled both rings: "simple ones ... so it doesnt look dead"): a soft horizontal disc in each
// round opening, slow swirl + pulse. Front = the turbine next to the left hand (DS_Turbine, Root 0, 11.3, 22, r ~4.8):
// pale purple. Rear = the round port behind the logo (Root 0, 12.3, -1.6, disc 6; placed with test dots): cyan core, purple rim.
const ringFragment = `uniform sampler2D noiseMap; uniform float time, heat, gain; uniform vec3 color, core; varying vec2 vUv;
void main(){
  vec2 p = (vUv - 0.5) * 2.0; float r = length(p), a = atan(p.y, p.x);
  float disc = smoothstep(1.0, 0.7, r);
  float swirl = texture2D(noiseMap, vec2(a / 6.2832 * 2.0 + time * 0.12 + r * 0.4, r * 0.6 - time * 0.05)).r;
  float pulse = 0.85 + 0.15 * sin(time * 2.0);
  vec3 c = mix(core, color, smoothstep(0.2, 0.85, r)) * disc * (0.45 + 0.8 * swirl) * pulse * gain * (1.0 + 0.6 * heat);
  gl_FragColor = vec4(c, 1.0);
}`;

export function createSkinFx(gun, spec = {}) {
  const root = gun?.skeleton?.bones?.find(b => b.name === 'Root');
  const time = { value: 0 }, heat = { value: 0 };
  const noise = new TextureLoader().load('/aim-viewmodel/' + (spec.noise ?? 'solarstride-fx-t-noise-1-003.png'));
  noise.wrapS = noise.wrapT = RepeatWrapping; noise.minFilter = LinearFilter; noise.generateMipmaps = false;
  const geometry = new PlaneGeometry(30, 2.6);
  const material = new ShaderMaterial({ vertexShader: vertex, fragmentShader: fragment,
    uniforms: { time, heat, noiseMap: { value: noise }, gain: { value: spec.gain ?? 1.4 }, color: { value: new Color(...(spec.color ?? [.62, .06, 1])) } },
    transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
  const line = new Mesh(geometry, material);
  // Lying flat in the slot, long axis forward (plane X -> Root Z).
  line.position.set(0, 10.45, 47); line.rotation.set(-Math.PI / 2, 0, -Math.PI / 2);
  line.name = 'prelude-line'; line.frustumCulled = false; line.renderOrder = 2;
  root?.add(line);
  const rings = [
    { name: 'prelude-ring-front', at: [0, 11.5, 22], size: 9.4, color: [.62, .2, 1], core: [.85, .75, 1], gain: .55 },
    { name: 'prelude-ring-rear', at: [0, 12.3, -1.6], size: 6, color: [.7, .08, 1], core: [.3, .8, 1], gain: .8 },
  ].map(r => {
    const g = new PlaneGeometry(r.size, r.size), m = new ShaderMaterial({ vertexShader: vertex, fragmentShader: ringFragment,
      uniforms: { time, heat, noiseMap: { value: noise }, gain: { value: r.gain }, color: { value: new Color(...r.color) }, core: { value: new Color(...r.core) } },
      transparent: true, depthWrite: false, blending: AdditiveBlending, side: DoubleSide, toneMapped: false });
    const mesh = new Mesh(g, m); mesh.position.set(...r.at); mesh.rotation.set(-Math.PI / 2, 0, 0);
    mesh.name = r.name; mesh.frustumCulled = false; mesh.renderOrder = 2; root?.add(mesh);
    return mesh;
  });
  const match = /DemonStone|Demonstone/;
  let untoned = 0;
  return {
    update(state, visible) {
      if (untoned < 3) {
        untoned = 0;
        (gun.parent ?? gun).traverse(o => {
          if (!o.isMesh || !/^gun:(vandal|magazine|magazineSpare)$/.test(o.name)) return;
          const list = [].concat(o.material);
          if (!list.some(m => match.test(m?.name || ''))) return;
          untoned++;
          for (const m of list) if (m && m.toneMapped !== false) { m.toneMapped = false; m.needsUpdate = true; }
        });
      }
      const seconds = Number.isFinite(state?.seconds) ? state.seconds : 0;
      time.value = seconds;
      const shots = state?.shots ?? [], last = shots.length ? shots[shots.length - 1] : -Infinity, age = seconds - last;
      heat.value = age >= 0 ? Math.exp(-age / .35) : 0;
      line.visible = visible !== false; for (const ring of rings) ring.visible = line.visible;
    },
    dispose() { for (const o of [line, ...rings]) { o.removeFromParent(); o.geometry.dispose(); o.material.dispose(); } noise.dispose(); },
  };
}
