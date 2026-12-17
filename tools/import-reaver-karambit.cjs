// Reaver Karambit (Valorant "Soulstealer2") from an FModel export: GLB mesh, PNG maps, S0 karambit PSA clips.
// usage: node tools/import-reaver-karambit.cjs <FModel Exports dir> [output aim-viewmodel dir]
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readGlb, accessor, arrays, addGlb, packMesh, convert, pack } = require('./valorant-melee-assets.cjs');

const exportsDir = process.argv[2];
assert(exportsDir, 'Pass the FModel Output/Exports directory.');
const melee = path.join(exportsDir, 'ShooterGame/Content/Equippables/Melee');
const source = path.join(melee, 'Soulstealer2');
const clips = path.join(melee, 'S0/1P/Anims');
const output = path.resolve(process.argv[3] || path.join(__dirname, '../app/site/aim-viewmodel'));
const family = 'reaver-karambit';
const read = name => JSON.parse(fs.readFileSync(path.join(output, name + '.json')));
const write = (name, manifest, entries) => {
  const { bytes, offsets } = pack(entries);
  fs.writeFileSync(path.join(output, name + '.json'), JSON.stringify({ ...manifest, offsets }));
  fs.writeFileSync(path.join(output, name + '.bin'), bytes);
  return offsets;
};

// Same S0 karambit rig and clips as the VCT 2025 Karambit, so its arms, attach and locomotion carry over.
const base = read('vct-2025-karambit-standard');
const baseBytes = fs.readFileSync(path.join(output, 'vct-2025-karambit.bin'));
const locomotion = read('vct-2025-karambit.motions');
const locoBytes = fs.readFileSync(path.join(output, 'vct-2025-karambit.motions.bin'));
const block = (bytes, offsets, key) => { const [at, size] = offsets[key]; return [key, bytes.subarray(at, at + size)]; };

const glb = readGlb(path.join(source, 'Models/EQ_Melee_Soulstealer2_Lv1_Skelmesh.glb'));
const bones = glb.json.skins[0].joints.map(i => glb.json.nodes[i].name);
assert.deepEqual(bones, ['Skeleton', 'Root']);
const [rx, ry, rz, rw] = glb.json.nodes[glb.json.skins[0].joints[0]].rotation;
assert(Math.abs([rx, -rz, ry, rw].reduce((s, v, k) => s + v * base.gun.skeleton.q[k], 0)) > .9999, 'root basis differs from VCT karambit');
const mesh = arrays();
addGlb(mesh, glb, bones, new Map([['Melee_Soulstealer2_MI', 0]]));
const gun = packMesh(mesh);
const tangents = glb.json.meshes[0].primitives.flatMap(p =>
  accessor(glb, p.attributes.TANGENT).flatMap(([x, y, z, sign]) => [x, -z, y, sign]));
assert.equal(tangents.length, gun.meta.verts * 4);
const skeleton = { names: bones, parents: [-1, 0], t: [0, 0, 0, 0, 0, 0], q: base.gun.skeleton.q };

