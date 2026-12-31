const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const source = fs.readFileSync(path.join(__dirname, '../app/scope-zoom-setting.js'), 'utf8');

function makeElement(tag, initial = {}) {
  const el = {
    tagName: tag.toUpperCase(),
    className: initial.className || '',
    dataset: { ...(initial.dataset || {}) },
    attributes: [...(initial.attributes || [])],
    children: [],
    parentElement: null,
    textContent: initial.textContent || '',
    hidden: false,
    role: '',
    type: '',
    onclick: null,
    _attrs: new Map(),
    classList: {
      _set: new Set((initial.className || '').split(/\s+/).filter(Boolean)),
      toggle(name, force) {
        if (force === undefined) {
          if (this._set.has(name)) { this._set.delete(name); return false; }
          this._set.add(name); return true;
        }
        if (force) this._set.add(name); else this._set.delete(name);
        return !!force;
      },
      contains(name) { return this._set.has(name); },
    },
    setAttribute(name, value) {
      this._attrs.set(name, String(value));
      if (!this.attributes.some((a) => a.name === name)) this.attributes.push({ name, value: String(value) });
    },
    getAttribute(name) { return this._attrs.get(name) ?? null; },
    append(...nodes) {
      for (const n of nodes) {
        n.parentElement = this;
        this.children.push(n);
      }
    },
    after(node) {
      const parent = this.parentElement;
      const idx = parent.children.indexOf(this);
      node.parentElement = parent;
      parent.children.splice(idx + 1, 0, node);
    },
    get nextElementSibling() {
      if (!this.parentElement) return null;
      const idx = this.parentElement.children.indexOf(this);
      return this.parentElement.children[idx + 1] || null;
    },
    get lastElementChild() { return this.children[this.children.length - 1] || null; },
    matches(sel) {
      if (sel.startsWith('.')) return this.classList.contains(sel.slice(1)) || this.className.split(/\s+/).includes(sel.slice(1));
      return false;
    },
    set innerHTML(html) {
      this.children = [];
      const bMatch = /<b>([^<]*)<\/b>/.exec(html);
      const smallMatch = /<small>([^<]*)<\/small>/.exec(html);
      const span = makeElement('span', { className: 'hall-field-text' });
      if (bMatch) span.append(makeElement('b', { textContent: bMatch[1] }));
      if (smallMatch) span.append(makeElement('small', { textContent: smallMatch[1] }));
      const opts = makeElement('div', { className: 'hall-choice-options' });
      this.append(span, opts);
    },
    querySelectorAll(sel) {
      const out = [];
      const walk = (node) => {
        for (const c of node.children) {
          if (sel === '*') out.push(c);
          else if (sel === 'button' && c.tagName === 'BUTTON') out.push(c);
          walk(c);
        }
      };
      walk(this);
      return out;
    },
    querySelector(sel) {
      if (sel === 'small' || sel === '.hall-field-text > small, small') return this.children[0]?.children.find((c) => c.tagName === 'SMALL') || null;
      if (sel === '.hall-field-text > b, .hall-field-head > b, b') return this.children[0]?.children.find((c) => c.tagName === 'B') || null;
      if (sel === '.is-active, [aria-checked=true]') {
        return this.querySelectorAll('button').find((b) => b.classList.contains('is-active') || b.getAttribute('aria-checked') === 'true') || null;
      }
      return null;
    },
  };
  return el;
}

