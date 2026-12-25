import { readFileSync, existsSync, writeFileSync } from "node:fs";
import { request } from "node:http";
import { join } from "node:path";
import { API_HEALTH_PATH, ErrorBody, Health, MCP_TOOLS, apiRpcPath, type McpToolName } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { startCoachData, type CoachData } from "../src/api/index.js";
import { nullLogger } from "../src/api/log.js";
import { readApiInfo } from "../src/api/api-file.js";
import { MATCH, analysis, fakeServices, tempPaths } from "./t5-helpers.js";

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

async function start(opts: Parameters<typeof fakeServices>[0] = {}) {
  t = tempPaths();
  const fake = fakeServices(opts);
  coach = await startCoachData({ services: fake.services, paths: t.paths, log: nullLogger, analyzeWaitMs: 2000, demosSettleMs: 20 });
  return fake;
}

function http(method: string, path: string, body?: unknown, headers: Record<string, string> = {}) {
  const info = readApiInfo(t.paths.apiJson);
  if (!info) throw new Error("api.json missing");
  const data = body === undefined ? undefined : typeof body === "string" ? body : JSON.stringify(body);
  return new Promise<{ status: number; json: unknown }>((ok, fail) => {
    const req = request(
      { host: "127.0.0.1", port: info.port, method, path, headers: { authorization: `Bearer ${info.token}`, "content-type": "application/json", ...headers } },
      (res) => {
        let s = "";
        res.on("data", (c) => (s += c));
        res.on("end", () => ok({ status: res.statusCode ?? 0, json: JSON.parse(s) }));
      },
    );
    req.on("error", fail);
    req.end(data);
  });
}

async function rpc<K extends McpToolName>(tool: K, input: unknown = {}) {
  const r = await http("POST", apiRpcPath(tool), input);
  if (r.status === 200) MCP_TOOLS[tool].output.parse(r.json);
  else ErrorBody.parse(r.json);
  return r as { status: number; json: never };
}

