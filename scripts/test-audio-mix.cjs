const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const app = path.join(__dirname, '../app');
const source = fs.readFileSync(path.join(app, 'audio-mix.js'), 'utf8');
const key = 'al-audio-mix-v1';

function mount(initial, language = 'en', native = true) {
  const values = new Map(initial === undefined ? [] : [[key, JSON.stringify(initial)]]);
  if (native) values.set('aim-3d-engine-v1', 'native');
  const rows = new Map();
  const handlers = {};
  const strings = language === 'en' ? {} : JSON.parse(fs.readFileSync(path.join(app, 'i18n', language + '.json'), 'utf8'));
  const anchor = {
    attributes: [{ name: 'data-v-fixture' }],
    parentElement: { querySelector(selector) {
      const match = /data-setting="([^"]+)"/.exec(selector);
      return match ? rows.get(match[1]) : null;
    }},
    after(row) { rows.set(row.dataset.setting, row); },
  };
  const makeRow = () => {
    const range = { style: { setProperty(name, value) { this[name] = value; }, getPropertyValue(name) { return this[name]; } } };
    const number = {};
    const textNode = () => ({
      writes: 0, value: undefined,
      get textContent() { return this.value; },
      set textContent(value) { this.value = value; this.writes++; },
    });
    const label = textNode(), hint = textNode(), shown = textNode();
    return {
      dataset: {}, range, number, label, hint, shown,
      querySelector(selector) {
        return ({ 'label span': label, ':scope > small': hint, 'label b': shown })[selector];
      },
      querySelectorAll(selector) { return selector === 'input' ? [range, number] : []; },
      setAttribute() {},
      remove() { rows.delete(this.dataset.setting); },
      after(row) { rows.set(row.dataset.setting, row); },
    };
  };
  const document = {
    activeElement: null,
    querySelectorAll() { return [anchor]; },
    createElement() { return makeRow(); },
    addEventListener() {},
  };
  class Response { arrayBuffer() { return Promise.resolve(new ArrayBuffer(0)); } }
  class BaseAudioContext { decodeAudioData() { return Promise.resolve({}); } }
  class AudioNode { connect(dest) { return dest; } }
  class AudioBufferSourceNode extends AudioNode {}
  const window = {
    __aimDesktop: native ? { native: {} } : undefined,
    __aimLang: { t: label => strings[label] ?? label },
    addEventListener(name, callback) { handlers[name] = callback; },
  };
  const localStorage = {
    getItem(name) { return values.get(name) ?? null; },
    setItem(name, value) { values.set(name, value); },
  };
  vm.runInNewContext(source, {
    window, document, localStorage, Response, BaseAudioContext, AudioNode, AudioBufferSourceNode,
    fetch: () => Promise.resolve({ ok: false }), requestAnimationFrame: f => f(), setTimeout() {},
  });
  return { rows, values, handlers, window, read: () => JSON.parse(values.get(key)) };
}

test('world volume uses 0–100 in steps of one and preserves the old own-gun value', () => {
  const ui = mount({ gun: 10, kill: 145, extra: 'preserve' });
  assert.equal(ui.rows.has('audioGunVolume'), false);
  const world = ui.rows.get('audioWorldVolume');
  const kill = ui.rows.get('audioKillVolume');
  assert.match(world.innerHTML, /type="range" min="0" max="100" step="1"/);
  assert.match(world.innerHTML, /type="number" min="0" max="100" step="1"/);
  assert.equal(world.range.value, '100');
  assert.equal(kill.number.value, '100');
  assert.deepEqual(ui.read(), { gun: 10, kill: 145, extra: 'preserve' }); // no eager overwrite
  world.range.value = '37'; world.range.oninput();
  assert.equal(world.number.value, '37');
  assert.equal(world.range.style['--fill'], '37%');
  assert.deepEqual(ui.read(), { gun: 10, kill: 145, extra: 'preserve', world: 37 });
  world.number.value = '37.8'; world.number.onchange();
  assert.equal(world.number.value, '38');
  world.number.value = ''; world.number.onchange();
  assert.equal(world.number.value, '38');
  kill.number.value = '123'; kill.number.onchange();
  assert.equal(ui.read().kill, 100);
  world.range.value = '0'; world.range.oninput();
  assert.equal(ui.read().world, 0);
  ui.values.set(key, JSON.stringify({ gun: 10, world: 61, kill: 19 }));
  ui.handlers.storage({ key });
  assert.equal(world.range.value, '61');
  assert.equal(kill.range.value, '19');
  const writes = [world.label.writes, world.hint.writes, world.shown.writes];
  ui.handlers.storage({ key });
  assert.deepEqual([world.label.writes, world.hint.writes, world.shown.writes], writes);
  ui.window.__aimLang.t = text => 'Changed locale: ' + text;
  ui.handlers.storage({ key });
  assert.match(world.label.textContent, /^Changed locale:/);
  assert.match(world.hint.textContent, /^Changed locale:/);
  assert.equal(world.shown.writes, writes[2]);
});

