// playlist-core-v1: the rules of a playlist without any page: share codes, the queue, getting the drills that are missing,
// and what comes after each round. playlist.js draws it; scripts/test-playlist.cjs runs it in node.
(() => {
  const clamp = (r) => Math.max(1, Math.min(9, r | 0 || 1));
  const enc = (p) => "PL1." + btoa(unescape(encodeURIComponent(JSON.stringify({ n: p.name, d: p.items.map((i) => [i.code, i.rounds]) }))));
  function dec(s) {
    try {
      const o = JSON.parse(decodeURIComponent(escape(atob(String(s).trim().replace(/^PL1\./, "")))));
      if (!o || !Array.isArray(o.d)) return null;
      return { name: String(o.n || "Shared playlist").slice(0, 40), items: o.d.filter((x) => Array.isArray(x) && /^[\w-]{4,40}$/.test(x[0])).map(([code, r]) => ({ code, rounds: clamp(r) })) };
    } catch { return null; }
  }
  /** info(code) -> the drill or null. A drill nobody knows stays in the queue as `gone`, so the player is told, not surprised. */
  function queue(items, info, { shuffle = false, random = Math.random, nameOf = () => "" } = {}) {
    const q = (Array.isArray(items) ? items : []).filter((it) => it?.code).map((it) => {
      const d = info(it.code), base = { rounds: clamp(it.rounds), secs: it.secs || 0 };
      if (!d) return { ...base, code: it.code, codes: [it.code], lcode: it.code, name: nameOf(it.code) || "Unknown drill", sub: "", mapId: "", src: "", timed: false, where: "lobby", source: "", need: "gone" };
      return { ...base, code: d.codes.includes(it.code) ? it.code : d.code, codes: d.codes, lcode: d.code, name: d.name, sub: [d.map, d.type].filter(Boolean).join(" · "), mapId: d.mapId, src: d.src || "",
        timed: !!d.timed, where: d.where, source: d.source, installed: !!d.installed, need: "" };
    });
    if (shuffle) for (let i = q.length - 1; i > 0; i--) { const j = Math.floor(random() * (i + 1)); [q[i], q[j]] = [q[j], q[i]]; }
    return q;
  }
  /** Everything a run needs before its first round, one drill after another. steps = [{ needs(drill), run(drill) }]: a step
   *  that throws marks that drill (`need: "failed"`, `why`) and the others still go on. Resolves to the drills that can't be
   *  played ([] = all fine), or null when cancelled. */
  async function prepare(q, steps, onChange = () => {}, cancelled = () => false) {
    const done = new Map(), todo = (x) => steps.filter((s) => s.needs(x)); // the same drill twice in a playlist is fetched once
    for (const x of q) if (x.need !== "gone") x.need = todo(x).length ? "todo" : "";
    if (q.some((x) => x.need)) onChange();
    for (const x of q) {
      if (!x.need || x.need === "gone") continue;
      if (cancelled()) return null;
      if (!done.has(x.code)) {
        x.need = "busy"; onChange(x);
        let why = "";
        try { for (const s of todo(x)) await s.run(x); } catch (e) { why = String(e?.message || e || "") || "The download failed"; }
        done.set(x.code, why);
      }
      x.why = done.get(x.code); x.need = x.why ? "failed" : ""; if (!x.why) x.installed = true;
      onChange(x);
    }
    return cancelled() ? null : q.filter((x) => x.need);
  }
  /** The run itself. It starts at the first drill that can be played (i = queue length when there is none). */
  const begin = ({ pid, name, opts, queue: q, prior = () => null, now = Date.now() }) => ({ pid, name, opts, queue: q, i: nextIndex({ queue: q }, 0) < 0 ? q.length : nextIndex({ queue: q }, 0), r: 0, startedAt: now, phase: "launch", tries: 0,
    results: q.map((x) => ({ code: x.code, name: x.name, src: x.src, mapId: x.mapId, sub: x.sub, timed: x.timed, source: x.source, prior: prior(x), scores: [], acc: [], ...(x.need ? { skipped: true, why: x.why || "" } : {}) })) });
  /** What follows the round that just ended: the same drill "again", the "next" one, or "done". Drills that can't be played don't count. */
  const nextIndex = (live, from = live.i + 1) => { for (let i = from; i < live.queue.length; i++) if (!live.queue[i].need) return i; return -1; };
  const after = (live) => (live.r < live.queue[live.i].rounds ? "again" : nextIndex(live) >= 0 ? "next" : "done");
  /** On to the next drill that can be played. false = the playlist is over. */
  function advance(live) {
    const i = nextIndex(live);
    live.r = 0; live.lenSet = null; live.tries = 0; live.flipped = false;
    if (i < 0) { live.i = live.queue.length; return false; }
    live.i = i;
    return true;
  }
  function summary(live, id, now = Date.now()) {
    const items = live.results.map((r) => ({ code: r.code, name: r.name, src: r.src, mapId: r.mapId, sub: r.sub, timed: r.timed, prior: r.prior, scores: r.scores, skipped: !!r.skipped, why: r.why || "", acc: r.acc.length ? r.acc.reduce((a, b) => a + b, 0) / r.acc.length : null }));
    const total = items.filter((r) => !r.timed).reduce((a, r) => a + r.scores.reduce((s, v) => s + (v || 0), 0), 0);
    return { id, pid: live.pid, name: live.name, at: now, secs: Math.round((now - live.startedAt) / 1000), total, items };
  }
  const core = { clamp, enc, dec, queue, prepare, begin, nextIndex, after, advance, summary };
  if (typeof window === "undefined") module.exports = core; else window.__aimPlaylistCore = core;
})();
