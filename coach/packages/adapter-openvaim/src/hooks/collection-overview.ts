// Collection overview: VALORANT's Collection screen (every weapon by buy-menu category) in front of openVaim's own
// Collection page, and VALORANT's detail chrome (back arrow + weapon crumb, SKINS / BUDDIES tabs, skin search) over
// openVaim's weapon detail.
//
// openVaim draws Collection as `body > section.es-col` for ONE weapon at a time (window.__aimOpenCollection(id)
// re-renders it; its weapon tabs carry `data-weapon`). When the page opens, this hook shows the overview first:
// every VALORANT weapon by category, each with the skin openVaim has equipped, its name and skin count. Weapons
// openVaim doesn't have yet are quiet locked tiles, so new guns appear on their own when openVaim adds them (the
// weapon list is read from openVaim's tabs at runtime; only the category map and names are ours). A tile opens
// openVaim's own detail for that weapon; back (arrow or Esc, see back-nav.ts) returns to the overview, and Esc on
// the overview is openVaim's own (it closes Collection and brings back the tab you came from).
//
// How it reads openVaim: for each weapon tab it calls openVaim's open(id) while the page is display:none (only its
// eager hero image loads; lazy tiles don't), then reads the hero render, the skin name and the "N skins" line.
// Nothing is written into openVaim: equipping, downloads, buddies all stay openVaim's. The skin search hides
// non-matching tiles from a <style> of our own (by their data-skin), so openVaim's re-renders keep it. Any failure
// removes the overview and leaves openVaim's Collection exactly as it is. Never in the in-round pause dialog (that
// copy lives in <dialog>), never while a round runs, only while Coach's skin is on (the look: skin/collection.ts).
//
// Motion (full only): the render flies between the tile and the detail stage as one shared element. The flyer is
// laid out at the bigger of the two boxes (sharp) and moved by transform only; every frame it re-measures where the
// destination draws its picture right now (object-fit box, after layout, scroll, ancestor transforms and image
// load), so it lands exactly on it. The destination's own picture stays hidden until the last frame, then the
// flyer is removed in that same frame: one image the whole way, no pop. Reduced/off/prefers-reduced-motion
// switch instantly.
import type { ProbeResult } from "@vaim-coach/contracts";
import { guard, ok, fail, win, isFn } from "./types.js";
import { inRound } from "./page.js";
import { watchPage } from "./page-watch.js";
import { registerBack, foreignModal } from "./back-nav.js";
import { nativeUi, NATIVE_DETAIL } from "./native.js";

/** VALORANT's Collection columns. Ids match openVaim's weapon ids where openVaim has the gun. */
export const CATEGORIES: readonly { id: string; label: string; column: number; weapons: readonly [string, string][] }[] = [
  { id: "sidearms", label: "Sidearms", column: 0, weapons: [["classic", "Classic"], ["shorty", "Shorty"], ["frenzy", "Frenzy"], ["ghost", "Ghost"], ["bandit", "Bandit"], ["sheriff", "Sheriff"]] },
  { id: "smgs", label: "SMGs", column: 1, weapons: [["stinger", "Stinger"], ["spectre", "Spectre"]] },
  { id: "shotguns", label: "Shotguns", column: 1, weapons: [["bucky", "Bucky"], ["judge", "Judge"]] },
  { id: "melee", label: "Melee", column: 1, weapons: [["melee", "Melee"]] },
  { id: "rifles", label: "Rifles", column: 2, weapons: [["bulldog", "Bulldog"], ["guardian", "Guardian"], ["warden", "Warden"], ["phantom", "Phantom"], ["vandal", "Vandal"]] },
  { id: "snipers", label: "Sniper rifles", column: 3, weapons: [["marshal", "Marshal"], ["outlaw", "Outlaw"], ["operator", "Operator"]] },
  { id: "mgs", label: "Machine guns", column: 3, weapons: [["ares", "Ares"], ["odin", "Odin"]] },
];
const KNOWN = new Set(CATEGORIES.flatMap((c) => c.weapons.map(([id]) => id)));

/** What the overview shows for one weapon openVaim has. */
export interface WeaponInfo { id: string; label: string; skins: number; skin: string; src: string }
export interface Scan { weapons: Map<string, WeaponInfo>; order: string[]; buddies: boolean }

const PAGE = "body > section.es-col:not(.es-lb)";
const TABS = ".es-col-tabs:not(.es-buddy-guns) > button[data-weapon]";
const MODE_ATTR = "data-vc-cov";
const PICK_ATTR = "data-vc-col-pick";
const PICK_VAR = "--vc-col-pick";
const NAME_VAR = "--vc-col-weapon";
const ROOT_ID = "vc-cov";
const INSPECT_ATTR = "data-vc-cov-inspect";
const FILTER_ID = "vc-cov-filter";
const FLY_MS = 620;
const BACK_MS = 520;
const FADE_MS = 280;
const SAFE_ID = /^[a-z0-9][a-z0-9_.-]{0,80}$/i;

const openFn = (): ((id?: string) => void) | null => { const f = win().__aimOpenCollection; return isFn(f) ? f : null; };

export function probe(): ProbeResult {
  return guard(() => {
    if (nativeUi()) return fail(`${NATIVE_DETAIL}: the page draws its own Collection`);
    return openFn() ? ok("collection open() found") : fail("window.__aimOpenCollection missing");
  });
}

