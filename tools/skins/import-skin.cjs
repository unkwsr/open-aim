'use strict';
// One-pass skin import. A profile names the skin, its viewmodel ids, the extraction work
// folder and the generator that turns the cooked FXC/Cascade data into a vfx descriptor.
//
//   node tools/skins/import-skin.cjs --profile ninja
//   node tools/skins/import-skin.cjs --profile ninja --no-import --no-register
//   node tools/skins/import-skin.cjs --profile ninja --force
//
// The profile lives in tools/skins/profiles/<name>.json. `generator` may export:
//   build({work,out,ids}) -> { textures, descriptor }     a tuned generator that packs its own files
//   generate({work,family,prefix,events}) -> { descriptor, textures, meshes }
//                                                        the generic first-pass generator
//
// `meshFrom` copies a viewmodel's geometry and clips to a variant whose upstream package does not
// ship a .bin (Kuronami standard and purple reuse the white mesh). The importer pack is deleted
// before the rebuild so a stale shared pack can never hide a descriptor change.
const fs = require('node:fs');
const path = require('node:path');
const { spawnSync } = require('node:child_process');

const repo = path.resolve(__dirname, '../..');
const force = process.argv.includes('--force');
function option(name, fallback) {
  const at = process.argv.indexOf('--' + name);
  return at >= 0 ? process.argv[at + 1] : fallback;
}
const profileName = option('profile');
if (!profileName) {
  console.error('Usage: node tools/skins/import-skin.cjs --profile <name> [--out dir] [--no-import] [--no-register] [--force]');
  process.exit(2);
}
const profileFile = path.join(__dirname, 'profiles', profileName + '.json');
if (!fs.existsSync(profileFile)) {
  console.error('Missing profile ' + profileFile);
  process.exit(2);
}
const profile = JSON.parse(fs.readFileSync(profileFile, 'utf8'));
const out = path.resolve(option('out', process.env.AIMVAL_ASSETS || path.join(repo, 'assets-local')));
const work = path.resolve(option('work', path.join(out, profile.work || ('_work/' + profileName))));
const upstream = path.resolve(process.env.AIMVAL_UPSTREAM || path.join(repo, '.upstream/open-aim'));
const ids = profile.ids || [];
if (!profile.family || !ids.length || !Array.isArray(profile.variants) || !profile.variants.length) {
  console.error('Profile needs family, ids and variants');
  process.exit(2);
}
if (process.argv.includes('--extract')) {
  const run = spawnSync(process.execPath, [path.join(__dirname, 'extract-skin.cjs'),
    '--profile', profileName, '--work', work, '--out', out], { cwd: repo, stdio: 'inherit' });
  if (run.status !== 0) process.exit(run.status ?? 1);
}
const descriptorFile = path.join(repo, 'data/skins', profile.family + '.vfx.json');
if (fs.existsSync(descriptorFile) && !force) {
  const existing = JSON.parse(fs.readFileSync(descriptorFile, 'utf8'));
  if (!existing.generatedBy) {
    console.error('Refusing to overwrite hand-authored ' + path.relative(repo, descriptorFile) +
      '. Pass --force only if this profile owns that file.');
    process.exit(2);
  }
}
const generatorPath = path.resolve(__dirname, profile.generator || 'lib/auto-vfx.cjs');
const generator = require(generatorPath);
const result = generator.build
  ? generator.build({ work, out, ids })
  : (() => {
      const generated = generator.generate({
        work,
        family: profile.family,
        prefix: profile.prefix || (profile.family + '-vfx-'),
        events: profile.events || {}
      });
      const packed = require('./lib/vfx-pack.cjs').build({ out, ids, ...generated });
      return { ...generated, textures: packed.textures };
    })();
