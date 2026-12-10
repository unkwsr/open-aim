// Ayakashi Phantom (Valorant "Carbine/Yokai", Level 4 + chromas) from an FModel export:
// Lv3 skelmesh + magazine + Yokai silencer as glTF, Lv3 equip/inspect/reload PSA clips, DF/NM/AEM/MRS maps.
// Arms, idle, fire, walk and ADS come from the installed Mystbloom Phantom (same Phantom rig).
// usage: node tools/import-ayakashi-phantom.cjs <FModel Exports dir> <aim-viewmodel dir with mystbloom-phantom.*> [output dir]
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readGlb, accessor, arrays, addGlb, packMesh, convert, pack } = require('./valorant-melee-assets.cjs');

const [exportsDir, baseDir, outArg] = process.argv.slice(2);
assert(exportsDir && baseDir, 'usage: import-ayakashi-phantom.cjs <Exports dir> <installed aim-viewmodel dir> [output dir]');
const source = path.join(exportsDir, 'ShooterGame/Content/Equippables/Guns/Rifles/Carbine/Yokai');
const output = path.resolve(outArg || baseDir);
fs.mkdirSync(output, { recursive: true });
const family = 'ayakashi-phantom';

const base = JSON.parse(fs.readFileSync(path.join(baseDir, 'mystbloom-phantom.json')));
const baseBytes = fs.readFileSync(path.join(baseDir, 'mystbloom-phantom.bin'));
const block = key => { const [at, size] = base.offsets[key]; return [key, baseBytes.subarray(at, at + size)]; };

// glTF (FModel) -> packed basis: positions 100*[x,-z,y], rotations [x,-z,y,w].
const T = t => [100 * t[0], -100 * t[2], 100 * t[1]];
const Q = q => [q[0], -q[2], q[1], q[3]];

const glb = readGlb(path.join(source, 'Models/GN_Carbine_Yokai_Lv3_Skelmesh.glb'));
const joints = glb.json.skins[0].joints;
const glbNames = joints.map(i => glb.json.nodes[i].name);
// Mystbloom's 15 base Phantom bones first (its gunFire additive indexes them), then the Yokai face/jaw bones.
const baseNames = base.gun.skeleton.names.slice(0, 15);
const names = [...baseNames, ...glbNames.filter(n => !baseNames.includes(n))];
assert.deepEqual([...names].sort(), [...glbNames].sort());
const nodeOf = name => glb.json.nodes[joints[glbNames.indexOf(name)]];
const parentOf = name => {
  const p = glb.json.nodes.findIndex(n => n.children?.includes(joints[glbNames.indexOf(name)]));
  return names.indexOf(glb.json.nodes[p]?.name);
};
const skeleton = { names, parents: names.map(parentOf),
  t: names.flatMap(n => T(nodeOf(n).translation || [0, 0, 0])), q: names.flatMap(n => Q(nodeOf(n).rotation || [0, 0, 0, 1])) };
// Base Phantom bones must keep Mystbloom's bind pose (Gun_Buddy is skin-specific).
for (const [i, n] of baseNames.entries()) {
  if (n === 'Gun_Buddy') continue;
  for (let k = 0; k < 4; k++) assert(Math.abs(skeleton.q[i * 4 + k] - base.gun.skeleton.q[i * 4 + k]) < 1e-3, n);
  for (let k = 0; k < 3; k++) assert(Math.abs(skeleton.t[i * 3 + k] - base.gun.skeleton.t[i * 3 + k]) < 1e-2, n);
}

// Material slots: 0..5 gun, 6..7 magazine (the magazine glb names the gun's MIs; Lv3 overrides them), 8 silencer.
const slots = ['Carbine_Yokai_MI', 'Carbine_Yokai_Head_MI', 'Carbine_Yokai_Head_Shell_MI', 'Carbine_Yokai_Shell_MI',
  'Carbine_Yokai_Background_MI', 'Carbine_Yokai_Glass_MI', 'Magazine', 'Magazine_Shell', 'Silencer_Yokai_MI'];
const gunMesh = arrays();
addGlb(gunMesh, glb, names, new Map(slots.slice(0, 6).map((n, i) => [n, i])));
const tangents = glb.json.meshes[0].primitives.flatMap(p => accessor(glb, p.attributes.TANGENT).flatMap(([x, y, z, s]) => [x, -z, y, s]));
assert.equal(tangents.length, gunMesh.position.length * 4);

