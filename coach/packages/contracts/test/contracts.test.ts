import { describe, expect, it } from "vitest";
import {
  AI_PREFIX,
  AiDrill,
  AiPlaylist,
  ApiInfo,
  CoachConfig,
  CoachToPage,
  DEFAULT_CONFIG,
  Drill,
  InboxItem,
  MCP_TOOLS,
  METRIC_NAMES,
  PageToCoach,
  PanelState,
  TEMPLATE_FOR_METRIC,
  WRITE_TOOLS,
  WeaknessReport,
  apiRpcPath,
  estimateTokens,
  parseConfig,
} from "../src/index.js";

const drill = (name: string, code = "d43f842fb33e4d46") => ({
  item: {
    name,
    description: "Tiny balls on a tight grid.",
    type: "basic" as const,
    mapId: null,
    shareCode: code,
    sceneKey: `set-${code}`,
    sort: 100,
    featured: false,
  },
  scene: { shareCode: code, doc: { blocks: [] }, schemaVersion: 2, blockCount: 0 },
});

describe("config", () => {
  it("defaults are valid", () => {
    expect(CoachConfig.parse(DEFAULT_CONFIG)).toEqual(DEFAULT_CONFIG);
  });
  it("has a weight and a provisional threshold for every metric", () => {
    for (const m of METRIC_NAMES) {
      expect(DEFAULT_CONFIG.weights.metrics[m]).toBeTypeOf("number");
      expect(DEFAULT_CONFIG.thresholds.provisional[m].mad).toBeGreaterThan(0);
      expect(TEMPLATE_FOR_METRIC[m]).toBeTruthy();
    }
  });
  it("matches outcome weights and baseline", () => {
    expect(DEFAULT_CONFIG.weights.outcome).toMatchObject({ lost: 1, traded: 0.7, won: 0.3 });
    expect(DEFAULT_CONFIG.baseline).toEqual({ window: 200, minSamples: 30 });
  });
  it("fills partial user config from defaults", () => {
    const c = parseConfig({ riotId: "Player#0000", engagement: { viewConeHalfAngleDeg: 40 } });
    expect(c.riotId).toBe("Player#0000");
    expect(c.engagement.viewConeHalfAngleDeg).toBe(40);
    expect(c.engagement.quietEndMs).toBe(1500);
  });
  it("rejects bad values", () => {
    expect(() => parseConfig({ riotId: "no-tag" })).toThrow();
  });
});

describe("drills (mirrors build-scenarios --check)", () => {
  it("accepts a valid drill and keeps unknown item fields", () => {
    const d = Drill.parse(drill("Micro tiles"));
    expect((d.item as Record<string, unknown>)["featured"]).toBe(false);
  });
  it("accepts every lobby type upstream uses, nothing else", () => {
    for (const type of ["basic", "flash", "hold", "aim", "moment"]) {
      expect(Drill.safeParse({ ...drill("x"), item: { ...drill("x").item, type } }).success).toBe(true);
    }
    expect(Drill.safeParse({ ...drill("x"), item: { ...drill("x").item, type: "other" } }).success).toBe(false);
  });
  it("rejects bad shareCode / sceneKey / mismatched scene code", () => {
    expect(Drill.safeParse(drill("x", "XYZ")).success).toBe(false);
    const badKey = drill("x");
    badKey.item.sceneKey = "set-0000000000000000";
    expect(Drill.safeParse(badKey).success).toBe(false);
    const mismatch = drill("x");
    mismatch.scene.shareCode = "0000000000000000";
    expect(Drill.safeParse(mismatch).success).toBe(false);
  });
  it("AI drills and playlists must carry the AI · prefix", () => {
    expect(AiDrill.safeParse(drill("Micro tiles")).success).toBe(false);
    expect(AiDrill.safeParse(drill(`${AI_PREFIX}Micro flick`)).success).toBe(true);
    const pl = { id: "p1", name: `${AI_PREFIX}Warmup`, items: [{ code: "d43f842fb33e4d46", rounds: 2 }] };
    expect(AiPlaylist.parse(pl).opts).toEqual({});
    expect(AiPlaylist.safeParse({ ...pl, name: "Warmup" }).success).toBe(false);
    expect(AiPlaylist.safeParse({ ...pl, items: [{ code: "abcd", rounds: 10 }] }).success).toBe(false);
  });
});

