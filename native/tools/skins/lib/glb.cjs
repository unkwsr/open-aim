'use strict';
// Minimal GLB reader and viewmodel mesh packer. The packed layout is the one the viewmodel
// renderer reads (engine/render/viewmodel/viewmodel.cpp, mesh()): positions, normals, uvs, joints,
// weights, 16 bit indices. Upstream builds the same layout in tools/valorant-melee-assets.cjs
// (packMesh) @f74986c.
const fs = require('node:fs');
const assert = require('node:assert/strict');

function readGlb(file) {
  const buffer = fs.readFileSync(file);
  assert.equal(buffer.toString('ascii', 0, 4), 'glTF', 'Invalid GLB ' + file);
  const jsonSize = buffer.readUInt32LE(12);
  const json = JSON.parse(buffer.subarray(20, 20 + jsonSize).toString('utf8'));
  const binAt = 20 + jsonSize;
  assert.equal(buffer.toString('ascii', binAt + 4, binAt + 8), 'BIN\0', 'Missing GLB binary ' + file);
  return { json, binary: buffer.subarray(binAt + 8, binAt + 8 + buffer.readUInt32LE(binAt)), file };
}

function accessor(glb, id) {
  const a = glb.json.accessors[id];
  const view = glb.json.bufferViews[a.bufferView];
  const width = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
  const bytes = { 5121: 1, 5123: 2, 5125: 4, 5126: 4 }[a.componentType];
  const read = { 5121: 'readUInt8', 5123: 'readUInt16LE', 5125: 'readUInt32LE', 5126: 'readFloatLE' }[a.componentType];
  assert(read && width, 'Unsupported accessor ' + id + ' in ' + glb.file);
  const offset = (view.byteOffset || 0) + (a.byteOffset || 0);
  const stride = view.byteStride || width * bytes;
  const result = new Array(a.count);
  for (let i = 0; i < a.count; i++) {
    const row = new Array(width);
    for (let j = 0; j < width; j++) row[j] = glb.binary[read](offset + i * stride + j * bytes);
    result[i] = row;
  }
  return result;
}

const emptyMesh = () => ({
  position: [], normal: [], uv: [], uv1: [], hasUv1: false, color: [], hasColor: false,
  joints: [], weights: [], indices: [], groups: []
});

// Reads a glTF color attribute as 8 bit RGBA. CUE4Parse exports _UE_COLOR_0 as UNSIGNED_BYTE
// (FColor); a float accessor is scaled to the same range.
function colorAttribute(glb, id) {
  const rows = accessor(glb, id);
  if (glb.json.accessors[id].componentType === 5126) {
    return rows.map(row => row.map(v => Math.round(Math.min(1, Math.max(0, v)) * 255)));
  }
  return rows;
}

