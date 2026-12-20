#!/usr/bin/env node
// Parity ledger check: status vocabulary, row shape, evidence notes and a lock that is not stale.
//
//   node tools/parity/check.mjs             structural check; open rows are reported, not failed
//   node tools/parity/check.mjs --complete  fails while any row is still open for Ryan or work
//
// The M10 gate uses --complete. tools/check.ps1 runs the structural check on every build.
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const parity = JSON.parse(readFileSync(join(root, 'docs/parity/parity.json'), 'utf8'));
const lock = JSON.parse(readFileSync(join(root, 'upstream.lock.json'), 'utf8'));
const complete = process.argv.includes('--complete');
const errors = [];

const statuses = new Set(parity.statuses || []);
const areas = new Set(Object.keys(parity.areas || {}));
if (!parity.upstreamRef) {
  errors.push('docs/parity/parity.json has no upstreamRef');
} else if (parity.upstreamRef !== lock.commit) {
  errors.push(`upstreamRef ${parity.upstreamRef.slice(0, 10)} does not match the lock ${lock.commit.slice(0, 10)}`);
}

const ids = new Set();
const counts = {};
const open = [];
const evidence = /apps\/|engine\/|game\/|data\/|traces\/|build\/validation|\.cpp|\.mjs|\.json|test|trace|fixture|check\.ps1/i;
for (const row of parity.rows || []) {
  const where = row.id || '<row without id>';
  if (!row.id) errors.push('a row has no id');
  else if (ids.has(row.id)) errors.push(`${where}: duplicate id`);
  else ids.add(row.id);
  if (!areas.has(row.area)) errors.push(`${where}: unknown area ${row.area}`);
  if (!row.feature) errors.push(`${where}: no feature`);
  if (!row.milestone) errors.push(`${where}: no milestone`);
  if (!Array.isArray(row.upstream)) errors.push(`${where}: upstream must be an array`);
  if (!statuses.has(row.status)) errors.push(`${where}: unknown status ${row.status}`);
  if (!row.notes) errors.push(`${where}: no notes; every row names its evidence or its open gap`);
  if (row.status === 'done' && row.notes && !evidence.test(row.notes)) {
    errors.push(`${where}: done row has no test, trace or artifact reference in its notes`);
  }
  if (row.status === 'removed-upstream' && row.notes && !/removed|changelog|release/i.test(row.notes)) {
    errors.push(`${where}: removed-upstream row does not cite the release that removed it`);
  }
  counts[row.status] = (counts[row.status] || 0) + 1;
  if (!['done', 'removed-upstream', 'deferred'].includes(row.status)) open.push(row.id);
}

const summary = Object.entries(counts).map(([k, v]) => `${v} ${k}`).join(', ');
console.log(`parity: ${(parity.rows || []).length} rows (${summary})`);
if (open.length) console.log(`open for Ryan or work: ${open.length} (${open.join(', ')})`);
if (complete && open.length) errors.push(`--complete: ${open.length} rows are not done, removed-upstream or deferred`);

if (errors.length) {
  for (const error of errors) console.error(`parity: ${error}`);
  process.exit(1);
}
console.log(complete ? 'parity: complete' : 'parity: ledger is structurally valid');