describe("bridge", () => {
  it("panel state: usual values and match details are optional, never negative", () => {
    const clip = { id: "c1", round: 7, t_round: "0:42", t_replay_ms: 1, enemy_agent: "Jett", weapon: "Vandal", dominant: "flick_err", value: 6.2, z: 3, outcome: "lost", line: "x" };
    const state = { unreviewed: 1, lastReplay: { matchId: "m", map: "Ascent", score: null, status: "done" }, clips: [clip], health: "ok", update: { coach: "current", openVaim: "current", parser: "current" } };
    expect(PanelState.safeParse(state).success).toBe(true); // an older Coach
    const full = { ...state, lastReplay: { ...state.lastReplay, agent: "Sova", playedAt: 1, fights: 31 }, clips: [{ ...clip, usual: 2.4 }] };
    expect(PanelState.parse(full)).toMatchObject({ lastReplay: { fights: 31 }, clips: [{ usual: 2.4 }] });
    expect(PanelState.safeParse({ ...state, clips: [{ ...clip, usual: -1 }] }).success).toBe(false);
  });

  it("round-trips page→Coach and Coach→page messages", () => {
    const hello = { v: 1, id: "m1", type: "hello", adapterVersion: "0.1.0", openVaimVersion: "1.6.2", url: "http://localhost:8000/" };
    expect(PageToCoach.parse(JSON.parse(JSON.stringify(hello)))).toEqual(hello);
    const feats = { v: 1, id: "m2", type: "features", features: { lobbyButton: { ok: true, detail: "" }, updaterTrigger: { ok: false, detail: "missing" } } };
    expect(PageToCoach.parse(feats).type).toBe("features");
    expect(CoachToPage.parse({ v: 1, id: "m3", type: "setBadge", count: 3 }).type).toBe("setBadge");
  });
  it("rejects unknown types, wrong protocol and non-AI writes", () => {
    expect(PageToCoach.safeParse({ v: 1, id: "x", type: "nope" }).success).toBe(false);
    expect(CoachToPage.safeParse({ v: 2, id: "x", type: "reprobe" }).success).toBe(false);
    expect(CoachToPage.safeParse({ v: 1, id: "x", type: "writeDrill", drill: drill("Mine") }).success).toBe(false);
  });
  it("connectResult answers one connectAi with an AiConnectResult", () => {
    const result = { target: "chatgpt", ok: true, message: "ChatGPT connected.", clients: [{ client: "codex", status: "added" }] };
    const m = { v: 1, id: "c1", type: "connectResult", requestId: "p-42", result };
    expect(CoachToPage.parse(JSON.parse(JSON.stringify(m)))).toEqual(m);
    expect(CoachToPage.safeParse({ ...m, requestId: "" }).success).toBe(false);
    expect(CoachToPage.safeParse({ ...m, result: { ...result, message: "x".repeat(401) } }).success).toBe(false);
    expect(CoachToPage.safeParse({ ...m, result: { ...result, target: "gemini" } }).success).toBe(false);
  });
});

describe("replays home", () => {
  const m = { matchId: "abc", map: "Ascent", mapImage: null, mode: "Competitive", playedAt: 1766180000000, score: "13-7", result: "win", agent: "Jett", rounds: 20, mistakes: 3, unreviewed: 2, status: "ready" };
  it("carries the match list and opens a match", () => {
    expect(CoachToPage.parse({ v: 1, id: "l1", type: "matchList", matches: [m] }).type).toBe("matchList");
    expect(PageToCoach.parse({ v: 1, id: "w1", type: "watchMatch", matchId: "abc", over: { x: 0, y: 0, width: 1920, height: 1080 } }).type).toBe("watchMatch");
    expect(PageToCoach.parse({ v: 1, id: "r1", type: "replaysOpened" }).type).toBe("replaysOpened");
  });
  it("rejects bad summaries", () => {
    // Additive details: optional, but checked when they are there.
    const more = { ...m, duels: { won: 14, lost: 11, traded: 3 }, firstBullets: { shot: 22, head: 7 }, clips: [{ round: 6, metric: "xhair_yaw_err", outcome: "lost", line: "R7 1:23 · crosshair 12° left of Jett's peek · lost", reviewed: false }] };
    expect(CoachToPage.parse({ v: 1, id: "l4", type: "matchList", matches: [more] })).toMatchObject({ matches: [more] });
    expect(CoachToPage.safeParse({ v: 1, id: "l5", type: "matchList", matches: [{ ...more, clips: [{ ...more.clips[0], metric: "aim" }] }] }).success).toBe(false);
    expect(CoachToPage.safeParse({ v: 1, id: "l2", type: "matchList", matches: [{ ...m, mapImage: "not a url" }] }).success).toBe(false);
    expect(CoachToPage.safeParse({ v: 1, id: "l3", type: "matchList", matches: [{ ...m, result: "won" }] }).success).toBe(false);
  });
  it("imports replays through Coach's own picker", () => {
    expect(PageToCoach.parse({ v: 1, id: "i1", type: "importReplays", pick: "files" }).type).toBe("importReplays");
    expect(PageToCoach.safeParse({ v: 1, id: "i2", type: "importReplays", pick: "C:/x.vrf" }).success).toBe(false);
    const status = { state: "done", added: 2, duplicates: 1, rejected: 0, error: null };
    expect(CoachToPage.parse({ v: 1, id: "s1", type: "importStatus", status }).type).toBe("importStatus");
    expect(CoachToPage.safeParse({ v: 1, id: "s2", type: "importStatus", status: { ...status, added: -1 } }).success).toBe(false);
    expect(CoachToPage.safeParse({ v: 1, id: "s3", type: "importStatus", status: { ...status, state: "half" } }).success).toBe(false);
  });
});

