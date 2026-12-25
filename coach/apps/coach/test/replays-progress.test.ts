/** Progress of every replay in the pipeline (imports and Demos alike), the import queue, and what the page is told. */
import { existsSync, mkdirSync, readdirSync, rmSync, utimesSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { BRIDGE_PROTOCOL, CoachToPage, ImportRequest, PageToCoach, type ReplayProgress } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it, vi } from "vitest";
import { startCoachData, type CoachData } from "../src/api/index.js";
import { plainReason, ProgressTracker } from "../src/api/progress.js";
import { CoachController, type ControllerOptions } from "../src/app/controller.js";
import type { PageChannel } from "../src/app/services.js";
import { playingTime } from "../src/app/analyzer.js";
import { matchList } from "../src/db/match-list.js";
import { analysis, fakeServices, tempPaths } from "./t5-helpers.js";

const quiet = { debug() {}, info() {}, warn() {}, error() {} };
let t: ReturnType<typeof tempPaths> | null = null;
let data: CoachData | null = null;
afterEach(async () => {
  await data?.stop();
  data = null;
  t?.cleanup();
  t = null;
});

async function start(analyze: "ok" | "fail" | "parser" | "slow" = "ok") {
  t = tempPaths();
  const fake = fakeServices({ analyze });
  data = await startCoachData({ services: fake.services, paths: t.paths, log: quiet, analyzeWaitMs: 2000, demosSettleMs: 10 });
  const src = join(t.paths.home, "..", "picked");
  mkdirSync(src, { recursive: true });
  const file = (name: string, body = name) => (writeFileSync(join(src, name), body), join(src, name));
  return { d: data, ops: data.ops, services: fake.services, paths: t.paths, file };
}

describe("ProgressTracker", () => {
  it("counts a batch, starts a new one once everything ended, and keeps quiet retries out", () => {
    const p = new ProgressTracker();
    const add = (sha: string, q = false) => (p.link(p.add({ name: `${sha}.vrf`, quiet: q }), sha, `sha256:${sha}`, 1), sha);
    add("a");
    add("b");
    add("old", true);
    p.status("a", "converting", null, null);
    p.status("old", "failed", "vrfkit export: exit 1", null);
    expect(p.snapshot()).toMatchObject({ total: 2, ready: 0, jobs: [{ name: "a.vrf", stage: "reading" }, { name: "b.vrf", stage: "waiting" }] });
    p.status("a", "done", null, "m-a");
    p.status("b", "waiting_for_parser", "build 13.01", null);
    expect(p.snapshot()).toMatchObject({ total: 2, ready: 1, failed: 1 });
    expect(p.snapshot().jobs.find((j) => j.name === "a.vrf")).toMatchObject({ stage: "done", matchId: "m-a" });
    add("c");
    expect(p.snapshot()).toMatchObject({ total: 1, ready: 0, failed: 0 });
  });

  it("puts log details in plain words", () => {
    expect(plainReason("failed", "your PUUID is not in this match. Players: Jett=1")).toBe("Your account did not play in this match.");
    expect(plainReason("failed", "vrfkit export: timed out after 5 ms")).toMatch(/too long/);
    expect(plainReason("failed", "vrfkit export: exit 1: bad magic")).toMatch(/damaged/);
    expect(plainReason("waiting_for_parser", "unsupported build")).toMatch(/newer VALORANT version/);
    expect(plainReason("done", null)).toBeNull();
  });
});

