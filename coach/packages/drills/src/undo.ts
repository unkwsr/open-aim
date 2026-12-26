// Undo for every write Coach makes into openVaim (README.md rule 7).
//
// Pure: given what is there now and what we want, this returns the snapshot to log before the
// write and, later, the write that reverses it. Storing snapshots is the Local API's job (T5);
// applying writes is the adapter's (T2). Nothing here touches openVaim.
import { AiDrill, AiPlaylist, UndoSnapshot } from "@vaim-coach/contracts";
import { isOurs } from "./naming.js";
import { assertWritable, type GeneratedCheckOptions } from "./validator.js";

export type Target =
  | { kind: "drill"; value: AiDrill }
  | { kind: "playlist"; value: AiPlaylist };

/** A write for the adapter to apply. `value` null = delete `targetId`. */
export interface Write {
  kind: "drill" | "playlist";
  op: "create" | "update" | "delete";
  targetId: string;
  value: AiDrill | AiPlaylist | null;
}

export class NotOursError extends Error {
  constructor(name: string) {
    super(`Refusing to touch "${name}": Coach only changes drills and playlists named "AI · …".`);
    this.name = "NotOursError";
  }
}

const idOf = (t: Target) => (t.kind === "drill" ? t.value.item.shareCode : t.value.id);
const nameOf = (t: Target) => (t.kind === "drill" ? t.value.item.name : t.value.name);

function parseTarget(t: Target): Target {
  return t.kind === "drill" ? { kind: "drill", value: AiDrill.parse(t.value) } : { kind: "playlist", value: AiPlaylist.parse(t.value) };
}

/**
 * Plan one write. `before` is what openVaim holds now under the same id (or null), as the adapter
 * read it; `after` is what we want (null = delete). Validates, refuses anything not ours, and
 * returns the write plus the snapshot to log first.
 */
export function planWrite(
  before: Target | null,
  after: Target | null,
  now: Date,
  opts: GeneratedCheckOptions = {},
): { write: Write; snapshot: UndoSnapshot } {
  if (before && after && before.kind !== after.kind) throw new Error("before and after must be the same kind.");
  // The user's own items are never edited or deleted, even if an id collides.
  for (const t of [before, after]) if (t && !isOurs(nameOf(t))) throw new NotOursError(nameOf(t));
  const b = before && parseTarget(before);
  const a = after && parseTarget(after);
  if (a?.kind === "drill") assertWritable(a.value, opts);
  if (b && a && idOf(b) !== idOf(a)) throw new Error("before and after must have the same id.");

  const ref = a ?? b;
  if (!ref) throw new Error("Nothing to write.");
  const op = !b ? "create" : !a ? "delete" : "update";
  const at = now.getTime();
  const snapshot = UndoSnapshot.parse({
    id: `${ref.kind}-${idOf(ref)}-${at}`,
    at,
    kind: ref.kind,
    op,
    targetId: idOf(ref),
    targetName: nameOf(ref),
    before: b?.value ?? null,
    after: a?.value ?? null,
  });
  return { write: { kind: ref.kind, op, targetId: idOf(ref), value: a?.value ?? null }, snapshot };
}

/** The write that reverses a snapshot: create → delete, delete → re-create, update → old value. */
export function undoWrite(s: UndoSnapshot): Write {
  const snap = UndoSnapshot.parse(s);
  const restore = (v: unknown) => (snap.kind === "drill" ? AiDrill.parse(v) : AiPlaylist.parse(v));
  switch (snap.op) {
    case "create":
      return { kind: snap.kind, op: "delete", targetId: snap.targetId, value: null };
    case "delete":
      return { kind: snap.kind, op: "create", targetId: snap.targetId, value: restore(snap.before) };
    case "update":
      return { kind: snap.kind, op: "update", targetId: snap.targetId, value: restore(snap.before) };
  }
}