describe("report", () => {
  const clip = (i: number, dominant: (typeof METRIC_NAMES)[number]) => ({
    id: `c${i}`,
    round: 7,
    t_round: "1:23",
    t_replay_ms: 812345,
    enemy_agent: "Jett",
    weapon: "Vandal",
    dominant,
    value: 12.4,
    z: 2.81,
    outcome: "lost" as const,
    line: "R7 1:23 · crosshair 12° left of Jett's peek · lost",
  });
  const report = {
    version: 1 as const,
    match: { matchId: "0f1e2d3c-aaaa-bbbb-cccc-1234567890ab", map: "Ascent", mode: "Competitive", agent: "Sova", score: "13-9", playedAt: 1766180000000, engagements: 84 },
    metrics: METRIC_NAMES.map((metric) => ({ metric, median: 6.1, baseline: 4.2, n: 84, provisional: false })),
    bias: { yawMeanDeg: 2.3, pitchMeanDeg: 1.1, text: "you sit left / low" },
    clips: [clip(1, "xhair_yaw_err"), clip(2, "overshoot"), clip(3, "t_first_shot")],
  };
  it("a full report fits the ~600 token budget", () => {
    const r = WeaknessReport.parse(report);
    expect(estimateTokens(r)).toBeLessThanOrEqual(DEFAULT_CONFIG.report.maxTokens);
  });
  it("caps clips at 3", () => {
    expect(WeaknessReport.safeParse({ ...report, clips: [...report.clips, clip(4, "flick_err")] }).success).toBe(false);
  });
});

describe("mcp + api", () => {
  it("defines every §10 tool", () => {
    expect(Object.keys(MCP_TOOLS).sort()).toEqual(
      [
        "get_profile_summary",
        "analyze_replay",
        "list_clips",
        "get_clip",
        "mark_clip_reviewed",
        "list_drills",
        "create_drill",
        "create_playlist",
        "create_warmup",
        "start_playlist",
        "get_training_results",
        "get_aim_profile",
        "train_fight",
        "train_deaths",
      ].sort(),
    );
    expect(WRITE_TOOLS).toContain("create_warmup");
    expect(WRITE_TOOLS).toEqual(expect.arrayContaining(["train_fight", "train_deaths"]));
    expect(WRITE_TOOLS).not.toContain("list_clips");
  });
  it("applies input defaults", () => {
    expect(MCP_TOOLS.list_clips.input.parse({})).toEqual({ status: "unreviewed", limit: 10 });
    expect(MCP_TOOLS.analyze_replay.input.parse({ path: "latest" }).path).toBe("latest");
  });
  it("parses the train tools", () => {
    const fight = MCP_TOOLS.train_fight.input;
    expect(fight.parse({ clipId: "c1" })).toEqual({ clipId: "c1" });
    expect(fight.parse({ matchId: "m1", engagementId: "e1" })).toEqual({ matchId: "m1", engagementId: "e1" });
    expect(fight.safeParse({}).success).toBe(false);
    expect(fight.safeParse({ matchId: "m1" }).success).toBe(false);
    expect(fight.safeParse({ clipId: "c1", matchId: "m1", engagementId: "e1" }).success).toBe(false);
    expect(MCP_TOOLS.train_deaths.input.safeParse({ matchId: "" }).success).toBe(false);
    const ack = { status: "applied", id: "pl-1", inboxId: null, drills: ["abc"], started: true };
    expect(MCP_TOOLS.train_deaths.output.parse(ack)).toEqual(ack);
    expect(MCP_TOOLS.train_fight.output.safeParse({ status: "applied", id: "pl-1", inboxId: null }).success).toBe(false);
    expect(InboxItem.parse({ id: "i2", createdAt: 1, source: "mcp", tool: "train_deaths", input: { matchId: "m1" } }).tool).toBe("train_deaths");
  });
  it("parses api.json and inbox items", () => {
    expect(ApiInfo.safeParse({ port: 51234, token: "x".repeat(32), pid: 42, startedAt: 1, version: "0.1.0" }).success).toBe(true);
    expect(ApiInfo.safeParse({ port: 80, token: "short", pid: 42, startedAt: 1, version: "0.1.0" }).success).toBe(false);
    expect(InboxItem.parse({ id: "i1", createdAt: 1, source: "mcp", tool: "create_warmup", input: {} }).tool).toBe("create_warmup");
    expect(apiRpcPath("get_clip")).toBe("/v1/rpc/get_clip");
  });
});

