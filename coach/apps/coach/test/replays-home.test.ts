/** Replays home: the match list (DB → MatchSummary), when Coach posts it, and "watch a whole match". */
import { BRIDGE_PROTOCOL, MatchSummary, PageToCoach, type Clip, type CoachToPage, type FeatureMatrix } from "@vaim-coach/contracts";
import { PovMatch } from "@vaim-coach/viewer";
import { afterEach, beforeEach, describe, expect, it, vi } from "vitest";
import { CoachController, type ControllerOptions } from "../src/app/controller.js";
import type { PageChannel } from "../src/app/services.js";
import { ProgressTracker } from "../src/api/progress.js";
import { CoachDb } from "../src/db/database.js";
import { buildMatchList, matchList, scoreOf } from "../src/db/match-list.js";
import { ViewerError, ViewerService, type ViewerDb, type ViewerServiceOptions, type ViewerWindow } from "../src/viewer/index.js";
import { analysis, tempPaths } from "./t5-helpers.js";
import { CLIPS, fixtureData } from "./t6-fixture.js";

// No openVaim install here: the 3D player gets no files, the rest of it is real.
vi.mock("@vaim-coach/adapter-openvaim/clip-assets", () => ({ clipAssets: () => ({ files: {}, rig: null }) }));

const AGENT_UUID = "a3bfb853-43b2-7238-a4f1-ad90e9e46bcc";

