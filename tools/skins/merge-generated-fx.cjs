'use strict';
// Adds generated effects (tools/skins/fx-translate.cjs output) to a hand descriptor without
// touching the effects it already has.
//
//   node tools/skins/merge-generated-fx.cjs --descriptor data/skins/<family>.vfx.json
//        --generated <work>/fx/<family>.vfx.json --prefix inspect-,reload- [--skip -elecstone]
const fs = require('node:fs');
const path = require('node:path');

function option(name) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : undefined;
}
const descriptorFile = path.resolve(option('descriptor') ?? '');
const generatedFile = path.resolve(option('generated') ?? '');
const prefixes = (option('prefix') ?? '').split(',').filter(Boolean);
// Effect name suffixes to leave out (for example a sprite whose only texture is a debug strip).
const skip = (option('skip') ?? '').split(',').filter(Boolean);
if (!option('descriptor') || !option('generated') || !prefixes.length) {
  console.error('Usage: merge-generated-fx.cjs --descriptor file --generated file --prefix a-,b-');
  process.exit(2);
}
const descriptor = JSON.parse(fs.readFileSync(descriptorFile, 'utf8'));
const generated = JSON.parse(fs.readFileSync(generatedFile, 'utf8'));
let added = 0;
for (const [name, effect] of Object.entries(generated.effects)) {
  if (!prefixes.some(prefix => name.startsWith(prefix)) || skip.some(suffix => name.endsWith(suffix)) ||
      descriptor.effects[name]) continue;
  descriptor.effects[name] = effect;
  descriptor.levels.vfx.push(name);
  added++;
}
fs.writeFileSync(descriptorFile, JSON.stringify(descriptor, null, 2) + '\n');
console.log(`Added ${added} effects to ${descriptorFile}`);
