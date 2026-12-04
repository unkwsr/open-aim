import data from './solarstride-data.mjs';
// Solarstride Vandal 1P tracer (Tracer_LNY26_1P_v1 / v3 beam, Tracer_Soulstealer_1P_MAT with the chroma's LUT ramp).
// Marker solarstride-vandal-v1. Reconstruction: a short travelling beam whose colour runs along the exported LUT
// (dark tail -> bright head), brightness from the MI's Mult (tone-mapped). Used in the Original tracer mode only.
const skinOf = () => { try { return globalThis.__aimVandalSkin || globalThis.localStorage?.getItem('es-vandal-skin'); } catch { return globalThis.__aimVandalSkin; } };
export function createSolarstrideTracer(T, options = {}) {
  const capacity = 32, positions = new Float32Array(capacity * 12), uv = new Float32Array(capacity * 8), fades = new Float32Array(capacity * 4), indices = new Uint16Array(capacity * 6);
  for (let i = 0; i < capacity; i++) { const v = i * 4; indices.set([v, v + 1, v + 2, v + 2, v + 1, v + 3], i * 6); uv.set([0, 0, 0, 1, 1, 0, 1, 1], i * 8); }
  const geometry = new T.BufferGeometry(), position = new T.BufferAttribute(positions, 3).setUsage(T.DynamicDrawUsage), fade = new T.BufferAttribute(fades, 1).setUsage(T.DynamicDrawUsage);
  geometry.setAttribute('position', position); geometry.setAttribute('uv', new T.BufferAttribute(uv, 2)); geometry.setAttribute('fade', fade);
  geometry.setIndex(new T.BufferAttribute(indices, 1)); geometry.setDrawRange(0, 0);
  const ramp = { value: new Float32Array(48) };
  const material = new T.ShaderMaterial({ transparent: true, depthWrite: false, depthTest: true, blending: 2, side: 2, toneMapped: false,
    uniforms: { ramp, mult: { value: 1 } },
    vertexShader: 'attribute float fade;varying vec2 vUv;varying float vFade;void main(){vUv=uv;vFade=fade;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}',
    fragmentShader: `uniform vec3 ramp[16];uniform float mult;varying vec2 vUv;varying float vFade;
     void main(){float x=clamp(vUv.x,0.,1.)*15.;int i=int(floor(x));vec3 a=ramp[0],b=ramp[0];
      for(int k=0;k<16;k++){if(k==i)a=ramp[k];if(k==min(i+1,15))b=ramp[k];}
      vec3 c=mix(a,b,fract(x));float edge=abs(vUv.y-.5)*2.;float core=1.-smoothstep(.0,.35,edge);float halo=exp(-edge*edge*6.)*.35;
      float tip=smoothstep(0.,.25,vUv.x)*(1.-smoothstep(.97,1.,vUv.x));
      vec3 col=(1.-exp(-c*c*mult*(core*1.4+halo)))*tip*vFade;gl_FragColor=vec4(col,1.);}` });
  const mesh = new T.Mesh(geometry, material), scene = new T.Scene(); mesh.frustumCulled = false; scene.add(mesh);
  const pool = Array.from({ length: capacity }, () => ({ live: false, start: new T.Vector3(), end: new T.Vector3(), dir: new T.Vector3(), at: 0, span: 0 }));
  const pending = [], eye = new T.Vector3(), view = new T.Vector3(), side = new T.Vector3(), up = new T.Vector3(), a = new T.Vector3(), b = new T.Vector3();
  let state = null, cursor = 0, previous = null, disposed = false, drawn = 0, current = null;
  const LIFE = .14, SPEED = 260, LENGTH = 9, WIDTH = .03; // visual tuning (m, s): source beam is 1.4 wide x 0.6 s on a fast projectile
  const clear = () => { pending.length = 0; pool.forEach(p => p.live = false); geometry.setDrawRange(0, 0); drawn = 0; };
  const use = id => { if (current === id) return; current = id; const d = data[id]; d.ramp.forEach((c, i) => ramp.value.set(c, i * 3)); material.uniforms.mult.value = Math.min(4, d.mult * .25); };
  return {
    // 2 Dec: user wants the normal Vandal tracer for Solarstride too, so this tracer claims no shots (kept for later).
    claims(shot) { return false; },
    shoot(shot) { if (disposed) return; const id = skinOf(); if (!data[id]) return; pending.push({ ...shot, skin: id }); if (pending.length > capacity) pending.shift(); },
    frame(next) { if (previous !== null && next.time < previous || !next.enabled) clear(); previous = next.time; state = next; },
    render(renderer, camera) {
      if (disposed || !state?.enabled) return; const now = state.time;
      for (let i = 0; i < pending.length;) {
        const shot = pending[i]; if (shot.at > now) { i++; continue; } pending.splice(i, 1); use(shot.skin);
        const muzzle = options.muzzle?.(camera); if (!muzzle) continue;
        const p = pool[cursor++ % capacity]; p.start.copy(muzzle);
        if (shot.hitPoint) p.end.copy(shot.hitPoint); else p.end.copy(shot.origin).addScaledVector(p.dir.copy(shot.direction).normalize(), 200);
        p.dir.subVectors(p.end, p.start); p.span = p.dir.length(); if (p.span < .01) continue; p.dir.divideScalar(p.span);
        if (options.rayBlocked?.(p.start, a.copy(p.start).addScaledVector(p.dir, .1))) continue;
        p.at = shot.at; p.live = true;
      }
      eye.setFromMatrixPosition(camera.matrixWorld); up.setFromMatrixColumn(camera.matrixWorld, 1); let n = 0;
      for (const p of pool) {
        if (!p.live) continue; const age = now - p.at; if (age < 0 || age >= LIFE) { p.live = false; continue; }
        const head = Math.min(p.span, SPEED * age + Math.min(LENGTH, p.span)), tail = Math.max(0, head - LENGTH);
        a.copy(p.start).addScaledVector(p.dir, tail); b.copy(p.start).addScaledVector(p.dir, head);
        view.subVectors(eye, a); side.crossVectors(p.dir, view); if (side.lengthSq() < 1e-9) side.copy(up); side.normalize().multiplyScalar(WIDTH * .5);
        positions.set([a.x + side.x, a.y + side.y, a.z + side.z, a.x - side.x, a.y - side.y, a.z - side.z, b.x + side.x, b.y + side.y, b.z + side.z, b.x - side.x, b.y - side.y, b.z - side.z], n * 12);
        const f = (1 - age / LIFE) ** 1.5; fades.set([f, f, f, f], n * 4); n++;
      }
      drawn = n; geometry.setDrawRange(0, n * 6); if (!n) return;
      position.needsUpdate = true; fade.needsUpdate = true;
      const auto = renderer.autoClear; renderer.autoClear = false; try { renderer.render(scene, camera); } finally { renderer.autoClear = auto; }
    },
    clear, stats: () => ({ live: pool.filter(p => p.live).length, pending: pending.length, drawn }),
    dispose() { disposed = true; clear(); geometry.dispose(); material.dispose(); }
  };
}
