// Prime//2.0 Karambit (Valorant "HypeBeast2") from an FModel export: GLB mesh (5-bone knife that folds open on equip),
// PNG maps, its own 1P PSA clips. Variants: prime-karambit (Level 2) and prime-karambit-lv1. Each level is its own
// sigil family (vct-sigil-materials.mjs) because the equip differs: Lv2 spins the knife open, Lv1 is a plain draw.
// usage: node tools/import-prime-karambit.cjs <FModel Exports dir> <output aim-viewmodel dir>
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readGlb, accessor, arrays, addGlb, packMesh, convert, pack } = require('./valorant-melee-assets.cjs');

const [exportsDir, outArg] = process.argv.slice(2);
assert(exportsDir && outArg, 'usage: import-prime-karambit.cjs <FModel Exports dir> <output aim-viewmodel dir>');
const source = path.join(exportsDir, 'ShooterGame/Content/Equippables/Melee/HypeBeast2/1P');
const anims = path.join(source, 'Anims');
const output = path.resolve(outArg);
const repo = path.join(__dirname, '../app/site/aim-viewmodel');
fs.mkdirSync(output, { recursive: true });
const read = name => JSON.parse(fs.readFileSync(path.join(repo, name + '.json')));
const write = (name, manifest, entries) => {
  const { bytes, offsets } = pack(entries);
  fs.writeFileSync(path.join(output, name + '.json'), JSON.stringify({ ...manifest, offsets }));
  fs.writeFileSync(path.join(output, name + '.bin'), bytes);
  return offsets;
};

// Same arms rig, attach and S0 locomotion additives as the VCT 2025 Karambit (the Lv1 skin points its walk/run/jump at S0).
const base = read('vct-2025-karambit-standard');
const baseBytes = fs.readFileSync(path.join(repo, 'vct-2025-karambit.bin'));
const locomotion = read('vct-2025-karambit.motions');
const locoBytes = fs.readFileSync(path.join(repo, 'vct-2025-karambit.motions.bin'));
const block = (bytes, offsets, key) => { const [at, size] = offsets[key]; return [key, bytes.subarray(at, at + size)]; };

const glb = readGlb(path.join(source, 'Models/EQ_Melee_HypeBeast2_Skelmesh.glb'));
const joints = glb.json.skins[0].joints.map(i => glb.json.nodes[i]);
const bones = joints.map(n => n.name);
assert.deepEqual(bones, ['Skeleton', 'Root', 'Melee_Rotate_01', 'Melee_Rotate_02', 'Blade_Rotate']);
const parents = joints.map(n => joints.findIndex(p => p.children?.includes(glb.json.nodes.indexOf(n))));
assert.deepEqual(parents, [-1, 0, 1, 1, 1]);
// glTF (metres, Y up) -> packed: t = 100*[x,-z,y]; rotations likewise. Matches the PSA reference translations.
const skeleton = {
  names: bones, parents,
  t: joints.flatMap(n => { const [x, y, z] = n.translation ?? [0, 0, 0]; return [100 * x, -100 * z, 100 * y]; }),
  q: joints.flatMap(n => { const [x, y, z, w] = n.rotation ?? [0, 0, 0, 1]; return [x, -z, y, w]; })
};
assert(Math.abs([0, 1, 2, 3].reduce((s, k) => s + skeleton.q[k] * base.gun.skeleton.q[k], 0)) > .9999, 'root basis differs from VCT karambit');

const mesh = arrays();
addGlb(mesh, glb, bones, new Map([['EQ_Melee_Hypebeast2_MI', 0], ['Melee_HypeBeast2_Emissive', 1]]));
const gun = packMesh(mesh);
const tangents = glb.json.meshes[0].primitives.flatMap(p =>
  accessor(glb, p.attributes.TANGENT).flatMap(([x, y, z, sign]) => [x, -z, y, sign]));
assert.equal(tangents.length, gun.meta.verts * 4);

const clip = (name, rig = base.arms.skeleton) => convert(path.join(anims, 'FP_Core_Melee_HypeBeast2_' + name + '.psa'), rig);
function montage(file) {
  const items = [].concat(JSON.parse(fs.readFileSync(path.join(anims, file + '.json'))));
  const data = items.find(e => e.Type === 'AnimMontage').Properties;
  const [track] = data.SlotAnimTracks;
  assert.equal(track.AnimTrack.AnimSegments.length, 1, file);
  const [segment] = track.AnimTrack.AnimSegments;
  assert.equal(segment.AnimStartTime, 0, file);
  const sequence = segment.AnimReference.ObjectPath.split('/').pop().split('.')[0];
  const rig = sequence.startsWith('EQ_') ? skeleton : base.arms.skeleton;
  const { spec, bytes } = convert(path.join(anims, sequence + '.psa'), rig);
  assert(Math.abs(spec.duration - segment.AnimEndTime) < .001, file);
  return { bytes, spec: { ...spec, length: data.SequenceLength, rate: segment.AnimPlayRate,
    blendIn: data.BlendIn?.BlendTime ?? .25, blendOut: data.BlendOut?.BlendTime ?? .25,
    additiveDisable: [[0, 1, 'Linear', 0, 0]] } };
}

const idle = clip('IdlePose');
const attack1 = clip('Attack1');
const gunIdle = Buffer.from(Float32Array.from(bones.flatMap((_, i) =>
  [...skeleton.t.slice(i * 3, i * 3 + 3), ...skeleton.q.slice(i * 4, i * 4 + 4), 1, 1, 1])).buffer);
