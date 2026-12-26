// Playlists. openVaim's playlist.js keeps them in localStorage "es-playlists-v1":
//   [{ id, name, items: [{ code, rounds (1..9), secs? }], opts: { auto, shuffle }, made, shared? }]
// It re-reads the key on every paint, so a write shows after window.__aimLobby.repaint(). Starting one goes
// through window.__aimPlaylist.open(id) + start(id), the same path as its START PLAYLIST button.
// README.md rule 7: we only create, change or delete playlists whose name starts with "AI · ".
import type { AiPlaylist, Playlist } from "@vaim-coach/contracts";
import type { Hook } from "./types.js";
import { guard, ok, fail, win, isFn } from "./types.js";
import { lobbyFresh, lobbyStale } from "./drills.js";
import { inRound } from "./page.js";
import { adapterError } from "../errors.js";
import { isOurs } from "../naming.js";

export const PLAYLISTS_KEY = "es-playlists-v1";
/** Options openVaim 1.6.x understands (playlist.js optsOf). Others are probed from existing playlists. */
const KNOWN_OPTS: Record<string, "boolean" | "number" | "string"> = { auto: "boolean", shuffle: "boolean" };
const CODE_RE = /^[\w-]{4,40}$/; // playlist.js share-code import rule
const PRIMITIVE = new Set(["boolean", "number", "string"]);

type Raw = Record<string, unknown> & { id: string; name: string; items: unknown[] };
const isRaw = (p: unknown): p is Raw =>
  !!p && typeof p === "object" && typeof (p as Raw).id === "string" && typeof (p as Raw).name === "string" && Array.isArray((p as Raw).items);

function readAll(): unknown[] {
  const text = localStorage.getItem(PLAYLISTS_KEY);
  if (text == null) return [];
  const parsed: unknown = JSON.parse(text);
  if (!Array.isArray(parsed)) throw adapterError(`${PLAYLISTS_KEY} is not a list`);
  return parsed;
}

const writeAll = (list: unknown[]) => localStorage.setItem(PLAYLISTS_KEY, JSON.stringify(list));
const repaintLobby = () => { try { win().__aimLobby?.repaint?.(); } catch { /* cosmetic */ } };

/** Option keys this openVaim version uses, with their value type. */
export function supportedOptions(all: unknown[] = readAll()): Record<string, string> {
  const out: Record<string, string> = { ...KNOWN_OPTS };
  for (const p of all) {
    const opts = isRaw(p) && p.opts && typeof p.opts === "object" ? (p.opts as Record<string, unknown>) : {};
    for (const [k, v] of Object.entries(opts)) if (!(k in out) && PRIMITIVE.has(typeof v)) out[k] = typeof v;
  }
  return out;
}


/** Contract view of a stored playlist (null if it doesn't fit the Playlist contract, e.g. an empty one). */
function toPlaylist(p: Raw): Playlist | null {
  if (!p.id || p.id.length > 128 || !p.name || p.name.length > 40 || !p.items.length || p.items.length > 50) return null;
  const items: Playlist["items"] = [];
  for (const i of p.items) {
    const it = i as { code?: unknown; rounds?: unknown } | null;
    if (!it || typeof it.code !== "string" || !CODE_RE.test(it.code) || !Number.isInteger(it.rounds) || (it.rounds as number) < 1 || (it.rounds as number) > 9) return null;
    items.push({ code: it.code, rounds: it.rounds as number });
  }
  const opts: Playlist["opts"] = {};
  if (p.opts && typeof p.opts === "object") for (const [k, v] of Object.entries(p.opts)) if (PRIMITIVE.has(typeof v)) opts[k] = v as boolean | number | string;
  return { id: p.id, name: p.name, items, opts, ...(Number.isInteger(p.made) && (p.made as number) >= 0 ? { made: p.made as number } : {}) };
}

export function listPlaylists(): Playlist[] {
  return readAll().filter(isRaw).map(toPlaylist).filter((p): p is Playlist => p !== null);
}

/**
 * Creates or replaces one of our playlists (matched by id). Unknown option keys are dropped.
 * Returns the stored playlist, what it replaced (for undo) and the dropped option keys.
 */
export function writePlaylist(input: AiPlaylist): { playlist: Playlist; before: unknown; dropped: string[] } {
  if (!isOurs(input.name)) throw adapterError("playlist name must start with the AI prefix");
  const all = readAll();
  const at = all.findIndex((p) => isRaw(p) && p.id === input.id);
  const old = at >= 0 ? (all[at] as Raw) : null;
  if (old && !isOurs(old.name)) throw adapterError("refused: that playlist belongs to the player");
  if (all.some((p, i) => i !== at && isRaw(p) && p.name === input.name)) throw adapterError(`a playlist named "${input.name}" already exists`);
  const supported = supportedOptions(all);
  const opts: Record<string, unknown> = {};
  const dropped: string[] = [];
  for (const [k, v] of Object.entries(input.opts ?? {})) {
    if (supported[k] === typeof v) opts[k] = v; else dropped.push(k);
  }
  const next: Raw = {
    id: input.id, name: input.name,
    items: input.items.map((s) => ({ code: s.code, rounds: s.rounds })),
    opts: { auto: true, ...opts },
    made: old && typeof old.made === "number" ? old.made : input.made ?? Date.now(),
  };
  if (at >= 0) all[at] = next; else all.push(next);
  writeAll(all);
  repaintLobby();
  const playlist = toPlaylist(next);
  if (!playlist) throw adapterError("written playlist does not read back");
  return { playlist, before: old, dropped };
}

