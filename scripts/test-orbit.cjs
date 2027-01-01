const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { transform } = require('../tools/patch-arc-facing.cjs');

const near = (actual, expected, tolerance = 1e-8) => assert.ok(Math.abs(actual - expected) < tolerance, `${actual} != ${expected}`);

test('orbit geometry follows the circle and reverses along partial arcs without a closing chord', async () => {
  const { orbitPlan, orbitCenter } = await import('../app/studio/orbit.js');
  for (const radius of [.5, 4, 30]) for (const degrees of [1, 90, 180, 270, 360]) for (const clockwise of [false, true]) {
    const bot = { x: 5, y: 2, z: -8, orbitRadius: radius, orbitArc: degrees, orbitStart: 37, orbitClockwise: clockwise };
    const p = orbitPlan(bot), center = orbitCenter(bot);
    near(p.pts[0].x, bot.x); near(p.pts[0].z, bot.z);
    assert.equal(p.loop, true);
    for (let i = 0; i < p.pts.length; i++) {
      const q = p.pts[i], next = p.pts[(i + 1) % p.pts.length];
      near(Math.hypot(q.x - center.x, q.z - center.z), radius);
      assert.ok(Math.hypot(next.x-q.x,next.z-q.z) <= .251, 'no straight shortcut across the arc');
    }
    if (degrees < 360) {
      assert.equal(p.pts.length, p.arc.steps * 2);
      for (let i = 1; i < p.arc.steps; i++) assert.deepEqual(p.pts[i], p.pts[p.pts.length-i]);
      assert.equal(p.pts.filter(q => q.wait).length, 2, 'only arc endpoints stop');
    } else assert.equal(p.pts.filter(q => q.wait).length, 0, 'full circle never stops at a seam');
  }
});

test('orbit compilation supports spawners, trades, triggers and random spots with restart on death', async () => {
  const { newBot, newDrill, compile, normalize } = await import('../app/studio/drill.js');
  for (const order of ['together', 'inOrder', 'random', 'waves']) for (const facing of ['player','tangent']) {
    for (const mode of ['plain','spots','trade','trigger']) {
      const drill = newDrill(), bot = newBot('orbit', { x: 5, y: 0, z: -8 });
      drill.round.order = order; bot.orbitArc = 180; bot.orbitFacing = facing;
      if (mode === 'spots') bot.spots = [{ x: -5, y: 0, z: -8 }];
      if (mode === 'trade') { const target = newBot('still', { x: 0, y: 0, z: -4 }); drill.items.push(target); bot.tradeOf = target.id; }
      if (mode === 'trigger') bot.trigger = { a: { x: -2, z: 0 }, b: { x: 2, z: 0 } };
      drill.items.push(bot); normalize(drill);
      const { doc } = compile(drill), actors = doc.actors.filter(a => a.behaviors.some(b=>b.arc));
      assert.ok(actors.length);
      for (const actor of actors) {
        const pathRule = actor.behaviors.find(b => b.arc);
        assert.equal(pathRule.kind, 'path'); assert.equal(pathRule.loop, true);
        assert.equal(pathRule.arc.facing, facing);
        assert.equal(!!pathRule.facePlayer, facing === 'player');
        assert.equal(actor.behaviors.find(b=>b.kind==='respawn').mode, mode === 'trade' ? 'never' : 'reSpawner');
        for (const route of (doc.dispatchers || []).flatMap(d=>d.routes).filter(r=>r.templateId===actor.id)) {
          assert.equal(route.point, true, 'dispatchers must be able to spawn looping paths');
          assert.deepEqual(route.at, pathRule.waypoints[0]);
        }
      }
    }
  }
});

test('tangent facing stays perpendicular to radius and reverses at arc endpoints', async () => {
  const { orbitPlan } = await import('../app/studio/orbit.js');
  const { applyArcFacing } = await import('../app/site/local/arc-facing.mjs');
  for (const clockwise of [true,false]) for (const degrees of [180,360]) {
    const p=orbitPlan({x:4,z:0,orbitFacing:'tangent',orbitClockwise:clockwise,orbitArc:degrees});
    const rule={arc:p.arc,waypoints:p.pts};
    for(const index of [1,p.arc.steps,p.arc.steps+1]) {
      const position=p.pts[index%p.pts.length], bot={position,offset:{x:0,z:0},behavior:{path:{index}}};
      applyArcFacing(rule,bot);
      near(Math.sin(bot.facingYaw)*position.x+Math.cos(bot.facingYaw)*position.z,0);
      const direction=p.arc.direction*(degrees<360&&index>p.arc.steps?-1:1);
      near(Math.cos(bot.facingYaw)*position.x-Math.sin(bot.facingYaw)*position.z,4*direction);
    }
  }
});

test('game renderer applies tangent facing alongside player-facing and fixed-facing bots', async () => {
  const { newDrill, newBot, compile } = await import('../app/studio/drill.js');
  const { applyArcFacing } = await import('../app/site/local/arc-facing.mjs');
  const file=path.join(__dirname,'../app/site/next/js/CnrSARj_.js'), source=fs.readFileSync(file,'utf8');
  assert.equal(transform(source),source);
  assert.equal(source,fs.readFileSync(path.join(__dirname,'../app/site/_assets/r20261021-1/next/js/CnrSARj_.js'),'utf8'));
  const drill=newDrill();drill.round.order='together';
  for(const facing of ['player','tangent']) {const b=newBot('orbit',{x:4,y:0,z:0});b.orbitFacing=facing;drill.items.push(b);}
  const bA=new Map(compile(drill).doc.actors.map(a=>[a.id,a]));
  const at=source.indexOf('aimLiveFacing=new Set(');
  const aimLiveFacing=vm.runInNewContext(source.slice(at+'aimLiveFacing='.length,source.indexOf(',lB=',at)),{bA});
  const iA=[...bA.values()].map(a=>({templateId:a.id,position:{x:4,y:0,z:0},behavior:{path:{index:1}}}));
  const start=source.indexOf('if(lB.size>0||aimLiveFacing.size>0)'), code=source.slice(start,source.indexOf('if(!__aimHdW)',start));
  const scope={iA,bA,aimLiveFacing,aimApplyArcFacing:applyArcFacing,lB:new Set(),A:{rules:{}},n:{position:{x:8,y:0,z:0}},
    bE:(p,x,z)=>Math.atan2(x-p.x,z-p.z),aimBotPitchStep(){},OA:n=>n.position,a:{}};
  vm.runInNewContext(code,scope);
  near(iA[0].facingYaw,Math.PI/2);near(iA[1].facingYaw,0);
});
