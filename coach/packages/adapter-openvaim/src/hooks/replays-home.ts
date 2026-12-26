// "Replays" in openVaim's VALORANT Training map picker: one more band in the picker list (above Playlists), and the
// lobby stage the Replays screen covers while it is open. Also where openVaim keeps its map art. Only this file knows
// those places; the screen itself (ui/replays-view.ts) is generic.
// openVaim rebuilds the picker list (replaceChildren) on every repaint, so a page watcher (asleep while the pointer is
// locked) puts the band back in the same mutation callback, before the next paint.
// A vAim build draws Replays in its main menu itself (window.__aimReplays, a generic replay-source API): there Coach
// adds no band or screen and only feeds the page's own one (nativeReplays below).
import type { ImportPick, ImportStatus, MatchSummary, ReplayMode, ReplayProgress } from "@vaim-coach/contracts";
import type { Hook } from "./types.js";
import { guard, ok, fail } from "./types.js";
import { watchPage } from "./page-watch.js";

const LOBBY = ".hall-root .es-ml";
const FAN = ".es-ml-fan";
const STAGE = ".es-ml-stage";
/** The game's own picker band: the UI skin styles every one of them. */
const BAND = "es-ml-band";
const ROW_CLASS = "is-replays";
/** Not "map": openVaim's one delegated lobby listener acts on button[data-act]; ours is never one it knows. */
export const REPLAYS_ACT = "vc-replays";
/** Ours only: a page with its own Replays strip may use the same class. */
const OURS = `.${BAND}.${ROW_CLASS}[data-act="${REPLAYS_ACT}"]`;
const ROW = `${FAN} > ${OURS}`;
const STYLE_ID = "vc-replays-row-style";
/** Set on <html> while the Replays screen is open, so the game's own selected band steps back. */
const OPEN_ATTR = "data-vc-replays";
const SVG = "http://www.w3.org/2000/svg";

const OPEN = `html[${OPEN_ATTR}]:not(#vc):not(#es) body`;
const ROW_CSS = `
html:not(#vc):not(#es) body ${OURS} .ic.is-drawn svg{width:100%;height:100%;display:block}
:is(html,html[data-vc-skin][data-aim-local]):not(#vc):not(#es) body ${OURS} .n.is-new{color:var(--vc-coral,#ff4655)}
${OPEN} ${FAN} > .${BAND}.on:not(.${ROW_CLASS})::after{width:0!important}
html[${OPEN_ATTR}][data-vc-skin][data-aim-local]:not(#vc):not(#es) body ${FAN} > .${BAND}.on:not(.${ROW_CLASS}) .ic:not(.is-face,.is-drawn){background-color:var(--vc-paper,#ece8e1)!important}
`;

/** Where the screen sits on the page: the lobby stage, in viewport pixels. */
export interface StageRect { top: number; left: number; width: number; height: number }
export interface ReplaysEntry {
  open(): void;
  /** The game moved on (another band, tab or filter; the stage left the page). */
  leave(): void;
  /** The stage changed size while the screen is open. */
  place(rect: StageRect): void;
}

let entry: ReplaysEntry | null = null;
let active = false;
let summary = { total: 0, fresh: 0, map: null as string | null };
let watching = false;
let resize: ResizeObserver | null = null;
/** Our band, kept across the picker's rebuilds. */
let rowEl: HTMLButtonElement | null = null;

const safe = (fn: () => void) => { try { fn(); } catch { /* never into the game */ } };

// ── map art ──
/** VALORANT display names → the codenames openVaim names its map files by (same table as packages/drills maps.ts). */
const MAP_IDS: Record<string, string> = {
  abyss: "infinity", ascent: "ascent", bind: "duality", breeze: "foxtrot", corrode: "rook", fracture: "canyon", haven: "triad",
  icebox: "port", lotus: "jam", pearl: "pitt", split: "bonsai", summit: "plummet", sunset: "juliett", "the range": "range",
};
/** Maps with a bigger cover in openVaim's loading screens. */
const BIG = new Set(["aimrush", "ascent", "bonsai", "canyon", "duality", "duel", "fastaim", "jam", "juliett", "pitt", "plummet", "port", "range", "rook", "triad"]);
const KNOWN = new Set([...Object.values(MAP_IDS), ...BIG]);

