const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

test('collection tabs wrap, jump to either end and retain focus after rendering', () => {
  let tabs, focused, keydown;
  const row = {
    dataset: {}, addEventListener() {}, querySelectorAll: () => [],
    parentElement: { classList: { toggle() {} }, querySelectorAll: () => [] },
  };
  const page = {
    dataset: {}, setAttribute() {}, addEventListener() {},
    contains: node => tabs.includes(node),
    querySelectorAll: () => tabs,
    querySelector: selector => selector === '.es-col-row' ? row :
      selector.includes('aria-selected') ? tabs.find(t => t.selected) : null,
    set innerHTML(html) {
      tabs = [...html.matchAll(/<button [^>]*aria-selected="(true|false)"[^>]*data-weapon="([^"]+)"/g)]
        .map(([, selected, weapon]) => ({
          selected: selected === 'true', dataset: { weapon },
          closest() { return this; }, focus() { focused = this; },
        }));
    },
  };
  const window = { addEventListener(type, cb, capture) { if (capture && type === 'keydown') keydown = cb; } };
  const document = { body: { append() {} }, createElement: () => page,
    querySelector: () => null, querySelectorAll: () => [] };
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../app/collection.js'), 'utf8'), {
    window, document, addEventListener() {}, ResizeObserver: class { observe() {} },
    localStorage: { getItem: () => null },
  });
  window.__aimOpenCollection('ghost');
  focused = tabs[0];
  function press(key, index) {
    let prevented = false;
    keydown({ key, target: focused, preventDefault() { prevented = true; }, stopImmediatePropagation() {} });
    assert.ok(prevented);
    assert.equal(focused, tabs.at(index));
    assert.ok(focused.selected);
  }
  press('ArrowLeft', -1);
  press('ArrowRight', 0);
  press('ArrowRight', 1);
  press('End', -1);
  press('Home', 0);
  keydown({ key: 'ArrowLeft', altKey: true, target: focused });
  assert.equal(focused, tabs[0]);
});
