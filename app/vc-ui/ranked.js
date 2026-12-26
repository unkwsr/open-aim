// vc-ui ranked: how the Ranked page looks. leaderboards.js keeps the data, the actions and the redraws and hands
// this file what it needs (window.__vcRanked, see `skin` there); without it the page keeps its old look.
// Home: one board on stage with the race for its top, then every board as a row with your place and what is next.
// Board: the drill, its top three, your standing on the curve of all scores, then the list.
(() => {
  const V = window.__vcDrill;
  if (window.__vcRanked || !V) return;
  const MAPS = { ascent: "Ascent", bonsai: "Split", triad: "Haven", plummet: "Summit", jam: "Lotus", infinity: "Abyss", rook: "Corrode", duality: "Bind", juliett: "Sunset", pitt: "Pearl", port: "Icebox", canyon: "Fracture" };
  const art = (id) => (MAPS[id] ? (id === "juliett" ? "/aim-maps/juliett.cover.webp" : `/aim-maps/${id}.slice.webp`) : "/local/loading/maps/range.cover.webp");
  const cover = (id) => (id === "infinity" ? "/aim-maps/infinity.slice.webp" : MAPS[id] ? `/local/loading/maps/${id}.cover.webp` : "/local/loading/maps/range.cover.webp");
  const VCI = (n) => `<svg class="vci vci-${n}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${n}"/></svg>`;
  const num = (n) => Number(n || 0).toLocaleString("en-US"), many = (n, w) => `${num(n)} ${w}${n === 1 ? "" : "s"}`;
  const mapId = (d) => String(d.mapId || "").replace(/^.*\//, "");
  const facts = (d) => [MAPS[mapId(d)] || "Target scene", d.bots ? many(d.bots, "bot") : "", d.duration ? (d.duration < 60 ? d.duration + " s" : Math.round(d.duration / 60) + " min") : "", d.author ? "by " + d.author : ""].filter(Boolean);
  const canvas = (code, big) => `<canvas data-plan="${V.esc(code)}"${big ? " data-big" : ""} aria-hidden="true"></canvas>`;
  const share = (score, lead) => Math.max(0.04, Math.min(1, lead ? score / lead : 0)).toFixed(3);

  // What a board asks of you next, from the scores this PC has read (its top five, or the full top 100).
  function next(d, board, c) {
    const me = board?.me || d.me, top = board?.top || [], lead = top[0]?.score ?? d.b?.leader?.score ?? null;
    if (!me?.rank) return lead == null ? { text: "First score takes #1", lead } : { text: "No score in the last " + c.days() + " days", lead };
    if (me.rank === 1) return { text: top[1] ? `${c.pts(me.score - top[1].score)} ahead of ${top[1].name}` : "You hold the top", lead, first: true };
    const ahead = top[me.rank - 2];
    return ahead && ahead.score >= me.score ? { gap: ahead.score - me.score + 1, text: `${c.pts(ahead.score - me.score + 1)} more passes ${ahead.name}`, lead } : { text: lead > me.score ? `${c.pts(lead - me.score)} behind #1` : "", lead };
  }
  const racer = (r, lead, c, cls = "") => `<li class="${cls}${r.mine ? " is-me" : ""}"><em>${num(r.rank)}</em>${c.supBadge(r, c.avatar(r))}<span class="vrk-who">${c.nameBlock(r, c.esc(r.name) + (r.mine && !/^you$/i.test(r.name) ? " (you)" : ""))}</span><b>${c.pts(r.score)}</b><i style="--v:${share(r.score, lead)}"></i></li>`;

  function feature(c) {
    const list = c.slides();
    if (!list.length) return "";
    const i = c.slide(), d = list[i], t = c.tops.get(d.code), top = (t?.top || []).slice(0, 3), me = t?.me || d.me, lead = top[0]?.score ?? d.b?.leader?.score, n = next(d, t, c), players = d.b?.players || 0, r = V.record([d.code]);
    const mine = me?.rank > 3 ? racer({ ...me, name: c.state.me?.name || me.name || "You", av: c.state.me?.av || me.av, mine: true }, lead, c, "is-far") : "";
    return `<section class="vrk-hero es-lbh" style="--pic:url('${cover(mapId(d))}')" aria-label="${c.esc(d.name)}">
      <div class="vrk-stage">${canvas(d.code, true)}</div>
      <div class="vrk-text"><p class="vrk-kick">${d.featured ? "Featured board" : i === 0 ? "Most played board" : "Ranked board"}</p>
        <h3 title="${c.esc(d.name)}">${c.esc(d.name)}</h3><p class="vrk-facts">${facts(d).map((f) => `<span>${c.esc(f)}</span>`).join("")}</p>
        ${me?.rank ? `<p class="vrk-place"><b>#${num(me.rank)}</b><span>of ${many(players, "player")}, top ${c.pct(me.rank, players)}<small>${c.esc(n.text)}</small></span></p>`
          : `<p class="vrk-place is-open"><span>${players ? `${many(players, "player")} on this board, you are not yet.` : "Nobody has set a score yet."}<small>${players ? "Finish one round to get your place." : "Finish one round and you take #1."}</small></span></p>`}
        <div class="vrk-acts"><button type="button" class="vc-cta" data-train="${c.esc(d.code)}"><span>Play</span></button><button type="button" class="vc-btn" data-open="${c.esc(d.code)}">Full board</button>${r ? `<small>${many(r.n, "run")} here, last ${V.ago(r.lastAt)}</small>` : ""}</div></div>
      <div class="vrk-race"><h4>${top.length ? "The race for #1" : "Open board"}</h4>${t === undefined ? `<p class="vrk-quiet">Reading scores…</p>` : top.length ? `<ol>${top.map((x) => racer(x, lead, c)).join("")}${mine}</ol>` : `<p class="vrk-quiet">Three open spots. A score stays here for ${c.days()} days.</p>`}</div>
      ${list.length > 1 ? `<div class="vrk-dots" role="group" aria-label="Boards">${list.slice(0, 10).map((x, k) => `<button type="button" class="${k === i ? "is-on" : ""}" data-slide="${k}" aria-label="${c.esc(x.name)}" title="${c.esc(x.name)}"><span></span></button>`).join("")}</div>` : ""}
    </section>`;
  }

  const SORTS = [["busy", "Most played"], ["rank", "Your rank"], ["close", "Closest to pass"], ["name", "Name"]];
  function rows(c) {
    const q = c.state.query.trim().toLowerCase(), all = c.drills(), key = c.state.sort || "busy", gap = new Map(all.map((d) => [d.code, next(d, c.tops.get(d.code), c)]));
    const busy = (a, b) => (b.b?.players || 0) - (a.b?.players || 0) || a.name.localeCompare(b.name), place = (d) => (d.me?.rank ? d.me.rank / Math.max(1, d.b?.players || 1) : 9), pass = (d) => { const g = gap.get(d.code); return g.gap && g.lead ? g.gap / g.lead : d.me?.rank ? 5 + d.me.rank / 1e6 : 9; };
    const list = all.filter((d) => !q || [d.name, d.author, MAPS[mapId(d)]].some((x) => String(x || "").toLowerCase().includes(q)))
      .sort(key === "name" ? (a, b) => a.name.localeCompare(b.name) : key === "rank" ? (a, b) => place(a) - place(b) || busy(a, b) : key === "close" ? (a, b) => pass(a) - pass(b) || busy(a, b) : busy);
    if (!list.length) return `<p class="vrk-quiet">No board matches “${c.esc(c.state.query.trim())}”.</p>`;
    return list.map((d) => {
      const t = c.tops.get(d.code), lead = t?.top?.[0] || d.b?.leader, me = t?.me || d.me, n = gap.get(d.code), players = d.b?.players || 0;
      return `<div class="vrk-row${me?.rank ? " is-in" : ""}" data-open="${c.esc(d.code)}" tabindex="0" role="button" aria-label="${c.esc(`${d.name}, open the board`)}">
        <span class="vrk-pic" style="background-image:url('${art(mapId(d))}')">${canvas(d.code)}</span>
        <span class="vrk-name"><b title="${c.esc(d.name)}">${c.esc(d.name)}</b><small>${facts(d).map(c.esc).join(", ")}</small></span>
        <span class="vrk-lead">${lead ? `${c.supBadge(lead, c.avatar({ rank: 1, ...lead }))}<span><b>${c.pts(lead.score)}</b><small>${c.esc(lead.name)} leads ${many(players, "player")}</small></span>` : `<span><b class="is-dim">Open</b><small>No scores yet</small></span>`}</span>
        <span class="vrk-you">${me?.rank ? `<b>#${num(me.rank)}</b><small>top ${c.pct(me.rank, players)}</small>` : `<b class="is-dim">—</b><small>not ranked</small>`}</span>
        <span class="vrk-next">${me?.rank && n.lead ? `<b>${c.pts(me.score)}</b><i style="--v:${share(me.score, n.lead)}"></i>` : ""}<small>${c.esc(n.text)}</small></span>
        <button type="button" class="vrk-play" data-train="${c.esc(d.code)}" aria-label="${c.esc("Play " + d.name)}">${VCI("play")}<span>Play</span></button></div>`;
    }).join("");
  }
  const head = (c, title, sub) => `<header class="vc-sh vrk-sh"><div class="vc-sh-row"><div class="vc-sh-main"><h1 class="vc-sh-title">${title}</h1><p class="vc-sh-kicker">${sub}</p></div><div class="vc-sh-meta"><button type="button" class="vc-btn vrk-browse" data-browse>All drills</button><div class="vc-sh-keys"><kbd class="vc-kbd">Esc</kbd><span>Back</span></div></div></div></header>`;
  function home(c) {
    if (!c.state.index) return head(c, "Ranked", "Community drills with a leaderboard") + `<p class="vrk-quiet is-page">${c.state.error ? `${c.esc(c.state.error)} <button type="button" class="vc-btn" data-retry>Try again</button>` : "Reading the boards…"}</p>`;
    const all = c.drills(), on = all.filter((d) => d.me?.rank), best = [...on].sort((a, b) => a.me.rank - b.me.rank)[0];
    if (!all.length) return head(c, "Ranked", "Community drills with a leaderboard") + `<section class="vrk-hero is-board vrk-open" style="--pic:url('${cover("")}')"><div class="vrk-text"><p class="vrk-kick">Open for everyone</p><h3>No board yet</h3><p>Open a drill's menu and pick Add to Ranked. The first round on it takes the top spot.</p><div class="vrk-acts"><button type="button" class="vc-cta" data-browse><span>Pick a drill</span></button></div></div>
      <div class="vrk-pillars">${[2, 1, 3].map((n) => `<div class="is-p${n} is-open"><span class="es-av is-text">?</span><b>Open spot</b><span>${n}</span></div>`).join("")}</div></section>`;
    const sub = `Best scores of the last ${c.days()} days on ${many(all.length, "board")}. ${on.length ? `You are on ${on.length}, highest at #${num(best.me.rank)}.` : c.state.me ? "You are on none yet." : "Sign in with Discord to get a place."}`;
    return `${head(c, "Ranked", sub)}${feature(c)}
      ${all.length > 1 ? `<section class="vrk-boards"><header><h2>Boards</h2><div class="vrk-sort" role="group" aria-label="Sort">${SORTS.map(([k, l]) => `<button type="button" data-sort="${k}" class="${(c.state.sort || "busy") === k ? "is-on" : ""}" aria-pressed="${(c.state.sort || "busy") === k}">${l}</button>`).join("")}</div>
        <label class="es-lb-search">${VCI("search")}<input type="search" placeholder="Drill, map or creator" aria-label="Search boards" value="${c.esc(c.state.query)}"></label></header><div class="vrk-rows">${rows(c)}</div></section>` : ""}
      <section class="vrk-perks">${c.perksHtml()}</section>`;
  }

  // The scores of this board as one falling curve, with your place on it.
  function curve(b, c) {
    const s = b.top.map((r) => r.score);
    if (s.length < 5) return "";
    const hi = s[0], lo = Math.min(s[s.length - 1], b.me && b.me.rank <= s.length ? b.me.score : Infinity), k = hi - lo || 1, X = (i) => (i / (s.length - 1)) * 100, Y = (v) => 6 + (1 - (v - lo) / k) * 88;
    const p = s.map((v, i) => `${i ? " L" : "M"}${X(i).toFixed(2)},${Y(v).toFixed(2)}`).join(""), mi = b.me && b.me.rank <= s.length ? b.me.rank - 1 : -1;
    return `<div class="vrk-curve" role="img" aria-label="${c.esc(`Scores from #1 to #${s.length}${mi >= 0 ? `, you are at #${mi + 1}` : ""}`)}"><div><svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><path class="a" d="${p} L100,100 L0,100Z"/><path d="${p}"/></svg>${mi >= 0 ? `<i style="left:${X(mi).toFixed(2)}%;top:${Y(s[mi]).toFixed(2)}%"></i>` : ""}</div><span><em>#1, ${c.pts(hi)}</em><em>#${s.length}, ${c.pts(s[s.length - 1])}</em></span></div>`;
  }
  const pillar = (r, n, c) => (r ? `<div class="is-p${n}${r.mine ? " is-me" : ""}">${c.supBadge(r, c.avatar(r))}<b>${c.nameBlock(r, c.esc(r.name))}</b><strong>${c.pts(r.score)}</strong><span>${n}</span></div>` : `<div class="is-p${n} is-open"><b>Open spot</b><span>${n}</span></div>`);
  function board(c) {
    const d = (c.state.index?.drills || []).find((x) => x.code === c.state.code) || { name: "Leaderboard", code: c.state.code }, b = c.state.board, ok = b && !b.failed, top = ok ? b.top : [], me = ok ? b.me : null, lead = top[0]?.score, n = ok ? next(d, b, c) : null;
    const times = new Set(top.map((r) => Math.round(r.seconds || 0))).size > 1, acc = top.some((r) => r.accuracy != null), cls = `${times ? " has-time" : ""}${acc ? " has-acc" : ""}`;
    const line = (r, extra, name) => `<div class="vrk-line${extra}${r.mine ? " is-me" : ""}${r.rank <= 3 ? " is-top is-top" + r.rank : ""}"><em>${num(r.rank)}</em>${c.supBadge(r, c.avatar(r))}<span class="vrk-who">${c.nameBlock(r, name)}</span>
      <span class="vrk-tools">${c.toolsHtml(r)}</span><i class="vrk-bar" style="--v:${share(r.score, lead)}"></i><strong>${c.pts(r.score)}</strong><span class="vrk-gap">${r.rank === 1 || lead == null ? "" : "−" + c.pts(lead - r.score)}</span>${times ? `<span>${c.secs(r.seconds)}</span>` : ""}${acc ? `<span>${r.accuracy != null ? r.accuracy.toFixed(1) + "%" : "—"}</span>` : ""}</div>`;
    const th = `<div class="vrk-line is-head"><em>#</em><span></span><span>Player</span><span></span><span></span><strong>Score</strong><span>To #1</span>${times ? "<span>Time</span>" : ""}${acc ? "<span>Accuracy</span>" : ""}</div>`;
    const pinned = me && !top.some((r) => r.mine) ? line({ ...me, mine: true }, " is-pin", "You") : "";
    return `<header class="vc-sh vrk-sh is-board"><div class="vc-sh-row"><button type="button" class="es-lb-back">${VCI("chevron-l")}<span>All boards</span></button><div class="vc-sh-meta"><div class="vc-sh-keys"><kbd class="vc-kbd">Esc</kbd><span>Back</span></div></div></div></header>
      <section class="vrk-hero is-board" style="--pic:url('${cover(mapId(d))}')"><div class="vrk-stage">${canvas(d.code, true)}</div>
        <div class="vrk-text"><p class="vrk-kick">${ok ? (b.players ? `${many(b.players, "player")} in the last ${c.days()} days` : `No scores in the last ${c.days()} days`) : b ? "Offline" : "Reading scores…"}</p><h3 title="${c.esc(d.name)}">${c.esc(d.name)}</h3><p class="vrk-facts">${facts(d).map((f) => `<span>${c.esc(f)}</span>`).join("")}</p>
          <div class="vrk-acts"><button type="button" class="vc-cta es-lb-train"><span>Play</span></button></div></div>
        ${ok ? `<div class="vrk-pillars">${pillar(top[1], 2, c)}${pillar(top[0], 1, c)}${pillar(top[2], 3, c)}</div>` : ""}</section>
      ${ok ? `<section class="vrk-stand${me?.rank ? "" : " is-out"}">${me?.rank ? `<p class="vrk-place"><b>#${num(me.rank)}</b><span>top ${c.pct(me.rank, b.players)}<small>of ${many(b.players, "player")}</small></span></p><p class="vrk-place is-score"><b>${c.pts(me.score)}</b><span>your best<small>${c.esc(me.rank > top.length ? `${c.pts(top[top.length - 1].score - me.score + 1)} more reaches the top ${top.length}` : n.text)}</small></span></p>`
        : `<p class="vrk-place is-open"><span>${top.length ? "You have no place here yet." : "This board is open."}<small>${top.length ? `Finish one round. ${c.pts(top[top.length - 1].score)} is the lowest score in the top ${top.length}.` : `Finish one round and you take #1. A score stays for ${c.days()} days.`}</small></span></p>`}${curve(b, c)}</section>` : ""}
      <section class="vrk-list${cls}">${!b ? `<p class="vrk-quiet">Reading scores…</p>` : b.failed ? `<p class="vrk-quiet">This board could not be loaded. <button type="button" class="vc-btn" data-retry>Try again</button></p>` : top.length ? th + top.map((r) => line(r, "", c.esc(r.name) + (r.mine ? " (you)" : ""))).join("") + pinned : ""}
        <p class="vrk-rule">Only rounds started from the Community Workshop count. Pre-aim aids, a pause or changed settings keep a round off the board.</p></section>`;
  }
  function mounted(root) {
    for (const el of root.querySelectorAll("canvas[data-plan]")) {
      const big = el.hasAttribute("data-big");
      V.mount(el, el.dataset.plan, big ? { fw: 0.94, fh: 0.84, unit: 6, pad: 3 } : { fw: 0.94, fh: 0.9, unit: 3.2 });
    }
  }
  window.__vcRanked = { home, board, feature, rows, mounted };
})();
