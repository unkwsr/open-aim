#!/usr/bin/env node
// Builds the upstream feature inventory that docs/parity/parity.json is checked against.
//
//   node tools/upstream/inventory.mjs [--ref <commit>] [--upstream <clone dir>]
//
// Reads the upstream clone at a commit (default: the commit in upstream.lock.json) with
// git ls-tree and git show, so the clone's working tree is never touched.
// Writes docs/parity/inventory.json and docs/parity/INVENTORY.md.
import { existsSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { REPO_ROOT, loadLock, upstreamDir, parseArgs, listFiles, showFile, plain, writeText, git } from './lib.mjs';
import { classify } from './rules.mjs';

const MAP_NAMES = ['Abyss', 'Ascent', 'Bind', 'Breeze', 'Corrode', 'Fracture', 'Haven', 'Icebox',
  'Lotus', 'Pearl', 'Split', 'Summit', 'Sunset', 'Range'];

const args = parseArgs(process.argv.slice(2));
const lock = loadLock();
const dir = upstreamDir(args);
const ref = args.ref || lock.commit;
const commit = git(dir, 'rev-parse', ref).trim();
const files = listFiles(dir, commit);

function writeInventoryFile(name, text) {
  const path = join(REPO_ROOT, 'docs', 'parity', name);
  if (existsSync(path) && readFileSync(path, 'utf8').includes('\r\n')) {
    writeFileSync(path, plain(text.replace(/\r?\n/g, '\r\n')), 'utf8');
  } else {
    writeText(path, text);
  }
}

function parseDoc(scene) {
  if (!scene || scene.doc == null) return null;
  return typeof scene.doc === 'string' ? JSON.parse(scene.doc) : scene.doc;
}

// Drills
const drills = [];
for (const f of files.filter((x) => /^scenarios\/.+\.json$/.test(x.path))) {
  const raw = showFile(dir, commit, f.path);
  try {
    const s = JSON.parse(raw);
    const doc = parseDoc(s.scene);
    drills.push({
      file: f.path,
      name: s.item?.name,
      type: s.item?.type,
      mapId: s.item?.mapId ?? null,
      shareCode: s.item?.shareCode,
      schemaVersion: doc?.schemaVersion ?? null,
      spawners: doc?.spawners?.length ?? 0,
      actors: doc?.actors?.length ?? 0,
      behaviors: [...new Set((doc?.actors || []).flatMap((a) => (a.behaviors || []).map((b) => b.type || b.kind || '?')))],
      rules: doc?.rules ? Object.keys(doc.rules) : [],
    });
  } catch (e) {
    drills.push({ file: f.path, error: String(e.message || e) });
  }
}

// Maps: one entry per internal id, with the display name guessed from drill titles
const mapFiles = files.filter((x) => /^app\/site\/aim-maps\/[^/]+$/.test(x.path));
const mapIds = new Map();
for (const f of mapFiles) {
  const base = f.path.split('/').pop();
  const id = base.split('.')[0];
  if (!mapIds.has(id)) mapIds.set(id, { id, files: [], bytes: 0 });
  const m = mapIds.get(id);
  m.files.push(base.slice(id.length + 1));
  m.bytes += f.size;
}
for (const m of mapIds.values()) {
  const counts = {};
  for (const d of drills.filter((x) => x.mapId === m.id)) {
    for (const n of MAP_NAMES) if ((d.name || '').includes(n)) counts[n] = (counts[n] || 0) + 1;
  }
  const best = Object.entries(counts).sort((a, b) => b[1] - a[1])[0];
  m.displayName = best ? best[0] : null;
  m.drills = drills.filter((x) => x.mapId === m.id).length;
}

// Weapons and skins: a viewmodel id has <id>.json and <id>.bin
const vmDir = 'app/site/aim-viewmodel/';
const vmNames = new Set(files.filter((x) => x.path.startsWith(vmDir)).map((x) => x.path.slice(vmDir.length)));
const viewmodels = [...vmNames]
  .filter((n) => /^[a-z0-9-]+\.json$/.test(n) && vmNames.has(n.replace(/\.json$/, '.bin')))
  .map((n) => n.replace(/\.json$/, ''))
  .sort()
  .map((id) => ({
    id,
    equip: vmNames.has(`${id}.equip.json`),
    adsGraph: [...vmNames].some((n) => n.startsWith(`${id}.fpgraph.`)),
    loco: [...vmNames].some((n) => n.startsWith(`${id}.loco.`)),
    emissive: vmNames.has(`${id}-emissive.png`),
  }));

// Readable upstream modules (Electron shell, injected UI, Creator)
function describe(path) {
  const text = showFile(dir, commit, path) || '';
  const m = text.match(/^\s*(?:\/\/|\/\*+|#)\s*(.+)/m);
  return m ? m[1].replace(/\*\/\s*$/, '').trim().slice(0, 140) : '';
}
const modules = files
  .filter((x) => /^app\/[^/]+\.(js|cjs|mjs|css)$/.test(x.path) || /^app\/studio\/[^/]+\.(js|css|html)$/.test(x.path))
  .map((x) => ({ path: x.path, bytes: x.size, area: classify(x.path).area, note: describe(x.path) }));

// Minified game bundles: identity is the file name hash, so track sizes and count
const bundles = files
  .filter((x) => /^app\/site\/next\/js\/[^/]+\.js$/.test(x.path))
  .map((x) => ({ path: x.path, bytes: x.size }))
  .sort((a, b) => b.bytes - a.bytes);

// Every file by sync bucket, for sizing the importer work
const buckets = {};
for (const f of files) {
  const c = classify(f.path);
  const k = `${c.action}:${c.bucket}`;
  buckets[k] = buckets[k] || { files: 0, bytes: 0, area: c.area };
  buckets[k].files++;
  buckets[k].bytes += f.size;
}

const version = (showFile(dir, commit, 'CHANGELOG.md') || '').match(/^## \[([^\]]+)\]/m)?.[1] || null;
const inventory = {
  upstream: lock.repo,
  commit,
  version,
  totals: { files: files.length, bytes: files.reduce((a, f) => a + f.size, 0), drills: drills.length, maps: mapIds.size, viewmodels: viewmodels.length },
  maps: [...mapIds.values()].sort((a, b) => a.id.localeCompare(b.id)),
  drills,
  viewmodels,
  modules,
  bundles,
  buckets,
};
writeInventoryFile('inventory.json', JSON.stringify(inventory, null, 2) + '\n');

const mb = (n) => (n / 1048576).toFixed(1);
let md = `# Upstream inventory\n\nGenerated by \`node tools/upstream/inventory.mjs\` from ${lock.repo} at \`${commit.slice(0, 10)}\` (openVaim ${version}). Do not edit by hand.\n\n`;
md += `${inventory.totals.files} files, ${mb(inventory.totals.bytes)} MB, ${drills.length} drills, ${mapIds.size} maps, ${viewmodels.length} viewmodels.\n\n`;
md += `## Maps\n\n| Id | Name | Drills | MB | Files |\n|---|---|---|---|---|\n`;
for (const m of inventory.maps) md += `| ${m.id} | ${m.displayName || '?'} | ${m.drills} | ${mb(m.bytes)} | ${m.files.join(', ')} |\n`;
md += `\n## Drills by type\n\n| Type | Count |\n|---|---|\n`;
const byType = {};
for (const d of drills) byType[d.type || '?'] = (byType[d.type || '?'] || 0) + 1;
for (const [t, n] of Object.entries(byType).sort((a, b) => b[1] - a[1])) md += `| ${t} | ${n} |\n`;
const behaviors = {};
for (const d of drills) for (const b of d.behaviors || []) behaviors[b] = (behaviors[b] || 0) + 1;
md += `\n## Bot behaviors used by drills\n\n| Behavior | Drills |\n|---|---|\n`;
for (const [b, n] of Object.entries(behaviors).sort((a, b) => b[1] - a[1])) md += `| ${b} | ${n} |\n`;
md += `\n## Viewmodels\n\n| Id | Equip | ADS graph | Loco | Emissive |\n|---|---|---|---|---|\n`;
for (const v of viewmodels) md += `| ${v.id} | ${v.equip ? 'yes' : ''} | ${v.adsGraph ? 'yes' : ''} | ${v.loco ? 'yes' : ''} | ${v.emissive ? 'yes' : ''} |\n`;
md += `\n## Readable modules\n\n| File | KB | Area | First comment |\n|---|---|---|---|\n`;
for (const m of modules) md += `| ${m.path} | ${(m.bytes / 1024).toFixed(0)} | ${m.area} | ${m.note.replace(/\|/g, '/')} |\n`;
md += `\n## Minified game bundles\n\n| File | KB |\n|---|---|\n`;
for (const b of bundles) md += `| ${b.path} | ${(b.bytes / 1024).toFixed(0)} |\n`;
md += `\n## Files by sync bucket\n\n| Action:bucket | Area | Files | MB |\n|---|---|---|---|\n`;
for (const [k, v] of Object.entries(buckets).sort((a, b) => b[1].bytes - a[1].bytes)) md += `| ${k} | ${v.area} | ${v.files} | ${mb(v.bytes)} |\n`;
writeInventoryFile('INVENTORY.md', md);

console.log(`inventory: ${commit.slice(0, 10)} v${version}: ${drills.length} drills, ${mapIds.size} maps, ${viewmodels.length} viewmodels, ${modules.length} modules, ${bundles.length} bundles`);
const unclassified = Object.entries(buckets).filter(([k]) => k.endsWith(':unclassified'));
if (unclassified.length) console.log('unclassified files:', unclassified.map(([, v]) => v.files).reduce((a, b) => a + b, 0));