/** Reads every weapon openVaim's Collection offers, by rendering each one into the (hidden) page. */
export function scan(page: Element, open: (id: string) => void): Scan | null {
  const tabs = [...page.querySelectorAll<HTMLElement>(TABS)];
  const ids = tabs.map((t) => t.dataset.weapon ?? "").filter((id) => /^[a-z0-9-]{1,40}$/.test(id));
  const labels = new Map(tabs.map((t) => [t.dataset.weapon ?? "", (t.textContent ?? "").trim()]));
  const weapons = new Map<string, WeaponInfo>();
  for (const id of ids) {
    if (id === "buddies") continue;
    open(id);
    const hero = page.querySelector<HTMLImageElement>(".es-col-hero");
    const count = /(\d+)/.exec(page.querySelector(".es-col-head p")?.textContent ?? "")?.[1];
    weapons.set(id, {
      id,
      label: labels.get(id) || id,
      skins: count ? Number(count) : page.querySelectorAll(".es-col-row .es-col-tile").length,
      skin: (page.querySelector(".es-col-info > b")?.textContent ?? "").trim(),
      src: hero?.getAttribute("src") ?? "",
    });
  }
  if (!weapons.size) return null;
  return { weapons, order: [...weapons.keys()], buddies: ids.includes("buddies") };
}

type Motion = "full" | "reduced" | "off";
function motion(doc: Document): Motion {
  const m = doc.documentElement.getAttribute("data-vc-motion");
  const reduce = doc.defaultView?.matchMedia?.("(prefers-reduced-motion: reduce)").matches;
  if (m === "off" || reduce) return "off";
  return m === "reduced" ? "reduced" : "full";
}

export interface Box { left: number; top: number; width: number; height: number }
/**
 * Where an <img> actually draws its picture right now, in viewport px: its border box (with every transform on it
 * and its ancestors, as getBoundingClientRect gives it) narrowed to the object-fit: contain picture. Before the
 * image has loaded, `aspect` stands in for its natural aspect; a box with height:auto and nothing loaded yet is
 * assumed to grow around its vertical centre.
 */
export function drawn(img: HTMLImageElement, aspect?: number): Box | null {
  const r = img.getBoundingClientRect();
  if (!r.width) return null;
  const a = img.naturalWidth && img.naturalHeight ? img.naturalWidth / img.naturalHeight : aspect || 0;
  if (!a) return r.height ? { left: r.left, top: r.top, width: r.width, height: r.height } : null;
  if (!r.height) { const h = r.width / a; return { left: r.left, top: r.top - h / 2, width: r.width, height: h }; }
  const fit = img.ownerDocument.defaultView?.getComputedStyle(img).objectFit;
  if (fit && fit !== "contain" && fit !== "scale-down") return { left: r.left, top: r.top, width: r.width, height: r.height };
  const w = Math.min(r.width, r.height * a), h = w / a;
  return { left: r.left + (r.width - w) / 2, top: r.top + (r.height - h) / 2, width: w, height: h };
}

/** CSS cubic-bezier(x1,y1,x2,y2) as a function of time (Newton steps, then bisection). */
export function bezier(x1: number, y1: number, x2: number, y2: number): (t: number) => number {
  const cx = 3 * x1, bx = 3 * (x2 - x1) - cx, ax = 1 - cx - bx;
  const cy = 3 * y1, by = 3 * (y2 - y1) - cy, ay = 1 - cy - by;
  const sx = (t: number) => ((ax * t + bx) * t + cx) * t;
  const sy = (t: number) => ((ay * t + by) * t + cy) * t;
  const dx = (t: number) => (3 * ax * t + 2 * bx) * t + cx;
  return (x: number) => {
    if (x <= 0) return 0;
    if (x >= 1) return 1;
    let t = x;
    for (let i = 0; i < 6; i++) { const e = sx(t) - x, d = dx(t); if (Math.abs(e) < 1e-5) return sy(t); if (Math.abs(d) < 1e-6) break; t -= e / d; }
    let lo = 0, hi = 1; t = x;
    for (let i = 0; i < 30; i++) { const v = sx(t); if (Math.abs(v - x) < 1e-5) break; if (v < x) lo = t; else hi = t; t = (lo + hi) / 2; }
    return sy(t);
  };
}
const EASE_FLY = bezier(0.65, 0, 0.2, 1);

export interface Flight {
  /** Picture the flyer shows (the source's). */
  src: string;
  /** The destination's picture, cross-faded in on the way when it differs (a browsed skin flying home to the equipped one). */
  toSrc?: string;
  from: Box;
  /** Where the destination draws its picture now; null = it's gone (the flight ends at once). */
  to: () => Box | null;
  ms: number;
  /** The flyer's drop shadow fades in (towards the stage) or out (towards a tile). */
  shadow: "in" | "out";
  /** Runs in the frame the flyer lands, right before it is removed: reveal the real picture here. */
  land: () => void;
}

/**
 * Flies one picture from a box to a live-measured destination. Transform only; one rAF loop for one element.
 * Returns cancel (lands at once). The flyer is removed in the same frame `land` runs, so the swap never shows twice.
 */