// Appends every primitive of the first mesh. `bones` is the target skeleton's name list and
// `materials` maps glTF material names to group material indices (or is a function).
// Positions go from glTF meters (Y up) to the manifest's Y mirrored UE centimeters.
function addGlb(target, glb, bones, materials) {
  const sourceBones = glb.json.skins?.[0]?.joints.map(index => glb.json.nodes[index].name);
  for (const primitive of glb.json.meshes[0].primitives) {
    const materialName = glb.json.materials[primitive.material]?.name;
    const materialIndex = typeof materials === 'function' ? materials(materialName) : materials.get(materialName);
    assert(materialIndex !== undefined, 'Unmapped material ' + materialName + ' in ' + glb.file);
    const at = primitive.attributes;
    const position = accessor(glb, at.POSITION);
    const normal = accessor(glb, at.NORMAL);
    const uv = accessor(glb, at.TEXCOORD_0);
    const uv1 = at.TEXCOORD_1 !== undefined ? accessor(glb, at.TEXCOORD_1) : null;
    const colorId = at._UE_COLOR_0 ?? at.COLOR_0;
    const color = colorId === undefined ? null : colorAttribute(glb, colorId);
    const index = accessor(glb, primitive.indices);
    const joints = at.JOINTS_0 ? accessor(glb, at.JOINTS_0) : null;
    const weights = at.WEIGHTS_0 ? accessor(glb, at.WEIGHTS_0) : null;
    const startVertex = target.position.length;
    const startIndex = target.indices.length;
    for (let i = 0; i < position.length; i++) {
      target.position.push([100 * position[i][0], -100 * position[i][2], 100 * position[i][1]]);
      target.normal.push([normal[i][0], -normal[i][2], normal[i][1]]);
      target.uv.push(uv[i]);
      target.uv1.push(uv1 ? uv1[i] : uv[i]);
      if (uv1) target.hasUv1 = true;
      target.color.push(color ? color[i] : [255, 255, 255, 255]);
      if (color) target.hasColor = true;
      if (!joints) {
        target.joints.push([0, 0, 0, 0]);
        target.weights.push([255, 0, 0, 0]);
        continue;
      }
      const pairs = joints[i].map((joint, slot) => ({
        bone: bones.indexOf(sourceBones[joint]), weight: weights[i][slot]
      }));
      for (const pair of pairs) {
        if (pair.weight > 0) assert(pair.bone >= 0, 'Unmapped source bone in ' + glb.file);
        if (pair.bone < 0) pair.bone = 0;
      }
      const sum = pairs.reduce((n, pair) => n + pair.weight, 0);
      assert(sum > 0, 'Zero skin weights in ' + glb.file);
      const quant = pairs.map(pair => Math.round(pair.weight * 255 / sum));
      const heaviest = pairs.findIndex(pair => pair.weight === Math.max(...pairs.map(x => x.weight)));
      quant[heaviest] += 255 - quant.reduce((a, b) => a + b, 0);
      target.joints.push(pairs.map(pair => pair.bone));
      target.weights.push(quant);
    }
    for (const [i] of index) target.indices.push(startVertex + i);
    target.groups.push({ start: startIndex, count: index.length, materialIndex });
  }
}

function packMesh(mesh, boneCount) {
  const verts = mesh.position.length;
  assert(verts < 65536, '16-bit index limit exceeded');
  assert([mesh.normal, mesh.uv, mesh.joints, mesh.weights].every(a => a.length === verts));
  if (boneCount !== undefined) {
    mesh.joints.forEach((row, i) => row.forEach((v, slot) => {
      assert(Number.isInteger(v) && v >= 0 && v < boneCount,
        `Bone ${v} at vertex ${i} slot ${slot} is outside the ${boneCount}-bone skeleton`);
    }));
  }
  const chunks = [];
  for (const key of ['position', 'normal', 'uv']) {
    const width = key === 'uv' ? 2 : 3;
    const b = Buffer.alloc(verts * width * 4);
    mesh[key].forEach((row, i) => row.forEach((v, j) => b.writeFloatLE(v, (i * width + j) * 4)));
    chunks.push(b);
  }
  for (const key of ['joints', 'weights']) {
    const b = Buffer.alloc(verts * 4);
    mesh[key].forEach((row, i) => row.forEach((v, j) => {
      assert(Number.isInteger(v) && v >= 0 && v <= 255, 'Invalid ' + key + ' ' + v);
      b[i * 4 + j] = v;
    }));
    chunks.push(b);
  }
  const indices = Buffer.alloc(mesh.indices.length * 2);
  mesh.indices.forEach((v, i) => indices.writeUInt16LE(v, i * 2));
  chunks.push(indices);
  return { blob: Buffer.concat(chunks), meta: { verts, tris: mesh.indices.length / 3, groups: mesh.groups } };
}

// Appends blocks to one binary, each 4 byte aligned, and returns the manifest offsets.
function pack(entries) {
  const parts = [];
  const offsets = {};
  let at = 0;
  for (const [name, bytes] of entries) {
    const pad = (4 - at % 4) % 4;
    if (pad) parts.push(Buffer.alloc(pad));
    at += pad;
    offsets[name] = [at, bytes.length];
    parts.push(bytes);
    at += bytes.length;
  }
  return { offsets, bytes: Buffer.concat(parts) };
}

module.exports = { readGlb, accessor, emptyMesh, addGlb, packMesh, pack };
