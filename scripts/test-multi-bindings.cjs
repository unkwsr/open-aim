const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const source = fs.readFileSync(require.resolve('../app/site/next/js/Dc2Dm9E6.js'), 'utf8');
const core = source.slice(source.indexOf('const me={'), source.indexOf('const hl=0.5'));
const { defaults, parse, change, matches, conflicts, equal, input } = vm.runInNewContext(core +
  '({defaults:me,parse:_t,change:ha,matches:np,conflicts:Es,equal:Cs,input:ma})');

test('both launcher bundles have identical controls', () => {
  assert.ok(source === fs.readFileSync(require.resolve('../app/site/_assets/r20261021-1/next/js/Dc2Dm9E6.js'), 'utf8'));
});
test('held inputs and buy menu hints work beyond two slots in both builds', () => {
  const read = (dir, file) => fs.readFileSync(require.resolve('../app/site/' + dir + '/js/' + file), 'utf8');
  for (const file of ['OkAdunfX.js', 'Hwnlm6zD.js']) {
    const text = read('next', file);
    assert.ok(text === read('_assets/r20261021-1/next', file));
    if (file === 'OkAdunfX.js') {
      const held = text.match(/re=(\$=>[^,]+),me=\(\)=>/)[1];
      const context = { s: { walk: [null, null, 'Mouse3'] }, o: new Set(['Mouse3']) };
      assert.equal(vm.runInNewContext('(' + held + ')("walk")', context), true);
      context.o.clear();
      assert.equal(vm.runInNewContext('(' + held + ')("walk")', context), false);
      const release = text.match(/ie=(\$=>\{o\.delete\(\$\).*?\}),K=\(\)=>/)[1];
      const keys = ['Mouse2', 'KeyV', 'KeyU'];
      const state = { s: { ads: keys, cloudburst: keys }, o: new Set(keys), Ct: matches,
        e: 'hold', v: 0, A: 1, __aimZ2Latched: false, performance: { now: () => 10 } };
      vm.runInNewContext('const re=' + held + ',up=' + release + ';up("Mouse2");up("KeyV")', state);
      assert.equal(state.A, 1);
      assert.equal(state.v, 0);
      vm.runInNewContext('up("KeyU")', state);
      assert.equal(state.A, 0);
      assert.equal(state.v, 1);
    } else assert.ok(text.includes('!dE.buyMenu.some(Boolean)'));
  }
});
test('shared keys survive reload, replace clears only conflicting slots, reset restores defaults', () => {
  let map = parse(null);
  assert.ok(equal(map, defaults));
  map = change(map, 'jump', 1, 'KeyW', true).map;
  map = change(map, 'jump', 2, 'Mouse4', true).map;
  map = change(map, 'jump', 3, 'WheelDown', true).map;
  map = parse(JSON.parse(JSON.stringify(map)));
  assert.equal(conflicts(map, 'KeyW').length, 2);
  for (const code of ['Space', 'KeyW', 'Mouse4', 'WheelDown']) assert.ok(matches(map, 'jump', code));
  assert.ok(!equal(map, defaults));
  const next = change(map, 'reload', 1, 'KeyW', false);
  assert.equal(next.cleared.length, 2);
  assert.equal(conflicts(next.map, 'KeyW').length, 1);
  assert.ok(matches(next.map, 'jump', 'WheelDown'));
  assert.ok(matches(map, 'moveForward', 'KeyW'));
  assert.ok(equal(parse(null), defaults));
});
test('removal, legacy saves, duplicate inputs and reserved keys', () => {
  const map = parse({jump:['KeyV', 'KeyV', 'F1', 'Escape', 'Mouse3', 'WheelUp']});
  assert.equal(conflicts(map, 'KeyV').filter(x => x.action === 'jump').length, 1);
  assert.ok(!matches(map, 'jump', 'F1'));
  const next = change(map, 'jump', 0, null).map;
  assert.ok(matches(next, 'jump', input({button:3})));
  assert.ok(matches(next, 'jump', input({deltaY:-1})));
  assert.ok(!matches(next, 'jump', 'KeyV'));
  assert.ok(matches(parse({restart:['KeyF',null]}), 'restart', 'KeyT'));
  assert.ok(matches(parse(null), 'glide', 'Space'));
});
