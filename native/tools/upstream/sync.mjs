#!/usr/bin/env node
// Upstream sync report: what changed in unkwsr/open-aim since our lock, and what to do about it.
//
//   node tools/upstream/sync.mjs [--fetch] [--remote origin] [--from <ref>] [--to <ref>] [--upstream <dir>]
//   node tools/upstream/sync.mjs --accept --to <ref>     (after the port is done and checks pass)
//
// The report goes to docs/sync/<date>-<from>-<to>.md plus a .json twin. It never edits the
// clone's working tree and never edits AimVal source. The sync agent follows docs/UPSTREAM_SYNC.md.
import { join } from 'node:path';
import { REPO_ROOT, LOCK_PATH, loadLock, upstreamDir, parseArgs, git, showFile, writeJson, writeText, today, ensureClone } from './lib.mjs';
import { classify } from './rules.mjs';

const args = parseArgs(process.argv.slice(2));
const lock = loadLock();
const dir = upstreamDir(args);
ensureClone(dir, lock);
// Use the remote whose URL is the upstream in the lock, never a fork that happens to be origin.
const norm = (u) => u.trim().toLowerCase().replace(/\.git$/, '').replace(/\/$/, '');
function findRemote() {
  if (args.remote) return args.remote;
  for (const name of git(dir, 'remote').split('\n').filter(Boolean)) {
    if (norm(git(dir, 'remote', 'get-url', name)) === norm(lock.repo)) return name;
  }
  git(dir, 'remote', 'add', 'aimval-upstream', lock.repo);
  return 'aimval-upstream';
}
const remote = findRemote();
if (args.fetch) git(dir, 'fetch', remote, lock.branch, '--tags');

const from = git(dir, 'rev-parse', args.from || lock.commit).trim();
const to = git(dir, 'rev-parse', args.to || `${remote}/${lock.branch}`).trim();

