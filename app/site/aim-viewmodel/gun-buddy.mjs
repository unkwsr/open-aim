// VALORANT gun buddy (charm) runtime. Mounts a small skinned charm on the weapon's "Gun_Buddy"
// socket bone — the same mount pattern as evori-familiar.mjs (a skinned mesh parented to a gun bone,
// its own 3-bone skeleton, materials keyed off the gun's env map). Assets are produced by
// tools/import-gun-buddy.cjs into gun-buddy-radiant.{json,bin} + textures.
import {
  AdditiveBlending, Bone, BufferAttribute, BufferGeometry, DoubleSide, Group,
  MeshBasicMaterial, MeshStandardMaterial, Quaternion, Skeleton, SkinnedMesh, SRGBColorSpace, TextureLoader, Vector3
} from '/studio/vendor/three.module.js';

const base = '/aim-viewmodel/';
// Tunable attach correction, applied relative to the Gun_Buddy socket. Position in cm,
// quaternion (x,y,z,w), scale multiplier. Every weapon's socket rotation is identical
// ([-0.5,-0.5,-0.5,0.5]) so one correction fits all guns; only the socket position differs.
// 90° twist around the vertical (up) axis so the charm's front faces the camera, while it
// still hangs straight down. (A 90° rotation around X put it "on its side" — not wanted.)
export const ATTACH = { position: [0, 0, 0], quaternion: [0, 0, -0.7071067811865476, 0.7071067811865476], scale: 1 };

// Per-weapon rest-position nudge (cm, relative to the Gun_Buddy socket). "+X" = forward,
// "+Y" = the gun's left. Filled from per-gun testing; unlisted weapons get no offset.
export const WEAPON_OFFSETS = {
  classic: [1, 0, 0],
  bandit: [1, 0, 0],
  ghost: [0, 1, 0],
  stinger: [0, .5, 0],
  spectre: [0, .5, 0],
  bucky: [0, 1, 0],
  judge: [0, 1.5, 0],
  bulldog: [0, 1, 0],
  guardian: [0, 1.5, 0],
  phantom: [0, .5, 0],
  marshal: [0, 1, 0],
  outlaw: [0, 1.5, 0],
  ares: [0, .5, 0],
  odin: [0, 1.5, 0],
};
const FAMILIES = ['classic', 'ghost', 'bandit', 'warden', 'stinger', 'spectre', 'bucky', 'judge', 'bulldog', 'guardian', 'phantom', 'marshal', 'outlaw', 'ares', 'odin', 'vandal', 'sheriff', 'operator', 'shorty'];
export function weaponOf(manifest) {
  const tex = (manifest?.gun?.texture || '').toLowerCase();
  const id = (manifest?.skin?.id || '').toLowerCase();
  for (const w of FAMILIES) if (tex.includes(w) || id.includes(w)) return w;
  return '';
}

// ---- geometry-derived buddy clearance ------------------------------------------
// Some skins have a much wider body than the base model, so the charm — hung at the
// fixed Gun_Buddy socket — sinks into the gun. Rather than hard-coding a per-skin nudge,
// derive the required push from the gun's own bind-pose vertices: find the side the socket
// sits on, measure how far the body sticks out under the charm's footprint, and move the
// charm out until its inner face clears that surface. This runs in bind/model space, so it
// is stable regardless of the equip animation.
function qMul(a, b) {
  const [ax, ay, az, aw] = a, [bx, by, bz, bw] = b;
  return [
    aw * bx + ax * bw + ay * bz - az * by,
    aw * by - ax * bz + ay * bw + az * bx,
    aw * bz + ax * by - ay * bx + az * bw,
    aw * bw - ax * bx - ay * by - az * bz,
  ];
}
function qRot(q, v) {
  const [x, y, z, w] = q, [vx, vy, vz] = v;
  const ix = w * vx + y * vz - z * vy, iy = w * vy + z * vx - x * vz;
  const iz = w * vz + x * vy - y * vx, iw = -x * vx - y * vy - z * vz;
  return [
    ix * w + iw * -x + iy * -z - iz * -y,
    iy * w + iw * -y + iz * -x - ix * -z,
    iz * w + iw * -z + ix * -y - iy * -x,
  ];
}
function qInv(q) { return [-q[0], -q[1], -q[2], q[3]]; }

function boneBindWorld(sk, idx) {
  const memo = new Array(sk.names.length);
  function get(i) {
    if (memo[i]) return memo[i];
    const p = sk.parents[i];
    const tp = [sk.t[i * 3], sk.t[i * 3 + 1], sk.t[i * 3 + 2]];
    const tq = [sk.q[i * 4], sk.q[i * 4 + 1], sk.q[i * 4 + 2], sk.q[i * 4 + 3]];
    let r;
    if (p >= 0) {
      const pw = get(p), rp = qRot(pw.q, tp);
      r = { p: [pw.p[0] + rp[0], pw.p[1] + rp[1], pw.p[2] + rp[2]], q: qMul(pw.q, tq) };
    } else r = { p: tp, q: tq };
    memo[i] = r;
    return r;
  }
  return get(idx);
}

