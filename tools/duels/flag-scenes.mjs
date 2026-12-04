#!/usr/bin/env node
// Merge the game server's duel-flags.jsonl into website Duel scene notes.
// The website Duel editor reads the same <map>.json shape, so a flag lands on
// the scene Ryan reviews without changing any spawn data.
//
//   node tools/duels/flag-scenes.mjs --scenes ascent.json --flags duel-flags.jsonl
//   node tools/duels/flag-scenes.mjs --scenes ascent.json --flags duel-flags.jsonl \
//     --out aside.flags.json --since 1764800000
//
// The default output replaces the scene file atomically. Run it on the website
// host, or write an aside file and import it through the dashboard's
// sync-duels.mjs. Duplicate notes are skipped, so a repeated run is safe.
import { readFile, rename, rm, writeFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

export const flagReasons = Object.freeze({
  stuckSpawn: 'stuck spawn',
  seenAtSpawn: 'seen at spawn',
  unfairAngle: 'unfair angle',
  other: 'other'
});

function flagLine(flag) {
  const label = flagReasons[flag.reason] ?? flagReasons.other;
  const date = new Date(flag.time * 1000);
  const stamp = Number.isNaN(date.getTime())
    ? 'unknown time'
    : date.toISOString().slice(0, 16).replace('T', ' ') + ' UTC';
  return `Flag: ${label} (round ${flag.round}, seat ${flag.seat + 1}, ${stamp})`;
}

export function readFlags(text) {
  const flags = [];
  for (const [index, line] of text.split(/\r?\n/).entries()) {
    if (!line.trim()) continue;
    let entry;
    try {
      entry = JSON.parse(line);
    } catch {
      throw new Error(`duel-flags.jsonl line ${index + 1} is not JSON`);
    }
    if (typeof entry !== 'object' || entry === null || Array.isArray(entry)) {
      throw new Error(`duel-flags.jsonl line ${index + 1} is not an object`);
    }
    const scene = typeof entry.scene === 'string' ? entry.scene : '';
    const reason = typeof entry.reason === 'string' && entry.reason in flagReasons
      ? entry.reason : 'other';
    const time = Number.isFinite(entry.time) ? entry.time : Math.floor(Date.now() / 1000);
    const round = Number.isInteger(entry.round) && entry.round > 0 ? entry.round : 0;
    const seat = Number.isInteger(entry.seat) && entry.seat >= 0 && entry.seat <= 1
      ? entry.seat : 0;
    if (!scene) continue;
    flags.push({ scene, reason, time, round, seat });
  }
  return flags;
}

export const maxNotesLength = 4000;

export function mergeFlagNotes(doc, flags, { since = 0 } = {}) {
  if (!doc || typeof doc !== 'object' || !Array.isArray(doc.setups)) {
    throw new Error('A website scene file needs a setups array');
  }
  const scenes = new Map(doc.setups.map(scene => [scene.id, scene]));
  const seen = new Set();
  let merged = 0, duplicates = 0, unknown = 0, old = 0, overflow = 0;
  for (const flag of flags) {
    if (flag.time < since) {
      ++old;
      continue;
    }
    const scene = scenes.get(flag.scene);
    if (!scene) {
      ++unknown;
      continue;
    }
    const line = flagLine(flag);
    const notes = typeof scene.notes === 'string' ? scene.notes : '';
    if (notes.split(/\r?\n/).includes(line) || seen.has(`${scene.id}\n${line}`)) {
      ++duplicates;
      continue;
    }
    const next = notes ? `${notes}\n${line}` : line;
    if (next.length > maxNotesLength) {
      ++overflow;
      continue;
    }
    seen.add(`${scene.id}\n${line}`);
    scene.notes = next;
    ++merged;
  }
  return { doc, merged, duplicates, unknown, old, overflow };
}

function parseArgs(argv) {
  const options = { scenes: '', flags: '', out: '', since: 0 };
  for (let i = 0; i < argv.length; ++i) {
    const key = argv[i];
    if (key === '--scenes') options.scenes = argv[++i] ?? '';
    else if (key === '--flags') options.flags = argv[++i] ?? '';
    else if (key === '--out') options.out = argv[++i] ?? '';
    else if (key === '--since') options.since = Number(argv[++i]);
    else throw new Error(`Unknown option ${key}`);
  }
  if (!options.scenes || !options.flags) {
    throw new Error('Expected --scenes <map.json> and --flags <duel-flags.jsonl>');
  }
  return options;
}

async function main() {
  const options = parseArgs(process.argv.slice(2));
  const scenes = resolve(options.scenes);
  const flagsPath = resolve(options.flags);
  const output = options.out ? resolve(options.out) : scenes;
  const doc = JSON.parse(await readFile(scenes, 'utf8'));
  const flags = readFlags(await readFile(flagsPath, 'utf8'));
  const result = mergeFlagNotes(doc, flags, { since: options.since });
  const temp = output + '.' + process.pid + '.tmp';
  try {
    await writeFile(temp, JSON.stringify(result.doc, null, 2) + '\n', { flag: 'wx' });
    await rename(temp, output);
  } finally {
    await rm(temp, { force: true });
  }
  console.log(`Merged ${result.merged} flag note(s) into ${output}: ` +
    `${result.duplicates} duplicate(s), ${result.unknown} unknown scene(s), ` +
    `${result.old} older than --since, ${result.overflow} over ${maxNotesLength} notes.`);
}

if (process.argv[1] && import.meta.url === pathToFileURL(resolve(process.argv[1])).href) {
  main().catch(error => {
    console.error(error.message);
    process.exitCode = 1;
  });
}
