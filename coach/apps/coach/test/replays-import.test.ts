/** Replays home Import: Coach's own picker → copies in <home>/imports → analysis; importStatus to the page. */
import { createHash } from "node:crypto";
import { existsSync, mkdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { BRIDGE_PROTOCOL, CoachToPage, PageToCoach, type FeatureMatrix, type ImportStatus } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it, vi } from "vitest";
import { startCoachData, type CoachData } from "../src/api/index.js";
import { IMPORT_MAX_FILES, vrfFilesIn } from "../src/api/ops.js";
import { CoachController, type ControllerOptions } from "../src/app/controller.js";
import type { PageChannel } from "../src/app/services.js";
import { fakeServices, tempPaths } from "./t5-helpers.js";

const nullLogger = { debug() {}, info() {}, warn() {}, error() {} };

let t: ReturnType<typeof tempPaths> | null = null;
let data: CoachData | null = null;
afterEach(async () => {
  await data?.ops.idle();
  await data?.stop();
  data = null;
  t?.cleanup();
  t = null;
});

async function start() {
  t = tempPaths();
  data = await startCoachData({ services: fakeServices().services, paths: t.paths, log: nullLogger, analyzeWaitMs: 2000, demosSettleMs: 20 });
  // Outside VALORANT's Demos folder, like a replay a friend sent.
  const src = join(t.paths.home, "..", "picked");
  mkdirSync(join(src, "older"), { recursive: true });
  const file = (rel: string, body: string) => (writeFileSync(join(src, rel), body), join(src, rel));
  return { d: data, paths: t.paths, src, file };
}

describe("ops.importReplays", () => {
  it("copies new .vrf files into imports, analyses them, and counts duplicates and rejects", async () => {
    const { d, paths, file } = await start();
    const a = file("a.vrf", "replay a");
    const b = file("b.VRF", "replay b");
    const again = file("a-copy.vrf", "replay a"); // same content as a
    const notVrf = file("notes.txt", "x");
    const empty = file("empty.vrf", "");
    const r = await d.ops.importReplays([a, b, again, notVrf, empty, join(paths.home, "missing.vrf")]);
    expect(r).toEqual({ added: 2, duplicates: 1, rejected: 3 });
    await d.ops.idle();
    for (const body of ["replay a", "replay b"]) {
      const f = await d.db.getFile(createHash("sha256").update(body).digest("hex"));
      expect(f?.sourcePath.startsWith(paths.imports)).toBe(true);
      expect(f && existsSync(f.sourcePath)).toBe(true);
    }
    expect(await d.db.matchRows()).toHaveLength(2);
    // Importing the same files again adds nothing.
    expect(await d.ops.importReplays([a, b])).toEqual({ added: 0, duplicates: 2, rejected: 0 });
  });

  it("finds .vrf files in a folder and one level below, capped", async () => {
    const { src, file } = await start();
    file("x.vrf", "1");
    file("older/y.vrf", "2");
    file("older/z.txt", "3");
    expect((await vrfFilesIn([src])).map((p) => p.slice(src.length + 1).replace(/\\/g, "/"))).toEqual(["older/y.vrf", "x.vrf"]);
    expect(await vrfFilesIn([join(src, "nope")])).toEqual([]);
    expect(IMPORT_MAX_FILES).toBeGreaterThanOrEqual(100);
  });
});

