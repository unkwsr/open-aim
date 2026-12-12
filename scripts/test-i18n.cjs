const { test } = require('node:test');
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const path = require('node:path');
const { runInNewContext } = require('node:vm');

const dir = path.join(__dirname, '../app/i18n');
const runtime = readFileSync(path.join(dir, 'runtime.js'), 'utf8');

function load(code) {
  const strings = require(path.join(dir, `${code}.json`));
  const window = {
    __aimLangPack: { code, strings, stockDrills: { stock: 'Easy-Ascent — A Main, attack', target: 'Grid shooting' } },
    addEventListener() {},
  };
  const documentElement = { tagName: 'HTML', nodeType: 1, dataset: {}, hasAttribute: () => false };
  let mutate;
  runInNewContext(runtime, {
    window,
    document: {
      documentElement,
      readyState: 'complete',
      createTreeWalker: node => ({ currentNode: node, nextNode: () => null }),
    },
    MutationObserver: class {
      constructor(callback) { this.callback = callback; }
      observe(_root, options) { if (options.characterData) mutate = this.callback; }
    },
    NodeFilter: {},
    setTimeout() {},
  });
  const updateText = node => mutate([{ type: 'characterData', target: node }]);
  return { ...window.__aimLang, updateText };
}

test('translates dynamic Russian labels and units without changing official names', () => {
  const { t } = load('ru');
  assert.equal(t('Flicking / grid · 60 sec'), 'Флики · сетка · 60 с');
  assert.equal(t('Time 10.0s · No shots fired this run'), 'Время: 10.0 с · Выстрелов не было');
  assert.equal(t('Last 7 runs'), 'Последние попытки: 7');
  assert.equal(t('40 × 40 m'), '40 × 40 м');
  assert.equal(t('9.0 s · 54.5%'), '9.0 с · 54.5%');
  assert.equal(t('Vandal'), 'Vandal');
  assert.equal(t('Русский'), 'Русский');
});

test('keeps player-authored titles, even when they match a translated label', () => {
  const { t, isStockDrill, sceneTitleAttr, updateText } = load('ru');
  assert.notEqual(t('Tracking'), 'Tracking');
  const title = { nodeType: 3, data: 'Tracking', parentElement: { tagName: 'H4', closest: selector => selector.includes('.pw-card h4') } };
  updateText(title);
  assert.equal(title.data, 'Tracking');
  assert.ok(isStockDrill('stock', 'Ascent — A Main, attack'));
  assert.equal(sceneTitleAttr({ source: 'workshop', name: 'Grid shooting', workshop: { shareCode: 'target' } }), null);
  assert.equal(sceneTitleAttr({ source: 'workshop', name: 'Tracking', workshop: { shareCode: 'stock' } }), '');
  assert.equal(sceneTitleAttr({ source: 'pw', name: 'Tracking' }), '');
});

test('UI logic can read untranslated text without using stale values', () => {
  const { sourceText, updateText } = load('ru');
  const node = { nodeType: 3, data: 'Settings', parentElement: { tagName: 'SPAN', closest: () => null } };
  updateText(node);
  assert.equal(node.data, 'Настройки');
  assert.equal(sourceText(node), 'Settings');
  node.data = 'Language';
  assert.equal(sourceText(node), 'Language');
  updateText(node);
  assert.equal(node.data, 'Язык');
  assert.equal(sourceText(node), 'Language');
});

test('the existing packs still translate settings', () => {
  for (const [code, expected] of [['ko', '설정'], ['ja', '設定'], ['zh', '设置']]) {
    assert.equal(load(code).t('Settings'), expected);
  }
});
