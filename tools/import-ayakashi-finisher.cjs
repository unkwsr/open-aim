// Ayakashi (Valorant "Yokai") finisher -> aim-viewmodel/ayakashi-finisher{,-red,-pink,-blue}.json + ayakashi-finisher-mask.bin
// and textures, played by aim-viewmodel/ayakashi-finisher.mjs on the round's last kill.
// In game the finisher renders a separate diorama (FXC_Finisher_Yokai_Portal_Art_DualRT) through a scene capture onto a
// 2D card at the victim, and grades the world dark. ayakashi-finisher.mjs rebuilds that card's look directly: the moon
// (Yokai_Moon_01 and its per-chroma colours), the cloud wreath (Yokai_Finishers_Smoke_02 textures and colours) and the
// fox mask (Finisher_Yokai_Mask_Skelmesh in its bind pose, Finisher_Yokai_Mask_DF/MRS).
// The chroma mask material instances (Chromas/vN/Materials) are not in the export: their body/accent colours below are
// matched by eye to in-game footage.
// Usage: node tools/import-ayakashi-finisher.cjs <FModel Exports/ShooterGame/Content> <output aim-viewmodel dir>
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { createPacker } = require('./yokai-fx.cjs');

const [content, out] = process.argv.slice(2);
if (!content || !out) throw Error('usage: import-ayakashi-finisher.cjs <Exports/ShooterGame/Content> <out dir>');
const root = path.join(content, 'Equippables/Finishers/Yokai');
const packer = createPacker({ content, out, prefix: 'ayakashi-finisher' });
const read = file => JSON.parse(fs.readFileSync(file));
const GAME = '/Game/Equippables/Finishers/Yokai/';

// [suffix, material variant, mask body, mask accent, mist] (linear rgb; matched to footage)
const CHROMAS = [
  ['', 0, [0.62, 0.63, 0.68], [0.9, 0.05, 0.07], [0.85, 0.06, 0.08]],
  ['-red', 1, [0.55, 0.05, 0.07], [0.85, 0.82, 0.82], [0.9, 0.82, 0.84]],
  ['-pink', 2, [0.3, 0.16, 0.36], [0.95, 0.45, 0.85], [0.7, 0.35, 0.85]],
  ['-blue', 3, [0.5, 0.6, 0.85], [0.15, 0.3, 0.95], [0.3, 0.55, 1]]];

function params(file) {
  const m = read(path.join(root, file)).find(o => /Material/.test(o.Type)).Properties;
  const rgb = x => [x.ParameterValue.R, x.ParameterValue.G, x.ParameterValue.B];
  return { v: Object.fromEntries((m.VectorParameterValues ?? []).map(x => [x.ParameterInfo.Name, rgb(x)])),
    s: Object.fromEntries((m.ScalarParameterValues ?? []).map(x => [x.ParameterInfo.Name, x.ParameterValue])),
    t: Object.fromEntries((m.TextureParameterValues ?? []).map(x => [x.ParameterInfo.Name, x.ParameterValue.ObjectPath])) };
}

// Yokai_Moon_01 (graph compiled away): MainLightTex is the disc, MoonGlow a ring; Vk:ColorDark/ColorLight remap the disc's
// brightness and Vk:HightGlowColor tints the ring
function moonOf(k) {
  const { v, s, t } = params('VFX/Materials/Yokai_Moon_01_Inst.json');
  return { disc: packer.texture(t.MainLightTex), ring: packer.texture(t.MoonGlow), dark: v[`V${k}:ColorDark`], light: v[`V${k}:ColorLight`],
    glow: v[`V${k}:HightGlowColor`], glowIntensity: s.MoonGlowIntensity ?? 1, emissive: s['Global Emissive Multiplier'] ?? 1 };
}
// the cloud wreath's material (Yokai_Finishers_Smoke_02 via Smoke_01_Inst3): brightness remapped between dark and light
function cloudsOf(k) {
  const { v } = params('VFX/Materials/Yokai_Finishers_Smoke_01_Inst3.json');
  return { dark: v[`V${k}:ColorDark`], light: v[`V${k}:ColorLight`] };
}

