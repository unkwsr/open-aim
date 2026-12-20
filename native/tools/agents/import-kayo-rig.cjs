'use strict';
// Retargets KAY/O's extracted third-person mesh onto the 117-bone rig that ships the extracted
// game clips (rig.pack), then writes the mesh blobs aimval_import packs into content/agents.
//
// The extracted PSK/GLB stay in ignored build folders; only this script, its manifest and tests
// are committed. Run aimval_import --agents before this script so rig.pack and kayo.pack exist.
//
// Usage: node tools/agents/import-kayo-rig.cjs [--work dir] [--out dir] [--upstream dir]
//   --work     default build/tmp/kayo-rig
//   --out      default assets-local/agents-extracted/kayo
//   --upstream default content/agents
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readPskBones } = require('../skins/lib/actorx.cjs');
const { readGlb, emptyMesh, addGlb } = require('../skins/lib/glb.cjs');
const { readPng, encodePng } = require('../skins/lib/png.cjs');

const repo = path.resolve(__dirname, '../..');

function option(name, fallback) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : fallback;
}

const work = path.resolve(option('work', path.join(repo, 'build/tmp/kayo-rig')));
const out = path.resolve(option('out', path.join(repo, 'assets-local/agents-extracted/kayo')));
const upstream = path.resolve(option('upstream', path.join(repo, 'content/agents')));
const manifest = JSON.parse(fs.readFileSync(path.join(__dirname, 'kayo-rig.json'), 'utf8'));

function need(root, name) {
  const file = path.join(root, name);
  assert(fs.existsSync(file), 'Missing extracted file: ' + file);
  return file;
}

function blobs(file) {
  const buffer = fs.readFileSync(file);
  assert.equal(buffer.toString('ascii', 0, 8), 'AIMVALPK', 'Invalid pack ' + file);
  let at = 36;
  const u64 = () => { const v = Number(buffer.readBigUInt64LE(at)); at += 8; return v; };
  const str = () => { const n = u64(); const s = buffer.toString('utf8', at, at + n); at += n; return s; };
  for (let i = 0; i < 5; i++) u64(); // empty scene
  const result = {};
  const count = u64();
  for (let i = 0; i < count; i++) {
    const name = str();
    const length = u64();
    result[name] = buffer.subarray(at, at + length);
    at += length;
  }
  return result;
}

const actorx = path.join(work, 'actorx');
const gltf = path.join(work, 'gltf');
const psk = readPskBones(need(actorx, manifest.source.psk));
const sourceIndex = new Map(psk.map((bone, i) => [bone.name, i]));

const rigPack = blobs(path.join(upstream, 'rig.pack'));
const rig = JSON.parse(rigPack['rig.json'].toString('utf8'));
const targetNames = rig.names;
const targetParents = rig.bind.parents;
const targetIndex = new Map(targetNames.map((name, i) => [name, i]));
const animatedSet = new Set(rig.animated);

function decodeInt16(text, count, stride) {
  const bytes = Buffer.from(text, 'base64');
  assert.equal(bytes.length, count * stride * 2, 'Unexpected quantized joint length');
  const result = [];
  for (let i = 0; i < count; i++) {
    const row = [];
    for (let k = 0; k < stride; k++) row.push(bytes.readInt16LE(i * stride * 2 + k * 2));
    result.push(row);
  }
  return result;
}

function qnormalize(q) {
  const n = Math.hypot(...q);
  return n > 0 ? q.map(v => v / n) : [0, 0, 0, 1];
}

function qmatrix([x, y, z, w]) {
  const xx = x * x, yy = y * y, zz = z * z;
  const xy = x * y, xz = x * z, yz = y * z;
  const wx = w * x, wy = w * y, wz = w * z;
  return [
    1 - 2 * (yy + zz), 2 * (xy + wz), 2 * (xz - wy), 0,
    2 * (xy - wz), 1 - 2 * (xx + zz), 2 * (yz + wx), 0,
    2 * (xz + wy), 2 * (yz - wx), 1 - 2 * (xx + yy), 0,
    0, 0, 0, 1
  ];
}

function localMatrix(t, q) {
  const r = qmatrix(qnormalize(q));
  r[12] = t[0];
  r[13] = t[1];
  r[14] = t[2];
  return r;
}

function multiply(a, b) {
  const r = new Array(16).fill(0);
  for (let c = 0; c < 4; c++) {
    for (let row = 0; row < 4; row++) {
      let sum = 0;
      for (let k = 0; k < 4; k++) sum += a[k * 4 + row] * b[c * 4 + k];
      r[c * 4 + row] = sum;
    }
  }
  return r;
}

