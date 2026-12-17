// map-hd-textures-v1: full size base colour textures for part of a map, for the native client.
// The shipped web maps keep most textures at 256 px. This reads the game's raw texture mips
// (tools/valorant-export with VALEXPORT_RAWTEX=1, --depth 3) for the materials used by the
// chosen source layers, writes KTX2 + zstd copies (the game's own BC blocks, no re-encode)
// and prints the textureFixes entries for data/overrides/aim-maps/<map>.visual.json.
// Usage, from native-push:
//   node tools/map/hd-map-textures.mjs <map.glb> <layer regex> <out dir> <max px> <export dir>...
import fs from 'node:fs';
import path from 'node:path';
import zlib from 'node:zlib';

const [glbFile, layerRe, outDir, maxArg, ...exportDirs] = process.argv.slice(2);
if (!exportDirs.length) throw Error('usage: <map.glb> <layer regex> <out dir> <max px> <export dir>...');
const maxSize = Number(maxArg), mapId = path.basename(glbFile, '.glb');

// ---------- glTF JSON chunk ----------
const glb = fs.readFileSync(glbFile), jsonLen = glb.readUInt32LE(12);
const gltf = JSON.parse(glb.subarray(20, 20 + jsonLen).toString()), bin = 20 + jsonLen + 8;
function textureSize(index) {
  const t = gltf.textures[index], src = t.extensions?.KHR_texture_basisu?.source ?? t.source;
  const view = gltf.bufferViews[gltf.images[src].bufferView], at = bin + (view.byteOffset ?? 0);
  if (glb.readUInt32BE(at) === 0xab4b5458) return Math.max(glb.readUInt32LE(at + 20), glb.readUInt32LE(at + 24));
  if (glb.readUInt32BE(at) === 0x89504e47) return Math.max(glb.readUInt32BE(at + 16), glb.readUInt32BE(at + 20));
  return 0;
}

