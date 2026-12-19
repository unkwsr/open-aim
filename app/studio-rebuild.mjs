// recover-drills-v1 (19 Dec 2026, user): a published drill whose Studio file is gone. The engine reads the scene back
// (aimval-engine.exe --studio-import: start, arena, walls, blocks, bots); finish() adds what the scene only holds in
// pieces, using the Studio's own shapes: floor paint and arrows, the hold dot, arena colors and the round switches.
// Checked on real drills with previews/edit-in-studio/recover.mjs.
import { markBlocks, LOCK_AGENTS, COMPILER } from "./studio/drill.js";
import { arenaColor } from "./studio/arena.js";

const r2 = (v) => Math.round(v * 100) / 100, r3 = (v) => Math.round(v * 1000) / 1000;
const deg = (a) => Math.round(((a * 180) / Math.PI) * 10) / 10;
const near = (a, b, d = 0.006) => Math.abs(a - b) < d;
const isPaint = (b) => b.collidable === false && b.bulletCollidable === false; // markBlocks: no collision at all

// The mark (paint / arrow) that makes these pieces, or null.
function fitMark(pieces, id) {
  const p = pieces[0], upright = near(p.size.z, 0.02, 0.001) && !near(p.size.y, 0.02, 0.001);
  const base = { id, kind: "block", x: p.position.x, y: 0, z: p.position.z, h: 0.02, lift: 0, turn: deg(p.rotationY), color: p.color, surfaceColor: p.color, open: "front" };
  const a = p.rotationY, n = pieces.length;
  if (!upright) {
    const y = r3(p.position.y - 0.01), onFloor = (over) => Math.max(0, r2(y - over));
    const size = (w, d) => ({ w: r2(w), d: r2(d) });
    if (n === 1) return { ...base, y: onFloor(0), shape: "paint", paintShape: p.shape === "cylinder" ? "circle" : "rect", ...size(p.size.x, p.size.z) };
    if (n === 3) {
      // shaft: 0.3 w wide and d - 0.3 w long, its middle half a shaft width behind the arrow's middle
      const th = p.size.x, w = th / 0.3;
      return { ...base, y: onFloor(0.02), shape: "arrow", ...size(w, p.size.z + th), x: r2(p.position.x + (Math.sin(a) * th) / 2), z: r2(p.position.z + (Math.cos(a) * th) / 2) };
    }
    const mid = (k) => pieces.reduce((s, q) => s + q.position[k], 0) / n, x = mid("x"), z = mid("z");
    const rm = pieces.reduce((s, q) => s + Math.hypot(q.position.x - x, q.position.z - z), 0) / n, rw = p.size.z;
    return { ...base, y: onFloor(0), shape: "paint", paintShape: "ring", x: r2(x), z: r2(z), w: r2(2 * rm + rw), d: r2(2 * rm + rw), ringWidth: r2(rw) };
  }
  // On a wall: strips from bottom to top. u = along the wall.
  const u = (q) => (q.position.x - p.position.x) * Math.cos(a) - (q.position.z - p.position.z) * Math.sin(a);
  const box = (list) => ({
    u0: Math.min(...list.map((q) => u(q) - q.size.x / 2)), u1: Math.max(...list.map((q) => u(q) + q.size.x / 2)),
    v0: Math.min(...list.map((q) => q.position.y - q.size.y / 2)), v1: Math.max(...list.map((q) => q.position.y + q.size.y / 2)),
  });
  const want = box(pieces), W = want.u1 - want.u0, H = want.v1 - want.v0;
  const wall = { ...base, wall: true };
  const at = (cu, cv) => ({ x: r3(p.position.x + cu * Math.cos(a)), z: r3(p.position.z - cu * Math.sin(a)), wallHeight: r3(cv) });
  if (n === 1) return { ...wall, shape: "paint", paintShape: "rect", ...at(0, p.position.y), w: r2(W), d: r2(H) };
  // How far a mark's pieces are from the wanted ones, with both boxes put on top of each other.
  const miss = (mark) => {
    const made = markBlocks({ ...mark, x: 0, z: 0, turn: 0, wallHeight: 20 }, "m", 0);
    const L = { u0: Infinity, u1: -Infinity, v0: Infinity, v1: -Infinity };
    for (const q of made) {
      L.u0 = Math.min(L.u0, q.position.x - q.size.x / 2); L.u1 = Math.max(L.u1, q.position.x + q.size.x / 2);
      L.v0 = Math.min(L.v0, q.position.y - q.size.y / 2); L.v1 = Math.max(L.v1, q.position.y + q.size.y / 2);
    }
    const du = (want.u0 + want.u1 - L.u0 - L.u1) / 2, dv = (want.v0 + want.v1 - L.v0 - L.v1) / 2;
    let error = Math.abs(L.u1 - L.u0 - W) + Math.abs(L.v1 - L.v0 - H) + Math.abs(made.length - n) * 0.02;
    // outline: the strips at the same share of the height
    for (let i = 0; i < 24; i++) {
      const t = (i + 0.5) / 24, pick = (list, v, pu, off) => list.reduce((best, q) => {
        if (Math.abs(q.position.y - v) > q.size.y) return best;
        return [Math.min(best[0], pu(q) - q.size.x / 2 + off), Math.max(best[1], pu(q) + q.size.x / 2 + off)];
      }, [Infinity, -Infinity]);
      const A = pick(pieces, want.v0 + t * H, u, 0), B = pick(made, L.v0 + t * (L.v1 - L.v0), (q) => q.position.x, du);
      if (Number.isFinite(A[0]) && Number.isFinite(B[0])) error += (Math.abs(A[0] - B[0]) + Math.abs(A[1] - B[1])) / 6;
    }
    return { error, mark: { ...mark, ...at(du, 20 + dv) } };
  };
  const tries = [];
  if (near(W, H, 0.06)) {
    tries.push(miss({ ...wall, shape: "paint", paintShape: "circle", w: r2(H), d: r2(H) }));
    const rows = new Set(pieces.map((q) => q.position.y)).size, middle = pieces.filter((q) => Math.abs(q.position.y - (want.v0 + want.v1) / 2) < q.size.y);
    if (n > rows) {
      const hgt = H / rows, ci = H / 2 - middle[0].size.x;
      tries.push(miss({ ...wall, shape: "paint", paintShape: "ring", w: r2(H), d: r2(H), ringWidth: r2(H / 2 - Math.hypot(ci, hgt)) }));
    }
  }
  // An arrow at any angle: coarse search, then smaller steps around the best.
  let best = null;
  const arrow = (w, d, angle) => {
    if (w < 0.1 || d < 0.1) return;
    const m = miss({ ...wall, shape: "arrow", w, d, wallAngle: ((angle % 360) + 360) % 360 });
    if (!best || m.error < best.error) best = { ...m, w, d, angle };
  };
  const span = Math.hypot(W, H);
  for (let angle = 0; angle < 360; angle += 15) for (let i = 1; i <= 8; i++) for (let j = 1; j <= 8; j++) arrow((span * i) / 8, (span * j) / 8, angle);
  for (let step = span / 16, turn = 8; step > 0.002; step /= 1.6, turn /= 1.6) {
    for (let again = 0; again < 6; again++) {
      const { w, d, angle, error } = best;
      for (const [x, y, z] of [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1], [1, 1, 0], [-1, -1, 0], [1, -1, 0], [-1, 1, 0]]) arrow(w + x * step, d + y * step, angle + z * turn);
      if (best.error === error) break;
    }
  }
  // The numbers a person sets: whole centimetres and degrees, when they fit as well.
  const { w, d, angle } = best;
  for (const g of [0.1, 0.05, 0.01]) for (const t of [45, 15, 5, 1]) {
    const m = miss({ ...wall, shape: "arrow", w: r2(Math.round(w / g) * g), d: r2(Math.round(d / g) * g), wallAngle: ((Math.round(angle / t) * t) % 360 + 360) % 360 });
    if (m.error < Math.max(best.error * 1.05, 0.04)) { tries.push({ ...m, error: Math.min(m.error, best.error) }); break; }
  }
  tries.push(best);
  const found = tries.reduce((x, y) => (y.error < x.error ? y : x));
  return found.error < 0.4 ? found.mark : null;
}

