/**
 * In-page entry, bundled by build.mjs into an IIFE and injected over CDP
 * (Page.addScriptToEvaluateOnNewDocument + one Runtime.evaluate on the current page).
 * Coach → page: the bridge calls window.__coachReceive(msg); each message gets an "ack" with its id.
 * page → Coach: the "__coach" binding (Runtime.addBinding).
 */
import { BRIDGE_BINDING, BRIDGE_RECEIVE } from "./constants.js";
import { isOpenVaimPage } from "./hooks/page.js";
import { createRuntime, type Runtime } from "./runtime.js";

const g = globalThis as unknown as Record<string, unknown>;

if (typeof g[BRIDGE_RECEIVE] !== "function" && isOpenVaimPage()) {
  const send = (json: string): boolean => {
    const binding = g[BRIDGE_BINDING];
    if (typeof binding !== "function") return false;
    try { binding(json); return true; } catch { return false; }
  };
  const ready = new Promise<Runtime>((resolve) => {
    const start = () => {
      try { resolve(createRuntime({ send, connected: () => typeof g[BRIDGE_BINDING] === "function" })); } catch (e) {
        const msg = `adapter failed to start: ${e instanceof Error ? e.message : String(e)}`.slice(0, 2000);
        send(JSON.stringify({ v: 1, id: `boot-${Date.now()}`, type: "log", level: "error", msg }));
      }
    };
    if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start, { once: true });
    else start();
  });
  g[BRIDGE_RECEIVE] = (msg: unknown) => ready.then((rt) => rt.receive(msg));
}
