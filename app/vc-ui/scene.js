// vc-ui scene: what stands behind the menus and the guns. A dark stage built from tournament shapes: heavy chevrons cut at 45 degrees,
// one behind the other, lit from above in one colour. Drawn once on a canvas and used as a plain image, so no
// live filter or blend mode runs; only two light shafts and the dust move, by transform. Nothing here runs in a round.
//   __vcScene.stage(name, { tint, width }) -> Promise<blob url | null>     the same name always gives the same arrangement
//   __vcScene.mapArt(map, { width, dim, blur }) -> Promise<blob url | null>     the map a run is played on, graded (pause menu)
(() => {
  if (window.__vcScene) return;
  const D = document, H = D.documentElement, W = 1280;
  const MAPS = ["ascent", "bonsai", "canyon", "duality", "jam", "juliett", "pitt", "plummet", "port", "rook", "triad"]; // the covers in site/local/loading/maps
  const NAMES = { ascent: "ascent", split: "bonsai", fracture: "canyon", bind: "duality", lotus: "jam", sunset: "juliett", pearl: "pitt", abyss: "plummet", icebox: "port", corrode: "rook", haven: "triad" };
  const imgs = new Map(), made = new Map(); // made: key -> Promise<url>, oldest first
  const load = (map) => { let p = imgs.get(map); if (!p) { const i = new Image(); i.src = `/local/loading/maps/${map}.cover.webp`; p = i.decode().then(() => i, () => null); imgs.set(map, p); } return p; };
  const keep = (key, make) => {
    let p = made.get(key); if (p) { made.delete(key); made.set(key, p); return p; }
    p = make(); made.set(key, p);
    if (made.size > 40) { const [k, old] = made.entries().next().value; made.delete(k); old.then((u) => setTimeout(() => u && URL.revokeObjectURL(u), 4000)); }
    return p;
  };
  const rgb = (c) => { const x = D.createElement("canvas").getContext("2d"); x.fillStyle = "#7f97b4"; x.fillStyle = c; const m = /^#(..)(..)(..)/.exec(x.fillStyle); return m ? m.slice(1).map((v) => parseInt(v, 16)) : [127, 151, 180]; };
  const url = (c, q = .9) => new Promise((done) => c.toBlob((b) => done(b ? URL.createObjectURL(b) : null), "image/jpeg", q));
  // a chevron pointing along k (1 right, -1 left): tip at x,y, arm length r, stroke w, ends cut upright
  const chevron = (x, tx, y, r, w, k) => { x.beginPath(); x.moveTo(tx, y); x.lineTo(tx - r * k, y - r); x.lineTo(tx - (r + w) * k, y - r); x.lineTo(tx - w * k, y); x.lineTo(tx - (r + w) * k, y + r); x.lineTo(tx - r * k, y + r); x.closePath(); };
  // name -> arrangement: [tip x, tip y, arm, stroke, direction, strength] in shares of the height, from the back to the front
  const SETS = [
    [[.62, .5, .62, .2, -1, .5], [1.0, .5, .74, .26, -1, .75], [1.5, .46, .95, .3, -1, .6]],
    [[1.2, .5, .62, .2, 1, .5], [.82, .5, .74, .26, 1, .75], [.3, .46, .95, .3, 1, .6]],
    [[.5, .42, .5, .17, -1, .7], [1.28, .42, .5, .17, 1, .7], [.12, .5, .9, .28, -1, .55], [1.66, .5, .9, .28, 1, .55]],
    [[.86, .74, .7, .22, 1, .6], [1.24, .3, .8, .24, 1, .75], [.3, .2, .8, .2, 1, .5]],
  ];
  function stage(name, { tint = "", width = W, power = 1 } = {}) {
    let seed = 7; for (const c of String(name || "")) seed = (seed * 31 + c.charCodeAt(0)) >>> 0; seed %= SETS.length;
    return keep(["stage", seed, tint, width, power].join(), () => {
      const w = width, H = Math.round(width * 9 / 16), c = D.createElement("canvas"); c.width = w; c.height = H; const x = c.getContext("2d");
      const [R, G, B] = rgb(tint || "#6f8fb4"), hi = [R, G, B].map((v) => Math.round(v + (255 - v) * .45)), t = (a, q = [R, G, B]) => `rgba(${q},${a})`;
      const base = [R, G, B].map((v, i) => Math.round([13, 20, 30][i] * .82 + v * .1)); x.fillStyle = `rgb(${base})`; x.fillRect(0, 0, w, H);
      let g = x.createRadialGradient(w * .5, H * .34, 0, w * .5, H * .34, H * .95); g.addColorStop(0, t(.42)); g.addColorStop(.5, t(.14)); g.addColorStop(1, t(0)); x.fillStyle = g; x.fillRect(0, 0, w, H);
      for (const [tx, ty, r, sw, k, a0] of SETS[seed]) {
        const a = a0 * power, X = (w / 2) + (tx - 16 / 18) * H, Y = ty * H;
        x.save(); x.shadowColor = "rgba(3,7,12,.75)"; x.shadowBlur = H * .07; x.shadowOffsetY = H * .015; chevron(x, X, Y, r * H, sw * H, k); x.fillStyle = `rgb(${base})`; x.fill(); x.restore();
        g = x.createLinearGradient(0, Y - r * H, 0, Y + r * H); g.addColorStop(0, t(.62 * a)); g.addColorStop(.48, t(.2 * a)); g.addColorStop(.5, t(.34 * a)); g.addColorStop(1, t(.02)); chevron(x, X, Y, r * H, sw * H, k); x.fillStyle = g; x.fill();
        x.save(); x.clip(); x.lineWidth = Math.max(1, H / 420); // the lower arm is ruled, like the hatching on the buttons
        x.strokeStyle = t(.13 * a, hi); for (let q = -r * H; q < r * H * 2; q += H * .022) { x.beginPath(); x.moveTo(X - (r + sw) * H * k, Y + q); x.lineTo(X, Y + q + r * H * .5); if (q > 0) x.stroke(); }
        x.restore();
        g = x.createLinearGradient(0, Y - r * H, 0, Y + r * H * .5); g.addColorStop(0, t(.95 * a, hi)); g.addColorStop(.55, t(.4 * a, hi)); g.addColorStop(1, t(0)); // the lit edge
        x.strokeStyle = g; x.lineWidth = Math.max(1, H / 300); x.beginPath(); x.moveTo(X - r * H * k, Y - r * H); x.lineTo(X, Y); x.lineTo(X - r * H * .5 * k, Y + r * H * .5); x.stroke();
      }
      return url(c, .92);
    });
  }
  function mapArt(map, { width = W, dim = .8, blur = 1.2 } = {}) {
    map = NAMES[String(map).toLowerCase()] || map;
    return keep([map, width, dim, blur].join(), () => load(map).then((img) => {
      if (!img) return null;
      const w = width, h = Math.round(width * 9 / 16), c = D.createElement("canvas"); c.width = w; c.height = h; const x = c.getContext("2d");
      x.filter = `blur(${blur * w / W}px) saturate(.85) contrast(1.12) brightness(${dim})`; x.drawImage(img, -8, -8, w + 16, h + 16); x.filter = "none";
      x.globalCompositeOperation = "multiply"; x.globalAlpha = .5; x.fillStyle = "#7d93b4"; x.fillRect(0, 0, w, h);
      return url(c, .86);
    }));
  }

  // ---------- one backdrop for the pages of the top bar; Collection and VALORANT Training bring their own
  const PAGES = [[".vrk", "ranked", "#7a72b4"], [".tw-root", "target", "#8b5563"], ["#vc-ws", "drills", "#5f83ab"], [".rov", "career", "#6a78b0"], [".st-view", "settings", "#5f7f9c"]]; // page, name of its stage, light
  let box = null, cur = "", raf = 0;
  function build() {
    box = D.createElement("div"); box.id = "vc-scene"; box.setAttribute("aria-hidden", "true");
    box.innerHTML = '<i class="vc-sc-a"></i><i class="vc-sc-a"></i><i class="vc-sc-shade"></i><i class="vc-sc-ray"></i><i class="vc-sc-ray"></i><i class="vc-sc-dust"></i>';
  }
  function sync() {
    raf = 0; const root = D.querySelector(".hall-root");
    if (!root || D.body.classList.contains("al-training-active")) return;
    const page = PAGES.find(([s]) => root.querySelector(s));
    if (!page) { if (box) box.classList.remove("is-on"); H.classList.remove("vc-scened"); return; }
    if (!box) build();
    if (box.parentNode !== root) root.prepend(box);
    const key = page[1]; box.dataset.page = key;
    H.classList.add("vc-scened"); box.classList.add("is-on");
    if (key === cur) return;
    cur = key;
    stage(key, { tint: page[2] }).then((u) => {
      if (!u || cur !== key) return;
      const [a, b] = box.querySelectorAll(".vc-sc-a"), next = a.classList.contains("is-in") ? b : a, was = next === a ? b : a;
      next.style.backgroundImage = `url(${u})`; next.classList.add("is-in"); was.classList.remove("is-in");
    });
  }
  const ask = () => { if (!raf) raf = requestAnimationFrame(sync); };
  const start = () => { (window.__aimWatchPage || ((f) => new MutationObserver(f).observe(D.body, { childList: true, subtree: true })))(ask, { childList: true, subtree: true }); ask(); };
  if (D.body) start(); else D.addEventListener("DOMContentLoaded", start);
  window.__vcScene = { stage, mapArt };
})();
