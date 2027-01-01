// Exercise the real Electron IPC load code through a fake pipe, never spawn a game.
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const vm = require('node:vm');
const { EventEmitter } = require('node:events');
const source = fs.readFileSync(path.join(__dirname, '../app/native-round.js'), 'utf8');

function fakeNative(t, platform) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(), 'openvaim-native-prefs-'));
  t.after(() => fs.rmSync(root, { force: true, recursive: true }));
  const ipc = new EventEmitter();
  const handlers = new Map(), sent = [];
  ipc.handle = (channel, fn) => handlers.set(channel, fn);
  // Electron returns an empty native window handle on Linux (Windows gives an 8-byte HWND).
  const win = { getNativeWindowHandle: () => Buffer.alloc(platform === 'linux' ? 0 : 8), isDestroyed: () => false, webContents: { send() {} } };
  const app = Object.assign(new EventEmitter(), { getPath: () => root, isPackaged: false });
  let connect, spawnedWith;
  const createServer = cb => {
    connect = cb;
    return Object.assign(new EventEmitter(), { listen(name, fn) { fn(); }, close() {} });
  };
  const spawn = kind => (exe, args) => {
    spawnedWith = kind;
    const child = Object.assign(new EventEmitter(), { exitCode: null, kill() {} });
    const socket = Object.assign(new EventEmitter(), { setEncoding() {}, write(data) { sent.push(JSON.parse(data)); } });
    connect(socket);
    socket.emit('data', '{"type":"hello"}\n');
    return child;
  };
  const deps = {
    electron: { app }, fs, path, net: { createServer },
    child_process: { spawn: spawn('win32') },
    './wine-engine': { createServer, available: () => true, spawnEngine: spawn('wine') },
    './custom-skins.js': { current: () => ({ env: {} }) },
  };
  const module = { exports: {} };
  vm.runInNewContext(source, {
    module, __dirname: root, require: key => deps[key], setTimeout, clearTimeout,
    process: { platform, pid: 123, env: { AIM_NATIVE_EXE: process.execPath } },
  });
  const groups = [{ actors: ['bot1'], crouchable: true }, { actors: ['bot2'], keepLook: true }, null];
  module.exports.register({
    app, ipcMain: ipc, getWindow: () => win, appId: 'test',
    itemFor: () => null,
    shuffleFor: code => code === 'fixture' ? { agentCount: 9, crouch: 1, groups } : undefined,
  });
  const event = { sender: win.webContents };
  return {
    load: (doc, storage) => handlers.get('aim:native:load')(event, doc, { shareCode: 'fixture' }, storage),
    resume: storage => ipc.emit('aim:native:cmd', event, 'resume', storage),
    get last() { return sent.at(-1); },
    get backend() { return spawnedWith; },
  };
}

for (const platform of ['win32', 'darwin', 'linux']) {
  test('Native host settings and appearance shuffle retain picks on ' + platform, async t => {
    const host = fakeNative(t, platform);
    const actors = [
      { id: 'bot1', body: { weapon: 'warden', look: 'jett', motion: 'crouch' } },
      { id: 'bot2', body: { weapon: 'bandit', look: 'chamber' } },
    ];
    const storage = { 'aim-agent': 'neon', 'aim-native-agent': 'smonk', 'al-audio-mix-v1': '{"world":40,"kill":70}' };
    assert.equal((await host.load({ actors, rules: {} }, storage)).ok, true);
    assert.equal(host.backend, platform === 'win32' ? 'win32' : 'wine');
    assert.equal(host.last.storage['aim-agent'], 'smonk');
    assert.equal(host.last.storage['al-audio-mix-v1'], storage['al-audio-mix-v1']);
    assert.equal(storage['aim-agent'], 'neon'); // Web preference is never overwritten.
    const doc = host.last.drill.scene.doc;
    assert.deepEqual(doc.actors, actors); // already picked weapons/crouch remain intact
    assert.deepEqual(doc.aimShuffle, {
      agentCount: 8,
      groups: [
        { actors: ['bot1'], keepLook: false, keepWeapon: true },
        { actors: ['bot2'], keepLook: true, keepWeapon: true },
      ],
    });
    assert.equal((await host.load({ actors, rules: { lockAgent: 'chamber' } }, storage)).ok, true);
    assert.equal(host.last.storage['aim-agent'], 'chamber');
    host.resume(storage);
    assert.equal(host.last.storage['aim-agent'], 'chamber');
  });
}