export function fly(doc: Document, f: Flight): () => void {
  const view = doc.defaultView;
  const first = f.to();
  if (!view || !first || !f.from.width || !first.width) { f.land(); return () => {}; }
  // laid out at the bigger box, so it rasterises sharp, and scaled down from there
  const big = first.width > f.from.width ? first : f.from;
  const g = doc.createElement("div");
  g.className = "vc-cov-ghost";
  g.setAttribute("aria-hidden", "true");
  Object.assign(g.style, { left: "0px", top: "0px", width: `${big.width}px`, height: `${big.height}px` });
  const layer = (cls: string, src: string) => { const i = doc.createElement("img"); i.className = cls; i.alt = ""; i.decoding = "sync"; i.draggable = false; i.src = src; g.append(i); return i; };
  const shade = layer("vc-cov-ghost-sh", f.src);
  layer("vc-cov-ghost-img", f.src);
  const swap = f.toSrc && f.toSrc !== f.src ? layer("vc-cov-ghost-img", f.toSrc) : null;
  const put = (b: Box, lift: number) => {
    g.style.transform = `translate(${b.left}px,${b.top - lift}px) scale(${b.width / big.width})`;
  };
  const sh = (p: number) => { shade.style.opacity = String(f.shadow === "in" ? p : 1 - p); };
  put(f.from, 0); sh(0);
  if (swap) swap.style.opacity = "0";
  doc.body.append(g);
  const t0 = view.performance?.now?.() ?? Date.now();
  let raf = 0, timer: ReturnType<typeof setTimeout> | null = null, done = false;
  const finish = () => {
    if (done) return;
    done = true;
    if (raf) view.cancelAnimationFrame?.(raf);
    if (timer) clearTimeout(timer);
    const at = f.to();
    if (at) put(at, 0);
    try { f.land(); } catch { /* the page re-rendered */ }
    g.remove();
  };
  const step = (now: number) => {
    raf = 0;
    if (done) return;
    const p = Math.min(1, Math.max(0, (now - t0) / f.ms));
    const to = f.to();
    if (!to || p >= 1) { finish(); return; }
    const e = EASE_FLY(p);
    const lerp = (a: number, b: number) => a + (b - a) * e;
    put({ left: lerp(f.from.left, to.left), top: lerp(f.from.top, to.top), width: lerp(f.from.width, to.width), height: lerp(f.from.height, to.height) }, Math.sin(Math.PI * e) * Math.min(28, Math.abs(to.top - f.from.top) * 0.12 + 10));
    sh(e);
    if (swap) swap.style.opacity = String(Math.min(1, Math.max(0, (e - 0.35) / 0.4)));
    raf = view.requestAnimationFrame(step);
  };
  raf = view.requestAnimationFrame(step);
  // never strand the flyer (hidden tab, throttled frames)
  timer = setTimeout(finish, f.ms + 500);
  return finish;
}

function el<K extends keyof HTMLElementTagNameMap>(doc: Document, tag: K, cls: string, text?: string): HTMLElementTagNameMap[K] {
  const e = doc.createElement(tag);
  e.className = cls;
  if (text !== undefined) e.textContent = text;
  return e;
}

/** The loadout wheel's rim: one segment per weapon, lit where openVaim has it (colours only, no data in markup). */
function wheel(lit: boolean[]): string {
  const n = lit.length, gap = 1.6, seg = 360 / n;
  const stops = lit.map((on, i) => {
    const a = i * seg, b = a + seg - gap;
    const c = on ? "var(--vc-coral)" : "rgba(236,232,225,.12)";
    return `transparent ${a.toFixed(2)}deg,${c} ${a.toFixed(2)}deg ${b.toFixed(2)}deg,transparent ${b.toFixed(2)}deg`;
  });
  return `conic-gradient(from ${(-seg / 2).toFixed(2)}deg,${stops.join(",")})`;
}

/** Collection depth, the tile's corner flag and diamond (openVaim has no rarity tiers; finishes per gun stand in). */
export function tier(skins: number): number { return skins >= 20 ? 4 : skins >= 10 ? 3 : skins >= 5 ? 2 : skins >= 2 ? 1 : 0; }
/** Singular category label for a weapon id ("Rifle"), for the detail's kicker and chips. */
export function categoryOf(id: string): string {
  const c = CATEGORIES.find((k) => k.weapons.some(([w]) => w === id));
  return c ? ({ smgs: "SMG", mgs: "Machine gun", snipers: "Sniper rifle", melee: "Melee" } as Record<string, string>)[c.id] ?? c.label.replace(/s$/, "") : "Weapon";
}
/** The weapon's number in VALORANT's order (01..), as the detail's kicker shows it. */
const indexOf = (id: string) => { const i = CATEGORIES.flatMap((c) => c.weapons.map(([w]) => w)).indexOf(id); return String(i < 0 ? 0 : i + 1).padStart(2, "0"); };

/** A spaced-caps edge label: "02 // A ▪ B ▪ C" (decor's .vc-edge-label). */
function edge(doc: Document, cls: string, num: string, parts: string[]): HTMLElement {
  const e = el(doc, "span", `vc-edge-label ${cls}`);
  if (num) e.append(el(doc, "b", "", num));
  parts.forEach((t, i) => { if (i) e.append(el(doc, "i", "vc-sep")); e.append(doc.createTextNode(t)); });
  return e;
}