describe("deleteAiItem", () => {
  it("keeps the request id separate from the target id", () => {
    const m = CoachToPage.parse({ v: 1, id: "req-1", type: "deleteAiItem", kind: "drill", targetId: "0123456789abcdef" });
    expect(m).toMatchObject({ id: "req-1", targetId: "0123456789abcdef" });
  });
});

describe("ui skin", () => {
  it("defaults the skin on with full motion and keeps old configs valid", async () => {
    const { parseConfig, CoachToPage, Feature } = await import("../src/index.js");
    expect(parseConfig({}).ui).toEqual({ skin: true, motion: "full" });
    expect(parseConfig({ ui: { motion: "off" } }).ui).toEqual({ skin: true, motion: "off" });
    expect(() => parseConfig({ ui: { motion: "wild" } })).toThrow();
    expect(Feature.options).toContain("skin");
    expect(CoachToPage.parse({ v: 1, id: "c1", type: "setSkin", enabled: false, motion: "reduced" }).type).toBe("setSkin");
  });
});

describe("aim profile weakness params", () => {
  const base = { rounds: 0, detailed: 0, firstAt: null, lastAt: null, drills: [], metrics: [] };
  it("accepts weaknesses with and without create_drill params", () => {
    const w = { metric: "overshoot_share", line: "x", template: "micro_flick" };
    expect(MCP_TOOLS.get_aim_profile.output.parse({ ...base, weaknesses: [w] }).weaknesses[0]?.params).toBeUndefined();
    const params = { severity: 0.5, flickDir: "left", headOnly: false };
    expect(MCP_TOOLS.get_aim_profile.output.parse({ ...base, weaknesses: [{ ...w, params }] }).weaknesses[0]?.params).toEqual(params);
    expect(MCP_TOOLS.get_aim_profile.output.safeParse({ ...base, weaknesses: [{ ...w, params: { a: [1] } }] }).success).toBe(false);
    // The same params are valid create_drill input.
    expect(MCP_TOOLS.create_drill.input.parse({ template: "micro_flick", params }).params).toEqual(params);
  });
});

describe("replay progress and background start", () => {
  const job = { id: "j1", matchId: null, name: "a.vrf", playedAt: null, stage: "waiting", reason: null };
  it("carries real stages, and states from before it still parse", async () => {
    const { GameInfo, ImportRequest, LaunchInfo, ReplayProgress } = await import("../src/index.js");
    expect(ReplayProgress.parse({ total: 5, ready: 2, failed: 0, jobs: [job] }).jobs).toHaveLength(1);
    expect(() => ReplayProgress.parse({ total: 1, ready: 0, failed: 0, jobs: [{ ...job, stage: "42%" }] })).toThrow();
    const old = { unreviewed: 0, lastReplay: null, clips: [], health: "ok", update: { coach: "current", openVaim: "unknown", parser: "current" } };
    expect(PanelState.parse(old).progress).toBeUndefined();
    expect(LaunchInfo.safeParse({ v: 1, exe: "C:\\c\\vaim-coach.exe", version: "1.0.0" }).success).toBe(false); // no attach support
    expect(GameInfo.safeParse({ v: 1, pid: 4, port: 80 }).success).toBe(false);
    expect(ImportRequest.safeParse({ v: 1, id: "x", createdAt: 1, files: [] }).success).toBe(false);
  });
});
