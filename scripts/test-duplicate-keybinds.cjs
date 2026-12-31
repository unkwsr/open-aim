const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const vm = require('node:vm');

const conflictsMod = require('../app/keybind-conflicts.js');
const dcPaths = [
  path.join(__dirname, '../app/site/next/js/Dc2Dm9E6.js'),
  path.join(__dirname, '../app/site/_assets/r20261021-1/next/js/Dc2Dm9E6.js'),
];

function extractDcKeybindHelpers(source) {
  // Verify the patched functions exist and extract the self-contained helpers for unit testing.
  assert.match(source, /\/\* duplicate-keybinds-v1 \*\//);
  const meStart = source.indexOf("const me={'moveForward'");
  const faEnd = source.indexOf(',ml=[', meStart);
  const helperStart = source.indexOf("_s=cw=>'Mouse'+cw");
  const helperEnd = source.indexOf(",As={'Mouse0'", helperStart);
  assert.ok(meStart !== -1 && faEnd !== -1 && helperStart !== -1 && helperEnd !== -1);
  const snippet = `
    ${source.slice(meStart, faEnd)};
    const ${source.slice(helperStart, helperEnd)};
    const Mt = (c) => c;
    const It = [];
    module.exports = { me, ha, _t, __aimAgentShare };
  `;
  const mod = { exports: {} };
  vm.runInNewContext(snippet, { module: mod, globalThis: {} });
  return mod.exports;
}

test('both Dc2Dm9E6.js copies stay identical and allow duplicate cross-action bindings', () => {
  const [a, b] = dcPaths.map((p) => fs.readFileSync(p));
  const haHash = (buf) => crypto.createHash('sha256').update(buf).digest('hex');
  assert.equal(haHash(a), haHash(b), 'next/ and _assets/ copies of Dc2Dm9E6.js must match');

  const { me, ha, _t } = extractDcKeybindHelpers(a.toString('utf8'));

  const norm = (v) => JSON.parse(JSON.stringify(v));

  // Binding Space to Walk (secondary) keeps Space on Jump as well.
  const first = ha(me, 'walk', 1, 'Space');
  assert.deepEqual(norm(first.map.jump), ['Space', null]);
  assert.deepEqual(norm(first.map.walk), ['ShiftLeft', 'Space']);
  assert.deepEqual(norm(first.cleared.map((c) => c.action)), ['jump', 'glide']);

  // Binding Space to the other slot of the same action deduplicates within that action only.
  const sameAction = ha(first.map, 'walk', 0, 'Space');
  assert.deepEqual(norm(sameAction.map.walk), ['Space', null]);
  assert.deepEqual(norm(sameAction.map.jump), ['Space', null]);

  // Loading saved duplicate binds preserves both across reload.
  const loaded = _t({ jump: ['Space', null], walk: ['ShiftLeft', 'Space'] });
  assert.deepEqual(norm(loaded.jump), ['Space', null]);
  assert.deepEqual(norm(loaded.walk), ['ShiftLeft', 'Space']);

  // Duplicate inside the same action still deduplicates slot 1.
  const selfDup = _t({ jump: ['Space', 'Space'] });
  assert.deepEqual(norm(selfDup.jump), ['Space', null]);

  // Intentional share (glide + jump) does not report in cleared/shared list.
  const glideShare = ha(me, 'glide', 0, 'Space');
  assert.equal(glideShare.cleared.length, 0);

  // Cross-agent share (jett updraft vs chamber headhunter) does not report as conflict.
  const agentShare = ha(me, 'headhunter', 0, 'KeyQ');
  assert.equal(agentShare.cleared.length, 0);
});

test('findConflicts ignores defaults, glide+jump, and cross-agent shares, and flags Space on Jump+Walk', () => {
  const { me } = extractDcKeybindHelpers(fs.readFileSync(dcPaths[0], 'utf8'));

  const def = conflictsMod.findConflicts(me);
  assert.equal(def.totalKeys, 0);
  assert.equal(def.totalRows, 0);

  const dup = conflictsMod.findConflicts({
    ...me,
    jump: ['Space', null],
    walk: ['ShiftLeft', 'Space'],
  });
  assert.equal(dup.totalKeys, 1);
  // Jump, Walk, and Glide (which shares Space with Jump by default) all share Space now.
  assert.equal(dup.totalRows, 3);
  assert.deepEqual(dup.byKey.Space.actions.sort(), ['glide', 'jump', 'walk']);
  assert.ok(dup.bySlot['jump:0']);
  assert.ok(dup.bySlot['walk:1']);
  assert.ok(dup.bySlot['glide:0']);
  assert.equal(dup.bySlot['walk:0'], undefined);
  assert.equal(dup.byAction.jump[0].labels.join(', '), 'Walk (quiet)');
  assert.equal(dup.byAction.walk[0].labels.sort().join(', '), 'Drift / Glide (hold), Jump');

  // Agent ability conflicting with a global movement key flags the agent tab too (both updraft and glide are Jett actions).
  const agentConflict = conflictsMod.findConflicts({
    ...me,
    updraft: ['Space', null],
  });
  assert.equal(agentConflict.byGroup.jett, 2);
  assert.equal(agentConflict.byGroup.chamber, undefined);
});

test('syncDom renders global Controls tab badge, banner, row warnings, slot highlights, and clears them', () => {
  function makeEl(tag, attrs = {}) {
    const classSet = new Set((attrs.className || '').split(/\s+/).filter(Boolean));
    const el = {
      tagName: tag.toUpperCase(),
      dataset: { ...(attrs.dataset || {}) },
      attributes: { ...(attrs.attributes || {}) },
      children: [],
      parentElement: null,
      textContent: attrs.textContent || '',
      title: '',
      get innerHTML() { return ''; },
      set innerHTML(v) { if (v === '') this.children = []; },
      classList: {
        add: (...cs) => cs.forEach((c) => classSet.add(c)),
        remove: (...cs) => cs.forEach((c) => classSet.delete(c)),
        toggle: (c, on) => (on ? classSet.add(c) : classSet.delete(c)),
        contains: (c) => classSet.has(c),
      },
      getAttribute(k) { return k in this.attributes ? this.attributes[k] : null; },
      setAttribute(k, v) { this.attributes[k] = String(v); },
      removeAttribute(k) { delete this.attributes[k]; },
      append(...nodes) {
        for (const n of nodes) {
          n.parentElement = this;
          this.children.push(n);
        }
      },
      after(node) {
        const p = this.parentElement;
        if (!p) return;
        const i = p.children.indexOf(this);
        node.parentElement = p;
        p.children.splice(i + 1, 0, node);
      },
      remove() {
        const p = this.parentElement;
        if (!p) return;
        const i = p.children.indexOf(this);
        if (i !== -1) p.children.splice(i, 1);
        this.parentElement = null;
      },
      querySelector(sel) { return this.querySelectorAll(sel)[0] || null; },
      querySelectorAll(sel) {
        const out = [];
        const match = (n) => {
          if (sel === '[data-tab="controls"]') return n.dataset.tab === 'controls';
          if (sel === '[data-role="kb-conflict-tab-badge"]') return n.dataset.role === 'kb-conflict-tab-badge';
          if (sel === '.kb-head') return n.classList.contains('kb-head');
          if (sel === '[data-role="kb-conflict-summary"]') return n.dataset.role === 'kb-conflict-summary';
          if (sel === '[data-action-row]') return 'actionRow' in n.dataset;
          if (sel === '.hall-field-text') return n.classList.contains('hall-field-text');
          if (sel === '[data-role="kb-conflict"]') return n.dataset.role === 'kb-conflict';
          if (sel === '[data-slot]') return 'slot' in n.dataset;
          if (sel === '.kb-agent-tabs .kb-at[data-agent]') return n.classList.contains('kb-at') && 'agent' in n.dataset;
          if (sel === '[data-role="kb-agent-conflict"]') return n.dataset.role === 'kb-agent-conflict';
          return false;
        };
        const walk = (node) => {
          for (const c of node.children) {
            if (match(c)) out.push(c);
            walk(c);
          }
        };
        walk(this);
        return out;
      },
    };
    return el;
  }

  const root = makeEl('div');
  const controlsTab = makeEl('button', { dataset: { tab: 'controls' }, attributes: { role: 'tab' } });
  const host = makeEl('div');
  const kbHead = makeEl('div', { className: 'kb-head' });
  const jumpRow = makeEl('div', { dataset: { actionRow: 'jump' } });
  const jumpText = makeEl('span', { className: 'hall-field-text' });
  const jumpCap0 = makeEl('button', { dataset: { slot: 'jump:0' } });
  jumpRow.append(jumpText, jumpCap0);

  const walkRow = makeEl('div', { dataset: { actionRow: 'walk' } });
  const walkText = makeEl('span', { className: 'hall-field-text' });
  const walkCap0 = makeEl('button', { dataset: { slot: 'walk:0' } });
  const walkCap1 = makeEl('button', { dataset: { slot: 'walk:1' } });
  walkRow.append(walkText, walkCap0, walkCap1);

  const agentTab = makeEl('button', { className: 'kb-at', dataset: { agent: 'jett' } });
  host.append(kbHead, jumpRow, walkRow, agentTab);
  root.append(controlsTab, host);

  const store = new Map([
    ['al-keybinds-v1', JSON.stringify({ jump: ['Space', null], walk: ['ShiftLeft', 'Space'] })],
  ]);
  const win = {
    document: {
      createElement: (tag) => makeEl(tag),
      querySelectorAll: (sel) => root.querySelectorAll(sel),
    },
    localStorage: { getItem: (k) => store.get(k) ?? null },
  };

  const result = conflictsMod.syncDom(win);
  assert.equal(result.totalKeys, 1);

  // Global Controls tab badge is present.
  assert.equal(controlsTab.classList.contains('has-kb-conflict'), true);
  assert.ok(controlsTab.querySelector('[data-role="kb-conflict-tab-badge"]'));

  // Controls summary banner is inserted after .kb-head.
  const banner = host.querySelector('[data-role="kb-conflict-summary"]');
  assert.ok(banner);

  // Both Jump and Walk rows show conflict warnings, and only the conflicting slot buttons highlight.
  assert.equal(jumpRow.classList.contains('has-conflict'), true);
  assert.equal(walkRow.classList.contains('has-conflict'), true);
  assert.match(jumpRow.querySelector('[data-role="kb-conflict"]').textContent, /Walk/);
  assert.match(walkRow.querySelector('[data-role="kb-conflict"]').textContent, /Jump/);
  assert.equal(jumpCap0.classList.contains('is-conflict'), true);
  assert.equal(walkCap0.classList.contains('is-conflict'), false);
  assert.equal(walkCap1.classList.contains('is-conflict'), true);
  assert.equal(agentTab.classList.contains('has-conflict'), false);

  // Resolving the duplicate clears every warning cleanly.
  store.set('al-keybinds-v1', JSON.stringify({ jump: ['Space', null], walk: ['ShiftLeft', null] }));
  const cleared = conflictsMod.syncDom(win);
  assert.equal(cleared.totalKeys, 0);
  assert.equal(controlsTab.classList.contains('has-kb-conflict'), false);
  assert.equal(controlsTab.querySelector('[data-role="kb-conflict-tab-badge"]'), null);
  assert.equal(host.querySelector('[data-role="kb-conflict-summary"]'), null);
  assert.equal(jumpRow.classList.contains('has-conflict'), false);
  assert.equal(walkRow.classList.contains('has-conflict'), false);
  assert.equal(jumpCap0.classList.contains('is-conflict'), false);
  assert.equal(walkCap1.classList.contains('is-conflict'), false);
});

test('valorant-import-ui.js preserves duplicate keys from VALORANT instead of clearing other actions', () => {
  const src = fs.readFileSync(path.join(__dirname, '../app/valorant-import-ui.js'), 'utf8');
  assert.doesNotMatch(src, /bindings\[other\]\s*=\s*pair\.map/);
  assert.match(src, /duplicate-keybinds-v1/);
});

test('Web runtime input fires both jump and walk when Space is bound to both', () => {
  const ok = fs.readFileSync(path.join(__dirname, '../app/site/next/js/OkAdunfX.js'), 'utf8');
  assert.match(ok, /Ct\(s,"jump",\$\)&&\(E=!0\)/);
  assert.match(ok, /yt=re\("walk"\)!==t/);
  assert.match(ok, /re=\$\=>\{const\[de,Ve\]=s\[\$\];return de!==null&&o\.has\(de\)\|\|Ve!==null&&o\.has\(Ve\)\}/);
});
