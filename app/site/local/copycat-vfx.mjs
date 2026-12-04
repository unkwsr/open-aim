// CM-B (2 Dec 2026): copycat bots' ability effects. A copy of raze-vfx.mjs (VALORANT's own Cascade particle data, built by
// tools/copycat-vfx/build.cjs) with generic textured sprite / mesh / ribbon families for Neon's and Jett's 3P effects. Raze's
// own effects keep raze-vfx.mjs. The particle data is the game's; the material graphs are not in the files, so each material
// family below is a reconstruction from its textures and parameters. Only the first detail level is used.
import * as T from '/studio/vendor/three.module.js';
const ROOT = '/local/copycat-vfx/';
const bytes = b => Uint8Array.from(atob(b), c => c.charCodeAt(0)).buffer;
let seed = 1; const rnd = () => { seed = (seed + 0x6D2B79F5) | 0; let t = Math.imul(seed ^ seed >>> 15, 1 | seed); t = t + Math.imul(t ^ t >>> 7, 61 | t) ^ t; return ((t ^ t >>> 14) >>> 0) / 4294967296; };
// distribution at time t; R = per-particle random triple
const OUT = [0, 0, 0, 0];
function ev(d, t, R) {
  if (!d) return null; const n = d.n;
  if (d.k) { const k = d.k; let i = 0; while (i < k.length - 1 && k[i + 1][0] <= t) i++; const a = k[i], b = k[Math.min(k.length - 1, i + 1)], u = b[0] > a[0] ? Math.min(1, Math.max(0, (t - a[0]) / (b[0] - a[0]))) : 0; for (let c = 0; c < n; c++) OUT[c] = a[1][c] + (b[1][c] - a[1][c]) * u; return OUT; }
  const x = Math.max(0, Math.min(d.t.length - 1, (t - d.b) * d.s)), i = Math.floor(x), j = Math.min(d.t.length - 1, i + 1), u = x - i, A = d.t[i], B = d.t[j];
  for (let c = 0; c < n; c++) { if (d.r) { const q = R ? R[d.l || same(A, n) ? 0 : c] : .5, lo = A[c] + (B[c] - A[c]) * u, hi = A[c + n] + (B[c + n] - A[c + n]) * u; OUT[c] = lo + (hi - lo) * q; } else OUT[c] = A[c] + (B[c] - A[c]) * u; }
  return OUT;
}
const same = (A, n) => n === 3 && A[0] === A[1] && A[1] === A[2] && A[3] === A[4] && A[4] === A[5];
const one = (d, t, R, def) => d ? ev(d, t, R)[0] : def;
// UE (x, y, z) cm -> three (x, z, y) m, same as the exported meshes.
const C = .01;

