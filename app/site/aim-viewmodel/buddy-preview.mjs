// Live 3D preview for the Buddy Collection: renders the equipped weapon (current skin) with a
// chosen buddy attached, on a <canvas>. Reuses the buddy loader/build from gun-buddy.mjs and the
// same packed mesh layout the first-person viewmodel uses.
//
// Stored (manifest / note) frame: +X = muzzle (forward), +Y = the gun's left, +Z = up. The
// preview pivot rotates this into a horizontal, upright side view (muzzle left, stock right).
// Rigid parts (scope / scopeGlass / magazine) are baked into the gun's bind-pose space, so they
// are static meshes sibling to the skinned gun mesh.
import {
  Box3, DirectionalLight, Group, HemisphereLight, Mesh, MeshStandardMaterial, DoubleSide,
  PerspectiveCamera, Scene, Skeleton, SkinnedMesh, SRGBColorSpace, TextureLoader, Vector3, WebGLRenderer,
  Bone, BufferAttribute, BufferGeometry,
} from '/studio/vendor/three.module.js';
import { loadBuddy, build as buildBuddy, ATTACH, WEAPON_OFFSETS, weaponOf, clearanceOffset } from './gun-buddy.mjs';

const base = '/aim-viewmodel/';
const loader = new TextureLoader();

function loadWeapon(stem) {
  return Promise.all([
    fetch(base + stem + '.json').then(r => (r.ok ? r.json() : Promise.reject(Error(stem + ' json ' + r.status)))),
    fetch(base + stem + '.bin').then(r => (r.ok ? r.arrayBuffer() : Promise.reject(Error(stem + ' bin ' + r.status)))),
  ]).then(([data, bin]) => ({ data, bin }));
}

function tex(file, srgb, owned) {
  const t = loader.load(base + file);
  t.flipY = false; t.anisotropy = 16;
  if (srgb) t.colorSpace = SRGBColorSpace;
  owned.push(t);
  return t;
}

// Read a packed mesh block (position/normal/uv, joints/weights, u16 indices) into a BufferGeometry.
// `at` is the byte offset from `data.offsets[block]`; skinned meshes also get skinIndex/skinWeight.
function packedGeometry(bin, offset, verts, tris, owned, skinned) {
  let at = offset;
  const take = (Type, count) => { const a = new Type(bin, at, count); at += count * Type.BYTES_PER_ELEMENT; return a; };
  const geometry = new BufferGeometry();
  geometry.setAttribute('position', new BufferAttribute(take(Float32Array, verts * 3), 3));
  geometry.setAttribute('normal', new BufferAttribute(take(Float32Array, verts * 3), 3));
  geometry.setAttribute('uv', new BufferAttribute(take(Float32Array, verts * 2), 2));
  if (skinned) {
    geometry.setAttribute('skinIndex', new BufferAttribute(take(Uint8Array, verts * 4), 4));
    geometry.setAttribute('skinWeight', new BufferAttribute(take(Uint8Array, verts * 4), 4, true));
  } else {
    take(Uint8Array, verts * 4); take(Uint8Array, verts * 4); // baked, unused
  }
  geometry.setIndex(new BufferAttribute(take(Uint16Array, tris * 3), 1));
  owned.push(geometry);
  return geometry;
}