const clip = name => convert(path.join(clips, 'FP_Core_Melee_Karambit_S0_' + name + '.psa'), base.arms.skeleton);
function montage(name) {
  const data = JSON.parse(fs.readFileSync(path.join(source, 'Anims', `FP_Core_Melee_Karambit_Soul2_${name}_Montage_Lv2.json`)))[0].Properties;
  const [track] = data.SlotAnimTracks;
  assert.equal(track.AnimTrack.AnimSegments.length, 1, name);
  const [segment] = track.AnimTrack.AnimSegments;
  assert.equal(segment.AnimStartTime, 0, name);
  const sequence = segment.AnimReference.ObjectPath.split('/').pop().split('.')[0];
  const { spec, bytes } = clip(sequence.replace('FP_Core_Melee_Karambit_S0_', ''));
  assert(Math.abs(spec.duration - segment.AnimEndTime) < .001, name);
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
fs.writeFileSync(path.join(output, family + '.bin'), gunBytes);

const equip = montage('Equip');
write(family + '.equip', { readySeconds: .6, arms: equip.spec }, [['arms.anim', equip.bytes]]);
const motions = { attack1: montage('Attack1'), attack2: montage('Attack2'), attack3: montage('Attack3'),
  heavy: montage('Attack_Alt'), inspect: montage('Inspect') };
write(family + '.motions', {
  additives: locomotion.additives, attachBone: 'R_WeaponPoint', tScale: locomotion.tScale, qScale: locomotion.qScale,
  timing: { ...locomotion.timing, comboNumber: 3 },
  montages: Object.fromEntries(Object.entries(motions).map(([name, m]) => [name, m.spec]))
}, [...Object.entries(motions).map(([name, m]) => [name + '.anim', m.bytes]),
  ...Object.keys(locomotion.additives).flatMap(name => [name + '.anim', name + '.hold']).map(key => block(locoBytes, locomotion.offsets, key))]);

// Chromas only swap the four texture maps on the shared mesh. Level 2 variants play their chroma's effects
// (tools/import-reaver-karambit-fx.cjs); Level 1 is the same knife without them.
const variants = [['', '', 'Purple', 'reaver-karambit-fx'], ['-red', 'v1', 'Red', 'reaver-karambit-fx-v1'],
  ['-black', 'v2', 'Black', 'reaver-karambit-fx-v2'], ['-white', 'v3', 'White', 'reaver-karambit-fx-v3'], ['-lv1', '', 'Level 1', null]];
for (const [suffix, chroma, label, fx] of variants) {
  const id = family + suffix;
  const dir = chroma ? path.join(source, 'Chromas', chroma, 'Materials') : path.join(source, 'Materials');
  const prefix = 'Melee_Soulstealer2' + (chroma ? '_' + chroma : '');
  for (const [from, to] of [['DF', 'color'], ['NM', 'normal'], ['AEM', 'aem'], ['MRS', 'mrs']])
    fs.copyFileSync(path.join(dir, `${prefix}_${from}.png`), path.join(output, `${id}-${to}.png`));
  fs.writeFileSync(path.join(output, id + '.json'), JSON.stringify({
    toViewQuat: base.toViewQuat, camera: base.camera, attach: base.attach,
    gun: { ...gun.meta, skeleton, texture: id + '-color.png', tangentOffset: offsets['gun.tangents'][0] },
    arms: base.arms,
    anims: { armsIdle: idle.spec, armsFire: attack1.spec, armsWalk: base.anims.armsWalk,
      gunIdle: { format: 'trs32', frames: 1, duration: 1, bones: [0, 1], hold: [] } },
    skinMaterials: [{ baseColorTexture: false, normalTexture: false, normalScale: 1, normalScaleY: -1,
      baseColorFactor: [1, 1, 1, 1], roughness: 1, metalness: 1, emissiveFactor: [1, 1, 1],
      alphaMode: 'OPAQUE', alphaCutoff: 0, doubleSided: false,
      materialMaps: { map: id + '-color.png', normalMap: id + '-normal.png', aoMap: id + '-aem.png',
        roughnessMap: id + '-mrs.png', metalnessMap: id + '-mrs.png' },
      sigilSurface: { emission: 1, environment: null, rotation: 0 }, envMapIntensity: 1 }],
    skin: { id, name: 'Reaver Karambit', variant: label, armsReplaced: false, viewEnvironment: 'studio-steel-v1' },
    ...(fx && { primeKunai: { fx, chroma: 'standard', combo: 3, object: 'reaver-karambit-fx' } }),
    offsets
  }));
}
console.log(JSON.stringify({ output, verts: gun.meta.verts, tris: gun.meta.tris,
  montages: Object.fromEntries(Object.entries(motions).map(([n, m]) => [n, +m.spec.duration.toFixed(3)])), equip: +equip.spec.duration.toFixed(3) }));
