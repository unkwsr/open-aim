// Drills. openVaim's Creator saves drills through the preload bridge window.__aimDesktop.studio
// (IPC aim:studio:list / get / save / remove -> app/studio-store.js, files in <profile>/studio-drills).
// openVaim's main process merges them into the VALORANT Training list when the lobby page loads, so a new drill
// shows after the lobby reloads. save({ drill, doc, type }) needs doc.schemaVersion === 2 and doc.meta; the lobby
// entry is named after drill.name; drill.code = an existing code keeps that drill (update), else a new random
// 16-hex code is made (the scenario's own shareCode is not kept). list() -> [{ code, name, note, mapId, type, updated, drill }].
// Reading covers every source: window.__aimDrillCatalog.list() (vAim: training, community, target tasks, own), else
// window.__aimLobby.drills() (the VALORANT Training list) next to the Creator list.
// README.md rule 7: we only create, change or delete drills whose name starts with "AI · ".
import type { AiDrill, DrillRef, DrillSource } from "@vaim-coach/contracts";
import type { Hook } from "./types.js";
import { guard, ok, fail, win, isFn } from "./types.js";
import { adapterError } from "../errors.js";
import { isOurs } from "../naming.js";

const NAME_MAX = 60; // studio-store.js cuts names at 60
const DESC_MAX = 300; // and descriptions at 300
const CODE_RE = /^[0-9a-f]{16}$/;
const MAX_DOC_BYTES = 4 * 1024 * 1024;
const REF_TYPES = new Set(["basic", "flash", "hold", "aim", "moment"]);
// The catalog names types the way the lobby shows them.
const TYPE_LABELS: Record<string, DrillRef["type"]> = { "Pre-aim": "aim", "Angle holding": "hold", "Anti-flash": "flash", Scenarios: "moment", Fundamentals: "basic" };
const CATALOG_WAIT_MS = 6000;
const SOURCES = new Set(["training", "community", "target", "yours", "ai"]);
const CODE = /^[\w-]{4,40}$/;
const LIST_MAX = 1000; // keeps the message under the bridge's 256 KB limit (about 200 bytes a drill)

let stale = false;
/** true once a drill was written: the lobby keeps its old list until the page loads again. */
export const lobbyStale = (): boolean => stale;
export const lobbyFresh = (): void => void (stale = false);

type Entry = { code: string; name: string; note?: string; mapId?: string | null; type?: string };
interface StudioApi {
  list(): Promise<unknown>;
  get(code: string): Promise<unknown>;
  save(payload: unknown): Promise<{ code?: unknown } | null>;
  remove(code: string): Promise<unknown>;
}

function studio(): StudioApi {
  const api = win().__aimDesktop?.studio;
  if (!api || !["list", "get", "save", "remove"].every((k) => isFn(api[k]))) throw adapterError("openVaim Creator bridge missing");
  return api as StudioApi;
}

const isEntry = (e: unknown): e is Entry => !!e && typeof e === "object" && typeof (e as Entry).code === "string" && typeof (e as Entry).name === "string";

async function entries(api: StudioApi): Promise<Entry[]> {
  const list = await api.list();
  return Array.isArray(list) ? list.filter(isEntry) : [];
}

function toRef(raw: unknown, source?: DrillSource): DrillRef | null {
  if (!isEntry(raw) || !CODE.test(raw.code)) return null;
  const e = raw as Entry & { source?: unknown; installed?: unknown; level?: string };
  const label = typeof e.type === "string" ? e.type : "", type = TYPE_LABELS[label] ?? label, known = REF_TYPES.has(type);
  const name = e.level && !e.name.includes(e.level) ? `${e.name} (${e.level})` : e.name; // the catalog cuts "Easy-" / "Hard-" off
  // The name prefix is ours only on the player's own list: a community drill may be called "AI · …" too.
  const said = source ?? (typeof e.source === "string" && SOURCES.has(e.source) ? (e.source as DrillSource) : undefined);
  const own = said === undefined || said === "yours" || said === "ai", ai = own && isOurs(e.name);
  return {
    code: e.code, name: name.slice(0, 80),
    type: known ? (type as DrillRef["type"]) : null,
    mapId: typeof e.mapId === "string" && e.mapId !== "range" ? e.mapId : null, ai,
    ...(said ? { source: own ? (ai ? "ai" : "yours") : said } : {}),
    ...(type && !known ? { skill: type.slice(0, 40) } : {}),
    ...(e.installed === false ? { installed: false } : {}),
  };
}

