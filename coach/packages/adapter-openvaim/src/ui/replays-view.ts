// The Replays screen: every analysed match as a card, with sort and filters, in the look of the VALORANT client's
// collection and career screens. Pure DOM from the MatchSummary contract; never uses innerHTML for data; knows
// nothing about openVaim (where it sits, when it closes and where map art lives come from hooks/ through the runtime).
// Two layouts from one view: full (under a top bar, to the screen's edges) or embedded (over a given rect, such as a
// lobby stage); container queries fit the layout to whatever size it gets.
// Cost: cards are built once per matchList (and only while the screen is open), filters just toggle `hidden` and
// CSS `order`, cards off screen skip rendering (content-visibility), and the intro plays once per open.
import type { ImportPick, ImportStatus, MatchSummary } from "@vaim-coach/contracts";
import { ensureReplaysStyles } from "./replays-styles.js";

export type ReplaysSort = "recent" | "mistakes";
export type ResultFilter = "all" | "win" | "loss";

export interface ReplaysHandlers {
  /** A ready card was clicked. */
  onWatch(matchId: string): void;
  /** The screen closed (back button, Esc or hide()). */
  onClose(): void;
  /** Map art to try for a map, best first, before the match's own mapImage. */
  art?(map: string): string[];
  /** Import button (files or a folder): Coach opens its own picker. Without it the screen has no Import. */
  onImport?(pick: ImportPick): void;
}

/** An embedded screen's place, in viewport pixels. */
export interface ReplaysRect { top: number; left: number; width: number; height: number }

export interface ReplaysView {
  readonly element: HTMLElement;
  /** Newest first, as Coach sends it. Rendered now if the screen is open, else on the next open. */
  setMatches(matches: readonly MatchSummary[]): void;
  /** How the running Import goes (picking, importing, done, canceled, failed). */
  setImportStatus(status: ImportStatus): void;
  /** Opens the screen: full width from `top` down, or embedded over a rect. */
  show(at?: number | ReplaysRect): void;
  /** Moves an embedded screen (its host resized). */
  place(rect: ReplaysRect): void;
  hide(): void;
  isOpen(): boolean;
  destroy(): void;
}

/** How long the open intro may run before its animations are dropped (last card delay + duration, with margin). */
export const REPLAYS_INTRO_MS = 1500;
/** Only this many cards stagger in; the rest come with the last of them. */
export const STAGGER_CAP = 12;
export const EMPTY_TEXT = "Play a VALORANT match and Coach picks it up, or import .vrf files.";

/** The line under Import for a status; "" when there is nothing to say. */
export function importText(s: ImportStatus | null): string {
  if (!s || s.state === "canceled") return "";
  if (s.state === "picking") return "Pick replays in the Coach window";
  if (s.state === "importing") return "Importing…";
  if (s.state === "failed") return s.error ?? "Import failed";
  const parts = [s.added ? plural(s.added, "replay") + " added" : "", s.duplicates ? `${s.duplicates} already here` : "", s.rejected ? `${s.rejected} skipped` : ""];
  return parts.filter(Boolean).join(" · ") || "No replays found";
}

const STATUS_TEXT: Record<MatchSummary["status"], string> = {
  ready: "Ready", analyzing: "Analyzing", waiting_for_parser: "Waiting for the replay parser", failed: "Analysis failed",
};
const RESULT_TEXT = { win: "Victory", loss: "Defeat", draw: "Draw" } as const;
const MONTHS = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
const SVG = "http://www.w3.org/2000/svg";

/** "Just now", "12m ago", "3h ago", "Yesterday", "4d ago", then "Dec 4" (with the year if it is not this year). */
export function relTime(at: number | null, now = Date.now()): string {
  if (at === null || !Number.isFinite(at)) return "";
  const s = Math.max(0, (now - at) / 1000);
  if (s < 60) return "Just now";
  if (s < 3600) return `${Math.floor(s / 60)}m ago`;
  if (s < 86400) return `${Math.floor(s / 3600)}h ago`;
  const days = Math.floor(s / 86400);
  if (days === 1) return "Yesterday";
  if (days < 7) return `${days}d ago`;
  const d = new Date(at);
  return `${MONTHS[d.getMonth()] ?? ""} ${d.getDate()}${d.getFullYear() === new Date(now).getFullYear() ? "" : `, ${d.getFullYear()}`}`;
}

