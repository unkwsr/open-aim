const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const studio = import('../app/studio/drill.js');

for (const order of ['random', 'inOrder', 'together']) {
  for (const mode of [true, false, 'random']) {
    test(`peeker random zone varies its arrival point (${order}, A-D: ${mode})`, async () => {
      const { newDrill, newBot, compile } = await studio;
      const drill = newDrill(), bot = newBot('peek', { x: 0, y: 0, z: -8 });
      drill.round.order = order;
      bot.zone = { on: true, w: 8, d: 4 };
      bot.peekAd = true;
      bot.peekStrafe = mode;
      drill.items.push(bot);
      const { doc } = compile(drill), dispatcher = doc.dispatchers[0];
      assert.equal(dispatcher.maxAlive, 1);
      const arrivals = doc.actors.map(a => a.behaviors.find(b => b.kind === 'cross').waypoints[1]);
      assert.equal(new Set(arrivals.map(p => `${p.x},${p.z}`)).size, 12);
      for (const actor of doc.actors) {
        const cross = actor.behaviors.find(b => b.kind === 'cross');
        const [cover] = cross.waypoints;
        const { x, y, z } = bot.route[0];
        assert.deepEqual(cover, { x, y, z });
        if (mode === false) {
          assert.equal(cross.waypoints.length, 3, 'hold mode only approaches, holds and returns');
          assert.equal(cross.peekCombat.hold, true, 'hold mode bypasses generic move/shoot cycles');
          assert.equal(cross.facePlayerStrafe, undefined);
          assert.equal(actor.behaviors.some(b => b.kind === 'strafe'), false);
        }
      }
      if (order !== 'together') {
        assert.equal(new Set(dispatcher.routes.map(r => r.group)).size, 1, 'hidden samples remain variants of one turn');
      }
    });
  }
}

test('clear mode still sends one peeker exactly once', async () => {
  const { newDrill, newBot, compile } = await studio;
  const drill = newDrill(), bot = newBot('peek', { x: 0, y: 0, z: -8 });
  drill.round.goal = 'clear';
  drill.round.order = 'random';
  bot.zone = { on: true, w: 8, d: 4 };
  drill.items.push(bot);
  const dispatcher = compile(drill).doc.dispatchers[0];
  assert.equal(dispatcher.total, 1);
  assert.equal(dispatcher.routes.length, 1);
});

test('the game dispatcher chooses a fresh zone variant each turn without adding turns', async () => {
  const { newDrill, newBot, compile } = await studio;
  const drill = newDrill(), bot = newBot('peek', { x: 0, y: 0, z: -8 });
  drill.round.order = 'inOrder';
  bot.zone = { on: true, w: 8, d: 4 };
  drill.items.push(bot, newBot('still', { x: 5, y: 0, z: -8 }));
  const dispatcher = compile(drill).doc.dispatchers[0];
  const source = fs.readFileSync(require.resolve('../app/site/next/js/BiMsX6Xn.js'), 'utf8');
  const functions = source.slice(source.indexOf('function hb('), source.indexOf('function K8('));
  const pick = vm.runInNewContext(functions + '; hb', { NN: route => route.streak });
  const state = { current: -1, left: 0, bag: [] }, available = dispatcher.routes.map((_, i) => i);
  let draw = 0;
  const random = { next: () => [0, .95, .4][draw++ % 3], int: () => 1 };
  const selected = Array.from({ length: 6 }, () => pick(dispatcher, available, state, random));
  assert.equal(new Set([selected[0], selected[2], selected[4]]).size, 3);
  assert.deepEqual([selected[1], selected[3], selected[5]], [12, 12, 12], 'the other bot still gets every second turn');
});
