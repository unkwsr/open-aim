// Evori Dreamwings Vandal: the cat familiar that leaves the rail during reload and inspect (tools/import-evori-vandal.mjs ->
// evori-familiar.{json,bin} + maps). A skinned mesh mounted at the gun's scene-root bone, sampled on the same clock as the
// gun's reload / inspect tracks (the loader calls set() from those samplers; marker evori-familiar-v1). Its own scale keys
// hide it while the gun's cat head is on the rail. Hidden on any frame without a set() call.
import {
  Bone, BufferAttribute, BufferGeometry, Group, MeshBasicMaterial, MeshStandardMaterial, Quaternion, Skeleton, SkinnedMesh,
  SRGBColorSpace, TextureLoader, Vector3
} from '/studio/vendor/three.module.js';

const base = '/aim-viewmodel/';
let assets = null;
function loadAssets() {
  if (!assets) assets = (async () => {
    const [data, bin] = await Promise.all([fetch(base + 'evori-familiar.json').then(r => r.json()), fetch(base + 'evori-familiar.bin').then(r => r.arrayBuffer())]);
    return { data, bin };
  })().catch(error => { console.warn('Evori familiar unavailable', error); assets = null; return null; });
  return assets;
}

function texture(loader, file, srgb, owned) {
  const t = loader.load(base + file); t.flipY = false; t.anisotropy = 16; if (srgb) t.colorSpace = SRGBColorSpace; owned.push(t); return t;
}

function build({ data, bin }, environment, owned) {
  const sk = data.skeleton, bones = sk.names.map((name, i) => {
    const b = new Bone(); b.name = 'evori-familiar:' + name;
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
  const loader = new TextureLoader(), m = data.materials.body;
  const orm = texture(loader, m + '-orm.png', false, owned);
  const body = new MeshStandardMaterial({ map: texture(loader, m + '-color.png', true, owned), normalMap: texture(loader, m + '-normal.png', false, owned),
    aoMap: orm, roughnessMap: orm, metalnessMap: orm, roughness: 1, metalness: .5, envMap: environment, envMapIntensity: 1.3,
    emissiveMap: texture(loader, m + '-emissive.png', true, owned) });
  body.emissive.setRGB(1, 1, 1);
  const eyeMap = texture(loader, data.materials.eye, true, owned);
  const eye = new MeshBasicMaterial({ map: eyeMap, alphaTest: .4, side: 2, toneMapped: false });
  const mouth = new MeshBasicMaterial({ side: 2 }); mouth.color.setRGB(...data.materials.mouth);
  owned.push(body, eye, mouth);
  const mesh = new SkinnedMesh(geometry, [mouth, body, eye]);
  mesh.name = 'gun:evori-familiar'; mesh.frustumCulled = false;
  const group = new Group(); group.name = 'evori-familiar';
  group.add(bones[0], mesh);
  group.updateMatrixWorld(true);
  mesh.bind(new Skeleton(bones));
  const clips = Object.fromEntries(Object.entries(data.clips).map(([k, spec]) => {
    const [o, len] = data.offsets[k + '.anim']; return [k, { spec, frames: new Float32Array(bin, o, len / 4) }];
  }));
  return { group, mesh, bones, clips };
}

const GRACE_MS = 80;
const qa = new Quaternion(), qb = new Quaternion(), va = new Vector3(), vb = new Vector3();
function sample(rig, clip, time) {
  const { spec, frames } = clip, count = rig.bones.length;
  const f = Math.max(0, Math.min(spec.frames - 1, time / spec.duration * spec.frames)), f0 = Math.floor(f), f1 = Math.min(spec.frames - 1, f0 + 1), a = f - f0;
  for (let i = 0; i < count; i++) {
    const o0 = (f0 * count + i) * 10, o1 = (f1 * count + i) * 10, b = rig.bones[i];
    b.position.copy(va.fromArray(frames, o0).lerp(vb.fromArray(frames, o1), a));
    b.quaternion.copy(qa.fromArray(frames, o0 + 3).slerp(qb.fromArray(frames, o1 + 3), a));
    b.scale.copy(va.fromArray(frames, o0 + 7).lerp(vb.fromArray(frames, o1 + 7), a));
  }
}

export function createEvoriFamiliar(gun, manifest) {
  if (manifest?.skin?.id !== 'evori-vandal-pink') return null;
  const mount = gun.skeleton?.bones.find(bone => bone.name === 'Skeleton') ?? gun.skeleton?.bones[0];
  if (!mount) return null;
  const material = Array.isArray(gun.material) ? gun.material.find(m => m?.envMap) : gun.material;
  const owned = [];
  let rig = null, disposed = false, pending = null;
  loadAssets().then(pack => {
    if (!pack || disposed) return;
    rig = build(pack, material?.envMap ?? null, owned);
    rig.group.visible = false; mount.add(rig.group);
  });
  return {
    // which: 'reload' | 'inspect'; time: seconds into the shared clip (same value the gun track is sampled at)
    set(which, time) { pending = [which, time, performance.now()]; },
    update(visible) {
      if (!rig) return;
      // Keep the last sampled pose through a short gap (a frame where the sampler did not run) so the cat does not
      // flicker; an interrupted reload / inspect hides it after GRACE_MS.
      const job = pending && performance.now() - pending[2] < GRACE_MS ? pending : null;
      rig.group.visible = !!(visible && job && rig.clips[job[0]] && job[1] >= 0 && job[1] < rig.clips[job[0]].spec.duration);
      if (rig.group.visible) sample(rig, rig.clips[job[0]], job[1]);
    },
    dispose() { disposed = true; rig?.group.removeFromParent(); for (const o of owned) o.dispose(); }
  };
}