const TONE = `vec3 tone(vec3 c){c=max(c,vec3(0.));float m=max(c.r,max(c.g,c.b));if(m>3.)c*=(3.+log2(m/3.)*.8)/m;vec3 k=1.-exp(-1.1*c);return pow(clamp(k,0.,1.),vec3(1./2.2));}`;
// mode: 0 dot, 1 ball, 2 smoke, 3 spike, 4 shine, 5 sprite sheet
const SPRITE_V = `attribute vec3 iPos;attribute vec4 iSize;attribute vec3 iAxis;attribute vec4 iCol;attribute vec4 iDyn;attribute float iFloor;varying float vFl;varying vec2 vUv;varying vec4 vCol;varying vec4 vDyn;
void main(){vUv=uv;vCol=iCol;vDyn=iDyn;vec4 mv=viewMatrix*vec4(iPos,1.);float d=length(mv.xyz);vec3 toCam=-mv.xyz/max(d,.001);mv.xyz+=toCam*min(iSize.w,d*.8);
vec2 c=vec2(position.x*iSize.x,(position.y-iDyn.w)*iSize.y);float a=iSize.z;
if(dot(iAxis,iAxis)>0.){vec3 ax=(viewMatrix*vec4(iAxis,0.)).xyz;vec3 up=ax-toCam*dot(ax,toCam);float l=length(up);if(l>.0001){up/=l;vec3 rt=normalize(cross(up,toCam));mv.xyz+=rt*c.x+up*c.y;}}
else{mv.xy+=vec2(c.x*cos(a)-c.y*sin(a),c.x*sin(a)+c.y*cos(a));}
vec3 wp=(inverse(viewMatrix)*mv).xyz;vFl=wp.y-iFloor;gl_Position=projectionMatrix*mv;}`;
const SPRITE_F = `uniform int mode;uniform sampler2D map;uniform sampler2D map2;uniform vec3 cA;uniform vec3 cEdge;uniform vec2 grid;varying float vFl;varying vec2 vUv;varying vec4 vCol;varying vec4 vDyn;${TONE}
void main(){vec2 p=vUv*2.-1.;float r=length(p);vec3 c=vCol.rgb;float a=vCol.a;float soft=smoothstep(0.,.45,vFl);
if(mode==0){a=clamp(a,0.,1.)*smoothstep(1.,.82,r);}
else if(mode==1){float g=clamp(1.-r,0.,1.);a=pow(g,1.6)*clamp(a,0.,1.)*soft*.8;}
else if(mode==2){float an=vDyn.x*6.2832;vec2 q=vec2(p.x*cos(an)-p.y*sin(an),p.x*sin(an)+p.y*cos(an))*.5+.5;if(r>1.)discard;vec4 t=texture2D(map,q);float n=texture2D(map2,q*.8+vec2(vDyn.x,vDyn.z)).r;float th=clamp(1.-a,-2.,3.)*.38;float m=t.a*(.55+.6*n);float k=smoothstep(th,th+.16,m)*step(.02,t.a);float edge=1.-smoothstep(th+.1,th+.38,m);float lit=smoothstep(.45,.72,t.r);
 c=mix(cA,cEdge,lit)*.8+vCol.rgb*(lit*.45+edge*.5);a=k*vDyn.y*smoothstep(1.,.86,r)*smoothstep(0.,.25,vFl);}
else if(mode==6){float an=vDyn.x*6.2832;vec2 q=vec2(p.x*cos(an)-p.y*sin(an),p.x*sin(an)+p.y*cos(an));float n=texture2D(map2,q*.35+vDyn.x+vec2(0.,vDyn.z*.4)).r;float m=clamp(1.-r,0.,1.)*1.5*(.35+n);float th=clamp(.5-a*.45,0.,1.2);float k=smoothstep(th,th+.3,m);c*=mix(.55,1.25,smoothstep(th,th+.6,m));a=k*.55*smoothstep(1.,.7,r)*soft;}
else if(mode==3){vec4 t=texture2D(map,vec2(vUv.y,(vDyn.x+vUv.x)/3.));if(t.a<.35)discard;c*=mix(.6,1.,t.r);a=1.;}
else if(mode==4){float t=texture2D(map,vUv).r;c*=t;a=clamp(a,0.,1.)*t;}
else if(mode==7){float t=texture2D(map,vUv).r;float t2=texture2D(map2,vUv).r;a=clamp(a,0.,1.)*t*t2;}
else{float f=floor(vDyn.x);vec2 g=vec2(mod(f,grid.x),grid.y-1.-floor(f/grid.x));float t=texture2D(map,(vUv+g)/grid).r;c*=t;a=clamp(a,0.,1.)*t;}
if(a<.004)discard;gl_FragColor=vec4(tone(c),clamp(a,0.,1.));}`;
// mode: 0 core flip-book dome, 1 flash dome (vertex push), 2 bubble, 3 ring, 4 chip, 5 blast cone
const MESH_V = `uniform int mode;uniform vec4 dyn;uniform sampler2D map;varying vec2 vUv;varying vec3 vN;varying vec3 vP;varying vec3 vV;
float h(vec3 p){return fract(sin(dot(p,vec3(12.9,78.2,37.7)))*43758.5);}
void main(){vUv=uv;vP=position;vec3 p=position;if(mode==1){float n=h(floor(normal*5.));p+=normal*n*dyn.x;}
vec4 mv=modelViewMatrix*vec4(p,1.);vN=normalize(normalMatrix*normal);vV=normalize(-mv.xyz);gl_Position=projectionMatrix*mv;}`;
const MESH_F = `uniform int mode;uniform vec4 dyn;uniform vec4 col;uniform vec3 cB;uniform float age;uniform sampler2D map;uniform sampler2D map2;varying vec2 vUv;varying vec3 vN;varying vec3 vP;varying vec3 vV;${TONE}
void main(){vec3 c=col.rgb;float a=col.a;float f=abs(dot(normalize(vN),vV));
if(mode==0){float fr=min(age*16.,15.);float i=floor(fr);vec2 g=vec2(mod(i,4.),3.-floor(i/4.));vec2 q=vP.zy*.5+.5;vec4 t=texture2D(map,(q+g)/4.);if(t.a<.18)discard;float w=smoothstep(.25,.8,t.r);c=mix(cB*(1.-age)*.6,c*(1.-.75*age),w);a=smoothstep(.15,.5,t.a);}
else if(mode==1){c=mix(c,cB,smoothstep(.2,.55,f));a=1.;}
else if(mode==2){float n=texture2D(map,vUv*2.).r;float k=smoothstep(.42,.5,n)*(1.-smoothstep(.0,.9,f));if(k*a<.02)discard;a=clamp(a,0.,1.)*k*.32;}
else if(mode==3){float n=texture2D(map,vUv*vec2(3.,1.)).r;if(n<.34+a*1.15)discard;a=1.;}
else if(mode==4){c*=.6+.4*f;a=1.;}
else if(mode==6){float n=texture2D(map,vec2(vUv.x,vUv.y-age*.5)).r;float n2=texture2D(map2,vUv).r;a=clamp(a,0.,1.)*n*n2;if(a<.01)discard;}
else{float n=texture2D(map,vec2(vUv.x*2.,vUv.y)).r;a=clamp(a*.4,0.,1.)*n;if(a<.02)discard;}
gl_FragColor=vec4(tone(c),a);}`;
const DECAL_F = `uniform sampler2D map;uniform vec4 col;uniform float age;uniform float thr;varying vec2 vUv;${TONE}
void main(){vec2 p=vUv*2.-1.;float r=length(p);float n=texture2D(map,vUv*1.3).r;float n2=texture2D(map,vUv*.55+.3).r;float m=smoothstep(1.,.2,r)+.55*n2-.35;float k=smoothstep(thr+age*.6,thr+.12+age*.6,n*.55+m*.75)*smoothstep(1.,.86,r);if(k<.02)discard;vec3 c=mix(vec3(.02,.02,.03),col.rgb,smoothstep(.5,.75,n)*(1.-age));gl_FragColor=vec4(tone(c),k*col.a*(1.-age)*.85);}`;
const TRAIL_F = `uniform sampler2D map;uniform sampler2D map2;varying vec2 vUv;varying vec4 vCol;${TONE}
void main(){float t=texture2D(map,vec2(vUv.x,vUv.y)).r,n=texture2D(map2,vec2(vUv.x*.7+.2,vUv.y)).r;float m=t*.75+n*.4;float th=clamp(1.-vCol.a*.6,0.,1.1);float k=smoothstep(th,th+.2,m);if(k<.02)discard;gl_FragColor=vec4(tone(vCol.rgb),k);}`;