describe("match list from the database", () => {
  let t: ReturnType<typeof tempPaths>;
  let db: CoachDb;
  beforeEach(async () => {
    t = tempPaths();
    db = await CoachDb.open(t.paths.db);
  });
  afterEach(() => {
    db.close();
    t.cleanup();
  });

  async function seed() {
    await db.saveAnalysis(analysis("m-old", null, 1_000_000));
    const fresh = analysis("m-new", null, 3_000_000);
    fresh.replay.map = "/Game/Maps/Triad/Triad";
    fresh.replay.score = "5-13";
    fresh.replay.rounds = 18;
    fresh.players = [
      { matchId: "m-new", characterNetGuid: "me", subject: "me", riotId: null, agent: AGENT_UUID, team: "Red", isMe: true },
      { matchId: "m-new", characterNetGuid: "x", subject: "x", riotId: null, agent: "Sage", team: "Blue", isMe: false },
    ];
    await db.saveAnalysis(fresh);
    await db.markReviewed("m-new-c1", "");
    // A file the parser can't read yet, one that failed after vrfkit named it, and one that is mid-pipeline.
    const wait = await db.registerFile({ sha256: "b".repeat(64), sourcePath: "C:/w.vrf", fileSize: 1 });
    await db.setFileStatus(wait.file.sha256, "waiting_for_parser", "build 11.09");
    const bad = await db.registerFile({ sha256: "c".repeat(64), sourcePath: "C:/f.vrf", fileSize: 1 });
    await db.setFileStatus(bad.file.sha256, "failed", "identity", "m-failed");
    await db.registerFile({ sha256: "d".repeat(64), sourcePath: "C:/q.vrf", fileSize: 1 });
  }

  it("lists analysed matches and files still in the pipeline, newest first, with counts and my agent", async () => {
    await seed();
    const rows = await db.matchRows();
    expect(rows.filter((r) => r.status === "done").map((r) => r.matchId)).toEqual(["m-new", "m-old"]);
    const list = await matchList(db, {
      map: async (raw) => (raw.toLowerCase().includes("triad") ? { displayName: "Haven", image: "https://media.example/haven.png" } : null),
      agents: async () => ({ [AGENT_UUID]: "Jett" }),
    });
    for (const m of list) expect(MatchSummary.parse(m)).toEqual(m);
    const byId = new Map(list.map((m) => [m.matchId, m]));
    expect(byId.get("m-new")).toMatchObject({
      map: "Haven", mapImage: "https://media.example/haven.png", agent: "Jett", score: "5-13", result: "loss",
      rounds: 18, mistakes: 3, unreviewed: 2, status: "ready", playedAt: 3_000_000, mode: "Competitive",
    });
    // Three lost duels, first bullets to the body; the first clip is reviewed; worst first.
    expect(byId.get("m-new")).toMatchObject({ duels: { won: 0, lost: 3, traded: 0 }, firstBullets: { shot: 3, head: 0 } });
    expect(byId.get("m-new")?.clips?.map((c) => [c.round, c.metric, c.reviewed])).toEqual([[4, "xhair_yaw_err", true], [5, "overshoot", false], [6, "t_first_shot", false]]);
    expect(byId.get("m-new")?.clips?.[0]?.line).toContain("crosshair 12° left");
    expect(byId.get("m-failed")).toMatchObject({ duels: null, firstBullets: null, clips: [] });
    // Unknown to the lookup (offline): raw name, no image; the stored "13-9" over 22 rounds is a win.
    expect(byId.get("m-old")).toMatchObject({ map: "Ascent", mapImage: null, agent: "Reyna", score: "13-9", result: "win", mistakes: 3, unreviewed: 3 });
    expect(byId.get("m-failed")).toMatchObject({ status: "failed", map: null, agent: null, mistakes: 0, score: null, result: null });
    expect(byId.get(`sha256:${"b".repeat(16)}`)?.status).toBe("waiting_for_parser");
    expect(byId.get(`sha256:${"d".repeat(16)}`)?.status).toBe("analyzing");
    expect(list).toHaveLength(5);
    // Pipeline files have no played time; they sort by when Coach first saw them.
    expect(list[0]?.matchId.startsWith("sha256:")).toBe(true);
  });

  it("degrades without lookups: map name from the drills table, agent as stored", async () => {
    await seed();
    const warn = vi.fn();
    const list = await matchList(db, { map: async () => { throw new Error("offline"); }, agents: async () => { throw new Error("offline"); }, warn });
    expect(list.find((m) => m.matchId === "m-new")).toMatchObject({ map: "Haven", mapImage: null, agent: AGENT_UUID });
    expect(warn).toHaveBeenCalled();
  });

  it("drops a row that breaks the contract instead of the whole list", async () => {
    const warn = vi.fn();
    const row = { matchId: "ok", map: null, mode: null, playedAt: null, addedAt: 1, score: null, rounds: null, status: "done" as const, agent: null, team: null, clips: 0, unreviewed: 0, duels: null, firstBullets: null, topClips: [], statusDetail: null, durationMs: null };
    const list = await buildMatchList([row, { ...row, matchId: "x".repeat(300) }], { warn });
    expect(list.map((m) => m.matchId)).toEqual(["ok"]);
    expect(warn).toHaveBeenCalledWith("match list: row dropped", expect.anything());
  });

  it("reads the score as my team first and refuses anything it cannot trust", () => {
    expect(scoreOf("13-7", 20)).toEqual({ score: "13-7", result: "win" });
    expect(scoreOf("12:14", null)).toEqual({ score: "12-14", result: "loss" });
    expect(scoreOf("12-12", 24)).toEqual({ score: "12-12", result: "draw" });
    for (const [s, r] of [[null, 20], ["13-7", 15], ["win", 20], ["13-7-1", 20]] as const) expect(scoreOf(s, r)).toEqual({ score: null, result: null });
  });
});

