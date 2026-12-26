// pointer-lock sleep. openVaim shares one page watcher (window.__aimWatchPage) between its UI scripts;
// it disconnects every MutationObserver while the mouse is locked in a round and runs each callback once
// on unlock. We reuse it so Coach adds zero work during a round. If it disappears, an identical fallback runs.
import type { Hook } from "./types.js";
import { inRound } from "./page.js";
import { guard, ok, win, isFn } from "./types.js";

type Callback = (records: MutationRecord[]) => void;
const locked = () => !!document.pointerLockElement;

const fallbackWatchers: { observer: MutationObserver; callback: Callback; options: MutationObserverInit }[] = [];
let fallbackListening = false;

function fallbackWatch(callback: Callback, options: MutationObserverInit): MutationObserver {
  const observer = new MutationObserver(callback);
  fallbackWatchers.push({ observer, callback, options });
  if (!locked()) observer.observe(document.documentElement, options);
  if (!fallbackListening) {
    fallbackListening = true;
    document.addEventListener("pointerlockchange", () => {
      const sleep = locked();
      for (const w of fallbackWatchers) {
        if (sleep) w.observer.disconnect();
        else { w.observer.observe(document.documentElement, w.options); w.callback([]); }
      }
    });
  }
  return observer;
}

/** Watch the page; sleeps while the pointer is locked. The callback is wrapped so it never throws into the game. */
export function watchPage(callback: Callback, options: MutationObserverInit = { childList: true, subtree: true }): MutationObserver {
  const safe: Callback = (records) => { try { callback(records); } catch (error) { console.warn("[vaim-coach] watcher:", error); } };
  const shared = win().__aimWatchPage;
  if (isFn(shared)) {
    try { return shared(safe, options) as MutationObserver; } catch { /* fall through */ }
  }
  return fallbackWatch(safe, options);
}

/** Runs fn every time the pointer unlocks (pause, results, lobby). */
export function onUnlock(fn: () => void): void {
  document.addEventListener("pointerlockchange", () => { if (!locked()) { try { fn(); } catch { /* never into the game */ } } });
}

export const isLocked = locked;

/**
 * Calls fn with whether a round is being played, whenever that changes. openVaim's native engine holds the mouse
 * itself, so the page then only shows it in a class on the body. Returns how to stop.
 */
export function onRoundChange(fn: (playing: boolean) => void): () => void {
  let last = inRound();
  const check = () => {
    const now = inRound();
    if (now === last) return;
    last = now;
    try { fn(now); } catch { /* never into the game */ }
  };
  const observer = new MutationObserver(check);
  if (document.body) observer.observe(document.body, { attributes: true, attributeFilter: ["class"] });
  document.addEventListener("pointerlockchange", check);
  return () => { observer.disconnect(); document.removeEventListener("pointerlockchange", check); };
}

export const pointerLockSleep: Hook = {
  feature: "pointerLockSleep",
  probe: () => guard(() => isFn(win().__aimWatchPage)
    ? ok("using openVaim's shared page watcher (sleeps while locked)")
    : ok("openVaim page watcher missing; using our own pointer-lock-aware watcher")),
};
