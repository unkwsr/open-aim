import { mkdirSync, readdirSync, writeFileSync } from "node:fs";
import { join } from "node:path";
import { afterEach, describe, expect, it } from "vitest";
import { startCoachData, type CoachData, type Trainer } from "../src/api/index.js";
import { START_PLAYLIST_TTL_MS } from "../src/api/inbox.js";
import { nullLogger } from "../src/api/log.js";
import { NotFoundError } from "../src/api/ops.js";
import { UnavailableError } from "../src/api/services.js";
import { CoachDb } from "../src/db/database.js";
import { MATCH, analysis, fakeServices, tempPaths } from "./t5-helpers.js";

let t: ReturnType<typeof tempPaths>;
let coach: CoachData | null = null;
afterEach(async () => {
  await coach?.stop();
  coach = null;
  t.cleanup();
});

function fakeTrainer() {
  const asked: unknown[] = [];
  const trainer: Trainer = {
    fight: async (id, matchId) => (asked.push(["fight", id, matchId ?? null]), { playlist: "pl-fight", drills: ["c1"], started: true }),
    deaths: async (matchId) => {
      asked.push(["deaths", matchId]);
      if (matchId === "empty") throw new NotFoundError("no deaths to replay in this match");
      return { playlist: "pl-deaths", drills: ["d1", "d2"], started: false };
    },
  };
  return { trainer, asked };
}

async function start(attached = true) {
  t = tempPaths();
  const db = await CoachDb.open(t.paths.db);
  await db.saveAnalysis(analysis());
  db.close();
  const fake = fakeServices({ attached });
  coach = await startCoachData({ services: fake.services, paths: t.paths, log: nullLogger });
  return { fake, coach };
}

describe("train_fight / train_deaths", () => {
  it("train_fight replays a clip's fight, or a match's engagement, and returns the playlist and codes", async () => {
    const { coach } = await start();
    const { trainer, asked } = fakeTrainer();
    coach.ops.setTrainer(trainer);
    expect(await coach.ops.call("train_fight", { clipId: `${MATCH}-c1` })).toEqual({
      status: "applied", id: "pl-fight", inboxId: null, drills: ["c1"], started: true,
    });
    await coach.ops.call("train_fight", { matchId: MATCH, engagementId: "e9" });
    expect(asked).toEqual([["fight", `${MATCH}-c1`, null], ["fight", "e9", MATCH]]);
    await expect(coach.ops.call("train_fight", { clipId: "nope" })).rejects.toBeInstanceOf(NotFoundError);
    await expect(coach.ops.call("train_fight", { matchId: MATCH })).rejects.toThrow(/clipId, or matchId and engagementId/);
  });

  it("train_deaths returns every death's drill code in order, and not_found when there are none", async () => {
    const { coach } = await start();
    coach.ops.setTrainer(fakeTrainer().trainer);
    expect(await coach.ops.call("train_deaths", { matchId: MATCH })).toEqual({
      status: "applied", id: "pl-deaths", inboxId: null, drills: ["d1", "d2"], started: false,
    });
    await expect(coach.ops.call("train_deaths", { matchId: "empty" })).rejects.toBeInstanceOf(NotFoundError);
  });

  it("is unavailable (so MCP queues it) without a trainer or while openVaim is detached", async () => {
    const { coach, fake } = await start(false);
    await expect(coach.ops.call("train_deaths", { matchId: MATCH })).rejects.toBeInstanceOf(UnavailableError);
    const { trainer, asked } = fakeTrainer();
    coach.ops.setTrainer(trainer);
    await expect(coach.ops.call("train_deaths", { matchId: MATCH })).rejects.toBeInstanceOf(UnavailableError);
    expect(asked).toEqual([]);
    fake.setAttached(true);
    await expect(coach.ops.call("train_deaths", { matchId: MATCH })).resolves.toMatchObject({ id: "pl-deaths" });
  });

  it("the inbox applies a queued train once attached, and drops one asked for too long ago", async () => {
    const { coach, fake } = await start(false);
    const { trainer, asked } = fakeTrainer();
    coach.ops.setTrainer(trainer);
    mkdirSync(t.paths.inbox, { recursive: true });
    const now = Date.now();
    const queue = (id: string, createdAt: number) =>
      writeFileSync(join(t.paths.inbox, `${id}.json`), JSON.stringify({ id, createdAt, source: "mcp", tool: "train_deaths", input: { matchId: MATCH } }));
    queue("fresh", now);
    queue("old", now - START_PLAYLIST_TTL_MS - 1);
    fake.setAttached(true);
    const pass = await coach.inbox.process();
    expect(pass.applied).toEqual(["fresh"]);
    expect(asked).toEqual([["deaths", MATCH]]);
    expect(await coach.db.getInboxResult("old")).toMatchObject({ ok: false, error: "expired" });
    expect(readdirSync(t.paths.inbox).filter((f) => f.endsWith(".json"))).toEqual([]);
  });
});
