// Reaver Karambit Lv2 effects -> prime-kunai packs (aim-viewmodel/prime-kunai.mjs), one per chroma:
//   reaver-karambit-fx{,-v1,-v2,-v3}.{json,bin} + shared reaver-karambit-fx-tex-*.png
// Usage: node tools/import-reaver-karambit-fx.cjs <FModel Exports/ShooterGame/Content> [output aim-viewmodel dir]
// Sets follow the Lv2 FXCs: WhileEquipped/ModelViewer -> idle (knife Root), Attack/Attack_2/Attack_3 -> attack1..3,
// Attack_Alt -> heavy, Equip, Inspect ("Character" particles hang off the arms' Root, "Weapon" ones off the knife's Root).
// Valorant draws these as translucent grey-transmittance materials; dark parts become normal-blended (part.dark),
// bright ones additive. Static shapes with the player's own fade: a reconstruction, not the Cascade simulation.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readSystem, rotatorQuat } = require('./cascade.cjs');
const { readGlb, accessor } = require('./valorant-melee-assets.cjs');

const [content, out = path.join(__dirname, '../app/site/aim-viewmodel')] = process.argv.slice(2);
if (!content) throw Error('usage: import-reaver-karambit-fx.cjs <Exports/ShooterGame/Content> [out dir]');
const resolve = objectPath => path.join(content, objectPath.replace(/^\/Game\//, '').replace(/\.\d+$/, ''));
const skin = path.join(content, 'Equippables/Melee/Soulstealer2');

const SETS = {
  idle: [['ldle', 'weapon']],
  equip: [['Equip', 'arms']],
  attack1: [['Attack1_2', 'weapon'], ['Attack1_1', 'arms']],
  attack2: [['Attack2_2', 'weapon'], ['Attack2_1', 'arms']],
  attack3: [['Attack3_2', 'weapon'], ['Attack3_1', 'arms']],
  heavy: [['Attack_Alt_2', 'weapon'], ['Attack_Alt', 'arms'], ['Attack_AltRecover', 'arms'], ['Attack_AltRecover_2', 'arms']],
  inspect: [['Inspect', 'arms']]
};
const CHROMAS = [['', ''], ['-v1', 'V1'], ['-v2', 'V2'], ['-v3', 'V3']];
// Brightest entry of each colour LUT (sampled from the exported PNGs; Node has no PNG decoder here).
const LUT = {
  LUT_Soulstealer_Runes02: [0.906, 0.667, 1], LUT_Soulstealer_Runes05: [0.353, 0.271, 1],
  v1_LUT_King_TracerGradient_TEX1_V1: [0.486, 0, 1], LUT_SoulStealerBlack_VFX_Soft: [0.58, 0.016, 0.161],
  LUT_Soulstealer_Red_TEX: [1, 0.1, 0], LUT_Soulstealer_White_TEX: [0.808, 1, 0.937]
};
// Cooked parent materials carry no parameter values: rune parents take the chroma's rune colour, the rest are dark smoke.
const DARK = [0.01, 0.004, 0.02];
const baseTint = (name, accent) => /Rune_MAT$|NifeBright_1_MAT$/.test(name) ? accent : /^NewMaterial$/.test(name) ? [1, 1, 1] : DARK;
const TEXTURE_PARAMS = ['Alpha', 'Param', 'RuneMap', 'RunesTex', 'AlphaTex', 'MainTex'];
const BLANK = /00_Black_DIFF|00_White_DIFF|WhiteSquareTexture/;
const TINT_PARAMS = ['SecondaryColor', 'BrightColor', 'color', 'ColorB'];

// Material parameters merged up the parent chain (child wins).
const materials = new Map();
function material(objectPath) {
  if (materials.has(objectPath)) return materials.get(objectPath);
  const file = resolve(objectPath) + '.json';
  const info = { textures: {}, vectors: {}, scalars: {}, refs: [], root: objectPath.split('/').pop().split('.')[0] };
  if (fs.existsSync(file)) {
    let items = JSON.parse(fs.readFileSync(file));
    if (!Array.isArray(items)) items = [items];
    const m = items.find(e => /Material/.test(e.Type)), p = m?.Properties ?? {};
    const parent = p.Parent?.ObjectPath ? material(p.Parent.ObjectPath) : null;
    Object.assign(info.textures, parent?.textures);
    Object.assign(info.vectors, parent?.vectors);
    Object.assign(info.scalars, parent?.scalars);
    if (parent) info.root = parent.root;
    for (const v of p.ScalarParameterValues ?? []) info.scalars[v.ParameterInfo.Name] = v.ParameterValue;
    for (const v of p.TextureParameterValues ?? []) if (v.ParameterValue?.ObjectPath) info.textures[v.ParameterInfo.Name] = v.ParameterValue.ObjectPath;
    for (const v of p.VectorParameterValues ?? []) info.vectors[v.ParameterInfo.Name] = [v.ParameterValue.R, v.ParameterValue.G, v.ParameterValue.B, v.ParameterValue.A];
    info.refs = [...JSON.stringify(items).matchAll(/"ObjectPath":"(\/Game\/[^"]+)"/g)].map(x => x[1]).filter(x => fs.existsSync(resolve(x) + '.png'));
    if (!info.refs.length) info.refs = parent?.refs ?? [];
  } else console.warn('missing material', objectPath);
  materials.set(objectPath, info);
  return info;
}

const textures = new Map(); // object path -> output file name
function texture(objectPath) {
  if (!objectPath || BLANK.test(objectPath)) return null;
  if (textures.has(objectPath)) return textures.get(objectPath);
  const src = resolve(objectPath) + '.png', name = 'reaver-karambit-fx-tex-' + path.basename(src, '.png').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/-$/, '') + '.png';
  if (!fs.existsSync(src)) { console.warn('missing texture', objectPath); textures.set(objectPath, null); return null; }
  fs.copyFileSync(src, path.join(out, name));
  textures.set(objectPath, name);
  return name;
}

const round = v => +(+v).toFixed(4);

// Value of a cascade table at normalized time x (first `width` components).
function sample(t, x, width = 1) {
  if (!t) return null;
  if (!t.curve) return t.value.slice(0, width);
  const { times, curve } = t;
  if (x <= times[0]) return curve[0].slice(0, width);
  for (let i = 1; i < times.length; i++) if (x <= times[i]) {
    const w = (x - times[i - 1]) / ((times[i] - times[i - 1]) || 1);
    return curve[i].slice(0, width).map((v, k) => curve[i - 1][k] + (v - curve[i - 1][k]) * w);
  }
  return curve[curve.length - 1].slice(0, width);
}
const STEPS = 16;
const resampled = (t, width = 1) => t?.curve ? Array.from({ length: STEPS }, (_, i) => sample(t, i / (STEPS - 1), width).map(round)).flat() : null;

const NOISE = '/Game/VFX/Textures/NoiseDissolve/ether_smoke.0';
// Shader inputs for prime-kunai.mjs's effect material (reaver-karambit-v3), per material family. Cooked materials have no
// graphs, so this follows their parameter names: an alpha mask swept along U by TextureScroll (2..0, rest at 1) or
// ManualPan (1..-1, rest at 0), wispy noise panned over it, edge fades, a dark->bright colour by mask strength. Grey
// transmittance = darken the background by alpha and add the colour (darken 1); additive runes add only (darken 0).
function shading(e, m, accent) {
  const s = m.scalars, v = m.vectors, tex = k => m.textures[k] && !BLANK.test(m.textures[k]) ? texture(m.textures[k]) : null;
  const rgb = (k, fallback) => (v[k] ?? fallback).slice(0, 3).map(round);
  const edge = [v.EdgeFadeU?.[1] ?? 0, v.EdgeFadeU?.[3] ?? 0, v.EdgeFadeV?.[1] ?? 0, v.EdgeFadeV?.[3] ?? 0].map(round);
  const dyn = name => e.dynamic.find(d => d.name === name)?.value;
  const fx = {
    edge, noiseTile: [1, 1], noisePan: [0, 0], noisePower: 0, rotate: 0, maskTile: [1, 1], offset: 0, gain: 1, darken: 1, alphaScale: 1,
    tint: e.color.slice(0, 3).map(round), strength: round(e.alpha),
    alpha: resampled(e.alphaLife), color: resampled(e.colorLife, 3)
  };
  const scroll = dyn('TextureScroll'), pan = dyn('ManualPan');
  if (scroll) { fx.pan = resampled(scroll) ?? [round(scroll.value[0])]; fx.panRest = 1; }
  else if (pan) { fx.pan = resampled(pan) ?? [round(pan.value[0])]; fx.panRest = 0; }
  const root = m.root;
  if (/^M_Soulstealer2_Melee/.test(root)) {
    Object.assign(fx, {
      mask: tex('Alpha'), noise: tex('Noise') ?? texture(NOISE), base: rgb('BaseColor', [0.02, 0.02, 0.06]),
      bright: rgb('SecondaryColor', accent.map(c => c * 0.6)), alphaScale: round(s.ParAlpha ?? 1.5),
      noiseTile: [round(s.Noise_U_Tile ?? 1.5), round(s.Noise_V_Tile ?? 1.5)], noisePan: [round(s.Noise_U_Pan ?? 0), round(s.Noise_V_Pan ?? -3)],
      noisePower: round(s['Noise - Power'] ?? 0.6), rotate: round(s.Rotate ?? 45), maskTile: [round(s.Alpha_U_Tile ?? 1), round(s.Alpha_V_Tile ?? 1)]
    });
  } else if (/^NewMaterial$/.test(root)) {
    Object.assign(fx, {
      mask: tex('Tex'), mask2: tex('Tex_addtive'), base: rgb('color', [0.01, 0, 0.02]), add: rgb('color_addtive', accent.map(c => c * 0.35)),
      offset: round(s.u ?? 0), offset2: round(s.u_addtive ?? 0)
    });
    fx.bright = fx.base;
  } else if (/KnifeSmoke/.test(root)) {
    const ts = v.TilingSpeed ?? [1, 1, 0, -0.5];
    Object.assign(fx, {
      noise: tex('MainTex') ?? texture(NOISE), base: rgb('ColorA', [0.03, 0, 0.1]), bright: rgb('ColorB', [0, 0, 0.01]),
      alphaScale: round(s.GlobalAlpha ?? 0.8), noiseTile: [round(ts[0]), round(ts[1])], noisePan: [round(ts[2]), round(ts[3])], noisePower: 1,
      rotate: round((s.Rotator ?? 0) * 180 / Math.PI)
    });
  } else if (/Rune_MAT|NifeBright_1_MAT/.test(root)) {
    const lut = Object.values(m.textures).map(t => LUT[t.split('/').pop().split('.')[0]]).find(Boolean);
    Object.assign(fx, {
      mask: tex('RuneMap') ?? tex('RunesTex'), noise: tex('NoiseMap') ?? tex('NoiseTex'), noisePower: 0.5,
      base: rgb('DarkColor', [0, 0, 0]), bright: (lut ?? rgb('BrightColor', accent)).slice(0, 3).map(round), gain: round(s.Intensity ?? 2), darken: 0
    });
  } else {
    // bare dark smoke parents (NifeBright_01 / NifeBright_MAT): soft dark wisps
    Object.assign(fx, { noise: texture(NOISE), base: [0.02, 0.01, 0.04], bright: accent.map(c => round(c * 0.3)), noisePower: 0.8, noisePan: [0, -1] });
  }
  return fx;
}
function buildPack(suffix, tag) {
  const chunks = [], meshes = new Map();
  let size = 0;
  const mesh = objectPath => {
    if (meshes.has(objectPath)) return meshes.get(objectPath);
    const file = resolve(objectPath) + '.glb';
    if (!fs.existsSync(file)) { console.warn('missing mesh', objectPath); meshes.set(objectPath, null); return null; }
    const glb = readGlb(file), pos = [], uv = [], idx = [];
    for (const prim of glb.json.meshes[0].primitives) {
      const base = pos.length;
      for (const p of accessor(glb, prim.attributes.POSITION)) pos.push([100 * p[0], -100 * p[2], 100 * p[1]]);
      for (const t of accessor(glb, prim.attributes.TEXCOORD_0)) uv.push(t);
      for (const [i] of accessor(glb, prim.indices)) idx.push(base + i);
    }
    assert.ok(pos.length < 65536, objectPath + ' needs 32-bit indices');
    const bytes = Buffer.alloc(pos.length * 20 + Math.ceil(idx.length / 2) * 4);
    pos.flat().forEach((v, i) => bytes.writeFloatLE(v, i * 4));
    uv.flat().forEach((v, i) => bytes.writeFloatLE(v, pos.length * 12 + i * 4));
    idx.forEach((v, i) => bytes.writeUInt16LE(v, pos.length * 20 + i * 2));
    const entry = { offset: size, verts: pos.length, indices: idx.length, bounds: pos };
    chunks.push(bytes); size += bytes.length;
    meshes.set(objectPath, entry);
    return entry;
  };
  const dir = tag ? path.join(skin, 'Chromas', tag.toLowerCase(), 'VFX') : path.join(skin, 'VFX/ParticleSystems');
  const runeInst = `/Game/Equippables/Melee/Soulstealer2/${tag ? `Chromas/${tag.toLowerCase()}/` : ''}VFX/Materials/Melee_Soulstealer2_Idle_Rune_MAT_Inst.0`;
  const accent = material(runeInst).vectors.BrightColor?.slice(0, 3);
  assert.ok(accent, 'rune colour for ' + (tag || 'base'));
  const sets = {};
  for (const [set, systems] of Object.entries(SETS)) {
    sets[set] = [];
    for (const [stem, owner] of systems) {
      const file = path.join(dir, `VFX_Soulstealer2_${stem}${tag ? '_' + tag : ''}.json`);
      if (!fs.existsSync(file)) { console.warn('missing system', file); continue; }
      for (const e of readSystem(file)) {
        if (!e.enabled || !e.material) continue;
        const m = material(e.material);
        const texPath = TEXTURE_PARAMS.map(k => m.textures[k]).find(t => t && !BLANK.test(t)) ?? m.refs.find(t => !BLANK.test(t) && !/LUT_/.test(t));
        const lut = Object.entries(m.textures).map(([, t]) => LUT[t.split('/').pop().split('.')[0]]).find(Boolean);
        const tint = (lut ?? TINT_PARAMS.map(k => m.vectors[k]).find(Boolean) ?? baseTint(e.material.split('/').pop(), accent)).slice(0, 3);
        const strength = Math.min(e.alpha, 3);
        const rgb = tint.map((t, i) => t * e.color[i] * strength);
        const dark = Math.max(...rgb) < 0.08;
        const part = {
          system: e.system, emitter: e.emitter, owner, attach: 'Root', spawnOffset: [0, 0, 0], spawnRotation: [0, 0, 0, 1],
          delay: round(e.delay + (e.bursts[0]?.time ?? 0)), life: round(e.life || e.duration), loop: set === 'idle',
          texture: texture(texPath), material: e.material.split('/').pop(),
          color: { standard: rgb.map(v => round(Math.min(dark ? 1 : 2, dark ? v * 4 : v))) },
          soft: !texPath, kind: e.kind === 'mesh' ? 'mesh' : 'sprite',
          position: e.origin.map((v, i) => round((v + e.location[i]) * (i === 1 ? -1 : 1))),
          trail: e.dynamic.some(d => /Scroll|Pan/.test(d.name) && d.value?.curve)
        };
        if (dark) { part.dark = true; part.opacity = round(Math.min(0.85, 0.35 * e.alpha)); }
        if (part.kind === 'mesh') part.fx = shading(e, m, accent);
        if (part.kind === 'mesh') {
          const g = mesh(e.mesh);
          if (!g) continue;
          Object.assign(part, { mesh: e.mesh.split('/').pop(), offset: g.offset, verts: g.verts, indices: g.indices });
          const turn = e.startRotation ?? [0, 0, 0];
          part.quat = rotatorQuat(e.meshRotation[0] + 360 * turn[0], e.meshRotation[1] + 360 * turn[1], e.meshRotation[2] + 360 * turn[2]);
          if (e.size.some(v => Math.abs(v - 1) > 1e-3)) part.scale = [e.size[0], e.size[1] ?? e.size[0], e.size[2] ?? e.size[0]].map(round);
        } else {
          part.size = [round(e.size[0]), round(e.size[1] ?? e.size[0])];
          if (e.subUV) part.subUV = e.subUV;
        }
        sets[set].push(part);
      }
    }
  }
  const stem = 'reaver-karambit-fx' + suffix;
  fs.writeFileSync(path.join(out, stem + '.bin'), Buffer.concat(chunks));
  fs.writeFileSync(path.join(out, stem + '.json'), JSON.stringify({
    note: 'Reconstruction of the Reaver Karambit Lv2 Cascade systems (meshes, textures, delays, lifetimes, colours from the exports).', sets
  }));
  return { stem, sets, meshes, bytes: size };
}

const result = CHROMAS.map(([suffix, tag]) => buildPack(suffix, tag));
for (const r of result) console.log(r.stem, (r.bytes / 1024).toFixed(0) + ' KB', Object.entries(r.sets).map(([k, v]) => `${k}:${v.length}`).join(' '));
console.log('textures', [...textures.values()].filter(Boolean).length);