function inverseRigid(m) {
  const r = [
    m[0], m[4], m[8], 0,
    m[1], m[5], m[9], 0,
    m[2], m[6], m[10], 0,
    0, 0, 0, 1
  ];
  const t = [m[12], m[13], m[14]];
  r[12] = -(r[0] * t[0] + r[4] * t[1] + r[8] * t[2]);
  r[13] = -(r[1] * t[0] + r[5] * t[1] + r[9] * t[2]);
  r[14] = -(r[2] * t[0] + r[6] * t[1] + r[10] * t[2]);
  return r;
}

function worldMatrices(local, parents) {
  const world = [];
  for (let i = 0; i < parents.length; i++) {
    world.push(parents[i] < 0 ? local[i] : multiply(world[parents[i]], local[i]));
  }
  return world;
}

function applyPosition(m, v) {
  return [
    m[0] * v[0] + m[4] * v[1] + m[8] * v[2] + m[12],
    m[1] * v[0] + m[5] * v[1] + m[9] * v[2] + m[13],
    m[2] * v[0] + m[6] * v[1] + m[10] * v[2] + m[14]
  ];
}

function applyNormal(m, v) {
  return [
    m[0] * v[0] + m[4] * v[1] + m[8] * v[2],
    m[1] * v[0] + m[5] * v[1] + m[9] * v[2],
    m[2] * v[0] + m[6] * v[1] + m[10] * v[2]
  ];
}

// The runtime rig's rest pose for every base is the armed idle pose. Its bind table is a sparse
// pose aid, so overlay bases["stand:vandal"] onto bind before computing the bake.
const targetLocal = [];
const bindT = decodeInt16(rig.bind.t, targetNames.length, 3);
const bindQ = decodeInt16(rig.bind.q, targetNames.length, 4);
for (let i = 0; i < targetNames.length; i++) {
  targetLocal.push(localMatrix(bindT[i], bindQ[i]));
}
const base = rig.bases['stand:vandal'];
assert(base, 'The runtime rig has no stand:vandal base');
const baseT = decodeInt16(base.t, rig.animated.length, 3);
const baseQ = decodeInt16(base.q, rig.animated.length, 4);
rig.animated.forEach((bone, i) => {
  targetLocal[bone] = localMatrix(baseT[i], baseQ[i]);
});
const targetWorld = worldMatrices(targetLocal, targetParents);

const sourceLocal = [];
const sourceParents = psk.map(bone => bone.parent);
for (const bone of psk) sourceLocal.push(localMatrix(bone.t, bone.q));
const sourceWorld = worldMatrices(sourceLocal, sourceParents);

function targetBone(name) {
  let i = sourceIndex.get(name);
  while (i !== undefined) {
    let found = targetIndex.get(psk[i].name);
    while (found !== undefined && !animatedSet.has(found) && targetParents[found] >= 0) {
      found = targetParents[found];
    }
    if (found !== undefined && animatedSet.has(found)) return found;
    i = psk[i].parent >= 0 ? psk[i].parent : undefined;
  }
  return rig.animated[0] ?? 0;
}

const mapped = psk.map(bone => targetBone(bone.name));
const nextBone = {
  Splitter: 'Spine1', Pelvis: 'Spine1', Spine1: 'Spine2', Spine2: 'Spine3',
  Spine3: 'Spine4', Spine4: 'Neck', Neck: 'Head',
};
for (const side of ['L', 'R']) {
  for (const [from, to] of [['Clavicle', 'Shoulder'], ['Shoulder', 'Elbow'],
    ['Elbow', 'Hand'], ['Hip', 'Knee'], ['Knee', 'Foot'], ['Foot', 'Toe']]) {
    nextBone[side + '_' + from] = side + '_' + to;
  }
}

function unitDirection(matrix, child) {
  const direction = child.slice(12, 15).map((v, i) => v - matrix[12 + i]);
  const length = Math.hypot(...direction);
  return length > 0.001 ? direction.map(v => v / length) : null;
}