function family(mat) {
  if (/^Splatter/.test(mat)) return { s: 0, order: 13 };
  if (/Glow/.test(mat)) return { s: 1, add: 1, order: 12 };
  if (/^Ball_Particle/.test(mat)) return { s: 1, add: 1, order: 12 };
  if (/^Smoke_Poof_X_Inst_JIn_4/.test(mat)) return { s: 2, tex: 'SharpCloud', tex2: 'Wraith_4Xtile90_blur_Grayscale', cA: [.245, .026, .122], cE: [.662, .077, .093], order: 8, op: .9 };
  if (/^Smoke_Poof_?B[57]/.test(mat)) return { s: 6, tex: 'SoftCloud', tex2: 'Wraith_4Xtile90_blur_Grayscale', order: 8 };
  if (/^Smoke/.test(mat)) return { s: 2, tex: 'SoftCloud', tex2: 'Wraith_4Xtile90_blur_Grayscale', cA: [.16, .02, .07], cE: [.662, .077, .093], order: 8, op: /_Q_/.test(mat) ? .6 : .85 };
  if (/^Spikes/.test(mat)) return { s: 3, tex: 'muzzleflash_spikes_1x3_TEX', order: 12 };
  if (/^Shine/.test(mat)) return { s: 4, tex: 'D_Flare_Horizontal_Long', add: 1, order: 14 };
  if (/electricity/.test(mat)) return { s: 5, tex: 'electric_spark_Grayscale', grid: [3, 3], add: 1, order: 14 };
  if (/^CoreBlast/.test(mat)) return { m: 0, tex: 'CoreBoom', order: 10 };
  if (/^VO_GraphicSHape/.test(mat)) return { m: 4, order: 11, opaque: 1 };
  if (/^VO_Graphic/.test(mat)) return { m: 1, order: 9, opaque: 1 };
  if (/Bubble/.test(mat)) return { m: 2, tex: 'Wraith_4Xtile92_Grayscale', order: 11 };
  if (/^Doublesided/.test(mat)) return { m: 3, tex: 'Wraith_4Xtile92_Grayscale', order: 10, opaque: 1 };
  if (/BlastWave/.test(mat)) return { m: 5, tex: 'WindBlast_TFX_Grayscale', order: 10 };
  if (/^Trail/.test(mat)) return { r: 1 };
  if (/Decal|Graffiti/.test(mat)) return { d: 1 };
  return null;
}

