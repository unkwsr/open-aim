// Kogitsune dual blades (Valorant "Yokai") from an FModel export: GLB blade, PNG maps, S0 Dual_Wakizashi PSA clips.
// usage: node tools/import-kogitsune.cjs <FModel Exports dir> [output aim-viewmodel dir]
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readGlb, accessor, arrays, addGlb, packMesh, convert, pack } = require('./valorant-melee-assets.cjs');

const exportsDir = process.argv[2];
assert(exportsDir, 'Pass the FModel Output/Exports directory.');
const melee = path.join(exportsDir, 'ShooterGame/Content/Equippables/Melee');
const source = path.join(melee, 'Yokai');
const clips = path.join(melee, 'S0/1P/Anims');
const output = path.resolve(process.argv[3] || path.join(__dirname, '../app/site/aim-viewmodel'));
const family = 'kogitsune';
const read = name => JSON.parse(fs.readFileSync(path.join(output, name + '.json')));
const write = (name, manifest, entries) => {
  const { bytes, offsets } = pack(entries);
  fs.writeFileSync(path.join(output, name + '.json'), JSON.stringify({ ...manifest, offsets }));
  fs.writeFileSync(path.join(output, name + '.bin'), bytes);
  return offsets;
};

// Arms mesh and the fallback walk cycle come from the VCT 2025 Karambit (same FP arms rig); the locomotion
// additives are the Wakizashi Idle/Walk/Run adds (see additive() below), only the timing comes from the karambit.
const base = read('vct-2025-karambit-standard');
const baseBytes = fs.readFileSync(path.join(output, 'vct-2025-karambit.bin'));
const locomotion = read('vct-2025-karambit.motions');
const block = (bytes, offsets, key) => { const [at, size] = offsets[key]; return [key, bytes.subarray(at, at + size)]; };

// Valorant mounts the same blade mesh in both hands ("Offhand Weapon" = NewMesh). Pack two copies under a DualRoot,
// like the app's Kuronami: DualRoot sits on R_WeaponPoint, the app re-parents L:Skeleton onto L_WeaponPoint.
const glb = readGlb(path.join(source, 'Models/EQ_Melee_Yokai_Lv1_Skelmesh.glb'));
const sourceBones = glb.json.skins[0].joints.map(i => glb.json.nodes[i].name);
assert.deepEqual(sourceBones, ['Skeleton', 'Root']);
const [rx, ry, rz, rw] = glb.json.nodes[glb.json.skins[0].joints[0]].rotation;
const bladeQ = base.gun.skeleton.q.slice(0, 4);
assert(Math.abs([rx, -rz, ry, rw].reduce((s, v, k) => s + v * bladeQ[k], 0)) > .9999, 'root basis differs from VCT karambit');
const names = ['DualRoot', 'R:Skeleton', 'R:Root', 'L:Skeleton', 'L:Root'];
const mesh = arrays();
const materials = new Map([['Melee_Yokai_MI', 0], ['Melee_Yokai_Glass_MI', 1]]);
addGlb(mesh, glb, ['DualRoot', 'Skeleton', 'Root', 'L:Skeleton', 'L:Root'], materials);
addGlb(mesh, glb, ['DualRoot', 'R:Skeleton', 'R:Root', 'Skeleton', 'Root'], materials);
const gun = packMesh(mesh);
const oneTangents = glb.json.meshes[0].primitives.flatMap(p =>
  accessor(glb, p.attributes.TANGENT).flatMap(([x, y, z, sign]) => [x, -z, y, sign]));
const tangents = [...oneTangents, ...oneTangents];
assert.equal(tangents.length, gun.meta.verts * 4);
const identity = [0, 0, 0, 1];
const skeleton = { names, parents: [-1, 0, 1, 0, 3], t: Array(15).fill(0), q: [...identity, ...bladeQ, ...identity, ...bladeQ, ...identity] };