// Extra offset (socket-local, cm) that lifts the charm clear of the gun body. Returns
// [0,0,0] when the charm already clears (or the gun has no buddy socket).
export function clearanceOffset(manifest, gunPositions, pack, weapon) {
  const sk = manifest?.gun?.skeleton;
  const idx = sk?.names ? sk.names.indexOf('Gun_Buddy') : -1;
  if (idx < 0 || !gunPositions || !gunPositions.length || !pack?.data?.mesh) return [0, 0, 0];
  const buddyVerts = pack.data.mesh.verts;
  const [bOff] = pack.data.offsets.mesh;
  const bp = new Float32Array(pack.bin, bOff, buddyVerts * 3);

  const socket = boneBindWorld(sk, idx);
  const woff = WEAPON_OFFSETS[weapon] || [0, 0, 0];
  const base = [ATTACH.position[0] + woff[0], ATTACH.position[1] + woff[1], ATTACH.position[2] + woff[2]];
  const rb = qRot(socket.q, base);
  const offPos = [socket.p[0] + rb[0], socket.p[1] + rb[1], socket.p[2] + rb[2]];
  const offQ = qMul(socket.q, ATTACH.quaternion);
  const s = ATTACH.scale || 1;

  // charm bounding box in gun bind space
  let bmn = [Infinity, Infinity, Infinity], bmx = [-Infinity, -Infinity, -Infinity];
  for (let i = 0; i < buddyVerts; i++) {
    const r = qRot(offQ, [bp[i * 3] * s, bp[i * 3 + 1] * s, bp[i * 3 + 2] * s]);
    for (let k = 0; k < 3; k++) {
      const v = offPos[k] + r[k];
      if (v < bmn[k]) bmn[k] = v;
      if (v > bmx[k]) bmx[k] = v;
    }
  }

  const n = gunPositions.length / 3;
  // Which side is the socket on? Compare it with the gun's cross-section at the socket.
  const R = 6, R2 = R * R;
  let lmin = Infinity, lmax = -Infinity;
  for (let i = 0; i < n; i++) {
    const dx = gunPositions[i * 3] - socket.p[0], dz = gunPositions[i * 3 + 2] - socket.p[2];
    if (dx * dx + dz * dz > R2) continue;
    const y = gunPositions[i * 3 + 1];
    if (y < lmin) lmin = y;
    if (y > lmax) lmax = y;
  }
  const sign = isFinite(lmin) && isFinite(lmax) ? (socket.p[1] >= (lmin + lmax) / 2 ? 1 : -1) : 1;

  // Widest body vertex under the charm's footprint (muzzle/up axes), on that side.
  const pad = .5;
  const x0 = bmn[0] - pad, x1 = bmx[0] + pad, z0 = bmn[2] - pad, z1 = bmx[2] + pad;
  let surf = sign > 0 ? -Infinity : Infinity;
  for (let i = 0; i < n; i++) {
    const x = gunPositions[i * 3], y = gunPositions[i * 3 + 1], z = gunPositions[i * 3 + 2];
    if (x < x0 || x > x1 || z < z0 || z > z1) continue;
    if (sign > 0 ? y > surf : y < surf) surf = y;
  }
  if (!isFinite(surf)) return [0, 0, 0];

  const margin = .6;
  const inner = sign > 0 ? bmn[1] : bmx[1];
  const push = sign > 0 ? surf + margin - inner : inner - (surf - margin);
  if (push <= .0001) return [0, 0, 0];

  // gun side axis -> socket-local direction (offset.position is applied in socket space)
  const d = qRot(qInv(socket.q), [0, sign, 0]);
  return [d[0] * push, d[1] * push, d[2] * push];
}

// Procedural charm motion (stand-in for the real GN_Buddies_RankEP2_Anim charm idle + physics).
// swing = gentle pendulum angle around the forward axis (radians), spin = the coin's rotation
// around its vertical axis (radians/s). Tune these; the real clip can replace the swing later.
const SWAY = { freq: 1.6, swing: .06, spin: 1.0 };