export function createCopycatVfx() {
  const group = new T.Group(); group.name = 'copycat-vfx'; group.matrixAutoUpdate = true;
  let S = null, meshes = null, tex = {}, loading = null, failed = false; const live = [], batches = new Map(), pool = [], decals = [], trails = [];
  const stats = { effects: 0, particles: 0, ms: 0, failed: false };
  async function load() {
    try {
      const j = async f => { const r = await fetch(ROOT + f); if (!r.ok) throw Error(f + ' ' + r.status); return r.json(); };
      const sys = await j('systems.json'), names = sys.textures;
      const [me, ...imgs] = await Promise.all([j('meshes.json'), ...names.map(async n => { const r = await fetch(ROOT + n + '.png'); if (!r.ok) throw Error(n); return createImageBitmap(await r.blob(), { imageOrientation: 'flipY', premultiplyAlpha: 'none' }); })]);
      names.forEach((n, i) => { const t = new T.Texture(imgs[i]); t.flipY = false; t.wrapS = t.wrapT = T.RepeatWrapping; t.generateMipmaps = true; t.minFilter = T.LinearMipmapLinearFilter; t.colorSpace = T.NoColorSpace; t.needsUpdate = true; tex[n] = t; });
      meshes = Object.fromEntries(Object.entries(me).map(([k, m]) => { const g = new T.BufferGeometry(); g.setAttribute('position', new T.BufferAttribute(new Float32Array(bytes(m.p)), 3)); g.setAttribute('normal', new T.BufferAttribute(new Float32Array(bytes(m.n)), 3)); g.setAttribute('uv', new T.BufferAttribute(new Float32Array(bytes(m.u)), 2)); g.setIndex(new T.BufferAttribute(new Uint16Array(bytes(m.i)), 1)); return [k, g]; }));
      S = sys.systems; for (const k in S) for (const e of S[k]) e.fam = e.fam || null;
    } catch (e) { failed = stats.failed = true; console.warn('Copycat effects:', e); }
  }
  const ensure = () => loading ??= load();
  // ---- sprite batches: one instanced draw per material family ----
  const MAX = 512;
  function batch(f) {
    const key = f.s + (f.tex || '') + (f.cA || '') + (f.add || '') + (f.op || ''); let b = batches.get(key); if (b) return b;
    const g = new T.InstancedBufferGeometry(); g.setAttribute('position', new T.BufferAttribute(new Float32Array([-.5, -.5, 0, .5, -.5, 0, .5, .5, 0, -.5, .5, 0]), 3)); g.setAttribute('uv', new T.BufferAttribute(new Float32Array([0, 0, 1, 0, 1, 1, 0, 1]), 2)); g.setIndex([0, 1, 2, 0, 2, 3]);
    const at = (n, k) => { const a = new T.InstancedBufferAttribute(new Float32Array(MAX * k), k); a.setUsage(T.DynamicDrawUsage); g.setAttribute(n, a); return a; };
    b = { g, pos: at('iPos', 3), size: at('iSize', 4), axis: at('iAxis', 3), col: at('iCol', 4), dyn: at('iDyn', 4), floor: at('iFloor', 1), n: 0 };
    const m = new T.ShaderMaterial({ vertexShader: SPRITE_V, fragmentShader: SPRITE_F, transparent: true, depthWrite: false, toneMapped: false, side: T.DoubleSide, blending: f.add ? T.AdditiveBlending : T.NormalBlending, uniforms: { mode: { value: f.s }, map: { value: tex[f.tex] || null }, map2: { value: tex[f.tex2] || null }, cA: { value: new T.Vector3(...f.cA || [0, 0, 0]) }, cEdge: { value: new T.Vector3(...f.cE || [0, 0, 0]) }, grid: { value: new T.Vector2(...f.grid || [1, 1]) } } });
    b.mesh = new T.Mesh(g, m); b.mesh.frustumCulled = false; b.mesh.renderOrder = f.order; b.mesh.visible = false; group.add(b.mesh); batches.set(key, b); return b;
  }
  function takeMesh(geo, f) {
    let m = pool.find(q => !q.used && q.mode === f.m && q.opaque === !!f.opaque && q.add === !!f.add);
    if (!m) { const mat = new T.ShaderMaterial({ vertexShader: MESH_V, fragmentShader: MESH_F, transparent: !f.opaque, depthWrite: !!f.opaque, toneMapped: false, side: T.DoubleSide, blending: f.add ? T.AdditiveBlending : T.NormalBlending, uniforms: { mode: { value: f.m }, dyn: { value: new T.Vector4() }, col: { value: new T.Vector4() }, cB: { value: new T.Vector3() }, age: { value: 0 }, map: { value: null }, map2: { value: null } } }); const o = new T.Mesh(geo, mat); o.frustumCulled = false; group.add(o); m = { o, mode: f.m, opaque: !!f.opaque, add: !!f.add, used: false }; pool.push(m); }
    m.used = true; m.o.geometry = geo; m.o.renderOrder = f.order; m.o.material.uniforms.map.value = tex[f.tex] || null; m.o.material.uniforms.map2.value = tex[f.tex2] || tex['00_White_DIFF'] || null; return m;
  }
  // ---- effects ----
  // o: {pos:{x,y,z}, t0 seconds, enemy, dir?:{x,y,z} (local Z), follow?:()=>pos|null, scale?, normal?}
  function spawn(name, o) { ensure(); if (failed) return null; const e = { name, o, ems: null, done: false, t: 0, t0: o.t0, pos: new T.Vector3(o.pos.x, o.pos.y, o.pos.z), last: null, q: new T.Quaternion(), stop: false }; if (o.dir) e.q.setFromUnitVectors(new T.Vector3(0, 1, 0), new T.Vector3(o.dir.x, o.dir.y, o.dir.z).normalize()); live.push(e); return e; }
  function add(em, e, st, at, vel) {
    if (st.p.length >= 160) return; const f = em.fam, R = [rnd(), rnd(), rnd()], et = Math.max(0, st.time), p = { R, age: 0, life: one(em.life, et, [rnd(), 0, 0], 1) || 1e9 /* 0 = until the effect ends */, x: 0, y: 0, z: 0, vx: 0, vy: 0, vz: 0, rot: one(em.rot, 0, [rnd(), 0, 0], 0) * Math.PI * 2, f: rnd(), R2: [rnd(), rnd(), rnd()] };
    if (em.loc) { const v = ev(em.loc, et, [rnd(), rnd(), rnd()]); p.x += v[0]; p.y += v[1]; p.z += v[2]; }
    if (em.sphere) { let a, b, c, l; do { a = rnd() * 2 - 1; b = rnd() * 2 - 1; c = rnd() * 2 - 1; l = Math.hypot(a, b, c); } while (l > 1 || l < .01); const r = one(em.sphere.r, et, null, 0) * (em.sphere.surf ? 1 : Math.cbrt(rnd())); a *= r / l; b *= r / l; c *= r / l; if (!em.sphere.nz) c = Math.abs(c); if (!em.sphere.nx) a = Math.abs(a); p.x += a; p.y += b; p.z += c; if (em.sphere.vel) { const k = one(em.sphere.vs, et, null, 1); p.vx += a * k; p.vy += b * k; p.vz += c * k; } }
    if (em.vel) { const v = ev(em.vel, et, [rnd(), rnd(), rnd()]); p.vx += v[0]; p.vy += v[1]; p.vz += v[2]; }
    if (em.radial) { const k = one(em.radial, et, [rnd(), 0, 0], 0); if (k) { const l = Math.hypot(p.x, p.y, p.z) || 1; p.vx += p.x / l * k; p.vy += p.y / l * k; p.vz += p.z / l * k; } }
    if (at) { p.x += at.x; p.y += at.y; p.z += at.z; if (em.radial && at) { const l = Math.hypot(at.x, at.y, at.z) || 1, k = one(em.radial, et, [rnd(), 0, 0], 0); p.vx = at.x / l * k; p.vy = at.y / l * k; p.vz = at.z / l * k; } if (vel) { p.vx += vel[0]; p.vy += vel[1]; p.vz += vel[2]; } }
    if (em.inherit && e.v) { const k = ev(em.inherit, 0); p.vx += e.v.x * 100 * k[0]; p.vy += e.v.z * 100 * k[1]; p.vz += e.v.y * 100 * k[2]; }
    const sz = em.size ? ev(em.size, et, R) : [100, 0, 0]; p.s = [sz[0], sz[1], sz[2]]; if (em.size && em.size.n === 1) p.s = [sz[0], sz[0], sz[0]];
    if (em.sizeScale) { const v = ev(em.sizeScale, 0); p.s[0] *= v[0]; p.s[1] *= v[1]; p.s[2] *= v[2]; }
    const c0 = em.col0 ? ev(em.col0, et, R) : [1, 1, 1]; p.c = [c0[0], c0[1], c0[2]]; p.a = one(em.alpha0, et, R, 1); p.cam = one(em.cam, 0, [rnd(), 0, 0], 0);
    if (em.meshRot || f?.m !== undefined) { const v = em.meshRot ? ev(em.meshRot, 0, [rnd(), rnd(), rnd()]) : [0, 0, 0]; p.mr = new T.Euler(v[0] * 6.2832, v[2] * 6.2832, v[1] * 6.2832, 'YXZ'); /* UE roll, pitch, yaw */ }
    // world-space emitters keep the spot they were born at
    p.o = em.local ? null : e.pos.clone(); st.p.push(p);
    if (em.gen) for (const g of em.gen) for (const other of e.ems) if (other.em.recv && (other.em.recv.name === g || !g)) { const n = Math.round(one(other.em.recv.n, 0, [rnd(), 0, 0], 1)); for (let i = 0; i < n; i++) add(other.em, e, other, p, null); }
    return p;
  }
  const v0 = new T.Vector3(), v1 = new T.Vector3(), qb = new T.Quaternion(), X = new T.Vector3(1, 0, 0);
  function step(e, dt) {
    if (e.o.follow) { const p = e.o.follow(); if (p) { e.last = e.last || e.pos.clone(); e.last.copy(e.pos); e.pos.set(p.x, p.y, p.z); e.v = e.v || new T.Vector3(); if (e.pos.distanceToSquared(e.last) > 1e-8) e.v.subVectors(e.pos, e.last).divideScalar(Math.max(1e-3, dt)); } else e.stop = true; }
    e.t += dt; let alive = false; const moved = e.last ? e.pos.distanceTo(e.last) * 100 : 0;
    for (const st of e.ems) {
      const em = st.em, was = st.time; st.time = e.t - em.delay; if (st.time < 0) { alive = true; continue; }
      const dur = em.dur > 0 ? em.dur : 1, loop = em.loops === 0, inside = !e.stop && (loop || st.time <= dur * Math.max(1, em.loops));
      if (inside && !em.ribbon) {
        for (const b of em.bursts) { const T0 = loop && em.dur > 0 ? Math.floor(st.time / dur) * dur + b[2] : b[2]; if ((was < T0 && st.time >= T0) || (was < 0 && T0 === 0) || (st.time === 0 && T0 === 0)) { const n = b[1] >= 0 ? b[1] + Math.round((b[0] - b[1]) * rnd()) : b[0]; for (let i = 0; i < n; i++) add(em, e, st); } }
        if (em.rate) { st.acc += one(em.rate, Math.min(1, st.time / dur), [rnd(), 0, 0], 0) * dt; while (st.acc >= 1) { st.acc--; if (em.from) { const L = e.ems.find(q => q.em.name === em.from); if (L?.p.length) { const s = L.p[Math.floor(rnd() * L.p.length)]; add(em, e, st, s, [s.vx * em.fromVel, s.vy * em.fromVel, s.vz * em.fromVel]); } } else add(em, e, st); } }
        if (em.perUnit && moved > 0) { st.acc += moved / em.perUnit.unit * one(em.perUnit.n, 0, [rnd(), 0, 0], 1); let k = Math.min(8, Math.floor(st.acc)); st.acc -= Math.floor(st.acc); while (k-- > 0) { const p = add(em, e, st); if (p?.o) p.o.lerpVectors(e.last, e.pos, rnd()); } }
        alive = true;
      } else if (inside) alive = true;
      for (let i = st.p.length - 1; i >= 0; i--) {
        const p = st.p[i]; p.age += dt; if (p.age >= p.life || e.stop && p.life > 1e8) { if (p.mesh) { p.mesh.used = false; p.mesh.o.visible = false; } st.p.splice(i, 1); continue; }
        if (em.acc) { const v = ev(em.acc, 0); p.vx += v[0] * dt; p.vy += v[1] * dt; p.vz += v[2] * dt; }
        if (em.drag) { const k = Math.exp(-one(em.drag, p.age / p.life, p.R, 0) * dt); p.vx *= k; p.vy *= k; p.vz *= k; }
        let k = 1; if (em.velLife && !em.velLife.k && em.velLife.t.length > 1) k = ev(em.velLife, p.age / p.life)[0];
        p.x += p.vx * dt * k; p.y += p.vy * dt * k; p.z += p.vz * dt * k; alive = true;
      }
    }
    if (!alive) e.done = true;
  }
  function draw(e, camera) {
    for (const st of e.ems) {
      const em = st.em, f = em.fam; if (!f || f.r || f.d) continue; const team = em.team ? em.team[e.o.enemy ? 1 : 0] : null;
      for (const p of st.p) {
        const t = p.age / p.life; let sx = p.s[0], sy = p.s[1] || p.s[0], sz = p.s[2] || p.s[0];
        for (const d of em.sizeLife || []) { const v = ev(d, t); sx *= v[0]; sy *= v[1] || (d.n === 1 ? v[0] : 0) || v[0]; sz *= v[2] || v[0]; }
        let r = p.c[0], g = p.c[1], b = p.c[2], a = p.a; if (em.col) { const v = ev(em.col, t, p.R); r = v[0]; g = v[1]; b = v[2]; } if (em.alpha) a = one(em.alpha, t, p.R, 1); if (em.alphaScale) a *= one(em.alphaScale, t, p.R, 1);
        if (team) { if (f.s === 2) { const k = Math.min(1, r / 25); r = team[0] * k; g = team[1] * k; b = team[2] * k; } else { r *= team[0]; g *= team[1]; b *= team[2]; } }
        v0.set(p.x * C, p.z * C, p.y * C).applyQuaternion(e.q).multiplyScalar(e.o.scale || 1).add(p.o || e.pos); const k = C * (e.o.scale || 1);
        if (f.s !== undefined) {
          const B = batch(f); if (B.n >= MAX) continue; const i = B.n++; B.pos.setXYZ(i, v0.x, v0.y, v0.z);
          const square = !em.align || em.align === 'Square' || em.align === 'FacingCameraDistanceBlend'; B.size.setXYZW(i, sx * k, (square ? sx : sy) * k, p.rot, p.cam * k);
          if (em.align === 'Velocity') { v1.set(p.vx, p.vz, p.vy).applyQuaternion(e.q); if (v1.lengthSq() < 1) v1.set(0, 1, 0); v1.normalize(); B.axis.setXYZ(i, v1.x, v1.y, v1.z); } else B.axis.setXYZ(i, 0, 0, 0);
          B.col.setXYZW(i, r, g, b, a); B.floor.setX(i, e.o.follow ? -999 : e.pos.y - .08);
          if (f.s === 2) B.dyn.setXYZW(i, p.f, f.op, t * .5, 0); else if (f.s === 6) B.dyn.setXYZW(i, p.f, 1, t, 0); else if (f.s === 3) B.dyn.setXYZW(i, Math.floor(p.f * 3), 0, 0, em.pivot ? em.pivot[1] : 0); else if (f.s === 5) B.dyn.setXYZW(i, f.rndSub ? Math.floor(p.f * (f.grid?.[0] || 1) * (f.grid?.[1] || 1)) : Math.min(8, one(em.subIdx, t, p.R, t * 8)), 0, 0, 0); else B.dyn.setXYZW(i, p.f, 1, 0, 0);
          if (f.s === 3 && em.pivot) B.dyn.setW(i, em.pivot[1]);
        } else {
          const geo = meshes[em.mesh]; if (!geo) continue; if (!p.mesh) p.mesh = takeMesh(geo, f); const o = p.mesh.o, u = o.material.uniforms; o.visible = true; o.position.copy(v0);
          if (em.align === 'TypeSpecific' || f.m === 0 || f.m === 1) { v1.setFromMatrixPosition(camera.matrixWorld).sub(v0); const l = v1.length() || 1; v1.multiplyScalar(1 / l); o.quaternion.setFromUnitVectors(X, v1); qb.setFromAxisAngle(X, p.rot); o.quaternion.multiply(qb); if (p.cam) o.position.addScaledVector(v1, Math.min(p.cam * k, l * .5)); }
          else { o.quaternion.setFromEuler(p.mr); o.quaternion.premultiply(e.q); }
          // mesh size is in units of 100 cm (the exported meshes are metres)
          o.scale.set(Math.max(.0001, sx), Math.max(.0001, sz), Math.max(.0001, sy)).multiplyScalar(e.o.scale || 1);
          let dx = 0; if (em.dyn?.[0] && f.m === 1) dx = Math.min(1.8, Math.abs(one(em.dyn[0], t, p.R, 0) * one(em.dyn[1], t, p.R, 1)) * C) / Math.max(.05, sx); u.dyn.value.set(dx, 0, 0, 0); u.age.value = t;
          if (f.m === 0) { u.col.value.set(Math.min(r, 20), Math.min(g, 20), Math.min(b, 20), a); if (team) u.col.value.set(Math.min(6, team[0] * .06 + .2), Math.min(6, team[1] * .02 + .01), Math.min(6, team[2] * .02 + .01), a); u.cB.value.set(.02, .005, .01); }
          else if (f.m === 1) { const h = team || [r, g, b], l = Math.max(h[0], h[1], h[2], .01); u.col.value.set(h[0] / l * 2.5, h[1] / l * 2.5, h[2] / l * 2.5, 1); u.cB.value.set(.02, .004, .012); }
          else { u.col.value.set(r, g, b, a); u.cB.value.set(r * .12, g * .12, b * .12); }
        }
      }
    }
  }
  // ---- ground splat ----
  function decal(o) {
    let d = decals.find(q => !q.used); if (!d) { const m = new T.Mesh(new T.PlaneGeometry(1, 1), new T.ShaderMaterial({ vertexShader: 'varying vec2 vUv;void main(){vUv=uv;gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}', fragmentShader: DECAL_F, transparent: true, depthWrite: false, toneMapped: false, polygonOffset: true, polygonOffsetFactor: -2, polygonOffsetUnits: -4, uniforms: { map: { value: tex.Wraith_4Xtile92_Grayscale }, col: { value: new T.Vector4() }, age: { value: 0 }, thr: { value: .6 } } })); m.frustumCulled = false; m.renderOrder = 5; group.add(m); d = { m }; decals.push(d); }
    d.used = true; d.t0 = o.t0 + o.delay; d.life = o.life; d.grow = o.size; d.m.position.set(o.pos.x, o.pos.y + .015, o.pos.z); d.m.quaternion.setFromUnitVectors(new T.Vector3(0, 0, 1), new T.Vector3(0, 1, 0)); qb.setFromAxisAngle(new T.Vector3(0, 0, 1), rnd() * 6.28); d.m.quaternion.multiply(qb); d.col = o.col; d.m.material.uniforms.thr.value = o.thr; d.m.visible = false;
  }
  // ---- ribbons ----
  const RN = 48;
  function trail(em, o) {
    let r = trails.find(q => !q.used); if (!r) { const g = new T.BufferGeometry(), at = (n, k) => { const a = new T.BufferAttribute(new Float32Array(RN * 2 * k), k); a.setUsage(T.DynamicDrawUsage); g.setAttribute(n, a); return a; }, ix = []; for (let i = 0; i < RN - 1; i++) ix.push(i * 2, i * 2 + 1, i * 2 + 2, i * 2 + 1, i * 2 + 3, i * 2 + 2); g.setIndex(ix); const m = new T.Mesh(g, new T.ShaderMaterial({ vertexShader: 'attribute vec4 aCol;varying vec2 vUv;varying vec4 vCol;void main(){vUv=uv;vCol=aCol;gl_Position=projectionMatrix*viewMatrix*vec4(position,1.);}', fragmentShader: TRAIL_F, transparent: true, depthWrite: false, side: T.DoubleSide, toneMapped: false, uniforms: { map: { value: tex.wraith_ribbon_pan_dissolve }, map2: { value: tex.Clouds_TEX } } })); r = { g, m, pos: at('position', 3), uv: at('uv', 2), col: at('aCol', 4) }; m.frustumCulled = false; m.renderOrder = 7; group.add(m); trails.push(r); }
    Object.assign(r, { used: true, em, o, pts: [], d: 0, stop: false, t0: o.t0 }); const F = em.fam || {}, U = r.m.material.uniforms; U.map.value = tex[F.tex] || tex.wraith_ribbon_pan_dissolve || null; U.map2.value = tex[F.tex2] || tex.Clouds_TEX || null; const bl = F.add ? T.AdditiveBlending : T.NormalBlending; if (r.m.material.blending !== bl) { r.m.material.blending = bl; r.m.material.needsUpdate = true; } r.m.visible = true; return r;
  }
  function stepTrail(r, now, dt, camera) {
    const em = r.em, p = r.stop ? null : r.o.follow(); if (!p) r.stop = true; const life = one(em.life, 0, null, .6);
    if (p) { const last = r.pts.at(-1), l = last ? Math.hypot(p.x - last.x, p.y - last.y, p.z - last.z) : 9; if (l > Math.min(.6, (em.perUnit?.unit || 200) * C * .3)) { r.d += last ? l : 0; let k = em.vel ? ev(em.vel, 0, [rnd(), rnd(), rnd()]) : [0, 0, 0]; r.pts.push({ x: p.x, y: p.y, z: p.z, b: now, d: r.d, v: [k[0] * C, k[2] * C, k[1] * C] }); if (r.pts.length > RN - 1) r.pts.shift(); } }
    while (r.pts.length && now - r.pts[0].b > life) r.pts.shift();
    const list = p && r.pts.length ? [...r.pts, { x: p.x, y: p.y, z: p.z, b: now, d: r.d + .01, v: [0, 0, 0] }] : r.pts, n = list.length; if (n < 2) { r.m.visible = false; if (r.stop) r.used = false; r.g.setDrawRange(0, 0); return; }
    r.m.visible = true; v1.setFromMatrixPosition(camera.matrixWorld);
    for (let i = 0; i < n; i++) {
      const a = list[i], q = list[Math.min(n - 1, i + 1)], o = list[Math.max(0, i - 1)], t = Math.min(1, (now - a.b) / life); let tx = q.x - o.x, ty = q.y - o.y, tz = q.z - o.z; const cx = v1.x - a.x, cy = v1.y - a.y, cz = v1.z - a.z; let nx = ty * cz - tz * cy, ny = tz * cx - tx * cz, nz = tx * cy - ty * cx; const l = Math.hypot(nx, ny, nz) || 1; let w = one(em.size, 0, null, 30) * C * .5; for (const d of em.sizeLife || []) w *= ev(d, t)[0]; w *= r.o.width || 1;
      const drift = t * t * life * .18, x = a.x + a.v[0] * drift, y = a.y + a.v[1] * drift, z = a.z + a.v[2] * drift; r.pos.setXYZ(i * 2, x + nx / l * w, y + ny / l * w, z + nz / l * w); r.pos.setXYZ(i * 2 + 1, x - nx / l * w, y - ny / l * w, z - nz / l * w);
      const u = a.d / ((em.ribbon.tile || 600) * C); r.uv.setXY(i * 2, u, 0); r.uv.setXY(i * 2 + 1, u, 1); const c = em.col ? ev(em.col, t) : [1, 1, 1], R = c[0], G = c[1], B = c[2]; const al = one(em.alpha, t, null, 1) * (r.o.fade ? r.o.fade(now) : 1); r.col.setXYZW(i * 2, R, G, B, al); r.col.setXYZW(i * 2 + 1, R, G, B, al);
    }
    r.pos.needsUpdate = r.uv.needsUpdate = r.col.needsUpdate = true; r.g.setDrawRange(0, (n - 1) * 6);
  }
  const ribbons = name => S ? S[name].filter(e => e.ribbon) : [];
  // ---- events the displays call ----
  const api = {
    group, stats, preload: ensure,
    // o: {pos, t0, enemy, follow?, dir?, scale?}; ribbons of the system follow o.follow
    play(name, o) { if (!S && !failed) { ensure(); waiting.push(() => api.play(name, o)); return; } if (!S?.[name]) return; if (S[name].some(e => e.fam && !e.ribbon)) spawn(name, o); if (o.follow) for (const em of ribbons(name)) if (em.fam) trail(em, { t0: o.t0, follow: o.follow, fade: o.fade }); },
    satchelBoom(pos, t0, enemy, armed) { spawn(armed ? 'armed' : enemy ? 'unarmedEnemy' : 'unarmed', { pos, t0, enemy }); if (pos.y < .35) waiting.push(() => decal({ pos: { x: pos.x, y: Math.max(0, pos.y - .06), z: pos.z }, t0, delay: .1, life: 3, size: 5, col: [.067, .495, .35, 1], thr: .58 })); },
    rocketBoom(pos, t0, enemy) { spawn('rocketBlast', { pos, t0, enemy }); if (pos.y < .4) waiting.push(() => decal({ pos: { x: pos.x, y: Math.max(0, pos.y - .02), z: pos.z }, t0, delay: .15, life: 3, size: 9.5, col: [7, 1, 0, 1], thr: .44 })); },
    cast(pos, dir, t0, enemy) { spawn('cast', { pos, dir, t0, enemy, scale: .4 }); } /* the ring's scale on the barrel is not in the files */,
    // follow(): position or null when gone
    rocket(follow, t0, enemy) { const p = follow(); if (!p) return; spawn(enemy ? 'rocketTrailEnemy' : 'rocketTrail', { pos: p, t0, enemy, follow }); waiting.push(() => { for (const em of ribbons(enemy ? 'rocketTrailEnemy' : 'rocketTrail')) trail(em, { t0, follow }); }); },
    boostTrail(follow, t0) { waiting.push(() => { for (const em of ribbons('jumpTrail')) trail(em, { t0, follow, fade: now => Math.min(1, Math.max(0, (t0 + 3 - now) / 1.2)) }); }); },
    led(follow, t0, enemy) { const p = follow(); if (p) spawn(enemy ? 'ledEnemy' : 'ledAlly', { pos: p, t0, enemy, follow }); },
    boost(pos, t0, enemy) { spawn('boost', { pos, t0, enemy }); },
    clear() { for (const e of live) for (const st of e.ems || []) for (const p of st.p) if (p.mesh) p.mesh.used = false; live.length = 0; waiting.length = 0; for (const m of pool) { m.used = false; m.o.visible = false; } for (const d of decals) { d.used = false; d.m.visible = false; } for (const t of trails) { t.used = false; t.m.visible = false; t.pts = []; } for (const b of batches.values()) b.mesh.visible = false; },
    update(now, camera) {
      if (!S || !camera) return; const t0 = performance.now(); if (warm < 8) warmUp(camera); while (waiting.length) waiting.shift()();
      for (const b of batches.values()) b.n = 0; let n = 0;
      for (let i = live.length - 1; i >= 0; i--) {
        const e = live[i]; if (!e.ems) { e.ems = S[e.name].filter(m => m.fam && !m.ribbon).map(em => ({ em, p: [], time: -1, acc: 0 })); }
        const target = now - e.t0; if (target < -.05 || target > 12 && !e.o.follow) { for (const st of e.ems) for (const p of st.p) if (p.mesh) { p.mesh.used = false; p.mesh.o.visible = false; } live.splice(i, 1); continue; }
        let guard = 0; while (target - e.t > 1e-4 && guard++ < 24) step(e, Math.min(1 / 60, target - e.t)); if (target - e.t > 0) e.t = target;
        if (e.done && e.t > .3) { live.splice(i, 1); continue; } draw(e, camera); for (const st of e.ems) n += st.p.length;
      }
      for (const b of batches.values()) { b.g.instanceCount = warm < 8 ? Math.max(1, b.n) : b.n; b.mesh.visible = b.n > 0 || warm < 8; if (b.n) b.pos.needsUpdate = b.size.needsUpdate = b.axis.needsUpdate = b.col.needsUpdate = b.dyn.needsUpdate = b.floor.needsUpdate = true; }
      for (const d of decals) if (d.used) { const a = (now - d.t0) / d.life; if (a >= 1 || a < -1) { d.used = false; d.m.visible = false; continue; } d.m.visible = a >= 0; const g = d.grow * (.6 + .4 * Math.min(1, Math.max(0, (now - d.t0) / .09))); d.m.scale.set(g, g, 1); d.m.material.uniforms.age.value = Math.max(0, a); d.m.material.uniforms.col.value.set(...d.col); }
      for (const r of trails) if (r.used) stepTrail(r, now, 0, camera);
      stats.effects = live.length; stats.particles = n; const ms = performance.now() - t0; stats.ms = Math.max(stats.ms * .995, ms);
      globalThis.__aimCopycatVfxStats = stats;
    },
  };
  // Every shader and texture once, too small to see, in the first frames: the first explosion must not compile them.
  let warm = 0; const warmers = [];
  function warmUp(camera) {
    if (warm++ === 0) { const seen = new Set(); for (const k in S) for (const em of S[k]) { const f = em.fam; if (!f) continue; if (f.s !== undefined) batch(f); else if (f.m !== undefined && meshes[em.mesh] && !seen.has(f.m + '' + !!f.opaque)) { seen.add(f.m + '' + !!f.opaque); warmers.push(takeMesh(meshes[em.mesh], f)); } } decal({ pos: { x: 0, y: -50, z: 0 }, t0: 0, delay: 0, life: 1, size: .01, col: [0, 0, 0, 0], thr: 2 }); { let w = null; for (const k in S) { w = S[k].find(e => e.ribbon && e.fam); if (w) break; } if (w) warmTrail = trail(w, { t0: 0, follow: () => null }); } }
    v0.set(0, 0, -2).applyMatrix4(camera.matrixWorld); for (const m of warmers) { m.o.visible = true; m.o.position.copy(v0); m.o.scale.setScalar(1e-4); }
    for (const d of decals) if (d.t0 === 0) { d.used = false; d.m.visible = true; d.m.position.copy(v0); d.m.scale.setScalar(1e-4); } if (warmTrail) { warmTrail.g.setDrawRange(0, 6); warmTrail.m.visible = true; warmTrail.used = false; }
    if (warm >= 8) { for (const m of warmers) { m.used = false; m.o.visible = false; } for (const d of decals) d.m.visible = false; if (warmTrail && !warmTrail.used) { warmTrail.m.visible = false; } }
  }
  let warmTrail = null;
  const waiting = [];
  return api;
}