// Static attachments (magazine, silencer): placed with their bone's glTF world transform, rigidly bound to it.
const q2m = ([x, y, z, w]) => [[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
  [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)], [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]];
function worldOf(index) {
  const node = glb.json.nodes[index], R = q2m(node.rotation || [0, 0, 0, 1]), t = node.translation || [0, 0, 0];
  const parent = glb.json.nodes.findIndex(n => n.children?.includes(index));
  const local = (v, w) => R.map((r, k) => r[0] * v[0] + r[1] * v[1] + r[2] * v[2] + w * t[k]);
  return parent < 0 ? local : (v, w) => worldOf(parent)(local(v, w), w);
}
function addRigid(mesh, file, bone, slotOf, tangentsOut) {
  const world = worldOf(joints[glbNames.indexOf(bone)]), at = names.indexOf(bone), part = readGlb(file);
  for (const prim of part.json.meshes[0].primitives) {
    const materialIndex = slotOf.get(part.json.materials[prim.material].name);
    assert(materialIndex !== undefined, part.json.materials[prim.material].name);
    const start = mesh.position.length, startIndex = mesh.indices.length;
    const pos = accessor(part, prim.attributes.POSITION), norm = accessor(part, prim.attributes.NORMAL);
    pos.forEach((p, i) => {
      mesh.position.push(T(world(p, 1)));
      const n = world(norm[i], 0);
      mesh.normal.push([n[0], -n[2], n[1]]);
      mesh.joints.push([at, 0, 0, 0]);
      mesh.weights.push([255, 0, 0, 0]);
    });
    if (tangentsOut) for (const [x, y, z, s] of accessor(part, prim.attributes.TANGENT)) {
      const t = world([x, y, z], 0);
      tangentsOut.push(t[0], -t[2], t[1], s);
    }
    mesh.uv.push(...accessor(part, prim.attributes.TEXCOORD_0));
    for (const [i] of accessor(part, prim.indices)) mesh.indices.push(start + i);
    mesh.groups.push({ start: startIndex, count: mesh.indices.length - startIndex, materialIndex });
  }
}
// The silencer sits on the Barrel bone, as in the Mystbloom Phantom; its glass shares the gun's crystal slot.
const silencerDir = path.join(exportsDir, 'ShooterGame/Content/Equippables/Guns/Attachments/Silencer/Yokai');
addRigid(gunMesh, path.join(silencerDir, 'Models/GN_Silencer_Yokai_Lv1_Staticmesh.glb'), 'Barrel',
  new Map([['Silencer_Yokai_MI', 8], ['Silencer_Yokai_Glass_MI', 5]]), tangents);
const gun = packMesh(gunMesh);
assert.equal(tangents.length, gun.meta.verts * 4);
const magMesh = arrays();
addRigid(magMesh, path.join(source, 'Models/GN_Carbine_Magazine_Yokai_Lv3_Staticmesh.glb'), 'Magazine_Main',
  new Map([['Carbine_Yokai_MI', 6], ['Carbine_Yokai_Shell_MI', 7], ['Carbine_Yokai_Glass_MI', 5]]));
const magazine = packMesh(magMesh);

const anims = path.join(source, 'Anims');
const arms = name => convert(path.join(anims, name + '.psa'), base.arms.skeleton);
const gunClip = name => convert(path.join(anims, name + '.psa'), skeleton);
// Montage = intro then a looping section. parts: [clip, frames used]; the last part repeats until `frames`.
// Each clip's final frame is its loop/next-segment seam, so only (frames - 1) keys are taken from it.
const join = (source, parts, frames, duration) => {
  const width = parts[0][0].spec.bones.length * 10, out = new Float32Array(frames * width);
  let at = 0;
  for (let i = 0; at < frames; i = Math.min(i + 1, parts.length - 1)) {
    const [clip, used] = parts[i];
    const data = new Float32Array(clip.bytes.buffer, clip.bytes.byteOffset, clip.bytes.length / 4);
    const take = Math.min(used, frames - at);
    out.set(data.subarray(0, take * width), at * width);
    at += take;
  }
  return { spec: { ...parts[0][0].spec, source, frames, duration }, bytes: Buffer.from(out.buffer) };
};
const rig = (clip, r) => ({ ...clip, spec: { ...clip.spec, rig: r } });
const armsReload = rig(arms('FP_Core_Carbine_Yokai_Reload_Lv3'), 'arms');
const gunReload = rig(gunClip('GN_Core_Carbine_Yokai_Reload_Lv3'), 'gun');
// Inspect montages: intro (1.5 s) then a Loop section — arms loop the whole 5.517 s clip, the gun loops only
// its first 2.833 s (GN montage segment). The app plays inspect once, so bake intro + one arms loop (7.017 s)
// with the gun section repeated to the same length.
const armsIntro = arms('FP_Core_Carbine_Yokai_Inspect_intro_Lv3'), armsLoop = arms('FP_Core_Carbine_Yokai_Inspect_Loop_Lv3');
const keysPerSecond = (armsLoop.spec.frames - 1) / armsLoop.spec.duration;
const inspectFrames = armsIntro.spec.frames - 1 + armsLoop.spec.frames, inspectSeconds = 1.5 + armsLoop.spec.duration;
const armsInspect = rig(join('FP_Core_Carbine_Yokai_Inspect_Lv3_Montage',
  [[armsIntro, armsIntro.spec.frames - 1], [armsLoop, armsLoop.spec.frames]], inspectFrames, inspectSeconds), 'arms');
