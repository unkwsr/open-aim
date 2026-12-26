// Which openVaim page we are on. openVaim serves its game and the Creator from its own local server.

/** openVaim serves its pages from http://localhost:8000 (app/main.js isLocal); a copy run from source uses 8137. */
export const OPENVAIM_ORIGINS = ["http://localhost:8000", "http://127.0.0.1:8000", "http://localhost:8137", "http://127.0.0.1:8137"] as const;
const STUDIO_PATH = /^\/(aim\/)?studio(\/|$)/;

/** true on openVaim's own pages (local server), false anywhere else. */
export function isOpenVaimPage(loc: Location = location): boolean {
  return (OPENVAIM_ORIGINS as readonly string[]).includes(loc.origin);
}

/** The Creator (Studio) is a separate page with its own look: no Coach UI there. */
export function isStudioPage(loc: Location = location): boolean {
  return STUDIO_PATH.test(loc.pathname);
}

/** The page's area on screen (no title bar), from standard window numbers only. */
export function screenRect(w: Window = window): { x: number; y: number; width: number; height: number } {
  const side = Math.max(0, Math.round((w.outerWidth - w.innerWidth) / 2));
  const top = Math.max(0, w.outerHeight - w.innerHeight - side);
  return { x: Math.round(w.screenX + side), y: Math.round(w.screenY + top), width: Math.round(w.outerWidth - 2 * side), height: Math.round(w.outerHeight - top - side) };
}

/** A round is being played (the game marks the body; the mouse may be locked). */
export function inRound(): boolean {
  return !!document.pointerLockElement || !!document.body?.classList.contains("al-training-active");
}