/** One match, with every field re-checked (the page only checks the envelope; rule 3). */
interface Row {
  id: string; map: string | null; mapKey: string; img: string | null; mode: string | null; at: number | null;
  score: string | null; result: "win" | "loss" | "draw" | null; agent: string | null; rounds: number | null;
  mistakes: number; fresh: number; status: MatchSummary["status"]; index: number;
}

const text = (v: unknown, max: number): string | null => (typeof v === "string" && v.trim() ? v.trim().slice(0, max) : null);
const count = (v: unknown): number => (Number.isInteger(v) && (v as number) >= 0 ? (v as number) : 0);
function httpsUrl(v: unknown): string | null {
  if (typeof v !== "string" || v.length > 512) return null;
  try { return new URL(v).protocol === "https:" ? v : null; } catch { return null; }
}

function toRow(m: MatchSummary, index: number): Row {
  const map = text(m.map, 64);
  return {
    id: m.matchId, map, mapKey: map ?? "", img: httpsUrl(m.mapImage), mode: text(m.mode, 64),
    at: typeof m.playedAt === "number" && Number.isFinite(m.playedAt) ? m.playedAt : null, score: text(m.score, 16),
    result: m.result === "win" || m.result === "loss" || m.result === "draw" ? m.result : null, agent: text(m.agent, 64),
    rounds: Number.isInteger(m.rounds) && (m.rounds as number) >= 0 ? m.rounds : null,
    mistakes: count(m.mistakes), fresh: count(m.unreviewed),
    status: m.status in STATUS_TEXT ? m.status : "failed", index,
  };
}

function el<K extends keyof HTMLElementTagNameMap>(tag: K, cls?: string, txt?: string): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (txt !== undefined) e.textContent = txt;
  if (e instanceof HTMLButtonElement) e.type = "button";
  return e;
}

/** A part of the intro: kit motion class, keyframe and stagger index. */
function part<T extends HTMLElement>(e: T, i: number, keyframe: string, delay = 0): T {
  e.classList.add("vc-anim");
  e.style.setProperty("--vc-i", String(i));
  e.style.setProperty("--vc-a", keyframe);
  if (delay) e.style.setProperty("--vc-d", `${delay}ms`);
  return e;
}

function svg(viewBox: string, d: string, cls: string, fill = false): SVGSVGElement {
  const s = document.createElementNS(SVG, "svg");
  s.setAttribute("viewBox", viewBox);
  s.setAttribute("class", cls);
  s.setAttribute("aria-hidden", "true");
  const p = document.createElementNS(SVG, "path");
  p.setAttribute("d", d);
  if (fill) p.setAttribute("fill", "currentColor");
  else { p.setAttribute("fill", "none"); p.setAttribute("stroke", "currentColor"); p.setAttribute("stroke-width", "1.6"); }
  s.append(p);
  return s;
}

/** A stable hue per map, for the art fallback tile. */
function hue(key: string): number {
  let h = 7;
  for (let i = 0; i < key.length; i++) h = (h * 31 + key.charCodeAt(i)) % 3600;
  return 190 + (h % 140); // blue → violet → magenta: stays in the client's palette
}

const plural = (n: number, one: string, many = `${one}s`) => `${n} ${n === 1 ? one : many}`;

function mistakeChip(r: Row): HTMLElement | null {
  if (r.status !== "ready" && r.mistakes === 0) return null;
  if (r.mistakes === 0) return el("span", "vc-chip vc-chip-teal vc-rp-chip", "Clean");
  if (r.fresh > 0) return el("span", "vc-chip vc-chip-coral vc-rp-chip", `${plural(r.mistakes, "mistake")} · ${r.fresh} new`);
  return el("span", "vc-chip vc-rp-chip", `${plural(r.mistakes, "mistake")} · reviewed`);
}

