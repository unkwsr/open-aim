import fs from 'node:fs'; import zlib from 'node:zlib'; import path from 'node:path';
const [glbFile, fixesFile, dir, out] = process.argv.slice(2);
const g = fs.readFileSync(glbFile), L = g.readUInt32LE(12), j = JSON.parse(g.subarray(20, 20 + L)), bin = 20 + L + 8;
function level(buf, want = 32) {
  const fmt = buf.readUInt32LE(12), w = buf.readUInt32LE(20), h = buf.readUInt32LE(24), levels = Math.max(1, buf.readUInt32LE(40)), sc = buf.readUInt32LE(44);
  let best = 0; for (let i = 0; i < levels; i++) if (Math.max(w >> i, h >> i) >= want && (w >> i) >= 4 && (h >> i) >= 4) best = i;
  const off = Number(buf.readBigUInt64LE(80 + best * 24)), len = Number(buf.readBigUInt64LE(88 + best * 24));
  let data = buf.subarray(off, off + len); if (sc === 2) data = zlib.zstdDecompressSync(data);
  return { fmt, w: Math.max(4, w >> best), h: Math.max(4, h >> best), data };
}
const imgBuf = i => { const t = j.textures[i], s = t.extensions?.KHR_texture_basisu?.source ?? t.source, v = j.bufferViews[j.images[s].bufferView]; return g.subarray(bin + (v.byteOffset ?? 0), bin + (v.byteOffset ?? 0) + v.byteLength); };
const byName = new Map(j.materials.map(m => [m.name, m])), list = [];
for (const f of JSON.parse(fs.readFileSync(fixesFile))) {
  if (!f.baseColor) continue;
  const ti = byName.get(f.name)?.pbrMetallicRoughness?.baseColorTexture?.index; if (ti == null) continue;
  const raw = imgBuf(ti); if (raw.readUInt32BE(0) !== 0xab4b5458) continue;
  const a = level(raw), b = level(fs.readFileSync(path.join(dir, f.baseColor)));
  const k = list.length; fs.writeFileSync(path.join(out, k + 'a.raw'), a.data); fs.writeFileSync(path.join(out, k + 'b.raw'), b.data);
  list.push({ name: f.name, file: f.baseColor, a: { fmt: a.fmt, w: a.w, h: a.h }, b: { fmt: b.fmt, w: b.w, h: b.h } });
}
fs.writeFileSync(path.join(out, 'list.json'), JSON.stringify(list)); console.log(list.length);
