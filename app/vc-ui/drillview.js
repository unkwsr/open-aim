// vc-ui drillview: what a drill IS, for every screen that lists drills (Drills browser, Career, Ranked, Target
// Workshop, the Creator). Two parts, both read-only:
//   window.__vcDrill.plan(code)            the drill's layout: bots, routes, player starts, blocks, seconds, weapon
//   window.__vcDrill.mount(canvas, code)   draws that layout as a cut-out of the map (iso slab, bots as pins)
//   window.__vcDrill.record(codes)         your stored runs of a drill: best, last, trend (al-workshop-runs-v1)
// Data: /api/local/drill-plan (drill-plan.js), aim-maps/<map>.minimap.{json,png}. One shared scratch canvas; a drawing costs
// a dozen drawImage calls. Pictures are only made for canvases near the screen, and nothing draws during a round.
(() => {
  if (window.__vcDrill) return;
  const playing = () => !!document.pointerLockElement || !!document.body?.classList.contains("al-training-active");
  const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches || document.documentElement.getAttribute("data-vc-motion") === "off";

  // ---- your runs ----
  let raw = null, readAt = -1, runs = [], byCode = new Map();
  function allRuns(fresh) {
    const now = performance.now();
    if (fresh !== true && now - readAt < 250) return runs;
    readAt = now;
    let text = "[]";
    try { text = localStorage.getItem("al-workshop-runs-v1") || "[]"; } catch {}
    if (text === raw) return runs;
    raw = text; runs = []; byCode = new Map();
    try { runs = JSON.parse(text).filter((r) => r && r.shareCode && !r.deletedAt && Number.isFinite(r.createdAt)); } catch { runs = []; }
    runs.sort((a, b) => a.createdAt - b.createdAt);
    for (const r of runs) { const l = byCode.get(r.shareCode); if (l) l.push(r); else byCode.set(r.shareCode, [r]); }
    return runs;
  }
  // Same rule as the game: "moment" drills are timed (only a cleared run counts, less is better), all others score.
  const timed = (r) => r?.type === "moment";
  const valueOf = (r) => (timed(r) ? (r.end === "cleared" && Number.isFinite(r.seconds) ? r.seconds : null) : Number.isFinite(r.score) ? r.score : null);
  const say = (v, isTime) => (v == null ? "—" : isTime ? v.toFixed(2) + " s" : Math.round(v).toLocaleString("en-US"));
  function record(codes) {
    allRuns();
    const list = [].concat(codes || []).flatMap((c) => byCode.get(c) || []);
    if (!list.length) return null;
    if (codes.length > 1) list.sort((a, b) => a.createdAt - b.createdAt);
    const isTime = timed(list[list.length - 1]), scored = list.filter((r) => timed(r) === isTime && valueOf(r) != null);
    const values = scored.map(valueOf), best = values.length ? (isTime ? Math.min(...values) : Math.max(...values)) : null;
    const last = list[list.length - 1], lv = valueOf(last), prev = values.length > 1 ? values[values.length - 2] : null;
    // share of your best, better is always more: 1 = your best
    const share = (v) => (best == null || v == null || !(v > 0) || !(best > 0) ? 0 : isTime ? best / v : v / best);
    return { n: list.length, best, last: lv, lastAt: last.createdAt, end: last.end, isTime, values, share, runs: list,
      delta: lv != null && prev ? (isTime ? (prev - lv) / prev : (lv - prev) / prev) * 100 : null, bestText: say(best, isTime), lastText: say(lv, isTime) };
  }
  function ago(at) {
    const day = (t) => { const d = new Date(t); return new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime(); };
    const n = Math.round((day(Date.now()) - day(at)) / 864e5);
    return n <= 0 ? "today" : n === 1 ? "yesterday" : n < 14 ? `${n} days ago` : n < 60 ? `${Math.round(n / 7)} weeks ago` : `${Math.round(n / 30)} months ago`;
  }

  // ---- layout data ----
  const plans = new Map(), maps = new Map();
  const getJson = async (url) => { const r = await fetch(url); if (!r.ok) throw new Error("HTTP " + r.status); return r.json(); };
  function mapInfo(map) {
    if (!maps.has(map)) maps.set(map, (async () => {
      const info = await getJson(`/aim-maps/${map}.minimap.json`);
      const img = new Image();
      img.src = `/aim-maps/${map}.minimap.png`;
      await img.decode();
      return { img, t: info.transform, callouts: (info.callouts || []).map((c) => ({ x: c.x, z: c.z, name: String(c.name || "").replace(/\s+[–-]\s+/g, " ") })) };
    })().catch(() => null));
    return maps.get(map);
  }
  // A community drill that isn't on this PC: main.js reads its layout once and keeps it (drill-3d.js, the Workshop's 3D cards).
  function fromModel(d) {
    if (!d?.spawn) return null;
    const starts = [[d.spawn[0], d.spawn[2], d.spawn[3] || 0]], routes = (d.routes || []).map((r) => r.map((q) => [q[0], q[2]]));
    const moving = new Set(routes.map((r) => r[0].join())), bots = [...routes, ...(d.bots || []).map((b) => [[b[0], b[2]]]).filter((b) => !moving.has(b[0].join()))];
    const ground = (d.blocks || []).filter((b) => b[4] < 1 && b[3] * b[5] > 60).sort((a, b) => b[3] * b[5] - a[3] * a[5])[0];
    const boxes = (d.blocks || []).filter((b) => b !== ground && b[1] + b[4] / 2 > 0.6 && b[1] - b[4] / 2 < 1.9 && !(b[3] > 30 && b[5] > 30)).map((b) => [b[0], b[2], b[3], b[5], b[6] || 0]);
    const floor = ground ? [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([i, k]) => [ground[0] + (i * ground[3]) / 2, ground[2] + (k * ground[5]) / 2]) : [];
    return { map: d.map || null, bots, starts, boxes, floor, people: true, count: bots.length, spots: bots.length, moving: !!routes.length, seconds: null, weapon: null };
  }
  function plan(code, version) {
    if (!plans.has(code)) plans.set(code, (async () => {
      let p = await getJson(`/api/local/drill-plan?code=${encodeURIComponent(code)}`).catch(() => null);
      if ((!p || p.error) && /^[a-f0-9]{16}$/i.test(code)) p = fromModel(await getJson(`/api/local/drill-3d?code=${code}&v=${encodeURIComponent(version || 1)}`));
      return p && !p.error ? dress(p) : null;
    })().catch(() => null));
    return plans.get(code);
  }
  // Adds the map's picture and the named places a layout touches.
  async function dress(p) {
      const m = p.map ? await mapInfo(p.map) : null;
      if (p.map && !m) return null;
      p.mapInfo = m;
      if (m?.callouts.length) { // the named places the drill touches: where you start, then where the bots are, nearest first
        const near = ([x, z], max) => { let b = null, bd = max; for (const c of m.callouts) { const d = Math.hypot(c.x - x, c.z - z); if (d < bd) { bd = d; b = c; } } return b; };
        const s = p.starts[0], sc = s && near(s, 30), count = new Map();
        for (const b of p.bots) { const c = near(b[0], 26); if (c) count.set(c, (count.get(c) || 0) + 1); }
        p.from = sc?.name || "";
        p.places = [...count].sort((a, b) => (s ? Math.hypot(a[0].x - s[0], a[0].z - s[1]) - Math.hypot(b[0].x - s[0], b[0].z - s[1]) : 0)).map(([c, n]) => ({ name: c.name, n, x: c.x, z: c.z }));
      }
      return p;
  }

  // ---- drawing ----
  const scratch = document.createElement("canvas"), sx = scratch.getContext("2d");
  const PAL = { side: "#05090e", edge: "rgba(255,255,255,.0)", top: "rgba(34,58,84,.62)", bot: "#ff4655", start: "#ffffff" };
  /** World -> canvas for one drawing. flat 0 = iso slab, 1 = straight from above. */
  function camera(p, W, H, o) {
    const pts = [...p.bots.flat(), ...p.starts.map((s) => [s[0], s[1]]), ...(p.floor || [])];
    for (const b of p.boxes) { const r = Math.min(20, Math.hypot(b[2], b[3]) / 2); pts.push([b[0] - r, b[1] - r], [b[0] + r, b[1] + r]); }
    if (!pts.length) return null;
    // Turn the drill so that you start at the bottom left and look up right, whatever its place on the map.
    const s = p.starts[0], mid = p.bots.length ? p.bots.reduce((a, b) => [a[0] + b[0][0] / p.bots.length, a[1] + b[0][1] / p.bots.length], [0, 0]) : pts[0];
    const way = s ? Math.atan2(mid[1] - s[1], mid[0] - s[0]) : 0, turn = (o.turn ?? -0.62) - way + (o.spin || 0), flat = o.flat || 0;
    const tilt = 0.6 + 0.4 * flat, c = Math.cos(turn), n = Math.sin(turn), rot = ([x, z]) => [x * c - z * n, (x * n + z * c) * tilt];
    let x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    for (const q of pts) { const [x, y] = rot(q); x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
    const m = o.pad ?? 7, k = Math.min((W * (o.fw ?? 0.86)) / (x1 - x0 + m * 2), (H * (o.fh ?? 0.8)) / (y1 - y0 + m * 2), H / (p.map ? 26 : 9));
    const ox = W * (o.cx ?? 0.5) - ((x0 + x1) / 2) * k, oy = H * (o.cy ?? 0.53) - ((y0 + y1) / 2) * k;
    return { k, c, n, tilt, at: ([x, z]) => { const q = rot([x, z]); return [q[0] * k + ox, q[1] * k + oy]; }, m: [c * k, n * k * tilt, -n * k, c * k * tilt, ox, oy] };
  }
  // The rest of the map fades out around the drill, so the part you play stands out.
  function fade(g, cam, p, W, H, dpr, o) {
    if (!p.mapInfo) return;
    const cx = W * (o.cx ?? 0.5), cy = H * (o.cy ?? 0.53), r = Math.min(W * 0.62, Math.max(H * 0.62, W * (o.fw ?? 0.86) * 0.6)) * (o.reach ?? 1);
    g.setTransform(dpr, 0, 0, dpr * 0.8, 0, dpr * cy * 0.2);
    const q = g.createRadialGradient(cx, cy, r * 0.45, cx, cy, r);
    q.addColorStop(0, "#000"); q.addColorStop(1, `rgba(0,0,0,${o.rest ?? 0.16})`);
    g.globalCompositeOperation = "destination-in"; g.fillStyle = q; g.fillRect(-W, -H, W * 3, H * 4);
  }
  function slab(ctx, p, cam, W, H, dpr, o) {
    const up = Math.max(3, cam.k * 1.15) * (1 - (o.flat || 0) * 0.7), m = p.mapInfo;
    const begin = () => { if (scratch.width !== ctx.canvas.width || scratch.height !== ctx.canvas.height) { scratch.width = ctx.canvas.width; scratch.height = ctx.canvas.height; } sx.setTransform(1, 0, 0, 1, 0, 0); sx.globalCompositeOperation = "source-over"; sx.clearRect(0, 0, scratch.width, scratch.height); };
    const shape = (g, dy) => {
      if (m) {
        const w = m.img.naturalWidth, h = m.img.naturalHeight, t = m.t; // picture pixels -> world metres -> canvas
        const ax = 1 / (t.scaleU * w), az = 1 / (t.scaleV * h), bx = -t.offsetU / t.scaleU, bz = -t.offsetV / t.scaleV, [a, b, c, d, e, f] = cam.m;
        g.setTransform(dpr * a * ax, dpr * b * ax, dpr * c * az, dpr * d * az, dpr * (a * bx + c * bz + e), dpr * (b * bx + d * bz + f + dy));
        g.drawImage(m.img, 0, 0);
      } else {
        g.setTransform(dpr, 0, 0, dpr, 0, dy * dpr);
        g.fillStyle = "#6f7680"; g.beginPath();
        (p.floor || []).forEach((q, i) => { const [x, y] = cam.at(q); i ? g.lineTo(x, y) : g.moveTo(x, y); });
        g.closePath(); g.fill();
      }
    };
    const blit = () => { ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.drawImage(scratch, 0, 0); };
    const tint = (c, op) => { sx.setTransform(1, 0, 0, 1, 0, 0); sx.globalCompositeOperation = op; sx.fillStyle = c; sx.fillRect(0, 0, scratch.width, scratch.height); };
    begin(); const steps = Math.max(2, Math.ceil(up / 2)); for (let i = steps; i > 0; i--) shape(sx, (up * i) / steps); tint(PAL.side, "source-in"); fade(sx, cam, p, W, H, dpr, o); blit();
    begin(); shape(sx, 0); tint(PAL.top, "source-atop"); fade(sx, cam, p, W, H, dpr, o); blit();
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    // Rooms built from blocks: low walls and crates, far ones first
    const box = (b) => { const c = Math.cos(b[4]), s = Math.sin(b[4]); return [[-1, -1], [1, -1], [1, 1], [-1, 1]].map(([i, j]) => { const lx = (i * b[2]) / 2, lz = (j * b[3]) / 2; return cam.at([b[0] + lx * c + lz * s, b[1] - lx * s + lz * c]); }); };
    const poly = (pts, fill, stroke) => { ctx.beginPath(); pts.forEach((q, i) => (i ? ctx.lineTo(q[0], q[1]) : ctx.moveTo(q[0], q[1]))); ctx.closePath(); if (fill) { ctx.fillStyle = fill; ctx.fill(); } if (stroke) { ctx.strokeStyle = stroke; ctx.lineWidth = 1; ctx.stroke(); } };
    const tall = Math.min(H * 0.08, cam.k * 1.6) * (1 - (o.flat || 0) * 0.8);
    for (const b of p.boxes.map((b) => [b, box(b)]).sort((q, r) => Math.max(...q[1].map((v) => v[1])) - Math.max(...r[1].map((v) => v[1])))) {
      const base = b[1], top = base.map((q) => [q[0], q[1] - tall]);
      for (let i = 0; i < 4; i++) { const j = (i + 1) % 4; poly([base[i], base[j], top[j], top[i]], i % 2 ? "#1c2834" : "#141e28"); }
      poly(top, "#3a4a5a", "rgba(236,232,225,.16)");
    }
  }
  function people(ctx, p, cam, W, H, o) {
    const flat = o.flat || 0, grow = o.grow ?? 1, u = o.unit ?? Math.max(3.2, Math.min(8, H / 46)), order = p.bots.map((b, i) => [cam.at(b[0]), b, i]).sort((a, b) => a[0][1] - b[0][1]);
    // your line of sight: a soft wedge from the start towards the drill
    for (const s of p.starts.slice(0, 1)) {
      const [x, y] = cam.at(s), dir = [-Math.sin(s[2]), -Math.cos(s[2])], far = Math.min(16, (H * 0.5) / cam.k), wedge = [-0.45, -0.2, 0, 0.2, 0.45].map((a) => cam.at([s[0] + (dir[0] * Math.cos(a) - dir[1] * Math.sin(a)) * far, s[1] + (dir[0] * Math.sin(a) + dir[1] * Math.cos(a)) * far]));
      const g = ctx.createRadialGradient(x, y, 0, x, y, far * cam.k); g.addColorStop(0, "rgba(236,232,225,.34)"); g.addColorStop(1, "rgba(236,232,225,0)");
      ctx.fillStyle = g; ctx.beginPath(); ctx.moveTo(x, y); for (const q of wedge) ctx.lineTo(q[0], q[1]); ctx.closePath(); ctx.fill();
    }
    ctx.lineJoin = ctx.lineCap = "round";
    for (const [, b] of order) if (b.length > 1) { ctx.beginPath(); b.forEach((q, i) => { const [x, y] = cam.at(q); i ? ctx.lineTo(x, y) : ctx.moveTo(x, y); }); ctx.strokeStyle = `rgba(255,70,85,${p.spots > 24 ? 0.3 : 0.6})`; ctx.lineWidth = Math.max(1, u * 0.32); ctx.stroke(); }
    const many = p.bots.length > 40 ? 0.62 : p.bots.length > 22 ? 0.8 : 1, r = u * many;
    for (const [[x, y]] of order) {
      if (!p.people) { ctx.fillStyle = "rgba(5,9,14,.5)"; ctx.beginPath(); ctx.ellipse(x, y, r, r * 0.45, 0, 0, 7); ctx.fill(); ctx.fillStyle = PAL.bot; ctx.beginPath(); ctx.arc(x, y - r * 1.4 * (1 - flat), r * grow, 0, 7); ctx.fill(); continue; }
      const h = r * 3.3 * (1 - flat) * grow;
      ctx.fillStyle = "rgba(255,70,85,.28)"; ctx.beginPath(); ctx.ellipse(x, y, r * 1.5, Math.max(0, r * (0.75 + flat * 0.75)), 0, 0, 7); ctx.fill();
      if (h > 1) { ctx.fillStyle = "#c22b3a"; ctx.beginPath(); ctx.moveTo(x - r * 0.62, y); ctx.lineTo(x - r * 0.62, y - h); ctx.lineTo(x + r * 0.62, y - h); ctx.lineTo(x + r * 0.62, y); ctx.ellipse(x, y, r * 0.62, r * 0.3, 0, 0, Math.PI); ctx.fill(); }
      ctx.fillStyle = PAL.bot; ctx.beginPath(); ctx.arc(x, y - h, r * (0.92 - flat * 0.1), 0, 7); ctx.fill();
      if (h > 6) { ctx.fillStyle = "rgba(255,255,255,.35)"; ctx.beginPath(); ctx.arc(x - r * 0.25, y - h - r * 0.28, r * 0.26, 0, 7); ctx.fill(); }
    }
    for (const s of p.starts) {
      const a = cam.at(s), b = cam.at([s[0] - Math.sin(s[2]), s[1] - Math.cos(s[2])]), ang = Math.atan2(b[1] - a[1], b[0] - a[0]) + Math.PI / 2, q = u * 1.9 * (p.starts.length > 3 ? 0.75 : 1);
      ctx.save(); ctx.translate(a[0], a[1]); ctx.scale(1, 0.7 + flat * 0.3); ctx.rotate(ang); ctx.beginPath(); ctx.moveTo(0, -q); ctx.lineTo(q * 0.78, q * 0.78); ctx.lineTo(0, q * 0.36); ctx.lineTo(-q * 0.78, q * 0.78); ctx.closePath();
      ctx.shadowColor = "rgba(0,0,0,.6)"; ctx.shadowBlur = 6; ctx.fillStyle = PAL.start; ctx.fill(); ctx.restore();
    }
  }
  // A target drill as you face it: the part of the wall targets come up on, its grid if it has one, and one set of targets at
  // their real size against it. flat 0 -> 1 (the pointer on a card) swaps that set for the next one.
  function wall(ctx, p, W, H, o) {
    const f = p.field, k = Math.min((W * (o.fw ?? 0.86) * 0.86) / (f.w + f.r * 2), (H * (o.fh ?? 0.8) * 0.9) / (f.h + f.r * 2)), cx = W * (o.cx ?? 0.5), cy = H * (o.cy ?? 0.53) - H * 0.02, at = (x, y) => [cx + x * k, cy - y * k];
    const w = f.w * k + f.r * 2 * k, h = f.h * k + f.r * 2 * k, r = Math.max(f.r * k, H * 0.016), g = ctx.createLinearGradient(0, cy - h / 2, 0, cy + h / 2);
    g.addColorStop(0, "rgba(12,19,28,.5)"); g.addColorStop(1, "rgba(12,19,28,.82)");
    ctx.fillStyle = g; ctx.fillRect(cx - w / 2 - 6, cy - h / 2 - 6, w + 12, h + 12);
    const spots = [];
    if (f.cols && f.rows) {
      for (let i = 0; i < f.cols; i++) for (let j = 0; j < f.rows; j++) spots.push([f.cols > 1 ? (i / (f.cols - 1) - 0.5) * f.w : 0, f.rows > 1 ? (j / (f.rows - 1) - 0.5) * f.h : 0]);
      ctx.fillStyle = "rgba(236,232,225,.2)"; for (const q of spots) { const [x, y] = at(q[0], q[1]); ctx.beginPath(); ctx.arc(x, y, Math.max(1.5, r * 0.2), 0, 7); ctx.fill(); }
    }
    let seed = 0; for (const c of `${f.x}${f.y}${f.w}${f.h}${f.alive}`) seed = (seed * 31 + c.charCodeAt(0)) >>> 0;
    const rnd = () => ((seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0) / 4294967296), sets = [[], []];
    for (const set of sets) for (let n = 0, tries = 0; n < Math.min(f.alive, 24) && tries < 400; tries++) {
      const q = spots.length ? spots[Math.floor(rnd() * spots.length)] : [(rnd() - 0.5) * f.w, (rnd() - 0.5) * f.h], gap = Math.max(f.r * 2.4, tries < 200 ? Math.min(f.w, f.h) * 0.22 : 0);
      if ([...sets[0], ...set].some((v) => Math.hypot(v[0] - q[0], v[1] - q[1]) < (sets[0].includes(v) && set !== sets[0] ? f.r : gap))) continue;
      set.push([q[0], q[1], f.shrinks ? 0.35 + rnd() * 0.65 : 1]); n++;
    }
    const t = o.flat || 0;
    sets.forEach((set, i) => { const grow = i ? Math.max(0, t * 2 - 1) : Math.max(0, 1 - t * 2); if (grow > 0) for (const [x0, y0, sc] of set) {
      const [x, y] = at(x0, y0), q = r * sc * grow; ctx.fillStyle = "rgba(255,70,85,.2)"; ctx.beginPath(); ctx.arc(x, y, q * 1.5 + 2, 0, 7); ctx.fill();
      const b = ctx.createRadialGradient(x - q * 0.35, y - q * 0.4, q * 0.1, x, y, q); b.addColorStop(0, "#ff8a93"); b.addColorStop(0.45, "#ff4655"); b.addColorStop(1, "#c92838"); ctx.fillStyle = b; ctx.beginPath(); ctx.arc(x, y, q, 0, 7); ctx.fill();
    } });
    ctx.strokeStyle = "#fff"; ctx.lineWidth = Math.max(1.5, H / 130); const c = Math.max(4, H / 40); // you aim at the middle when the round starts
    ctx.beginPath(); ctx.moveTo(cx - c, cy); ctx.lineTo(cx - c * 0.3, cy); ctx.moveTo(cx + c * 0.3, cy); ctx.lineTo(cx + c, cy); ctx.moveTo(cx, cy - c); ctx.lineTo(cx, cy - c * 0.3); ctx.moveTo(cx, cy + c * 0.3); ctx.lineTo(cx, cy + c); ctx.stroke();
    return { at: () => [-1, -1] };
  }
  /** Draws a plan into a canvas (its CSS size). Returns the camera, so callers can place labels. */
  function draw(canvas, p, o = {}) {
    const W = canvas.clientWidth, H = canvas.clientHeight;
    if (!W || !H || !p) return null;
    const dpr = Math.min(2, window.devicePixelRatio || 1), cw = Math.round(W * dpr), ch = Math.round(H * dpr);
    if (canvas.width !== cw || canvas.height !== ch) { canvas.width = cw; canvas.height = ch; }
    const ctx = canvas.getContext("2d");
    ctx.setTransform(1, 0, 0, 1, 0, 0); ctx.clearRect(0, 0, cw, ch);
    if (p.field) { ctx.setTransform(dpr, 0, 0, dpr, 0, 0); return wall(ctx, p, W, H, o); }
    const cam = camera(p, W, H, o);
    if (!cam) return null;
    slab(ctx, p, cam, W, H, dpr, o);
    ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    people(ctx, p, cam, W, H, o);
    return cam;
  }

  // ---- canvases in lists: drawn when near the screen, a few per frame, freed when far away ----
  const live = new Map(), queue = new Set();
  let ticking = 0;
  const pump = () => {
    ticking = 0;
    if (playing()) return;
    const t0 = performance.now();
    for (const c of queue) { queue.delete(c); const e = live.get(c); if (e?.p && c.isConnected) { draw(c, e.p, e.o); c.dataset.on = "1"; } if (performance.now() - t0 > 7) break; }
    if (queue.size) ticking = requestAnimationFrame(pump);
  };
  const ask = (c) => { queue.add(c); if (!ticking) ticking = requestAnimationFrame(pump); };
  const io = "IntersectionObserver" in window ? new IntersectionObserver((list) => {
    for (const it of list) {
      const c = it.target, e = live.get(c);
      if (!e) continue;
      if (!c.isConnected) { live.delete(c); io.unobserve(c); continue; }
      if (it.isIntersecting) load(c, e); else if (c.dataset.on) { c.width = c.height = 1; delete c.dataset.on; }
    }
  }, { rootMargin: "300px 0px" }) : null;
  async function load(c, e) {
    if (e.p === undefined) { e.p = await (e.o.layout ? dress(e.o.layout).catch(() => null) : plan(e.code, e.o.version)); if (live.get(c) !== e) return; e.ready?.(e.p); if (!e.p) c.dataset.none = "1"; }
    if (e.p) ask(c);
  }
  function mount(canvas, code, o = {}, ready) {
    const e = { code, o, ready, p: undefined };
    live.set(canvas, e);
    if (io) io.observe(canvas); else load(canvas, e);
    if (live.size > 400) for (const c of live.keys()) if (!c.isConnected) { live.delete(c); io?.unobserve(c); }
  }
  // Pointer on a card: the model opens up to the plan from above; it folds back when the pointer leaves.
  function open(canvas, on) {
    const e = live.get(canvas);
    if (!e?.p || playing()) return;
    cancelAnimationFrame(e.raf);
    const from = e.o.flat || 0, to = on ? 1 : 0, t0 = performance.now();
    if (still()) { e.o.flat = to; draw(canvas, e.p, e.o); return; }
    const step = (t) => { const k = Math.max(0, Math.min(1, (t - t0) / 320)), q = 1 - Math.pow(1 - k, 3); e.o.flat = from + (to - from) * q; if (canvas.isConnected && !playing()) draw(canvas, e.p, e.o); if (k < 1) e.raf = requestAnimationFrame(step); };
    e.raf = requestAnimationFrame(step);
  }
  let rs = 0;
  addEventListener("resize", () => { clearTimeout(rs); rs = setTimeout(() => { for (const c of live.keys()) if (c.dataset.on) ask(c); }, 160); });

  // ---- progress over runs, as markup: every run a point, your best so far as a gold line, the pointer reads out a run ----
  const esc = (v) => String(v ?? "").replace(/[&<>"]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" })[c]);
  const day = (t) => new Date(t).toLocaleDateString("en-GB", { day: "numeric", month: "short" });
  function chart(r, max = 60) {
    const all = (r?.runs || []).filter((x) => timed(x) === r.isTime && valueOf(x) != null), list = all.slice(-max);
    if (list.length < 2) return "";
    let top = null; // best before the runs shown
    for (const x of all.slice(0, all.length - list.length)) { const v = valueOf(x); if (top == null || (r.isTime ? v < top : v > top)) top = v; }
    const vs = list.map(valueOf), lo = Math.min(...vs, ...(top == null ? [] : [top])), hi = Math.max(...vs, ...(top == null ? [] : [top])), span = hi - lo || hi || 1;
    const X = (i) => 1.2 + (i / (list.length - 1)) * 97.6, Y = (v) => { const k = (v - lo) / span; return 10 + (r.isTime ? k : 1 - k) * 74; };
    let line = "", steps = "", dots = "", bestAt = -1;
    list.forEach((x, i) => {
      const v = vs[i], pb = top == null || (r.isTime ? v < top : v > top), y = Y(v);
      if (i && top != null) steps += ` L${X(i).toFixed(2)},${Y(top).toFixed(2)}`; else if (top != null) steps = `M${X(0)},${Y(top).toFixed(2)}`;
      if (pb) { top = v; bestAt = i; steps += `${steps ? " L" : "M"}${X(i).toFixed(2)},${y.toFixed(2)}`; }
      line += `${i ? " L" : "M"}${X(i).toFixed(2)},${y.toFixed(2)}`;
      dots += `<i class="${pb ? "is-pb" : ""}${i === list.length - 1 ? " is-last" : ""}${X(i) > 80 ? " is-r" : X(i) < 20 ? " is-l" : ""}" style="left:${X(i).toFixed(2)}%;top:${y.toFixed(2)}%" data-tip="${esc(say(v, r.isTime))} · ${esc(day(x.createdAt))}${x.accuracy != null && Number.isFinite(x.accuracy) ? " · " + Math.round(x.accuracy) + "%" : ""}"></i>`;
    });
    const mid = list[Math.floor((list.length - 1) / 2)];
    return `<div class="vcd-chart" role="img" aria-label="${esc(`Your last ${list.length} runs, best ${r.bestText}, last ${r.lastText}`)}"><div class="vcd-plot"><svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><path class="vcd-area" d="${line} L${X(list.length - 1)},100 L${X(0)},100 Z"/><path class="vcd-line" d="${line}"/><path class="vcd-best" d="${steps}"/></svg>${dots}
      ${bestAt >= 0 ? `<b class="vcd-tag${X(bestAt) > 80 ? " is-r" : X(bestAt) < 12 ? " is-l" : ""}" style="left:${X(bestAt).toFixed(2)}%;top:${Y(vs[bestAt]).toFixed(2)}%">${esc(say(vs[bestAt], r.isTime))}</b>` : ""}</div>
      <span class="vcd-x"><em>${esc(day(list[0].createdAt))}</em>${list.length > 4 ? `<em>${esc(day(mid.createdAt))}</em>` : ""}<em>${esc(day(list[list.length - 1].createdAt))}</em></span></div>`;
  }
  /** Your last runs against your best as small bars (markup). */
  const barsHtml = (r, max = 10) => `<span class="vcd-bars" title="Your last runs, against your best">${r.values.slice(-max).map((v) => `<i class="${v === r.best ? "is-best" : ""}" style="--h:${Math.max(12, Math.round((r.share(v) - 0.5) * 200))}%"></i>`).join("")}</span>`;
  const deltaHtml = (r) => (r.delta == null || Math.abs(r.delta) < 0.05 ? "" : `<em class="vcd-delta ${r.delta > 0 ? "is-up" : "is-down"}" title="Against the run before">${r.delta > 0 ? "+" : "−"}${Math.abs(r.delta).toFixed(1)}%</em>`);
  /** Seconds trained: all drills, one drill or one day (the game keeps these beyond its 300 stored runs). */
  function hours() { try { const h = JSON.parse(localStorage.getItem("al-hours-played-v1") || "{}"); return { total: Number(h.total) || 0, days: h.days || {}, codes: h.codes || {} }; } catch { return { total: 0, days: {}, codes: {} }; } }
  const span = (s) => (s >= 36e3 ? Math.round(s / 3600) + " h" : s >= 3600 ? `${Math.floor(s / 3600)} h ${Math.round((s % 3600) / 60)} min` : s >= 60 ? Math.round(s / 60) + " min" : Math.round(s) + " s");

  window.__vcDrill = { chart, barsHtml, deltaHtml, hours, span, day, esc, plan, draw, mount, open, record, runs: allRuns, ago, say, valueOf, timed };
})();