describe("the pipeline's progress", () => {
  it("lists every imported file at once and reads one at a time through the real stages", async () => {
    const { ops, services, file } = await start();
    let now = 0;
    let most = 0;
    const real = services.analyzeReplay.bind(services);
    services.analyzeReplay = async (f, db) => {
      most = Math.max(most, ++now);
      await db.setFileStatus(f.sha256, "analyzing");
      await real(f, db);
      now--;
    };
    const seen: ReplayProgress[] = [];
    ops.progress.onChange(() => seen.push(ops.progress.snapshot()));
    const counts = ops.importReplays([file("a.vrf"), file("b.vrf"), file("c.vrf"), file("d.txt")]);
    expect(ops.progress.snapshot()).toMatchObject({ total: 4, ready: 0 }); // before the first file was copied
    expect(await counts).toEqual({ added: 3, duplicates: 0, rejected: 1 });
    await ops.idle();
    expect(most).toBe(1);
    expect(new Set(seen.flatMap((s) => s.jobs.map((j) => j.stage)))).toEqual(new Set(["waiting", "reading", "analysing", "done", "failed"]));
    expect(ops.progress.snapshot()).toMatchObject({ total: 4, ready: 3, failed: 1 });
    expect(ops.progress.snapshot().jobs.find((j) => j.stage === "failed")).toMatchObject({ name: "d.txt", reason: "Not a VALORANT replay file." });
  });

  it("covers replays found in the Demos folder", async () => {
    const { ops, paths, d } = await start("parser");
    writeFileSync(join(paths.demos, "x.vrf"), "x");
    await d.watcher.scan();
    await vi.waitFor(() => expect(ops.progress.snapshot()).toMatchObject({ total: 1, failed: 1, jobs: [{ name: "x.vrf", stage: "needs_parser" }] }), 3000);
    const [m] = await matchList(d.db);
    expect(m).toMatchObject({ status: "waiting_for_parser", reason: expect.stringMatching(/newer VALORANT/) });
    expect(ops.progress.snapshot().jobs[0]?.matchId).toBe(m?.matchId); // the page can tell they are the same match
  });

  it("tries a failed replay again when it is imported again, from the new copy if the old one is gone", async () => {
    const { ops, services, paths, d, file } = await start();
    const real = services.analyzeReplay;
    services.analyzeReplay = async () => { throw new Error("vrfkit export: exit 1"); };
    const f = file("a.vrf");
    await ops.importReplays([f]);
    await ops.idle();
    expect(ops.progress.snapshot()).toMatchObject({ total: 1, failed: 1 });
    services.analyzeReplay = real;
    rmSync(join(paths.imports, readdirSync(paths.imports)[0] ?? ""));
    expect(await ops.importReplays([f])).toEqual({ added: 0, duplicates: 1, rejected: 0 });
    await ops.idle();
    expect(ops.progress.snapshot()).toMatchObject({ total: 1, ready: 1, failed: 0 });
    expect((await d.db.listFiles(["done"])).map((x) => existsSync(x.sourcePath))).toEqual([true]);
    // One that is ready is only counted.
    await ops.importReplays([f]);
    expect(ops.progress.snapshot().total).toBe(0);
  });

  it("resumes what a crash left half done, and fails one whose file is gone", async () => {
    const { ops, d, file } = await start();
    const one = await d.db.registerFile({ sha256: "1".repeat(64), sourcePath: file("one.vrf"), fileSize: 1 });
    await d.db.setFileStatus(one.file.sha256, "analyzing");
    await d.db.registerFile({ sha256: "2".repeat(64), sourcePath: "/nowhere/two.vrf", fileSize: 1 });
    await ops.resume();
    await ops.idle();
    expect((await d.db.getFile("1".repeat(64)))?.status).toBe("done");
    expect(await d.db.getFile("2".repeat(64))).toMatchObject({ status: "failed" });
  });

  it("leaves the rest of the line queued on shutdown", async () => {
    const { ops, d, file } = await start("slow");
    await ops.importReplays([file("a.vrf"), file("b.vrf"), file("c.vrf")]);
    await ops.stop();
    expect((await d.db.listFiles(["queued"])).length).toBe(2);
  });
});