describe("Local API", () => {
  it("publishes api.json on 127.0.0.1 and removes it on stop", async () => {
    await start();
    const info = readApiInfo(t.paths.apiJson);
    expect(info?.token).toHaveLength(64);
    expect(info?.pid).toBe(process.pid);
    await live().stop();
    coach = null;
    expect(existsSync(t.paths.apiJson)).toBe(false);
  });

  it("rejects missing token, wrong Host and browser Origin", async () => {
    await start();
    expect((await http("GET", API_HEALTH_PATH, undefined, { authorization: "Bearer nope" })).status).toBe(401);
    expect((await http("GET", API_HEALTH_PATH, undefined, { host: "evil.example" })).status).toBe(403);
    expect((await http("POST", apiRpcPath("list_clips"), {}, { origin: "http://evil.example" })).status).toBe(403);
  });

  it("serves health per contract", async () => {
    await start();
    const r = await http("GET", API_HEALTH_PATH);
    expect(r.status).toBe(200);
    expect(Health.parse(r.json)).toMatchObject({ ok: true, openVaimAttached: true, queue: { replays: 0, inbox: 0 } });
  });

  it("maps errors to ErrorBody codes", async () => {
    await start();
    expect(await http("POST", "/v1/rpc/nope", {})).toMatchObject({ status: 404, json: { error: { code: "not_found" } } });
    expect(await http("GET", apiRpcPath("list_clips"))).toMatchObject({ status: 405 });
    expect(await http("POST", apiRpcPath("list_clips"), "{bad")).toMatchObject({ status: 400, json: { error: { code: "bad_request" } } });
    expect(await rpc("list_clips", { limit: 0 })).toMatchObject({ status: 400 });
    expect(await rpc("get_clip", { id: "missing" })).toMatchObject({ status: 404 });
  });

  it("answers every MCP tool with its contract output", async () => {
    const fake = await start();
    await live().db.saveAnalysis(analysis());
    await live().db.insertRoundResults([{ code: "abcd1234", name: null, at: 5, score: 1, accuracy: null, durationMs: null, playlistId: null, playlistRunId: null }]);

    const profile = await rpc("get_profile_summary");
    expect(profile.json).toMatchObject({ replays: 1, engagements: 3, unreviewedClips: 3, riotId: null, lastTrainedAt: 5 });

    const clips = await rpc("list_clips", { status: "unreviewed" });
    expect((clips.json as { clips: { id: string; hasNote: boolean }[] }).clips).toHaveLength(3);
    expect(await rpc("get_clip", { id: `${MATCH}-c1` })).toMatchObject({ status: 200, json: { clip: { rank: 1 } } });
    expect(await rpc("mark_clip_reviewed", { id: `${MATCH}-c1`, note: "late" })).toMatchObject({ json: { status: "applied", id: `${MATCH}-c1` } });
    expect((await rpc("list_clips", { status: "reviewed" })).json).toMatchObject({ clips: [{ hasNote: true }] });

    const drill = await rpc("create_drill", { template: "micro_flick" });
    expect(drill).toMatchObject({ status: 200, json: { status: "applied" } });
    expect((await rpc("list_drills", { aiOnly: true })).json).toMatchObject({ drills: [{ ai: true, name: "AI · micro_flick" }] });
    expect((await rpc("list_drills", {})).json).toMatchObject({ drills: [{ ai: false }, { ai: true }] });

    expect(await rpc("create_playlist", { name: "Aim", steps: [{ code: "abcd1234", rounds: 3 }] })).toMatchObject({ json: { status: "applied" } });
    const warm = await rpc("create_warmup", { focus: "overshoot" });
    expect(warm.json).toMatchObject({ status: "applied", playlist: { name: "AI · Warmup overshoot" } });
    expect(await rpc("start_playlist", { id: "pl-1" })).toMatchObject({ status: 200 });
    expect(fake.started).toEqual(["pl-1"]);
    expect(await rpc("get_training_results", { since: 0 })).toMatchObject({ json: { results: [{ at: 5 }], truncated: false } });
    expect(await live().db.listUndoSnapshots()).toHaveLength(3);
  });

  it("searches drills by source and words, and refuses playlist codes openVaim doesn't have", async () => {
    const fake = await start();
    fake.services.listDrills = async () => [
      { code: "aaaa000000000001", name: "A long hold", type: "hold", mapId: "triad", ai: false, source: "training" },
      { code: "bbbb000000000001", name: "Small targets", type: null, mapId: null, ai: false, source: "target", skill: "Precision" },
      { code: "cccc000000000001", name: "Haven rush", type: "basic", mapId: "triad", ai: false, source: "community", installed: false },
    ];
    expect((await rpc("list_drills", { query: "haven" })).json).toMatchObject({ total: 2 });
    expect((await rpc("list_drills", { query: "Haven HOLD" })).json).toMatchObject({ total: 1, drills: [{ code: "aaaa000000000001" }] });
    expect((await rpc("list_drills", { source: "target", query: "precision" })).json).toMatchObject({ total: 1 });
    const page = (await rpc("list_drills", { limit: 1 })).json as { drills: unknown[]; total: number };
    expect([page.drills.length, page.total]).toEqual([1, 3]);
    const mix = ["bbbb000000000001", "aaaa000000000001", "cccc000000000001"].map((code) => ({ code, rounds: 2 }));
    expect(await rpc("create_playlist", { name: "Warm-up", steps: mix })).toMatchObject({ json: { status: "applied" } });
    const bad = await rpc("create_playlist", { name: "Typo", steps: [...mix, { code: "dddd000000000001", rounds: 1 }] });
    expect(bad).toMatchObject({ status: 400, json: { error: { message: expect.stringContaining("dddd000000000001") as string } } });
  });

  it("returns feature_unavailable for writes while openVaim is detached, but still lists AI drills", async () => {
    const fake = await start();
    await rpc("create_drill", { template: "micro_flick" });
    fake.setAttached(false);
    expect(await rpc("create_drill", { template: "anti_flash" })).toMatchObject({ status: 503, json: { error: { code: "feature_unavailable" } } });
    expect((await rpc("list_drills", {})).json).toMatchObject({ drills: [{ ai: true }] });
  });

  it("refuses an un-prefixed drill before writing it", async () => {
    const fake = await start();
    fake.services.buildDrill = async () => ({ ...(await fakeServices().services.buildDrill("micro_flick", {})), item: { name: "Mine", description: "x", type: "basic", mapId: null, shareCode: "1111111111111111", sceneKey: "set-1111111111111111", sort: 1 } });
    expect(await rpc("create_drill", { template: "micro_flick" })).toMatchObject({ status: 400 });
    expect(fake.written).toHaveLength(0);
  });

  it("analyze_replay ingests a .vrf, dedupes by content and reports status", async () => {
    await start();
    const vrf = join(t.paths.demos, "a.vrf");
    writeFileSync(vrf, "fake replay bytes");
    const r = await rpc("analyze_replay", { path: vrf });
    expect(r.json).toMatchObject({ replay: { status: "done" }, report: { version: 1 } });
    const again = await rpc("analyze_replay", { path: "latest" });
    expect((again.json as { replay: { matchId: string } }).replay.matchId).toBe((r.json as { replay: { matchId: string } }).replay.matchId);
    expect(await rpc("analyze_replay", { path: join(t.paths.demos, "missing.vrf") })).toMatchObject({ status: 404 });
    expect(await rpc("analyze_replay", { path: join(t.paths.demos, "x.txt") })).toMatchObject({ status: 400 });
  });

  it("reports waiting_for_parser and failures without crashing", async () => {
    await start({ analyze: "parser" });
    writeFileSync(join(t.paths.demos, "p.vrf"), "patch 11.09");
    expect((await rpc("analyze_replay", { path: "latest" })).json).toMatchObject({ replay: { status: "waiting_for_parser", statusDetail: "build 11.09 unsupported" }, report: null });
    await live().stop();
    t.cleanup();
    await start({ analyze: "fail" });
    writeFileSync(join(t.paths.demos, "f.vrf"), "broken");
    expect((await rpc("analyze_replay", { path: "latest" })).json).toMatchObject({ replay: { status: "failed", statusDetail: "vrfkit crashed" } });
    expect(readFileSync(t.paths.apiJson, "utf8")).toContain("token");
  });
});