result.descriptor.generatedBy = 'tools/skins/import-skin.cjs';
const models = path.join(out, 'aim-viewmodel');
fs.mkdirSync(models, { recursive: true });
for (const [id, source] of Object.entries(profile.meshFrom || {})) {
  const bases = [path.join(models, source), path.join(upstream, 'app/site/aim-viewmodel', source)];
  const base = bases.find(candidate => fs.existsSync(candidate + '.bin'));
  if (!base) {
    console.error('Missing meshFrom source for ' + id + ': ' + source + '.bin');
    process.exitCode = 1;
    continue;
  }
  for (const suffix of ['.bin', '.equip.bin', '.equip.json']) {
    if (fs.existsSync(base + suffix)) fs.copyFileSync(base + suffix, path.join(models, id + suffix));
  }
  const manifest = path.join(upstream, 'app/site/aim-viewmodel', id + '.json');
  if (!fs.existsSync(path.join(models, id + '.json')) && fs.existsSync(manifest)) {
    fs.copyFileSync(manifest, path.join(models, id + '.json'));
  }
  console.log('Mesh source ' + source + ' -> ' + id);
}
const extras = require('./lib/skin-extras.cjs');
const extrasReport = {};
if (profile.killBannerKey) {
  extrasReport.killBanner = extras.importKillBanner({ work, out, key: profile.killBannerKey });
}
if (profile.sounds) {
  extrasReport.sounds = extras.importSounds({ work, out, family: profile.family, sounds: profile.sounds });
}
if (profile.reticle) {
  extrasReport.reticle = extras.importReticle({ work, out, family: profile.family, reticle: profile.reticle });
}
if (profile.materials) {
  extrasReport.materials = extras.remapMaterials({ work, out, ids, upstream,
    materials: profile.materials });
}
if (profile.attachment) {
  extrasReport.attachment = extras.importAttachment({ work, out, ids, upstream,
    attachment: profile.attachment });
}
for (const [name, ok] of Object.entries(extrasReport)) {
  console.log((ok ? 'Imported ' : 'Skipped ') + name);
}

fs.mkdirSync(path.dirname(descriptorFile), { recursive: true });
fs.writeFileSync(descriptorFile, JSON.stringify(result.descriptor, null, 2) + '\n');
console.log('Wrote ' + path.relative(repo, descriptorFile));
const textureCount = Array.isArray(result.textures) ? result.textures.length
  : Object.keys(result.textures || {}).length;
console.log('Textures: ' + textureCount + '  ids: ' + ids.join(', '));

if (!process.argv.includes('--no-register')) {
  const registryFile = path.join(repo, 'data/skins/registry.json');
  const registry = JSON.parse(fs.readFileSync(registryFile, 'utf8'));
  const variants = profile.variants || ids.map(id => ({
    id, label: id.split('-').pop(), swatch: '#ffffff', chroma: 'standard'
  }));
  const entry = {
    family: profile.family,
    weapon: profile.weapon || 'vandal',
    name: profile.name || profile.family,
    ...(profile.media ? { media: profile.media } : {}),
    vfx: 'data/skins/' + profile.family + '.vfx.json',
    ...(profile.killBannerKey ? { killBanner: profile.killBannerKey } : {}),
    ...(profile.audio ? { audio: profile.audio } : {}),
    variants
  };
  const at = registry.skins.findIndex(skin => skin.family === profile.family);
  if (at >= 0) registry.skins[at] = { ...registry.skins[at], ...entry };
  else registry.skins.push(entry);
  fs.writeFileSync(registryFile, JSON.stringify(registry, null, 2) + '\n');
  console.log('Registered ' + profile.family + ' with ' + variants.length + ' variants');
}

if (!process.argv.includes('--no-import')) {
  const exe = path.join(repo, 'build/dev/apps/import/aimval_import.exe');
  if (fs.existsSync(exe)) {
    const env = {
      ...process.env,
      AIMVAL_ASSETS: out,
      AIMVAL_PACK_ROOT: path.join(out, 'content'),
      AIMVAL_UPSTREAM: upstream
    };
    for (const id of ids) {
      // A cached pack can predate the generated vfx files. Delete it and force a rebuild.
      fs.rmSync(path.join(out, 'content/viewmodels', id + '.pack'), { force: true });
      const run = spawnSync(exe, ['--viewmodel', id], { cwd: repo, stdio: 'inherit', env });
      if (run.status !== 0) {
        console.error('Viewmodel import failed for ' + id);
        process.exitCode = 1;
      }
    }
  } else {
    console.error('Viewmodel importer not built; run tools/launch-aimval.ps1 -Preset dev -NoLaunch first');
    process.exitCode = 1;
  }
}
