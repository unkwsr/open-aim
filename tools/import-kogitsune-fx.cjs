// Kogitsune (Valorant "Yokai") Lv2 effects -> packs for aim-viewmodel/kogitsune-sim.mjs (hooked into prime-kunai.mjs), one per
// chroma: kogitsune-fx{,-red,-pink,-blue}.{json,bin} + shared kogitsune-fx-tex-*.png
// Usage: node tools/import-kogitsune-fx.cjs <FModel Exports/ShooterGame/Content> [output aim-viewmodel dir]
// Sets and attach points are read from the Lv2 FXCs: WhileEquipped -> idle, Equip, Attack/Attack_2/Attack_3 -> attack1..3,
// Attack_Alt -> heavy, Inspect. "Root" = the right blade's R:Root; l_WeaponPointSocket hangs on the left blade; other points
// are arm bones. Every emitter carries its Cascade data (spawn, lifetime, velocity, drag, orbit, attractor, size/colour/alpha
// over life, mesh rotation, flipbook, dynamic parameters) for the runtime to simulate, and a material description: the
// material's own parameter defaults (CachedExpressionData) with the instance overrides, its textures (with Unreal's clamp/wrap
// and sRGB flags) and which dynamic-parameter channel drives the dissolve and the UV offsets. The material graphs themselves
// are compiled away in the exports, so how those inputs combine is a reconstruction (see kogitsune-sim.mjs).
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const { rotatorQuat } = require('./cascade.cjs');
const { readGlb } = require('./valorant-melee-assets.cjs');
const { createPacker, cleanKeys, qmul } = require('./yokai-fx.cjs');

const [content, out = path.join(__dirname, '../app/site/aim-viewmodel')] = process.argv.slice(2);
if (!content) throw Error('usage: import-kogitsune-fx.cjs <Exports/ShooterGame/Content> [out dir]');
const skin = path.join(content, 'Equippables/Melee/Yokai');

const SETS = { idle: 'WhileEquipped', equip: 'Equip', attack1: 'Attack', attack2: 'Attack_2', attack3: 'Attack_3', heavy: 'Attack_Alt', inspect: 'Inspect' };
// pack suffix -> variant row (LUT row, AresParticleModuleVariantColor entry)
const CHROMAS = [['', 0], ['-red', 1], ['-pink', 2], ['-blue', 3]];
const packer = createPacker({ content, out, prefix: 'kogitsune-fx',
  // shortcut: idle/inspect/equip fire, smoke and gradient glow cards need shader graphs the export lacks (in game they drew as flat cards); skipped
  // until those graphs are rebuilt (in game: slabs, white bursts, black scribbles). Swings keep everything.
  cut: (set, text) => /^(idle|inspect|equip)$/.test(set) && /Smoke|Idle_Fire|UV_Dissolve|gradientvertc/i.test(text),
  // heavy swirl (close swipe, ring, helix spirals) at 0.6 of Valorant's size (user's request)
  shrink: { test: /AltClosePlane|Alt_Hilex|Alt_Cylinder/, scale: 0.6 } });

