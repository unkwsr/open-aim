// Validator for scenario files.
//
// Part 1, `checkScenarioFiles`, mirrors openVaim's `scripts/build-scenarios.mjs --check` @ 26b770e
// rule for rule, with the same messages, so a drill that passes here passes upstream CI.
// Part 2, `checkGenerated`, adds the rules Coach needs before it writes anything into openVaim:
// the `AI · ` prefix, lobby length limits, a parseable schema-2 doc whose references resolve,
// and no clash with a name the user already has.
import { AiDrill, DrillType, type DrillRef } from "@vaim-coach/contracts";
import { isOurs, MAX_DESCRIPTION, MAX_DRILL_NAME } from "./naming.js";
import { sceneHashFor } from "./ids.js";

export interface ScenarioFile {
  /** File name only, e.g. "ai-micro-flick.json". */
  file: string;
  /** Parsed JSON, or the raw text when it should be parsed here. */
  data: unknown;
}

export interface CheckResult {
  ok: boolean;
  errors: string[];
}

const isObj = (x: unknown): x is Record<string, unknown> => !!x && typeof x === "object";

/** Mirrors build-scenarios.mjs --check. `folder` only prefixes messages, as upstream does. */
export function checkScenarioFiles(files: ScenarioFile[], folder = "scenarios"): CheckResult {
  const errors: string[] = [];
  const seenCodes = new Map<string, string>();
  const seenNames = new Map<string, string>();

  for (const { file, data: raw } of [...files].filter((f) => f.file.endsWith(".json")).sort((a, b) => (a.file < b.file ? -1 : a.file > b.file ? 1 : 0))) {
    const fail = (msg: string) => errors.push(`${folder}/${file}: ${msg}`);
    if (!/^[a-z0-9]+(-[a-z0-9]+)*\.json$/.test(file)) fail("file name must be lowercase-with-dashes.json");
    let data: unknown = raw;
    if (typeof raw === "string") {
      try {
        data = JSON.parse(raw.replace(/^\uFEFF/, ""));
      } catch (err) {
        fail(`not valid JSON (${(err as Error).message})`);
        continue;
      }
    }
    const { item, scene } = (isObj(data) ? data : {}) as { item?: unknown; scene?: unknown };
    if (!isObj(item)) { fail('missing "item"'); continue; }
    if (!isObj(scene)) { fail('missing "scene"'); continue; }

    for (const key of ["name", "description"] as const) {
      const s = item[key];
      if (typeof s !== "string" || !s.trim()) fail(`item.${key} must be a non-empty string`);
    }
    const shareCode = typeof item.shareCode === "string" ? item.shareCode : "";
    if (!/^[0-9a-f]{16}$/.test(shareCode)) fail("item.shareCode must be 16 lowercase hex characters");
    if (item.sceneKey !== `set-${String(item.shareCode)}`) fail(`item.sceneKey must be "set-${String(item.shareCode)}"`);
    if (scene.shareCode !== item.shareCode) fail("scene.shareCode must match item.shareCode");
    if (scene.doc === undefined) fail('scene has no "doc" (the scenario itself)');
    if (typeof item.sort !== "number") fail("item.sort must be a number (its position in the lobby list)");
    if (item.mapId !== null && typeof item.mapId !== "string") fail("item.mapId must be a map name or null for an empty arena");

    const code = String(item.shareCode), name = String(item.name);
    if (seenCodes.has(code)) fail(`same shareCode as ${seenCodes.get(code)}`);
    if (seenNames.has(name)) fail(`same name as ${seenNames.get(name)}`);
    seenCodes.set(code, file);
    seenNames.set(name, file);
  }
  return { ok: errors.length === 0, errors };
}

export interface GeneratedCheckOptions {
  /**
   * What is already in the lobby (adapter's list_drills). A drill Coach did not make (ai: false)
   * with the same name or code blocks the write; one of ours is simply replaced.
   */
  existing?: Iterable<Pick<DrillRef, "code" | "name" | "ai">>;
}