const { bytes: gunBytes, offsets } = pack([
  ['gun.mesh', gun.blob], ['gun.tangents', Buffer.from(Float32Array.from(tangents).buffer)],
  block(baseBytes, base.offsets, 'arms.mesh'), block(baseBytes, base.offsets, 'armsWalk.anim'),
  ['armsIdle.anim', idle.bytes], ['armsFire.anim', attack1.bytes], ['gunIdle.anim', gunIdle]
]);

// Attacks are shared by both levels (the Lv1 FXCs inherit the Lv2 montages); inspect plays the same clip.
const motions = { attack1: montage('FP_Core_Melee_HypeBeast2_Attack1_Montage'), attack2: montage('FP_Core_Melee_HypeBeast2_Attack2_Montage'),
  attack3: montage('FP_Core_Melee_HypeBeast2_Attack3_Montage'), heavy: montage('FP_Core_Melee_HypeBeast2_Attack_Alt_Montage'),
  inspect: montage('FP_Core_Melee_HypeBeast2_Lv2_Inspect_Montage') };
const equipSpec = m => ({ ...m.spec, rig: 'arms', blendOut: .1 });
const levels = {
  'prime-karambit': { label: 'Level 2', fx: 'prime-karambit-fx', arms: montage('FP_Core_Melee_HypeBeast2_Lv2_Equip_Montage'), knife: montage('EQ_Core_Melee_HypeBeast2_Equip_Montage') },
  'prime-karambit-lv1': { label: 'Level 1', fx: 'prime-karambit-fx-lv1', arms: montage('FP_Core_Melee_HypeBeast2_Equip_Lvl1_Montage'), knife: null }
};
for (const [from, to] of [['DF', 'color'], ['NM', 'normal'], ['AEM', 'aem'], ['MRS', 'mrs']])
  fs.copyFileSync(path.join(source, `Materials/Melee_Hypebeast2_${from}.png`), path.join(output, `prime-karambit-${to}.png`));

for (const [id, level] of Object.entries(levels)) {
  fs.writeFileSync(path.join(output, id + '.bin'), gunBytes);
  const equip = { readySeconds: .7, arms: equipSpec(level.arms) };
  const entries = [['arms.anim', level.arms.bytes]];
  if (level.knife) { equip.gun = { ...level.knife.spec, rig: 'gun', blendOut: .1 }; entries.push(['gun.anim', level.knife.bytes]); }
  write(id + '.equip', equip, entries);
  write(id + '.motions', {
    additives: locomotion.additives, attachBone: 'R_WeaponPoint', tScale: locomotion.tScale, qScale: locomotion.qScale,
    timing: { ...locomotion.timing, comboNumber: 3 },
    montages: Object.fromEntries(Object.entries(motions).map(([name, m]) => [name, m.spec]))
  }, [...Object.entries(motions).map(([name, m]) => [name + '.anim', m.bytes]),
    ...Object.keys(locomotion.additives).flatMap(name => [name + '.anim', name + '.hold']).map(key => block(locoBytes, locomotion.offsets, key))]);
  fs.writeFileSync(path.join(output, id + '.json'), JSON.stringify({
    toViewQuat: base.toViewQuat, camera: base.camera, attach: base.attach,
    gun: { ...gun.meta, skeleton, texture: 'prime-karambit-color.png', tangentOffset: offsets['gun.tangents'][0] },
    arms: base.arms,
    anims: { armsIdle: idle.spec, armsFire: attack1.spec, armsWalk: base.anims.armsWalk,
      gunIdle: { format: 'trs32', frames: 1, duration: 1, bones: bones.map((_, i) => i), hold: [] } },
    skinMaterials: [{ baseColorTexture: false, normalTexture: false, normalScale: 1, normalScaleY: -1,
      baseColorFactor: [1, 1, 1, 1], roughness: 1, metalness: 1, emissiveFactor: [1, 1, 1],
      alphaMode: 'OPAQUE', alphaCutoff: 0, doubleSided: false,
      materialMaps: { map: 'prime-karambit-color.png', normalMap: 'prime-karambit-normal.png', aoMap: 'prime-karambit-aem.png',
        roughnessMap: 'prime-karambit-mrs.png', metalnessMap: 'prime-karambit-mrs.png' },
      sigilSurface: { emission: 1, environment: null, rotation: 0 }, envMapIntensity: 1 },
    // Melee_HypeBeast2_Emissive: translucent grey-transmittance glow, Emissive Color 2961FF.
    { name: 'Melee_HypeBeast2_Emissive', baseColorTexture: false, normalTexture: false, normalScale: 1,
      baseColorFactor: [0.023, 0.119, 1, 0.6], roughness: 0.1, metalness: 0, emissiveFactor: [0.07, 0.36, 3],
      alphaMode: 'BLEND', doubleSided: true, materialMaps: {}, envMapIntensity: 1 }],
    skin: { id, name: 'Prime Karambit', variant: level.label, armsReplaced: false, viewEnvironment: 'studio-steel-v1' },
    primeKunai: { fx: level.fx, chroma: 'standard', combo: 3, object: 'prime-karambit-fx' },
    offsets
  }));
}
console.log(JSON.stringify({ output, verts: gun.meta.verts, tris: gun.meta.tris, groups: gun.meta.groups.length,
  montages: Object.fromEntries(Object.entries(motions).map(([n, m]) => [n, +m.spec.duration.toFixed(3)])),
  equip: Object.fromEntries(Object.entries(levels).map(([id, l]) => [id, [+l.arms.spec.duration.toFixed(3), l.knife && +l.knife.spec.duration.toFixed(3)]])) }));
