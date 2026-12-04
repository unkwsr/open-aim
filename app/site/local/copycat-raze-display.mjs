// copycat-raze-arms-v1 (2 Dec 2026): what you see of a Raze copycat's kit (handoff.md CM-D). Display only.
//  - Showstopper on her right hand (R_WeaponPoint) while replay.rzGun is set (copycat-raze.mjs): the native launcher mesh and
//    its third-person tracks (equip fold-out, idle, fire), the same files as the COUNTER RAZE ULT bot (raze-intercept/).
//  - Blast Packs from the run's events (replay.rzEv at replay.rzT): thrown along the throw's own arc (17.5 m/s2, the game's
//    toss gravity), stuck where yours stuck, gone at the blast; blinking light once armed; the blast effect.
//  - Her rockets: the sim's projectile (actor.ccRocket) with the native trail / cast / blast effects (raze-vfx.mjs).
import * as T from '/studio/vendor/three.module.js';
import { createRazeVfx } from './raze-vfx.mjs';
const ROOT = '/local/raze-intercept/', GRAV = 25 * .7, ARM = 1.5;
const decode = (b, C) => { const a = Uint8Array.from(atob(b), (v) => v.charCodeAt(0)); return new C(a.buffer); };
const wp = new T.Vector3(), bx = new T.Vector3(), by = new T.Vector3(), bz = new T.Vector3(), basis = new T.Matrix4(), q0 = new T.Quaternion(), q1 = new T.Quaternion(), up = new T.Vector3(0, 1, 0), nrm = new T.Vector3();
export function createCopycatRazeDisplay() {
  const group = new T.Group(); group.name = 'copycat-raze'; const vfx = createRazeVfx(); group.add(vfx.group);
  let parent = null, ready = false, loading = false, failed = false, data = null, materials = null, rigData = null;
  const bots = new Map();
  // copycat-jett-arms-v1: Blade Storm knives in flight (actor.ccKnives, hit-scan in the sim, drawn at 60 m/s). A plain
  // kunai shape (blade + grip, light glow): a stand-in, the 3P knife mesh is not exported yet.
  const knifeGeo = (() => { const g = new T.ConeGeometry(.018, .26, 4); g.rotateX(Math.PI / 2); g.translate(0, 0, .13); return g; })(), gripGeo = (() => { const g = new T.CylinderGeometry(.008, .008, .12, 6); g.rotateX(Math.PI / 2); g.translate(0, 0, -.06); return g; })();
  const knifeMat = new T.MeshStandardMaterial({ color: 0xcfe8ff, emissive: 0x6fb8ff, emissiveIntensity: .9, metalness: .8, roughness: .25 }), gripMat = new T.MeshStandardMaterial({ color: 0x1c2530, roughness: .6 });
  const knifePool = []; let knifeUsed = 0;
  const knife = () => { let m = knifePool[knifeUsed]; if (!m) { m = new T.Group(); m.add(new T.Mesh(knifeGeo, knifeMat), new T.Mesh(gripGeo, gripMat)); knifePool.push(m); group.add(m); } knifeUsed++; m.visible = true; return m; };
  const kd = new T.Vector3(), fwd = new T.Vector3(0, 0, 1);
  // copycat-smoke-trail-v1: her Cloudburst in flight, drawn like yours (CnrSARj_ cloudburst renderer hf): white ball r 0.12 m,
  // additive glow sprite 0.9 m, a trail of 16 glow puffs every 0.12 m (opacity .5 -> 0, size .55 -> .14). Flies from her
  // hand at the throw (event 12) to where that smoke lands (replay.rzSmk), straight with a small lift.
  const glowTex = (() => { if (typeof document === 'undefined') return null; const c = document.createElement('canvas'); c.width = c.height = 64; const g = c.getContext('2d'); if (g) { const r = g.createRadialGradient(32, 32, 0, 32, 32, 32); r.addColorStop(0, 'rgba(255,255,255,1)'); r.addColorStop(.3, 'rgba(214,236,255,0.9)'); r.addColorStop(.65, 'rgba(142,188,222,0.35)'); r.addColorStop(1, 'rgba(142,188,222,0)'); g.fillStyle = r; g.fillRect(0, 0, 64, 64); } const t = new T.CanvasTexture(c); t.colorSpace = T.SRGBColorSpace; return t; })();
  const TRAIL = 16, GAP = .12, ballGeo = new T.SphereGeometry(.12, 16, 12), ballMat = new T.MeshBasicMaterial({ color: 0xffffff });
  const smokePool = []; let smokeUsed = 0;
  const smokeBall = () => { let o = smokePool[smokeUsed]; if (!o) { o = { ball: new T.Mesh(ballGeo, ballMat), glow: new T.Sprite(new T.SpriteMaterial({ map: glowTex, blending: T.AdditiveBlending, depthWrite: false })), trail: Array.from({ length: TRAIL }, (_, i) => { const p = new T.Sprite(new T.SpriteMaterial({ map: glowTex, blending: T.AdditiveBlending, depthWrite: false, opacity: .5 * (1 - i / TRAIL) })); p.scale.setScalar(.55 * (1 - i / 20)); return p; }) }; o.glow.scale.setScalar(.9); group.add(o.ball, o.glow, ...o.trail); smokePool.push(o); } smokeUsed++; return o; };
  const at = (A, Bp, u, lift, out) => { out.set(A.x + (Bp.x - A.x) * u, A.y + (Bp.y - A.y) * u + lift * 4 * u * (1 - u), A.z + (Bp.z - A.z) * u); return out; };
  const sp = new T.Vector3();
  async function load() {
    loading = true;
    try {
      const tex = async (name, color = true) => { const r = await fetch(ROOT + name); if (!r.ok) throw Error(name + ': ' + r.status); const t = new T.Texture(await createImageBitmap(await r.blob(), { imageOrientation: 'flipY' })); t.colorSpace = color ? T.SRGBColorSpace : T.NoColorSpace; t.needsUpdate = true; t.anisotropy = 8; return t; };
      const [mesh, rig, launcher, satchel, display, normal] = await Promise.all([fetch(ROOT + 'meshes.json').then((r) => r.json()), fetch(ROOT + 'launcher.json').then((r) => { if (!r.ok) throw Error('launcher.json ' + r.status); return r.json(); }), tex('launcher-color.png'), tex('satchel-color.png'), tex('launcher-display.png'), tex('launcher-normal.png', false)]);
      data = mesh; rigData = rig;
      materials = { launcher: new T.MeshStandardMaterial({ map: launcher, normalMap: normal, roughness: .6, metalness: .25 }), satchel: new T.MeshStandardMaterial({ map: satchel, roughness: .8 }), display: new T.MeshBasicMaterial({ map: display, side: T.DoubleSide }) };
      ready = true;
    } catch (e) { failed = true; console.warn('Copycat Raze assets:', e); }
  }
  const geo = (p) => { const g = new T.BufferGeometry(); g.setAttribute('position', new T.BufferAttribute(decode(p.position, Float32Array), 3)); g.setAttribute('normal', new T.BufferAttribute(decode(p.normal, Float32Array), 3)); g.setAttribute('uv', new T.BufferAttribute(decode(p.uv, Float32Array), 2)); g.setIndex(new T.BufferAttribute(decode(p.index, Uint16Array), 1)); return g; };
  function makeSatchel() { const g = new T.Group(); for (const p of data.satchel) g.add(new T.Mesh(geo(p), materials[p.material === 'Display' ? 'display' : 'satchel'])); g.scale.setScalar(2); return g; } // ProjectileSkel RelativeScale3D 2
  function makeLauncher() {
    const d = rigData, root = new T.Group(), nodes = d.bones.map((b) => { const o = new T.Group(); o.position.set(b.r[0], b.r[1], b.r[2]); o.quaternion.set(b.r[3], b.r[4], b.r[5], b.r[6]); return o; });
    d.bones.forEach((b, i) => (b.parent < 0 ? root : nodes[b.parent]).add(nodes[i]));
    for (const p of d.parts) { const m = new T.Mesh(geo(p), /Display/.test(p.material) ? materials.display : materials.launcher); m.frustumCulled = false; nodes[p.bone].add(m); }
    root.userData.rig = { nodes, moving: d.moving, barrel: d.bones.findIndex((b) => b.name === 'Barrel'), clips: Object.fromEntries(Object.entries(d.clips).map(([k, c]) => [k, { ...c, data: decode(c.data, Float32Array) }])) };
    return root;
  }
  function pose(gun, name, time) {
    const rig = gun.userData.rig, c = rig.clips[name]; if (!c) return;
    const n = rig.moving.length, x = Math.min(c.frames - 1, Math.max(0, time / c.duration * c.frames)), a = Math.floor(x), b = Math.min(c.frames - 1, a + 1), u = x - a, D = c.data;
    for (let i = 0; i < n; i++) { const o = (a * n + i) * 7, e = (b * n + i) * 7, node = rig.nodes[rig.moving[i]]; node.position.set(D[o] + (D[e] - D[o]) * u, D[o + 1] + (D[e + 1] - D[o + 1]) * u, D[o + 2] + (D[e + 2] - D[o + 2]) * u); q0.set(D[o + 3], D[o + 4], D[o + 5], D[o + 6]); q1.set(D[e + 3], D[e + 4], D[e + 5], D[e + 6]); node.quaternion.copy(q0.slerp(q1, u)); }
  }
  // The bot's drawn right-hand weapon point: the skinned mesh nearest the bot, its R_WeaponPoint bone.
  function hand(st, scene, pos, t) {
    const b = st.hand; if (b && b.parent && st.mesh?.visible) { b.updateWorldMatrix(true, false); wp.setFromMatrixPosition(b.matrixWorld); if (Math.hypot(wp.x - pos.x, wp.z - pos.z) < 1.5) return b; }
    st.hand = null; if (t - (st.lookAt ?? -1) < .25) return null; st.lookAt = t;
    let best = 1.2, m = null; scene.traverse((o) => { if (!o.isSkinnedMesh || !o.visible) return; o.updateWorldMatrix(true, false); wp.setFromMatrixPosition(o.matrixWorld); const d = Math.hypot(wp.x - pos.x, wp.z - pos.z); if (d < best) { best = d; m = o; } });
    if (!m) return null; st.mesh = m; st.hand = m.skeleton.bones.find((x) => x.name === 'R_WeaponPoint') ?? m.skeleton.bones[55] ?? null; return st.hand;
  }
  const drop = (st) => { for (const o of [st.gun, ...st.packs.values()]) if (o) group.remove(o); st.packs.clear(); st.gun = null; st.token++; };
  return {
    update(snap, scene, prev, alpha, camera) {
      if (!snap || !scene) { if (bots.size) { for (const st of bots.values()) drop(st); bots.clear(); vfx.clear(); } return; }
      let any = false; knifeUsed = 0; smokeUsed = 0;
      const k = Math.max(0, Math.min(1, alpha ?? 1)), now = (snap.tick - 1 + k) / 128;
      for (const a of snap.actors) {
        const r = a.behavior?.replay; if (!r || !r.rzEv) continue; any = true;
        if (!ready) { if (!loading && !failed) { load(); vfx.preload(); } return; }
        if (parent !== scene) { parent?.remove(group); scene.add(group); parent = scene; }
        let st = bots.get(a.id); if (!st || st.born !== a.bornTick) { if (st) drop(st); st = { born: a.bornTick, packs: new Map(), done: new Set(), gun: null, hand: null, mesh: null, lastT: -1, token: 0, seen: 0, rocket: new T.Vector3(), rocketBorn: null }; bots.set(a.id, st); }
        st.seen = snap.tick;
        const p = prev?.actors?.find((x) => x.id === a.id && x.bornTick === a.bornTick), rp = p?.behavior?.replay;
        const T0 = rp && Number.isFinite(rp.rzT) && rp.rzT <= r.rzT ? rp.rzT + (r.rzT - rp.rzT) * k : r.rzT;
        if (T0 < st.lastT - .05) { st.done.clear(); for (const o of st.packs.values()) group.remove(o); st.packs.clear(); } st.lastT = T0;
        const once = (key) => { if (st.done.has(key)) return false; st.done.add(key); return true; };
        const pos = { x: a.position.x + (a.offset?.x ?? 0), y: a.position.y, z: a.position.z + (a.offset?.z ?? 0) };
        // --- launcher ---
        const showGun = a.alive && !!r.rzGun;
        if (showGun) {
          const b = hand(st, scene, pos, now);
          if (b) {
            if (!st.gun) { st.gun = makeLauncher(); group.add(st.gun); }
            b.updateWorldMatrix(true, false); const e = b.matrixWorld.elements;
            // The guns' attach: barrel along the weapon point's Z, top along -Y (the skeleton is mirrored).
            bx.set(e[8], e[9], e[10]).normalize(); by.set(-e[4], -e[5], -e[6]).normalize(); bz.crossVectors(bx, by).normalize(); by.crossVectors(bz, bx); basis.makeBasis(bx, by, bz);
            st.gun.position.setFromMatrixPosition(b.matrixWorld); st.gun.quaternion.setFromRotationMatrix(basis); st.gun.visible = true;
            pose(st.gun, r.rzGun[0], r.rzGun[1] + (k - 1) / 128);
          } else if (st.gun) st.gun.visible = false;
        } else if (st.gun) st.gun.visible = false;
        // --- Blast Packs ---
        const E = r.rzEv, seen = new Set();
        for (let i = 0; i + 8 <= E.length; i += 8) {
          if (E[i + 1] !== 1 || E[i] > T0) continue;
          const t0 = E[i]; let stick = null, blast = null;
          for (let j = i + 8; j + 8 <= E.length; j += 8) { if (E[j + 1] === 1) break; if (E[j + 1] === 2 && !stick) stick = j; if (E[j + 1] === 3) { blast = j; break; } }
          const end = blast !== null ? E[blast] : t0 + 5;
          if (T0 >= end) { if (blast !== null && T0 - end < .5 && once('b' + i)) vfx.satchelBoom({ x: E[blast + 2], y: E[blast + 3], z: E[blast + 4] }, now - (T0 - end), true, !!E[blast + 5]); continue; }
          let m = st.packs.get(i); if (!m) { m = makeSatchel(); st.packs.set(i, m); group.add(m); } seen.add(i);
          if (stick !== null && T0 >= E[stick]) {
            m.position.set(E[stick + 2], E[stick + 3], E[stick + 4]); nrm.set(E[stick + 5], E[stick + 6], E[stick + 7]); if (nrm.lengthSq() > 0) m.quaternion.setFromUnitVectors(up, nrm.normalize());
            if (T0 - E[stick] >= ARM && once('l' + i)) { const at = m.position.clone(), key = i, tok = st.token; vfx.led(() => st.token === tok && st.packs.has(key) ? at : null, now, true); }
          } else { const u = T0 - t0; m.position.set(E[i + 2] + E[i + 5] * u, E[i + 3] + E[i + 6] * u - .5 * GRAV * u * u, E[i + 4] + E[i + 7] * u); m.rotation.set(.2, u * 9, .4); }
        }
        for (const [i, m] of st.packs) if (!seen.has(i)) { group.remove(m); st.packs.delete(i); }
        // --- rocket ---
        const rk = a.ccRocket;
        if (rk) {
          const o = p?.ccRocket?.born === rk.born ? p.ccRocket.position : rk.position;
          st.rocket.set(o.x + (rk.position.x - o.x) * k, o.y + (rk.position.y - o.y) * k, o.z + (rk.position.z - o.z) * k); st.rocketBorn = rk.born;
          if (once('r' + rk.born)) { const born = rk.born, d = rk.direction; vfx.rocket(() => st.rocketBorn === born ? st.rocket : null, now, true); vfx.cast({ x: st.rocket.x, y: st.rocket.y, z: st.rocket.z }, d, now, true); }
        } else st.rocketBorn = null;
        // --- Cloudburst flights ---
        const SM = r.rzSmk;
        if (SM && SM.length >= 4) for (let i = 0; i + 8 <= E.length; i += 8) {
          if (E[i + 1] !== 12) continue; const t0 = E[i]; if (t0 > T0) continue;
          let j = -1; for (let q = 0; q + 4 <= SM.length; q += 4) if (SM[q] >= t0 - 1e-3) { j = q; break; }
          if (j < 0 || T0 >= SM[j]) { st.smk?.delete(i); continue; }
          const smk = st.smk ??= new Map(); let from = smk.get(i); if (!from) { from = { x: pos.x, y: pos.y + 1.5, z: pos.z }; smk.set(i, from); }
          const to = { x: SM[j + 1], y: SM[j + 2], z: SM[j + 3] }, len = Math.hypot(to.x - from.x, to.y - from.y, to.z - from.z), dur = Math.max(.05, SM[j] - t0), u = Math.min(1, (T0 - t0) / dur), lift = Math.min(.6, len * .04);
          const o = smokeBall(); at(from, to, u, lift, o.ball.position); o.glow.position.copy(o.ball.position); o.ball.visible = o.glow.visible = true;
          o.trail.forEach((p, n) => { const back = u - (n + 1) * GAP / Math.max(.01, len); p.visible = back >= 0; if (back >= 0) at(from, to, back, lift, p.position); });
        }
        for (const kn of a.ccKnives ?? []) { const d = Math.max(0, now - kn.born / 128) * 60; if (d > kn.len) continue; const m = knife(); kd.set(kn.dir.x, kn.dir.y, kn.dir.z); m.position.set(kn.from.x + kn.dir.x * d, kn.from.y + kn.dir.y * d, kn.from.z + kn.dir.z * d); m.quaternion.setFromUnitVectors(fwd, kd); }
        const B = a.ccRocketBoom; if (B && snap.tick - B.tick < 60 && snap.tick >= B.tick && once('x' + B.tick)) vfx.rocketBoom(B, B.tick / 128, true);
      }
      for (let i = knifeUsed; i < knifePool.length; i++) knifePool[i].visible = false;
      for (let i = smokeUsed; i < smokePool.length; i++) { const o = smokePool[i]; o.ball.visible = o.glow.visible = false; for (const p of o.trail) p.visible = false; }
      for (const [id, st] of bots) if (st.seen !== snap.tick) { drop(st); bots.delete(id); }
      if (any || bots.size) vfx.update(now, camera);
    },
  };
}
