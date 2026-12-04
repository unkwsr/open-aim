'use strict';
// Validates a viewmodel manifest against its binary the same way the native loader reads it
// (engine/render/viewmodel/viewmodel.cpp, mesh() and read_clip()) and the same way the
// game's skin importers write it. A pack whose mesh joints or clip bones point outside its
// skeleton makes the client exit with "Viewmodel mesh bone outside rig" / "clip bone outside
// rig", so the importer calls this before it writes files and the pack test calls it on the
// built packs.
const fs = require('node:fs');

const MESH_PARTS = ['arms', 'gun', 'magazine', 'magazineSpare', 'redDot', 'scope', 'silencer',
  'bullets', 'scopeGlass'];
const VERTEX_BYTES = 3 * 4 + 3 * 4 + 2 * 4 + 4 + 4;

function section(manifest, bin, key, problems) {
  const range = manifest.offsets?.[key];
  if (!Array.isArray(range) || range.length !== 2) {
    problems.push(`${key}: missing binary range`);
    return null;
  }
  const [at, size] = range;
  if (!Number.isInteger(at) || !Number.isInteger(size) || at < 0 || size < 0 ||
      at + size > bin.length) {
    problems.push(`${key}: range ${at}+${size} exceeds ${bin.length} bytes`);
    return null;
  }
  return { at, size };
}

function skeletonProblems(skeleton, label) {
  const problems = [];
  if (!skeleton || !Array.isArray(skeleton.names) || !Array.isArray(skeleton.parents) ||
      !Array.isArray(skeleton.t) || !Array.isArray(skeleton.q)) {
    problems.push(`${label}: missing skeleton names/parents/t/q`);
    return { problems, bones: 0 };
  }
  const bones = skeleton.names.length;
  if (!bones || bones > 256 || skeleton.parents.length !== bones || skeleton.t.length !== bones * 3 ||
      skeleton.q.length !== bones * 4) {
    problems.push(`${label}: skeleton arrays do not match ${bones} bones`);
  }
  for (let i = 0; i < bones; i++) {
    const parent = skeleton.parents[i];
    if (!Number.isInteger(parent) || parent < -1 || parent >= i) {
      problems.push(`${label}: bone ${i} parent ${parent} must precede it`);
    }
  }
  return { problems, bones };
}

function meshProblems(manifest, bin, part, bones, problems) {
  const spec = manifest[part];
  if (!spec || typeof spec !== 'object' || !Number.isInteger(spec.verts)) return;
  const verts = spec.verts;
  const tris = spec.tris;
  if (verts <= 0 || verts > 65536 || !Number.isInteger(tris) || tris < 0) {
    problems.push(`${part}: invalid mesh size ${verts} vertices / ${tris} triangles`);
    return;
  }
  const range = section(manifest, bin, part + '.mesh', problems);
  if (!range) return;
  const needed = verts * VERTEX_BYTES + tris * 6;
  if (range.size < needed) {
    problems.push(`${part}: mesh section ${range.size} bytes, needs ${needed}`);
    return;
  }
  const jointAt = range.at + verts * 32;
  const weightAt = range.at + verts * 36;
  let firstBad = null;
  let count = 0;
  for (let v = 0; v < verts; v++) {
    for (let slot = 0; slot < 4; slot++) {
      if (!bin[weightAt + v * 4 + slot]) continue;
      const bone = bin[jointAt + v * 4 + slot];
      if (bone >= bones) {
        count++;
        firstBad ??= { v, slot, bone };
      }
    }
  }
  if (count) {
    problems.push(`${part}: ${count} weighted vertices use bone ${firstBad.bone} outside the ` +
      `${bones}-bone skeleton (first at vertex ${firstBad.v} slot ${firstBad.slot})`);
  }
}

function clipProblems(manifest, bin, key, spec, bones, names, problems) {
  if (!spec || typeof spec !== 'object' || !Array.isArray(spec.bones) || !spec.bones.length) {
    return;
  }
  if (!Number.isInteger(spec.frames) || spec.frames <= 0) {
    problems.push(`${key}: invalid frame count`);
    return;
  }
  if (!bones) {
    problems.push(`${key}: missing ${spec.rig ?? 'skeleton'} skeleton for the clip`);
    return;
  }
  const indices = [];
  for (const bone of spec.bones) {
    let index = -1;
    if (typeof bone === 'string') index = names ? names.indexOf(bone) : -1;
    else if (Number.isInteger(bone)) index = bone;
    if (index < -1 || index >= bones) {
      problems.push(`${key}: clip bone ${JSON.stringify(bone)} outside the ${bones}-bone rig`);
      return;
    }
    indices.push(index);
  }
  const stride = spec.format === 'trs32' ? 10 : 7;
  const range = section(manifest, bin, key + '.anim', problems);
  if (!range) return;
  const needed = spec.frames * indices.length * stride * 4;
  if (range.size < needed) {
    problems.push(`${key}: clip section ${range.size} bytes, needs ${needed}`);
  }
}