const clip = name => convert(path.join(clips, 'FP_Core_Melee_S0_Dual_Wakizashi_' + name + '.psa'), base.arms.skeleton);
function montage(name) {
  const data = JSON.parse(fs.readFileSync(path.join(source, 'Anims', `FP_Core_Melee_Yokai_${name}_Montage.json`)))
    .find(o => o.Properties?.SlotAnimTracks).Properties;
  const [track] = data.SlotAnimTracks;
  assert.equal(track.AnimTrack.AnimSegments.length, 1, name);
  const [segment] = track.AnimTrack.AnimSegments;
  assert.equal(segment.AnimStartTime, 0, name);
  const sequence = segment.AnimReference.ObjectPath.split('/').pop().split('.')[0];
  const { spec, bytes } = clip(sequence.replace('FP_Core_Melee_S0_Dual_Wakizashi_', ''));
  assert(Math.abs(spec.duration - segment.AnimEndTime) < .001, name);
  return { bytes, spec: { ...spec, length: data.SequenceLength, rate: segment.AnimPlayRate,
    // Valorant's Yokai montages say blend-in 0 (its anim graph smooths the slot switch; this app's doesn't), so a click
    // snapped the arms ~25 cm. Use the karambit pack's blend times instead.
    blendIn: Math.max(data.BlendIn?.BlendTime ?? .25, name.startsWith('Inspect') ? 0 : name.startsWith('AttackAlt') ? .05 : .08),
    blendOut: Math.max(data.BlendOut?.BlendTime ?? .25, name.startsWith('AttackAlt') ? .1 : .18),
    additiveDisable: [[0, 1, 'Linear', 0, 0]] } };
}

const idle = clip('IdlePose');

// The *Add PSAs are full poses keyed off IdlePose (IdleAdd frame 0 == IdlePose). The app wants, per frame, a mesh-space
// rotation delta (it does O = delta * base in component space) and a local translation delta, int16 * qScale / tScale.
const mul = ([ax, ay, az, aw], [bx, by, bz, bw]) => [aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
  aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz];
const inv = ([x, y, z, w]) => [-x, -y, -z, w];
function additive(name) {
  const arms = base.arms.skeleton, count = arms.names.length;
  const pose = (data, frame) => {
    const t = [], q = [];
    for (let i = 0; i < count; i++) {
      const at = (frame * count + i) * 10, local = Array.from(data.subarray(at + 3, at + 7));
      t.push(data.subarray(at, at + 3));
      q.push(arms.parents[i] < 0 ? local : mul(q[arms.parents[i]], local));
    }
    return { t, q };
  };
  const floats = c => new Float32Array(c.bytes.buffer, c.bytes.byteOffset, c.bytes.length / 4);
  const ref = pose(floats(idle), 0), { spec, bytes } = clip(name), data = floats({ bytes });
  const out = new Int16Array(spec.frames * count * 7);
  for (let f = 0; f < spec.frames; f++) {
    const p = pose(data, f);
    for (let i = 0; i < count; i++) {
      const dq = mul(p.q[i], inv(ref.q[i])), sign = dq[3] < 0 ? -1 : 1;
      const v = [0, 1, 2].map(k => (p.t[i][k] - ref.t[i][k]) * locomotion.tScale).concat(dq.map(x => x * sign * locomotion.qScale));
      assert(v.every(x => Math.abs(x) < 32768), name + ' delta out of int16 range at ' + arms.names[i]);
      out.set(v.map(x => Math.max(-32767, Math.min(32767, Math.round(x)))), (f * count + i) * 7);
    }
  }
  return { spec: { source: 'FP_Core_Melee_S0_Dual_Wakizashi_' + name, bones: arms.names, hold: [], frames: spec.frames, duration: spec.duration },
    bytes: Buffer.from(out.buffer) };
}
const additives = { idleAdd: additive('IdleAdd'), walkAdd: additive('WalkAdd'), runAdd: additive('RunAdd') };
{ // self-check: IdleAdd frame 0 is IdlePose, so its delta must be identity
  const d = new Int16Array(additives.idleAdd.bytes.buffer, additives.idleAdd.bytes.byteOffset, base.arms.skeleton.names.length * 7);
  for (let i = 0; i < d.length; i += 7) assert(Math.abs(d[i + 6] - locomotion.qScale) <= 2 && Math.abs(d[i]) + Math.abs(d[i + 1]) + Math.abs(d[i + 2]) <= 3, 'IdleAdd frame 0 not identity');
}
const attack1 = clip('Attack01_Lv1');
const gunIdle = Buffer.from(Float32Array.from(names.flatMap((_, i) =>
  [...skeleton.t.slice(i * 3, i * 3 + 3), ...skeleton.q.slice(i * 4, i * 4 + 4), 1, 1, 1])).buffer);
const { bytes: gunBytes, offsets } = pack([
  ['gun.mesh', gun.blob], ['gun.tangents', Buffer.from(Float32Array.from(tangents).buffer)],
  block(baseBytes, base.offsets, 'arms.mesh'), block(baseBytes, base.offsets, 'armsWalk.anim'),
  ['armsIdle.anim', idle.bytes], ['armsFire.anim', attack1.bytes], ['gunIdle.anim', gunIdle]
]);
fs.writeFileSync(path.join(output, family + '.bin'), gunBytes);

