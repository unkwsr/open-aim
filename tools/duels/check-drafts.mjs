#!/usr/bin/env node
// Runs the C++ validate_duel_list check over every data/duels/<map>.draft.json
// and prints map, scene index, scene id, and failure reason.
//
//   node tools/duels/check-drafts.mjs [map]
import { existsSync } from 'node:fs';
import { join } from 'node:path';
import { spawnSync } from 'node:child_process';
import { REPO_ROOT } from './lib/sources.mjs';

const candidates = [
  join(REPO_ROOT, 'build', 'dev', 'apps', 'tests', 'aimval_tests.exe'),
  join(REPO_ROOT, 'build', 'release', 'apps', 'tests', 'aimval_tests.exe'),
  join(REPO_ROOT, 'build', 'dev', 'apps', 'tests', 'aimval_tests'),
  join(REPO_ROOT, 'build', 'release', 'apps', 'tests', 'aimval_tests'),
];

const binary = candidates.find((p) => existsSync(p));
if (!binary) {
  console.error('Could not find aimval_tests binary. Build dev or release first.');
  process.exit(2);
}

const args = ['--check-drafts', ...process.argv.slice(2)];
const res = spawnSync(binary, args, { cwd: REPO_ROOT, stdio: 'inherit' });
if (res.error) {
  console.error(res.error.message);
  process.exit(2);
}
process.exit(res.status ?? 1);