/** Builds the overview (DOM only, no data in markup). */
export function buildView(doc: Document, data: Scan, onPick: (id: string, tile: HTMLElement) => void): HTMLElement {
  const view = el(doc, "div", "vc-cov-view");
  const head = el(doc, "div", "vc-cov-head");
  const crumb = el(doc, "span", "vc-cov-crumb", "Collection");
  const total = [...data.weapons.values()].reduce((n, w) => n + w.skins, 0);
  head.append(crumb);

  const grid = el(doc, "div", "vc-cov-grid");
  const cols = [0, 1, 2, 3, 4].map((c) => { const col = el(doc, "div", "vc-cov-col"); col.style.setProperty("--vc-c", String(c)); grid.append(col); return col; });
  const rows = [0, 0, 0, 0, 0];
  const nextRow = (column: number) => { const r = rows[column] ?? 0; rows[column] = r + 1; return String(r); };
  let n = 0;
  const tile = (id: string, name: string, info: WeaponInfo | undefined, column: number) => {
    const t = el(doc, info ? "button" : "div", info ? "vc-cov-tile" : "vc-cov-tile is-locked");
    t.style.setProperty("--vc-r", nextRow(column));
    t.dataset.weapon = id;
    t.append(el(doc, "span", "vc-cov-sweep"));
    const label = info?.label || name;
    const idx = String(++n).padStart(2, "0");
    if (info) {
      (t as HTMLButtonElement).type = "button";
      t.dataset.tier = String(tier(info.skins));
      const img = el(doc, "img", "vc-cov-img");
      img.alt = "";
      img.decoding = "async";
      img.draggable = false;
      if (info.src) img.src = info.src;
      t.append(el(doc, "span", "vc-cov-flag"), img, el(doc, "span", "vc-cov-name", label), el(doc, "span", "vc-cov-idx", idx));
      if (info.skin && info.skin.toLowerCase() !== label.toLowerCase()) {
        t.classList.add("is-skinned");
        t.append(el(doc, "span", "vc-cov-skin", info.skin));
      }
      const count = el(doc, "span", "vc-cov-count", String(info.skins));
      count.title = `${info.skins} skin${info.skins === 1 ? "" : "s"}`;
      t.append(count);
      t.setAttribute("aria-label", `${label}: ${info.skin || "default"} equipped, ${info.skins} skins`);
      t.addEventListener("click", () => onPick(id, t));
    } else {
      t.setAttribute("aria-disabled", "true");
      t.title = `${name}: not in openVaim yet`;
      t.append(el(doc, "span", "vc-cov-lock"), el(doc, "span", "vc-cov-name", name));
    }
    t.append(el(doc, "span", "vc-cov-rule"), el(doc, "span", "vc-cov-edge"));
    return t;
  };
  let heading = 0;
  const group = (label: string, column: number, n: number, cls = "") => {
    const g = el(doc, "section", `vc-cov-group${cls ? ` ${cls}` : ""}`);
    g.style.setProperty("--vc-n", String(n));
    const h = el(doc, "h2", "vc-cov-h", label);
    h.style.setProperty("--vc-h", String(heading++));
    g.append(h);
    cols[column]?.append(g);
    return g;
  };
  for (const c of CATEGORIES) {
    const g = group(c.label, c.column, c.weapons.length);
    for (const [id, name] of c.weapons) g.append(tile(id, name, data.weapons.get(id), c.column));
  }
  // guns openVaim adds that we don't know yet still show up (and stay clickable)
  const extra = data.order.filter((id) => !KNOWN.has(id));
  if (extra.length) {
    const g = group("More", 4, extra.length);
    for (const id of extra) g.append(tile(id, data.weapons.get(id)?.label ?? id, data.weapons.get(id), 4));
  }
  // right column, where VALORANT has player cards + expressions: the buddies card (the lobby clip's ready slot:
  // chevron, paper outline, level hex on top) and the loadout wheel
  if (data.buddies) {
    const g = group("Buddies", 4, 3.4, "vc-cov-side");
    const b = el(doc, "button", "vc-cov-card");
    b.type = "button";
    b.dataset.weapon = "buddies";
    b.style.setProperty("--vc-r", nextRow(4));
    b.setAttribute("aria-label", "Gun buddies");
    const body = el(doc, "span", "vc-cov-card-body");
    const art = el(doc, "span", "vc-cov-card-art");
    art.append(el(doc, "span", "vc-cov-sweep"), el(doc, "span", "vc-cov-charm"), el(doc, "span", "vc-cov-card-name", "Gun buddies"), el(doc, "span", "vc-cov-card-sub", "One charm per gun"),
      el(doc, "span", "vc-cov-card-band", "Buddies"), el(doc, "span", "vc-cov-card-chev"));
    body.append(art);
    b.append(body, el(doc, "span", "vc-hex vc-cov-hex", String(data.weapons.size).padStart(2, "0")));
    b.addEventListener("click", () => onPick("buddies", b));
    g.append(b);
  }
  const all = [...CATEGORIES.flatMap((c) => c.weapons.map(([id]) => id)), ...extra];
  const have = all.filter((id) => data.weapons.has(id)).length;
  const stats = group("Loadout", 4, 2.6, "vc-cov-side vc-cov-stats");
  stats.style.setProperty("--vc-r", nextRow(4));
  const ring = el(doc, "div", "vc-cov-wheel");
  ring.style.setProperty("--vc-wheel", wheel(all.map((id) => data.weapons.has(id))));
  const mid = el(doc, "div", "vc-cov-wheel-mid");
  mid.append(el(doc, "b", "", String(have)), el(doc, "span", "", `/ ${all.length}`));
  ring.append(mid);
  stats.append(ring, el(doc, "p", "vc-cov-note", "Weapons in openVaim. New guns appear here as openVaim adds them."));

  // footer: edge label, tick ruler, hint (the key art's edge furniture)
  const foot = el(doc, "div", "vc-cov-foot");
  foot.append(edge(doc, "vc-cov-meta", "02", ["Collection", `${have} weapons`, `${total} finishes`]), el(doc, "span", "vc-ruler"), edge(doc, "", "", ["Click a weapon", "Esc back one step"]));
  view.append(head, grid, foot);
  return view;
}

