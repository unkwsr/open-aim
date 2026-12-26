// Esc = one step back. openVaim's own screens already do this (map picker, playlist edit, Target Workshop fields,
// Community Workshop menus, its dialogs), but a screen Coach adds on top of openVaim (the Collection overview with
// openVaim's weapon detail under it) would skip a level: openVaim's Collection closes itself on any Esc. Every such
// level registers here, and one capture-phase keydown listener steps back through the topmost active one first.
//
// It only acts when one of our levels is on top. Never during a round (pointer lock / body.al-training-active),
// never while an openVaim dialog is open (that dialog gets its Esc), never on a field that still has text (the field
// clears itself first), and a held Esc (key repeat) never runs through several levels.
import type { ProbeResult } from "@vaim-coach/contracts";
import { guard, ok, fail } from "./types.js";
import { inRound } from "./page.js";
import { nativeUi, NATIVE_DETAIL } from "./native.js";

/** One screen level that Esc should leave before openVaim's own Esc runs. */
export interface BackLevel {
  /** For logs and tests. */
  id: string;
  /** Is this level showing (and on top of the levels registered before it)? */
  active(): boolean;
  /** Go one step back. */
  back(): void;
}

/** openVaim's dialogs and modal shades (not ours: ours carry a vc- id or class). */
const FOREIGN_MODAL = 'dialog[open], [role="dialog"], [aria-modal="true"], .hall-dialog, .es-tool-shade, .es-workshop-scrim, .al-wkr';

const levels: BackLevel[] = [];
let mounted: { doc: Document; count: number; stop: () => void } | null = null;

/** Adds a level (later registrations count as higher). Returns how to remove it. */
export function registerBack(level: BackLevel): () => void {
  levels.push(level);
  return () => { const i = levels.indexOf(level); if (i >= 0) levels.splice(i, 1); };
}

export function probe(): ProbeResult {
  return guard(() => {
    if (typeof document === "undefined" || typeof window === "undefined") return fail("no document");
    return nativeUi() ? fail(`${NATIVE_DETAIL}: the page steps Esc back itself`) : ok(`back navigation ready (${levels.length} levels)`);
  });
}

const ours = (e: Element) => !!e.closest('[id^="vc-"], [class^="vc-"], [class*=" vc-"]');

/** An openVaim dialog that is showing: its own Esc handling wins. */
export function foreignModal(doc: Document = document): boolean {
  for (const e of doc.querySelectorAll<HTMLElement>(FOREIGN_MODAL)) {
    if (ours(e) || e.hidden) continue;
    if (e instanceof HTMLDialogElement && !e.open) continue;
    if (typeof e.checkVisibility === "function" ? e.checkVisibility() : e.isConnected) return true;
  }
  return false;
}

function editable(t: EventTarget | null): t is HTMLInputElement | HTMLTextAreaElement {
  return (t instanceof HTMLInputElement && !/^(checkbox|radio|range|button|submit|color)$/.test(t.type)) || t instanceof HTMLTextAreaElement;
}

/** The level Esc would leave right now, or null when Esc belongs to openVaim. */
export function topLevel(): BackLevel | null {
  for (let i = levels.length - 1; i >= 0; i--) {
    const l = levels[i];
    try { if (l?.active()) return l; } catch { /* a broken level never blocks Esc */ }
  }
  return null;
}

/** Installs the listener (once per document; nested mounts share it). Returns how to stop. */
export function mountBackNav(doc: Document = document): () => void {
  const view = doc.defaultView;
  if (!view) return () => {};
  if (mounted && mounted.doc === doc) {
    mounted.count++;
    let done = false;
    return () => { if (done || !mounted) return; done = true; if (--mounted.count <= 0) mounted.stop(); };
  }
  let held = false;
  const onKey = (e: KeyboardEvent) => {
    if (e.key !== "Escape" || e.defaultPrevented || e.isComposing || e.ctrlKey || e.altKey || e.metaKey) return;
    if (inRound() || nativeUi(doc)) return; // a native v2 page owns Esc
    if (e.repeat && held) { e.preventDefault(); e.stopImmediatePropagation(); return; } // holding Esc steps back once
    if (editable(e.target) && e.target.value) return; // the field clears itself first
    if (foreignModal(doc)) return;
    const level = topLevel();
    if (!level) return;
    e.preventDefault();
    e.stopImmediatePropagation();
    held = true;
    try { level.back(); } catch (err) { console.warn("[vaim-coach] back:", level.id, err); }
  };
  const onUp = (e: KeyboardEvent) => { if (e.key === "Escape") held = false; };
  const onBlur = () => { held = false; };
  view.addEventListener("keydown", onKey, true);
  view.addEventListener("keyup", onUp, true);
  view.addEventListener("blur", onBlur);
  const stop = () => {
    view.removeEventListener("keydown", onKey, true);
    view.removeEventListener("keyup", onUp, true);
    view.removeEventListener("blur", onBlur);
    if (mounted?.doc === doc) mounted = null;
  };
  mounted = { doc, count: 1, stop };
  let done = false;
  return () => { if (done || !mounted) return; done = true; if (--mounted.count <= 0) mounted.stop(); };
}
