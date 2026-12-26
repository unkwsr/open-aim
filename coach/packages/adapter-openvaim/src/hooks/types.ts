import type { Feature, ProbeResult } from "@vaim-coach/contracts";

/**
 * One integration point with openVaim. Only files in hooks/ may know openVaim
 * internals (selectors, storage keys, window globals, IPC names). README.md rule 2.
 *
 * probe() must never throw and must be cheap: it runs on every page load.
 * A failing probe disables the feature; it never throws into the game.
 */
export interface Hook {
  readonly feature: Feature;
  probe(): ProbeResult;
}

/** Wrap a probe so an exception becomes { ok: false } instead of reaching the game. */
export function safeProbe(hook: Hook): ProbeResult {
  try {
    return hook.probe();
  } catch (err) {
    return { ok: false, detail: `probe threw: ${err instanceof Error ? err.message : String(err)}`.slice(0, 500) };
  }
}

// ── helpers for hooks ──────────────────────────────────────────────────────

export const ok = (detail: string): ProbeResult => ({ ok: true, detail: detail.slice(0, 500) });
export const fail = (detail: string): ProbeResult => ({ ok: false, detail: detail.slice(0, 500) });

/** The game's globals, typed loosely: every access is guarded because upstream can change them. */
// eslint-disable-next-line @typescript-eslint/no-explicit-any
export type Loose = Record<string, any>;
export const win = (): Loose => globalThis as unknown as Loose;
// eslint-disable-next-line @typescript-eslint/no-explicit-any
export const isFn = (v: unknown): v is (...args: any[]) => any => typeof v === "function";

/** Runs a probe body and turns any exception into a failed probe. */
export function guard(body: () => ProbeResult): ProbeResult {
  try {
    return body();
  } catch (err) {
    return fail(`probe threw: ${err instanceof Error ? err.message : String(err)}`);
  }
}