/** Mounts the overview; returns how to stop. `enabled` gates it (the skin feature). */
export function mountCollectionOverview(enabled: () => boolean, doc: Document = document): () => void {
  let page: HTMLElement | null = null;
  let root: HTMLElement | null = null;
  let mode: "overview" | "detail" = "overview";
  let syncing = false;
  let shownName: string | null = null;
  let lastWeapon = "";
  let query = "";
  let flight: (() => void) | null = null;
  let filterKey = "";
  let chipKey = "";
  let inspecting = false;
  let scanned: Scan | null = null;
  const html = doc.documentElement;

  const land = () => { const f = flight; flight = null; f?.(); };
  const teardown = () => {
    land();
    root?.remove(); root = null; page = null; query = ""; filterKey = ""; chipKey = ""; scanned = null; setInspect(false);
    doc.getElementById(FILTER_ID)?.remove();
    html.removeAttribute(MODE_ATTR); html.removeAttribute(PICK_ATTR); html.style.removeProperty(PICK_VAR); html.style.removeProperty(NAME_VAR); shownName = null;
    doc.querySelectorAll(".vc-cov-ghost,.vc-cov-streak").forEach((g) => g.remove());
  };
  const safe = (fn: () => void) => () => { try { fn(); } catch (e) { console.warn("[vaim-coach] collection overview:", e); teardown(); } };

  function place(): void {
    if (!root || !page) return;
    const cs = doc.defaultView?.getComputedStyle(page);
    root.style.top = cs?.top && cs.top !== "auto" ? cs.top : "64px";
    root.style.bottom = cs?.bottom && cs.bottom !== "auto" ? cs.bottom : "0px";
    placeActions();
  }

  /** INSPECT and the star sit left of openVaim's EQUIP, wherever its grid put it (layout box, not the animated one). */
  function placeActions(): void {
    const act = root?.querySelector<HTMLElement>(".vc-cov-act");
    if (!act || !root || mode !== "detail") return;
    const eq = page?.querySelector<HTMLElement>(".es-col-info > :is(.es-col-equip,.es-skin-download)");
    const parent = eq?.offsetParent;
    if (!eq || !parent || !eq.offsetWidth) { act.hidden = true; return; }
    const p = parent.getBoundingClientRect(), r = root.getBoundingClientRect();
    act.hidden = false;
    act.style.right = `${Math.round(r.right - (p.left + eq.offsetLeft) + 8)}px`;
    act.style.top = `${Math.round(p.top + eq.offsetTop - r.top)}px`;
    act.style.height = `${eq.offsetHeight}px`;
  }

  /** Inspect: the chrome steps aside and the render takes the stage (F or the button; Esc or F leaves). */
  function setInspect(on: boolean): void {
    inspecting = on && mode === "detail" && !!page && !isBuddies();
    if (inspecting) html.setAttribute(INSPECT_ATTR, ""); else html.removeAttribute(INSPECT_ATTR);
    root?.querySelector(".vc-cov-inspect")?.setAttribute("aria-pressed", String(inspecting));
  }

  /** The shuffle tile (the skin grid's first cell, drawn by the skin): shows a random other skin of this gun. */
  function shuffle(row: Element): void {
    const tiles = [...row.querySelectorAll<HTMLElement>(".es-col-tile:not(.is-on):not(.is-locked)")].filter((t) => t.getClientRects().length);
    const pick = tiles[Math.floor(Math.random() * tiles.length)];
    if (!pick) return;
    html.setAttribute(PICK_ATTR, "skin");
    pick.click();
  }

  const isBuddies = () => page?.dataset.view === "buddies" || page?.querySelector<HTMLElement>(`${TABS}.is-on`)?.dataset.weapon === "buddies";

  function ensureRoot(): HTMLElement {
    if (root?.isConnected) return root;
    root = el(doc, "div", "vc-cov");
    root.id = ROOT_ID;
    // detail chrome: back arrow, weapon crumb, SKINS / BUDDIES, search (shown in detail only)
    const bar = el(doc, "div", "vc-cov-bar");
    const back = el(doc, "button", "vc-cov-back");
    back.type = "button";
    back.setAttribute("aria-label", "Back to all weapons");
    back.title = "Back (Esc)";
    back.append(el(doc, "span", "vc-cov-arrow"));
    back.addEventListener("click", safe(() => showOverview(true)));
    const crumb = el(doc, "span", "vc-cov-where");
    const tabs = el(doc, "div", "vc-cov-tabs");
    tabs.setAttribute("role", "tablist");
    const tab = (id: "skins" | "buddies", label: string) => {
      const t = el(doc, "button", "vc-cov-tab", label);
      t.type = "button";
      t.dataset.tab = id;
      t.setAttribute("role", "tab");
      t.addEventListener("click", safe(() => {
        const open = openFn();
        if (!open || mode !== "detail") return;
        if (id === "buddies" ? isBuddies() : !isBuddies()) return;
        clearQuery();
        open(id === "buddies" ? "buddies" : lastWeapon || "vandal");
        refreshBar();
      }));
      return t;
    };
    tabs.append(tab("skins", "Skins"), tab("buddies", "Buddies"));
    bar.append(back, crumb, tabs);
    const search = el(doc, "label", "vc-cov-search");
    const input = el(doc, "input", "vc-cov-q");
    input.type = "search";
    input.placeholder = "Search";
    input.spellcheck = false;
    input.autocomplete = "off";
    input.setAttribute("aria-label", "Search skins");
    input.addEventListener("input", safe(() => { query = input.value.trim().toLowerCase().slice(0, 60); filter(); }));
    input.addEventListener("keydown", (e) => {
      if (e.key === "Escape" && input.value) { e.preventDefault(); e.stopPropagation(); input.value = ""; query = ""; filter(); }
      e.stopPropagation(); // typing here never reaches openVaim's lobby shortcuts
    });
    search.append(el(doc, "span", "vc-cov-q-ico"), input);
    // detail furniture over the stage: kicker, chips, circuit traces + tick ruler, INSPECT / star beside EQUIP
    const deco = el(doc, "div", "vc-cov-deco");
    deco.setAttribute("aria-hidden", "true");
    deco.append(el(doc, "span", "vc-trace vc-trace-j vc-cov-tr1"), el(doc, "span", "vc-trace vc-trace-l vc-bar vc-cov-tr2"), el(doc, "span", "vc-ruler vc-cov-ruler"));
    const act = el(doc, "div", "vc-cov-act");
    const inspect = el(doc, "button", "vc-cov-inspect");
    inspect.type = "button";
    inspect.title = "Inspect (F)";
    inspect.append(el(doc, "span", "vc-cov-eye"), doc.createTextNode("Inspect"), el(doc, "span", "vc-kbd", "F"));
    inspect.addEventListener("click", safe(() => setInspect(!inspecting)));
    const star = el(doc, "span", "vc-cov-star");
    star.title = "Equipped";
    act.append(inspect, star);
    const esc = el(doc, "span", "vc-cov-esc");
    esc.append(el(doc, "span", "vc-kbd", "Esc"), doc.createTextNode("Back one step"));
    root.append(deco, bar, search, el(doc, "div", "vc-cov-kick"), el(doc, "div", "vc-cov-chips"), act, esc);
    doc.body.append(root);
    return root;
  }

  function clearQuery(): void {
    query = "";
    const input = root?.querySelector<HTMLInputElement>(".vc-cov-q");
    if (input) input.value = "";
    filter();
  }

  /** Hides tiles whose name doesn't match the search, from a <style> of ours (openVaim's re-renders keep it). */
  function filter(): void {
    const style = () => {
      let s = doc.getElementById(FILTER_ID);
      if (!s) { s = el(doc, "style", ""); s.id = FILTER_ID; (doc.head ?? html).append(s); }
      return s;
    };
    if (!query || !page || mode !== "detail") {
      if (filterKey) { doc.getElementById(FILTER_ID)?.remove(); filterKey = ""; }
      root?.removeAttribute("data-empty");
      return;
    }
    const keep: string[] = [];
    for (const t of page.querySelectorAll<HTMLElement>(".es-col-row > .es-col-tile")) {
      const id = t.dataset.skin ?? t.dataset.buddy ?? "";
      if (!SAFE_ID.test(id)) continue;
      if ((t.textContent ?? "").toLowerCase().includes(query)) keep.push(id);
    }
    const key = `${query}|${keep.join(",")}`;
    if (key === filterKey) return;
    filterKey = key;
    const not = keep.map((id) => `[data-skin="${id}"],[data-buddy="${id}"]`).join(",");
    style().textContent = `html[data-vc-cov=detail] ${PAGE} .es-col-row > .es-col-tile${not ? `:not(${not})` : ""}{display:none!important}`;
    if (keep.length) root?.removeAttribute("data-empty"); else root?.setAttribute("data-empty", "");
  }

  /** The detail chrome follows openVaim's page: weapon crumb, active tab. */
  function refreshBar(): void {
    if (!root || !page) return;
    const buddies = isBuddies();
    const on = page.querySelector<HTMLElement>(`${TABS}.is-on`);
    if (!buddies && on?.dataset.weapon && on.dataset.weapon !== "buddies" && on.dataset.weapon !== lastWeapon) { lastWeapon = on.dataset.weapon; clearQuery(); }
    for (const t of root.querySelectorAll<HTMLElement>(".vc-cov-tab")) {
      const active = (t.dataset.tab === "buddies") === buddies;
      t.classList.toggle("is-on", active);
      t.setAttribute("aria-selected", String(active));
    }
    const tabs = root.querySelector<HTMLElement>(".vc-cov-tabs");
    if (tabs) tabs.dataset.buddies = page.querySelector(`${TABS}[data-weapon="buddies"]`) ? "1" : "0";
    const where = root.querySelector(".vc-cov-where");
    const name = buddies ? "Buddies" : clean(on?.textContent ?? "");
    if (where && where.textContent !== name) where.textContent = name;
    // kicker + chips follow the shown skin: category, finishes, variants, equipped
    const id = buddies ? "buddies" : on?.dataset.weapon ?? "";
    const variants = page.querySelectorAll(".es-col-swatches > button").length;
    const finishes = scanned?.weapons.get(id)?.skins ?? page.querySelectorAll(".es-col-row > .es-col-tile").length;
    const eq = !!page.querySelector(".es-col-equip.is-equipped");
    root.querySelector(".vc-cov-star")?.classList.toggle("is-on", eq);
    const key = `${id}|${variants}|${finishes}|${eq}`;
    if (key !== chipKey) {
      chipKey = key;
      const cat = buddies ? "Buddies" : categoryOf(id);
      root.querySelector(".vc-cov-kick")?.replaceChildren(buddies ? edge(doc, "", "", ["Buddies", "One charm per gun"]) : edge(doc, "", indexOf(id), [cat, `${finishes} finishes`, "F to inspect"]));
      const chips: HTMLElement[] = [];
      if (!buddies) {
        chips.push(el(doc, "span", "vc-chip vc-chip-line", cat), el(doc, "span", "vc-chip vc-chip-gold", variants > 1 ? `${variants} variants` : "Base"));
        if (eq) chips.push(el(doc, "span", "vc-chip vc-chip-teal", "Equipped"));
      }
      chips.forEach((c, i) => c.style.setProperty("--vc-k", String(i)));
      root.querySelector(".vc-cov-chips")?.replaceChildren(...chips);
    }
    placeActions();
  }

  const clean = (raw: string) => [...raw.trim()].filter((ch) => ch >= " " && ch !== "\u007f").join("").slice(0, 40);

  function showOverview(fromDetail: boolean): void {
    const open = openFn();
    if (!page || !open) return;
    land();
    setInspect(false);
    // where the detail's render is now (for the flight back), before the page hides
    const hero = fromDetail && !isBuddies() ? page.querySelector<HTMLImageElement>(".es-col-hero") : null;
    const from = hero ? drawn(hero) : null;
    const weaponNow = fromDetail ? (isBuddies() ? "buddies" : page.querySelector<HTMLElement>(`${TABS}.is-on`)?.dataset.weapon) : undefined;
    clearQuery();
    html.setAttribute(MODE_ATTR, "overview");
    const data = scan(page, open);
    if (!data) { teardown(); return; }
    scanned = data;
    const r = ensureRoot();
    place();
    r.querySelector(".vc-cov-view")?.remove();
    const view = buildView(doc, data, (id, tile) => safe(() => openDetail(id, tile))());
    if (fromDetail) view.classList.add("is-return");
    const dock = weaponNow ? view.querySelector<HTMLElement>(`[data-weapon="${weaponNow}"]`) : null;
    dock?.classList.add("is-dock");
    r.append(view);
    r.dataset.mode = mode = "overview";
    const target = dock?.querySelector(".vc-cov-img");
    if (from && hero && target instanceof HTMLImageElement && motion(doc) === "full") {
      target.classList.add("is-hold");
      const aspect = from.width / from.height;
      flight = fly(doc, {
        src: hero.currentSrc || hero.src, toSrc: target.currentSrc || target.src, from, ms: BACK_MS, shadow: "out",
        to: () => (target.isConnected ? drawn(target, aspect) : null),
        land: () => target.classList.remove("is-hold"),
      });
    }
    (dock instanceof HTMLButtonElement ? dock : view.querySelector<HTMLElement>("button.vc-cov-tile"))?.focus({ preventScroll: true });
  }

  function openDetail(id: string, tile: HTMLElement): void {
    const open = openFn();
    if (!page || !open || mode !== "overview") return;
    land();
    const img = tile.querySelector<HTMLImageElement>(".vc-cov-img");
    const from = img ? drawn(img) : null;
    html.removeAttribute(PICK_ATTR);
    if (id !== "buddies") lastWeapon = id;
    clearQuery();
    open(id);
    html.setAttribute(MODE_ATTR, "detail");
    const r = ensureRoot();
    r.dataset.mode = mode = "detail";
    nameWeapon();
    refreshBar();
    const view = r.querySelector<HTMLElement>(".vc-cov-view");
    const m = motion(doc);
    if (!view) return;
    if (m === "off") { view.remove(); return; }
    // the overview stays on top and fades, so the detail's own open choreography plays underneath
    view.classList.add("is-leaving");
    tile.classList.add("is-launch");
    const fade = view.animate([{ opacity: 1 }, { opacity: 0 }], { duration: m === "full" ? FADE_MS : 160, delay: m === "full" ? 120 : 0, easing: "linear", fill: "forwards" });
    const done = () => view.remove();
    fade.addEventListener("finish", done);
    fade.addEventListener("cancel", done);
    const hero = page.querySelector<HTMLImageElement>(".es-col-hero");
    if (m !== "full" || !img || !from || !hero) return;
    const aspect = from.width / from.height;
    // openVaim's own per-pick slide would fight the flight: the hero waits, hidden, and the flyer becomes it
    hero.style.setProperty("animation", "none");
    hero.style.setProperty("opacity", "0");
    img.classList.add("is-hold");
    flight = fly(doc, {
      src: img.currentSrc || img.src, from, ms: FLY_MS, shadow: "in",
      to: () => (hero.isConnected ? drawn(hero, aspect) : null),
      land: () => { hero.style.removeProperty("opacity"); streak(hero); },
    });
  }

  /** A light streak across the render as it lands. */
  function streak(hero: HTMLImageElement): void {
    const box = hero.isConnected ? drawn(hero) : null;
    if (!box) return;
    const s = el(doc, "span", "vc-cov-streak");
    Object.assign(s.style, { left: `${box.left - box.width * 0.1}px`, top: `${box.top + box.height * 0.5}px`, width: `${box.width * 1.2}px` });
    doc.body.append(s);
    const a = s.animate([
      { transform: "scaleX(0)", opacity: 0 },
      { transform: "scaleX(1)", opacity: 1, offset: 0.4 },
      { transform: "scaleX(1) scaleY(.2)", opacity: 0 },
    ], { duration: 520, easing: "cubic-bezier(.16,1,.3,1)", fill: "forwards" });
    a.addEventListener("finish", () => s.remove());
    a.addEventListener("cancel", () => s.remove());
    setTimeout(() => s.remove(), 1200);
  }

  /** The detail's weapon name, as a CSS string for the stage watermark (text only, quotes and backslashes escaped). */
  function nameWeapon(): void {
    if (!page || mode !== "detail") return;
    const name = isBuddies() ? "" : clean(page.querySelector(`${TABS}.is-on`)?.textContent ?? "");
    if (name === shownName) return;
    shownName = name;
    if (name) html.style.setProperty(NAME_VAR, `"${name.replace(/["\\]/g, "\\$&")}"`); else html.style.removeProperty(NAME_VAR);
  }

  /** Remembers what kind of pick re-rendered the detail (skin, variant, weapon), so the look can animate it. */
  function onPageClick(e: Event): void {
    const t = e.target instanceof Element ? e.target : null;
    if (!t) return;
    const sw = t.closest<HTMLElement>(".es-col-swatches button");
    if (sw) {
      html.setAttribute(PICK_ATTR, "variant");
      const c = sw.style.getPropertyValue("--sw");
      if (c && /^#[0-9a-f]{3,8}$/i.test(c.trim())) html.style.setProperty(PICK_VAR, c.trim()); else html.style.removeProperty(PICK_VAR);
    } else if (t.closest(".es-col-tile")) html.setAttribute(PICK_ATTR, "skin");
    else if (t.closest(".es-col-tabs button")) html.setAttribute(PICK_ATTR, "weapon");
    else if (t.closest(".es-col-kicker") && mode === "detail") safe(() => showOverview(true))();
    else if (mode === "detail" && t.classList.contains("es-col-row") && !isBuddies() && e instanceof MouseEvent) {
      // the row's ::before is the shuffle tile: the grid's first cell, left of the first skin
      const first = t.querySelector(".es-col-tile")?.getBoundingClientRect();
      if (first && e.clientX < first.left && e.clientY >= first.top && e.clientY <= first.bottom) safe(() => shuffle(t))();
    }
  }

  const sync = safe(() => {
    const on = enabled() && !nativeUi(doc) && html.hasAttribute("data-vc-skin") && !inRound() && openFn();
    const found = on ? doc.querySelector<HTMLElement>(PAGE) : null;
    if (!found) { if (page || root) teardown(); return; }
    if (found === page) {
      if (!root?.isConnected) teardown();
      else { place(); nameWeapon(); if (mode === "detail") { refreshBar(); filter(); } }
      return;
    }
    teardown();
    page = found;
    page.addEventListener("click", onPageClick, true);
    mode = "overview";
    showOverview(false);
  });

  // Esc in the detail steps back to the overview (openVaim's own Esc would close Collection altogether)
  const unregister = registerBack({
    id: "collection-detail",
    active: () => mode === "detail" && !!page?.isConnected && !!root?.isConnected && html.getAttribute(MODE_ATTR) === "detail",
    back: safe(() => showOverview(true)),
  });
  // Inspect is a level above the detail: Esc leaves it first
  const unregisterInspect = registerBack({
    id: "collection-inspect",
    active: () => inspecting && mode === "detail" && !!root?.isConnected,
    back: safe(() => setInspect(false)),
  });
  const onKey = (e: KeyboardEvent) => {
    if ((e.key !== "f" && e.key !== "F") || e.repeat || e.ctrlKey || e.altKey || e.metaKey || mode !== "detail" || !root?.isConnected || inRound() || foreignModal(doc)) return;
    const t = e.target;
    if (t instanceof HTMLInputElement || t instanceof HTMLTextAreaElement || (t instanceof HTMLElement && t.isContentEditable)) return;
    e.preventDefault();
    e.stopPropagation();
    safe(() => setInspect(!inspecting))();
  };
  doc.defaultView?.addEventListener("keydown", onKey, true);
  const onResize = () => place();
  doc.defaultView?.addEventListener("resize", onResize);
  // Runs in the observer's microtask, before the next paint: the overview covers the page in the same frame it opens.
  const observer = watchPage(() => {
    if (syncing) return;
    syncing = true;
    try { sync(); } finally { syncing = false; }
  }, { childList: true, subtree: true });
  sync();
  return () => {
    observer.disconnect();
    unregister();
    unregisterInspect();
    doc.defaultView?.removeEventListener("keydown", onKey, true);
    doc.defaultView?.removeEventListener("resize", onResize);
    teardown();
  };
}