// The mask's bind pose from the glTF (metres, Y up): position, normal, uv (float32), then uint16 indices
function bakeMask() {
  const glb = fs.readFileSync(path.join(root, 'Models/Finisher_Yokai_Mask_Skelmesh.glb'));
  const jsonLen = glb.readUInt32LE(12), gltf = JSON.parse(glb.subarray(20, 20 + jsonLen)), bin = glb.subarray(28 + jsonLen);
  assert.equal(gltf.meshes.length, 1, 'one mask mesh');
  const prim = gltf.meshes[0].primitives[0];
  // accessor -> typed array, honouring interleaved (strided) buffer views
  const view = i => {
    const a = gltf.accessors[i], bv = gltf.bufferViews[a.bufferView], n = { SCALAR: 1, VEC2: 2, VEC3: 3, VEC4: 4 }[a.type];
    const [T, get] = { 5126: [Float32Array, 'getFloat32'], 5123: [Uint16Array, 'getUint16'], 5125: [Uint32Array, 'getUint32'] }[a.componentType];
    const size = T.BYTES_PER_ELEMENT, stride = bv.byteStride || n * size, base = (bv.byteOffset ?? 0) + (a.byteOffset ?? 0);
    const dv = new DataView(bin.buffer, bin.byteOffset), data = new T(a.count * n);
    for (let e = 0; e < a.count; e++) for (let c = 0; c < n; c++) data[e * n + c] = dv[get](base + e * stride + c * size, true);
    return { a, data };
  };
  const pos = view(prim.attributes.POSITION), nrm = view(prim.attributes.NORMAL), uv = view(prim.attributes.TEXCOORD_0), idx = view(prim.indices);
  const verts = pos.a.count, indices = idx.a.count;
  assert.ok(verts < 65536, 'uint16 indices');
  const buf = Buffer.alloc(verts * 32 + indices * 2);
  Buffer.from(pos.data.buffer).copy(buf, 0);
  Buffer.from(nrm.data.buffer).copy(buf, verts * 12);
  Buffer.from(uv.data.buffer).copy(buf, verts * 24);
  Buffer.from(Uint16Array.from(idx.data).buffer).copy(buf, verts * 32);
  fs.writeFileSync(path.join(out, 'ayakashi-finisher-mask.bin'), buf);
  return { bin: 'ayakashi-finisher-mask.bin', verts, indices, min: pos.a.min, max: pos.a.max,
    df: packer.texture(GAME + 'Materials/Finisher_Yokai_Mask_DF'), mrs: packer.texture(GAME + 'Materials/Finisher_Yokai_Mask_MRS') };
}

const mask = bakeMask();
const tex = name => packer.texture(GAME + 'VFX/Textures/' + name);
const textures = { band: [tex('Finisher_Yokai_Smoke_019_5'), tex('Finisher_Yokai_Smoke_019_6')], puff: [tex('Finisher_Yokai_Smoke_08'), tex('Finisher_Yokai_Smoke_09')],
  soft: packer.texture('/Game/VFX/Textures/AlphaGradient/ball_gradient') };
for (const [suffix, k, body, accent, mist] of CHROMAS) {
  const data = { moon: moonOf(k), clouds: cloudsOf(k), mask: { ...mask, body, accent }, mist, textures };
  // self-check: every texture the runtime loads was exported, and the chroma has its colours
  for (const f of [data.moon.disc, data.moon.ring, mask.df, mask.mrs, ...textures.band, ...textures.puff, textures.soft]) assert.ok(f && fs.existsSync(path.join(out, f)), 'texture ' + f);
  assert.ok(data.moon.light && data.clouds.light, 'chroma colours ' + k);
  fs.writeFileSync(path.join(out, 'ayakashi-finisher' + suffix + '.json'), JSON.stringify(data));
  console.log('ayakashi-finisher' + suffix, 'moon', data.moon.light.map(n => n.toFixed(2)).join(','));
}
console.log('mask', mask.verts, 'verts', mask.indices / 3, 'tris; textures', packer.textureCount());
