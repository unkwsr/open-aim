// Exercise the picker entrypoint without starting Electron or the game.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const source = fs.readFileSync(path.join(__dirname, '../app/agent-picker.js'), 'utf8');

function mount(native) {
  const values = new Map([['aim-3d-engine-v1', native ? 'native' : 'web'], ['aim-agent', 'jett']]);
  const handlers = {};
  const mk = (tag) => {
    const n = { tag, children: [], style: { setProperty() {} }, dataset: {}, attrs: {}, events: {}, className: '' };
    Object.defineProperty(n, 'textContent', {
      get() { return this.text; },
      set(v) { this.text = v; this.children = []; },
    });
    n.classList = { toggle(cls, on) {
      const current = new Set(n.className.split(/\s+/).filter(Boolean));
      if (on) current.add(cls); else current.delete(cls);
      n.className = [...current].join(' ');
    }};
    n.append = (...children) => n.children.push(...children);
    n.classList.add = cls => n.classList.toggle(cls, true); n.classList.remove = cls => n.classList.toggle(cls, false);
    n.appendChild = child => n.children.push(child);
    n.querySelector = s => [...walk(n)].find(c => s.startsWith('.') && hasClass(c, s.slice(1))) || null;
    n.getAttribute = key => n.attrs[key] ?? null;
    n.setAttribute = (key, value) => { n.attrs[key] = value; };
    n.addEventListener = (name, fn) => { n.events[name] = fn; };
    return n;
  };
  const walk = function* (node) {
    yield node;
    for (const child of node.children || []) yield* walk(child);
  };
  const hasClass = (node, cls) => (node.className || '').split(/\s+/).includes(cls);
  const body = mk('body');
  const document = {
    body, head: mk('head'), activeElement: null,
    createElement: mk,
    createTextNode(text) { return { text, children: [] }; },
    querySelector(s) { return [...walk(body)].find(node => s.startsWith('.') && hasClass(node, s.slice(1))) || null; },
    querySelectorAll() { return []; }, addEventListener() {},
  };
  const window = {
    __aimDesktop: native ? { native: {} } : undefined,
    addEventListener(name, fn) { handlers[name] = fn; },
  };
  const localStorage = { getItem(k) { return values.get(k) ?? null; },
    setItem(k, v) { values.set(k, v); }, removeItem(k) { values.delete(k); } };
  vm.runInNewContext(source, { window, document, localStorage, clearTimeout() {}, setTimeout() {} });
  return { window, values,
    cards: () => [...walk(body)].filter(node => hasClass(node, 'ap-card')),
    key(code) { const e = { code, preventDefault() { this.prevented = true; }, stopImmediatePropagation() {} };
      handlers.keydown(e); return e; },
    toast: () => document.querySelector('.aim-agent-toast')?.textContent,
  };
}

test('Native Clove uses the existing portrait and stores only the native agent override', () => {
  const ui = mount(true);
  ui.window.__aimOpenAgentPicker();
  assert.equal(ui.cards().length, 8);
  assert.equal(ui.cards()[7].children[0].src, '/local/loading/faces/clove.png');
  assert.equal(ui.key('Digit8').prevented, true);
  assert.equal(ui.values.get('aim-native-agent'), 'smonk');
  assert.equal(ui.values.get('aim-agent'), 'jett');
  ui.window.__aimOpenAgentPicker();
  assert.match(ui.cards()[7].className, /is-on/);
  ui.key('Numpad2');
  assert.equal(ui.values.get('aim-agent'), 'neon');
  assert.equal(ui.values.has('aim-native-agent'), false);
});

test('Web and native-to-Web fallback preserve the upstream seven playable agents', () => {
  const ui = mount(true);
  ui.window.__aimDrillPreparation = { engine: {} };
  ui.window.__aimNativeEngine = { state: () => 'web' };
  ui.values.set('aim-native-agent', 'smonk');
  ui.window.__aimOpenAgentPicker();
  assert.equal(ui.cards().length, 7);
  assert.equal(ui.key('Digit8').prevented, undefined);
  assert.match(ui.cards()[0].className, /is-on/);
  assert.equal(ui.key('Digit7').prevented, true);
  assert.equal(ui.values.get('aim-agent'), 'cypher');
  assert.equal(ui.values.get('aim-native-agent'), 'smonk');
  const browser = mount(false);
  browser.values.set('aim-3d-engine-v1', 'native'); // stale localStorage by itself cannot enable native-only Clove.
  browser.window.__aimOpenAgentPicker();
  assert.equal(browser.cards().length, 7);
});

test('Native lock labels Clove rather than exposing the internal ID', () => {
  const ui = mount(true);
  ui.window.__aimDrillLock = { agent: 'smonk' };
  ui.window.__aimOpenAgentPicker();
  assert.equal(ui.cards().length, 0);
  assert.equal(ui.toast(), 'This drill is locked to Clove');
});

test('Native desktop direct Web rounds never offer Clove from a missing or stale engine marker', () => {
  const ui = mount(true);
  ui.window.__aimDrillPreparation = { engine: {} };
  ui.window.__aimOpenAgentPicker();
  assert.equal(ui.cards().length, 7);
  ui.window.__aimNativeEngine = { engine: {}, state: () => 'paused' };
  ui.key('Escape'); ui.window.__aimOpenAgentPicker();
  assert.equal(ui.cards().length, 7);
  ui.window.__aimNativeEngine.engine = ui.window.__aimDrillPreparation.engine;
  ui.key('Escape'); ui.window.__aimOpenAgentPicker();
  assert.equal(ui.cards().length, 8);
});
