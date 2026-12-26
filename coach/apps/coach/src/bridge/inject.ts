import { BRIDGE_BINDING, BRIDGE_PROTOCOL, BRIDGE_RECEIVE } from "@vaim-coach/contracts";

/** Guard so the bundle runs once per document even if both injection paths fire. */
export const INJECTED_FLAG = "__coachInjected";

export interface WrapOptions {
  /** Origins (scheme://host:port) the bundle may run in. Anything else is skipped in-page. */
  allowedOrigins: readonly string[];
}

/**
 * Wraps the adapter bundle so it:
 *  - only runs in allowed origins and only in the top frame,
 *  - runs at most once per document,
 *  - can never throw into the game (errors go to Coach as a `log` message instead).
 */
export function wrapBundle(bundle: string, opts: WrapOptions): string {
  const origins = JSON.stringify(opts.allowedOrigins);
  const binding = JSON.stringify(BRIDGE_BINDING);
  const flag = JSON.stringify(INJECTED_FLAG);
  return `;(function(){
  try {
    if (window.top !== window) return;
    if (${origins}.indexOf(location.origin) === -1) return;
    if (window[${flag}]) return;
    Object.defineProperty(window, ${flag}, { value: true });
  } catch (_) { return; }
  var run = function(){
    try {
      (function(){
${bundle}
      }).call(window);
    } catch (e) {
      try {
        window[${binding}](JSON.stringify({ v: ${BRIDGE_PROTOCOL}, id: "err-" + Date.now().toString(36) + Math.random().toString(36).slice(2, 8), type: "log", level: "error", msg: ("bundle: " + String(e && e.stack || e)).slice(0, 2000) }));
      } catch (_) {}
    }
  };
  // addScriptToEvaluateOnNewDocument runs before the DOM exists; wait for it.
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", run, { once: true });
  else run();
})();`;
}

/** Expression that hands a validated message to the in-page adapter. Evaluates to true if a receiver exists. */
export function deliverExpression(json: unknown): string {
  const recv = JSON.stringify(BRIDGE_RECEIVE);
  return `(function(m){ try { var f = window[${recv}]; if (typeof f === "function") { f(m); return true; } return false; } catch (_) { return false; } })(${JSON.stringify(json)})`;
}