// ---------- game material lookup (same rules as original/tools/map-import/ue-level/build-map.mjs) ----------
const pkgOf = p => p.replace(/\.\d+$/, '').replace(/\.[^/.]+$/, '');
const pkgFile = (pkg, ext) => {
  const rel = 'ShooterGame/Content/' + pkg.replace(/^\/Game\//, '') + ext;
  for (const d of exportDirs) { const f = path.join(d, rel); if (fs.existsSync(f)) return f; }
  return null;
};
const cache = new Map();
const readJson = f => { if (!cache.has(f)) cache.set(f, JSON.parse(fs.readFileSync(f, 'utf8'))); return cache.get(f); };
function materialTextures(matPath, depth = 0) {
  const pkg = pkgOf(matPath), f = pkgFile(pkg, '.json');
  if (!f || depth > 8) return null;
  const name = pkg.split('/').pop(), list = readJson(f);
  const e = list.find(x => x.Name === name && /Material/.test(x.Type)) ?? list.find(x => /Material/.test(x.Type));
  if (!e) return null;
  const p = e.Properties ?? {};
  const parent = p.Parent?.ObjectPath ? materialTextures(p.Parent.ObjectPath, depth + 1) : null;
  const tex = { ...(parent ?? {}) };
  for (const t of p.TextureParameterValues ?? []) if (t.ParameterValue?.ObjectPath) tex[t.ParameterInfo.Name] = t.ParameterValue.ObjectPath;
  return tex;
}
const BASE_TEX = ['Diffuse', 'Diffuse A', 'Base Color', 'BaseColor', 'Albedo', 'Texture', 'texture', 'RGBA', 'Diffuse Low'];
const NORMAL_TEX = ['Normal', 'Texture A Normal', 'Normal A', 'NormalMap', 'Normal Map', 'Texture Normal'];

// ---------- KTX2 (copied from ue-level/lib.mjs) ----------
const UE_FORMATS = {
  PF_DXT1: { vk: [133, 134], model: 128, blockBytes: 8, samples: [[0, 0, 63]] },
  PF_DXT5: { vk: [137, 138], model: 130, blockBytes: 16, samples: [[15, 0, 63], [0, 64, 63]] },
  PF_BC5: { vk: [141, 142], model: 132, blockBytes: 16, samples: [[0, 0, 63], [1, 64, 63]] },
  PF_BC7: { vk: [145, 146], model: 134, blockBytes: 16, samples: [[0, 0, 127]] },
};
function dfd(fmt, srgb) {
  const n = fmt.samples.length, block = 24 + 16 * n, out = Buffer.alloc(4 + block);
  out.writeUInt32LE(4 + block, 0); out.writeUInt32LE(0, 4);
  out.writeUInt16LE(2, 8); out.writeUInt16LE(block, 10);
  out[12] = fmt.model; out[13] = 1; out[14] = srgb ? 2 : 1; out[15] = 0;
  out[16] = 3; out[17] = 3; out[18] = 0; out[19] = 0; out[20] = fmt.blockBytes;
  fmt.samples.forEach(([channel, offset, len], i) => {
    const s = 28 + i * 16;
    out.writeUInt16LE(offset, s); out[s + 2] = len; out[s + 3] = channel;
    out.writeUInt32LE(0, s + 4); out.writeUInt32LE(0, s + 8); out.writeUInt32LE(0xffffffff, s + 12);
  });
  return out;
}
function makeKtx2(format, srgb, levels) {
  const fmt = UE_FORMATS[format];
  const ident = Buffer.from([0xab, 0x4b, 0x54, 0x58, 0x20, 0x32, 0x30, 0xbb, 0x0d, 0x0a, 0x1a, 0x0a]);
  const d = dfd(fmt, srgb);
  const comp = levels.map(l => zlib.zstdCompressSync(l.data, { params: { [zlib.constants.ZSTD_c_compressionLevel]: 19 } }));
  const headerLen = 12 + 13 * 4 + 2 * 8 + levels.length * 24, dfdOff = headerLen, dataStart = dfdOff + d.length;
  const head = Buffer.alloc(headerLen);
  ident.copy(head, 0); let o = 12;
  for (const v of [fmt.vk[srgb ? 1 : 0], 1, levels[0].w, levels[0].h, 0, 0, 1, levels.length, 2]) { head.writeUInt32LE(v, o); o += 4; }
  head.writeUInt32LE(dfdOff, o); head.writeUInt32LE(d.length, o + 4); head.writeUInt32LE(0, o + 8); head.writeUInt32LE(0, o + 12); o += 16;
  head.writeBigUInt64LE(0n, o); head.writeBigUInt64LE(0n, o + 8); o += 16;
  const offsets = new Array(levels.length); let p = dataStart;
  for (let i = levels.length - 1; i >= 0; i--) { offsets[i] = p; p += comp[i].length; }
  for (let i = 0; i < levels.length; i++) {
    head.writeBigUInt64LE(BigInt(offsets[i]), o); head.writeBigUInt64LE(BigInt(comp[i].length), o + 8);
    head.writeBigUInt64LE(BigInt(levels[i].data.length), o + 16); o += 24;
  }
  return Buffer.concat([head, d, ...comp.slice().reverse()]);
}

// ---------- materials used by the chosen layers ----------
const reach = new Set();
const walk = i => { reach.add(i); for (const c of gltf.nodes[i].children ?? []) walk(c); };
for (const r of gltf.scenes[gltf.scene ?? 0].nodes) walk(r);
const wanted = new Map(); // glTF material index -> game material path
const re = new RegExp(layerRe);
gltf.nodes.forEach((n, i) => {
  if (n.mesh == null || !reach.has(i) || !re.test(n.extras?.sourceLayer ?? '')) return;
  for (const p of gltf.meshes[n.mesh].primitives) {
    const matPath = p.extras?.assignedMaterialPath;
    if (matPath && p.material != null && !wanted.has(p.material)) wanted.set(p.material, matPath);
  }
});

fs.mkdirSync(outDir, { recursive: true });
const fixes = [], skipped = {}, names = new Set();
const skip = why => { skipped[why] = (skipped[why] ?? 0) + 1; };
// Writes one game texture as KTX2 and returns { file, size }, or null.
function writeTexture(texPath) {
  const pkg = pkgOf(texPath), texName = pkg.split('/').pop(), meta = pkgFile(pkg, `.${texName}.rawtex.json`);
  if (!meta) { skip('texture not exported'); return null; }
  const m = JSON.parse(fs.readFileSync(meta, 'utf8'));
  if (!UE_FORMATS[m.format]) { skip(m.format); return null; }
  const data = fs.readFileSync(meta.replace(/\.json$/, '.bin'));
  let mips = m.mips.map(x => ({ w: x.w, h: x.h, data: data.subarray(x.offset, x.offset + x.length) }));
  while (mips.length > 1 && Math.max(mips[0].w, mips[0].h) > maxSize) mips = mips.slice(1);
  mips = mips.filter(x => (x.w >= 4 && x.h >= 4) || x === mips[0]);
  const file = `${mapId}-hd-${texName}.ktx2`;
  if (!fs.existsSync(path.join(outDir, file))) fs.writeFileSync(path.join(outDir, file), makeKtx2(m.format, m.srgb, mips));
  return { file, size: Math.max(mips[0].w, mips[0].h) };
}
for (const [index, matPath] of wanted) {
  const mat = gltf.materials[index];
  const current = mat.pbrMetallicRoughness?.baseColorTexture;
  if (!current) { skip('no base texture'); continue; }
  if (names.has(mat.name)) { skip('duplicate name'); continue; }
  const tex = materialTextures(matPath);
  const baseKey = tex && BASE_TEX.find(k => tex[k]), normalKey = tex && NORMAL_TEX.find(k => tex[k]);
  const entry = { name: mat.name };
  if (baseKey) {
    const out = writeTexture(tex[baseKey]);
    if (out && out.size > textureSize(current.index)) entry.baseColor = out.file;
    else if (out) skip('base not larger');
  } else skip('no game base texture');
  if (normalKey && !mat.normalTexture) {
    const out = writeTexture(tex[normalKey]);
    if (out) entry.normal = out.file;
  }
  if (entry.baseColor || entry.normal) { names.add(mat.name); fixes.push(entry); }
}
// map-hd-vlayer-v1: "<material>__VB" materials draw the second layer of a game blend material
// (VLayer_* meshes, masked by vertex alpha). Their texture is that material's layer B.
const pathByName = new Map();
for (const m of gltf.meshes) for (const p of m.primitives) {
  const matPath = p.extras?.assignedMaterialPath;
  if (matPath && p.material != null) pathByName.set(gltf.materials[p.material].name, matPath);
}
const BASE_B = ['Diffuse B', 'Texture B', 'Base Color B'];
const NORMAL_B = ['Texture B Normal', 'Normal B'];
gltf.materials.forEach((mat, index) => {
  const at = mat.name.indexOf('__VB');
  const current = mat.pbrMetallicRoughness?.baseColorTexture;
  if (at < 0 || !current || names.has(mat.name)) return;
  const matPath = pathByName.get(mat.name.slice(0, at));
  const tex = matPath && materialTextures(matPath);
  const baseKey = tex && BASE_B.find(k => tex[k]), normalKey = tex && NORMAL_B.find(k => tex[k]);
  if (!baseKey) { skip('vlayer without layer B'); return; }
  const entry = { name: mat.name };
  const out = writeTexture(tex[baseKey]);
  if (out && out.size > textureSize(current.index)) entry.baseColor = out.file;
  if (normalKey && !mat.normalTexture) {
    const n = writeTexture(tex[normalKey]);
    if (n) entry.normal = n.file;
  }
  if (entry.baseColor || entry.normal) { names.add(mat.name); fixes.push(entry); }
});
console.error(`${fixes.length} materials: ${fixes.filter(f => f.baseColor).length} larger base, ${fixes.filter(f => f.normal).length} normal maps; skipped:`, skipped);
console.log(JSON.stringify(fixes));