/** "Haven", "triad" or "/Game/Maps/Triad/Triad" → "triad"; null when unknown. */
export function mapCodename(map: string | null | undefined): string | null {
  if (typeof map !== "string") return null;
  const parts = map.trim().toLowerCase().split(/[\\/]/).filter(Boolean);
  const key = (parts[0] === "game" && parts[1] === "maps" ? parts[2] : parts.at(-1)) ?? "";
  return MAP_IDS[key] ?? (KNOWN.has(key) ? key : null);
}

/** openVaim's own art for a map, biggest first; [] for a map it has none for. Paths on the page's origin. */
export function mapArtUrl(map: string | null | undefined): string[] {
  const id = mapCodename(map);
  if (!id) return [];
  const small = `/aim-maps/${id}.cover.webp`;
  return BIG.has(id) ? [`/local/loading/maps/${id}.cover.webp`, small] : [small];
}

const CSS_URL = /url\(\s*(["']?)([^"')]+)\1\s*\)/;
const SAFE_URL = /^[\w\-./:%]+$/;
let live: Map<string, string> | null = null;

/** The art the picker itself shows for a map (its band's .pic), read once per task while the picker is open. */
function liveArt(key: string): string | null {
  if (!live) {
    live = new Map();
    for (const band of document.querySelectorAll<HTMLElement>(`${FAN} > .${BAND}[data-act=map]`)) {
      const url = CSS_URL.exec(band.querySelector<HTMLElement>(".pic")?.style.backgroundImage ?? "")?.[2];
      if (!url || !SAFE_URL.test(url)) continue;
      for (const name of [band.dataset.val, band.querySelector(".nm")?.textContent]) {
        const id = mapCodename(name);
        if (id && !live.has(id)) live.set(id, url);
      }
    }
    queueMicrotask(() => { live = null; });
  }
  return live.get(key) ?? null;
}

/** Art candidates for the Replays cards: what the picker shows, then openVaim's covers (big → small). */
export function replaysArt(map: string): string[] {
  const id = mapCodename(map);
  const shown = id ? liveArt(id) : null;
  const all = mapArtUrl(map);
  return shown ? [shown, ...all.filter((u) => u !== shown)] : all;
}

// ── a page that draws Replays itself ──
const HOST = "__aimReplays";
const HOST_VERSION = 1;

/** What Coach gives the page's own Replays screen. */
export interface ReplaysSource {
  /** `mode` is what the page's chooser picked; a page from before it gives none. */
  watch(matchId: string, mode?: ReplayMode): void;
  import(pick: ImportPick): void;
  /** The screen opened: send a fresh list. */
  refresh(): void;
  /** Is Coach still there? (false: the page shows its "Start Coach" state). */
  alive(): boolean;
}
/** The page's Replays screen, as Coach uses it. Every call is guarded: a broken host never throws into Coach or the game. */
export interface NativeReplays {
  connect(source: ReplaysSource): () => void;
  setMatches(matches: readonly MatchSummary[]): void;
  setImportStatus(status: ImportStatus): void;
  /** Every replay Coach is reading, with its stage. A page from before it has no such method: nothing happens. */
  setProgress(progress: ReplayProgress): void;
  close(): void;
}

interface HostApi {
  version: number;
  connect(source: ReplaysSource): unknown;
  setMatches(list: unknown): void;
  setImportStatus(status: unknown): void;
  setProgress?(progress: unknown): void;
  close(): void;
}
const isHost = (v: unknown): v is HostApi => {
  if (!v || typeof v !== "object") return false;
  const h = v as Record<string, unknown>;
  return h.version === HOST_VERSION && ["connect", "setMatches", "setImportStatus", "close"].every((k) => typeof h[k] === "function");
};
let wrapped: { api: HostApi; view: NativeReplays } | null = null;

/** The page's own Replays screen (vAim's main menu), or null on a page that has none (plain openVaim). */
export function nativeReplays(w: Window = window): NativeReplays | null {
  let api: unknown;
  try { api = (w as unknown as Record<string, unknown>)[HOST]; } catch { return null; }
  if (!isHost(api)) return null;
  if (wrapped?.api === api) return wrapped.view;
  const host = api;
  const view: NativeReplays = {
    connect(source) {
      let off: unknown;
      try { off = host.connect(source); } catch { return () => {}; }
      return () => { try { if (typeof off === "function") off(); } catch { /* never into the game */ } };
    },
    setMatches(matches) { safe(() => host.setMatches(matches.map((m) => ({ ...m })))); },
    setImportStatus(status) { safe(() => host.setImportStatus({ ...status })); },
    setProgress(progress) { safe(() => { if (typeof host.setProgress === "function") host.setProgress({ ...progress }); }); },
    close() { safe(() => host.close()); },
  };
  wrapped = { api: host, view };
  return view;
}

// ── the band ──
function ensureStyle(): void {
  if (document.getElementById(STYLE_ID)) return;
  const style = document.createElement("style");
  style.id = STYLE_ID;
  style.textContent = ROW_CSS;
  (document.head ?? document.documentElement).appendChild(style);
}

/** Film frame with a play mark. */
function icon(): SVGSVGElement {
  const svg = document.createElementNS(SVG, "svg");
  svg.setAttribute("viewBox", "0 0 16 16");
  svg.setAttribute("aria-hidden", "true");
  const frame = document.createElementNS(SVG, "path");
  frame.setAttribute("d", "M1.5 3.5h13v9h-13z M1.5 6h2 M1.5 10h2 M12.5 6h2 M12.5 10h2");
  frame.setAttribute("fill", "none");
  frame.setAttribute("stroke", "currentColor");
  frame.setAttribute("stroke-width", "1.4");
  const play = document.createElementNS(SVG, "path");
  play.setAttribute("d", "M6.6 5.6 10.4 8 6.6 10.4Z");
  play.setAttribute("fill", "currentColor");
  svg.append(frame, play);
  return svg;
}

function render(row: HTMLButtonElement): void {
  row.classList.toggle("on", active);
  row.setAttribute("aria-pressed", String(active));
  const n = row.querySelector<HTMLElement>(".n");
  if (n) {
    n.textContent = summary.fresh > 0 ? `${summary.fresh > 99 ? "99+" : summary.fresh} new` : summary.total > 0 ? String(summary.total) : "";
    n.classList.toggle("is-new", summary.fresh > 0);
  }
  row.title = summary.fresh > 0 ? `Replays: ${summary.fresh} match${summary.fresh === 1 ? "" : "es"} with new mistakes` : "Replays";
  const pic = row.querySelector<HTMLElement>(".pic");
  if (pic) {
    // Stacked layers: a missing picture just shows the next one (no error handling, no extra requests on failure).
    const urls = summary.map ? replaysArt(summary.map) : [];
    pic.style.backgroundImage = [...urls.map((u) => `url("${u}")`), "linear-gradient(120deg,#1f2d3a,#0f1923 70%)"].join(",");
  }
}

function build(): HTMLButtonElement {
  const row = document.createElement("button");
  row.type = "button";
  row.className = `${BAND} ${ROW_CLASS}`; // the game's (and the skin's) band look
  row.dataset.act = REPLAYS_ACT;
  row.dataset.val = "replays";
  const ic = document.createElement("span");
  ic.className = "ic is-drawn";
  ic.append(icon());
  const nm = document.createElement("span");
  nm.className = "nm";
  nm.textContent = "Replays";
  const n = document.createElement("span");
  n.className = "n";
  row.append(Object.assign(document.createElement("i"), { className: "pic" }), ic, nm, n);
  // Ours alone: the lobby's delegated listener never sees it.
  row.addEventListener("click", (event) => { event.stopPropagation(); safe(() => entry?.open()); });
  render(row);
  return row;
}

/** Puts the band above Playlists (else above Create, else last) while the picker is shown. True when it is there. */
export function ensureRow(): boolean {
  const fan = document.querySelector(FAN);
  if (!fan) return false;
  if (nativeReplays()) { // the page has its own Replays strip
    if (rowEl?.isConnected) rowEl.remove();
    return true;
  }
  const before = fan.querySelector(`:scope > .${BAND}.is-playlists`) ?? fan.querySelector(`:scope > .${BAND}.is-create`);
  const row = fan.querySelector<HTMLButtonElement>(`:scope > ${OURS}`);
  if (row && (before ? row.nextElementSibling === before : row === fan.lastElementChild)) return true;
  ensureStyle();
  const next = row ?? rowEl ?? build();
  if (!row) render(next);
  rowEl = next;
  fan.insertBefore(next, before);
  return true;
}

/** Any other lobby button (band, tab, filter, picker head) or home tab: the game moves on; its click goes on as usual. */
function onGameClick(event: Event): void {
  if (!active) return;
  const t = event.target instanceof Element ? event.target : null;
  const btn = t?.closest(`button[data-act], .hall-tab`);
  if (!btn || btn.classList.contains(ROW_CLASS)) return;
  if (btn.matches(".hall-tab") || btn.closest(LOBBY)) safe(() => entry?.leave());
}

/** The lobby stage, in viewport pixels (one layout read). */
export function replaysStage(): StageRect | null {
  const stage = document.querySelector(`${LOBBY} ${STAGE}`);
  if (!stage) return null;
  const r = stage.getBoundingClientRect();
  return { top: Math.round(r.top), left: Math.round(r.left), width: Math.round(r.width), height: Math.round(r.height) };
}

export function mountReplaysEntry(next: ReplaysEntry): void {
  entry = next;
  ensureRow();
  if (watching) return;
  watching = true;
  document.addEventListener("click", onGameClick, true);
  watchPage(() => {
    ensureRow();
    if (active && !document.querySelector(`${LOBBY} ${STAGE}`)) safe(() => entry?.leave());
  }, { childList: true, subtree: true });
}

/** Marks the band as the current one while the Replays screen is open, and follows the stage's size meanwhile. */
export function setReplaysActive(on: boolean): void {
  active = on;
  if (on) document.documentElement.setAttribute(OPEN_ATTR, "");
  else document.documentElement.removeAttribute(OPEN_ATTR);
  document.querySelectorAll<HTMLButtonElement>(ROW).forEach(render);
  resize?.disconnect();
  resize = null;
  const stage = document.querySelector(`${LOBBY} ${STAGE}`);
  if (on && stage && typeof ResizeObserver === "function") {
    resize = new ResizeObserver(() => { const r = replaysStage(); if (r && active) safe(() => entry?.place(r)); });
    resize.observe(stage);
  }
}

/** What the band shows: how many matches, how many with new mistakes, and the newest match's map as its picture. */
export function setReplaysSummary(total: number, fresh: number, map: string | null): void {
  const n = (v: number) => Math.max(0, Math.floor(Number(v) || 0));
  summary = { total: n(total), fresh: n(fresh), map };
  document.querySelectorAll<HTMLButtonElement>(ROW).forEach(render);
}

export const replaysHome: Hook = {
  feature: "replaysHome",
  probe: () => guard(() => {
    if (!document.querySelector(LOBBY)) return fail(`training lobby (${LOBBY}) not on this page`);
    if (nativeReplays()) return ok("the page's own Replays (main menu)");
    if (document.querySelector(ROW)) return ok("Replays band in the map picker");
    return ok(document.querySelector(FAN) ? "map picker found (Replays band mounts with it)" : "training lobby found (Replays band mounts when the map picker opens)");
  }),
};
