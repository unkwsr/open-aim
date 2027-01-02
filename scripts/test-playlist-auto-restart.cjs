// While a playlist plays, auto-restart must not skip the results: app/playlist.js counts a round there.
const test = require('node:test');
const assert = require('node:assert/strict');
const path = require('node:path');
const { pathToFileURL } = require('node:url');

async function finishRound(t, { playerDied, display = {}, phase }) {
  const { createNativeGame } = await import(pathToFileURL(path.join(__dirname, '../app/site/local/native-game-bridge.mjs')));
  let notify;
  const seen = { starts: 0, recorded: 0, completed: 0 };
  const ready = () => queueMicrotask(() => notify({ type: 'ready' }));
  const native = { onEvent(fn) { notify = fn; return () => {}; }, async load() { ready(); return { ok: true }; },
    start() { seen.starts++; }, replay: ready, quit() {} };
  const element = () => ({ style: {}, dataset: {}, remove() {}, removeAttribute() {} });
  globalThis.localStorage = { length: 0, getItem: key => key === 'al-display-settings-v1' ? JSON.stringify(display) : null };
  globalThis.document = { documentElement: element(), createElement: element };
  globalThis.requestAnimationFrame = () => 0;
  globalThis.window = { __aimDesktop: { native }, __aimPlaylist: { live: phase ? { phase } : null } };
  const callbacks = { onRoundRecord() { seen.recorded++; }, onRoundComplete() { seen.completed++; } };
  const { engine, dispose } = createNativeGame({ appendChild() {} }, {}, callbacks, {}, () => { throw Error('unexpected web route'); });
  t.after(dispose);
  engine.loadScene({ rules: {} });
  await engine.prepareScenario();
  await engine.start();
  notify({ type: 'result', playerDied });
  await new Promise(resolve => setTimeout(resolve, 20)); // a restart prepares the round again first
  return seen;
}

const rounds = {
  'bot death': { playerDied: true },
  'round end': { playerDied: false, display: { autoRestartOnWin: true } },
};
for (const [name, round] of Object.entries(rounds)) {
  test(`${name}: the results show while a playlist plays`, async t => {
    assert.deepEqual(await finishRound(t, { ...round, phase: 'playing' }), { starts: 1, recorded: 0, completed: 1 });
  });
  // "solo" is one drill played from a paused playlist: that round does not count for the playlist.
  for (const phase of [undefined, 'paused', 'solo']) {
    test(`${name}: still restarts by itself with the playlist ${phase || 'off'}`, async t => {
      assert.deepEqual(await finishRound(t, { ...round, phase }), { starts: 2, recorded: 1, completed: 0 });
    });
  }
}
