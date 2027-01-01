const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { transform } = require('../tools/patch-stop-shoot.cjs');

const files = ['next/js', '_assets/r20261021-1/next/js'].map(dir =>
  path.join(__dirname, '../app/site', dir, 'BiMsX6Xn.js'));
const source = fs.readFileSync(files[0], 'utf8');
let cycle;
test.before(async () => { cycle = await import('../app/site/local/stop-shoot-cycle.mjs'); });
const start = source.indexOf('MN={init(');
assert.ok(start >= 0);
const shooterSource = source.slice(start + 3, source.indexOf(',ob=n=>', start));

function shooter() {
  return vm.runInNewContext('(' + shooterSource + ')', {
    aimStopShootReady: (...args) => cycle.stopShootReady(...args),
    aimStopShootFired: (...args) => cycle.stopShootFired(...args),
    sl: (bot, key, init) => bot.behavior[key] ??= init(),
    V0: () => ({ readyTick: 0, lastSeenTick: 9, nextFireTick: 0 }),
    k0: () => 'vandal', G0: () => 0,
    vN: (state, input) => ({ moveDeg: input.airborne ? 1 : 0, deg: 0, power: 1 }),
    dA: bot => [bot.behavior.path, bot.behavior.cross, bot.behavior.replay],
    z0: bot => bot.airborne, _N: () => false,
    yN: bot => ({ ...bot.position, y: 1.6 }),
    Ng: () => ({ runSpeed: 5.4 }), H0: 8, bN: [.1, .1],
    aa: (seconds, dt) => Math.max(1, Math.round(seconds / dt)),
    Q0: () => ({ deg: 0, power: 1 }), vc: () => 'body',
    bc: () => ({ yaw: 0, pitch: 0 }), nf: () => ({ yaw: 0, pitch: 0 }),
    Cc: () => true, id: () => 0, AN: () => ({ hit: true, zone: 'body' }),
  });
}

test('both game bundles carry the same idempotent stop-shoot patch', () => {
  assert.equal(fs.readFileSync(files[1], 'utf8'), source);
  assert.equal(transform(source), source);
});

for (const gameMovement of [true, false]) {
  for (const kind of ['strafe', 'path', 'cross', 'replay']) {
    test(`${kind} stops to shoot and stops firing on the next move (game movement: ${gameMovement})`, () => {
      const impl = shooter(), dt = 1 / 128;
      const bot = {
        alive: true, position: { x: 0, y: 0, z: -8 }, offset: { x: 0, y: 0, z: 0 },
        behavior: { [kind]: { phase: 'go' }, shooter: { readyTick: 0, lastSeenTick: 9, nextFireTick: 0, px: 0, pz: -8 } },
        rng: { next: () => .5, range: (a, b) => (a + b) / 2 },
      };
      const rule = { reaction: [0, 0], maxRangeM: 60, aimErrorDeg: 0, fireInterval: [0, 0] };
      const frame = { gameMovement, tick: 10, elapsed: 10 * dt, profile: { runSpeed: 5.4 }, target: { eye: { x: 0, y: 1.6, z: 0 }, canSee: () => true } };
      // The old 20%/accuracy gate permitted a shot at 0.8 m/s while braking.
      for (const [speed, airborne, fires] of [[5.4, false, false], [.8, false, false], [0, false, true], [.3, false, false], [0, true, false], [0, false, true]]) {
        delete bot.pendingShotTick;
        bot.position.x += speed * dt;
        bot.airborne = airborne;
        impl.update(rule, bot, frame, dt);
        assert.equal(bot.pendingShotTick === frame.tick, fires, `speed=${speed}, airborne=${airborne}`);
        if (kind !== 'strafe') assert.ok(bot.combatHold === 1 || bot.behavior.shooter.stopMoveUntil > frame.tick,
          'routed bots brake to shoot and release after a short burst');
        frame.tick++;
        frame.elapsed += dt;
      }
      rule.engage = 'move';
      bot.airborne = false;
      bot.position.x += 5.4 * dt;
      impl.update(rule, bot, frame, dt);
      assert.equal(bot.pendingShotTick, frame.tick, 'explicit recorded run-and-shoot behavior is retained');
    });
  }
}

test('a visible routed enemy fires three shots, resumes movement, then stops for the next burst', () => {
  const impl = shooter(), dt = 1 / 128;
  const bot = { alive: true, bornTick: 0, position: { x: 0, y: 0, z: -8 }, offset: { x: 0, y: 0, z: 0 },
    behavior: { cross: {}, shooter: { readyTick: 0, lastSeenTick: 0, nextFireTick: 0 } },
    rng: { next: () => .5, range: (a, b) => (a + b) / 2 } };
  const rule = { reaction: [0, 0], maxRangeM: 60, aimErrorDeg: 0, fireInterval: [0, 0] };
  const frame = { tick: 0, elapsed: 0, profile: {}, target: { eye: { x: 0, y: 1.6, z: 0 }, canSee: () => true } };
  let shots = 0, moves = 0, bursts = 0;
  for (let tick = 0; tick < 160; tick++) {
    frame.tick = tick; frame.elapsed = tick * dt;
    const moving = !bot.combatHold && tick > 0;
    if (moving) { bot.position.x += 5.4 * dt; moves++; }
    delete bot.pendingShotTick;
    impl.update(rule, bot, frame, dt);
    if (bot.pendingShotTick === tick) {
      assert.equal(moving, false, 'no shot while moving'); shots++;
      if (bot.behavior.shooter.stopShots === 0) bursts++;
    }
  }
  assert.ok(bursts >= 2, 'several complete move/stop/shoot cycles');
  assert.ok(moves > 50, 'movement resumes while the target remains visible');
  assert.ok(shots < 20, 'never sprays continuously');
});

