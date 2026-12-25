// @vitest-environment happy-dom
// @vitest-environment-options { "url": "http://localhost:8000/aim" }
/**
 * Phase 4 end-to-end (TASKS.md): drop .vrf → badge shows 3 → Watch opens the viewer at the clip →
 * Train this creates an `AI · ` drill → create_warmup via MCP → playlist in the openVaim lobby →
 * "Update all" reaches openVaim's updater.
 *
 * Real pieces: Coach (startCoach: DuckDB, Local API, inbox, Demos watcher, worker-thread analysis,
 * drills, viewer service, controller), the in-page adapter runtime on the saved openVaim 1.6.2
 * lobby (happy-dom), and the MCP server as its own process over stdio.
 * Stand-ins: vrfkit + Parquet ingest (synthetic match; the golden tests cover the real parser),
 * the CDP transport (messages go straight to the runtime) and the viewer BrowserWindow.
 */
import { spawn, type ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { BRIDGE_PROTOCOL, CoachToPage, PageToCoach, type FeatureMatrix } from "@vaim-coach/contracts";
import { createRuntime, type Runtime } from "@vaim-coach/adapter-openvaim";
import { build } from "esbuild";
import { afterAll, beforeAll, describe, expect, it } from "vitest";
import { installGame } from "../../../packages/adapter-openvaim/test/fixtures/game.js";
import { ME, standardMatch } from "../../../packages/replay/test/synth.js";
import type { ViewerPayload } from "@vaim-coach/viewer";
import { saveIdentity, startCoach, TRAIN_PLAYLIST, type Coach, type PageChannel } from "../src/app/index.js";
import { resolvePaths, type CoachPaths } from "../src/db/paths.js";

type Ack = Extract<PageToCoach, { type: "ack" }>;
const ROOT = resolve(import.meta.dirname, "../../..");
const quiet = { info() {}, warn() {}, error() {} };
const waitFor = async <T>(fn: () => T | Promise<T>, ms = 15_000, what = "condition"): Promise<NonNullable<T>> => {
  const until = Date.now() + ms;
  for (;;) {
    const v = await fn();
    if (v) return v as NonNullable<T>;
    if (Date.now() > until) throw new Error(`timed out waiting for ${what}`);
    await new Promise((r) => setTimeout(r, 25));
  }
};

/** In-process stand-in for CDP: Coach → runtime.receive, runtime binding → Coach listeners. */
function pageChannel() {
  const listeners = new Set<(m: PageToCoach) => void>();
  const sent: PageToCoach[] = [];
  const delivered: CoachToPage[] = [];
  const acks = new Map<string, (a: Ack) => void>();
  let features: FeatureMatrix = {};
  let n = 0;
  const send = (json: string) => {
    const m = PageToCoach.parse(JSON.parse(json)); // Coach-side parse, as the bridge does
    sent.push(m);
    if (m.type === "features") features = m.features;
    if (m.type === "ack") acks.get(m.id)?.(m);
    for (const l of listeners) l(m);
    return true;
  };
  let rt: Runtime | null = null;
  const deliver = (body: object) => {
    const msg = CoachToPage.parse({ ...body, v: BRIDGE_PROTOCOL, id: `c-${++n}` });
    delivered.push(msg);
    void rt?.receive(msg);
    return msg.id;
  };
  const channel: PageChannel = {
    attached: () => rt !== null,
    features: () => features,
    async request(body, opts) {
      return new Promise<Ack>((res, rej) => {
        const timer = setTimeout(() => rej(new Error("no ack")), opts?.timeoutMs ?? 10_000);
        const id = `c-${n + 1}`;
        acks.set(id, (a) => (clearTimeout(timer), res(a)));
        deliver(body);
      });
    },
    async post(body) {
      deliver(body);
      return 1;
    },
    onMessage(cb) {
      listeners.add(cb);
      return () => listeners.delete(cb);
    },
  };
  return { channel, sent, delivered, attach: () => (rt = createRuntime({ send })), detach: () => rt?.dispose() };
}

/** Minimal MCP client over stdio (newline-delimited JSON-RPC). */
function mcpClient(proc: ChildProcess) {
  let buf = "";
  const waiting = new Map<number, (v: { result?: unknown; error?: unknown }) => void>();
  proc.stdout?.setEncoding("utf8").on("data", (d: string) => {
    buf += d;
    let i: number;
    while ((i = buf.indexOf("\n")) >= 0) {
      const line = buf.slice(0, i);
      buf = buf.slice(i + 1);
      if (!line.trim()) continue;
      const m = JSON.parse(line) as { id?: number; result?: unknown; error?: unknown };
      if (m.id !== undefined) waiting.get(m.id)?.(m);
    }
  });
  let id = 0;
  const call = (method: string, params: unknown) =>
    new Promise<{ result?: unknown; error?: unknown }>((res) => {
      const my = ++id;
      waiting.set(my, res);
      proc.stdin?.write(JSON.stringify({ jsonrpc: "2.0", id: my, method, params }) + "\n");
    });
  return {
    async init() {
      await call("initialize", { protocolVersion: "2025-06-18", capabilities: {}, clientInfo: { name: "e2e", version: "0" } });
      proc.stdin?.write(JSON.stringify({ jsonrpc: "2.0", method: "notifications/initialized" }) + "\n");
    },
    async tool(name: string, args: unknown): Promise<unknown> {
      const r = (await call("tools/call", { name, arguments: args })) as { result?: { content: { text: string }[]; isError?: boolean } };
      if (!r.result || r.result.isError) throw new Error(`MCP ${name} failed: ${JSON.stringify(r)}`);
      return JSON.parse(r.result.content[0]?.text ?? "null");
    },
  };
}

describe("Phase 4 end to end", { timeout: 120_000 }, () => {
  let root: string;
  let paths: CoachPaths;
  let coach: Coach;
  let page: ReturnType<typeof pageChannel>;
  let game: ReturnType<typeof installGame>;
  let mcp: ChildProcess;
  const shown: ViewerPayload[] = [];

  beforeAll(async () => {
    root = mkdtempSync(join(tmpdir(), "coach-e2e-"));
    paths = resolvePaths({ VAIM_COACH_HOME: join(root, "VaimCoach"), VAIM_DEMOS_DIR: join(root, "Demos") });
    mkdirSync(paths.demos, { recursive: true });
    await saveIdentity(paths, { meSubject: ME });

    const workerOut = join(root, "worker.mjs");
    await build({ entryPoints: [join(ROOT, "packages/replay/src/worker.ts")], bundle: true, platform: "node", format: "esm", outfile: workerOut, logLevel: "silent" });
    // Next to its package so the external DuckDB resolves from packages/mcp/node_modules (as in dist/).
    const mcpOut = join(ROOT, "packages/mcp/dist/e2e-server.mjs");
    await build({
      entryPoints: [join(ROOT, "packages/mcp/src/main.ts")], outfile: mcpOut, bundle: true, platform: "node", format: "esm",
      external: ["@duckdb/node-api"], logLevel: "silent",
      banner: { js: "import { createRequire as __cr } from 'node:module'; const require = __cr(import.meta.url);" },
    });

    game = installGame();
    page = pageChannel();
    coach = await startCoach({
      channel: page.channel,
      viewerWindow: { show: async (p) => void shown.push(p) },
      paths,
      log: quiet,
      minimaps: null,
      parser: null,
      workerUrl: pathToFileURL(workerOut),
      demosSettleMs: 50,
      loader: {
        // vrfkit stand-in: the marker files the analyzer checks, then a synthetic match.
        async exportTo(_file, outDir) {
          mkdirSync(outDir, { recursive: true });
          writeFileSync(join(outDir, "manifest.json"), "{}");
          writeFileSync(join(outDir, "gunfight_state.json"), "{}");
          return { status: "ok", exportDir: outDir, durationMs: 1 };
        },
        ingest: async () => standardMatch(),
      },
    });
    page.attach();
    await coach.controller.idle();

    mcp = spawn(process.execPath, [mcpOut], { env: { ...process.env, VAIM_COACH_HOME: paths.home, VAIM_DEMOS_DIR: paths.demos }, stdio: ["pipe", "pipe", "inherit"] });
  });

  afterAll(async () => {
    mcp?.kill();
    page?.detach();
    await coach?.stop();
    rmSync(join(ROOT, "packages/mcp/dist/e2e-server.mjs"), { force: true });
    rmSync(root, { recursive: true, force: true });
  });

  const badge = () => document.querySelector(".vc-badge")?.textContent ?? null;

  it("a .vrf dropped into Demos is analysed and the lobby badge shows 3", async () => {
    writeFileSync(join(paths.demos, "match1.vrf"), "fake replay bytes");
    const file = await waitFor(async () => {
      const f = (await coach.data.db.listReplays(1))[0];
      return f?.status === "done" ? f : null;
    }, 30_000, "analysis");
    expect(file.matchId).toBe(standardMatch().match_id);
    const state = await coach.controller.panelState();
    expect(state.unreviewed).toBe(3);
    expect(state.clips).toHaveLength(3);
    // one match is too few fights for a baseline of my own, so no "usual" is claimed; the match line has its fights
    expect(state.clips.map((c) => c.usual)).toEqual([null, null, null]);
    expect(state.lastReplay?.fights).toBeGreaterThan(0);
    expect(state.health).toBe("ok");
    await waitFor(() => badge() === "3", 5_000, "badge 3");
    // The Replays home gets the analysed match, through the same contract parse the bridge does.
    const list = await waitFor(() => page.delivered.findLast((m) => m.type === "matchList" && m.matches.some((x) => x.matchId === file.matchId)), 5_000, "matchList");
    expect(list.type === "matchList" && list.matches.find((x) => x.matchId === file.matchId)).toMatchObject({ status: "ready", mistakes: 3, unreviewed: 3 });
  });

  it("Watch opens the viewer at that clip", async () => {
    const [clip] = await coach.data.db.listClips({ status: "all", limit: 3 });
    page.sent.length = 0;
    await coach.controller.handle(PageToCoach.parse({ v: 1, id: "p-watch", type: "watchClip", clipId: clip?.id }));
    expect(shown.at(-1)?.startClipId).toBe(clip?.id);
    expect(shown.at(-1)?.clips.length).toBe(3);
  });

  it("Train this writes an AI · drill into openVaim and starts an AI · playlist", async () => {
    const [clip] = await coach.data.db.listClips({ status: "all", limit: 3 });
    const before = game?.studio.length ?? 0;
    const { playlist: pl } = await coach.controller.train(clip?.id ?? "");
    expect(pl).toBeTruthy();
    const playlists = JSON.parse(localStorage.getItem("es-playlists-v1") ?? "[]") as { id: string; name: string }[];
    expect(playlists.find((p) => p.id === pl)?.name).toBe(`AI · ${TRAIN_PLAYLIST}`);
    // standardMatch's top clip is a generated template (no lobby pre-aim drill to reuse).
    const created = await coach.data.db.listCreatedDrills();
    expect(created).toHaveLength(1);
    expect(game?.studio.length).toBe(before + 1);
    expect(game?.studio[0]?.name.startsWith("AI · ")).toBe(true);
    expect(game?.studio[0]?.code).toBe(created[0]?.code);
    expect(playlists.find((p) => p.id === pl)).toMatchObject({ items: [{ code: created[0]?.code }] });
    // A new drill: openVaim loads its lobby again first, then the adapter starts the playlist (hooks.test.ts).
    expect(sessionStorage.getItem("vaim-coach-start")).toBe(pl);
    expect((await coach.data.db.listUndoSnapshots()).length).toBeGreaterThan(0);
  });

  it("train_fight via MCP does what the Train this button does", async () => {
    const [clip] = await coach.data.db.listClips({ status: "all", limit: 3 });
    const client = mcpClient(mcp);
    await client.init();
    const out = (await client.tool("train_fight", { clipId: clip?.id })) as { status: string; id: string; drills: string[]; started: boolean };
    expect(out.status).toBe("applied");
    expect(out.drills).toHaveLength(1);
    const playlists = JSON.parse(localStorage.getItem("es-playlists-v1") ?? "[]") as { id: string; name: string; items: { code: string }[] }[];
    expect(playlists.find((p) => p.id === out.id)).toMatchObject({ name: `AI · ${TRAIN_PLAYLIST}`, items: [{ code: out.drills[0] }] });
  });

  it("create_warmup via MCP puts the warmup playlist in the openVaim lobby", async () => {
    const client = mcpClient(mcp);
    await client.init();
    const out = (await client.tool("create_warmup", {})) as { status: string; id: string; playlist: { name: string } };
    expect(out.status).toBe("applied");
    expect(out.playlist.name).toBe("AI · Warmup");
    const playlists = JSON.parse(localStorage.getItem("es-playlists-v1") ?? "[]") as { id: string; name: string; items: { code: string }[] }[];
    const warm = playlists.find((p) => p.id === out.id);
    expect(warm?.name).toBe("AI · Warmup");
    // Generated warmup drills were written first; the steps use the codes openVaim gave them.
    const studio = new Set(game?.studio.map((s) => s.code));
    const generated = (await coach.data.db.listCreatedDrills()).map((c) => c.drill.item.shareCode);
    expect(warm?.items.length).toBeGreaterThan(0);
    for (const s of warm?.items ?? []) expect(studio.has(s.code) && !generated.includes(s.code)).toBe(true);
    const summary = (await client.tool("get_profile_summary", {})) as { unreviewedClips: number };
    expect(summary.unreviewedClips).toBe(3);
  });

  it("mark reviewed from the viewer clears one from the badge", async () => {
    const [clip] = await coach.data.db.listClips({ status: "unreviewed", limit: 1 });
    await coach.viewer.markReviewed({ clipId: clip?.id, note: "sat left" });
    await waitFor(() => badge() === "2", 5_000, "badge 2");
  });

  it("Connect to Claude answers what to do when this build has no MCP bundle", async () => {
    expect(await coach.connectClaude()).toMatchObject({ ok: false, clients: [], message: expect.stringContaining("can't be connected to Claude") });
  });

  it("Update all triggers openVaim's own updater", async () => {
    await coach.controller.handle(PageToCoach.parse({ v: 1, id: "p-upd", type: "updateAll" }));
    await waitFor(() => (game?.desktop.updates.install.mock.calls.length ?? 0) > 0, 5_000, "updater install");
  });
});
