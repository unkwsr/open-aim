// Aim Rush bot count on the lobby cards (aim-rush-bots-v1, 27 Nov 2026). Under the enemy rank badge
// (enemy-rank-cards.js .es-rank-hero) of the "Aim Rush — Layout 1 / 2" cards: BOTS < n >, 1-5, and under it a
// MIRROR Off / On switch (aim-rush-mirror-v1: bots copy your movement like CS2's bot_mimic 1). main.js saves the picks
// (/api/local/aim-rush-room, <userData>/aim-rush-room.json) and aim-rush-room.js applies them when the drill loads.
// aim-rush-mimic-text-v1: the card's words follow the picks (bot count; Mirror on = "copies your aim, shots and moves").
(() => {
  if (window.__aimRushBots) return;
  window.__aimRushBots = true;
  const API = "/api/local/aim-rush-room";
  const CODES = ["a17a005000000110", "a17a005000000120", "a17a008000000120"];
  const MAX = 5;
  const picks = new Map(); // code -> { bots, mirror }
  const asking = new Set();

  const style = document.createElement("style");
  style.id = "es-aim-rush-bots-style";
  style.textContent = `
/* aim-rush-mimic-text-v1: with Mirror on the rank does nothing (bots copy your aim and shots), so its line is swapped
   for .es-mimic-sub and the badge is dimmed. */
.al-wk-card.es-aim-rush.es-mimic .es-rank-sub { display: none; }
.al-wk-card.es-aim-rush.es-mimic .es-rank-badge, .al-wk-card.es-aim-rush.es-mimic .es-rank-off, .al-wk-card.es-aim-rush.es-mimic .es-rank-name,
.al-wk-card.es-aim-rush.es-mimic .es-rank-pips { opacity: .4 !important; } /* enemy-rank-cards.js pins the badge at opacity 1 !important */
.es-mimic-sub { font: 600 10.5px/1 Arial, sans-serif; color: #c9ccd2; letter-spacing: .04em; text-shadow: 0 1px 4px #000; }
.al-wk-card.es-aim-rush:not(.es-mimic) .es-mimic-sub { display: none; }
.es-bots-row { display: flex; align-items: center; gap: 8px; margin-top: 4px; pointer-events: auto; }
.es-bots-label { font: 900 11px/1 "Arial Narrow", Arial, sans-serif; letter-spacing: .2em; color: #c9ccd2; text-shadow: 0 1px 4px #000; }
.es-bots-num { min-width: 26px; text-align: center; font: 900 18px/1 "Arial Narrow", Arial, sans-serif; color: #fff; text-shadow: 0 2px 6px #000; }
.es-bots-arrow { width: 22px; height: 22px; padding: 0; border: 1px solid #4a4f5a; background: rgba(10,12,16,.82); color: #e6e6e6;
  font: 700 13px/1 Arial, sans-serif; cursor: pointer; display: grid; place-items: center; }
.es-bots-arrow:hover, .es-bots-mirror:hover { border-color: var(--es-rank-color, #ff4655); color: #fff; }
.es-bots-arrow:disabled { opacity: .25; cursor: default; }
.es-bots-mirror { height: 22px; min-width: 54px; padding: 0 8px; border: 1px solid #4a4f5a; background: rgba(10,12,16,.82); color: #aab;
  font: 900 11px/1 "Arial Narrow", Arial, sans-serif; letter-spacing: .14em; cursor: pointer; }
.es-bots-mirror.on { color: #fff; border-color: var(--es-rank-color, #ff4655); background: rgba(40,14,18,.88); }
/* Two extra rows: a smaller badge, tighter gaps and the block a bit higher, so they stay above the card's score strip. */
.al-wk-card.es-aim-rush > .es-rank-hero { top: max(2px, calc(var(--es-rank-top, 14px) - 12px)); gap: 3px; }
.al-wk-card.es-aim-rush .es-rank-badge { width: 50px !important; height: 50px !important; }
.al-wk-card.es-aim-rush .es-rank-off { width: 42px; height: 42px; margin: 4px; }
.al-wk-card.es-aim-rush .es-bots-row { margin-top: 1px; gap: 6px; }
.al-wk-card.es-aim-rush .es-bots-arrow, .al-wk-card.es-aim-rush .es-bots-mirror { height: 20px; }
.al-wk-card.es-aim-rush .es-bots-arrow { width: 20px; }
.al-wk-card.es-aim-rush .es-bots-num { font-size: 16px; }
`;
  document.head.appendChild(style);

  async function ask(code) {
    if (asking.has(code)) return;
    asking.add(code);
    try {
      const r = await fetch(`${API}?code=${code}`, { cache: "no-store" });
      if (r.ok) { const p = (await r.json()).picks; picks.set(code, { bots: p.bots, mirror: p.mirror === true }); }
    } catch {} finally { asking.delete(code); }
    sync();
  }

  const button = (cls, text, label) => {
    const b = document.createElement("button");
    b.type = "button";
    b.className = cls;
    b.textContent = text;
    b.setAttribute("aria-label", label);
    return b;
  };
  const span = (cls, text) => { const e = document.createElement("span"); e.className = cls; e.textContent = text; return e; };

  // aim-rush-mimic-text-v1: card words follow the picks. The description's "5 bots" becomes the picked count; with
  // Mirror on, "rush you. Pick the rank ..." says they copy you instead. Rebuilt from the game's own text every time.
  const T = (s) => (window.__aimLang && typeof window.__aimLang.t === "function" ? window.__aimLang.t(s) : s);
  const MIMIC_SUB = "Copies your aim, shots and moves";
  // Only the opening sentence is swapped (enemy-rank-cards.js edits the same paragraph, e.g. adds "HP refills on every
  // kill."): the swapped sentence is remembered per paragraph and turned back into the game's own before each repaint.
  const DESC = /^\d+ bots \(([^)]*)\) rush you\. Pick the rank you play against on the card\./;
  const swapped = new WeakMap(); // paragraph -> { mine, orig } (opening sentence)
  function paintText(card, p) {
    card.classList.toggle("es-mimic", p.mirror === true);
    for (const el of card.querySelectorAll(".al-wk-body p, .al-wk-desc")) {
      const now = window.__aimLang?.sourceText?.(el) ?? el.textContent, seen = swapped.get(el);
      const base = seen && now.startsWith(seen.mine) ? seen.orig + now.slice(seen.mine.length) : now;
      const m = DESC.exec(base);
      if (!m) continue;
      const one = p.bots === 1, bots = one ? "1 bot" : `${p.bots} bots`;
      const mine = p.mirror
        ? `${bots} (${m[1]}) ${one ? "copies" : "copy"} you turned around, like CS2 bot_mimic 1: your moves, where you look and every shot you fire. The rank does nothing.`
        : m[0].replace(/^\d+ bots/, bots).replace(" rush you.", one ? " rushes you." : " rush you.");
      swapped.set(el, { mine, orig: m[0] });
      const want = mine + base.slice(m[0].length);
      if (now !== want) el.textContent = want;
    }
  }

  function paint(card, code) {
    const hero = card.querySelector(":scope > .es-rank-hero");
    if (!hero) return;
    if (!card.classList.contains("es-aim-rush")) card.classList.add("es-aim-rush");
    const p = picks.get(code), key = `${p.bots}|${p.mirror ? 1 : 0}`;
    paintText(card, p);
    let ms = hero.querySelector(":scope > .es-mimic-sub");
    if (!ms) { ms = span("es-mimic-sub", T(MIMIC_SUB)); const rs = hero.querySelector(":scope > .es-rank-sub"); rs ? rs.after(ms) : hero.prepend(ms); }
    else { const rs = hero.querySelector(":scope > .es-rank-sub"); if (rs && rs.nextElementSibling !== ms) rs.after(ms); }
    const old = hero.querySelector(":scope > .es-bots-row");
    if (old && old.dataset.key === key) return;
    hero.querySelectorAll(":scope > .es-bots-row").forEach((e) => e.remove());
    const row = document.createElement("div");
    row.className = "es-bots-row";
    row.dataset.key = key;
    const less = button("es-bots-arrow", "‹", "Fewer bots"), more = button("es-bots-arrow", "›", "More bots");
    less.dataset.dir = -1; more.dataset.dir = 1;
    less.disabled = p.bots <= 1; more.disabled = p.bots >= MAX;
    row.append(span("es-bots-label", "BOTS"), less, span("es-bots-num", String(p.bots)), more);
    const row2 = document.createElement("div");
    row2.className = "es-bots-row";
    row2.dataset.key = key;
    const sw = button("es-bots-mirror" + (p.mirror ? " on" : ""), p.mirror ? "ON" : "OFF", "Mirror bots: they copy your moves, aim and shots");
    sw.title = "Mirror: bots copy you turned around, like CS2 bot_mimic 1: your moves (you step left, they step to your right; jumps and crouches too), where you look, and every shot you fire, on the same tick. The rank does nothing then.";
    row2.append(span("es-bots-label", "MIRROR"), sw);
    hero.append(row, row2);
  }

  function sync() {
    if (document.body.classList.contains("al-training-active")) return;
    for (const code of CODES) {
      if (!picks.has(code)) { ask(code); continue; }
      document.querySelectorAll(`.al-wk-card[data-share-code="${code}"]`).forEach((c) => paint(c, code));
    }
  }

  async function change(code, next) {
    const before = picks.get(code);
    if (!before) return;
    next = { ...before, ...next, bots: Math.min(MAX, Math.max(1, next.bots ?? before.bots)) };
    if (next.bots === before.bots && next.mirror === before.mirror) return;
    picks.set(code, next);
    sync();
    try {
      const r = await fetch(`${API}?code=${code}&set=${encodeURIComponent(JSON.stringify(next))}`, { headers: { "X-Aim-Local": "1" }, cache: "no-store" });
      if (!r.ok) throw new Error(`HTTP ${r.status}`);
    } catch (err) {
      console.warn("Aim Rush bots: not saved", err);
      picks.set(code, before);
      sync();
    }
  }

  // match-lobby-v1: the Match lobby shows and changes the same picks.
  window.__aimRushPicks = { get: (code) => picks.get(code), change };

  // The buttons sit on the card, which opens the drill on click: keep their clicks to themselves.
  const own = (e) => e.target.closest?.(".es-bots-arrow, .es-bots-mirror");
  for (const type of ["pointerdown", "mousedown", "pointerup", "mouseup"]) {
    document.addEventListener(type, (e) => { if (own(e)) e.stopPropagation(); }, true);
  }
  document.addEventListener("click", (e) => {
    const b = own(e);
    if (!b) return;
    e.preventDefault();
    e.stopPropagation();
    const card = b.closest(".al-wk-card[data-share-code]");
    if (!card || b.disabled) return;
    const code = card.dataset.shareCode, p = picks.get(code);
    if (!p) return;
    if (b.classList.contains("es-bots-mirror")) change(code, { mirror: !p.mirror });
    else change(code, { bots: p.bots + Number(b.dataset.dir) });
  }, true);

  let queued = false;
  const schedule = () => { if (queued) return; queued = true; requestAnimationFrame(() => { queued = false; sync(); }); };
  if (window.__aimWatchPage) window.__aimWatchPage(schedule, { childList: true, subtree: true });
  else new MutationObserver(schedule).observe(document.documentElement, { childList: true, subtree: true });
  schedule();
})();