const gunIntro = gunClip('GN_Core_Carbine_Yokai_Inspect_intro_Lv3');
const gunInspect = rig(join('GN_Core_Carbine_Yokai_Inspect_Lv3_Montage', [[gunIntro, gunIntro.spec.frames - 1],
  [gunClip('GN_Core_Carbine_Yokai_Inspect_Loop_Lv3'), Math.round(2.833 * keysPerSecond)]], inspectFrames, inspectSeconds), 'gun');
for (const [clip, seconds] of [[armsReload, 2.933], [gunReload, 2.933], [armsInspect, 7.017], [gunInspect, 7.017]])
  assert(Math.abs(clip.spec.duration - seconds) < .04, clip.spec.source + ' ' + clip.spec.duration);

const { bytes, offsets } = pack([
  ['gun.mesh', gun.blob], ['gun.tangents', Buffer.from(Float32Array.from(tangents).buffer)],
  block('arms.mesh'), ['magazine.mesh', magazine.blob],
  block('armsIdle.anim'), block('armsFire.anim'), block('armsWalk.anim'), block('gunFire.anim'),
  ['armsReload.anim', armsReload.bytes], ['gunReload.anim', gunReload.bytes], block('armsAds.anim'),
  ['armsInspect.anim', armsInspect.bytes], ['gunInspect.anim', gunInspect.bytes]
]);
fs.writeFileSync(path.join(output, family + '.bin'), bytes);

const equipArms = arms('FP_Core_Carbine_Yokai_Equip_Lv3'), equipGun = gunClip('GN_Core_Carbine_Yokai_Equip_Lv3');
const equip = pack([['arms.anim', equipArms.bytes], ['gun.anim', equipGun.bytes]]);
fs.writeFileSync(path.join(output, family + '.equip.bin'), equip.bytes);
fs.writeFileSync(path.join(output, family + '.equip.json'), JSON.stringify({ readySeconds: 1,
  arms: { ...equipArms.spec, rate: 1, blendOut: .1 }, gun: { ...equipGun.spec, rate: 1, blendOut: .1 }, offsets: equip.offsets }));

