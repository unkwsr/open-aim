import { execFileSync } from "node:child_process";
import { existsSync, readdirSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { InMemoryTransport } from "@modelcontextprotocol/sdk/inMemory.js";
import { InboxItem, MCP_TOOLS, type McpToolName } from "@vaim-coach/contracts";
import { startCoachData, type CoachData } from "@vaim-coach/coach/data";
import { afterEach, beforeAll, describe, expect, it } from "vitest";
import { nullLogger } from "../../../apps/coach/src/api/log.js";
import { fakeServices, tempPaths } from "../../../apps/coach/test/t5-helpers.js";
import { createVaimServer } from "../src/index.js";

const PKG = join(dirname(fileURLToPath(import.meta.url)), "..");
const NO_WATCH = { demos: { folder: null, autoConvert: false } };

let t: ReturnType<typeof tempPaths>;
let coach: CoachData | null = null;
let fake: ReturnType<typeof fakeServices>;
let client: Client | null = null;

afterEach(async () => {
  await client?.close();
  client = null;
  await coach?.stop();
  coach = null;
  t?.cleanup();
});

async function startCoach(attached = true) {
  fake = fakeServices({ attached, config: NO_WATCH });
  coach = await startCoachData({ services: fake.services, paths: t.paths, log: nullLogger, analyzeWaitMs: 2000 });
}
async function stopCoach() {
  await coach?.stop();
  coach = null;
}

async function connect(): Promise<Client> {
  const [a, b] = InMemoryTransport.createLinkedPair();
  await createVaimServer({ paths: t.paths, log: nullLogger }).connect(a);
  client = new Client({ name: "test", version: "0" });
  await client.connect(b);
  return client;
}

async function call(tool: McpToolName, args: Record<string, unknown> = {}) {
  const c = client ?? (await connect());
  const r = await c.callTool({ name: tool, arguments: args });
  const content = r.content as { type: string; text: string }[];
  const raw = content[0]?.text ?? "null";
  // The SDK answers schema-invalid arguments itself, in plain text.
  const body: unknown = r.isError && !raw.startsWith("{") ? raw : JSON.parse(raw);
  if (!r.isError) MCP_TOOLS[tool].output.parse(body); // every answer is contract-shaped
  return { isError: r.isError === true, body: body as never };
}

function dropVrf(name = "a.vrf", bytes = "replay-a") {
  const p = join(t.paths.demos, name);
  writeFileSync(p, bytes);
  return p;
}
const inboxFiles = () => (existsSync(t.paths.inbox) ? readdirSync(t.paths.inbox).filter((f) => f.endsWith(".json")) : []);

describe("MCP server", () => {
  it("tells Claude the fix-my-aim workflow and offers it as a prompt", async () => {
    t = tempPaths();
    const c = await connect();
    const instructions = c.getInstructions() ?? "";
    for (const step of ["get_profile_summary", "analyze_replay", "list_clips", "train_fight", "create_warmup", "start_playlist", "get_aim_profile", "create_drill", "create_playlist"]) expect(instructions).toContain(step);
    const { prompts } = await c.listPrompts();
    expect(prompts.map((p) => p.name)).toEqual(["fix_my_aim"]);
    const p = await c.getPrompt({ name: "fix_my_aim" });
    expect(p.messages[0]?.content).toMatchObject({ type: "text", text: expect.stringContaining("drill for what I have to fix in my aim") });
    expect(p.messages[0]?.content).toMatchObject({ text: expect.stringContaining("get_aim_profile") });
  });

  it("exposes every MCP_TOOLS entry with its input schema", async () => {
    t = tempPaths();
    const { tools } = await (await connect()).listTools();
    expect(tools.map((x) => x.name).sort()).toEqual(Object.keys(MCP_TOOLS).sort());
    const list = tools.find((x) => x.name === "list_clips");
    expect(list?.inputSchema.properties).toHaveProperty("status");
    expect(tools.find((x) => x.name === "get_clip")?.annotations?.readOnlyHint).toBe(true);
    expect(tools.find((x) => x.name === "create_warmup")?.annotations?.readOnlyHint).toBe(false);
    for (const name of ["train_fight", "train_deaths"]) {
      const tool = tools.find((x) => x.name === name);
      expect(tool?.annotations?.readOnlyHint).toBe(false);
      expect(tool?.description).toMatch(/playlist id, the drill codes/);
    }
    expect(tools.find((x) => x.name === "train_fight")?.inputSchema.properties).toHaveProperty("engagementId");
  });

  it("trains a fight and all deaths through the Local API, and queues them while openVaim is detached", async () => {
    t = tempPaths();
    await startCoach(false);
    const asked: unknown[] = [];
    coach?.ops.setTrainer({
      fight: async (id, matchId) => (asked.push(["fight", id, matchId]), { playlist: "pl-1", drills: ["code-1"], started: true }),
      deaths: async (matchId) => (asked.push(["deaths", matchId]), { playlist: "pl-2", drills: ["d1", "d2"], started: true }),
    });
    expect(await call("train_fight", { matchId: "m1" })).toMatchObject({ isError: true });
    expect((await call("train_deaths", { matchId: "m1" })).body).toMatchObject({ status: "queued", id: null, drills: [], started: false });
    expect(inboxFiles()).toHaveLength(1);

    fake.setAttached(true);
    expect((await call("train_fight", { matchId: "m1", engagementId: "e7" })).body).toEqual({ status: "applied", id: "pl-1", inboxId: null, drills: ["code-1"], started: true });
    expect(await call("train_fight", { clipId: "nope" })).toMatchObject({ isError: true, body: { error: { code: "not_found" } } });
    const pass = await coach?.inbox.process();
    expect(pass?.applied).toHaveLength(1);
    expect(asked).toEqual([["fight", "e7", "m1"], ["deaths", "m1"]]);
  });

  it("with Coach running: forwards reads and writes to the Local API", async () => {
    t = tempPaths();
    await startCoach();
    dropVrf();

    const a = await call("analyze_replay", { path: "latest" });
    expect(a.body).toMatchObject({ replay: { status: "done" }, report: { version: 1 } });

    const clips = await call("list_clips", {});
    const first = (clips.body as { clips: { id: string }[] }).clips[0];
    expect(first).toBeDefined();
    expect(await call("mark_clip_reviewed", { id: first?.id, note: "late peek" })).toMatchObject({ body: { status: "applied", id: first?.id } });
    expect((await call("get_clip", { id: first?.id })).body).toMatchObject({ clip: { status: "reviewed", note: "late peek" } });

    const sum = await call("get_profile_summary");
    expect(sum.body).toMatchObject({ replays: 1, unreviewedClips: 2 });

    const wu = await call("create_warmup", { focus: "auto" });
    expect(wu.body).toMatchObject({ status: "applied", playlist: { name: expect.stringMatching(/^AI · /) } });
    expect(fake.written).toHaveLength(1);
    expect(inboxFiles()).toHaveLength(0);
  });

  it("passes Local API errors through as tool errors", async () => {
    t = tempPaths();
    await startCoach();
    expect(await call("get_clip", { id: "nope" })).toMatchObject({ isError: true, body: { error: { code: "not_found" } } });
  });

  it("rejects bad input before calling anything", async () => {
    t = tempPaths();
    const r = await call("list_clips", { limit: 500 });
    expect(r.isError).toBe(true);
    expect(String(r.body)).toMatch(/limit/);
    expect(existsSync(t.paths.inbox)).toBe(false);
  });

  it("with Coach running but openVaim detached: queues writes for when it attaches", async () => {
    t = tempPaths();
    await startCoach(false);
    const r = await call("create_drill", { template: "micro_flick" });
    expect(r.body).toMatchObject({ status: "queued", id: null });
    expect(inboxFiles()).toHaveLength(1);
    fake.setAttached(true);
    const pass = await coach?.inbox.process();
    expect(pass?.applied).toHaveLength(1);
    expect(fake.written).toHaveLength(1);
  });

  it("with Coach closed: reads the DB read-only and queues writes to the inbox", async () => {
    t = tempPaths();
    await startCoach();
    dropVrf();
    await call("analyze_replay", { path: "latest" });
    await call("create_drill", { template: "micro_flick" });
    await stopCoach();
    expect(existsSync(t.paths.apiJson)).toBe(false);

    const clips = (await call("list_clips", { status: "all" })).body as { clips: { id: string }[] };
    expect(clips.clips).toHaveLength(3);
    expect((await call("get_clip", { id: clips.clips[0]?.id })).body).toMatchObject({ clip: { id: clips.clips[0]?.id } });
    expect((await call("get_profile_summary")).body).toMatchObject({ replays: 1, unreviewedClips: 3 });
    // openVaim is unreachable too, so only Coach's own drills are listed.
    expect((await call("list_drills")).body).toMatchObject({ drills: [{ ai: true }] });
    expect((await call("get_training_results", { since: 0 })).body).toMatchObject({ results: [] });
    expect((await call("get_aim_profile")).body).toMatchObject({ rounds: 0, weaknesses: [] });

    const steps = [{ code: "abcd1234", rounds: 2 }];
    const w = await call("create_playlist", { name: "Evening", steps });
    expect(w.body).toMatchObject({ status: "queued", id: null });
    const wu = await call("create_warmup");
    expect(wu.body).toMatchObject({ status: "queued", playlist: null });
    const files = inboxFiles();
    expect(files).toHaveLength(2);
    for (const f of files) InboxItem.parse(JSON.parse((await import("node:fs")).readFileSync(join(t.paths.inbox, f), "utf8")));

    // Next launch applies the queue before the API opens.
    await startCoach();
    expect(inboxFiles()).toHaveLength(0);
    expect(fake.written.map((x) => ("name" in x ? x.name : x.item.name))).toEqual(["AI · Evening", expect.stringMatching(/^AI · Warmup/)]);
  });

  it("does not hold the DB: Coach can start right after an offline read", async () => {
    t = tempPaths();
    await startCoach();
    await stopCoach();
    await call("list_clips");
    await startCoach();
    expect(coach).not.toBeNull();
  });

  it("treats a stale api.json as offline", async () => {
    t = tempPaths();
    await startCoach();
    const stale = (await import("node:fs")).readFileSync(t.paths.apiJson, "utf8");
    await stopCoach();
    writeFileSync(t.paths.apiJson, JSON.stringify({ ...JSON.parse(stale), pid: 2 ** 22 + 7 }));
    expect((await call("list_clips")).body).toMatchObject({ clips: [] });
    writeFileSync(t.paths.apiJson, stale); // live pid (this process), but nothing listening
    expect((await call("list_clips")).body).toMatchObject({ clips: [] });
  });

  it("before Coach ever ran: reads say Coach is offline, writes still queue", async () => {
    t = tempPaths();
    expect(await call("get_profile_summary")).toMatchObject({ isError: true, body: { error: { code: "coach_offline" } } });
    expect((await call("start_playlist", { id: "pl-1" })).body).toMatchObject({ status: "queued" });
  });
});

describe("stdio bundle (how Claude Code runs it)", () => {
  beforeAll(() => {
    execFileSync(process.execPath, ["build.mjs"], { cwd: PKG });
  }, 60_000);

  it("answers over stdio with Coach running and with it closed", async () => {
    t = tempPaths();
    await startCoach();
    dropVrf();
    const transport = new StdioClientTransport({
      command: process.execPath,
      args: [join(PKG, "dist", "server.mjs")],
      env: { ...process.env, VAIM_COACH_HOME: t.paths.home, VAIM_DEMOS_DIR: t.paths.demos } as Record<string, string>,
      stderr: "pipe",
    });
    client = new Client({ name: "claude-code-test", version: "0" });
    await client.connect(transport);

    const online = await call("analyze_replay", { path: "latest" });
    expect(online.body).toMatchObject({ replay: { status: "done" } });

    await stopCoach();
    expect((await call("list_clips", { status: "all" })).body).toMatchObject({ clips: [{}, {}, {}] });
    expect((await call("create_warmup")).body).toMatchObject({ status: "queued" });
    expect(existsSync(join(t.paths.logs, "mcp.log"))).toBe(true);
  }, 60_000);
});