// FXC "Particle Info" entries -> [system path, owner, attach bone, spawn offset, spawn rotation]
const mirror = q => [-q[0], q[1], -q[2], q[3]].map(v => +v.toFixed(6));
// Blade parts: the Yokai blade effect meshes are modelled in the blade's own mesh space (their length spans the blade's
// Z 14..68 cm), and Cascade's -90 deg mesh rotation only undoes the import axis. So they hang in the blade's bind frame:
// under <side>:Root (bind rotation bladeQ, as packed by import-kogitsune.cjs) a pivot of conj(bladeQ) * Rx(+90) makes a
// part with the baseline Rx(-90) sit exactly on the blade; other mesh rotations keep their difference from it.
const [bx, by, bz, bw] = readGlb(path.join(skin, 'Models/EQ_Melee_Yokai_Lv1_Skelmesh.glb')).json.nodes.find(n => n.name === 'Skeleton').rotation;
const BLADE_PIVOT = qmul([-bx, bz, -by, bw], [Math.SQRT1_2, 0, 0, Math.SQRT1_2]); // conj of packed [x, -z, y, w], then Rx(+90)
function attachOf(point, character) {
  if (point === 'Root' && !character) return ['weapon', 'R:Root'];
  if (/^l_WeaponPoint/i.test(point)) return ['weapon', 'L:Root'];
  return ['arms', point.replace(/Socket$/, '')];
}
function fxcEntries(stem) {
  const file = path.join(skin, 'FXC', `FXC_Melee_Yokai_Dual_${stem}_Lv2.json`);
  const entries = [];
  for (const o of JSON.parse(fs.readFileSync(file))) for (const [key, list] of Object.entries(o.Properties ?? {})) {
    if (!/Particle ?Info$/.test(key) || !Array.isArray(list)) continue;
    for (const raw of list) {
      const e = cleanKeys(raw);
      const system = e.Particle?.AssetPathName?.split('.')[0];
      if (!system) continue;
      const character = key === 'Character Particle Info' || e.IsCharacterAttachment === true;
      const [owner, attach] = attachOf(e.VFXAttachPoint ?? e.AttachPoint, character);
      const off = e.ParticleSpawnLocationOffset ?? e.SpawnTransform?.Translation ?? { X: 0, Y: 0, Z: 0 };
      const r = e.ParticleSpawnRotationOffset, q = e.SpawnTransform?.Rotation;
      const blade = owner === 'weapon';
      entries.push({ system, owner, attach, spawnOffset: [off.X, -off.Y, off.Z],
        spawnRotation: blade ? BLADE_PIVOT.map(v => +v.toFixed(6)) : r ? rotatorQuat(r.Roll, r.Pitch, r.Yaw) : q ? mirror([q.X, q.Y, q.Z, q.W]) : [0, 0, 0, 1] });
    }
  }
  return entries;
}

// self-check: the idle FXC hangs each idle system on R:Root and on the left hand (quarter-turn spawn rotation)
const idle = fxcEntries('WhileEquipped');
assert.deepEqual(idle.map(e => e.owner + ':' + e.attach), ['weapon:R:Root', 'weapon:L:Root', 'weapon:R:Root', 'weapon:L:Root'], 'idle attach points');

// self-check: under the packed bind rotation, pivot * Rx(-90) is identity, i.e. a baseline part lies on the blade mesh
{
  const total = qmul(qmul([bx, -bz, by, bw], BLADE_PIVOT), [-Math.SQRT1_2, 0, 0, Math.SQRT1_2]);
  assert.ok(Math.abs(Math.abs(total[3]) - 1) < 1e-6, 'blade frame ' + total);
}
const entries = Object.fromEntries(Object.entries(SETS).map(([set, stem]) => [set, fxcEntries(stem)]));
const result = CHROMAS.map(([suffix, k]) => packer.buildPack(suffix, k, entries,
  'Kogitsune (Yokai) Lv2 Cascade emitters and material parameters from the exports, simulated by kogitsune-sim.mjs.'));
// timing self-check: the blades move fastest at 0.20 s in all four attack clips (S0 Dual_Wakizashi PSAs), and the
// effect delays come straight from Cascade, measured from the click like the montage. The first camera arc must be there.
for (const set of ['attack1', 'attack2', 'attack3', 'heavy']) {
  const first = Math.min(...result[0].sets[set].filter(p => p.owner === 'arms' && p.kind === 'mesh' && !p.hidden).map(p => p.delay));
  assert.ok(first >= 0.05 && first <= 0.25, `${set} first arc at ${first}s, swing is at 0.20s`);
}
// self-check: the main attack1 swipe reads its shape textures from the parent material's defaults and its sweep from V_Offset
{
  const swipe = result[0].sets.attack1.find(p => p.material === 'Melee_Yokai_Attack_01_Fire_MI');
  assert.ok(swipe?.mat.shape && swipe.mat.shape2 && swipe.mat.noise && swipe.mat.lut, 'attack1 swipe textures ' + JSON.stringify(swipe?.mat));
  assert.ok(swipe.mat.dyn[0] >= 0 && swipe.mat.dyn[2] >= 0, 'attack1 swipe dissolve/V_Offset channels ' + swipe.mat.dyn);
}
for (const r of result) console.log(r.stem, (r.bytes / 1024).toFixed(0) + ' KB', Object.entries(r.sets).map(([k, v]) => `${k}:${v.length}`).join(' '));
console.log('textures', packer.textureCount());
