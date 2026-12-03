// Shared helpers for the upstream tools. Node 20+, no dependencies.
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync, writeFileSync, mkdirSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

export const REPO_ROOT = resolve(dirname(fileURLToPath(import.meta.url)), '..', '..');
export const LOCK_PATH = join(REPO_ROOT, 'upstream.lock.json');

export function readJson(path) {
  return JSON.parse(readFileSync(path, 'utf8'));
}

// Upstream drill names and changelogs contain long and medium dashes. AimVal's docs never do,
// so generated files swap them for a plain hyphen.
const DASHES = new RegExp('[' + String.fromCharCode(0x2013, 0x2014) + ']', 'g');
export function plain(text) {
  return text.replace(DASHES, '-');
}

export function writeJson(path, value) {
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, plain(JSON.stringify(value, null, 2)) + '\n', 'utf8');
}

export function writeText(path, text) {
  mkdirSync(dirname(path), { recursive: true });
  writeFileSync(path, plain(text.replace(/\r\n/g, '\n')), 'utf8');
}

export function loadLock() {
  return readJson(LOCK_PATH);
}

// The upstream clone lives outside Git tracking because it holds about 1.4 GB of game files.
// Override with AIMVAL_UPSTREAM=<path> or --upstream <path>.
export function upstreamDir(args) {
  const lock = loadLock();
  const fromArg = args.upstream;
  const dir = fromArg || process.env.AIMVAL_UPSTREAM || join(REPO_ROOT, lock.localClone);
  return resolve(dir);
}

export function git(dir, ...args) {
  return execFileSync('git', ['-C', dir, ...args], {
    encoding: 'utf8',
    maxBuffer: 512 * 1024 * 1024,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
}

export function ensureClone(dir, lock) {
  if (existsSync(join(dir, '.git'))) return;
  mkdirSync(dir, { recursive: true });
  execFileSync('git', ['clone', '--no-checkout', lock.repo, dir], { stdio: 'inherit' });
  // Upstream has paths longer than MAX_PATH on Windows.
  git(dir, 'config', 'core.longpaths', 'true');
  git(dir, 'checkout', lock.commit);
}

export function parseArgs(argv) {
  const out = { _: [] };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a.startsWith('--')) {
      const key = a.slice(2);
      const next = argv[i + 1];
      if (next === undefined || next.startsWith('--')) out[key] = true;
      else { out[key] = next; i++; }
    } else out._.push(a);
  }
  return out;
}

// Read a file at a commit without touching the working tree.
export function showFile(dir, ref, path) {
  try { return git(dir, 'show', `${ref}:${path}`); } catch { return null; }
}

export function listFiles(dir, ref) {
  return git(dir, 'ls-tree', '-r', '--long', ref)
    .split('\n')
    .filter(Boolean)
    .map((line) => {
      const tab = line.indexOf('\t');
      const meta = line.slice(0, tab).trim().split(/\s+/);
      return { path: line.slice(tab + 1), size: meta[3] === '-' ? 0 : Number(meta[3]) };
    });
}

export function today() {
  return new Date().toISOString().slice(0, 10);
}
