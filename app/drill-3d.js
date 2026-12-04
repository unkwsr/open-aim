// workshop-3d-v1 (2 Dec 2026): the few things a Community Workshop card needs to draw a drill as a small 3D model:
// start spot, bot spots (from drill-plan.js, the same spots the lobby map shows) and, for target scenes, the blocks.
// Map drills get their walls from aim-maps/<map>.layers.bin (tools/workshop-3d/bake-layers.mjs) in the page.
const drillPlan = require("./drill-plan");
const num = (v) => typeof v === "number" && Number.isFinite(v);
const r2 = (v) => Math.round(v * 100) / 100;

function shape(scene) {
  const d = scene && (typeof scene.doc === "string" ? JSON.parse(scene.doc) : scene.doc);
  if (!d) return null;
  let p = null;
  try { p = drillPlan.plan(scene); } catch {}
  const sp = d.playerSpawn && d.playerSpawn.position && num(d.playerSpawn.position.x) ? d.playerSpawn : { position: { x: 0, y: 0, z: 8 }, yaw: 0 };
  const spawn = [r2(sp.position.x), r2(num(sp.position.y) ? sp.position.y : 0), r2(sp.position.z), r2(sp.yaw || 0)];
  // Bot height: the nearest spawner's (map drills have floors at many heights); otherwise the start's.
  const spawners = (d.spawners || []).filter((s) => s && s.position && num(s.position.x) && num(s.position.z));
  const yAt = (x, z) => {
    let best = null, dist = 4;
    for (const s of spawners) { const q = Math.hypot(s.position.x - x, s.position.z - z); if (q < dist) { dist = q; best = s; } }
    return best && num(best.position.y) ? best.position.y : spawn[1];
  };
  const bots = ((p && p.bots) || []).slice(0, 80).map((b) => [r2(b[0][0]), r2(yAt(b[0][0], b[0][1])), r2(b[0][1])]);
  const map = (d.environment && d.environment.map) || null;
  const blocks = map ? [] : (d.blocks || []).filter((b) => b && b.position && b.size && num(b.size.x) && num(b.size.y) && num(b.size.z))
    .slice(0, 400).map((b) => [r2(b.position.x), r2(b.position.y || 0), r2(b.position.z), r2(b.size.x), r2(b.size.y), r2(b.size.z), r2(b.rotationY || 0)]);
  // publish-cover-v1: routes of moving bots (the published card picture draws them; heights there come from the map)
  const routes = ((p && p.bots) || []).filter((b) => b.length > 1).slice(0, 40).map((b) => b.slice(0, 80).map((q) => [r2(q[0]), r2(yAt(q[0], q[1])), r2(q[1])]));
  return { v: 1, map, spawn, bots, blocks, routes };
}

module.exports = { shape };