// Bone names match, but the local axes and rest poses differ. Align anatomical segments
// in world space so a 180 degree difference in a joint basis cannot turn the helmet inside out.
const transforms = [];
// Both rigs face +X. Their semantic left sides have opposite signs on Y.
const facing = [1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
for (let source = 0; source < psk.length; source++) {
  const { name, parent } = psk[source];
  const target = mapped[source];
  if (targetNames[target] !== name && parent >= 0) {
    transforms.push(transforms[parent]);
    continue;
  }
  let rotation = facing;
  const next = nextBone[name];
  if (next && sourceIndex.has(next) && targetIndex.has(next)) {
    const from = unitDirection(sourceWorld[source], sourceWorld[sourceIndex.get(next)]);
    const direction = unitDirection(targetWorld[target], targetWorld[targetIndex.get(next)]);
    if (from && direction) {
      const [x, y, z] = applyNormal(facing, from);
      const [u, v, w] = direction;
      const swing = [y * w - z * v, z * u - x * w, x * v - y * u, 1 + x * u + y * v + z * w];
      if (Math.hypot(...swing) > 0.001) rotation = multiply(qmatrix(qnormalize(swing)), facing);
    }
  } else if (parent >= 0 && name !== 'Head') {
    rotation = transforms[parent];
  }
  const transform = rotation.slice();
  const moved = applyNormal(rotation, sourceWorld[source].slice(12, 15));
  for (let axis = 0; axis < 3; axis++) transform[12 + axis] = targetWorld[target][12 + axis] - moved[axis];
  transforms.push(transform);
}
const head = sourceIndex.get('Head');
const headEffect = multiply(inverseRigid(targetWorld[mapped[head]]), multiply(transforms[head], sourceWorld[head]));

const inverseBind = Buffer.alloc(targetNames.length * 64);
targetWorld.forEach((matrix, i) => {
  const inverse = inverseRigid(matrix);
  inverse.forEach((value, k) => inverseBind.writeFloatLE(value, i * 64 + k * 4));
});

const glb = readGlb(need(gltf, manifest.source.glb));
const mesh = emptyMesh();
addGlb(mesh, glb, psk.map(bone => bone.name), () => 0);
const count = mesh.position.length;
assert(count > 0 && count <= 65536, 'Invalid extracted vertex count');

// Remap every extracted joint to the nearest bone the 117-bone rig still carries. The extra
// Grenadier plates and pistons follow their closest parent.
const sourceJoints = mesh.joints.map(row => row.slice());
for (let v = 0; v < count; v++) {
  const weights = new Map();
  for (let slot = 0; slot < 4; slot++) {
    const weight = mesh.weights[v][slot];
    if (!weight) continue;
    const bone = mapped[mesh.joints[v][slot]];
    weights.set(bone, (weights.get(bone) || 0) + weight);
  }
  const pairs = [...weights.entries()].sort((a, b) => b[1] - a[1]).slice(0, 4);
  assert(pairs.length && pairs[0][1] > 0, 'Zero skin weights at vertex ' + v);
  const sum = pairs.reduce((n, pair) => n + pair[1], 0);
  const quant = pairs.map(pair => Math.round(pair[1] * 255 / sum));
  quant[0] += 255 - quant.reduce((a, b) => a + b, 0);
  mesh.joints[v] = [0, 0, 0, 0];
  mesh.weights[v] = [0, 0, 0, 0];
  pairs.forEach(([bone], slot) => {
    mesh.joints[v][slot] = bone;
    mesh.weights[v][slot] = quant[slot];
  });
}

const position = Buffer.alloc(count * 6);
const normal = Buffer.alloc(count * 3);
const uv = Buffer.alloc(count * 4);
const joints = Buffer.alloc(count * 4);
const weights = Buffer.alloc(count * 4);
const bakedPositions = new Array(count);
const bakedSourceNormals = new Array(count);
for (let i = 0; i < count; i++) {
  const baked = [0, 0, 0];
  const bakedNormal = [0, 0, 0];
  let total = 0;
  for (let slot = 0; slot < 4; slot++) {
    const weight = mesh.weights[i][slot];
    if (!weight) continue;
    const transform = transforms[sourceJoints[i][slot]];
    const p = applyPosition(transform, mesh.position[i]);
    const n = applyNormal(transform, mesh.normal[i]);
    for (let k = 0; k < 3; k++) {
      baked[k] += p[k] * weight;
      bakedNormal[k] += n[k] * weight;
    }
    total += weight;
  }
  assert(total > 0, 'Zero skin weights at vertex ' + i);
  for (let k = 0; k < 3; k++) {
    baked[k] /= total;
    bakedNormal[k] /= total;
    position.writeInt16LE(Math.max(-32767, Math.min(32767, Math.round(baked[k] * 10))),
      i * 6 + k * 2);
  }
  bakedPositions[i] = baked;
  bakedSourceNormals[i] = bakedNormal;
  for (let k = 0; k < 2; k++) {
    uv.writeUInt16LE(Math.max(0, Math.min(65535, Math.round(mesh.uv[i][k] * 65535))), i * 4 + k * 2);
  }
  for (let k = 0; k < 4; k++) {
    joints[i * 4 + k] = mesh.joints[i][k];
    weights[i * 4 + k] = mesh.weights[i][k];
  }
}
// The extracted rest pose and the runtime rig can differ by a mirror. If the baked triangles
// disagree with the transformed source normals, reverse the winding before rebuilding normals.
const faceNormal = (indices, i) => {
  const a = bakedPositions[indices[i]];
  const b = bakedPositions[indices[i + 1]];
  const c = bakedPositions[indices[i + 2]];
  const ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
  const ac = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
  return [ab[1] * ac[2] - ab[2] * ac[1], ab[2] * ac[0] - ab[0] * ac[2],
    ab[0] * ac[1] - ab[1] * ac[0]];
};
let agreement = 0;
for (let i = 0; i < mesh.indices.length; i += 3) {
  const face = faceNormal(mesh.indices, i);
  for (let corner = 0; corner < 3; corner++) {
    const normal = bakedSourceNormals[mesh.indices[i + corner]];
    agreement += face[0] * normal[0] + face[1] * normal[1] + face[2] * normal[2];
  }
}
const finalIndices = mesh.indices.slice();
if (agreement < 0) {
  for (let i = 0; i < finalIndices.length; i += 3) {
    const swap = finalIndices[i + 1];
    finalIndices[i + 1] = finalIndices[i + 2];
    finalIndices[i + 2] = swap;
  }
}
const bakedNormals = new Array(count).fill(null).map(() => [0, 0, 0]);
for (let i = 0; i < finalIndices.length; i += 3) {
  const face = faceNormal(finalIndices, i);
  for (const index of [finalIndices[i], finalIndices[i + 1], finalIndices[i + 2]]) {
    for (let k = 0; k < 3; k++) bakedNormals[index][k] += face[k];
  }
}
for (let i = 0; i < count; i++) {
  const length = Math.hypot(...bakedNormals[i]) || 1;
  for (let k = 0; k < 3; k++) {
    normal.writeInt8(Math.max(-127, Math.min(127, Math.round(bakedNormals[i][k] / length * 127))),
      i * 3 + k);
  }
}
const indices = Buffer.alloc(finalIndices.length * 2);
// The agent pack decoder reverses winding for the mirrored actor transform.
for (let i = 0; i < finalIndices.length; i += 3) {
  indices.writeUInt16LE(finalIndices[i], i * 2);
  indices.writeUInt16LE(finalIndices[i + 2], (i + 1) * 2);
  indices.writeUInt16LE(finalIndices[i + 1], (i + 2) * 2);
}

const chunks = [position, normal, uv, joints, weights, indices];
const layout = [];
let at = 0;
for (const chunk of chunks) {
  layout.push(at);
  at += chunk.length;
}
layout.push(at);
const meshBin = Buffer.concat([...chunks, inverseBind]);

const meshJson = {
  albedo: 'kayo-albedo.png',
  orm: 'kayo-orm.png',
  mask: 'kayo-mask.png',
  headEffect,
  layout,
  verts: count,
  tris: mesh.indices.length / 3,
  mean: [96, 99, 104]
};

function convertTexture(file, kind) {
  const png = readPng(file);
  const rgba = Buffer.from(png.rgba);
  if (kind === 'albedo') {
    for (let i = 3; i < rgba.length; i += 4) rgba[i] = 255;
  } else if (kind === 'mrae') {
    for (let i = 0; i < rgba.length; i += 4) {
      const r = rgba[i], g = rgba[i + 1], b = rgba[i + 2];
      rgba[i] = b;
      rgba[i + 1] = g;
      rgba[i + 2] = r;
      rgba[i + 3] = 255;
    }
  }
  return encodePng({ width: png.width, height: png.height, rgba });
}

const albedo = convertTexture(need(actorx, manifest.source.albedo), 'albedo');
const orm = convertTexture(need(actorx, manifest.source.mrae), 'mrae');
const mask = convertTexture(need(actorx, manifest.source.mask), 'mask');

fs.mkdirSync(out, { recursive: true });
fs.writeFileSync(path.join(out, 'mesh.json'), JSON.stringify(meshJson));
fs.writeFileSync(path.join(out, 'mesh.bin'), meshBin);
fs.writeFileSync(path.join(out, 'kayo-albedo.png'), albedo);
fs.writeFileSync(path.join(out, 'kayo-orm.png'), orm);
fs.writeFileSync(path.join(out, 'kayo-mask.png'), mask);
fs.writeFileSync(path.join(out, 'import.json'), JSON.stringify({
  agent: manifest.agent,
  source: manifest.source,
  extractedBones: psk.length,
  runtimeBones: targetNames.length,
  verts: count,
  tris: mesh.indices.length / 3,
  clips: 'extracted game clips already in rig.pack',
  generatedBy: 'tools/agents/import-kayo-rig.cjs'
}, null, 2) + '\n');

console.log(`Wrote KAY/O extracted mesh (${count} verts, ${mesh.indices.length / 3} tris) ` +
  `retargeted from ${psk.length} to ${targetNames.length} bones in ${out}`);