test('both movement profiles brake immediately even far from the route endpoint', () => {
  const slice = name => { const start = source.indexOf(`function ${name}(`); return source.slice(start, source.indexOf('function ', start + 9)); };
  const scope = { fl: () => 20, vs: (v, target, amount) => Math.max(target, v - amount),
    TM: () => ({}), ga: (v, wish, profile, dt) => wish ? v + 10 * dt : Math.max(0, v - 20 * dt),
    Zv: () => { throw new Error('braking must not accelerate towards a distant endpoint'); } };
  const ground = vm.runInNewContext('(' + slice('GU').trim() + ')', scope);
  const flat = vm.runInNewContext('(' + slice('jv').trim() + ')', { ...scope, GU: ground });
  for (const gameMovement of [false, true]) {
    let speed = 5.4;
    for (let i = 0; i < 128; i++) speed = flat({ speed }, { speed: 5.4, brake: true }, 100, {}, 1/128, 1, gameMovement);
    assert.equal(speed, 0);
  }
});

test('arrival shooting chance handles endpoints, thresholds, hold mode and repeat visits', () => {
  for (const chance of [0, .25, .5, 1, undefined]) for (const draw of [0, .249, .25, .75, .999]) {
    for (const hold of [false, true]) for (const armed of [false, true]) {
      const route = { index: 2, speed: 0, pauseUntil: 11 };
      const bot = { alive: true, bornTick: 1, behavior: { cross: route, ...(armed ? { shooter: {} } : {}) }, rng: { next: () => draw } };
      const rule = { peekCombat: { at: 1, last: 3, hold, ...(chance === undefined ? {} : { firstShotChance: chance }) } };
      const frame = { elapsed: 10 };
      cycle.preparePeekCombat(rule, bot, frame, 1/128, route);
      assert.equal(route.peekFight.phase, armed && (hold || draw < (chance ?? .5)) ? 'first' : 'ad');
      // Returning to cover resets the decision for the next peek.
      route.index = 1;
      cycle.preparePeekCombat(rule, bot, frame, 1/128, route);
      assert.equal(route.peekFight, undefined);
      bot.rng.next = () => 1 - draw;
      route.index = 2;
      cycle.preparePeekCombat(rule, bot, frame, 1/128, route);
      assert.equal(route.peekFight.phase, armed && (hold || 1-draw < (chance ?? .5)) ? 'first' : 'ad');
    }
  }
});

test('peeker compilation preserves and clamps arrival shooting chance', async () => {
  const { newDrill, newBot, compile, normalize } = await import('../app/studio/drill.js');
  for (const [value, expected] of [[undefined, .5], [0, 0], [25, .25], [100, 1], [-5, 0], [150, 1]]) {
    const drill = newDrill(), bot = newBot('peek', { x: 0, y: 0, z: -8 });
    if (value === undefined) delete bot.peekShootChance;
    else bot.peekShootChance = value;
    drill.round.order = 'inOrder';
    drill.items.push(bot);
    normalize(drill);
    const behavior = compile(drill).doc.actors[0].behaviors.find(b => b.kind === 'cross');
    assert.equal(behavior.peekCombat.firstShotChance, expected);
    assert.equal(JSON.parse(JSON.stringify(drill)).items[0].peekShootChance, value ?? 50);
  }
});

test('peek shooting windows end at the pause deadline, including zero and long pauses', () => {
  for (const duration of [0, .05, .4, 1]) {
    const route = { index: 2, speed: 0, pauseUntil: 10 + duration };
    const bot = { alive: true, bornTick: 1, behavior: { cross: route, shooter: {} }, rng: { next: () => .1 } };
    const rule = { peekCombat: { at: 1, last: 3 } }, frame = { elapsed: 10 };
    cycle.preparePeekCombat(rule, bot, frame, 1/128, route);
    assert.equal(route.peekFight.until, 10 + duration);
    assert.equal(cycle.stopShootReady({}, bot, frame, 1/128, {}), duration > 0);
    let shots = 0;
    for (let shot = 0; shot < 16; shot++) {
      frame.elapsed = 10 + shot / 8;
      if (cycle.stopShootReady({}, bot, frame, 1/128, {})) {
        cycle.stopShootFired({}, bot, frame, 1/128, {});
        shots++;
      }
    }
    assert.equal(shots, Math.ceil(duration * 8), 'shot count follows the pause and cadence');
    frame.elapsed = 10 + duration;
    assert.equal(cycle.preparePeekCombat(rule, bot, frame, 1/128, route), false);
    assert.equal(cycle.stopShootReady({}, bot, frame, 1/128, {}), false);
  }
});