// Chromas swap the atlas maps (+ crystal albedo) and the material colours (MI vector params).
const variants = [
  { suffix: '', chroma: null, label: 'Standard', emissive: [.74, .74, .74], head: [.81, 0, .06], fresnel: [1, 0, 0] },
  { suffix: '-red', chroma: 'v1', label: 'Red', emissive: [1, .79, .84], head: [.81, .81, .81], fresnel: [.8, .05, .09] },
  { suffix: '-pink', chroma: 'v2', label: 'Pink', emissive: [.37, .1, .34], head: [.37, .1, .34], fresnel: [1, .21, .44] },
  { suffix: '-blue', chroma: 'v3', label: 'Blue', emissive: [.75, .67, .13], head: [.41, .51, .75], fresnel: [.34, .53, 1] }
];
for (const v of variants) {
  const id = family + v.suffix;
  const dir = v.chroma ? path.join(source, 'Chromas', v.chroma, 'Materials') : path.join(source, 'Materials');
  const prefix = 'Carbine_Yokai' + (v.chroma ? '_' + v.chroma : '');
  for (const [from, to] of [['DF', 'color'], ['NM', 'normal'], ['AEM', 'aem'], ['MRS', 'mrs']])
    fs.copyFileSync(path.join(dir, `${prefix}_${from}.png`), path.join(output, `${id}-${to}.png`));
  fs.copyFileSync(path.join(dir, `Carbine_Yokai_Crystal${v.chroma ? '_' + v.chroma : ''}_DF.png`), path.join(output, `${id}-crystal.png`));
  const silencerMaps = v.chroma ? path.join(silencerDir, 'Chromas', v.chroma, 'Materials') : path.join(silencerDir, 'Materials');
  for (const [from, to] of [['DF', 'color'], ['NM', 'normal'], ['AEM', 'aem'], ['MRS', 'mrs']])
    fs.copyFileSync(path.join(silencerMaps, `Silencer_Yokai${v.chroma ? '_' + v.chroma : ''}_${from}.png`), path.join(output, `${id}-silencer-${to}.png`));
  const mapsOf = id => ({ map: id + '-color.png', normalMap: id + '-normal.png', aoMap: id + '-aem.png',
    roughnessMap: id + '-mrs.png', metalnessMap: id + '-mrs.png', emissiveMap: id + '-color.png' });
  // UE emissive = albedo x EmissiveColor x intensity, masked by AEM.g (kuronamiMaps 'packed').
  const surface = (name, emissive, gain, env = 1, maps = mapsOf(id)) => ({ name, baseColorTexture: false, normalTexture: false, normalScale: 1,
    normalScaleY: -1, materialMaps: maps, baseColorFactor: [1, 1, 1, 1], roughness: 1, metalness: 1,
    emissiveFactor: emissive.map(c => +(c * gain).toFixed(4)), alphaMode: 'OPAQUE', doubleSided: true,
    envMapIntensity: env, kuronamiMaps: 'packed' });
  const crystal = { name: 'Crystal', baseColorTexture: false, normalTexture: false, normalScale: 1,
    materialMaps: { map: id + '-crystal.png', emissiveMap: id + '-crystal.png' }, baseColorFactor: [1, 1, 1, .85],
    roughness: .15, metalness: 0, emissiveFactor: v.fresnel.map(c => +(c * .6).toFixed(3)), alphaMode: 'BLEND', doubleSided: true };
  fs.writeFileSync(path.join(output, id + '.json'), JSON.stringify({
    note: base.note, toViewQuat: base.toViewQuat, camera: base.camera, attach: base.attach,
    gun: { ...gun.meta, skeleton, texture: id + '-color.png', tangentOffset: offsets['gun.tangents'][0] },
    arms: base.arms,
    anims: { armsIdle: base.anims.armsIdle, armsFire: base.anims.armsFire, armsWalk: base.anims.armsWalk,
      gunFire: base.anims.gunFire, armsReload: armsReload.spec, gunReload: gunReload.spec, armsAds: base.anims.armsAds,
      armsInspect: armsInspect.spec, gunInspect: gunInspect.spec },
    offsets, magazine: magazine.meta,
    skinMaterials: [surface('Body', v.emissive, 1.5), surface('Head', v.head, 2.5), surface('Head shell', v.head, .6, 1.4),
      surface('Shell', v.emissive, .6, 1.4),
      { name: 'Background', baseColorTexture: false, normalTexture: false, normalScale: 1, baseColorFactor: [.05, .05, .05, 1],
        roughness: 1, metalness: 0, emissiveFactor: [.017, .017, .017], alphaMode: 'OPAQUE', doubleSided: true },
      crystal, surface('Magazine', v.emissive, 1.5), surface('Magazine shell', v.emissive, .6, 1.4),
      surface('Silencer', v.emissive, 1.5, 1, mapsOf(id + '-silencer'))],
    // effects (tools/import-ayakashi-fx.cjs), played by prime-kunai.mjs
    primeKunai: { fx: 'ayakashi-fx' + v.suffix, object: 'ayakashi-fx' },
    skin: { id, name: 'Ayakashi Phantom', variant: v.label,
      source: 'Carbine_Yokai_Lv4_Skin' + (v.chroma ? ' + Carbine_Yokai_' + v.chroma + '_Chroma' : '') }
  }));
}
console.log(JSON.stringify({ output, verts: gun.meta.verts, tris: gun.meta.tris, magazine: magazine.meta.verts,
  bones: names.length, inspect: +armsInspect.spec.duration.toFixed(3), equip: +equipArms.spec.duration.toFixed(3) }));
