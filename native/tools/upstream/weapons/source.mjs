// Locates and beautifies the upstream bundle that holds the weapon tables.
//
// Upstream ships minified chunks under app/site/next/js. The weapon data lives in the game
// bundle (BiMsX6Xn.js at f74986c). Beautified copies are cached in build/tmp/weapons so a
// second run is byte-identical and does not touch the read-only clone.

import { execFileSync } from 'node:child_process';
import { createHash } from 'node:crypto';
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

export const REPO_ROOT = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..');
export const UPSTREAM_COMMIT = '91eb5be6415a952ccb07fec2aa953f56569d221a';
export const BUNDLE = 'app/site/next/js/BiMsX6Xn.js';
export const GAME_BUNDLE = 'app/site/next/js/CnrSARj_.js';
export const PRETTIER = 'prettier@3.3.3';

export function upstreamDir() {
  const dir = process.env.AIMVAL_UPSTREAM;
  if (!dir) throw new Error('Set AIMVAL_UPSTREAM to the open-aim clone (see docs/UPSTREAM_SYNC.md)');
  if (!existsSync(join(dir, BUNDLE))) throw new Error(`No ${BUNDLE} under ${dir}`);
  return dir;
}

export function cacheDir() {
  const dir = join(REPO_ROOT, 'build', 'tmp', 'weapons');
  mkdirSync(dir, { recursive: true });
  return dir;
}

// Beautify one bundle into build/tmp/weapons/<name>.js. Prettier 3.3.3 and parser babel are
// the versions docs/TRACES.md and docs/UPSTREAM_SYNC.md use, so line citations stay stable.
export function beautified(upstream, relativePath) {
  const name = relativePath.split('/').pop().replace(/\.js$/, '');
  const source = join(upstream, relativePath);
  const text = readFileSync(source, 'utf8');
  const stamp = createHash('sha256').update(text).digest('hex').slice(0, 16);
  const out = join(cacheDir(), `${name}.${stamp}.beautified.js`);
  if (!existsSync(out)) {
    const args = [
      '--yes',
      PRETTIER,
      '--ignore-path',
      join(upstream, '.gitignore'),
      '--parser',
      'babel',
      source,
    ];
    const pretty = execFileSync(process.platform === 'win32' ? 'npx.cmd' : 'npx', args, {
      encoding: 'utf8',
      maxBuffer: 256 * 1024 * 1024,
      shell: process.platform === 'win32',
      stdio: ['ignore', 'pipe', 'pipe'],
    });
    writeFileSync(out, pretty, 'utf8');
  }
  return { path: out, text: readFileSync(out, 'utf8') };
}

export function lineOf(text, index) {
  let line = 1;
  for (let i = 0; i < index; i += 1) if (text.charCodeAt(i) === 10) line += 1;
  return line;
}

export function lineRange(text, start, end) {
  return [lineOf(text, start), lineOf(text, end)];
}
