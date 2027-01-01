const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const source = fs.readFileSync(path.join(__dirname, '../app/native-round-ui.js'), 'utf8');
function setup(preference, state) {
  const storage = new Map(preference === undefined ? [] : [['aim-3d-engine-v1', preference]]);
  const handlers = new Map();
  let warms = 0, stateCalls = 0;
  const window = {
    __aimDesktop: { native: {
      state() { stateCalls++; return state; },
      warm() { warms++; },
    } },
    addEventListener(name, callback) { handlers.set(name, callback); },
    dispatchEvent(event) { handlers.get(event.type)?.(event); },
  };
  const context = { window, localStorage: {
    getItem: key => storage.get(key) ?? null,
    setItem: (key, value) => storage.set(key, value),
  }, Event: class { constructor(type) { this.type = type; } } };
  vm.runInNewContext(source, context);
  return { window, storage, context, warms: () => warms, stateCalls: () => stateCalls };
}

test('rounds stay on Web until native availability is known, then warm native once', async () => {
  let resolve;
  const app = setup(undefined, new Promise(done => { resolve = done; }));
  assert.equal(app.storage.get('aim-3d-engine-v1'), 'web');
  assert.equal(app.warms(), 0);
  resolve({ available: true });
  await app.window.__aimNativeRound.ready;
  assert.equal(app.storage.get('aim-3d-engine-v1'), 'native');
  assert.equal(app.warms(), 1);
  const before = app.stateCalls();
  vm.runInNewContext(source, app.context);
  assert.equal(app.stateCalls(), before, 'installing the bridge again is harmless');
});

test('missing native executable keeps Web selected, including a saved native preference', async () => {
  for (const preference of [undefined, 'native']) {
    const app = setup(preference, Promise.resolve({ available: false }));
    await app.window.__aimNativeRound.ready;
    assert.equal(app.storage.get('aim-3d-engine-v1'), 'web');
    assert.equal(app.warms(), 0);
  }
});

test('an explicit Web preference is preserved when native is available', async () => {
  const app = setup('web', Promise.resolve({ available: true }));
  await app.window.__aimNativeRound.ready;
  assert.equal(app.storage.get('aim-3d-engine-v1'), 'web');
  assert.equal(app.warms(), 0);
});

test('failed native status checks keep Web available without an unhandled rejection', async () => {
  const app = setup('native', Promise.reject(new Error('status unavailable')));
  await app.window.__aimNativeRound.ready;
  assert.equal(app.storage.get('aim-3d-engine-v1'), 'web');
  assert.equal(app.warms(), 0);
});

test('a browser without the desktop native bridge is left alone', () => {
  const window = {};
  vm.runInNewContext(source, { window });
  assert.equal(window.__aimNativeRound, undefined);
});