export function finish(drill, doc) {
  const rules = doc.rules || {}, round = drill.round, blocks = doc.blocks || [], made = /^(block-\d+)(-\d+)?$/;
  // ---- paint and arrows
  const groups = new Map();
  for (const b of blocks) if (isPaint(b)) { const k = made.exec(b.id || "")?.[1] || b.id; groups.set(k, [...(groups.get(k) || []), b]); }
  let lost = 0;
  for (const [k, pieces] of groups) {
    const mark = fitMark(pieces, `blk-again-${k}`);
    if (mark) drill.items.push(mark); else lost += 1;
  }
  // ---- hold dot, with the bot that comes with it (that one has no random time before it comes back)
  const dot = rules.holdDot;
  if (dot) {
    const synced = drill.items.filter((i) => i.kind === "bot" && near(i.backAfter, 0.05)), exact = JSON.stringify([doc.actors, doc.dispatchers]).includes("[0.05,0.05]");
    drill.items.push({
      id: "blk-again-holddot", kind: "block", shape: "holddot", x: dot.x, y: 0, z: dot.z, w: 0.3, d: 0.3, h: 0.02, lift: 0, turn: 0, color: "#ff3b30", open: "front",
      wallHeight: dot.y, holdDeg: dot.deg, holdReady: dot.ready, holdKeep: dot.keep === true, holdWaitMin: dot.wait?.[0] || 0, holdWaitMax: dot.wait?.[1] || 0,
      holdEvery: dot.every === true, holdGreen: dot.green,
      ...(dot.every && exact && synced.length === 1 ? { holdBot: synced[0].id, holdLead: dot.lead > 0 ? r2(dot.lead + 0.05) : 0 } : {}),
    });
  }
  // ---- arena colors that are not the theme's
  const colors = {}, ground = blocks.find((b) => b.id === "ground"), wall = blocks.find((b) => /^arena-/.test(b.id || ""));
  const target = (doc.actors || []).find((a) => a.body?.shape === "sphere" && /^Targets/.test(a.name || ""));
  for (const [key, value] of [["floor", ground?.color], ["seam", ground?.surfaceSeam], ["wall", wall?.color], ["target", target?.color]]) {
    if (/^#[0-9a-f]{6}$/i.test(value || "") && value.toLowerCase() !== arenaColor(drill, key)) colors[key] = value.toLowerCase();
  }
  if (Object.keys(colors).length) drill.arenaColors = { ...drill.arenaColors, ...colors };
  if (ground && !ground.surface) drill.floorSurface = "plain"; // the engine turns Flat into the old grid
  if (wall && !wall.surface) drill.wallSurface = "plain";
  // ---- round switches (compile() in drill.js, the other way around)
  delete round.lockAgent; delete round.lockGun;
  if (LOCK_AGENTS.includes(rules.lockAgent)) round.lockAgent = rules.lockAgent;
  if (rules.buyMenu === false) round.lockGun = true;
  if (rules.trackNoFire) { round.noGun = true; round.trackDamage = rules.trackDamage || 0; }
  if (rules.trackingZones) round.headZones = true;
  if (rules.moveDodge === false) round.dodge = "basic";
  if (rules.moveDodgeAdad === false) round.dodgeAdad = false;
  if (rules.moveDodgeDash === false) round.dodgeDash = false;
  const same = [["adadWindow", "adadWin", 1], ["adadGap", "adadGap", 1], ["adadMiss", "adadMiss", 100], ["adadHeads", "adadHeads", 0], ["dashMaxHits", "dashHits", 1], ["dashLand", "dashLand", 100]];
  for (const [from, to, times] of same) if (rules[from] !== undefined) round[to] = times ? r2(rules[from] * times) : rules[from];
  // ---- waves (doc.waves names each bot's dispatcher)
  const waves = doc.waves, sent = new Map(drill.items.filter((i) => i.importWave).map((i) => [i.importWave, i.id]));
  for (const i of drill.items) {
    if (!i.importWave) continue;
    // its time behind cover, and whether a trading bot is also there when its group starts
    const plan = (doc.dispatchers || []).find((d) => d.id === i.importWave), actor = (doc.actors || []).find((x) => x.id === plan?.routes?.[0]?.templateId);
    const wait = actor?.behaviors?.find((b) => b.kind === "cross")?.interval?.[0];
    if (i.move === "peek" && wait > 0) i.coverWait = wait;
    if (i.tradeOf && (waves?.plans || []).some((q) => (q.bots || []).some((b) => b.d === i.importWave && b.first && b.n > 1))) i.tradeStart = true;
    delete i.importWave;
  }
  if (waves?.plans?.length && sent.size) {
    const list = [];
    waves.plans.forEach((plan, k) => {
      if (plan.pl > 1) return; // the same wave played again
      if (plan.refill !== false || !list.length) {
        list.push({ id: `wave-again-${k}`, name: String(plan.name || "").replace(/ \(play .*\)/, "").replace(/ · group \d+$/, ""), ...(plan.pls > 1 ? { plays: plan.pls } : {}), groups: [] });
      }
      list[list.length - 1].groups.push({ id: `group-again-${k}`, bots: (plan.bots || []).filter((b) => sent.has(b.d)).map((b) => ({ bot: sent.get(b.d), at: b.at || 0 })) });
    });
    const between = waves.plans.find((p) => p.refill === false);
    round.order = "waves";
    round.waves = {
      first: waves.first ?? 1, pause: waves.gap?.[0] ?? 2, groupPause: between?.gap ?? 0.5, hp: waves.hp !== false,
      ...(waves.hpAmount ? { hpAmount: waves.hpAmount } : {}), ammo: waves.ammo !== false, repeat: !waves.count, waves: list,
    };
  }
  drill.compiled = COMPILER; // nothing to bring up to date from older Studio versions
  return { drill, lost };
}