test('editing kill alone does not override the legacy native world-effects level', () => {
  const ui = mount({ gun: 0, kill: 88, extra: 'keep' });
  const kill = ui.rows.get('audioKillVolume');
  kill.range.value = '49'; kill.range.oninput();
  assert.deepEqual(ui.read(), { gun: 0, kill: 49, extra: 'keep' });
  assert.equal(Object.prototype.hasOwnProperty.call(ui.read(), 'world'), false);
  assert.equal(ui.rows.get('audioWorldVolume').range.value, '100');
});

test('Web retains own gun controls and existing 0-200 kill volume, including fallback from native', () => {
  const ui = mount({ gun: 175, kill: 160, world: 30 }, 'en', false);
  assert.equal(ui.rows.has('audioWorldVolume'), false);
  assert.equal(ui.rows.get('audioGunVolume').range.value, '175');
  assert.equal(ui.rows.get('audioKillVolume').range.value, '160');
  assert.equal(ui.rows.get('audioGunVolume').range.max, '200');
  ui.rows.get('audioGunVolume').range.value = '185';
  ui.rows.get('audioGunVolume').range.oninput();
  assert.deepEqual(ui.read(), { gun: 185, kill: 160, world: 30 });

  ui.window.__aimDesktop = { native: {} };
  ui.values.set('aim-3d-engine-v1', 'native');
  ui.handlers['aim-3d-engine-change']();
  assert.equal(ui.rows.has('audioGunVolume'), false);
  assert.equal(ui.rows.get('audioWorldVolume').range.value, '30');
  assert.equal(ui.rows.get('audioKillVolume').range.max, '100');
  assert.equal(ui.rows.get('audioKillVolume').range.value, '100');

  ui.window.__aimDrillPreparation = { engine: {} };
  ui.window.__aimNativeEngine = { state: () => 'web' };
  ui.handlers['aim-3d-engine-change']();
  assert.equal(ui.rows.has('audioWorldVolume'), false);
  assert.equal(ui.rows.get('audioGunVolume').range.value, '185');
  assert.equal(ui.rows.get('audioKillVolume').range.value, '160');
  assert.deepEqual(ui.read(), { gun: 185, kill: 160, world: 30 });
});

test('both distributed master controls use integer one-percent steps', () => {
  for (const relative of ['site/next/js/Dc2Dm9E6.js', 'site/_assets/r20261021-1/next/js/Dc2Dm9E6.js']) {
    const bundle = fs.readFileSync(path.join(app, relative), 'utf8');
    assert.match(bundle, /'label':'Master volume','data-setting':'volume'[^\n]*?'step':0x1,'unit':'%'/);
  }
});

for (const language of ['en', 'ja', 'ko', 'zh', 'ru', 'pt-BR', 'es-419']) {
  test('world volume labels are available in ' + language, () => {
    const ui = mount(undefined, language);
    const world = ui.rows.get('audioWorldVolume');
    assert.ok(world.label.textContent);
    assert.ok(world.hint.textContent);
    if (language !== 'en') {
      assert.notEqual(world.label.textContent, 'Game effects volume');
      assert.notEqual(world.hint.textContent, 'All native gameplay sounds, including your and enemy shots, footsteps and weapon actions');
    }
    assert.equal(world.number.value, '100');
  });
}

test('Native desktop direct Web rounds ignore missing and stale native engine markers', () => {
  const ui = mount({ gun: 175, kill: 160, world: 30 });
  ui.window.__aimDrillPreparation = { engine: {} };
  ui.handlers['aim-3d-engine-change']();
  assert.equal(ui.rows.has('audioWorldVolume'), false);
  assert.equal(ui.rows.get('audioGunVolume').range.value, '175');
  ui.window.__aimNativeEngine = { engine: {}, state: () => 'paused' };
  ui.handlers['aim-3d-engine-change']();
  assert.equal(ui.rows.has('audioWorldVolume'), false);
  ui.window.__aimNativeEngine.engine = ui.window.__aimDrillPreparation.engine;
  ui.handlers['aim-3d-engine-change']();
  assert.equal(ui.rows.get('audioWorldVolume').range.value, '30');
});