const isAncestor = (a, b) => { try { git(dir, 'merge-base', '--is-ancestor', a, b); return true; } catch { return false; } };
const topVersion = (ref) => (showFile(dir, ref, 'CHANGELOG.md') || '').match(/^## \[([^\]]+)\]/m)?.[1] || null;

// The lock only ever moves forward, including through --accept. A typo or a stale clone
// must not move it to an older commit or to an unrelated branch.
if (from !== to && !isAncestor(from, to)) {
  const older = isAncestor(to, from);
  console.error(older
    ? `${to.slice(0, 10)} is older than ${from.slice(0, 10)}. The lock only moves forward.`
    : `${to.slice(0, 10)} is not a descendant of ${from.slice(0, 10)}. Remote ${remote} may be stale; run with --fetch.`);
  process.exit(1);
}

if (args.accept && !isAncestor(lock.commit, to)) {
  console.error(`Refusing to move the lock to ${to.slice(0, 10)}: it does not descend from the locked ${lock.commit.slice(0, 10)}.`);
  process.exit(1);
}

if (args.accept) {
  if (from === to) {
    console.log(`Already pinned at ${to.slice(0, 10)}.`);
    process.exit(0);
  }
  const version = topVersion(to);
  if (!version) {
    console.error(`No CHANGELOG version at ${to.slice(0, 10)}; refusing to move the lock without one.`);
    process.exit(1);
  }
  writeJson(LOCK_PATH, { ...lock, commit: to, version, syncedOn: today() });
  console.log(`upstream.lock.json now pins ${to.slice(0, 10)} (${version}). Commit it with the port.`);
  process.exit(0);
}

if (from === to) {
  console.log(`Up to date at ${to.slice(0, 10)}.`);
  process.exit(0);
}

// Commits and changed files
const commits = git(dir, 'log', '--format=%h%x09%ad%x09%s', '--date=short', `${from}..${to}`)
  .split('\n').filter(Boolean).map((l) => { const [h, d, s] = l.split('\t'); return { hash: h, date: d, subject: s }; });

const changes = git(dir, 'diff', '--name-status', '-M', from, to)
  .split('\n').filter(Boolean).map((l) => {
    const parts = l.split('\t');
    const status = parts[0][0];
    const path = parts[parts.length - 1];
    const oldPath = parts.length > 2 ? parts[1] : null;
    return { status, path, oldPath, ...classify(path) };
  });

const numstat = new Map();
for (const l of git(dir, 'diff', '--numstat', '-M', from, to).split('\n').filter(Boolean)) {
  const [a, d, ...p] = l.split('\t');
  numstat.set(p.join('\t').replace(/^.*=> /, '').replace(/[{}]/g, ''), { added: a, deleted: d });
}

// New changelog sections are the best human summary of logic changes
function changelogSections(text) {
  const out = new Map();
  if (!text) return out;
  const parts = text.split(/^## /m).slice(1);
  for (const p of parts) {
    const v = p.match(/^\[([^\]]+)\]/)?.[1];
    if (v) out.set(v, '## ' + p.trim());
  }
  return out;
}
const oldCl = changelogSections(showFile(dir, from, 'CHANGELOG.md'));
const newCl = changelogSections(showFile(dir, to, 'CHANGELOG.md'));
const newVersions = [...newCl.keys()].filter((v) => !oldCl.has(v));

// Drill changes, with a schema check the importer also enforces
const KNOWN_SCHEMA = new Set([2]);
const drillChanges = [];
for (const c of changes.filter((x) => x.bucket === 'drill' && x.path.endsWith('.json') && x.status !== 'D')) {
  const raw = showFile(dir, to, c.path);
  try {
    const s = JSON.parse(raw);
    const doc = typeof s.scene?.doc === 'string' ? JSON.parse(s.scene.doc) : s.scene?.doc;
    const problems = [];
    if (!s.item?.name) problems.push('no item.name');
    if (!/^[0-9a-f]{16}$/.test(s.item?.shareCode || '')) problems.push('bad shareCode');
    if (s.item?.sceneKey !== `set-${s.item?.shareCode}`) problems.push('sceneKey mismatch');
    if (!doc) problems.push('no scene.doc');
    else if (!KNOWN_SCHEMA.has(doc.schemaVersion)) problems.push(`unknown schemaVersion ${doc.schemaVersion}: port the format change first`);
    const knownBehaviors = new Set(['respawn', 'shooter', 'cross', 'strafe', 'replay', 'jump', 'path']);
    const unknown = [...new Set((doc?.actors || []).flatMap((a) => (a.behaviors || []).map((b) => b.type || b.kind)))].filter((b) => b && !knownBehaviors.has(b));
    if (unknown.length) problems.push(`new bot behaviors: ${unknown.join(', ')} (port them, see parity area bots)`);
    drillChanges.push({ status: c.status, path: c.path, name: s.item?.name, mapId: s.item?.mapId ?? null, problems });
  } catch (e) {
    drillChanges.push({ status: c.status, path: c.path, problems: [`invalid JSON: ${e.message}`] });
  }
}

// Maps that are new or changed
const mapIdsTouched = new Set(changes.filter((c) => c.bucket === 'map').map((c) => c.path.split('/').pop().split('.')[0]));
const oldMapIds = new Set(git(dir, 'ls-tree', '--name-only', from, 'app/site/aim-maps/').split('\n').filter(Boolean).map((p) => p.split('/').pop().split('.')[0]));
const maps = [...mapIdsTouched].sort().map((id) => ({ id, isNew: !oldMapIds.has(id) }));

// Minified bundles change file names when content changes. Pair removed and added bundles by
// shared string literals so the agent knows which old chunk each new chunk replaces.
function literals(src) {
  const set = new Set();
  if (!src) return set;
  for (const m of src.matchAll(/"([^"\\\n]{6,80})"|'([^'\\\n]{6,80})'/g)) set.add(m[1] ?? m[2]);
  return set;
}
const isBundle = (c) => c.bucket === 'game-bundle' && c.path.endsWith('.js');
const addedBundles = changes.filter((c) => isBundle(c) && c.status === 'A');
const removedBundles = changes.filter((c) => isBundle(c) && c.status === 'D');
const modifiedBundles = changes.filter((c) => isBundle(c) && (c.status === 'M' || c.status === 'R'));
const removedLits = removedBundles.map((c) => ({ path: c.path, lits: literals(showFile(dir, from, c.path)) }));
const bundlePairs = [];
for (const a of addedBundles) {
  const lits = literals(showFile(dir, to, a.path));
  let best = null;
  for (const r of removedLits) {
    let inter = 0;
    for (const l of lits) if (r.lits.has(l)) inter++;
    const jac = inter / Math.max(1, lits.size + r.lits.size - inter);
    if (!best || jac > best.jac) best = { r, jac };
  }
  const pair = { added: a.path, replaces: best && best.jac > 0.3 ? best.r.path : null, similarity: best ? Number(best.jac.toFixed(3)) : 0 };
  if (pair.replaces) {
    const r = best.r;
    pair.newStrings = [...lits].filter((l) => !r.lits.has(l)).slice(0, 60);
    pair.goneStrings = [...r.lits].filter((l) => !lits.has(l)).slice(0, 60);
  }
  bundlePairs.push(pair);
}
for (const m of modifiedBundles) {
  const before = literals(showFile(dir, from, m.oldPath || m.path));
  const after = literals(showFile(dir, to, m.path));
  bundlePairs.push({ added: m.path, replaces: m.oldPath || m.path, similarity: null,
    newStrings: [...after].filter((l) => !before.has(l)).slice(0, 60),
    goneStrings: [...before].filter((l) => !after.has(l)).slice(0, 60) });
}

// Group the rest by action and area
const byAction = {};
for (const c of changes) {
  (byAction[c.action] ||= {});
  (byAction[c.action][c.area] ||= []).push(c);
}

const report = {
  upstream: lock.repo, from, to, generated: new Date().toISOString(),
  versions: newVersions, commits, counts: Object.fromEntries(Object.entries(byAction).map(([k, v]) => [k, Object.values(v).flat().length])),
  statusCounts: Object.fromEntries(['A', 'M', 'D', 'R', 'C'].map((s) => [s, changes.filter((c) => c.status === s).length])),
  drills: drillChanges, maps, bundlePairs,
  changes: changes.map((c) => ({ ...c, ...(numstat.get(c.path) || {}) })),
};
const fromVersion = from === lock.commit ? lock.version : topVersion(from);
const toVersion = topVersion(to);
const name = `${today()}-${fromVersion || from.slice(0, 7)}-${toVersion || to.slice(0, 7)}`;
writeJson(join(REPO_ROOT, 'docs', 'sync', `${name}.json`), report);

const esc = (s) => String(s ?? '').replace(/\|/g, '/');
let md = `# Upstream sync ${from.slice(0, 7)} to ${to.slice(0, 7)}\n\n`;
md += `Generated by \`node tools/upstream/sync.mjs\`. Follow docs/UPSTREAM_SYNC.md. Versions: ${newVersions.join(', ') || 'none new'}. `;
md += `${commits.length} commits, ${changes.length} files (${Object.entries(report.counts).map(([k, v]) => `${v} ${k}`).join(', ')}; ${Object.entries(report.statusCounts).filter(([, v]) => v).map(([k, v]) => `${v} ${k}`).join(', ')}).\n\n`;
md += `## Tasks\n\n`;
const drillProblems = drillChanges.filter((d) => d.problems.length);
md += `- [ ] Import content: run the importer for ${drillChanges.length} drill files${maps.length ? ` and maps ${maps.map((m) => m.id + (m.isNew ? ' (new)' : '')).join(', ')}` : ''}, then its checks.\n`;
for (const d of drillProblems) md += `- [ ] Drill ${esc(d.path)}: ${d.problems.join('; ')}\n`;
for (const m of maps.filter((x) => x.isNew)) md += `- [ ] New map ${m.id}: add its display name to data/maps.json (the report names it) and run the map smoke test.\n`;
for (const [area, list] of Object.entries(byAction.port || {})) {
  md += `- [ ] Port area **${area}**: ${list.length} files. Read the changelog entries below first, then the diffs. Update parity.json rows for ${area}.\n`;
}
const unclassified = changes.filter((c) => c.bucket === 'unclassified');
if (unclassified.length) {
  md += `- [ ] Classify ${unclassified.length} unclassified paths in tools/upstream/rules.mjs before accepting the sync.\n`;
}
const weakPairs = bundlePairs.filter((p) => !p.replaces || (p.similarity != null && p.similarity <= 0.3));
if (weakPairs.length) {
  md += `- [ ] Read ${weakPairs.length} unpaired or weak bundle changes by hand; a low similarity does not mean the old chunk is unrelated.\n`;
}
if (changes.some((c) => c.status === 'D')) {
  md += `- [ ] Review the removed upstream paths below and mark the owning parity rows removed-upstream.\n`;
}
md += `- [ ] Run golden traces and the parity checks, then \`node tools/upstream/sync.mjs --accept --to ${to.slice(0, 10)}\`.\n\n`;
if (newVersions.length) {
  md += `## Changelog\n\n`;
  for (const v of newVersions) md += newCl.get(v).replace(/^## /, '### ') + '\n\n';
}
md += `## Commits\n\n`;
for (const c of commits) md += `- ${c.hash} ${c.date} ${esc(c.subject)}\n`;
md += `\n## Drills\n\n| Status | File | Name | Map | Problems |\n|---|---|---|---|---|\n`;
for (const d of drillChanges) md += `| ${d.status} | ${esc(d.path)} | ${esc(d.name)} | ${esc(d.mapId)} | ${esc(d.problems.join('; '))} |\n`;
if (changes.some((c) => c.status === 'D')) {
  md += `\n## Removed upstream\n\nMark the owning parity row \`removed-upstream\` and keep AimVal's copy unless Ryan says otherwise.\n\n| File | Bucket | Area |\n|---|---|---|\n`;
  for (const c of changes.filter((x) => x.status === 'D')) md += `| ${esc(c.path)} | ${c.bucket} | ${c.area} |\n`;
}
if (unclassified.length) {
  md += `\n## Unclassified paths\n\n| File | Status |\n|---|---|\n`;
  for (const c of unclassified) md += `| ${esc(c.path)} | ${c.status} |\n`;
}
if (weakPairs.length) {
  md += `\n## Weak bundle pairs\n\nBeautify both sides and read them by hand before pairing.\n\n`;
  for (const p of weakPairs) md += `- ${esc(p.added)} replaces ${esc(p.replaces) || 'no match'}${p.similarity != null ? ` at similarity ${p.similarity}` : ''}\n`;
}
if (bundlePairs.length) {
  md += `\n## Minified bundle changes\n\nBeautify both sides before reading: \`npx --yes prettier@3.3.3 --parser babel <file>\`. String changes hint at what moved.\n\n`;
  for (const p of bundlePairs) {
    md += `### ${esc(p.added)}\n\nReplaces: ${esc(p.replaces) || 'no match (new chunk)'}${p.similarity != null ? `, similarity ${p.similarity}` : ''}\n\n`;
    if (p.newStrings?.length) md += `New strings: ${p.newStrings.map((s) => '`' + s.replace(/`/g, "'") + '`').join(', ')}\n\n`;
    if (p.goneStrings?.length) md += `Removed strings: ${p.goneStrings.map((s) => '`' + s.replace(/`/g, "'") + '`').join(', ')}\n\n`;
  }
}
md += `\n## Files\n\n`;
for (const action of ['port', 'import', 'review', 'ignore']) {
  if (!byAction[action]) continue;
  md += `### ${action}\n\n| Status | File | Bucket | Area | +/- |\n|---|---|---|---|---|\n`;
  for (const list of Object.values(byAction[action])) {
    for (const c of list) {
      const n = numstat.get(c.path);
      md += `| ${c.status} | ${esc(c.path)} | ${c.bucket} | ${c.area} | ${n ? `${n.added}/${n.deleted}` : ''} |\n`;
    }
  }
  md += '\n';
}
writeText(join(REPO_ROOT, 'docs', 'sync', `${name}.md`), md);
console.log(`docs/sync/${name}.md: ${commits.length} commits, ${changes.length} files, ${drillChanges.length} drills (${drillProblems.length} with problems), ${maps.length} maps, ${bundlePairs.length} bundle changes`);