function createHarness(initialAdsMode = 'toggle', initialStorage = {}) {
  const store = new Map(Object.entries(initialStorage));
  const workerEvents = [];
  const parent = makeElement('div');
  const anchor = makeElement('div', {
    className: 'hall-field hall-choice',
    dataset: { setting: 'adsMode' },
    attributes: [{ name: 'data-v-test', value: '' }],
  });
  const textSpan = makeElement('span', { className: 'hall-field-text' });
  const titleEl = makeElement('b', { textContent: 'Scope mode' });
  const hintEl = makeElement('small', { textContent: 'Old hint' });
  textSpan.append(titleEl, hintEl);
  const options = makeElement('div', { className: 'hall-choice-options' });
  const btnToggle = makeElement('button', { textContent: 'Toggle scope' });
  const btnHold = makeElement('button', { textContent: 'Hold to scope' });
  const setAnchorMode = (mode) => {
    btnToggle.classList.toggle('is-active', mode === 'toggle');
    btnToggle.setAttribute('aria-checked', String(mode === 'toggle'));
    btnHold.classList.toggle('is-active', mode === 'hold');
    btnHold.setAttribute('aria-checked', String(mode === 'hold'));
  };
  setAnchorMode(initialAdsMode);
  options.append(btnToggle, btnHold);
  anchor.append(textSpan, options);
  parent.append(anchor);

  const document = {
    querySelectorAll(sel) {
      if (sel === '[data-setting="adsMode"]') return [anchor];
      return [];
    },
    createElement(tag) { return makeElement(tag); },
    addEventListener() {},
  };
  const localStorage = {
    getItem(k) { return store.has(k) ? store.get(k) : null; },
    setItem(k, v) { store.set(k, String(v)); },
  };
  const window = {
    __aimWorkerStorageEvent(key) { workerEvents.push(key); },
  };
  vm.runInNewContext(source, {
    window,
    document,
    localStorage,
    requestAnimationFrame: (fn) => fn(),
    setTimeout: (fn) => fn(),
  });
  return { parent, anchor, titleEl, hintEl, btnToggle, btnHold, setAnchorMode, store, workerEvents };
}

test('Splits Scope mode into Aim down sights and Sniper rifle aim with independent persistence', () => {
  const h = createHarness('hold');
  assert.equal(h.titleEl.textContent, 'Aim down sights');
  assert.equal(h.btnToggle.textContent, 'Toggle');
  assert.equal(h.btnHold.textContent, 'Hold');

  const sniperRow = h.anchor.nextElementSibling;
  assert.ok(sniperRow && sniperRow.dataset.setting === 'sniperAdsMode');
  assert.equal(sniperRow.querySelector('.hall-field-text > b, .hall-field-head > b, b').textContent, 'Sniper rifle aim');

  // Defaults to matching adsMode ("hold") when aim-sniper-ads-mode-v1 is unset.
  const [sniperToggleBtn, sniperHoldBtn] = sniperRow.querySelectorAll('button');
  assert.equal(sniperHoldBtn.classList.contains('is-active'), true);
  assert.equal(sniperToggleBtn.classList.contains('is-active'), false);

  // 2x zoom row sits after Sniper rifle aim and is hidden while Sniper rifle aim is Hold.
  const zoom2Row = sniperRow.nextElementSibling;
  assert.ok(zoom2Row && zoom2Row.dataset.setting === 'scopeZoom2');
  assert.equal(zoom2Row.hidden, true);

  // Switching Sniper rifle aim to Toggle persists aim-sniper-ads-mode-v1 and reveals 2x zoom,
  // while keeping Aim down sights on Hold.
  sniperToggleBtn.onclick();
  assert.equal(h.store.get('aim-sniper-ads-mode-v1'), 'toggle');
  assert.deepEqual(h.workerEvents, ['aim-sniper-ads-mode-v1']);
  assert.equal(sniperToggleBtn.classList.contains('is-active'), true);
  assert.equal(h.btnHold.classList.contains('is-active'), true);
  assert.equal(zoom2Row.hidden, false);
});

test('Honors pre-existing aim-sniper-ads-mode-v1 independently of rifle adsMode', () => {
  const h = createHarness('toggle', { 'aim-sniper-ads-mode-v1': 'hold' });
  const sniperRow = h.anchor.nextElementSibling;
  const [sniperToggleBtn, sniperHoldBtn] = sniperRow.querySelectorAll('button');
  const zoom2Row = sniperRow.nextElementSibling;

  assert.equal(h.btnToggle.classList.contains('is-active'), true);
  assert.equal(sniperHoldBtn.classList.contains('is-active'), true);
  assert.equal(sniperToggleBtn.classList.contains('is-active'), false);
  assert.equal(zoom2Row.hidden, true);
});