/** Deletes one of our playlists. Returns the stored object (for undo). */
export function deletePlaylist(id: string): { before: unknown } {
  const all = readAll();
  const at = all.findIndex((p) => isRaw(p) && p.id === id);
  if (at < 0) throw adapterError(`playlist ${id} not found`);
  const old = all[at] as Raw;
  if (!isOurs(old.name)) throw adapterError("refused: that playlist belongs to the player");
  all.splice(at, 1);
  writeAll(all);
  repaintLobby();
  return { before: old };
}

const RELOAD_AFTER_MS = 300;
const START_KEY = "vaim-coach-start";

/**
 * Opens the Playlists map on that playlist and starts it, like pressing START PLAYLIST. A drill we just wrote is not
 * in the lobby's list yet: then the lobby loads again first, as openVaim does itself for drills made in its Creator.
 */
export function startPlaylist(id: string, reload: () => void = () => location.reload()): { started: boolean } {
  if (!lobbyStale()) return startNow(id);
  makeRoom();
  if (inRound()) throw adapterError("a round is running");
  sessionStorage.setItem(START_KEY, id);
  setTimeout(reload, RELOAD_AFTER_MS); // the answer to Coach goes out first
  return { started: false };
}

/** After that reload: starts the playlist as soon as the lobby is up. */
export function resumeStart(onError: (e: unknown) => void, waitMs = 30_000): void {
  const id = sessionStorage.getItem(START_KEY);
  if (!id) return;
  sessionStorage.removeItem(START_KEY);
  lobbyFresh();
  const until = Date.now() + waitMs;
  const timer = setInterval(() => {
    const ready = guard(() => (win().__aimLobby?.ready?.() && playlistStart.probe().ok ? ok("ready") : fail("lobby not ready"))).ok;
    if (!ready && Date.now() < until) return;
    clearInterval(timer);
    try { startNow(id); } catch (e) { onError(e); }
  }, 250);
}

/** A playlist left halfway stays "live". Ours, or one only showing its results, is ended; the user's own never. */
function makeRoom(): void {
  const api = win().__aimPlaylist;
  if (!api.live) return;
  // Newer versions show the live name without our prefix, so the stored playlist decides.
  const stored = readAll().find((p) => isRaw(p) && p.id === api.live.pid) as Raw | undefined;
  const done = api.live.phase === "summary" || isOurs(stored ? stored.name : api.live.name);
  if (done && !inRound() && isFn(api.stop)) api.stop();
  if (api.live) throw adapterError("a playlist is already running");
}

function startNow(id: string): { started: true } {
  const api = win().__aimPlaylist, lobby = win().__aimLobby;
  if (!readAll().some((p) => isRaw(p) && p.id === id)) throw adapterError(`playlist ${id} not found`);
  if (!lobby?.ready?.()) throw adapterError("the lobby is not ready (open VALORANT Training first)");
  makeRoom();
  api.open(id);
  api.start(id);
  if (!api.live) throw adapterError("openVaim did not start the playlist (are its drills installed?)");
  return { started: true };
}

export const playlistsRead: Hook = {
  feature: "playlistsRead",
  probe: () => guard(() => {
    const all = readAll();
    const bad = all.filter((p) => !isRaw(p)).length;
    return bad ? fail(`${bad}/${all.length} playlists have an unknown shape`) : ok(`${all.length} playlists; options: ${Object.keys(supportedOptions(all)).join(", ")}`);
  }),
};

export const playlistsWrite: Hook = {
  feature: "playlistsWrite",
  probe: () => guard(() => {
    const read = playlistsRead.probe();
    if (!read.ok) return read;
    // The UI that reads our key must be there, or written playlists would never show.
    const api = win().__aimPlaylist;
    if (!api || !isFn(api.open) || !isFn(api.start)) return fail("openVaim playlist UI (__aimPlaylist) not loaded");
    return ok("playlist store and UI present");
  }),
};

export const playlistStart: Hook = {
  feature: "playlistStart",
  probe: () => guard(() => {
    const api = win().__aimPlaylist, lobby = win().__aimLobby;
    if (!api || !isFn(api.open) || !isFn(api.start)) return fail("__aimPlaylist.open/start missing");
    if (!lobby || !isFn(lobby.ready)) return fail("__aimLobby.ready missing");
    return ok("playlist start available");
  }),
};
