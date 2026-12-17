// Minimal ActorX .psa reader for tools/valorant-melee-assets.cjs (only the fields convert() uses).
const fs = require('node:fs');

function readPsa(file) {
  const buffer = fs.readFileSync(file);
  const chunks = {};
  for (let at = 0; at + 32 <= buffer.length;) {
    const id = buffer.toString('latin1', at, at + 20).split('\0')[0];
    const size = buffer.readInt32LE(at + 24), count = buffer.readInt32LE(at + 28);
    if (size < 0 || count < 0 || at + 32 + size * count > buffer.length) throw Error(`Bad chunk ${id} in ${file}`);
    chunks[id] = { at: at + 32, size, count };
    at += 32 + size * count;
  }
  for (const id of ['BONENAMES', 'ANIMINFO', 'ANIMKEYS'])
    if (!chunks[id]) throw Error(`Missing ${id} in ${file}`);
  const name = at => buffer.toString('latin1', at, at + 64).split('\0')[0];
  const b = chunks.BONENAMES;
  const bones = Array.from({ length: b.count }, (_, i) => {
    const at = b.at + i * b.size;
    return { name: name(at), parent: i === 0 ? -1 : buffer.readInt32LE(at + 72) };
  });
  const s = chunks.ANIMINFO;
  const sequences = Array.from({ length: s.count }, (_, i) => {
    const at = s.at + i * s.size;
    return { name: name(at), rate: buffer.readFloatLE(at + 152), frames: buffer.readInt32LE(at + 164) };
  });
  const k = chunks.ANIMKEYS;
  if (k.size !== 32) throw Error(`Unexpected ANIMKEYS size in ${file}`);
  const pos = new Float32Array(k.count * 3), quat = new Float32Array(k.count * 4);
  for (let i = 0; i < k.count; i++) {
    const at = k.at + i * 32;
    for (let j = 0; j < 3; j++) pos[i * 3 + j] = buffer.readFloatLE(at + j * 4);
    for (let j = 0; j < 4; j++) quat[i * 4 + j] = buffer.readFloatLE(at + 12 + j * 4);
  }
  const frames = sequences.reduce((n, seq) => n + seq.frames, 0);
  if (frames * bones.length !== k.count) throw Error(`Key count mismatch in ${file}`);
  return { bones, sequences, frames, pos, quat };
}

module.exports = { readPsa };
