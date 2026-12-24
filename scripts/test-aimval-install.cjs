const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const os = require('node:os');
const crypto = require('node:crypto');
const { createInstaller, register } = require('../app/aimval-install');

const payload = Buffer.from('a test setup, never executed');
const good = { name: 'AimValSetup.exe', state: 'uploaded', size: payload.length,
  digest: 'sha256:' + crypto.createHash('sha256').update(payload).digest('hex'),
  browser_download_url: 'https://github.com/xBambooz/aimval/releases/download/v1/AimValSetup.exe' };
function fixture(t, { asset = {}, api, file = () => new Response(payload), launch } = {}) {
  const tempRoot = fs.mkdtempSync(path.join(os.tmpdir(), 'aimval-install-test-'));
  t.after(() => fs.rmSync(tempRoot, { recursive: true, force: true }));
  const calls = [], launched = [];
  const installer = createInstaller({ tempRoot,
    fetchImpl: async url => {
      calls.push(url);
      if (!url.startsWith('https://api.github.com/')) return file();
      return api ? api() : new Response(JSON.stringify({ assets: [{ ...good, ...asset }] }));
    },
    launch: launch || (async setup => { assert.deepEqual(fs.readFileSync(setup), payload); launched.push(setup); }) });
  return { installer, calls, launched, left: () => fs.readdirSync(tempRoot) };
}

test('a verified setup is downloaded from the fixed source and launched', async t => {
  const f = fixture(t);
  await f.installer.install();
  assert.deepEqual(f.calls, ['https://api.github.com/repos/xBambooz/aimval/releases/latest', good.browser_download_url]);
  assert.equal(path.basename(f.launched[0]), 'AimValSetup.exe');
});
test('bad release data is refused before anything is downloaded', async t => {
  for (const asset of [{ digest: null }, { digest: 'md5:abc' }, { size: 64 * 1024 * 1024 + 1 }, { name: 'Other.exe' },
    { browser_download_url: 'https://example.com/AimValSetup.exe' },
    { browser_download_url: 'https://github.com/xBambooz/aimval/releases/download/../../../../evil/x/AimValSetup.exe' }]) {
    const f = fixture(t, { asset });
    await assert.rejects(f.installer.install(), /No verified AIMVAL setup/);
    assert.equal(f.calls.length, 1); assert.deepEqual(f.launched, []); assert.deepEqual(f.left(), []);
  }
});
test('wrong digest, wrong size, HTTP and launch failures delete the folder', async t => {
  for (const options of [
    { asset: { digest: 'sha256:' + '0'.repeat(64) } },
    { file: () => new Response('short') },
    { file: () => new Response(Buffer.alloc(payload.length + 1)) },
    { file: () => new Response('', { status: 503 }) },
    { api: () => new Response('', { status: 403 }) },
    { launch: async () => { throw Error('Windows blocked the setup'); } },
  ]) {
    const f = fixture(t, options);
    await assert.rejects(f.installer.install());
    assert.deepEqual(f.launched, []); assert.deepEqual(f.left(), []);
  }
});
test('a second click joins the current attempt, and a failed one can be retried', async t => {
  const f = fixture(t);
  await Promise.all([f.installer.install(), f.installer.install()]);
  assert.equal(f.launched.length, 1); assert.equal(f.calls.length, 2);
  let fail = true;
  const retry = fixture(t, { file: () => fail ? new Response('', { status: 503 }) : new Response(payload) });
  await assert.rejects(retry.installer.install()); fail = false;
  await retry.installer.install(); assert.equal(retry.launched.length, 1);
});
test('only the main frame of the game window can start it, and page arguments are ignored', async () => {
  let handler, installs = [];
  const mainFrame = {}, webContents = { mainFrame };
  register(() => ({ webContents }), { handle: (name, fn) => { assert.equal(name, 'aim:aimval:install'); handler = fn; } },
    { install: async (...args) => { installs.push(args); } });
  await assert.rejects(handler({ sender: {}, senderFrame: mainFrame }), /rejected/);
  await assert.rejects(handler({ sender: webContents, senderFrame: {} }), /rejected/);
  assert.deepEqual(installs, []);
  await handler({ sender: webContents, senderFrame: mainFrame }, 'https://example.com/evil.exe');
  assert.deepEqual(installs, [[]]);
});
