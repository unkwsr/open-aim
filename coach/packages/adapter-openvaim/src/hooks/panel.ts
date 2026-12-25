// Where and when the Coach panel may show inside openVaim. The panel itself (ui/panel-view.ts) is generic;
// this hook only knows the game's page structure: the lobby root and the "round is running" body class.
import type { Hook } from "./types.js";
import { guard, ok, fail } from "./types.js";
import { inRound } from "./page.js";
import { onUnlock, watchPage } from "./page-watch.js";

const LOBBY_ROOT = ".hall-root";
/** The game's own modal layers; the panel closes when one of them opens. */
const GAME_DIALOGS = '[role="dialog"]:not(.vc-panel), .hall-dialog, .es-tool-shade, .es-startup';

export function gameDialogOpen(): boolean {
  return !!document.querySelector(GAME_DIALOGS);
}

/** The panel mounts on <body>, above the game's lobby. */
export function panelHost(): HTMLElement | null {
  return document.body;
}

/** Where the Coach screen starts: the bottom of the lobby's top bar (0 when there is none). */
export function panelTop(): number {
  try { return Math.max(0, Math.round(document.querySelector(".hall-topnav")?.getBoundingClientRect().bottom ?? 0)); } catch { return 0; }
}

/** Calls hide() when a round starts or a game dialog opens. Rounds lock the pointer, so pointerlockchange covers it. */
export function watchPanelVisibility(hide: () => void): void {
  document.addEventListener("pointerlockchange", () => { if (document.pointerLockElement) hide(); });
  onUnlock(() => { if (inRound()) hide(); });
  watchPage(() => { if (inRound() || gameDialogOpen()) hide(); }, { attributes: true, attributeFilter: ["class"], childList: true });
}

export const panel: Hook = {
  feature: "panel",
  probe: () => guard(() => {
    if (!document.body) return fail("no <body> yet");
    return document.querySelector(LOBBY_ROOT) ? ok("lobby root found") : fail(`lobby root (${LOBBY_ROOT}) not on this page`);
  }),
};
