// Native v2 UI: a vAim build that draws Coach's design system v2 itself (its own theme, fonts and screens) marks
// <html data-vc-native>. On such a page the adapter adds none of its runtime look (skin, buy-menu skin, Collection
// overview, theme + fonts) and leaves Esc to the page; Replays keep working, and the Coach button and panel
// show while the player turned Coach on there (coachShown).
// Checked at the moment of use, never cached: the page sets the mark from its own UI script.

/** The page's own mark (set on <html>). */
const NATIVE_ATTR = "data-vc-native";
/**
 * On a native page Coach is opt-in: the page's own setting writes <html data-vc-coach="on"|"off"> and fires this window
 * event when it changes. A native page without the attribute counts as off. Replays and drills do not depend on it.
 */
const COACH_ATTR = "data-vc-coach";
const COACH_EVENT = "vc-coach-change";
/** The page forces `font-family: var(<this>) !important` on every element; Coach surfaces set it to their own family. */
const HOST_FONT_VAR = "--es-head";
/**
 * The page also forces `letter-spacing: normal !important` on every element and `text-transform: none !important` on
 * every button, both without id weight: one id-weight :is() with !important takes them back on Coach's surfaces.
 */
const ID = "#vc-g";

export const NATIVE_DETAIL = "native v2 UI";

/** Does this page draw the v2 UI itself? Never throws. */
export function nativeUi(doc: Document | undefined = typeof document === "undefined" ? undefined : document): boolean {
  try { return !!doc?.documentElement?.hasAttribute(NATIVE_ATTR); } catch { return false; }
}

/** May the Coach button, badge and screen show? Always on a stock page; on a native one only while the player turned it on. */
export function coachShown(doc: Document = document): boolean {
  return !nativeUi(doc) || doc.documentElement.getAttribute(COACH_ATTR) === "on";
}

/** Calls `changed` when the page's Coach setting changes. Returns how to stop. */
export function watchCoachShown(changed: () => void, doc: Document = document): () => void {
  const win = doc.defaultView;
  const on = () => { try { changed(); } catch { /* never into the game */ } };
  win?.addEventListener(COACH_EVENT, on);
  return () => win?.removeEventListener(COACH_EVENT, on);
}

/**
 * The type guard for a native page, one plain rule per selector: the page's forced font family reads a custom
 * property, so setting it on Coach's own elements is enough (no !important, no id weight). `scope` = Coach's surface
 * roots (the page's own screens are never touched); an empty selector targets the roots themselves.
 */
export function nativeFontRule(selector: string, familyVar: string, scope: string, spacing?: string): string {
  const sel = selector ? `:is(${ID},${scope}) :is(${selector})` : `:is(${ID},${scope})`;
  return `${sel}{${HOST_FONT_VAR}:var(${familyVar})${spacing === undefined ? "" : `;letter-spacing:${spacing}!important`}}`;
}

/** Spaced caps on Coach's own buttons (the page drops text-transform on every button). */
export function nativeCapsRule(selector: string, scope: string): string {
  return `:is(${ID},${scope}) :is(${selector}){text-transform:uppercase!important}`;
}

/**
 * Calls `turned` once if the page marks itself native after Coach started (the game window may run its UI scripts
 * after DOMContentLoaded, when the adapter is already up). Watches only <html>'s one attribute. Returns how to stop.
 */
export function watchNative(turned: () => void, doc: Document = document): () => void {
  const root = doc.documentElement;
  const View = doc.defaultView?.MutationObserver;
  if (!root || !View || nativeUi(doc)) return () => {};
  const mo = new View(() => {
    if (!nativeUi(doc)) return;
    mo.disconnect();
    try { turned(); } catch { /* never into the game */ }
  });
  mo.observe(root, { attributes: true, attributeFilter: [NATIVE_ATTR] });
  return () => mo.disconnect();
}