describe("controller: Replays home", () => {
  let t: ReturnType<typeof tempPaths>;
  let db: CoachDb;
  beforeEach(async () => {
    t = tempPaths();
    db = await CoachDb.open(t.paths.db);
    await db.saveAnalysis(analysis("m-1"));
  });
  afterEach(() => {
    db.close();
    t.cleanup();
  });

  function setup(features: FeatureMatrix = { replaysHome: { ok: true, detail: "ok" } }, watchMatch = vi.fn(async (_id: string, _over?: unknown) => {})) {
    const posted: Extract<CoachToPage, { type: string }>[] = [];
    let listener: ((m: PageToCoach) => void) | null = null;
    const channel: PageChannel = {
      attached: () => true,
      features: () => features,
      request: async () => { throw new Error("no page"); },
      post: async (b) => (posted.push(b as never), 1),
      onMessage: (cb) => ((listener = cb), () => (listener = null)),
    };
    const warns: string[] = [];
    const log = { info() {}, warn: (m: string) => void warns.push(m), error: (m: string) => void warns.push(m) };
    const data = { db, paths: t.paths, inbox: { process: async () => {} }, ops: { progress: new ProgressTracker(), onSettled: () => () => {} } };
    const c = new CoachController({
      channel, log, data, viewer: { watchMatch, close() {} }, services: {}, refreshMs: 60_000, ui: () => ({ skin: false, motion: "off" }),
    } as unknown as ControllerOptions);
    c.start();
    const send = async (raw: Record<string, unknown>) => {
      const m = PageToCoach.safeParse({ v: BRIDGE_PROTOCOL, id: `p-${Math.random()}`, ...raw });
      if (m.success) listener?.(m.data); // the bridge drops what doesn't parse
      await c.idle();
      return m.success;
    };
    const lists = () => posted.filter((p) => p.type === "matchList") as Extract<CoachToPage, { type: "matchList" }>[];
    return { c, send, lists, warns, watchMatch };
  }

  it("posts matchList on attach, on replaysOpened and after an analysis", async () => {
    const { c, send, lists } = setup();
    await send({ type: "features", features: { replaysHome: { ok: true, detail: "ok" } } });
    expect(lists()).toHaveLength(1);
    expect(lists()[0]?.matches.map((m) => m.matchId)).toEqual(["m-1"]);
    await send({ type: "replaysOpened" });
    expect(lists()).toHaveLength(2);
    await db.saveAnalysis(analysis("m-2", null, 1_766_000_000_001));
    await c.refreshAll();
    expect(lists().at(-1)?.matches.map((m) => m.matchId)).toEqual(["m-2", "m-1"]);
    c.stop();
  });

  it("holds the list while a round runs and sends it on unlock; skips a page without a Replays home", async () => {
    const { c, send, lists } = setup();
    await send({ type: "pointerLock", locked: true });
    await send({ type: "replaysOpened" });
    expect(lists()).toHaveLength(0);
    await send({ type: "pointerLock", locked: false });
    expect(lists()).toHaveLength(1);
    c.stop();
    const off = setup({ replaysHome: { ok: false, detail: "probe failed" } });
    await off.send({ type: "replaysOpened" });
    expect(off.lists()).toHaveLength(0);
    off.c.stop();
  });

  it("opens a match, logs a failure without throwing, and ignores bad input", async () => {
    const watchMatch = vi.fn(async (id: string, _over?: unknown) => {
      if (id === "gone") throw new ViewerError("not_found", "match gone not found");
    });
    const { c, send, warns } = setup(undefined, watchMatch);
    const over = { x: 0, y: 0, width: 1920, height: 1080 };
    expect(await send({ type: "watchMatch", matchId: "m-1", over })).toBe(true);
    expect(watchMatch).toHaveBeenLastCalledWith("m-1", over, undefined);
    expect(await send({ type: "watchMatch", matchId: "m-1", over, mode: "fatal" })).toBe(true);
    expect(watchMatch).toHaveBeenLastCalledWith("m-1", over, "fatal");
    expect(await send({ type: "watchMatch", matchId: "m-1", mode: "everything" })).toBe(false);
    expect(await send({ type: "watchMatch", matchId: "gone" })).toBe(true);
    expect(warns).toContain("watch match failed");
    expect(await send({ type: "watchMatch", matchId: "" })).toBe(false);
    expect(await send({ type: "watchMatch", matchId: "m-1", over: { x: 0, y: 0, width: -1, height: 5 } })).toBe(false);
    expect(watchMatch).toHaveBeenCalledTimes(3);
    c.stop();
  });
});