export function createReplays(host: HTMLElement, handlers: ReplaysHandlers): ReplaysView {
  ensureReplaysStyles(host.ownerDocument);
  const root = el("section", "vc-root vc-rp vc-scroll");
  root.setAttribute("role", "region");
  root.setAttribute("aria-label", "Replays");
  root.hidden = true;
  root.dataset.state = "closed";
  // Keys and clicks on the screen must not reach the game's hotkeys or lobby handlers.
  for (const type of ["keydown", "keyup", "keypress", "pointerdown", "wheel"]) root.addEventListener(type, (e) => e.stopPropagation(), { passive: true });
  host.appendChild(root);

  let rows: Row[] | null = null;
  let dirty = true;
  let sort: ReplaysSort = "recent";
  let result: ResultFilter = "all";
  let map: string | null = null;
  let freshOnly = false;
  let introTimer: ReturnType<typeof setTimeout> | null = null;
  const cards = new Map<string, HTMLButtonElement>();

  const safe = (fn: () => void) => { try { fn(); } catch { /* never into the game */ } };

  // ── static frame ──
  const deco = el("div", "vc-rp-deco");
  deco.setAttribute("aria-hidden", "true");
  deco.append(el("i", "vc-rp-stripes"), el("i", "vc-rp-slash"), el("span", "vc-rp-ghost", "Replays"));

  const back = part(el("button", "vc-rp-back"), 0, "vc-from-left");
  back.append(svg("0 0 12 12", "M7.5 2 3.5 6l4 4", "vc-rp-back-ico"), el("span", undefined, "Back"), el("kbd", "vc-kbd", "Esc"));
  back.setAttribute("aria-label", "Close replays");
  back.addEventListener("click", (e) => { e.stopPropagation(); hide(); });

  const sub = part(el("p", "vc-rp-sub"), 4, "vc-fade");
  const headL = el("div", "vc-rp-headl");
  headL.append(
    back,
    part(el("span", "vc-label vc-label-gold vc-rp-kicker", "Coach · Match history"), 1, "vc-fade"),
    part(el("h1", "vc-rp-title", "Replays"), 1, "vc-wipe", 40),
    part(el("i", "vc-rp-bar"), 3, "vc-grow-x"),
    sub,
  );

  const stat = (key: string, label: string, i: number) => {
    const box = part(el("div", "vc-rp-stat"), i, "vc-drop");
    box.dataset.k = key;
    const value = el("strong", "vc-rp-stat-v");
    box.append(el("span", "vc-label", label), value);
    return { box, value };
  };
  const sMatches = stat("matches", "Matches", 2), sRecord = stat("record", "Record", 3), sReview = stat("review", "To review", 4);
  const stats = el("div", "vc-rp-stats");
  stats.append(sMatches.box, sRecord.box, sReview.box);
  // Import: Coach's own picker; the line under it says how it went
  const imp = part(el("div", "vc-rp-import"), 5, "vc-fade");
  const impNote = el("span", "vc-label vc-rp-import-note");
  impNote.setAttribute("role", "status");
  const impBtns: HTMLButtonElement[] = [];
  let impStatus: ImportStatus | null = null;
  let impTimer: ReturnType<typeof setTimeout> | null = null;
  if (handlers.onImport) {
    for (const [pick, label, cls] of [["files", "Import", "vc-btn vc-btn-sm"], ["folder", "Folder", "vc-btn-text"]] as const) {
      const b = el("button", `${cls} vc-rp-import-${pick}`, label);
      b.title = pick === "files" ? "Import .vrf replay files" : "Import every .vrf in a folder";
      b.addEventListener("click", (e) => { e.stopPropagation(); if (impBusy()) return; setImport({ state: "picking", added: 0, duplicates: 0, rejected: 0, error: null }); safe(() => handlers.onImport?.(pick)); });
      impBtns.push(b);
    }
    imp.append(...impBtns, impNote);
  } else imp.hidden = true;
  const impBusy = () => impStatus?.state === "picking" || impStatus?.state === "importing";
  function setImport(s: ImportStatus | null): void {
    if (impTimer !== null) clearTimeout(impTimer);
    impTimer = null;
    impStatus = s;
    impNote.textContent = importText(s);
    impNote.dataset.state = s?.state ?? "";
    for (const b of impBtns) b.disabled = impBusy();
    if (s && !impBusy()) impTimer = setTimeout(() => setImport(null), 7000);
  }

  const head = el("header", "vc-rp-head");
  head.append(headL, stats, imp);

  // ── filter bar ──
  const filters = part(el("nav", "vc-rp-filters"), 5, "vc-fade");
  filters.setAttribute("aria-label", "Sort and filter");
  const opt = (label: string, pressed: boolean, onPick: () => void, key?: string) => {
    const b = el("button", "vc-rp-opt", label);
    b.setAttribute("aria-pressed", String(pressed));
    if (key !== undefined) b.dataset.key = key;
    b.addEventListener("click", (e) => { e.stopPropagation(); safe(onPick); });
    return b;
  };
  const group = (label: string, seg: HTMLElement, cls = "") => {
    const g = el("div", `vc-rp-group${cls ? ` ${cls}` : ""}`);
    g.append(el("span", "vc-label", label), seg);
    return g;
  };
  const pressOnly = (seg: HTMLElement, pick: HTMLElement) => seg.querySelectorAll("button").forEach((b) => b.setAttribute("aria-pressed", String(b === pick)));

  const sortSeg = el("div", "vc-rp-seg");
  sortSeg.dataset.filter = "sort";
  for (const [key, label] of [["recent", "Recent"], ["mistakes", "Most mistakes"]] as const) {
    const b: HTMLButtonElement = opt(label, sort === key, () => { sort = key; pressOnly(sortSeg, b); apply(); }, key);
    sortSeg.append(b);
  }
  const resultSeg = el("div", "vc-rp-seg");
  resultSeg.dataset.filter = "result";
  for (const [key, label] of [["all", "All"], ["win", "Wins"], ["loss", "Losses"]] as const) {
    const b: HTMLButtonElement = opt(label, result === key, () => { result = key; pressOnly(resultSeg, b); apply(); }, key);
    resultSeg.append(b);
  }
  const mapSeg = el("div", "vc-rp-seg vc-rp-maps");
  mapSeg.dataset.filter = "map";
  const fresh = el("button", "vc-rp-toggle");
  fresh.append(el("i"), el("span", undefined, "New mistakes"));
  fresh.setAttribute("aria-pressed", "false");
  fresh.addEventListener("click", (e) => { e.stopPropagation(); freshOnly = !freshOnly; fresh.setAttribute("aria-pressed", String(freshOnly)); safe(apply); });
  const shown = el("span", "vc-label vc-rp-count");
  filters.append(group("Sort", sortSeg), group("Result", resultSeg), group("Map", mapSeg, "vc-rp-group-map"), fresh, shown);

  const grid = el("div", "vc-rp-grid");
  const note = el("div", "vc-rp-empty");
  note.hidden = true;
  const wrap = el("div", "vc-rp-wrap");
  wrap.append(head, filters, grid, note);
  root.append(deco, wrap);

  function emptyNote(title: string, body: string, clear: boolean): void {
    const mark = el("i", "vc-rp-empty-mark");
    mark.append(svg("0 0 16 16", "M6 4.5 11 8 6 11.5Z", "vc-rp-empty-ico", true));
    const parts: HTMLElement[] = [mark, el("h2", "vc-title vc-rp-empty-title", title), el("p", "vc-rp-empty-text", body)];
    if (clear) {
      const b = el("button", "vc-btn vc-btn-ghost", "Clear filters");
      b.addEventListener("click", (e) => { e.stopPropagation(); safe(clearFilters); });
      parts.push(b);
    }
    note.replaceChildren(...parts);
    note.hidden = false;
  }

  function clearFilters(): void {
    result = "all"; map = null; freshOnly = false;
    pressOnly(resultSeg, resultSeg.querySelector("button") as HTMLElement);
    fresh.setAttribute("aria-pressed", "false");
    buildMapChips();
    apply();
  }

  function card(r: Row): HTMLButtonElement {
    const ready = r.status === "ready";
    const b = el("button", "vc-rp-card");
    b.dataset.match = r.id;
    b.dataset.result = r.result ?? "none";
    b.dataset.status = r.status;
    b.disabled = !ready;
    const name = r.map ?? "Unknown map";
    const label = [name, r.result ? RESULT_TEXT[r.result] : null, r.score, r.agent,
      r.mistakes ? `${plural(r.mistakes, "mistake")}${r.fresh ? `, ${r.fresh} new` : ""}` : "no mistakes", ready ? null : STATUS_TEXT[r.status]];
    b.setAttribute("aria-label", label.filter(Boolean).join(", "));

    const art = el("div", "vc-rp-art");
    art.style.setProperty("--vc-rp-h", String(hue(r.mapKey || r.id)));
    art.append(el("span", "vc-rp-wm", name));
    // The game's own art first, then the match's; a picture that fails to load makes way for the next, then the tile.
    let found: string[] = [];
    if (r.map && handlers.art) safe(() => { found = handlers.art?.(r.map as string) ?? []; });
    const srcs = [...new Set([...found, ...(r.img ? [r.img] : [])])];
    if (srcs.length) {
      const img = el("img");
      img.alt = "";
      img.loading = "lazy";
      img.decoding = "async";
      let at = 0;
      img.addEventListener("error", () => { const next = srcs[++at]; if (next) img.src = next; else img.remove(); });
      img.src = srcs[0] as string;
      art.append(img);
    }
    art.append(el("i", "vc-rp-shade"));
    if (r.result) art.append(el("span", "vc-rp-res", RESULT_TEXT[r.result]));
    const when = el("span", "vc-rp-when", relTime(r.at));
    if (r.at !== null) when.title = new Date(r.at).toLocaleString();
    art.append(when);
    const title = el("div", "vc-rp-name");
    title.append(el("h3", "vc-rp-map", name));
    if (r.mode) title.append(el("span", "vc-rp-mode", r.mode));
    art.append(title);
    if (r.score) art.append(el("span", "vc-rp-score", r.score));
    if (ready) {
      const play = el("i", "vc-rp-play");
      play.append(svg("0 0 16 16", "M5.5 3.5 12 8l-6.5 4.5Z", "vc-rp-play-ico", true));
      art.append(play);
    } else {
      const state = el("div", "vc-rp-state");
      state.append(el("i", "vc-rp-spin"), el("span", "vc-rp-state-text", STATUS_TEXT[r.status]));
      art.append(state);
    }

    const body = el("div", "vc-rp-body");
    const who = (k: string, v: string) => { const w = el("div", "vc-rp-who"); w.append(el("span", "vc-label", k), el("strong", undefined, v)); return w; };
    body.append(who("Agent", r.agent ?? "—"), who("Rounds", r.rounds === null ? "—" : String(r.rounds)));
    const chip = mistakeChip(r);
    if (chip) body.append(chip);
    b.append(el("i", "vc-rp-edge"), art, body);
    if (ready) b.addEventListener("click", (e) => { e.stopPropagation(); safe(() => handlers.onWatch(r.id)); });
    return b;
  }

  function buildMapChips(): void {
    const maps = new Map<string, number>();
    for (const r of rows ?? []) maps.set(r.mapKey, (maps.get(r.mapKey) ?? 0) + 1);
    if (map !== null && !maps.has(map)) map = null;
    const chips: HTMLButtonElement[] = [];
    const all: HTMLButtonElement = opt("All maps", map === null, () => { map = null; pressOnly(mapSeg, all); apply(); }, "");
    chips.push(all);
    for (const key of [...maps.keys()].sort((a, b) => (a === "" ? 1 : b === "" ? -1 : a.localeCompare(b)))) {
      const b: HTMLButtonElement = opt(key || "Unknown", map === key, () => { map = key; pressOnly(mapSeg, b); apply(); }, key);
      chips.push(b);
    }
    mapSeg.replaceChildren(...chips);
  }

  function renderStats(): void {
    const list = rows ?? [];
    const w = list.filter((r) => r.result === "win").length, l = list.filter((r) => r.result === "loss").length, d = list.filter((r) => r.result === "draw").length;
    const fresh = list.reduce((n, r) => n + r.fresh, 0);
    stats.hidden = list.length === 0; // no zero tiles while loading or empty
    sMatches.value.textContent = String(list.length);
    const rec = (n: number, k: string, cls: string) => { const s = el("span", cls, String(n)); s.append(el("small", undefined, k)); return s; };
    sRecord.value.replaceChildren(rec(w, "W", "vc-rp-w"), rec(l, "L", "vc-rp-l"), rec(d, "D", "vc-rp-d"));
    sReview.value.textContent = String(fresh);
    sReview.box.dataset.on = String(fresh > 0);
    sub.textContent = rows === null ? "Loading your matches" : `${plural(list.length, "match", "matches")} · ${plural(fresh, "new mistake")}`;
  }

  function build(): void {
    dirty = false;
    cards.clear();
    renderStats();
    if (rows === null) {
      filters.hidden = true;
      note.hidden = true;
      grid.replaceChildren(...Array.from({ length: 8 }, (_, i) => part(el("i", "vc-rp-skel"), Math.min(i, STAGGER_CAP), "vc-rp-in", 320)));
      return;
    }
    filters.hidden = rows.length === 0;
    buildMapChips();
    const built = rows.map((r) => { const c = card(r); cards.set(r.id, c); return c; });
    grid.replaceChildren(...built);
    apply();
  }

  /** Filters by hiding cards and sorts with CSS order: no cards are rebuilt. */
  function apply(): void {
    if (!rows) return;
    if (rows.length === 0) { emptyNote("No replays yet", EMPTY_TEXT, false); shown.textContent = ""; return; }
    const keep = rows.filter((r) => (result === "all" || r.result === result) && (map === null || r.mapKey === map) && (!freshOnly || r.fresh > 0));
    const order = sort === "recent"
      ? [...keep].sort((a, b) => (b.at ?? -Infinity) - (a.at ?? -Infinity) || a.index - b.index)
      : [...keep].sort((a, b) => b.mistakes - a.mistakes || b.fresh - a.fresh || (b.at ?? -Infinity) - (a.at ?? -Infinity) || a.index - b.index);
    const rank = new Map(order.map((r, i) => [r.id, i]));
    for (const r of rows) {
      const c = cards.get(r.id);
      if (!c) continue;
      const i = rank.get(r.id);
      c.hidden = i === undefined;
      if (i !== undefined) { c.style.order = String(i); part(c, Math.min(i, STAGGER_CAP), "vc-rp-in", 320); }
    }
    shown.textContent = keep.length === rows.length ? plural(rows.length, "match", "matches") : `${keep.length} of ${rows.length}`;
    if (keep.length) note.hidden = true;
    else emptyNote("No matches", "Nothing matches these filters.", true);
  }

  function endIntro(): void {
    if (introTimer !== null) clearTimeout(introTimer);
    introTimer = null;
    delete root.dataset.intro;
  }
  function intro(): void {
    // Restart the one-shot intro: drop the attribute, force a style flush, set it again.
    delete root.dataset.intro;
    void root.offsetWidth;
    root.dataset.intro = "";
    if (introTimer !== null) clearTimeout(introTimer);
    introTimer = setTimeout(endIntro, REPLAYS_INTRO_MS);
  }

  function onKey(e: KeyboardEvent): void {
    if (e.key !== "Escape" || root.hidden) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    hide();
  }

  const px = (v: number) => `${Math.max(0, Math.round(v))}px`;
  function place(rect: ReplaysRect): void {
    root.dataset.embed = "";
    root.style.setProperty("--vc-rp-top", px(rect.top));
    root.style.setProperty("--vc-rp-left", px(rect.left));
    root.style.setProperty("--vc-rp-width", px(rect.width));
    root.style.setProperty("--vc-rp-height", px(rect.height));
  }
  function show(at: number | ReplaysRect = 0): void {
    if (typeof at === "number") { delete root.dataset.embed; root.style.setProperty("--vc-rp-top", px(at)); } else place(at);
    if (!root.hidden) return;
    if (dirty) build();
    root.hidden = false;
    root.dataset.state = "open";
    root.scrollTop = 0;
    window.addEventListener("keydown", onKey, true);
    intro();
  }
  function hide(): void {
    if (root.hidden) return;
    endIntro();
    window.removeEventListener("keydown", onKey, true);
    root.hidden = true;
    root.dataset.state = "closed";
    safe(handlers.onClose);
  }

  build();
  return {
    element: root,
    setMatches(list) {
      const wasLoading = rows === null || rows.length === 0;
      rows = list.slice(0, 500).map(toRow);
      dirty = true;
      if (root.hidden) return; // built on the next open: nothing renders while the screen is closed (or in a round)
      build();
      if (wasLoading && rows.length) intro(); // first data after the loading state: let the cards come in
    },
    setImportStatus(status) { setImport(status); },
    show, hide, place,
    isOpen: () => !root.hidden,
    destroy() { if (impTimer !== null) clearTimeout(impTimer); endIntro(); window.removeEventListener("keydown", onKey, true); root.remove(); },
  };
}