// Build the gun's first-person skinned mesh plus its rigid parts (scope / scopeGlass / magazine /
// silencer), all in the gun's bind-pose space. Arms + animations are skipped.
function buildGun({ data, bin }, owned) {
  const g = data.gun, sk = g.skeleton;
  const bones = sk.names.map((name, i) => {
    const b = new Bone(); b.name = 'gun:' + name;
    b.position.fromArray(sk.t, i * 3); b.quaternion.fromArray(sk.q, i * 4); return b;
  });
  sk.parents.forEach((p, i) => { if (p >= 0) bones[p].add(bones[i]); });

  const [meshOffset] = data.offsets['gun.mesh'];
  const geometry = packedGeometry(bin, meshOffset, g.verts, g.tris, owned, true);
  for (const grp of (g.groups || [])) geometry.addGroup(grp.start, grp.count, grp.materialIndex);

  const orm = g.ormTexture ? tex(g.ormTexture, false, owned) : null;
  const gunMat = new MeshStandardMaterial({
    map: g.texture ? tex(g.texture, true, owned) : null,
    normalMap: g.normalTexture ? tex(g.normalTexture, false, owned) : null,
    aoMap: orm, roughnessMap: orm, metalnessMap: orm,
    roughness: orm ? 1 : .55, metalness: orm ? 1 : .35,
    emissiveMap: g.emissiveTexture ? tex(g.emissiveTexture, true, owned) : null,
  });
  if (g.emissiveTexture) gunMat.emissive.setRGB(1, 1, 1);
  owned.push(gunMat);

  const group = new Group(); group.name = 'preview:gun';
  const mesh = new SkinnedMesh(geometry, gunMat);
  mesh.name = 'preview:gun:mesh'; mesh.frustumCulled = false;
  group.add(bones[0], mesh);
  group.updateMatrixWorld(true);
  mesh.bind(new Skeleton(bones));

  // Rigid parts: any offset block `<name>.mesh` except gun/arms. Static, baked to bind pose.
  for (const key of Object.keys(data.offsets || {})) {
    if (!key.endsWith('.mesh') || key === 'gun.mesh' || key === 'arms.mesh') continue;
    const name = key.slice(0, -'.mesh'.length);
    // The spare magazine is carried off-gun (in the other hand / on the belt); showing it at
    // its bind pose leaves it floating beside the weapon, so skip it here.
    if (/spare/i.test(name)) continue;
    const part = data[name];
    if (!part || typeof part.verts !== 'number') continue;
    const [off] = data.offsets[key];
    const g2 = packedGeometry(bin, off, part.verts, part.tris, owned, false);
    let mat;
    let shared = false;
    if (/glass/i.test(name)) {
      mat = new MeshStandardMaterial({ color: 0xbcd6e6, transparent: true, opacity: .3, roughness: .05, metalness: 0, side: DoubleSide, depthWrite: false });
    } else if (part.texture) {
      mat = new MeshStandardMaterial({ map: tex(part.texture, true, owned), roughness: .55, metalness: .35 });
    } else {
      mat = gunMat; shared = true; // magazine / bare part shares the skin look
    }
    if (!shared) owned.push(mat);
    const partMesh = new Mesh(g2, mat);
    partMesh.name = 'preview:gun:' + name; partMesh.frustumCulled = false;
    group.add(partMesh);
  }

  return { group, mesh, bones, skeleton: sk };
}

function frameCamera(camera, object) {
  object.updateMatrixWorld(true);
  const box = new Box3().setFromObject(object);
  const center = box.getCenter(new Vector3());
  const size = box.getSize(new Vector3());
  // Fit the whole model (gun + rigid parts + buddy) inside the stage. Derive the camera distance
  // from the actual bounds and the live aspect ratio so the gun stays horizontal, centered and
  // fills the frame without cropping the muzzle, stock, scope or charm.
  const vFov = camera.fov * Math.PI / 180;
  const aspect = camera.aspect || 1;
  const margin = 1.12;
  const distV = (size.y * .5) / Math.tan(vFov * .5) * margin;
  const distH = (size.x * .5) / (Math.tan(vFov * .5) * aspect) * margin;
  const dist = Math.max(distV, distH, size.z) + size.z * .5;
  // Straight-on from the buddy side (the gun's left, +Z after the pivot rotation), centered.
  camera.position.set(center.x, center.y, center.z + dist);
  camera.lookAt(center.x, center.y, center.z);
  camera.near = .1; camera.far = dist * 12;
  camera.updateProjectionMatrix();
}

