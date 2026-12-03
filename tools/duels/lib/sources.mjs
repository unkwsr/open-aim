// Upstream sources for duel setup drafts: map list, drill scenes and minimap callouts.
import { existsSync, mkdirSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export const REPO_ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');

export const MAP_NAMES = {
  infinity: 'Abyss',
  ascent: 'Ascent',
  duality: 'Bind',
  rook: 'Corrode',
  triad: 'Haven',
  port: 'Icebox',
  jam: 'Lotus',
  pitt: 'Pearl',
  juliett: 'Sunset',
  bonsai: 'Split',
  plummet: 'Summit',
};

// Fixed order so --all output and reports are stable.
export const MAP_IDS = [
  'infinity',
  'ascent',
  'duality',
  'rook',
  'triad',
  'port',
  'jam',
  'pitt',
  'juliett',
  'bonsai',
  'plummet',
];

export function parseArgs(argv) {
  const out = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith('--')) {
      const key = a.slice(2);
      const next = argv[i + 1];
      if (next === undefined || next.startsWith('--')) out[key] = true;
      else {
        out[key] = next;
        i++;
      }
    } else out._.push(a);
  }
  return out;
}

export function readJson(path) {
  return JSON.parse(readFileSync(path, 'utf8'));
}

export function writeJson(path, value) {
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, plain(JSON.stringify(value, null, 2)) + '\n', 'utf8');
}

export function upstreamDir(args = {}) {
  return resolve(args.upstream || process.env.AIMVAL_UPSTREAM || join(REPO_ROOT, '.upstream', 'open-aim'));
}

// Upstream names use en dashes. AimVal text never does, so generated names use a hyphen.
const DASHES = new RegExp('[' + String.fromCharCode(0x2013, 0x2014) + ']', 'g');
export function plain(text) {
  return String(text).replace(DASHES, '-');
}

export function loadDrills(upstreamDirPath) {
  const dir = join(upstreamDirPath, 'scenarios');
  if (!existsSync(dir)) throw new Error(`No scenarios directory under ${upstreamDirPath}`);
  const drills = [];
  for (const file of readdirSync(dir).sort()) {
    if (!file.endsWith('.json')) continue;
    const raw = readJson(join(dir, file));
    const doc = typeof raw.scene?.doc === 'string' ? JSON.parse(raw.scene.doc) : raw.scene?.doc;
    if (!doc) continue;
    drills.push({
      file: `scenarios/${file}`,
      name: plain(raw.item?.name || file),
      type: raw.item?.type,
      mapId: raw.item?.mapId ?? null,
      playerSpawn: doc.playerSpawn || null,
      spawners: (doc.spawners || []).map((s) => ({
        id: s.id,
        name: plain(s.name || s.id),
        position: s.position,
        faceTarget: s.faceTarget !== false,
        kind: s.kind,
      })),
    });
  }
  return drills;
}

// Callout display names must be unique inside a map; Icebox legitimately has two "Site"
// and two "Spawn" callouts. Later duplicates get a numeric suffix.
export function loadCallouts(geometry) {
  const seen = new Map();
  return (geometry.minimap.callouts || []).map((c) => {
    const base = plain(c.name);
    const count = (seen.get(base) || 0) + 1;
    seen.set(base, count);
    return {
      id: c.id,
      name: count === 1 ? base : `${base} ${count}`,
      baseName: base,
      x: c.x,
      z: c.z,
    };
  });
}
