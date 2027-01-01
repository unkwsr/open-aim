const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const helpers = import('../app/site/local/facing-strafe.mjs');
const studio = import('../app/studio/drill.js');

test('A-D follows a player who walks 90 degrees around the enemy, without moving the enemy on rotation', async () => {
  const { facingWaypoints } = await helpers;
  const bot = { bornTick: 1, position: { x: 0, y: 0, z: -8 } }, state = { index: 1 };
  const points = [{ ...bot.position }, { x: -2, y: 0, z: -8 }], span = [0, 1, -1, 0];
  const a = facingWaypoints(state, bot, { x: 0, z: 0 }, points, span);
  assert.equal(a[1].z, -8);
  bot.position.x = -1;
  const before = { ...bot.position };
  const b = facingWaypoints(state, bot, { x: 9, z: -8 }, points, span);
  assert.deepEqual(bot.position, before, 'turning the lane must not teleport the bot');
  assert.equal(b[1].x, -1, 'new A-D leg has no component towards the player');
  assert.equal(b[1].z, -7, 'one metre remains in the leg after turning');
  assert.equal(state.facingStrafe.at, 1);
});

test('only A-D waypoints rotate; cover, arrival, fixed facing and respawn remain correct', async () => {
  const { newDrill, newBot, compile } = await studio;
  const { facingWaypoints } = await helpers;
  for (const fixed of [false, true]) {
    const drill = newDrill(), bot = newBot('peek', { x: 0, y: 0, z: -8 });
    drill.round.order = 'inOrder';
    if (fixed) bot.peekFacing = 90;
    drill.items.push(bot);
    const rule = compile(drill).doc.actors[0].behaviors.find(b => b.kind === 'cross');
    assert.ok(rule.peekCombat);
    assert.equal(!!rule.facePlayerStrafe, !fixed);
    const { at, last } = rule.peekCombat;
    const actor = { bornTick: 1, position: { ...rule.waypoints[at] } }, state = { index: at + 1 };
    const original = structuredClone(rule.waypoints);
    const result = facingWaypoints(state, actor, { x: 8, z: -8 }, rule.waypoints, rule.facePlayerStrafe);
    assert.deepEqual(rule.waypoints, original, 'shared scene waypoints are immutable');
    assert.deepEqual(result[0], original[0]);
    if (last + 1 < result.length) assert.deepEqual(result[last + 1], original[last + 1]);
    state.index = at;
    assert.equal(facingWaypoints(state, actor, { x: 8, z: -8 }, rule.waypoints, rule.facePlayerStrafe), rule.waypoints);
    assert.equal(state.facingStrafe, undefined);
  }
});

test('both game bundles apply the facing and stop-shoot patches idempotently', () => {
  const source = fs.readFileSync(require.resolve('../app/site/next/js/BiMsX6Xn.js'), 'utf8');
  assert.equal(require('../tools/patch-facing-strafe.cjs').transform(source), source);
  assert.equal(require('../tools/patch-stop-shoot-cycle.cjs').transform(source), source);
  assert.equal(fs.readFileSync(require.resolve('../app/site/_assets/r20261021-1/next/js/BiMsX6Xn.js'), 'utf8'), source);
});

test('moving peekers, strafers, crossers and rushers face the player without shooting, including mixed fixed routes', async () => {
  const { newDrill, newBot, compile } = await studio;
  const source = fs.readFileSync(require.resolve('../app/site/next/js/CnrSARj_.js'), 'utf8');
  assert.equal(require('../tools/patch-live-facing.cjs').transform(source), source);
  assert.equal(fs.readFileSync(require.resolve('../app/site/_assets/r20261021-1/next/js/CnrSARj_.js'), 'utf8'), source);
  const start = source.indexOf('if(lB.size>0||aimLiveFacing.size>0)');
  assert.ok(start >= 0);
  const facing = source.slice(start, source.indexOf('if(!__aimHdW)', start));
  for (const order of ['together', 'inOrder']) {
    const drill = newDrill();
    drill.round.order = order;
    for (const move of ['peek', 'strafe', 'cross', 'patrol']) for (const fixed of [false, true]) {
      const bot = newBot(move, { x: fixed ? 4 : -4, y: 0, z: -8 });
      bot.shoots = 'off';
      if (fixed) bot[move === 'peek' ? 'peekFacing' : 'facing'] = 90;
      drill.items.push(bot);
    }
    const { doc } = compile(drill);
    const bA = new Map(doc.actors.map(a => [a.id, a]));
    const at = source.indexOf('aimLiveFacing=new Set(');
    const aimLiveFacing = vm.runInNewContext(source.slice(at + 'aimLiveFacing='.length, source.indexOf(',lB=', at)), { bA });
    assert.equal(aimLiveFacing.size, 4);
    const iA = doc.actors.map(a => ({ templateId: a.id, spawnerId: 'mixed', position: { x: 0, y: 0, z: -8 },
      offset: { x: 0, y: 0, z: 0 }, behavior: {}, moving: true, facingYaw: .5, __aimHold: .5 }));
    // A fixed route can disable the dispatcher's shared faceTarget setting.
    const scope = { iA, bA, aimLiveFacing, lB: new Set(), A: { rules: {} }, n: { position: { x: 0, y: 0, z: 0 } },
      bE: (p,x,z) => Math.atan2(x-p.x,z-p.z), aimBotPitchStep: () => {}, OA: n => n.position, a: {} };
    for (const player of [{ x: 0, y: 0, z: 0 }, { x: 8, y: 0, z: -8 }]) {
      scope.n.position = player;
      vm.runInNewContext(facing, scope);
      for (const bot of iA) {
        assert.equal(bot.facingYaw, aimLiveFacing.has(bot.templateId) ? scope.bE(bot.position,player.x,player.z) : .5);
        if (aimLiveFacing.has(bot.templateId)) assert.equal(bot.__aimHold, undefined);
      }
    }
  }
});