const equip = montage('Equip_Lv2');
write(family + '.equip', { readySeconds: .6, arms: equip.spec }, [['arms.anim', equip.bytes]]);
const motions = { attack1: montage('Attack01_Lv2'), attack2: montage('Attack02_Lv2'), attack3: montage('Attack03_Lv2'),
  heavy: montage('AttackAlt_Lv2'), inspect: montage('Inspect_Lv2') };
write(family + '.motions', {
  additives: Object.fromEntries(Object.entries(additives).map(([name, a]) => [name, a.spec])), attachBone: 'R_WeaponPoint', tScale: locomotion.tScale, qScale: locomotion.qScale,
  timing: { ...locomotion.timing, comboNumber: 3 },
  montages: Object.fromEntries(Object.entries(motions).map(([name, m]) => [name, m.spec]))
}, [...Object.entries(motions).map(([name, m]) => [name + '.anim', m.bytes]),
  ...Object.entries(additives).flatMap(([name, a]) => [[name + '.anim', a.bytes], [name + '.hold', Buffer.alloc(0)]])]);

// Chromas only swap the texture maps on the shared mesh. The crystal (Glass_MI, 1P_Yokai_Crystal_MAT) samples the same
// atlas; its animated crack/gradient shader is not rebuilt, it glows through the AEM emission mask like the blade.
// 4th field false: no Lv2 effects (user's "Red Lv1 (No VFX)")
const variants = [['', '', 'Standard'], ['-red', 'v1', 'Red'], ['-pink', 'v2', 'Pink'], ['-blue', 'v3', 'Blue'], ['-red-lv1', 'v1', 'Red Lv1 (No VFX)', false]];
for (const [suffix, chroma, label, fx = true] of variants) {
  const id = family + suffix;
  const dir = chroma ? path.join(source, 'Chromas', chroma, 'Materials') : path.join(source, 'Materials');
  const prefix = 'Melee_Yokai' + (chroma ? '_' + chroma : '');
  for (const [from, to] of [['DF', 'color'], ['NM', 'normal'], ['AEM', 'aem'], ['MRS', 'mrs']])
    fs.copyFileSync(path.join(dir, `${prefix}_${from}.png`), path.join(output, `${id}-${to}.png`));
  const surface = (normal, emission) => ({ baseColorTexture: false, normalTexture: false, normalScale: 1, normalScaleY: -1,
    baseColorFactor: [1, 1, 1, 1], roughness: 1, metalness: 1, emissiveFactor: [1, 1, 1],
    alphaMode: 'OPAQUE', alphaCutoff: 0, doubleSided: false,
    materialMaps: { map: id + '-color.png', ...(normal && { normalMap: id + '-normal.png' }), aoMap: id + '-aem.png',
      roughnessMap: id + '-mrs.png', metalnessMap: id + '-mrs.png' },
    sigilSurface: { emission, environment: null, rotation: 0 }, envMapIntensity: 1 });
  fs.writeFileSync(path.join(output, id + '.json'), JSON.stringify({
    toViewQuat: base.toViewQuat, camera: base.camera, attach: base.attach,
    gun: { ...gun.meta, skeleton, texture: id + '-color.png', tangentOffset: offsets['gun.tangents'][0] },
    arms: base.arms,
    anims: { armsIdle: idle.spec, armsFire: attack1.spec, armsWalk: base.anims.armsWalk,
      gunIdle: { format: 'trs32', frames: 1, duration: 1, bones: names.map((_, i) => i), hold: [] } },
    skinMaterials: [surface(true, 1), surface(false, 2)],
    skin: { id, name: 'Kogitsune', variant: label, armsReplaced: false, viewEnvironment: 'studio-steel-v1' },
    dualMelee: { leftRoot: 'L:Skeleton', leftAttachBone: 'L_WeaponPoint', rightRoot: 'R:Skeleton' },
    // Lv2 effects from tools/import-kogitsune-fx.cjs, one pack per chroma
    ...(fx && { primeKunai: { fx: 'kogitsune-fx' + suffix, chroma: 'standard', combo: 3, object: 'kogitsune-fx' } }),
    offsets
  }));
}
console.log(JSON.stringify({ output, verts: gun.meta.verts, tris: gun.meta.tris,
  montages: Object.fromEntries(Object.entries(motions).map(([n, m]) => [n, +m.spec.duration.toFixed(3)])), equip: +equip.spec.duration.toFixed(3) }));
