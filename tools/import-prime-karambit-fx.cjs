// Prime//2.0 Karambit effects -> prime-kunai packs (aim-viewmodel/prime-kunai.mjs):
//   prime-karambit-fx (Level 2) and prime-karambit-fx-lv1 (Level 1) + shared prime-karambit-fx-tex-*.png
// Usage: node tools/import-prime-karambit-fx.cjs <FModel Exports/ShooterGame/Content> <out aim-viewmodel dir>
// Parts follow the HypeBeast2 FXCs: "Weapon Particle Info" hangs off the knife (MasterWeapon = the knife component,
// Blade_Rotate = the folding blade), "Character Particle Info" off the arms' Root, each with its spawn rotation.
// Same reconstruction approach as tools/import-reaver-karambit-fx.cjs: static shapes, Cascade timing/colours, and the
// part.fx shader (aim-viewmodel/reaver-fx-material.mjs) rebuilt from each cooked material family's parameters.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { readSystem, rotatorQuat } = require('./cascade.cjs');
const { readGlb, accessor } = require('./valorant-melee-assets.cjs');

const [content, out] = process.argv.slice(2);
if (!content || !out) throw Error('usage: import-prime-karambit-fx.cjs <Exports/ShooterGame/Content> <out dir>');
fs.mkdirSync(out, { recursive: true });
const resolve = objectPath => path.join(content, objectPath.replace(/^\/Game\//, '').replace(/\.\d+$/, ''));
const VFX = 'Equippables/Melee/HypeBeast2/1P/VFX/', S0 = 'Equippables/Melee/S0/VFX_Assassin/';

// [system, owner, attach, spawn rotation] from the FXCs (FRotator as [roll, pitch, yaw], or an FQuat for the idle).
const KNIFE = [90, 0, -90], BLADE = [0, 90, 90];
const LEVELS = {
  'prime-karambit-fx': {
    idle: [[VFX + 'Hypebeast2_Melee_Idle_VFX', 'weapon', 'Blade_Rotate', { quat: [0.5, -0.5, 0.5, 0.5] }]],
    equip: [[VFX + 'Hypebeast2_Melee_Equip_VFX', 'weapon', 'Blade_Rotate', BLADE]],
    attack1: [[VFX + 'Melee_Assassin_HypeBeast2_Attack_1', 'arms', 'Root']],
    attack2: [[VFX + 'Melee_Assassin_HypeBeast2_StabAttack_2', 'weapon', 'MasterWeapon', KNIFE]],
    attack3: [[VFX + 'Melee_Assassin_HypeBeast2_Attack_3', 'arms', 'Root']],
    heavy: [[VFX + 'Melee_Assassin_HypeBeast2_Alt', 'weapon', 'MasterWeapon', KNIFE]]
  },
  'prime-karambit-fx-lv1': {
    attack1: [[S0 + 'Melee_S0_Assassin_Attack_1', 'arms', 'Root']],
    attack2: [[VFX + 'Melee_Assassin_HypeBeast2_StabAttack_2_LV1', 'weapon', 'MasterWeapon', KNIFE]],
    attack3: [[S0 + 'Melee_S0_Assassin_Attack_3', 'arms', 'Root']],
    heavy: [[VFX + 'Melee_Assassin_HypeBeast2_Alt1_LV1', 'weapon', 'MasterWeapon', KNIFE]]
  }
};
// LUT colours sampled from the exported PNGs (dark end, bright end).
const LUT = { LUT_Hype1_TEX: [[0.106, 0, 0.192], [0.878, 0.973, 1]], LUT_Hypebeast2_Melee_lv1_TEX: [[0.525, 0.525, 0.525], [1, 1, 1]] };
const BLANK = /00_Black_DIFF|00_White_DIFF|WhiteSquareTexture|UI_White/;

const materials = new Map();
function material(objectPath) {
  if (materials.has(objectPath)) return materials.get(objectPath);
  const file = resolve(objectPath) + '.json';
  const info = { textures: {}, vectors: {}, scalars: {}, root: objectPath.split('/').pop().split('.')[0] };
  if (fs.existsSync(file)) {
    const items = [].concat(JSON.parse(fs.readFileSync(file)));
    const p = items.find(e => /Material/.test(e.Type))?.Properties ?? {};
    const parent = p.Parent?.ObjectPath ? material(p.Parent.ObjectPath) : null;
    if (parent) { Object.assign(info.textures, parent.textures); Object.assign(info.vectors, parent.vectors); Object.assign(info.scalars, parent.scalars); info.root = parent.root; }
    for (const v of p.ScalarParameterValues ?? []) info.scalars[v.ParameterInfo.Name] = v.ParameterValue;
    for (const v of p.TextureParameterValues ?? []) if (v.ParameterValue?.ObjectPath) info.textures[v.ParameterInfo.Name] = v.ParameterValue.ObjectPath;
    for (const v of p.VectorParameterValues ?? []) info.vectors[v.ParameterInfo.Name] = [v.ParameterValue.R, v.ParameterValue.G, v.ParameterValue.B, v.ParameterValue.A];
  }
  materials.set(objectPath, info);
  return info;
}

const textures = new Map();
function texture(objectPath) {
  if (!objectPath || BLANK.test(objectPath)) return null;
  if (textures.has(objectPath)) return textures.get(objectPath);
  const src = resolve(objectPath) + '.png', name = 'prime-karambit-fx-tex-' + path.basename(src, '.png').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/-$/, '') + '.png';
  if (!fs.existsSync(src)) { console.warn('missing texture', objectPath); textures.set(objectPath, null); return null; }
  fs.copyFileSync(src, path.join(out, name));
  textures.set(objectPath, name);
  return name;
}

const mirror = q => [-q[0], q[1], -q[2], q[3]].map(v => +v.toFixed(6));
const spawnQuat = rot => !rot ? [0, 0, 0, 1] : rot.quat ? mirror(rot.quat) : rotatorQuat(...rot);
// The idle (FQuat) and equip (FRotator P90 Y90) both sit on Blade_Rotate in one frame: check the two conversions agree.
{ const a = spawnQuat(LEVELS['prime-karambit-fx'].idle[0][3]), b = spawnQuat(BLADE);
  assert(Math.abs(a.reduce((s, v, i) => s + v * b[i], 0)) > .999, 'Blade_Rotate spawn rotations disagree ' + a + ' / ' + b); }

const round = v => +(+v).toFixed(4);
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

// Shader inputs for reaver-fx-material.mjs per cooked material family.
function shading(e, m) {
  const s = m.scalars, v = m.vectors, dyn = name => e.dynamic.find(d => d.name === name)?.value;
  const fx = {
    edge: [0, 0, 0, 0], noiseTile: [1, 1], noisePan: [0, 0], noisePower: 0, rotate: 0, maskTile: [1, 1], offset: 0, gain: 1, darken: 1, alphaScale: 1,
    tint: e.color.slice(0, 3).map(round), strength: round(e.alpha), alpha: resampled(e.alphaLife), color: resampled(e.colorLife, 3)
  };
  if (/^0_GenericA01_MAT$/.test(m.root)) {
    // Hype attacks: the ribbon mask (Alpha_Layer1) swept along U by ScrollUV, the muzzle-flash streaks (Alpha_Base, a
    // quarter turn) over it, coloured from the LUT by strength. "Dark" darkens what is behind; the rest mostly glows.
    const lut = LUT[m.textures.Emissive_LUT_Base?.split('/').pop().split('.')[0]] ?? LUT.LUT_Hype1_TEX;
    const mult = (v.Emissive_LUT_BaseMult ?? [1, 1, 1]).slice(0, 3);
    const scroll = dyn('ScrollUV');
    Object.assign(fx, {
      mask: texture(m.textures.Alpha_Layer1_Base), noise: texture(m.textures.Alpha_Base),
      base: lut[0].map(round), bright: lut[1].map((c, i) => round(c * mult[i])),
      gain: round(Math.min(2, s.Emissive_LUT_Base_Power ?? 1.5)), darken: /Dark/.test(e.emitter) ? 1 : 0.25,
      rotate: round((s.Alpha_Rotate ?? 0) * 360), noisePower: round(s.Alpha_Base_Power ?? 1),
      noiseTile: [1, round(s.Alpha_ScaleV ?? 1)], noisePan: [0, round(s.Alpha_ScrollV ?? 0)],
      pan: resampled(scroll) ?? (scroll ? [round(scroll.value[0])] : null), panRest: 0
    });
  } else if (/Aggressive_M$/.test(m.root)) {
    // S0 Assassin swipes (Level 1): swipe gradient swept by TextureScroll (2..0, rest 1), grey -> white.
    const scroll = dyn('TextureScroll');
    Object.assign(fx, {
      mask: texture(m.textures.Alpha), noise: texture(m.textures.Noise), noisePower: round(s['Noise - Power'] ?? 0.2),
      base: (v.BaseColor ?? [0.7, 0.7, 0.7]).slice(0, 3).map(round), bright: (v.SecondaryColor ?? [1, 1, 1]).slice(0, 3).map(round),
      maskTile: [round(s.Alpha_U_Tile ?? 1), round(s.Alpha_V_Tile ?? 1)], darken: 0.25,
      pan: resampled(scroll) ?? (scroll ? [round(scroll.value[0])] : null), panRest: 1
    });
  } else return null; // blade glow parents with no parameters: plain additive mesh
  return fx;
}

const chunks = [], meshes = new Map();
let size = 0;
function mesh(objectPath) {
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
  const entry = { offset: size, verts: pos.length, indices: idx.length };
  chunks.push(bytes); size += bytes.length;
  meshes.set(objectPath, entry);
  return entry;
}

function buildPack(stem, level) {
  chunks.length = 0; meshes.clear(); size = 0;
  const sets = {};
  for (const [set, systems] of Object.entries(level)) {
    sets[set] = [];
    for (const [system, owner, attach, rot] of systems) {
      for (const e of readSystem(resolve(system) + '.json')) {
        if (!e.enabled || !e.material) continue;
        const m = material(e.material);
        const fx = e.kind === 'mesh' ? shading(e, m) : null;
        const strength = Math.min(e.alpha || 1, 3);
        const part = {
          system: e.system, emitter: e.emitter, owner, attach, spawnOffset: [0, 0, 0], spawnRotation: spawnQuat(rot),
          delay: round(e.delay + (e.bursts[0]?.time ?? 0)), life: round(e.life || e.duration), loop: set === 'idle',
          texture: null, material: e.material.split('/').pop(),
          // blade glows (cooked, no parameters) take the Prime blue at a readable strength; sprites stay soft glows
          color: { standard: (fx ? [1, 1, 1] : e.color.map(c => c * strength / Math.max(...e.color))).map(v => round(Math.min(2, v))) },
          soft: true, kind: e.kind === 'mesh' ? 'mesh' : 'sprite',
          position: e.origin.map((v, i) => round((v + e.location[i]) * (i === 1 ? -1 : 1))),
          trail: false
        };
        if (fx) part.fx = fx;
        if (part.kind === 'mesh') {
          const g = mesh(e.mesh);
          if (!g) continue;
          Object.assign(part, { mesh: e.mesh.split('/').pop(), offset: g.offset, verts: g.verts, indices: g.indices });
          const turn = e.startRotation ?? [0, 0, 0];
          part.quat = rotatorQuat(e.meshRotation[0] + 360 * turn[0], e.meshRotation[1] + 360 * turn[1], e.meshRotation[2] + 360 * turn[2]);
          if (e.size.some(v => Math.abs(v - 1) > 1e-3)) part.scale = [e.size[0], e.size[1] ?? e.size[0], e.size[2] ?? e.size[0]].map(round);
          if (!fx) part.opacity = 0.6;
        } else part.size = [round(e.size[0]), round(e.size[1] ?? e.size[0])];
        sets[set].push(part);
      }
    }
  }
  fs.writeFileSync(path.join(out, stem + '.bin'), Buffer.concat(chunks));
  fs.writeFileSync(path.join(out, stem + '.json'), JSON.stringify({
    note: 'Reconstruction of the Prime//2.0 Karambit Cascade systems (meshes, textures, delays, lifetimes, colours from the exports).', sets
  }));
  return { stem, sets, bytes: size };
}

for (const [stem, level] of Object.entries(LEVELS)) {
  const r = buildPack(stem, level);
  console.log(r.stem, (r.bytes / 1024).toFixed(0) + ' KB', Object.entries(r.sets).map(([k, v]) => `${k}:${v.length}(${v.filter(p => p.fx).length}fx)`).join(' '));
}
console.log('textures', [...textures.values()].filter(Boolean));
