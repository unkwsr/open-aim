// Envelope checks for CoachToPage inside the page. zod is ~450 KB minified (not tree-shakable), too heavy for the
// in-page bundle (rule 6), so the page checks shapes by hand here and Coach parses both directions with the zod
// schemas from @vaim-coach/contracts (the bridge in apps/coach). Hooks re-check every value they write.
import type { CoachToPage } from "@vaim-coach/contracts";

const obj = (v: unknown): v is Record<string, unknown> => !!v && typeof v === "object" && !Array.isArray(v);
const str = (v: unknown): v is string => typeof v === "string" && v.length > 0 && v.length <= 128;
const nat = (v: unknown): v is number => Number.isInteger(v) && (v as number) >= 0;

const IMPORT_STATES = new Set(["picking", "importing", "done", "canceled", "failed"]);

const CHECKS: Record<CoachToPage["type"], (m: Record<string, unknown>) => string | null> = {
  panelState: (m) => (obj(m.state) && nat(m.state.unreviewed) && Array.isArray(m.state.clips) && obj(m.state.update) ? null : "state"),
  setBadge: (m) => (nat(m.count) ? null : "count"),
  matchList: (m) => (Array.isArray(m.matches) && m.matches.length <= 500 && m.matches.every((x) => obj(x) && str(x.matchId) && nat(x.mistakes)) ? null : "matches"),
  importStatus: (m) => (obj(m.status) && IMPORT_STATES.has(m.status.state as string) && nat(m.status.added) && nat(m.status.duplicates) && nat(m.status.rejected) ? null : "status"),
  replayProgress: (m) => (obj(m.progress) && nat(m.progress.total) && nat(m.progress.ready) && Array.isArray(m.progress.jobs) && m.progress.jobs.length <= 100 ? null : "progress"),
  requestResults: (m) => (nat(m.since) ? null : "since"),
  requestDrills: () => null,
  requestPlaylists: () => null,
  writeDrill: (m) => (obj(m.drill) && obj(m.drill.item) && obj(m.drill.scene) && typeof m.drill.item.name === "string" ? null : "drill"),
  writePlaylist: (m) => (obj(m.playlist) && str(m.playlist.id) && typeof m.playlist.name === "string" && Array.isArray(m.playlist.items) ? null : "playlist"),
  deleteAiItem: (m) => ((m.kind === "drill" || m.kind === "playlist") && str(m.targetId) ? null : "kind/targetId"),
  startPlaylist: (m) => (str(m.playlistId) ? null : "playlistId"),
  triggerUpdater: () => null,
  reprobe: () => null,
  connectState: (m) => (obj(m.state) && Array.isArray(m.state.clients) && m.state.clients.every((c) => obj(c) && typeof c.client === "string" && typeof c.installed === "boolean" && typeof c.connected === "boolean")
    && typeof m.state.ask === "string" && (m.state.command === null || (obj(m.state.command) && typeof m.state.command.command === "string" && Array.isArray(m.state.command.args) && obj(m.state.command.env))) ? null : "state"),
  connectResult: (m) => (str(m.requestId) && obj(m.result) && (m.result.target === "claude" || m.result.target === "chatgpt") && typeof m.result.ok === "boolean"
    && typeof m.result.message === "string" && m.result.message.length <= 400 && Array.isArray(m.result.clients) ? null : "requestId/result"),
  setSkin: (m) => (typeof m.enabled === "boolean" && (m.motion === "full" || m.motion === "reduced" || m.motion === "off") ? null : "enabled/motion"),
};

/** Returns the message, or an error string naming the first bad field. */
export function checkCoachToPage(raw: unknown, protocol: number): CoachToPage | string {
  if (!obj(raw)) return "not an object";
  if (raw.v !== protocol) return `protocol ${String(raw.v)} (want ${protocol})`;
  if (!str(raw.id)) return "id";
  const check = CHECKS[raw.type as CoachToPage["type"]];
  if (!check) return `unknown type ${String(raw.type)}`;
  const bad = check(raw);
  return bad ? `bad ${bad}` : (raw as unknown as CoachToPage);
}