describe("controller: importReplays", () => {
  function setup(d: CoachData, pick: ControllerOptions["pickReplays"], features: FeatureMatrix = { replaysHome: { ok: true, detail: "ok" } }) {
    const posted: CoachToPage[] = [];
    let listener: ((m: PageToCoach) => void) | null = null;
    const channel: PageChannel = {
      attached: () => true,
      features: () => features,
      request: async () => { throw new Error("no page"); },
      post: async (b) => (posted.push(CoachToPage.parse({ v: BRIDGE_PROTOCOL, id: `c${posted.length}`, ...b })), 1),
      onMessage: (cb) => ((listener = cb), () => (listener = null)),
    };
    const c = new CoachController({
      channel, log: nullLogger, data: d, viewer: { watchMatch: async () => {}, close() {} }, services: {}, refreshMs: 60_000,
      ui: () => ({ skin: false, motion: "off" }), ...(pick ? { pickReplays: pick } : {}),
    } as unknown as ControllerOptions);
    c.start();
    const send = async (raw: Record<string, unknown>) => {
      listener?.(PageToCoach.parse({ v: BRIDGE_PROTOCOL, id: `p-${Math.random()}`, ...raw }));
      await c.idle();
      await c.importIdle();
    };
    const statuses = () => posted.flatMap((p) => (p.type === "importStatus" ? [p.status] : [])) as ImportStatus[];
    const lists = () => posted.filter((p) => p.type === "matchList");
    return { c, send, statuses, lists };
  }

  it("picks, imports, reports, and sends a fresh match list", async () => {
    const { d, file } = await start();
    const a = file("a.vrf", "replay a");
    const pick = vi.fn(async () => [a, file("b.vrf", "replay b")]);
    const { c, send, statuses, lists } = setup(d, pick);
    await send({ type: "importReplays", pick: "files" });
    expect(pick).toHaveBeenCalledWith("files");
    expect(statuses().map((s) => s.state)).toEqual(["picking", "importing", "done"]);
    expect(statuses().at(-1)).toMatchObject({ added: 2, duplicates: 0, rejected: 0, error: null });
    const list = lists().at(-1);
    expect(list?.type === "matchList" && list.matches.length).toBe(2);
    c.stop();
  });

  it("imports a folder's replays", async () => {
    const { d, src, file } = await start();
    file("x.vrf", "1");
    file("older/y.vrf", "2");
    const { c, send, statuses } = setup(d, async () => [src]);
    await send({ type: "importReplays", pick: "folder" });
    expect(statuses().at(-1)).toMatchObject({ state: "done", added: 2 });
    c.stop();
  });

  it("reports a canceled picker, a missing picker and a picker that throws, without throwing", async () => {
    const { d } = await start();
    const canceled = setup(d, async () => null);
    await canceled.send({ type: "importReplays", pick: "files" });
    expect(canceled.statuses().map((s) => s.state)).toEqual(["picking", "canceled"]);
    canceled.c.stop();

    const none = setup(d, undefined);
    await none.send({ type: "importReplays", pick: "files" });
    expect(none.statuses()).toEqual([{ state: "failed", added: 0, duplicates: 0, rejected: 0, error: expect.any(String) }]);
    none.c.stop();

    const broken = setup(d, async () => { throw new Error("dialog gone"); });
    await broken.send({ type: "importReplays", pick: "folder" });
    expect(broken.statuses().at(-1)?.state).toBe("failed");
    broken.c.stop();
  });

  it("runs one import at a time and keeps handling other page messages while the picker is open", async () => {
    const { d, file } = await start();
    let release: (v: string[]) => void = () => {};
    const pick = vi.fn(() => new Promise<string[]>((r) => (release = r)));
    const { c, statuses, lists } = setup(d, pick);
    // Two clicks while the picker is open: one picker.
    const send = (raw: Record<string, unknown>) => c.handle(PageToCoach.parse({ v: BRIDGE_PROTOCOL, id: `p-${Math.random()}`, ...raw }));
    await send({ type: "importReplays", pick: "files" });
    await send({ type: "importReplays", pick: "files" });
    expect(pick).toHaveBeenCalledTimes(1);
    await send({ type: "replaysOpened" }); // not stuck behind the dialog
    expect(lists()).toHaveLength(1);
    release([file("a.vrf", "a")]);
    await c.importIdle();
    expect(statuses().at(-1)).toMatchObject({ state: "done", added: 1 });
    c.stop();
  });
});