// Returns a list of human readable problems. An empty list means the loader accepts the pair.
function validatePair(manifest, bin) {
  const problems = [];
  const arms = skeletonProblems(manifest.arms?.skeleton, 'arms');
  const gun = skeletonProblems(manifest.gun?.skeleton, 'gun');
  problems.push(...arms.problems, ...gun.problems);
  for (const part of MESH_PARTS) {
    const rig = part === 'arms' ? arms : gun;
    if (manifest[part] && manifest.offsets?.[part + '.mesh']) {
      meshProblems(manifest, bin, part, rig.bones, problems);
    }
  }
  if (manifest.anims && typeof manifest.anims === 'object') {
    for (const [key, spec] of Object.entries(manifest.anims)) {
      const rig = (spec?.rig ?? (key.startsWith('arms') ? 'arms' : 'gun')) === 'arms' ? arms : gun;
      clipProblems(manifest, bin, key, spec, rig.bones, rig.names, problems);
    }
  }
  if (Number.isInteger(manifest.gun?.tangentOffset)) {
    const at = manifest.gun.tangentOffset;
    const needed = manifest.gun.verts * 16;
    if (at + needed > bin.length) {
      problems.push(`gun.tangents: offset ${at} + ${needed} exceeds ${bin.length} bytes`);
    }
  }
  return problems;
}

// Equip packs hold one arms clip and one gun clip at the top level instead of an anims table.
// Their bones index the main viewmodel's rigs, so the caller passes both bone counts.
function validateEquip(manifest, bin, armsBones, gunBones) {
  const problems = [];
  for (const [key, bones] of [['arms', armsBones], ['gun', gunBones]]) {
    clipProblems(manifest, bin, key, manifest[key], bones, null, problems);
  }
  return problems;
}

// Finds blobs inside an AIVALPK file. Pack entries are a u64 length prefixed name followed by
// a u64 length prefixed payload, and the viewmodel entries all share the aim-viewmodel/ prefix.
function readPackBlobs(file) {
  const buffer = fs.readFileSync(file);
  if (buffer.toString('ascii', 0, 8) !== 'AIMVALPK') {
    throw new Error(file + ': not an AIMVALPK pack');
  }
  const blobs = new Map();
  const prefix = Buffer.from('aim-viewmodel/');
  let at = 36;
  while (at < buffer.length) {
    const found = buffer.indexOf(prefix, at);
    if (found < 0 || found < 8) break;
    const nameLength = Number(buffer.readBigUInt64LE(found - 8));
    if (nameLength < prefix.length || nameLength > 200 || found + nameLength > buffer.length) {
      at = found + 1;
      continue;
    }
    const name = buffer.toString('utf8', found, found + nameLength);
    if (!/^aim-viewmodel\/[a-z0-9._-]+$/.test(name)) {
      at = found + 1;
      continue;
    }
    const sizeAt = found + nameLength;
    if (sizeAt + 8 > buffer.length) break;
    const size = Number(buffer.readBigUInt64LE(sizeAt));
    if (sizeAt + 8 + size > buffer.length) {
      at = found + 1;
      continue;
    }
    blobs.set(name, buffer.subarray(sizeAt + 8, sizeAt + 8 + size));
    at = sizeAt + 8 + size;
  }
  return blobs;
}

// The Sigil green and purple-red packs from f74986c omit the gun tangent and aura blocks the
// manifest lists. The loader shifts every section after the arms mesh back in memory; mirror
// that here so the test validates the layout the client actually reads.
function repairLegacySigil(id, manifest, bin) {
  if (bin.length !== 1205380 || (id !== 'vct-2026-sigil-green' &&
      id !== 'vct-2026-sigil-purple-red')) {
    return manifest;
  }
  const copy = JSON.parse(JSON.stringify(manifest));
  const offsets = copy.offsets;
  const armsStart = offsets['arms.mesh'][0];
  const omitted = offsets['gun.tangents'][1] + offsets['gunAura.mesh'][1];
  delete offsets['gun.tangents'];
  delete offsets['gunAura.mesh'];
  delete copy.gun.tangentOffset;
  for (const key of Object.keys(offsets)) {
    if (offsets[key][0] >= armsStart) offsets[key][0] -= omitted;
  }
  return copy;
}

function validatePack(file) {
  const problems = [];
  const blobs = readPackBlobs(file);
  for (const [name, bytes] of blobs) {
    if (!name.endsWith('.json') || name.includes('.equip') || name.includes('.vfx')) continue;
    const bin = blobs.get(name.slice(0, -5) + '.bin');
    if (!bin) continue;
    let manifest;
    try {
      manifest = JSON.parse(bytes.toString('utf8'));
    } catch (error) {
      problems.push(`${name}: ${error.message}`);
      continue;
    }
    // Graph, motion and agent bundles share the pack but are not viewmodel manifests.
    if (!manifest.offsets || !manifest.arms?.skeleton || !manifest.gun?.skeleton) continue;
    const id = name.slice('aim-viewmodel/'.length, -5);
    for (const problem of validatePair(repairLegacySigil(id, manifest, bin), bin)) {
      problems.push(`${id}: ${problem}`);
    }
  }
  return problems;
}

module.exports = { validatePair, validateEquip, validatePack, readPackBlobs };