for (const hold of [false, true]) for (const firstDraw of [.1, .9]) test(`peeker completes the approach and respects its stops (hold=${hold}, draw=${firstDraw})`, async () => {
  const { newDrill, newBot, compile } = await import('../app/studio/drill.js');
  const drill = newDrill(), settings = newBot('peek', { x: 0, y: 0, z: -8 });
  drill.round.order = 'inOrder';
  settings.wait = 3;
  settings.peekStrafe = !hold;
  settings.shoots = 'silver';
  settings.peekAd = true;
  settings.adTurn = [.15, .15];
  settings.adPause = [.6, .6];
  drill.items.push(settings);
  const rule = compile(drill).doc.actors[0].behaviors.find(b => b.kind === 'cross');
  const route = { index: 1, speed: 0, finished: false, pauseUntil: -1 };
  const bot = { alive: true, bornTick: 1, position: { ...rule.waypoints[0] }, offset: { x: 0, y: 0, z: 0 },
    behavior: { cross: route, shooter: { readyTick: 0, lastSeenTick: 0, nextFireTick: 0 } },
    rng: { next: () => firstDraw, range: (a, b) => (a + b) / 2 } };
  const a = source.indexOf('rN={init('), implementation = source.slice(a + 3, source.indexOf(',sN={', a));
  const pauses = (p, i) => p?.find(q => q.at === i)?.wait || 0;
  const engine = vm.runInNewContext('(' + implementation + ')', {
    aimPreparePeekCombat: cycle.preparePeekCombat,
    iN: (n, index) => n.pauses.find(p => p.at >= index)?.at ?? -1,
    Ps: pauses, nN: n => n.speed, hA: () => undefined,
    N0: e => { e.alive = false; },
    il: (r, n, e, frame, dt) => {
      const q = n.waypoints[r.index], dx = q.x-e.position.x, dz = q.z-e.position.z, d = Math.hypot(dx,dz);
      const speed = n.brake ? 0 : n.speed, step = Math.min(d, speed*dt);
      if (d) { e.position.x += dx/d*step; e.position.z += dz/d*step; }
      r.speed = speed;
      if (d <= step + 1e-9) { r.finished = true; r.speed = 0; }
    },
  });
  const fire = shooter(), dt=1/128, fireRule = { reaction: [0,0], maxRangeM:60, aimErrorDeg:0, fireInterval:[.05,.05] };
  const frame = { tick:0, elapsed:0, profile:{}, target:{ eye:{x:0,y:1.6,z:8}, canSee:()=>true } };
  const shots = [], stops = new Map(); let movedAfterFirst = false;
  let arrivedAt, departedAt;
  for (let tick=0; tick<1600 && bot.alive; tick++) {
    frame.tick=tick; frame.elapsed=tick*dt;
    const previous = { ...bot.position };
    engine.update(rule, bot, frame, dt);
    const speed = Math.hypot(bot.position.x-previous.x,bot.position.z-previous.z)/dt;
    const phase = route.peekFight?.phase;
    if (route.index === rule.peekCombat.at + 1 && route.pauseUntil > frame.elapsed) arrivedAt ??= frame.elapsed;
    if (frame.elapsed > arrivedAt && speed > .1 && departedAt === undefined) departedAt = frame.elapsed;
    if (shots.length && speed > 1) movedAfterFirst = true;
    delete bot.pendingShotTick;
    fire.update(fireRule, bot, frame, dt);
    if (bot.pendingShotTick === tick) {
      assert.ok(speed <= .1, 'all shots occur after a complete stop');
      assert.ok(phase === 'first' || phase === 'burst', 'no firing on approach, moving A-D, or return');
      assert.ok(frame.elapsed < route.pauseUntil, 'no shot beyond the authored pause');
      shots.push({ ...bot.position });
      const key = route.index;
      stops.set(key, (stops.get(key)||0)+1);
    }
  }
  assert.ok(shots.length >= (hold ? 1 : 2), 'fires during available stop windows');
  const arrival = rule.waypoints[rule.peekCombat.at];
  const atArrival = Math.hypot(shots[0].x-arrival.x,shots[0].z-arrival.z)<.001;
  assert.equal(atArrival, hold || firstDraw<.5, 'holding always fires at arrival; AD arrival fire is optional');
  if (hold) {
    assert.ok(shots.every(p => Math.hypot(p.x-arrival.x,p.z-arrival.z)<.001), 'hold mode never leaves its landing point to shoot');
    assert.ok(Math.abs(departedAt-arrivedAt-settings.wait) < 2*dt, 'hold duration follows time in the open');
  } else assert.ok(departedAt-arrivedAt <= .1+dt, 'arrival fire never extends its pause');
  assert.ok(movedAfterFirst, 'moving resumes after a short burst');
  assert.ok([...stops.values()].some(n=>n>3), 'long stops keep firing beyond three shots');
});