describe("viewer: watch a whole match", () => {
  const ranked = (): Clip[] => {
    // Rank order differs from match order: the player starts at the earliest mistake, not the worst.
    const [a, b, c] = CLIPS.map((x) => ({ ...x }));
    return [{ ...(c as Clip), rank: 1 }, { ...(b as Clip), rank: 2 }, { ...(a as Clip), rank: 3 }];
  };

  function setup(clips: Clip[], opts: { pov?: boolean; replay?: "done" | "analyzing" | null; onTrain?: ViewerServiceOptions["onTrain"] } = {}) {
    const status = opts.replay;
    const urls: string[] = [];
    const shown: unknown[] = [];
    const db: ViewerDb = {
      getClip: async (id) => clips.find((c) => c.id === id) ?? null,
      listClips: async (q) => clips.filter((c) => !q.matchId || c.matchId === q.matchId),
      markReviewed: async () => null,
      ...(status === undefined ? {} : {
        getReplay: async (matchId: string) => (!status ? null : {
          matchId, sourcePath: "x", sourceSha256: null, status, statusDetail: null, gameBuild: null, map: "Ascent",
          mode: null, playedAt: null, addedAt: 1, analyzedAt: null, score: null, rounds: 2,
        }),
      }),
    };
    const window: ViewerWindow = {
      show: async (p) => void shown.push(p),
      ...(opts.pov === false ? {} : { showPov: async (url: string) => (urls.push(url), () => {}) }),
    };
    const service = new ViewerService({
      db, window, source: { mapOf: async () => "Ascent", loadMatch: async () => fixtureData() },
      pov: { game: async () => "C:/openVaim/openVaim.exe", pageJs: async () => "" },
      ...(opts.onTrain ? { onTrain: opts.onTrain } : {}),
    });
    const match = async () => {
      const url = urls.at(-1);
      if (!url) throw new Error("player not opened");
      return PovMatch.parse(await (await fetch(`${url}match.json`)).json());
    };
    return { service, urls, shown, match };
  }

  it("starts at the first mistake in match order", async () => {
    const { service, match } = setup(ranked(), { replay: "done" });
    try {
      await service.watchMatch("match-fixture");
      const m = await match();
      expect(m.startId).toBe("clip-1");
      expect(m.marks.filter((x) => x.top)).toHaveLength(3);
    } finally {
      service.close();
    }
  });

  it("opens in the picked mode: the mistakes to step through, from the first, and 'whole match' from round 1", async () => {
    const trained: unknown[] = [];
    const { service, match, urls } = setup(ranked(), { replay: "done", onTrain: async (...a) => void trained.push(a) });
    try {
      await service.watchMatch("match-fixture", undefined, "fatal");
      const fatal = await match();
      expect(fatal).toMatchObject({ mode: "fatal", startId: "" });
      expect(fatal.marks.filter((x) => x.top)).toHaveLength(3);
      expect((await fetch(`${urls.at(-1)}set`, { method: "POST" })).status).toBe(204);
      expect(trained).toEqual([[null, "match-fixture", "fatal"]]);
      await service.watchMatch("match-fixture", undefined, "mistakes");
      const all = await match();
      expect(all.mode).toBe("mistakes");
      expect(all.marks.filter((x) => x.top).length).toBeGreaterThanOrEqual(3);
      await service.watchMatch("match-fixture", undefined, "video");
      expect(await match()).toMatchObject({ mode: "video", startId: "" });
      expect((await service.mistakes("match-fixture", "fatal")).map((d) => d.item.name)).toEqual(["AI · Mistake 01", "AI · Mistake 02", "AI · Mistake 03"]);
    } finally {
      service.close();
    }
  });

  it("plays a match with no clips from round 1, its deaths still marked", async () => {
    const { service, match } = setup([]);
    try {
      await service.watchMatch("match-fixture");
      const m = await match();
      expect(m.startId).toBe("");
      expect(m.marks.filter((x) => x.top).every((x) => x.died && !x.clip)).toBe(true);
      expect(m.marks.length).toBeGreaterThan(0); // the other fights stay on the timeline
      expect(m.rounds[0]?.round).toBe(0);
    } finally {
      service.close();
    }
  });

  it("refuses unknown and unfinished matches before opening anything", async () => {
    const gone = setup([], { replay: null });
    await expect(gone.service.watchMatch("nope")).rejects.toMatchObject({ code: "not_found" });
    const busy = setup([], { replay: "analyzing" });
    await expect(busy.service.watchMatch("match-fixture")).rejects.toMatchObject({ code: "no_data" });
    expect([...gone.urls, ...busy.urls]).toHaveLength(0);
  });

  it("without the 3D player: the minimap viewer at the first mistake, or a clear error when there is none", async () => {
    const withClips = setup(ranked(), { pov: false });
    await withClips.service.watchMatch("match-fixture");
    expect(withClips.shown).toHaveLength(1);
    expect((withClips.shown[0] as { startClipId: string }).startClipId).toBe("clip-1");
    const none = setup([], { pov: false });
    await expect(none.service.watchMatch("match-fixture")).rejects.toMatchObject({ code: "no_data" });
  });
});
