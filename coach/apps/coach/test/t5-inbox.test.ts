import { existsSync, mkdirSync, readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import type { InboxItem } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { startCoachData, type CoachData } from "../src/api/index.js";
import { Inbox, START_PLAYLIST_TTL_MS } from "../src/api/inbox.js";
import { nullLogger } from "../src/api/log.js";
import { CoachDb } from "../src/db/database.js";
import { MATCH, analysis, fakeServices, tempPaths } from "./t5-helpers.js";

let t: ReturnType<typeof tempPaths>;
let coach: CoachData | null = null;
afterEach(async () => {
  await coach?.stop();
  coach = null;
  t.cleanup();
});

function queue(item: Omit<InboxItem, "source">) {
  mkdirSync(t.paths.inbox, { recursive: true });
  writeFileSync(join(t.paths.inbox, `${item.id}.json`), JSON.stringify({ source: "mcp", ...item }));
}

describe("inbox", () => {
  it("applies queued writes on start, in createdAt order, before the API opens", async () => {
    t = tempPaths();
    // Coach was down: an analysed match exists, MCP queued writes into inbox/.
    const db = await CoachDb.open(t.paths.db);
    await db.saveAnalysis(analysis());
    db.close();
    const now = Date.now();
    queue({ id: "b", createdAt: now - 1000, tool: "mark_clip_reviewed", input: { id: `${MATCH}-c1`, note: "second" } });
    queue({ id: "a", createdAt: now - 2000, tool: "mark_clip_reviewed", input: { id: `${MATCH}-c1`, note: "first" } });
    queue({ id: "c", createdAt: now - 500, tool: "create_playlist", input: { name: "Aim", steps: [{ code: "abcd1234", rounds: 2 }] } });
    queue({ id: "d", createdAt: now - 400, tool: "start_playlist", input: { id: "pl-1" } });
    queue({ id: "old", createdAt: now - START_PLAYLIST_TTL_MS - 1, tool: "start_playlist", input: { id: "pl-1" } });
    queue({ id: "read", createdAt: now, tool: "list_clips", input: {} });
    queue({ id: "bad", createdAt: now, tool: "create_drill", input: { template: "nope" } });
    writeFileSync(join(t.paths.inbox, "junk.json"), "{");

    const fake = fakeServices();
    coach = await startCoachData({ services: fake.services, paths: t.paths, log: nullLogger });

    expect((await coach.db.getClip(`${MATCH}-c1`))?.note).toBe("second");
    expect(fake.written.map((w) => ("name" in w ? w.name : ""))).toEqual(["AI · Aim"]);
    expect(fake.started).toEqual(["pl-1"]);
    expect(readdirSync(t.paths.inbox).filter((f) => f.endsWith(".json"))).toEqual([]);
    expect(readdirSync(t.paths.inboxFailed).sort()).toEqual(
      ["bad.json", "bad.json.error.txt", "junk.json", "junk.json.error.txt", "old.json", "old.json.error.txt", "read.json", "read.json.error.txt"],
    );
    expect(await coach.db.getInboxResult("a")).toMatchObject({ ok: true, error: null });
    expect(await coach.db.getInboxResult("old")).toMatchObject({ ok: false, error: "expired" });
  });

  it("keeps writes pending while openVaim is detached and applies them once attached", async () => {
    t = tempPaths();
    queue({ id: "p", createdAt: Date.now(), tool: "create_drill", input: { template: "micro_flick" } });
    const fake = fakeServices({ attached: false });
    coach = await startCoachData({ services: fake.services, paths: t.paths, log: nullLogger });
    expect(coach.inbox.pendingCount()).toBe(1);
    expect(existsSync(join(t.paths.inbox, "p.json"))).toBe(true);
    fake.setAttached(true);
    expect((await coach.inbox.process()).applied).toEqual(["p"]);
    expect(coach.inbox.pendingCount()).toBe(0);
  });

  it("never applies the same item twice", async () => {
    t = tempPaths();
    const fake = fakeServices();
    coach = await startCoachData({ services: fake.services, paths: t.paths, log: nullLogger });
    const item = { id: "x", createdAt: Date.now(), tool: "create_playlist" as const, input: { name: "Once", steps: [{ code: "abcd1234", rounds: 1 }] } };
    queue(item);
    await coach.inbox.process();
    queue(item); // MCP retried the same write
    const second = await new Inbox(coach.ops, t.paths, nullLogger).process();
    expect(second.applied).toEqual([]);
    expect(fake.written).toHaveLength(1);
  });
});