// per-buddy asset cache (id -> {data, bin}); loaded from gun-buddy-<id>.{json,bin}
const packCache = new Map();
export function loadBuddy(id) {
  if (!id || id === 'none') return Promise.resolve(null);
  // All variations share one model; red and purple are recoloured in build().
  if (id.startsWith('midnight-')) {
    const recolor = id === 'midnight-red' ? [0.9, 0.03, 0.06] : id.startsWith('midnight-purple') ? [0.36, 0.06, 0.85] : null;
    return loadBuddy('midnight').then(pack => pack && { ...pack, recolor });
  }
  if (!packCache.has(id)) {
    packCache.set(id, (async () => {
      const stem = 'gun-buddy-' + id;
      const [data, bin] = await Promise.all([
        fetch(base + stem + '.json').then(r => { if (!r.ok) throw Error(stem + ' json ' + r.status); return r.json(); }),
        fetch(base + stem + '.bin').then(r => { if (!r.ok) throw Error(stem + ' bin ' + r.status); return r.arrayBuffer(); }),
      ]);
      return { data, bin };
    })().catch(error => { console.warn('gun buddy "' + id + '" unavailable', error); packCache.delete(id); return null; }));
  }
  return packCache.get(id);
}

// selected buddy id for a weapon ('none' = no buddy); default 'radiant' until one is chosen.
// buddy-seasons-v1: only buddies earned on the Leaderboards ("es-buddy-unlocks", buddy-collection.js) are shown.
const FREE_BUDDIES = new Set(['midnight', 'midnight-original', 'midnight-red', 'midnight-purple', 'midnight-purple-aura']);
function buddyFor(weapon) {
  let saved = null, have = [];
  try { saved = localStorage.getItem('es-gun-buddy-' + weapon); } catch {}
  try { const v = JSON.parse(localStorage.getItem('es-buddy-unlocks') || '[]'); if (Array.isArray(v)) have = v; } catch {}
  if (saved === 'none') return 'none';
  if (saved && (FREE_BUDDIES.has(saved) || have.includes(saved))) return saved;
  return have.includes('radiant') ? 'radiant' : have.includes('immortal') ? 'immortal' : 'none';
}

function texture(loader, file, srgb, owned) {
  const t = loader.load(base + file);
  t.flipY = false; t.anisotropy = 16;
  if (srgb) t.colorSpace = SRGBColorSpace;
  owned.push(t);
  return t;
}

export function build({ data, bin, recolor }, envMap, owned) {
  const sk = data.skeleton, bones = sk.names.map((name, i) => {
    const b = new Bone(); b.name = 'buddy:' + name;
    b.position.fromArray(sk.t, i * 3); b.quaternion.fromArray(sk.q, i * 4); return b;
  });
  sk.parents.forEach((p, i) => { if (p >= 0) bones[p].add(bones[i]); });

  const [offset] = data.offsets.mesh, n = data.mesh.verts, tris = data.mesh.tris;
  let at = offset;
  const take = (Type, count) => { const a = new Type(bin, at, count); at += count * Type.BYTES_PER_ELEMENT; return a; };
  const geometry = new BufferGeometry();
  geometry.setAttribute('position', new BufferAttribute(take(Float32Array, n * 3), 3));
  geometry.setAttribute('normal', new BufferAttribute(take(Float32Array, n * 3), 3));
  geometry.setAttribute('uv', new BufferAttribute(take(Float32Array, n * 2), 2));
  geometry.setAttribute('skinIndex', new BufferAttribute(take(Uint8Array, n * 4), 4));
  geometry.setAttribute('skinWeight', new BufferAttribute(take(Uint8Array, n * 4), 4, true));
  geometry.setIndex(new BufferAttribute(take(Uint16Array, tris * 3), 1));
  for (const g of data.mesh.groups) geometry.addGroup(g.start, g.count, g.materialIndex);
  owned.push(geometry);

  const loader = new TextureLoader();
  const materials = data.materials.map(slot => {
    if (slot.type === 'glow') {
      // unlit additive aura; colour comes from the buddy manifest (MI "Colors" hex).
      const m = new MeshBasicMaterial({ blending: AdditiveBlending, transparent: true, depthWrite: false, toneMapped: false });
      if (slot.tint) m.color.setRGB(...slot.tint);
      m.name = 'buddy:glow'; return m;
    }
    if (slot.type === 'decal') {
      // masked coin face: white logo on a transparent background. The logo texture is a white
      // glyph on a black box, so the same texture is used as alphaMap (green channel) to drop
      // the black box, and tinted with the rank's decal colour from the MI.
      const map = texture(loader, slot.color, true, owned);
      const m = new MeshStandardMaterial({ map, alphaMap: map, alphaTest: .4, side: DoubleSide, roughness: .4, metalness: .6 });
      if (slot.tint) m.color.setRGB(...slot.tint);
      else m.color.setRGB(1, 1, 1);
      m.name = 'buddy:decal'; return m;
    }
    // Buddy_RankEP1_*_MI body: metallic (Metallic/Roughness Low-Med 0.3). Note: the exported
    // MRS texture packs Metallic/Roughness/Specular (not AO in R), so do not bind it as aoMap.
    const orm = texture(loader, slot.orm, false, owned);
    const m = new MeshStandardMaterial({
      map: texture(loader, slot.color, true, owned),
      normalMap: texture(loader, slot.normal, false, owned),
      roughnessMap: orm, metalnessMap: orm,
      roughness: .3, metalness: .3, envMap: envMap, envMapIntensity: 1.5,
    });
    if (slot.tint) m.color.setRGB(...slot.tint);
    m.name = 'buddy:body'; return m;
  });
  if (recolor) for (const mat of materials) {
    // keep the texture's light and shade, replace its colour
    const rgb = recolor.map(v => v.toFixed(3)).join(', ');
    mat.onBeforeCompile = shader => {
      shader.fragmentShader = shader.fragmentShader.replace('#include <map_fragment>',
        `#include <map_fragment>
        diffuseColor.rgb = vec3(${rgb}) * (dot(diffuseColor.rgb, vec3(0.2126, 0.7152, 0.0722)) * 2.2 + 0.08);`);
    };
    mat.customProgramCacheKey = () => 'midnight-' + rgb;
    mat.emissive?.setRGB(recolor[0] * 0.12, recolor[1] * 0.12, recolor[2] * 0.12);
  }
  owned.push(...materials);

  const mesh = new SkinnedMesh(geometry, materials);
  mesh.name = 'gun:buddy-' + (data.id || 'buddy'); mesh.frustumCulled = false;
  const group = new Group(); group.name = 'buddy-' + (data.id || 'buddy');
  group.add(bones[0], mesh);
  group.updateMatrixWorld(true);
  mesh.bind(new Skeleton(bones));
  return { group, mesh, bones };
}

