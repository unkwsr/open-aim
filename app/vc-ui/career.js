// vc-ui career: the Training history tab as a career page. The game's RecordsOverview calls
// globalThis.__aimHistoryBoard.render(el, data) on every data change; this board draws itself from the runs the game stores
// (localStorage al-workshop-runs-v1, the last 300) and the hours it keeps for good (al-hours-played-v1), and uses the game's
// own actions for everything it opens, plays or deletes. If it ever throws, the original board takes over for good.
// Page: your season (every run against that drill's best, day by day) -> drills with their progress -> recent runs -> last
// run, bests, where your time went, half a year of training days. Range, type, map and day filter the whole page.
(() => {
  if (window.__vcCareer) return;
  const doc = document, ROOT = doc.documentElement, V = window.__vcDrill;
  if (!ROOT.hasAttribute("data-vc-native") || !V) return;
  window.__vcCareer = true;
  const { esc, say, span } = V;
  const VCI = (n, cls = "") => `<svg class="vci vci-${n} ${cls}" viewBox="0 0 24 24" aria-hidden="true" focusable="false"><use href="#vci-${n}"/></svg>`;
  const MAPS = { ascent: "Ascent", bonsai: "Split", triad: "Haven", plummet: "Summit", jam: "Lotus", infinity: "Abyss", rook: "Corrode", duality: "Bind", juliett: "Sunset", pitt: "Pearl", port: "Icebox", canyon: "Fracture" };
  const TYPES = { aim: "Pre-aim", hold: "Angle holding", flash: "Anti-flash", ball: "Targets", basic: "Fundamentals", moment: "Scenarios" };
  const RANGES = [[7, "7 days"], [30, "30 days"], [90, "90 days"], [0, "All"]];
  const SORTS = [["last", "Last played"], ["runs", "Most played"], ["gain", "Most improved"], ["gap", "Furthest off best"]];
  const WD = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"];
  const busy = () => !!doc.pointerLockElement || !!doc.body?.classList.contains("al-training-active");
  const still = () => matchMedia("(prefers-reduced-motion: reduce)").matches || /^(off|reduced)$/.test(ROOT.getAttribute("data-vc-motion") || "");
  const pad = (n) => String(n).padStart(2, "0"), keyOf = (t) => { const d = new Date(t); return `${d.getFullYear()}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}`; };
  const fromKey = (k) => { const [y, m, d] = k.split("-").map(Number); return new Date(y, m - 1, d); };
  const addDays = (d, n) => new Date(d.getFullYear(), d.getMonth(), d.getDate() + n);
  const many = (n, one, more = one + "s") => `${n.toLocaleString("en-US")} ${n === 1 ? one : more}`;
  const mapName = (id) => MAPS[id] || (id ? "Arena" : "Range"), typeName = (t) => TYPES[t] || "Drill";
  const art = (id) => (MAPS[id] ? (id === "juliett" ? "/aim-maps/juliett.cover.webp" : `/aim-maps/${id}.slice.webp`) : "/local/loading/maps/range.cover.webp");
  const cover = (id) => (id === "infinity" ? "/aim-maps/infinity.slice.webp" : MAPS[id] ? `/local/loading/maps/${id}.cover.webp` : "/local/loading/maps/range.cover.webp");
  const dayText = (k) => { const n = Math.round((fromKey(keyOf(Date.now())) - fromKey(k)) / 864e5), d = fromKey(k); return n === 0 ? "Today" : n === 1 ? "Yesterday" : n < 7 ? WD[d.getDay()] : V.day(d); };

  // "Easy-Summit — B Main attack, pre-aim" is the B Main attack drill, easy version; map and type stand beside it anyway
  function nameOf(name) {
    const m = /^\s*(easy|hard)\s*[-–—]\s*(?:[A-Za-z]+\s*[—–]\s*)?(.+)$/i.exec(name || ""), t = (m ? m[2] : name || "Drill").replace(/,\s*pre-?aim\s*$/i, "");
    return [t.trim(), m ? m[1][0].toUpperCase() + m[1].slice(1).toLowerCase() : ""];
  }

  // ---- the runs, once per change: what each one was against its drill's best at that time ----
  let cache = null, cacheOf = null;
  function read() {
    const runs = V.runs(true);
    if (runs === cacheOf) return cache;
    const drills = new Map(), list = [];
    for (const r of runs) {
      const v = V.valueOf(r), t = V.timed(r);
      let d = drills.get(r.shareCode);
      if (!d) drills.set(r.shareCode, (d = { code: r.shareCode, runs: [], best: null, first: null, secs: 0 }));
      const [name, ver] = nameOf(r.name || d.name);
      Object.assign(d, { name, ver, type: r.type, mapId: r.mapId || d.mapId || null, isTime: t, lastAt: r.createdAt });
      const better = v != null && (d.best == null || (t ? v < d.best : v > d.best)), prev = d.prev ?? null;
      const e = { r, d, v, day: keyOf(r.createdAt), at: r.createdAt, pb: better && d.first != null, first: v != null && d.first == null, dnf: v == null,
        delta: v != null && prev ? ((t ? prev - v : v - prev) / prev) * 100 : null, over: better && d.best != null ? Math.abs(v - d.best) : 0 };
      if (v != null) { if (d.first == null) d.first = v; if (better) { d.best = v; d.bestAt = r.createdAt; } d.prev = v; }
      d.secs += Number(r.seconds) || 0; d.runs.push(e); list.push(e);
    }
    for (const e of list) e.share = e.v == null || !e.d.best ? null : e.d.isTime ? e.d.best / e.v : e.v / e.d.best;
    for (const d of drills.values()) { const vs = d.runs.filter((e) => e.v != null); d.last = vs.at(-1) || null; d.gain = vs.length > 1 && d.first ? ((d.isTime ? d.first - d.best : d.best - d.first) / d.first) * 100 : 0; d.off = d.last ? 1 - d.last.share : 0; }
    cacheOf = runs; cache = { list, drills };
    return cache;
  }
  function streaks(days) { // days: Set of keys
    let now = 0, best = 0, d = new Date();
    if (!days.has(keyOf(d))) d = addDays(d, -1);
    while (days.has(keyOf(d))) { now++; d = addDays(d, -1); }
    let n = 0, last = null;
    for (const k of [...days].sort()) { n = last && keyOf(addDays(fromKey(last), 1)) === k ? n + 1 : 1; best = Math.max(best, n); last = k; }
    return { now, best };
  }

  // ---- parts ----
  const num = (v, label, note = "", cls = "") => `<div class="vhx-num ${cls}"><b>${v}</b><span>${label}</span>${note ? `<small>${note}</small>` : ""}</div>`;
  function season(st, all, picked) {
    const today = fromKey(keyOf(Date.now())), hours = V.hours();
    const oldest = all.list[0] ? fromKey(all.list[0].day) : today, whole = Math.max(7, Math.round((today - oldest) / 864e5) + 1), days = st.range ? Math.min(st.range, Math.max(st.range === 7 ? 7 : 14, st.range)) : whole;
    const from = addDays(today, -(days - 1)), now = picked.filter((e) => e.at >= from), before = st.range ? picked.filter((e) => e.at < from && e.at >= addDays(from, -days)) : [];
    const plain = !st.type && !st.map, minutes = (list, a, b) => { if (!plain) return list.reduce((s, e) => s + (Number(e.r.seconds) || 0), 0); let s = 0; for (const [k, v] of Object.entries(hours.days)) { const d = fromKey(k); if (d >= a && d <= b) s += v; } return s || list.reduce((x, e) => x + (Number(e.r.seconds) || 0), 0); };
    const secs = st.range ? minutes(now, from, today) : plain && hours.total ? hours.total : minutes(now, from, today), was = st.range ? minutes(before, addDays(from, -days), addDays(from, -1)) : 0;
    const pbs = now.filter((e) => e.pb).length, trained = new Set(plain ? [...Object.keys(hours.days).filter((k) => hours.days[k] > 0), ...all.list.map((e) => e.day)] : picked.map((e) => e.day)), sk = streaks(trained);
    const vs = (a, b, f) => { if (!st.range || !b) return ""; const d = a - b; return Math.abs(d) < 0.5 ? "same as the period before" : `<em class="${d > 0 ? "is-up" : "is-down"}">${d > 0 ? "+" : "−"}${f(Math.abs(d))}</em> on the ${days} days before`; };
    // the chart: x = day, y = share of that drill's best; dots of one day fan out inside its column
    const W = 100 / days, byDay = new Map();
    for (const e of now) { if (!byDay.has(e.day)) byDay.set(e.day, []); byDay.get(e.day).push(e); }
    // the scale starts just under your weaker runs (one in twenty may sit on the floor), so the plot uses its height
    const sh = now.map((e) => e.share).filter((x) => x != null).sort((a, b) => a - b), lo = Math.max(0, Math.min(0.8, Math.floor(((sh[Math.floor(sh.length * 0.05)] ?? 0.5) - 0.02) * 10) / 10)), Y = (s) => (1 - (Math.max(lo, Math.min(1, s)) - lo) / (1 - lo)) * 100;
    let cols = "", dots = "", form = "", area = "", maxMin = 1;
    const dayMin = (k, list) => (plain && hours.days[k] ? hours.days[k] : list.reduce((s, e) => s + (Number(e.r.seconds) || 0), 0)) / 60;
    for (let i = 0; i < days; i++) { const k = keyOf(addDays(from, i)); maxMin = Math.max(maxMin, dayMin(k, byDay.get(k) || [])); }
    const every = days <= 9 ? 1 : days <= 32 ? 5 : days <= 100 ? 14 : Math.ceil(days / 7), avg = [];
    for (let i = 0; i < days; i++) {
      const date = addDays(from, i), k = keyOf(date), list = byDay.get(k) || [], min = dayMin(k, list), x = (i + 0.5) * W, good = list.filter((e) => e.share != null), n = good.length;
      const tip = `${dayText(k)}: ${many(list.length, "run")}${min >= 1 ? `, ${Math.round(min)} min` : ""}${list.filter((e) => e.pb).length ? `, ${many(list.filter((e) => e.pb).length, "personal best")}` : ""}`;
      const lab = (days - 1 - i) % every === 0;
      cols += `<button type="button" class="vhx-col${list.length ? "" : " is-off"}${st.day === k ? " is-on" : ""}${i > days * 0.8 ? " is-r" : i < days * 0.15 ? " is-l" : ""}" data-day="${k}" style="left:${(i * W).toFixed(3)}%;width:${W.toFixed(3)}%" ${list.length ? "" : 'tabindex="-1" disabled'} aria-label="${esc(tip)}" data-tip="${esc(tip)}"><i style="height:${min ? Math.max(6, (min / maxMin) * 100).toFixed(0) : 0}%"></i>${lab ? `<em>${days <= 9 ? (i === days - 1 ? "Today" : WD[date.getDay()].slice(0, 3)) : i === days - 1 ? "Today" : esc(V.day(date))}</em>` : ""}</button>`;
      good.forEach((e, j) => { const spread = Math.min(W * 0.7, 3.2), dx = n > 1 ? (j / (n - 1) - 0.5) * spread : 0; dots += `<i class="vhx-dot${e.pb ? " is-pb" : ""}" style="left:${(x + dx).toFixed(2)}%;top:${Y(e.share).toFixed(1)}%"></i>`; });
      if (n) avg.push([x, good.reduce((s, e) => s + e.share, 0) / n]);
    }
    avg.forEach(([x, s], i) => { const w = avg.slice(Math.max(0, i - 2), i + 1), v = w.reduce((a, b) => a + b[1], 0) / w.length; form += `${i ? " L" : "M"}${x.toFixed(2)},${Y(v).toFixed(2)}`; if (i === avg.length - 1) { season.form = v; area = `${form} L${x.toFixed(2)},100 L${avg[0][0].toFixed(2)},100Z`; } });
    const top = [...now.reduce((m, e) => m.set(e.d.mapId, (m.get(e.d.mapId) || 0) + 1), new Map())].sort((a, b) => b[1] - a[1]).find(([id]) => MAPS[id])?.[0];
    return `<section class="vhx-season" aria-label="Your training over time">
      <div class="vhx-art" style="background-image:url('${cover(st.map && st.map !== "range" ? st.map : top)}')"></div>
      <div class="vhx-nums">
        ${num(now.length.toLocaleString("en-US"), "runs", vs(now.length, before.length, (x) => x), "is-big")}<div class="vhx-slab">
        ${num(esc(span(secs)), "trained", vs(secs / 60, was / 60, (x) => Math.round(x) + " min"))}
        ${num(pbs, pbs === 1 ? "personal best" : "personal bests", vs(pbs, before.filter((e) => e.pb).length, (x) => x), "is-gold")}
        ${num(many(sk.now, "day"), "streak", sk.best > 1 ? `longest ${many(sk.best, "day")}` : "", sk.now ? "" : "is-dim")}</div>
      </div>
      <div class="vhx-chart">
        <header><h2>Every run against your best</h2>${avg.length > 1 ? `<p>${Math.round(season.form * 100)}% of your best on your last days</p>` : ""}
          <div class="vhx-ranges" role="group" aria-label="Period">${RANGES.map(([n, l]) => `<button type="button" data-range="${n}" class="${st.range === n ? "is-on" : ""}" aria-pressed="${st.range === n}">${l}</button>`).join("")}</div></header>
        <div class="vhx-plot${now.length > 150 ? " is-dense" : ""}"><span class="vhx-y" style="top:0"><em>Best</em></span><span class="vhx-y" style="top:50%"><em>${Math.round((1 + lo) * 50)}%</em></span><span class="vhx-y" style="top:100%"><em>${Math.round(lo * 100)}%</em></span>
          ${avg.length > 1 ? `<svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><defs><linearGradient id="vhx-fill" x2="0" y2="1"><stop stop-color="#ff4655" stop-opacity=".34"/><stop offset="1" stop-color="#ff4655" stop-opacity="0"/></linearGradient></defs><path class="a" d="${area}"/><path d="${form}"/></svg>` : ""}${dots}</div>
        <div class="vhx-cols">${cols}</div>
        ${now.length ? "" : `<p class="vhx-quiet">No runs in this period.</p>`}
        <footer><span><i class="k-run"></i>Run</span><span><i class="k-pb"></i>Personal best</span><span><i class="k-form"></i>Your form</span><span><i class="k-min"></i>Minutes trained</span><span class="vhx-hint">Pick a day to see its runs</span></footer>
      </div></section>`;
  }
  // next to the title: what got better, and where the most points are waiting (one click plays it)
  function picks(all) {
    const l = [...all.drills.values()].filter((d) => d.type && d.last && d.runs.length > 2);
    const up = l.filter((d) => d.gain >= 1).sort((a, b) => b.gain - a.gain)[0], gap = l.filter((d) => d !== up && d.last.share < 0.97).sort((a, b) => a.last.share - b.last.share)[0];
    const plate = (d, kind, label, big, note) => `<button type="button" class="vhx-pick is-${kind}" ${kind === "gap" ? "data-play" : "data-task"}="${esc(d.code)}" style="--pic:url('${cover(d.mapId)}')"><span><small>${label}</small><b>${esc(d.name)}</b><small>${note}</small></span><strong>${big}</strong>${kind === "gap" ? `<i>${VCI("play")}</i>` : ""}</button>`;
    return `<div class="vhx-picks">${up ? plate(up, "up", "Most improved", `+${up.gain.toFixed(0)}%`, `${mapName(up.mapId)}, best ${say(up.best, up.isTime)}`) : ""}${gap ? plate(gap, "gap", "Win it back", `${(gap.last.share * 100).toFixed(0)}%`, `of your best ${say(gap.best, gap.isTime)}, last run`) : ""}</div>`;
  }
  function filters(st, all) {
    const n = (f) => all.list.filter(f).length, types = [...new Set(all.list.map((e) => e.d.type))].map((t) => [t, n((e) => e.d.type === t)]).sort((a, b) => b[1] - a[1]);
    if (types.length < 2 && all.drills.size < 2) return "";
    const maps = [...new Set(all.list.map((e) => (MAPS[e.d.mapId] ? e.d.mapId : "range")))].map((m) => { const l = all.list.filter((e) => (MAPS[e.d.mapId] ? e.d.mapId : "range") === m && (!st.type || e.d.type === st.type)); return [m, l.length, l.reduce((s, e) => s + (Number(e.r.seconds) || 0), 0)]; }).filter((m) => m[1]).sort((a, b) => b[2] - a[2]);
    const total = maps.reduce((s, m) => s + m[2], 0) || 1;
    return `<nav class="vhx-filter" aria-label="Filter your history">
      <div class="vhx-maps">${maps.map(([m, c, s]) => `<button type="button" data-map="${m}" class="${st.map === m ? "is-on" : ""}" aria-pressed="${st.map === m}" style="--w:${Math.max(0.5, (s / total) * 10).toFixed(2)};--pic:url('${art(m)}')" title="${esc(`${mapName(m === "range" ? null : m)}: ${many(c, "run")}, ${span(s)}`)}"><strong>${mapName(m === "range" ? null : m)}</strong><span>${esc(span(s))}</span></button>`).join("")}</div>
      <div class="vhx-types"><button type="button" data-type="" class="${st.type ? "" : "is-on"}" aria-pressed="${!st.type}">All drills <em>${all.list.length}</em></button>${types.map(([t, c]) => `<button type="button" data-type="${esc(t)}" class="${st.type === t ? "is-on" : ""}" aria-pressed="${st.type === t}">${typeName(t)} <em>${c}</em></button>`).join("")}
        ${st.type || st.map || st.day ? `<button type="button" class="vhx-clear" data-clear>Clear ${VCI("close")}</button>` : ""}</div></nav>`;
  }
  const delta = (e) => (e.delta == null || Math.abs(e.delta) < 0.05 ? "" : `<em class="vcd-delta ${e.delta > 0 ? "is-up" : "is-down"}" title="Against the run before">${e.delta > 0 ? "+" : "−"}${Math.abs(e.delta).toFixed(1)}%</em>`);
  function line(d) { // a drill's own progress: your runs and the gold line of your best
    const vs = d.runs.filter((e) => e.v != null).slice(-40);
    if (vs.length < 2) return `<span class="vhx-line is-none">${vs.length ? "One run so far" : "Not finished yet"}</span>`;
    const a = vs.map((e) => e.v), lo = Math.min(...a), hi = Math.max(...a), k = hi - lo || 1, X = (i) => 2 + (i / (vs.length - 1)) * 96, Y = (v) => { const q = (v - lo) / k; return 6 + (d.isTime ? q : 1 - q) * 88; };
    let p = "", s = "", top = null;
    a.forEach((v, i) => { p += `${i ? " L" : "M"}${X(i).toFixed(1)},${Y(v).toFixed(1)}`; const b = top == null || (d.isTime ? v < top : v > top); s += i ? ` L${X(i).toFixed(1)},${Y(top).toFixed(1)}` : `M${X(0)},${Y(v).toFixed(1)}`; if (b) { top = v; s += ` L${X(i).toFixed(1)},${Y(v).toFixed(1)}`; } });
    return `<span class="vhx-line" title="Your last ${vs.length} runs, your best in gold"><svg viewBox="0 0 100 100" preserveAspectRatio="none" aria-hidden="true"><path class="f" d="${p} L98,100 L2,100Z"/><path class="p" d="${p}"/><path class="s" d="${s}"/></svg><i style="left:98%;top:${Y(a.at(-1)).toFixed(1)}%"></i></span>`;
  }
  function drillsPart(st, picked) {
    const byCode = [...new Set(picked.map((e) => e.d))], H = V.hours().codes, secs = (d) => Math.max(H[d.code] || 0, d.secs);
    const sort = { last: (a, b) => b.lastAt - a.lastAt, runs: (a, b) => b.runs.length - a.runs.length || b.lastAt - a.lastAt, gain: (a, b) => b.gain - a.gain, gap: (a, b) => b.off - a.off }[st.sort];
    byCode.sort(sort);
    const show = byCode.slice(0, st.drills);
    return `<section class="vhx-drills"><header class="vhx-h"><h2>Drills</h2><p>${many(byCode.length, "drill")} played</p>
        ${byCode.length > 2 ? `<div class="vhx-sort" role="group" aria-label="Sort drills">${SORTS.map(([id, l]) => `<button type="button" data-sort="${id}" class="${st.sort === id ? "is-on" : ""}" aria-pressed="${st.sort === id}">${l}</button>`).join("")}</div>` : ""}</header>
      <div class="vhx-table">${show.map((d, i) => { const canPlay = !!d.type; return `<article class="vhx-drill" data-task="${esc(d.code)}" tabindex="0" aria-label="${esc(d.name)}, all its records" style="--pic:url('${cover(d.mapId)}')">
        <span class="vhx-no" aria-hidden="true">${i + 1}</span>
        <span class="vhx-pic" style="background-image:url('${art(d.mapId)}')"><canvas data-plan="${esc(d.code)}" aria-hidden="true"></canvas></span>
        <span class="vhx-name"><b>${esc(d.name)}</b><small>${typeName(d.type)} · ${mapName(d.mapId)}${d.ver ? " · " + d.ver : ""}</small><small>${many(d.runs.length, "run")}, ${esc(span(secs(d)))} · ${V.ago(d.lastAt)}</small></span>
        ${line(d)}
        <span class="vhx-v is-best"><b>${say(d.best, d.isTime)}</b><small>best${d.gain >= 0.5 ? `, <em class="is-up">+${d.gain.toFixed(0)}%</em>` : ""}</small></span>
        <span class="vhx-v"><b>${d.last ? say(d.last.v, d.isTime) : "—"}</b><small>${d.last ? (d.last.share >= 0.9995 ? "last, level with best" : `last run, ${(d.last.share * 100).toFixed(0)}% of best`) : "no finished run"}</small></span>
        ${canPlay ? `<button type="button" class="vhx-play" data-play="${esc(d.code)}" aria-label="Play ${esc(d.name)}">${VCI("play")}<span>Play</span></button>` : "<span></span>"}</article>`; }).join("")}</div>
      ${byCode.length > show.length ? `<button type="button" class="vhx-more" data-moredrills>Show ${Math.min(12, byCode.length - show.length)} more of ${byCode.length}</button>` : ""}</section>`;
  }
  function verdict(e) {
    if (e.dnf) return `<span class="vhx-verdict">${e.r.end === "died" ? "Eliminated" : e.r.end === "time" ? "Time ran out" : "Not finished"}</span>`;
    if (e.pb) return `<span class="vhx-verdict is-pb">${VCI("record")}Personal best</span>`;
    if (e.first) return `<span class="vhx-verdict">First run</span>`;
    return `<span class="vhx-verdict">${delta(e) || "Level"}</span>`;
  }
  const pct = (v) => (Number.isFinite(v) ? Math.round(v) + "%" : null);
  const statsOf = (r) => [["Accuracy", pct(r.accuracy)], ["First shot", pct(r.firstShotHitRate)], ["Avg kill", Number.isFinite(r.avgKillTime) && r.avgKillTime > 0 ? Math.round(r.avgKillTime) + " ms" : null], ["Kills", Number.isFinite(r.killed) && r.total ? `${r.killed}/${r.total}` : null], ["Headshots", Number.isFinite(r.headshots) ? String(r.headshots) : null], ["Damage taken", Number.isFinite(r.damage) && r.damage > 0 ? String(Math.round(r.damage)) : null]].filter((x) => x[1] != null);
  function feed(st, picked, known) {
    const list = picked.filter((e) => !st.day || e.day === st.day).reverse(), show = list.slice(0, st.shown), days = new Map();
    for (const e of show) { if (!days.has(e.day)) days.set(e.day, []); days.get(e.day).push(e); }
    const count = (k) => list.filter((e) => e.day === k);
    return `<section class="vhx-feed"><header class="vhx-h"><h2>${st.day ? esc(dayText(st.day)) : "Recent runs"}</h2><p>${st.day ? `${many(list.length, "run")} that day` : "Newest first. Pick one for its details"}</p>${st.day ? `<div class="vhx-sort"><button type="button" data-day="">All days ${VCI("close")}</button></div>` : ""}</header>
      ${[...days].map(([k, l]) => { const c = count(k), pb = c.filter((e) => e.pb).length; return `<div class="vhx-day">${st.day ? "" : `<h3><b>${esc(dayText(k))}</b><span>${many(c.length, "run")}, ${esc(span(c.reduce((s, e) => s + (Number(e.r.seconds) || 0), 0)))}${pb ? ` · <em>${many(pb, "personal best")}</em>` : ""}</span></h3>`}
        ${l.map((e) => { const s = statsOf(e.r).slice(0, 3); return `<article class="vhx-run${e.pb ? " is-pb" : ""}${e.dnf ? " is-dnf" : ""}${st.activeId === e.r.id ? " is-active" : ""}" data-run="${esc(e.r.id)}" data-code="${esc(e.r.shareCode)}" tabindex="0" style="--pic:url('${art(e.d.mapId)}')">
          <time>${new Date(e.at).toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" })}</time><span class="vhx-name"><b>${esc(e.d.name)}</b><small>${typeName(e.d.type)} · ${mapName(e.d.mapId)}${e.d.ver ? " · " + e.d.ver : ""}</small></span>
          <span class="vhx-stats">${s.map(([a, b]) => `<span><b>${b}</b><small>${a}</small></span>`).join("")}</span>
          <span class="vhx-share" title="${e.share == null ? "" : Math.round(e.share * 100) + "% of your best"}"><i style="--v:${e.share == null ? 0 : Math.max(0.03, (e.share - 0.5) * 2).toFixed(3)}"></i></span>
          <span class="vhx-score">${e.v == null ? "—" : say(e.v, e.d.isTime)}</span>${verdict(e)}
          ${known.has(e.r.id) ? `<button type="button" class="vhx-del" data-del="${esc(e.r.id)}" title="Delete this run" aria-label="Delete this run">${VCI("delete")}</button>` : "<span></span>"}</article>`; }).join("")}</div>`; }).join("") || `<p class="vhx-quiet">No runs here.</p>`}
      ${list.length > show.length ? `<button type="button" class="vhx-more" data-more>Show 20 more</button>` : ""}</section>`;
  }
  function side(st, all, picked) {
    const last = picked.at(-1), bests = picked.filter((e) => e.pb).slice(-6).reverse();
    let html = "";
    if (last) {
      const d = last.d, gap = last.v == null ? "" : last.share >= 0.9995 ? "Your best on this drill" : `${d.isTime ? (last.v - d.best).toFixed(2) + " s" : Math.round(d.best - last.v).toLocaleString("en-US") + " points"} short of your best, ${say(d.best, d.isTime)}`;
      html += `<section class="vhx-last" style="--pic:url('${cover(d.mapId)}')"><div class="vhx-lastpic"><canvas data-plan="${esc(d.code)}" aria-hidden="true"></canvas><span>Last run, ${esc(V.ago(last.at))}</span></div>
        <h2>${esc(d.name)}</h2><p class="vhx-big${last.pb ? " is-pb" : ""}">${last.v == null ? "Not finished" : say(last.v, d.isTime)}${delta(last)}</p><p class="vhx-gap">${gap}</p>
        <dl>${statsOf(last.r).map(([a, b]) => `<div><dt>${a}</dt><dd>${b}</dd></div>`).join("")}</dl>
        <div class="vhx-acts">${d.type ? `<button type="button" class="vc-cta" data-play="${esc(d.code)}"><span>Play again</span></button>` : ""}<button type="button" class="vc-btn" data-task="${esc(d.code)}">All its records</button></div></section>`;
    }
    if (bests.length) html += `<section class="vhx-bests"><h2>Latest bests</h2><ol>${bests.map((e) => `<li data-run="${esc(e.r.id)}" data-code="${esc(e.r.shareCode)}" tabindex="0" style="--pic:url('${art(e.d.mapId)}')"><span><b>${esc(e.d.name)}</b><small>${V.ago(e.at)}</small></span><span><b>${say(e.v, e.d.isTime)}</b><small>${e.d.isTime ? "−" + e.over.toFixed(2) + " s" : "+" + Math.round(e.over).toLocaleString("en-US")}</small></span></li>`).join("")}</ol></section>`;
    return html;
  }
  function year(st, all) { // half a year of training days; the game keeps these for good
    const H = V.hours().days, runs = new Map(); for (const e of all.list) runs.set(e.day, (runs.get(e.day) || 0) + 1);
    const today = fromKey(keyOf(Date.now())), start = addDays(today, -((today.getDay() + 6) % 7) - 25 * 7), cells = [], months = [];
    let secs = 0, on = 0, m = -1, max = 1;
    for (let i = 0; i < 182; i++) max = Math.max(max, H[keyOf(addDays(start, i))] || 0);
    for (let i = 0; i < 182; i++) {
      const d = addDays(start, i), k = keyOf(d), s = H[k] || 0, n = runs.get(k) || 0;
      if (i % 7 === 0 && d.getMonth() !== m) { m = d.getMonth(); if (!months.length || i / 7 - months.at(-1)[0] > 2) months.push([i / 7, d.toLocaleDateString("en-GB", { month: "long" })]); }
      if (d > today) { cells.push("<i class='is-next'></i>"); continue; }
      if (s || n) { on++; secs += s; }
      cells.push(`<i${n ? ` data-day="${k}"` : ""} class="${s || n ? "is-on" : ""}${st.day === k ? " is-picked" : ""}" style="--a:${s || n ? (0.28 + 0.72 * Math.sqrt((s || 60) / max)).toFixed(2) : 0}" title="${esc(`${V.day(d)}: ${s ? span(s) : "no training"}${n ? `, ${many(n, "run")}` : ""}`)}"></i>`);
    }
    if (!on) return "";
    return `<section class="vhx-year"><header class="vhx-h"><h2>Training days</h2><p>${many(on, "day")} in the last six months, ${esc(span(secs))}</p></header>
      <div class="vhx-heat"><div class="vhx-months">${months.map(([c, l]) => `<span style="grid-column:${c + 1} / span 3">${l}</span>`).join("")}</div><div class="vhx-cells">${cells.join("")}</div></div></section>`;
  }

  // ---- draw + events ----
  const states = new WeakMap();
  let shownSt = null;
  function draw(st) {
    const el = st.el, all = read(), enter = !st.drawn && !still() && !busy();
    const picked = all.list.filter((e) => (!st.type || e.d.type === st.type) && (!st.map || (MAPS[e.d.mapId] ? e.d.mapId : "range") === st.map));
    const known = new Set((st.data.days || []).flatMap((d) => d.rows.map((r) => r.id)));
    if (st.range == null) { const first = all.list[0]?.at || Date.now(), age = (Date.now() - first) / 864e5; st.range = age > 30 ? 30 : age > 7 ? 0 : 7; }
    const since = all.list[0] ? V.day(all.list[0].at) : "", h = V.hours(), focus = doc.activeElement?.closest?.(".vc-career button") && el.contains(doc.activeElement) ? Object.entries(doc.activeElement.dataset)[0] : null;
    el.innerHTML = `<div class="vc-career${enter ? " is-entering" : ""}">
      <header class="vc-sh vhx-sh${enter ? " vc-sh-in" : ""}"><div class="vc-sh-row"><div class="vc-sh-main"><h1 class="vc-sh-title">Career</h1>
        <p class="vc-sh-kicker">${all.list.length >= 300 ? "Your last 300 runs" : many(all.list.length, "run")} since ${esc(since)}, on ${many(all.drills.size, "drill")}${h.total ? `. ${esc(span(h.total))} trained in all` : ""}</p></div>${picks(all)}
        <div class="vc-sh-meta"><div class="vc-sh-keys"><kbd class="vc-kbd">Esc</kbd><span>Back</span></div></div></div></header>
      ${season(st, all, picked)}${filters(st, all)}
      <div class="vhx-body"><div class="vhx-main">${drillsPart(st, picked)}${feed(st, picked, known)}</div><div class="vhx-side">${side(st, all, picked)}</div></div>
      ${year(st, all)}</div>`;
    st.drawn = true;
    for (const c of el.querySelectorAll("canvas[data-plan]")) V.mount(c, c.dataset.plan, c.closest(".vhx-last") ? { fw: 0.9, fh: 0.84 } : { fw: 0.94, fh: 0.9, unit: 3.2 });
    if (focus) el.querySelector(`button[data-${focus[0]}="${CSS.escape(focus[1])}"]`)?.focus({ preventScroll: true });
    if (enter) setTimeout(() => el.querySelector(".vc-career.is-entering")?.classList.remove("is-entering"), 2600);
  }
  function bind(st) {
    const el = st.el, redraw = () => draw(st);
    const openRun = (n) => { const id = n.dataset.run, a = st.data.actions; if ((st.data.days || []).some((d) => d.rows.some((r) => r.id === id))) { st.activeId = id; a?.openRun?.(id); } else a?.openTask?.(n.dataset.code); };
    el.addEventListener("click", (ev) => {
      if (st.failed) return;
      const t = ev.target, a = st.data.actions, on = (sel) => t.closest(sel);
      let n;
      if ((n = on("[data-del]"))) { ev.stopPropagation(); a?.deleteRun?.(n.dataset.del); }
      else if ((n = on("[data-play]"))) a?.play?.(n.dataset.play);
      else if ((n = on("[data-range]"))) { st.range = Number(n.dataset.range); st.day = ""; redraw(); }
      else if ((n = on("[data-type]"))) { st.type = st.type === n.dataset.type ? "" : n.dataset.type; st.shown = 20; st.drills = 8; redraw(); }
      else if ((n = on("[data-map]"))) { st.map = st.map === n.dataset.map ? "" : n.dataset.map; st.shown = 20; st.drills = 8; redraw(); }
      else if (on("[data-clear]")) { st.type = st.map = st.day = ""; redraw(); }
      else if ((n = on("[data-day]"))) { st.day = st.day === n.dataset.day ? "" : n.dataset.day; st.shown = 20; redraw(); if (st.day) el.querySelector(".vhx-feed")?.scrollIntoView({ block: "start", behavior: still() ? "auto" : "smooth" }); }
      else if ((n = on("[data-sort]"))) { st.sort = n.dataset.sort; redraw(); }
      else if (on("[data-moredrills]")) { st.drills += 12; redraw(); }
      else if (on("[data-more]")) { st.shown += 20; if (st.data.hasMore) a?.loadMore?.(); redraw(); }
      else if ((n = on("[data-run]"))) openRun(n);
      else if ((n = on("[data-task]"))) a?.openTask?.(n.dataset.task);
    });
    el.addEventListener("keydown", (ev) => {
      if (st.failed || ev.key !== "Enter" || ev.target.closest("button")) return;
      const n = ev.target.closest("[data-run], [data-task]");
      if (n) n.dataset.run ? openRun(n) : st.data.actions?.openTask?.(n.dataset.task);
    });
  }
  // Esc steps back one level: the picked day, then the map, then the type; after that the lobby takes it.
  doc.addEventListener("keydown", (ev) => {
    const st = shownSt;
    if (ev.key !== "Escape" || !st?.el.isConnected || st.failed || st.data.drawerOpen || busy() || !st.el.getClientRects().length || doc.querySelector(".hall-dialog, .tw-modal, .al-trainer-shell.al-session-active")) return;
    if (st.day) st.day = ""; else if (st.map) st.map = ""; else if (st.type) st.type = ""; else return;
    ev.preventDefault(); ev.stopImmediatePropagation(); draw(st);
  }, true);
  let orig = globalThis.__aimHistoryBoard;
  function render(el, input) {
    if (!el) return;
    let st = states.get(el);
    if (!st) { st = { el, shown: 20, drills: 8, sort: "last", type: "", map: "", day: "", range: null, activeId: "", drawn: false, failed: false, data: input }; states.set(el, st); bind(st); }
    if (st.failed) return orig?.render?.(el, input);
    st.data = input; shownSt = st;
    if (!input.drawerOpen) st.activeId = "";
    try { draw(st); } catch (e) { console.error("vc career:", e); st.failed = true; orig?.render?.(el, input); }
  }
  const mine = { render };
  try { Object.defineProperty(globalThis, "__aimHistoryBoard", { configurable: true, get: () => mine, set: (v) => { if (v !== mine) orig = v; } }); } catch (e) { console.error("vc career hook:", e); }

  // ---- nothing played yet: one drill to start with, and the game's own two ways in ----
  const FIRST = "026d12c2f102811b"; // Grid shooting, one minute, no setup
  function empty() {
    const box = doc.querySelector(".hall-center.rov .rov-empty");
    if (!box?.getClientRects().length || box.querySelector(":scope > .vhx-empty")) return;
    const n = doc.createElement("div");
    box.classList.add("has-vhx"); // career.css: hides the page's own empty text (a :has() here restyled the whole page on every insert)
    n.className = "vc-career vhx-empty";
    n.innerHTML = `<header class="vc-sh vhx-sh"><div class="vc-sh-row"><div class="vc-sh-main"><h1 class="vc-sh-title">Career</h1><p class="vc-sh-kicker">Starts with your first run</p></div><div class="vc-sh-meta"><div class="vc-sh-keys"><kbd class="vc-kbd">Esc</kbd><span>Back</span></div></div></div></header>
      <section class="vhx-start"><div class="vhx-startpic"><canvas data-plan="${FIRST}" aria-hidden="true"></canvas></div><div class="vhx-starttext"><h2>Set your first score</h2>
        <p>Every run you finish is kept on this PC: your best on each drill, how you improve on it, and the days you train.</p><p>A good first one is Grid shooting: three targets on a five by five grid, one minute.</p>
        <div class="vhx-acts"><button type="button" class="vc-cta" data-go="go-ball"><span>Go to target tasks</span></button><button type="button" class="vc-btn" data-go="go-workshop">Go to VALORANT Training</button></div></div></section>`;
    n.addEventListener("click", (ev) => { const b = ev.target.closest("[data-go]"); if (b) box.querySelector(`.rov-empty-acts [data-action="${b.dataset.go}"]`)?.click(); });
    box.prepend(n);
    V.mount(n.querySelector("canvas"), FIRST, { fw: 0.8, fh: 0.86 });
  }
  let queued = 0;
  const look = () => { if (!queued) queued = requestAnimationFrame(() => { queued = 0; if (!busy()) empty(); }); };
  const start = () => { (window.__aimWatchPage || ((f) => new MutationObserver(f).observe(doc.body, { childList: true, subtree: true })))(look, { childList: true, subtree: true }); look(); };
  if (doc.readyState === "loading") doc.addEventListener("DOMContentLoaded", start); else start();
})();