/** Coach's stricter checks for one drill it is about to write. Never throws. */
export function checkGenerated(s: unknown, opts: GeneratedCheckOptions = {}): CheckResult {
  const errors: string[] = [];
  const parsed = AiDrill.safeParse(s);
  if (!parsed.success) {
    return { ok: false, errors: parsed.error.issues.map((i) => `${i.path.join(".") || "scenario"}: ${i.message}`) };
  }
  const { item, scene } = parsed.data;
  const fail = (m: string) => errors.push(m);

  if (!isOurs(item.name)) fail('name must start with "AI · "');
  if (item.name.length > MAX_DRILL_NAME) fail(`name is longer than ${MAX_DRILL_NAME} characters`);
  if (item.description.length > MAX_DESCRIPTION) fail(`description is longer than ${MAX_DESCRIPTION} characters`);
  if (!DrillType.safeParse(item.type).success) fail(`type must be one of ${DrillType.options.join(", ")}`);
  for (const k of ["name", "description", "sceneKey", "createTime", "updateTime"] as const) {
    if (scene[k] !== item[k]) fail(`scene.${k} must match item.${k}`);
  }
  if (scene.docBytes !== item.docBytes) fail("scene.docBytes must match item.docBytes");

  for (const d of opts.existing ?? []) {
    if (d.ai && isOurs(d.name)) continue;
    if (d.name === item.name) fail(`name clashes with a drill Coach didn't make: "${d.name}"`);
    if (d.code === item.shareCode) fail(`shareCode clashes with a drill Coach didn't make: "${d.name}"`);
  }

  // The doc itself: always the JSON string the game loads.
  if (typeof scene.doc !== "string") {
    fail("scene.doc must be a JSON string");
    return { ok: false, errors };
  }
  let doc: Record<string, unknown>;
  try {
    const d: unknown = JSON.parse(scene.doc);
    if (!isObj(d)) throw new Error("not an object");
    doc = d;
  } catch (err) {
    fail(`scene.doc is not valid JSON (${(err as Error).message})`);
    return { ok: false, errors };
  }
  if (Buffer.byteLength(scene.doc, "utf-8") !== item.docBytes) fail("docBytes must be the UTF-8 length of scene.doc");
  if (scene.sceneHash !== sceneHashFor(scene.doc)) fail("sceneHash must be sha1(doc) first 16 hex characters");
  const before = errors.length;
  if (doc.schemaVersion !== 2) fail("doc.schemaVersion must be 2");
  const meta = isObj(doc.meta) ? doc.meta : null;
  if (!meta) fail("doc.meta is missing");
  else {
    if (meta.id !== item.sceneKey) fail("doc.meta.id must equal item.sceneKey");
    if (meta.name !== item.name) fail("doc.meta.name must equal item.name");
  }
  for (const k of ["environment", "playerSpawn", "rules"]) if (!isObj(doc[k])) fail(`doc.${k} is missing`);
  for (const k of ["blocks", "spawners", "actors"]) if (!Array.isArray(doc[k])) fail(`doc.${k} must be an array`);
  if (errors.length > before) return { ok: false, errors };

  const blocks = doc.blocks as unknown[], spawners = doc.spawners as Record<string, unknown>[], actors = doc.actors as Record<string, unknown>[];
  if (scene.blockCount !== blocks.length) fail("scene.blockCount must equal doc.blocks.length");
  const envMap = (doc.environment as Record<string, unknown>).map;
  if ((typeof envMap === "string" ? envMap : null) !== item.mapId) fail("item.mapId must equal doc.environment.map (or null)");

  const actorIds = new Set(actors.map((a) => a.id));
  if (actorIds.size !== actors.length) fail("doc.actors ids must be unique");
  const spawnerIds = new Set(spawners.map((x) => x.id));
  for (const sp of spawners) {
    if (!actorIds.has(sp.actorTemplateId)) fail(`spawner ${String(sp.id)} uses missing actor ${String(sp.actorTemplateId)}`);
    if (!(typeof sp.maxAlive === "number" && sp.maxAlive >= 1)) fail(`spawner ${String(sp.id)} needs maxAlive >= 1`);
  }
  const dispatchers = Array.isArray(doc.dispatchers) ? (doc.dispatchers as Record<string, unknown>[]) : [];
  for (const d of dispatchers) {
    for (const r of (Array.isArray(d.routes) ? d.routes : []) as Record<string, unknown>[]) {
      if (!actorIds.has(r.templateId)) fail(`dispatcher ${String(d.id)} routes to missing actor ${String(r.templateId)}`);
    }
  }
  if (!spawners.length && !dispatchers.length) fail("doc has nothing that spawns a target");
  const rules = doc.rules as Record<string, unknown>;
  if (!(typeof rules.duration === "number" && rules.duration > 0)) fail("rules.duration must be a positive number");
  const pick = isObj(rules.spawnerPick) ? rules.spawnerPick : null;
  if (pick && Array.isArray(pick.pool)) for (const id of pick.pool) if (!spawnerIds.has(id)) fail(`rules.spawnerPick uses missing spawner ${String(id)}`);

  // Every number in the doc must be finite (JSON.stringify turns NaN/Infinity into null).
  const walk = (x: unknown, path: string): void => {
    if (x === null) fail(`${path} is null`);
    else if (Array.isArray(x)) x.forEach((y, i) => walk(y, `${path}[${i}]`));
    else if (isObj(x)) for (const [k, y] of Object.entries(x)) walk(y, `${path}.${k}`);
  };
  walk({ ...doc, meta: undefined }, "doc");

  return { ok: errors.length === 0, errors };
}

/** Throws with every problem listed. Use right before a write. */
export function assertWritable(s: AiDrill, opts?: GeneratedCheckOptions): AiDrill {
  const r = checkGenerated(s, opts);
  if (!r.ok) throw new Error(`Generated drill "${s.item?.name}" is not valid:\n- ${r.errors.join("\n- ")}`);
  return s;
}