export function createGunBuddy(gun, manifest) {
  const weapon = weaponOf(manifest);
  const buddyId = buddyFor(weapon);
  if (!buddyId || buddyId === 'none') return null;
  const bones = gun?.skeleton?.bones;
  const sk = manifest?.gun?.skeleton;
  const idx = sk?.names?.indexOf('Gun_Buddy') ?? -1;
  const mount = bones?.find(b => b.name === 'Gun_Buddy');
  if (!mount || idx < 0) return null;
  // The buddy lives at the Gun_Buddy socket's *bind* pose. The equip clip animates that socket
  // to a different pose (so a buddy parented to it gets dragged and "pops"), so we hang the
  // buddy off the socket's parent at the bind offset instead — it then tracks the gun only.
  const socket = new Group(); socket.name = 'buddy-radiant-socket';
  socket.position.fromArray(sk.t.slice(idx * 3, idx * 3 + 3));
  socket.quaternion.fromArray(sk.q.slice(idx * 4, idx * 4 + 4));

  const material = Array.isArray(gun.material) ? gun.material.find(m => m?.envMap) : gun.material;
  const woff = WEAPON_OFFSETS[weapon] || [0, 0, 0];
  const gunPositions = gun.geometry?.attributes?.position?.array || null;
  const owned = [];
  let rig = null, disposed = false, bindQ = null, t0 = 0;
  const _q = new Quaternion(), _ax = new Vector3();
  loadBuddy(buddyId).then(pack => {
    if (!pack || disposed) return;
    rig = build(pack, material?.envMap ?? null, owned);
    bindQ = rig.bones.map(b => b.quaternion.clone());
    t0 = performance.now() / 1000;
    const extra = clearanceOffset(manifest, gunPositions, pack, weapon);
    const offset = new Group(); offset.name = 'buddy-radiant-offset';
    offset.position.fromArray([ATTACH.position[0] + woff[0] + extra[0], ATTACH.position[1] + woff[1] + extra[1], ATTACH.position[2] + woff[2] + extra[2]]);
    offset.quaternion.fromArray(ATTACH.quaternion);
    offset.scale.setScalar(ATTACH.scale);
    offset.add(rig.group);
    socket.add(offset);
    (mount.parent ?? mount).add(socket);
  });
  return {
    update(visible) {
      if (!rig || !bindQ) return;
      rig.group.visible = !!visible;
      if (!visible) return;
      const el = performance.now() / 1000 - t0;
      // gentle pendulum sway of the whole charm around the forward axis
      _ax.set(1, 0, 0); _q.setFromAxisAngle(_ax, Math.sin(el * SWAY.freq) * SWAY.swing);
      rig.bones[0].quaternion.copy(bindQ[0]).multiply(_q);
      // the inner disc spins around its vertical axis (only the inner part, not the whole charm)
      _ax.set(0, 0, 1); _q.setFromAxisAngle(_ax, el * SWAY.spin);
      rig.bones[2].quaternion.copy(bindQ[2]).multiply(_q);
    },
    dispose() { disposed = true; socket.removeFromParent(); for (const o of owned) o.dispose(); }
  };
}