async function readList(from: () => unknown): Promise<unknown[]> {
  try { const l = await from(); return Array.isArray(l) ? l : []; } catch { return []; }
}

/** Every drill openVaim can put in a playlist, the player's own and ours first. */
export async function listDrills(): Promise<DrillRef[]> {
  const out = new Map<string, DrillRef>();
  const add = (list: unknown[], source?: DrillSource) => {
    for (const raw of list) {
      const ref = out.size < LIST_MAX ? toRef(raw, source) : null;
      if (ref && !out.has(ref.code)) out.set(ref.code, ref);
    }
  };
  add(await entries(studio()), "yours");
  // Its first read goes over the network; past the wait we take what it knows so far.
  const cat = win().__aimDrillCatalog;
  const wait = new Promise<unknown>((done) => setTimeout(() => done(cat?.peek?.()), CATALOG_WAIT_MS));
  const catalog = cat ? await readList(() => Promise.race([cat.list?.(), wait])) : [];
  if (catalog.length) add(catalog);
  else add(await readList(() => win().__aimLobby?.drills?.()), "training");
  return [...out.values()];
}

function sceneDoc(drill: AiDrill): Record<string, unknown> {
  const raw = drill.scene.doc;
  let doc: unknown;
  try { doc = typeof raw === "string" ? JSON.parse(raw) : JSON.parse(JSON.stringify(raw)); } catch { throw adapterError("scene.doc is not valid JSON"); }
  if (!doc || typeof doc !== "object" || Array.isArray(doc)) throw adapterError("scene.doc must be an object");
  const d = doc as Record<string, unknown>;
  if (d.schemaVersion !== 2) throw adapterError("scene.doc.schemaVersion must be 2");
  if (!d.meta || typeof d.meta !== "object") throw adapterError("scene.doc.meta missing");
  if (JSON.stringify(d).length > MAX_DOC_BYTES) throw adapterError("scene.doc too big");
  return d;
}

/**
 * Creates our drill, or updates the one of ours with the same name.
 * Returns openVaim's code (use it to delete), the replaced Creator drill (for undo) and reloadNeeded.
 */
export async function writeDrill(drill: AiDrill): Promise<{ code: string; created: boolean; before: unknown; reloadNeeded: true }> {
  const name = drill.item.name;
  if (!isOurs(name)) throw adapterError("drill name must start with the AI prefix");
  if (name.length > NAME_MAX) throw adapterError(`drill name longer than ${NAME_MAX} characters`);
  const doc = sceneDoc(drill);
  const api = studio();
  const same = (await entries(api)).filter((e) => e.name === name);
  if (same.some((e) => !isOurs(e.name))) throw adapterError("refused: name taken by a player drill");
  const old = same[0];
  const before = old ? await api.get(old.code) : null;
  const studioDrill = { name, note: drill.item.description.slice(0, DESC_MAX), ...(old ? { code: old.code } : {}) };
  const out = await api.save({ drill: studioDrill, doc, type: drill.item.type });
  if (!out || typeof out.code !== "string" || !CODE_RE.test(out.code)) throw adapterError("openVaim did not return a drill code");
  stale = true;
  return { code: out.code, created: !old, before, reloadNeeded: true };
}

/** Deletes one of our drills by openVaim code. Returns its Creator drill (for undo). */
export async function deleteDrill(code: string): Promise<{ before: unknown; reloadNeeded: true }> {
  if (!CODE_RE.test(code)) throw adapterError("bad drill code");
  const api = studio();
  const old = (await entries(api)).find((e) => e.code === code);
  if (!old) throw adapterError(`drill ${code} not found`);
  if (!isOurs(old.name)) throw adapterError("refused: that drill belongs to the player");
  const before = await api.get(code);
  await api.remove(code);
  return { before, reloadNeeded: true };
}

export const drillsRead: Hook = {
  feature: "drillsRead",
  probe: () => guard(() => {
    const api = win().__aimDesktop?.studio;
    return api && isFn(api.list) ? ok("Creator drill list available") : fail("__aimDesktop.studio.list missing");
  }),
};

export const drillsWrite: Hook = {
  feature: "drillsWrite",
  probe: () => guard(() => {
    const api = win().__aimDesktop?.studio;
    if (!api) return fail("__aimDesktop.studio missing");
    const missing = ["list", "get", "save", "remove"].filter((k) => !isFn(api[k]));
    return missing.length ? fail(`__aimDesktop.studio missing ${missing.join(", ")}`) : ok("Creator save/remove available");
  }),
};
