'use strict';
// Generic full-skin extractor. A profile names the package folder and sound prefixes; this builds
// the headless CUE4Parse extractor, checks the game guard, then writes actorx, gltf, json and
// sounds into the profile work folder. Riot-derived files stay in the git-ignored assets layer.
//
//   node tools/skins/extract-skin.cjs --profile ninja
//   node tools/skins/extract-skin.cjs --profile ninja --work <assets>/_work/ninja
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');

const repo = path.resolve(__dirname, '../..');
function option(name, fallback) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : fallback;
}
const profileName = option('profile');
if (!profileName) {
  console.error('Usage: node tools/skins/extract-skin.cjs --profile <name> [--work dir]');
  process.exit(2);
}
const profileFile = path.join(__dirname, 'profiles', profileName + '.json');
if (!fs.existsSync(profileFile)) {
  console.error('Missing profile ' + profileFile);
  process.exit(2);
}
const profile = JSON.parse(fs.readFileSync(profileFile, 'utf8'));
const extract = profile.extract;
if (!extract || !extract.packages) {
  console.error('Profile has no extract.packages');
  process.exit(2);
}
const out = path.resolve(option('out', process.env.AIMVAL_ASSETS || path.join(repo, 'assets-local')));
const work = path.resolve(option('work', path.join(out, profile.work || ('_work/' + profileName))));
const binaries = path.join(repo, 'build/tmp/skin-extract/bin/Release/net10.0');
const exe = path.join(binaries, 'Extract.exe');
const patterns = Array.isArray(extract.packages) ? extract.packages.join('|') : extract.packages;
const sounds = Array.isArray(extract.sounds) ? extract.sounds.join('|') : extract.sounds;

function run(command, args, cwd) {
  const result = spawnSync(command, args, { cwd, stdio: 'inherit' });
  if (result.status !== 0) throw new Error('Command failed: ' + command + ' ' + args.join(' '));
}

const guard = spawnSync(process.execPath, [path.join(repo, 'tools/game-guard.mjs')], {
  cwd: repo, stdio: 'inherit'
});
if (guard.status !== 0) {
  console.error('VALORANT is running. Stop here.');
  process.exit(2);
}

if (!fs.existsSync(exe)) {
  run('dotnet', ['build', 'tools/skins/extract/Extract.csproj', '-c', 'Release',
    '-nodeReuse:false', '-p:UseSharedCompilation=false', '-v', 'q'], repo);
}
if (!fs.existsSync(exe)) throw new Error('Extractor was not built: ' + exe);

const cue = process.env.CUE4PARSE_DIR || path.join(process.env.USERPROFILE || '', 'cue4parse/tools');
for (const dll of ['oodle-data-shared.dll', 'CUE4Parse-Natives.dll', 'zlib-ng2.dll']) {
  if (fs.existsSync(path.join(binaries, dll))) continue;
  const found = [];
  const walk = dir => {
    if (!fs.existsSync(dir)) return;
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) walk(full);
      else if (entry.name === dll) found.push(full);
    }
  };
  walk(cue);
  if (found[0]) fs.copyFileSync(found[0], path.join(binaries, dll));
}

const env = { ...process.env, AIMVAL_FMODEL: process.env.AIMVAL_FMODEL || path.join(repo, 'FModel') };
for (const [kind, args] of [
  ['actorx', ['export', patterns, path.join(work, 'actorx'), 'actorx']],
  ['gltf', ['export', patterns, path.join(work, 'gltf'), 'gltf']],
  ['json', ['json', patterns, path.join(work, 'json')]],
  ...(sounds ? [['sounds', ['sounds', sounds, path.join(work, 'sounds')]]] : [])
]) {
  console.log('Extracting ' + kind + '...');
  const result = spawnSync(exe, args, { cwd: binaries, stdio: 'inherit', env });
  if (result.status !== 0) throw new Error('Extraction failed for ' + kind);
}
console.log('Extracted ' + profileName + ' to ' + work);
