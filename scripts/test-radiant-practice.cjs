const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { RANKS } = require('../app/enemy-rank.js');

test('enemy rank descriptions show the configured range, including both Radiant bounds', () => {
  const window = { __aimWatchPage() {} };
  const document = { createElement: () => ({}), head: { append() {} }, addEventListener() {} };
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../app/enemy-rank-cards.js'), 'utf8'),
    { window, document, requestAnimationFrame() {} });
  const { describe } = window.__aimEnemyRank;
  for (const [id, , config] of RANKS) {
    const text = describe({ id, ...config });
    if (id === 'off') {
      assert.equal(text, "Bots don't shoot back");
      continue;
    }
    const [min, max] = config.reaction;
    assert.ok(text.includes(`${Math.round(min * 1000)}–${Math.round(max * 1000)} ms`), id);
    assert.ok(text.includes(config.heads ? 'head' : 'body'), id);
    if (id === 'radiant') assert.match(text, /170–230 ms/);
  }
});
