'use strict';
// Translates a skin's extracted effect data into a vfx descriptor and packs its textures and
// meshes. See lib/fx-translate.cjs for the mapping rules.
//
//   node tools/skins/fx-translate.cjs --work assets-local/_work/dsauto --skin "Prelude to Chaos Vandal"
//        --family prelude-chaos-vandal --variants standard=,green=v1,white=v2,blue=v3
//        [--descriptor file] [--out assets --ids id1,id2] [--report file] [--include-generic]
//
// Without --descriptor the result goes to <work>/fx/<family>.vfx.json, so a hand-authored
// descriptor in data/skins is never overwritten by accident.
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const { translate } = require('./lib/fx-translate.cjs');

const repo = path.resolve(__dirname, '../..');
function option(name, fallback) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : fallback;
}
const work = option('work');
const family = option('family');
if (!work || !family || (!option('skin') && !option('root'))) {
  console.error('Usage: node tools/skins/fx-translate.cjs --work <dir> --family <id> (--skin <name> | --root /Game/... --codename X) [--variants id=folder,...] [--descriptor file] [--out dir --ids a,b] [--report file]');
  process.exit(2);
}
let root = option('root');
let codename = option('codename');
if (option('skin')) {
  const run = spawnSync('python', [path.join(repo, 'tools/asset_index/assetdb.py'), '--json', 'skin',
    ...option('skin').split(' ')], { encoding: 'utf8' });
  if (run.status !== 0) {
    console.error(run.stderr || 'assetdb skin lookup failed');
    process.exit(1);
  }
  const skin = JSON.parse(run.stdout);
  root = root || skin.root;
  codename = codename || skin.codename;
}
const variants = option('variants')?.split(',').map(item => {
  const [id, folder = ''] = item.split('=');
  return { id, folder };
});
const result = translate({
  work: path.resolve(work), family, root, codename, variants,
  prefix: option('prefix', family + '-vfx-'),
  includeGeneric: process.argv.includes('--include-generic')
});
result.descriptor.generatedBy = 'tools/skins/fx-translate.cjs';

const descriptorFile = path.resolve(option('descriptor', path.join(work, 'fx', family + '.vfx.json')));
fs.mkdirSync(path.dirname(descriptorFile), { recursive: true });
fs.writeFileSync(descriptorFile, JSON.stringify(result.descriptor, null, 2) + '\n');
const reportFile = path.resolve(option('report', descriptorFile.replace(/\.vfx\.json$/, '.report.json')));
const sources = {};
for (const [id, effects] of Object.entries(result.perVariant)) {
  sources[id] = Object.fromEntries(Object.entries(effects).map(([key, e]) => [key, e.source + (e.notes ? ' ' + e.notes.join('; ') : '')]));
}
fs.writeFileSync(reportFile, JSON.stringify({ ...result.report, sources }, null, 2) + '\n');

if (option('out')) {
  const ids = (option('ids') || '').split(',').filter(Boolean);
  if (!ids.length) {
    console.error('--out needs --ids');
    process.exit(2);
  }
  require('./lib/vfx-pack.cjs').build({ out: path.resolve(option('out')), ids, descriptor: result.descriptor,
    textures: result.textures, meshes: result.meshes });
}
const effects = Object.keys(result.descriptor.effects);
console.log(`Wrote ${descriptorFile}: ${effects.length} effects, ${Object.keys(result.textures).length} textures, ${Object.keys(result.meshes).length} meshes`);
console.log(`Report ${reportFile}: ${result.report.skipped.length} skipped, ${result.report.missing.length} missing, ${Object.keys(result.report.unmapped).length} materials with unmapped parameters`);
