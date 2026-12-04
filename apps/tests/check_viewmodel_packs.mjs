// Regression test for "Viewmodel mesh bone outside rig" (engine/render/viewmodel/viewmodel.cpp).
// Validates every local viewmodel pack and every source json/bin pair against its own skeleton,
// so a stale pack that no longer matches the rig fails here instead of at client startup.
// Usage: node apps/tests/check_viewmodel_packs.mjs [pack file or folder ...]
import assert from 'node:assert/strict';
import { existsSync, readdirSync, readFileSync, statSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';
import { validateEquip, validatePack, validatePair } from '../../tools/skins/lib/viewmodel-pack.cjs';

const repo = resolve(dirname(fileURLToPath(import.meta.url)), '../..');

// A one bone skeleton with one weighted vertex. Joint 1 is outside it, which is the exact
// mismatch that killed the Prelude chroma at startup.
function syntheticManifest(joint) {
  const skeleton = { names: ['Root'], parents: [-1], t: [0, 0, 0], q: [0, 0, 0, 1] };
  const mesh = { verts: 1, tris: 0 };
  return {
    arms: { ...mesh, skeleton }, gun: { ...mesh, skeleton }, anims: {},
    offsets: { 'arms.mesh': [0, 40], 'gun.mesh': [40, 40] }
  };
}

function syntheticBin(armsJoint, gunJoint) {
  const bin = Buffer.alloc(80);
  bin[32] = armsJoint; bin[36] = 255;
  bin[40 + 32] = gunJoint; bin[40 + 36] = 255;
  return bin;
}

// Prove the checker itself catches the failure before trusting its verdict on the packs.
assert.deepEqual(validatePair(syntheticManifest(0), syntheticBin(0, 0)), []);
const mismatch = validatePair(syntheticManifest(0), syntheticBin(0, 1));
assert.equal(mismatch.length, 1, 'a weighted joint outside the skeleton must be rejected');
assert.match(mismatch[0], /gun: 1 weighted vertices use bone 1 outside the 1-bone skeleton/);

const equip = {
  arms: { frames: 1, duration: 1, format: 'trs32', bones: [1] }, gun: {},
  offsets: { 'arms.anim': [0, 40] }
};
assert.match(validateEquip(equip, Buffer.alloc(40), 1, 1)[0],
    /arms: clip bone 1 outside the 1-bone rig/);

const targets = process.argv.slice(2).map(path => resolve(path));
if (!targets.length) {
  for (const folder of ['content/viewmodels', 'assets-local/content/viewmodels']) {
    const path = join(repo, folder);
    if (existsSync(path)) targets.push(path);
  }
}

const problems = [];
let checked = 0;
let packs = 0;
for (const target of targets) {
  if (!existsSync(target)) {
    problems.push(`${target}: missing`);
    continue;
  }
  const files = statSync(target).isDirectory()
    ? readdirSync(target).filter(file => file.endsWith('.pack')).map(file => join(target, file))
    : [target];
  for (const file of files) {
    if (!file.endsWith('.pack')) continue;
    packs++;
    for (const problem of validatePack(file)) problems.push(`${file}: ${problem}`);
  }
}

// The source pairs are what the importer writes before aimval_import packs them.
const source = join(repo, 'assets-local/aim-viewmodel');
if (existsSync(source)) {
  for (const file of readdirSync(source).filter(name => name.endsWith('.json'))) {
    if (file.includes('.equip') || file.includes('.vfx')) continue;
    const manifest = JSON.parse(readFileSync(join(source, file), 'utf8'));
    if (!manifest.offsets || !manifest.arms?.skeleton || !manifest.gun?.skeleton) continue;
    const bin = join(source, file.slice(0, -5) + '.bin');
    if (!existsSync(bin)) continue;
    checked++;
    for (const problem of validatePair(manifest, readFileSync(bin))) {
      problems.push(`${file}: ${problem}`);
    }
  }
}

if (!packs && !checked) {
  console.log('Skipped viewmodel pack check: no local packs or source pairs.');
  process.exit(77);
}
if (problems.length) {
  console.error(problems.join('\n'));
  process.exit(1);
}
console.log(`Viewmodel packs consistent: ${packs} packs, ${checked} source pairs.`);
