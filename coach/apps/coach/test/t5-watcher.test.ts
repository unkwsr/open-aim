import { appendFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { afterEach, describe, expect, it } from "vitest";
import { startCoachData, type CoachData } from "../src/api/index.js";
import { nullLogger } from "../src/api/log.js";
import { DemosWatcher } from "../src/db/demos-watcher.js";
import { fakeServices, tempPaths } from "./t5-helpers.js";

let t: ReturnType<typeof tempPaths>;
let coach: CoachData | null = null;
const live = (): CoachData => {
  if (!coach) throw new Error("coach not started");
  return coach;
};
afterEach(async () => {
  await coach?.stop();
  coach = null;
  t.cleanup();
});

const until = async (fn: () => Promise<boolean> | boolean, ms = 3000) => {
  const end = Date.now() + ms;
  while (!(await fn())) {
    if (Date.now() > end) throw new Error("timed out");
    await new Promise((r) => setTimeout(r, 20));
  }
};

describe("Demos watcher", () => {
  it("converts replays already in the folder at start and new ones as they land", async () => {
    t = tempPaths();
    writeFileSync(join(t.paths.demos, "old.vrf"), "old match");
    writeFileSync(join(t.paths.demos, "notes.txt"), "ignored");
    coach = await startCoachData({ services: fakeServices().services, paths: t.paths, log: nullLogger, demosSettleMs: 30 });
    await until(async () => (await live().db.listReplays()).length === 1);
    writeFileSync(join(t.paths.demos, "new.vrf"), "new match");
    await until(async () => (await live().db.listReplays()).length === 2);
    await coach.ops.idle();
    expect((await coach.db.listReplays()).every((r) => r.status === "done")).toBe(true);
  });

  it("waits until a file stops growing, and hands each file off once", async () => {
    t = tempPaths();
    const seen: string[] = [];
    const w = new DemosWatcher({ dir: t.paths.demos, log: nullLogger, settleMs: 80, rescanMs: 50, onReplay: async (p) => void seen.push(p) });
    const file = join(t.paths.demos, "growing.vrf");
    writeFileSync(file, "a");
    await w.start();
    for (let i = 0; i < 3; i++) {
      await new Promise((r) => setTimeout(r, 40));
      appendFileSync(file, "more");
    }
    expect(seen).toEqual([]);
    await until(() => seen.length === 1);
    await new Promise((r) => setTimeout(r, 200)); // several rescans later
    expect(seen).toEqual([file]);
    await w.stop();
  });

  it("starts fine when the Demos folder does not exist yet", async () => {
    t = tempPaths();
    const w = new DemosWatcher({ dir: join(t.paths.demos, "nope"), log: nullLogger, onReplay: async () => undefined });
    await w.start();
    await w.stop();
  });
});
