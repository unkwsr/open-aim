'use strict';
// ActorX readers (PSA animations and the PSK bone chunk) for the skin importers.
// The PSA layout follows CUE4Parse's ActorXAnim writer. Upstream open-aim reads the same files in
// previews/bot-anims/psa.cjs and tools/valorant-melee-assets.cjs @f74986c; this is an independent
// reader for the same convention.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');

function chunks(buffer) {
  const result = new Map();
  for (let at = 0; at < buffer.length;) {
    const name = buffer.toString('latin1', at, at + 20).split('\0')[0];
    const size = buffer.readInt32LE(at + 24);
    const count = buffer.readInt32LE(at + 28);
    assert(size >= 0 && count >= 0 && at + 32 + size * count <= buffer.length, 'Corrupt chunk ' + name);
    result.set(name, { size, count, at: at + 32 });
    at += 32 + size * count;
  }
  return result;
}

function readBones(buffer, chunk) {
  assert.equal(chunk.size, 120);
  const bones = [];
  for (let i = 0; i < chunk.count; i++) {
    const at = chunk.at + i * 120;
    bones.push({
      name: buffer.toString('latin1', at, at + 64).split('\0')[0],
      parent: buffer.readInt32LE(at + 72),
      // Stored as x, y, z, w then x, y, z in the ActorX (Y mirrored) space.
      q: [0, 4, 8, 12].map(offset => buffer.readFloatLE(at + 76 + offset)),
      t: [0, 4, 8].map(offset => buffer.readFloatLE(at + 92 + offset))
    });
  }
  return bones;
}

// Returns { name, frames, rate, bones: [{ name, parent, t, q }], keys } where keys holds, per frame
// and bone, t (3), q (4, x y z w, after the non-root conjugate fix) and scale (3).
function readPsa(file) {
  const buffer = fs.readFileSync(file);
  const all = chunks(buffer);
  for (const name of ['ANIMHEAD', 'BONENAMES', 'ANIMINFO', 'ANIMKEYS', 'SCALEKEYS']) {
    assert(all.has(name), path.basename(file) + ' is missing ' + name);
  }
  const bones = readBones(buffer, all.get('BONENAMES'));
  const info = all.get('ANIMINFO');
  assert.equal(info.count, 1, path.basename(file) + ' has several sequences');
  assert.equal(info.size, 168);
  const frames = buffer.readInt32LE(info.at + 164);
  const rate = buffer.readFloatLE(info.at + 152);
  const keys = all.get('ANIMKEYS');
  const scales = all.get('SCALEKEYS');
  assert.equal(keys.size, 32);
  assert.equal(keys.count, frames * bones.length);
  assert.equal(scales.size, 16);
  assert.equal(scales.count, keys.count);
  const values = new Float32Array(keys.count * 10);
  for (let key = 0; key < keys.count; key++) {
    const at = keys.at + key * 32;
    const bone = key % bones.length;
    const q = [0, 4, 8, 12].map(offset => buffer.readFloatLE(at + 12 + offset));
    // The writer flips W of the root only; every other bone needs the conjugate-style flip.
    if (bones[bone].parent >= 0) q[3] = -q[3];
    const length = Math.hypot(...q);
    assert(length > 0, 'Zero rotation in ' + path.basename(file));
    for (let i = 0; i < 3; i++) values[key * 10 + i] = buffer.readFloatLE(at + i * 4);
    for (let i = 0; i < 4; i++) values[key * 10 + 3 + i] = q[i] / length;
    for (let i = 0; i < 3; i++) values[key * 10 + 7 + i] = buffer.readFloatLE(scales.at + key * 16 + i * 4);
  }
  return {
    name: path.basename(file, '.psa'), frames, rate, bones, values
  };
}

// Reference skeleton from a PSK or PSKX. Same mirrored space and root W convention as the PSA keys.
function readPskBones(file) {
  const buffer = fs.readFileSync(file);
  const all = chunks(buffer);
  assert(all.has('REFSKELT'), path.basename(file) + ' has no skeleton');
  const bones = readBones(buffer, all.get('REFSKELT'));
  for (const bone of bones) {
    if (bone.parent >= 0) bone.q[3] = -bone.q[3];
    const length = Math.hypot(...bone.q);
    bone.q = bone.q.map(value => value / length);
  }
  return bones;
}

module.exports = { readPsa, readPskBones, chunks };
