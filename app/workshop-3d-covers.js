// workshop-3d-v1 (2 Dec 2026): Community Workshop cards that show only the stock picture (the shared target-scene
// picture or a map photo) get a small 3D model of the drill instead: the real walls cut low in two greys, red bots,
// a white start arrow; it turns slowly while the mouse is on the card. Pictures that creators uploaded stay.
// Data: /api/local/drill-3d (main.js, kept on disk after the first look) and aim-maps/<map>.layers.bin for maps.
(() => {
  if (window.__aimWorkshop3d) return;
  window.__aimWorkshop3d = true;
  const STOCK = /\/pw\/covers\/default-arena(-s)?\.jpg|\/aim-maps\/[a-z0-9_-]+\.cover\.webp/i;
  const playing = () => !!document.pointerLockElement || !!document.querySelector(".al-trainer-shell.al-session-active");
  // vc-ui workshop: its cards (.vcw-c, data-code) are drawn from the full catalog in window.__vcWorkshopItems.
  const items = () => (window.__vcWorkshopItems?.length ? window.__vcWorkshopItems : window.__aimWorkshopItems || []);
  const CARDS = ".pw-card, .vcw-c";
  const byPrefix = () => {
    const out = {};
    for (const it of items()) { const p = String(it.code || "").slice(0, 6).toUpperCase(); out[p] = p in out ? null : it; }
    return out;
  };

  // ---- data ----
  const drills = new Map(), layers = new Map();
  const getDrill = (it) => {
    const key = it.code + "-" + (it.version || 1);
    if (!drills.has(key)) drills.set(key, fetch(`/api/local/drill-3d?code=${it.code}&v=${encodeURIComponent(it.version || 1)}`).then((r) => (r.ok ? r.json() : null)).catch(() => null));
    return drills.get(key);
  };
  const getLayers = (map) => {
    if (!layers.has(map)) layers.set(map, fetch(`/aim-maps/${encodeURIComponent(map)}.layers.bin`).then((r) => (r.ok ? r.arrayBuffer() : null)).then((buf) => {
      if (!buf) return null;
      const dv = new DataView(buf), n = dv.getUint32(4, true), head = JSON.parse(new TextDecoder().decode(new Uint8Array(buf, 8, n)));
      const cells = head.nx * head.nz, counts = new Uint8Array(buf, 8 + n, cells), start = new Uint32Array(cells + 1);
      for (let c = 0; c < cells; c++) start[c + 1] = start[c] + counts[c];
      const off = 8 + n + cells, vals = new Uint16Array(buf.slice(off, off + start[cells] * 2));
      return { ...head, counts, start, vals };
    }).catch(() => null));
    return layers.get(map);
  };
  // Height grid around a map drill: per cell the highest surface at most 3.2 m above the start, solid where only
  // higher surfaces are (walls, buildings: drawn cut at that height), empty outside the map. Same as the preview bake.
  const G = 56;
  function mapGrid(d, L) {
    const pts = [[d.spawn[0], d.spawn[2]], ...d.bots.map((b) => [b[0], b[2]])];
    let x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (const [x, z] of pts) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); z0 = Math.min(z0, z); z1 = Math.max(z1, z); }
    const cx = (x0 + x1) / 2, cz = (z0 + z1) / 2, half = Math.max(12, Math.max(x1 - x0, z1 - z0) / 2 + 7), cell = (half * 2) / G;
    const ref = d.spawn[1], CUT = ref + 3.2, LOW = ref - 6, H = new Float32Array(G * G).fill(NaN);
    for (let k = 0; k < G; k++) for (let i = 0; i < G; i++) {
      const gi = Math.floor((cx - half + (i + 0.5) * cell - L.x0) / L.cell), gk = Math.floor((cz - half + (k + 0.5) * cell - L.z0) / L.cell);
      if (gi < 0 || gk < 0 || gi >= L.nx || gk >= L.nz) continue;
      const c = gk * L.nx + gi; let top = -1e9, high = false;
      for (let q = L.start[c]; q < L.start[c + 1]; q++) { const y = L.y0 + L.vals[q] * L.step; if (y > CUT) high = true; else if (y > LOW && y > top) top = y; }
      H[k * G + i] = top > -1e8 ? top : high ? CUT : NaN;
    }
    return { cx, cz, half, cell, H, ref, LOW };
  }

  // ---- drawing (one camera for both kinds: above and behind the start, aimed at the middle of the drill) ----
  function camera(d, W, Hh, spin) {
    const pts = [[d.spawn[0], d.spawn[2]], ...d.bots.map((b) => [b[0], b[2]])];
    let x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9;
    for (const [x, z] of pts) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); z0 = Math.min(z0, z); z1 = Math.max(z1, z); }
    const C = [(x0 + x1) / 2, d.spawn[1], (z0 + z1) / 2], R = Math.max(9, Math.hypot(x1 - x0, z1 - z0) / 2 + 5);
    const yaw = d.spawn[3] + (spin || 0), pitch = d.map ? -0.62 : -0.5, half = (30 * Math.PI) / 180, dist = (R / Math.tan(half)) * 1.05;
    const fx = -Math.sin(yaw), fz = -Math.cos(yaw), rx = Math.cos(yaw), rz = -Math.sin(yaw);
    const E = [C[0] - fx * dist * Math.cos(-pitch), C[1] + dist * Math.sin(-pitch), C[2] - fz * dist * Math.cos(-pitch)];
    const F = W / 2 / Math.tan(half), cp = Math.cos(pitch), sp = Math.sin(pitch);
    const cam = (x, y, z) => { x -= E[0]; y -= E[1]; z -= E[2]; const a = x * rx + z * rz, b = x * fx + z * fz; return [a, y * cp - b * sp, y * sp + b * cp]; };
    const proj = (c) => [W / 2 + (c[0] / c[2]) * F, Hh / 2 - (c[1] / c[2]) * F, c[2]];
    return { cam, proj, F, cp, sp, E, rx, rz, fx, fz, hw: W / 2, hh: Hh / 2 };
  }
  const NEAR = 0.2;
  function clip(poly) {
    const out = [];
    for (let i = 0; i < poly.length; i++) {
      const a = poly[i], b = poly[(i + 1) % poly.length];
      if (a[2] >= NEAR) out.push(a);
      if ((a[2] >= NEAR) !== (b[2] >= NEAR)) { const t = (NEAR - a[2]) / (b[2] - a[2]); out.push([a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, NEAR]); }
    }
    return out;
  }
  // workshop-3d-perf (2 Dec): shapes are drawn far to near as before, but back-to-back shapes of the same colour
  // share one path, so a card costs a few dozen fill calls instead of thousands. Same picture.
  function batcher(ctx) {
    let col = null, open = false;
    const flush = () => { if (open) { ctx.fill(); ctx.stroke(); open = false; } };
    ctx.lineWidth = 0.6;
    return {
      poly(pts, c) {
        if (c !== col) { flush(); col = c; ctx.fillStyle = c; ctx.strokeStyle = c; }
        if (!open) { ctx.beginPath(); open = true; }
        // One winding for every shape, or overlapping shapes in one path would cut holes in each other.
        let area = 0;
        for (let q = 0, L = pts.length; q < L; q++) { const a = pts[q], b = pts[(q + 1) % L]; area += a[0] * b[1] - b[0] * a[1]; }
        if (area < 0) pts = pts.slice().reverse();
        ctx.moveTo(pts[0][0], pts[0][1]);
        for (let q = 1; q < pts.length; q++) ctx.lineTo(pts[q][0], pts[q][1]);
        ctx.closePath();
      },
      flush,
    };
  }
  function people(ctx, d, v) {
    const { cam, proj, F } = v, sp = d.spawn;
    const s0 = cam(sp[0], sp[1] + 0.05, sp[2]), s1 = cam(sp[0] - Math.sin(sp[3]), sp[1] + 0.05, sp[2] - Math.cos(sp[3]));
    if (s0[2] > NEAR && s1[2] > NEAR) {
      const a = proj(s0), b = proj(s1), ang = Math.atan2(b[1] - a[1], b[0] - a[0]) + Math.PI / 2, k = (F / s0[2]) * 0.6;
      ctx.save(); ctx.translate(a[0], a[1]); ctx.rotate(ang); ctx.scale(k, k);
      ctx.beginPath(); ctx.moveTo(0, -1); ctx.lineTo(0.75, 0.8); ctx.lineTo(0, 0.4); ctx.lineTo(-0.75, 0.8); ctx.closePath(); ctx.fillStyle = "#fff"; ctx.fill(); ctx.restore();
    }
    const B = d.bots.map((b) => [cam(b[0], b[1], b[2]), cam(b[0], b[1] + 1.5, b[2])]).filter((o) => o[0][2] > NEAR && o[1][2] > NEAR).sort((a, b) => b[0][2] - a[0][2]);
    ctx.fillStyle = ctx.strokeStyle = "#ff4655"; ctx.lineCap = "round";
    for (const [f, h] of B) {
      const a = proj(f), b = proj(h), w = Math.max(2, (0.5 / f[2]) * F);
      ctx.lineWidth = w; ctx.beginPath(); ctx.moveTo(a[0], a[1]); ctx.lineTo(b[0], b[1]); ctx.stroke();
      ctx.beginPath(); ctx.arc(b[0], b[1] - w * 0.9, w * 0.45, 0, 7); ctx.fill();
    }
  }
  function drawScene(ctx, d, W, H, spin) {
    const v = camera(d, W, H, spin), { cam, proj } = v, faces = [], CUT = 2.6;
    const tone = (l) => { const c = Math.round(58 * l); return `rgb(${c},${Math.round(62 * l)},${Math.round(71 * l)})`; };
    for (const [px, py0, pz, sx, sy, sz, r] of d.blocks) {
      const ground = sy < 1 && sx * sz > 200;
      let hy = sy / 2, py = py0;
      if (!ground && py + hy > CUT) { const bot = Math.max(0, py - hy); if (bot >= CUT) continue; hy = (CUT - bot) / 2; py = bot + hy; }
      const hx = sx / 2, hz = sz / 2, c = Math.cos(r), s = Math.sin(r), P = (x, y, z) => cam(px + x * c + z * s, py + y, pz - x * s + z * c);
      const V = [P(-hx, -hy, -hz), P(hx, -hy, -hz), P(hx, -hy, hz), P(-hx, -hy, hz), P(-hx, hy, -hz), P(hx, hy, -hz), P(hx, hy, hz), P(-hx, hy, hz)];
      const F6 = ground ? [[[4, 5, 6, 7], 0]] : [[[4, 5, 6, 7], 1], [[0, 1, 5, 4], 0.62], [[1, 2, 6, 5], 0.5], [[2, 3, 7, 6], 0.62], [[3, 0, 4, 7], 0.5]];
      for (const [f, l] of F6) {
        const q = clip(f.map((i) => V[i])); if (q.length < 3) continue;
        faces.push({ d: ground ? 1e6 : f.reduce((a, i) => a + V[i][2], 0) / 4, pts: q.map(proj), col: ground ? "#20242b" : l === 1 ? "#4a4f59" : tone(l / 0.62) });
      }
    }
    faces.sort((a, b) => b.d - a.d);
    const bt = batcher(ctx);
    for (const f of faces) bt.poly(f.pts, f.col);
    bt.flush();
    people(ctx, d, v);
  }
  // The parts of a map model that do not depend on the camera, worked out once per card: each filled cell with its
  // top colour and the edges that drop to a lower neighbour (wall sides).
  function mapCells(g) {
    if (g.cells) return g.cells;
    const cells = [], X0 = g.cx - g.half, Z0 = g.cz - g.half, cell = g.cell;
    const topCol = (y) => { const r = y - g.ref; return r > 1.2 ? "#4a4f59" : r < -1.2 ? "#16181d" : "#22262d"; };
    // Edge e of a cell runs between top corners EDGE[e] (corners: 0 = xa,za  1 = xb,za  2 = xb,zb  3 = xa,zb).
    const NB = [[0, -1], [1, 0], [0, 1], [-1, 0]];
    for (let k = 0; k < G; k++) for (let i = 0; i < G; i++) {
      const y = g.H[k * G + i]; if (Number.isNaN(y)) continue;
      const sides = [];
      for (let e = 0; e < 4; e++) {
        const ni = i + NB[e][0], nk = k + NB[e][1], n = ni < 0 || nk < 0 || ni >= G || nk >= G ? -1 : nk * G + ni;
        const ny = n < 0 || Number.isNaN(g.H[n]) ? g.LOW : g.H[n];
        if (ny >= y - 0.05) continue;
        const lit = e & 1 ? 0.75 : 0.6;
        sides.push([e, ny, y - g.ref > 1.2 ? `rgba(58,62,71,${lit + 0.25})` : "#1b1e24"]);
      }
      cells.push({ x: X0 + i * cell, z: Z0 + k * cell, y, top: topCol(y), sides });
    }
    return (g.cells = cells);
  }
  // Map models have a few thousand cells, so this loop works on flat numbers (no arrays per point) and keeps its
  // buffers on the card between frames.
  function drawMap(ctx, d, g, W, H, spin) {
    const v = camera(d, W, H, spin), cells = mapCells(g), n = cells.length, cell = g.cell;
    const { E, rx, rz, fx, fz, cp, sp, F, hw, hh } = v;
    if (!g.buf) { g.buf = new Float64Array(n * 12); g.depth = new Float64Array(n); g.idx = new Uint32Array(n); }
    const buf = g.buf, depth = g.depth;
    // camera = (a, Y, Z); stepping one cell in world x or z moves a and b by fixed amounts.
    const xa = cell * rx, xb = cell * fx, za = cell * rz, zb = cell * fz;
    let cnt = 0;
    for (let j = 0; j < n; j++) {
      const m = cells[j], x = m.x - E[0], y = m.y - E[1], z = m.z - E[2], a = x * rx + z * rz, b = x * fx + z * fz;
      const yc = y * cp, ys = y * sp, o = j * 12;
      // corners 0..3: (xa,za) (xb,za) (xb,zb) (xa,zb)
      buf[o] = a; buf[o + 1] = yc - b * sp; buf[o + 2] = ys + b * cp;
      let a1 = a + xa, b1 = b + xb; buf[o + 3] = a1; buf[o + 4] = yc - b1 * sp; buf[o + 5] = ys + b1 * cp;
      a1 += za; b1 += zb; buf[o + 6] = a1; buf[o + 7] = yc - b1 * sp; buf[o + 8] = ys + b1 * cp;
      a1 = a + za; b1 = b + zb; buf[o + 9] = a1; buf[o + 10] = yc - b1 * sp; buf[o + 11] = ys + b1 * cp;
      const dz = (buf[o + 2] + buf[o + 5] + buf[o + 8] + buf[o + 11]) / 4;
      depth[j] = dz;
      if (dz > 0.3) g.idx[cnt++] = j;
    }
    const order = g.idx.subarray(0, cnt).sort((p, q) => depth[q] - depth[p]);
    let col = null, open = false;
    ctx.lineWidth = 0.6;
    const flush = () => { if (open) { ctx.fill(); ctx.stroke(); open = false; } };
    const quad = (c, a0, a1, a2, b0, b1, b2, c0, c1, c2, d0, d1, d2) => {
      if (a2 < NEAR || b2 < NEAR || c2 < NEAR || d2 < NEAR) return;
      if (c !== col) { flush(); col = c; ctx.fillStyle = c; ctx.strokeStyle = c; }
      if (!open) { ctx.beginPath(); open = true; }
      const ax = hw + (a0 / a2) * F, ay = hh - (a1 / a2) * F, bx = hw + (b0 / b2) * F, by = hh - (b1 / b2) * F;
      const cx = hw + (c0 / c2) * F, cy = hh - (c1 / c2) * F, dx = hw + (d0 / d2) * F, dy = hh - (d1 / d2) * F;
      // Same winding for every quad (cross of the diagonals), so overlapping quads in one path never cancel.
      ctx.moveTo(ax, ay);
      if ((cx - ax) * (dy - by) - (cy - ay) * (dx - bx) >= 0) { ctx.lineTo(bx, by); ctx.lineTo(cx, cy); ctx.lineTo(dx, dy); }
      else { ctx.lineTo(dx, dy); ctx.lineTo(cx, cy); ctx.lineTo(bx, by); }
      ctx.closePath();
    };
    for (let q = 0; q < cnt; q++) {
      const j = order[q], m = cells[j], o = j * 12, dz = depth[j];
      for (const [e, ny, c] of m.sides) {
        const p = o + e * 3, r = o + ((e + 1) & 3) * 3;
        if ((buf[p + 2] + buf[r + 2]) / 2 > dz) continue; // faces away
        const dy = ny - m.y, oy = dy * cp, oz = dy * sp; // lower corners = top corners moved dy down
        quad(c, buf[p], buf[p + 1], buf[p + 2], buf[r], buf[r + 1], buf[r + 2], buf[r], buf[r + 1] + oy, buf[r + 2] + oz, buf[p], buf[p + 1] + oy, buf[p + 2] + oz);
      }
      quad(m.top, buf[o], buf[o + 1], buf[o + 2], buf[o + 3], buf[o + 4], buf[o + 5], buf[o + 6], buf[o + 7], buf[o + 8], buf[o + 9], buf[o + 10], buf[o + 11]);
    }
    flush();
    people(ctx, d, v);
  }
  function paint(entry, spin) {
    const { canvas, d, g } = entry, box = canvas.parentElement; if (!box) return;
    const W = Math.max(60, box.clientWidth), H = Math.max(40, box.clientHeight), dpr = Math.min(2, window.devicePixelRatio || 1);
    if (canvas.width !== Math.round(W * dpr) || canvas.height !== Math.round(H * dpr)) { canvas.width = Math.round(W * dpr); canvas.height = Math.round(H * dpr); }
    const ctx = canvas.getContext("2d", { alpha: false }); ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    ctx.fillStyle = "#0e1116"; ctx.fillRect(0, 0, W, H);
    if (d.map) drawMap(ctx, d, g, W, H, spin); else drawScene(ctx, d, W, H, spin);
  }

  // ---- cards ----
  const STYLE = ".es-w3d{position:absolute;inset:0;width:100%;height:100%;display:block;pointer-events:none}.pw-cover.es-w3d-on{position:relative;background:#0e1116}.pw-cover.es-w3d-on>.pw-cover-img,.vcw-cv.es-w3d-on>.vcw-img{visibility:hidden}.vcw-cv>.es-w3d{z-index:0}.pw-card-cv.es-w3d-cv::after{background:linear-gradient(0deg,rgba(17,26,36,.55) 0%,rgba(0,0,0,0) 45%)!important}";
  if (!document.getElementById("es-w3d-style")) { const s = document.createElement("style"); s.id = "es-w3d-style"; s.textContent = STYLE; document.head.append(s); }
  async function dress(card, it) {
    const cover = card.querySelector(".pw-card-cv .pw-cover, .vcw-cv"), img = cover && cover.querySelector(".pw-cover-img, .vcw-img");
    if (!cover || !img) return;
    const want = it.code + "|" + img.getAttribute("src");
    if (card.dataset.w3d === want) return;
    card.dataset.w3d = want;
    const old = cover.querySelector(".es-w3d");
    if (!STOCK.test(img.getAttribute("src") || "")) { old?.remove(); cover.classList.remove("es-w3d-on"); cover.closest(".pw-card-cv")?.classList.remove("es-w3d-cv"); return; }
    const d = await getDrill(it);
    if (!d || !d.bots || card.dataset.w3d !== want) return;
    let g = null;
    if (d.map) { const L = await getLayers(d.map); if (!L || card.dataset.w3d !== want) return; g = mapGrid(d, L); }
    const canvas = old || document.createElement("canvas");
    canvas.className = "es-w3d";
    const entry = { canvas, d, g };
    card._w3d = entry;
    if (!old) cover.append(canvas);
    cover.classList.add("es-w3d-on"); cover.closest(".pw-card-cv")?.classList.add("es-w3d-cv"); // plain greys: no difficulty tint over the model
    paint(entry, 0);
  }
  // Hover: turn slowly while the mouse is on the card.
  // A card that takes over 4 ms to draw (big maps, slow laptops) is redrawn at most ~30 times a second.
  let spinning = null, raf = 0, t0 = 0, lastPaint = 0, cost = 0;
  const spinStep = (t) => {
    if (!spinning || !spinning._w3d || playing()) { raf = 0; return; }
    if (cost < 4 || t - lastPaint > 30) {
      const s = performance.now();
      paint(spinning._w3d, Math.sin((t - t0) / 1400) * 0.9);
      cost = cost * 0.7 + (performance.now() - s) * 0.3; lastPaint = t;
    }
    raf = requestAnimationFrame(spinStep);
  };
  document.addEventListener("pointerover", (event) => {
    const card = event.target.closest && event.target.closest(CARDS);
    if (card === spinning) return;
    if (spinning && spinning._w3d) paint(spinning._w3d, 0);
    spinning = card && card._w3d ? card : null;
    if (spinning && !raf) { t0 = performance.now(); raf = requestAnimationFrame(spinStep); }
  }, true);

  // Cards are only drawn (and their drill/map data fetched) once they come near the screen.
  const near = new Set();
  const seen = "IntersectionObserver" in window ? new IntersectionObserver((list) => {
    let any = false;
    for (const e of list) { if (e.isIntersecting) { near.add(e.target); any = true; } else near.delete(e.target); }
    if (any) later();
  }, { rootMargin: "400px 0px" }) : null;
  const watched = new Set();
  let queued = false;
  function scan() {
    queued = false;
    if (playing() || document.hidden) return;
    const cards = document.querySelectorAll(CARDS);
    if (!cards.length || !items().length) return;
    const find = byPrefix();
    for (const card of cards) {
      if (seen && !watched.has(card)) { watched.add(card); seen.observe(card); continue; }
      if (seen && !near.has(card)) continue;
      const printed = /NO\.([0-9A-F]{6})/.exec(card.querySelector(".pw-card-no")?.textContent || "");
      const it = card.dataset.code ? items().find((i) => i.code === card.dataset.code) : printed && find[printed[1]];
      if (it) dress(card, it);
    }
    for (const card of watched) if (!card.isConnected) { watched.delete(card); near.delete(card); seen.unobserve(card); }
  }
  const later = () => { if (!queued) { queued = true; setTimeout(scan, 250); } };
  new MutationObserver((list) => {
    if (playing()) return;
    for (const m of list) {
      if (m.type === "attributes" || [...m.addedNodes].some((n) => n.nodeType === 1 && (n.matches?.(".pw-card,.pw-cover-img,.vcw-c") || n.querySelector?.(CARDS)))) { later(); return; }
    }
  }).observe(document.documentElement, { childList: true, subtree: true, attributes: true, attributeFilter: ["src"] });
  window.addEventListener("aim-workshop-items", later);
  later();
})();
