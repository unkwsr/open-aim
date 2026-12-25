// openVaim's own updater (app/release-updates.js in the main process), reached through the preload bridge
// window.__aimDesktop.updates { state, check, install, onState }. state: { status, currentVersion, release?: { version },
// pendingVersion?, supported, progress, error }. Its panel is window.__aimReleaseUpdates.open(); the lobby bar's
// ".es-bar-updates" button opens the same panel.
// We never install silently: install() only runs on an explicit "Update all", when a verified release is
// "available" and the build supports in-app install. Otherwise openVaim's own panel opens so the player can act.
import type { Hook } from "./types.js";
import { guard, ok, fail, win, isFn } from "./types.js";
import { adapterError } from "../errors.js";

export interface UpdaterInfo {
  status: string;
  currentVersion: string | null;
  available: string | null;
  supported: boolean;
}

interface UpdatesApi {
  state(): Promise<unknown>;
  check(): Promise<unknown>;
  install(): Promise<unknown>;
  onState(cb: (s: unknown) => void): unknown;
}

function api(): UpdatesApi {
  const u = win().__aimDesktop?.updates;
  if (!u || !["state", "check", "install"].every((k) => isFn(u[k]))) throw adapterError("openVaim updater bridge missing");
  return u as UpdatesApi;
}

export function toInfo(raw: unknown): UpdaterInfo {
  const s = (raw && typeof raw === "object" ? raw : {}) as { status?: unknown; currentVersion?: unknown; release?: { version?: unknown } | null; pendingVersion?: unknown; supported?: unknown };
  const available = typeof s.release?.version === "string" ? s.release.version : typeof s.pendingVersion === "string" ? s.pendingVersion : null;
  return {
    status: typeof s.status === "string" ? s.status : "unknown",
    currentVersion: typeof s.currentVersion === "string" ? s.currentVersion : null,
    available,
    supported: s.supported === true,
  };
}

export async function updaterInfo(): Promise<UpdaterInfo> {
  return toInfo(await api().state());
}

/** Shows openVaim's own update panel (it checks GitHub when opened). */
export function openUpdatePanel(): boolean {
  const panel = win().__aimReleaseUpdates;
  if (panel && isFn(panel.open)) { panel.open(); return true; }
  const button = document.querySelector<HTMLButtonElement>(".es-bar-updates");
  if (button) { button.click(); return true; }
  return false;
}

/** "Update all" for openVaim: install a verified available release, else check and show the panel. */
export async function triggerUpdate(): Promise<{ action: "installing" | "panel"; info: UpdaterInfo }> {
  const u = api();
  let info = toInfo(await u.state());
  if (info.status !== "available") info = toInfo((await u.check()) ?? (await u.state()));
  const panelShown = openUpdatePanel(); // the player sees progress (or the GitHub link) in openVaim's own panel
  if (info.status === "available" && info.supported) {
    await u.install();
    return { action: "installing", info };
  }
  if (!panelShown) throw adapterError("openVaim update panel not available");
  return { action: "panel", info };
}

/** Subscribes to updater state changes. Returns an unsubscribe function (no-op if unavailable). */
export function onUpdaterChange(fn: (info: UpdaterInfo) => void): () => void {
  try {
    const u = win().__aimDesktop?.updates;
    if (!u || !isFn(u.onState)) return () => {};
    const off: unknown = u.onState((raw: unknown) => { try { fn(toInfo(raw)); } catch { /* never into the game */ } });
    return isFn(off) ? off : () => {};
  } catch { return () => {}; }
}

export const updaterTrigger: Hook = {
  feature: "updaterTrigger",
  probe: () => guard(() => {
    const u = win().__aimDesktop?.updates;
    if (!u) return fail("__aimDesktop.updates missing");
    const missing = ["state", "check", "install", "onState"].filter((k) => !isFn(u[k]));
    if (missing.length) return fail(`__aimDesktop.updates missing ${missing.join(", ")}`);
    return ok(isFn(win().__aimReleaseUpdates?.open) ? "updater bridge + panel available" : "updater bridge available (panel not loaded yet)");
  }),
};