export function mountPreview(canvas) {
  let renderer;
  try { renderer = new WebGLRenderer({ canvas, antialias: true, alpha: true }); renderer.setPixelRatio(Math.min(window.devicePixelRatio || 1, 2)); }
  catch { return null; }

  const scene = new Scene();
  const camera = new PerspectiveCamera(40, 1, .1, 2000);
  scene.add(new HemisphereLight(0xffffff, 0x333844, 1.4));
  const key = new DirectionalLight(0xffffff, 1.6); key.position.set(30, 40, 70); scene.add(key);
  const rim = new DirectionalLight(0xaaccff, .6); rim.position.set(-40, -20, -30); scene.add(rim);

  const pivot = new Group(); pivot.name = 'preview:pivot'; scene.add(pivot);
  // Manifest/note frame: +X = muzzle, +Z = up, +Y = the gun's left. Rotate 180° about (0,1,1)
  // so the gun stands horizontal with the muzzle to the left, the stock to the right, upright,
  // and its left side (where the buddy hangs) facing the camera.
  pivot.quaternion.setFromAxisAngle(new Vector3(0, 1, 1).normalize(), Math.PI);

  const owned = [];
  let disposed = false, raf = 0;

  function resize() {
    const w = canvas.clientWidth || canvas.width || 320, h = canvas.clientHeight || canvas.height || 240;
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    if (pivot.children.length) frameCamera(camera, pivot);
  }

  function set(stem, id) {
    const prev = owned.splice(0, owned.length);
    while (pivot.children.length) pivot.remove(pivot.children[0]);
    const apply = ([gunPack, buddyPack]) => {
      if (disposed) { prev.forEach(o => o.dispose()); return; }
      prev.forEach(o => o.dispose());

      const gun = buildGun(gunPack, owned);
      pivot.add(gun.group);

      if (buddyPack && id !== 'none') {
        const buddy = buildBuddy(buddyPack, null, owned);
        const w = weaponOf(gunPack.data) || stem;
        const woff = WEAPON_OFFSETS[w] || [0, 0, 0];
        const extra = clearanceOffset(gunPack.data, gun.mesh.geometry.attributes.position.array, buddyPack, w);
        const idx = gun.skeleton.names.indexOf('Gun_Buddy');
        const mount = gun.bones.find(b => b.name === 'gun:Gun_Buddy');
        if (idx >= 0 && mount && mount.parent) {
          const socket = new Group(); socket.name = 'preview:buddy-socket';
          socket.position.fromArray(gun.skeleton.t.slice(idx * 3, idx * 3 + 3));
          socket.quaternion.fromArray(gun.skeleton.q.slice(idx * 4, idx * 4 + 4));
          const offset = new Group(); offset.name = 'preview:buddy-offset';
          offset.position.fromArray([ATTACH.position[0] + woff[0] + extra[0], ATTACH.position[1] + woff[1] + extra[1], ATTACH.position[2] + woff[2] + extra[2]]);
          offset.quaternion.fromArray(ATTACH.quaternion);
          offset.scale.setScalar(ATTACH.scale);
          offset.add(buddy.group);
          socket.add(offset);
          mount.parent.add(socket);
        }
      }

      resize();
    };
    Promise.all([loadWeapon(stem), id && id !== 'none' ? loadBuddy(id) : Promise.resolve(null)])
      .then(apply)
      .catch(err => { console.warn('buddy preview:', err); prev.forEach(o => o.dispose()); });
  }

  function loop() {
    if (disposed) return;
    raf = requestAnimationFrame(loop);
    renderer.render(scene, camera);
  }
  loop();
  resize();
  const ro = typeof ResizeObserver !== 'undefined' ? new ResizeObserver(() => resize()) : null;
  ro?.observe(canvas);

  return {
    set,
    dispose() { ro?.disconnect(); disposed = true; cancelAnimationFrame(raf); for (const o of owned.splice(0)) o.dispose(); while (pivot.children.length) pivot.remove(pivot.children[0]); renderer.dispose(); }
  };
}
