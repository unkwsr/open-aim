import { spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { once } from 'node:events';
import { readdir, readFile, writeFile } from 'node:fs/promises';
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { git, loadLock, upstreamDir } from '../upstream/lib.mjs';

const upstream = upstreamDir({});
const { commit } = loadLock();
if (git(upstream, 'rev-parse', 'HEAD').trim() !== commit
    || git(upstream, 'status', '--porcelain', '--', 'app/site/aim-maps', 'base/aim-maps', 'scenarios').trim()) {
    throw new Error('Use a clean upstream checkout at the pinned commit');
}

async function describe(path) {
    const child = spawn('git', ['-C', upstream, 'cat-file', 'blob', `${commit}:${path}`],
        { stdio: ['ignore', 'pipe', 'inherit'], windowsHide: true });
    const closed = once(child, 'close');
    const hash = createHash('sha256');
    const text = path.endsWith('.json') ? [] : null;
    let size = 0;
    for await (const chunk of child.stdout) {
        size += chunk.length;
        hash.update(chunk);
        text?.push(chunk);
    }
    if ((await closed)[0] !== 0) throw new Error(`Could not read pinned blob ${path}`);
    const asset = { path, size, sha256: hash.digest('hex') };
    if (text) {
        const windows = Buffer.from(Buffer.concat(text).toString('utf8').replace(/\r?\n/g, '\r\n'));
        if (windows.length > size) {
            asset.windowsCheckout = {
                size: windows.length,
                sha256: createHash('sha256').update(windows).digest('hex')
            };
        }
    }
    return asset;
}

const scenes = new Map();
for (const name of (await readdir(join(upstream, 'scenarios'))).sort()) {
    if (!name.endsWith('.json')) continue;
    const path = `scenarios/${name}`;
    const doc = JSON.parse(await readFile(join(upstream, path), 'utf8')).scene?.doc;
    const map = doc?.environment?.map;
    const p = doc?.playerSpawn?.position;
    if (!map || !p) continue;
    if (!scenes.has(map)) scenes.set(map, []);
    const entries = scenes.get(map);
    if (entries.length < 2 && entries.every(({ position: a }) =>
        Math.hypot(p.x - a.x, p.y - a.y, p.z - a.z) >= 5)) {
        entries.push({ path, position: p });
    }
}

const terrain = new Map();
for (const directory of ['base/aim-maps', 'app/site/aim-maps']) {
    const files = new Set(await readdir(join(upstream, directory)));
    for (const file of files) {
        if (!file.endsWith('.collision.json')) continue;
        const map = file.slice(0, -'.collision.json'.length);
        const sidecars = ['collision.json', 'glb', 'ropes.json', 'surfaces.json']
            .map(suffix => `${map}.${suffix}`).filter(name => files.has(name));
        terrain.set(map, sidecars.map(name => `${directory}/${name}`));
    }
}
const maps = {};
for (const map of [...terrain.keys()].sort()) {
    const spawns = scenes.get(map);
    // Duels need two spawn scenarios and drafted scenes; other maps (aimrush1, or canyon
    // until it has data/duels/canyon.draft.json) stay out of the catalog.
    if (spawns?.length !== 2) {
        console.log(`Skipping ${map}: ${spawns?.length ?? 0} spawn scenarios`);
        continue;
    }
    if (!existsSync(new URL(`../../data/duels/${map}.draft.json`, import.meta.url))) {
        console.log(`Skipping ${map}: no data/duels/${map}.draft.json`);
        continue;
    }
    maps[map] = {
        terrain: await Promise.all(terrain.get(map).map(describe)),
        spawns: await Promise.all(spawns.map(({ path }) => describe(path)))
    };
}
await writeFile(new URL('./map-catalog.json', import.meta.url),
    JSON.stringify({ commit, maps }, null, 2) + '\n', 'utf8');