describe("controller: progress and queued imports", () => {
  function setup(d: CoachData) {
    let attached = false;
    const posted: CoachToPage[] = [];
    let listener: ((m: PageToCoach) => void) | null = null;
    const channel: PageChannel = {
      attached: () => attached,
      features: () => ({ replaysHome: { ok: true, detail: "ok" } }),
      request: async () => { throw new Error("no page"); },
      post: async (b) => (attached ? (posted.push(CoachToPage.parse({ v: BRIDGE_PROTOCOL, id: `c${posted.length}`, ...b })), 1) : 0),
      onMessage: (cb) => ((listener = cb), () => (listener = null)),
    };
    const onImport = vi.fn();
    const c = new CoachController({ channel, log: quiet, data: d, viewer: { close() {} }, services: {}, refreshMs: 60_000, ui: () => ({ skin: false, motion: "off" }), onImport } as unknown as ControllerOptions);
    c.start();
    const send = async (raw: Record<string, unknown>) => {
      listener?.(PageToCoach.parse({ v: BRIDGE_PROTOCOL, id: `p-${Math.random()}`, ...raw }));
      await c.idle();
    };
    const attach = async () => { attached = true; await send({ type: "features", features: { replaysHome: { ok: true, detail: "ok" } } }); };
    const of = <T extends CoachToPage["type"]>(type: T) => posted.filter((p): p is Extract<CoachToPage, { type: T }> => p.type === type);
    return { c, send, attach, of, onImport };
  }
  const queue = (d: CoachData, name: string, files: string[]) => {
    mkdirSync(d.paths.importQueue, { recursive: true });
    writeFileSync(join(d.paths.importQueue, name), JSON.stringify(ImportRequest.parse({ v: 1, id: name, createdAt: 1, files })));
  };

  it("takes files picked while Coach was down, and tells the page once it is there", async () => {
    const { d, ops, file } = await start();
    queue(d, "r1.json", [file("a.vrf"), file("b.vrf")]);
    writeFileSync(join(d.paths.importQueue, "broken.json"), "{ nope");
    const { c, attach, of, onImport } = setup(d);
    await c.importQueued();
    await ops.idle();
    expect(onImport).toHaveBeenCalled();
    expect(readdirSync(d.paths.importQueue)).toEqual([]);
    expect((await d.db.matchRows()).length).toBe(2);
    expect(of("importStatus")).toEqual([]);
    await attach();
    expect(of("importStatus").map((m) => m.status)).toMatchObject([{ state: "done", added: 2 }]);
    expect(of("replayProgress").at(-1)?.progress).toMatchObject({ total: 2, ready: 2 });
    expect(of("matchList").at(-1)?.matches).toHaveLength(2);
    c.stop();
  });

  it("sends each change, holds it during a round, and refreshes the list once a replay failed", async () => {
    const { d, ops, file } = await start("fail");
    const { c, send, attach, of } = setup(d);
    await attach();
    await send({ type: "pointerLock", locked: true });
    const before = of("replayProgress").length;
    await ops.importReplays([file("a.vrf")]);
    await ops.idle();
    await new Promise((r) => setTimeout(r, 200));
    expect(of("replayProgress")).toHaveLength(before);
    await send({ type: "pointerLock", locked: false });
    expect(of("replayProgress").at(-1)?.progress).toMatchObject({ total: 1, failed: 1, jobs: [{ stage: "failed", reason: expect.any(String) }] });
    expect(of("matchList").at(-1)?.matches).toMatchObject([{ status: "failed", reason: expect.any(String) }]);
    c.stop();
  });

  it("panelState names the newest match even while it is read or after it failed", async () => {
    const { d, ops, services, file } = await start();
    // Held open until the state was seen: a timed analysis can end before a slow machine looks.
    let finish = () => {};
    const seen = new Promise<void>((r) => (finish = r)), analyze = services.analyzeReplay;
    services.analyzeReplay = async (f, db) => {
      await db.setFileStatus(f.sha256, "converting");
      await seen;
      return analyze(f, db);
    };
    await d.db.saveAnalysis(analysis("m-1"));
    const { c } = setup(d);
    expect(await c.panelState()).toMatchObject({ lastReplay: { matchId: "m-1", status: "done" }, progress: null });
    // The first in line is also the newest by file time; equal or later times would name the one still queued.
    const files = [file("new.vrf"), file("new2.vrf")];
    files.forEach((f, i) => utimesSync(f, new Date(Date.now() - i * 60_000), new Date(Date.now() - i * 60_000)));
    await ops.importReplays(files);
    await vi.waitFor(async () => expect(await c.panelState()).toMatchObject({ lastReplay: { status: "converting" }, progress: { ready: 0, total: 2 }, clips: [] }), 4000);
    finish();
    await ops.idle();
    expect((await c.panelState()).lastReplay?.status).toBe("done");
    c.stop();
  });
});

it("a match lasts from the first round's start to the last one's end", () => {
  expect(playingTime([{ round: 1, start_ms: 5_000, end_ms: 90_000 }, { round: 2, start_ms: 100_000, end_ms: 205_000 }])).toBe(200_000);
  expect(playingTime([{ round: 1, start_ms: 5_000, end_ms: null }])).toBeNull();
  expect(playingTime([])).toBeNull();
});
