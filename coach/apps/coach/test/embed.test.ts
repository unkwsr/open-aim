/** Coach built into the game: the page channel, taking over from the separate Coach, and moved connections. */
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { BRIDGE_PROTOCOL, MCP_SERVER_NAME, type CoachToPage } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { startCoachData } from "../src/api/index.js";
import { writeApiInfo } from "../src/api/api-file.js";
import { connectAll, disconnectAll, refreshAi, mcpLaunch, type ClaudeConnectOptions } from "../src/app/claude-connect.js";
import { codexBlock } from "../src/app/codex-config.js";
import { EmbedChannel } from "../src/embed/page-channel.js";
import { closeOldCoach, parseUninstall, uninstallOldCoach, type RetireDeps } from "../src/embed/retire.js";
import { fakeServices, tempPaths } from "./t5-helpers.js";

const log = { debug() {}, info() {}, warn() {}, error() {} };
const undo: (() => void)[] = [];
afterEach(() => undo.splice(0).forEach((f) => f()));

describe("EmbedChannel", () => {
  const page = (m: object) => JSON.stringify({ v: BRIDGE_PROTOCOL, id: "p1", ...m });
  const hello = page({ type: "hello", adapterVersion: "1", openVaimVersion: null, url: "http://localhost:8000/aim" });

  it("is attached once the adapter says hello, answers requests with its ack, and lets go when the page leaves", async () => {
    const sent: CoachToPage[] = [];
    const c = new EmbedChannel(async (m) => (sent.push(m), true), log);
    const heard: string[] = [];
    c.onMessage((m) => void heard.push(m.type));
    await expect(c.request({ type: "requestDrills" })).rejects.toThrow(/not attached/);
    c.receive(hello);
    c.receive(page({ type: "features", features: { drillsRead: { ok: true, detail: "ok" } } }));
    expect([c.attached(), c.features()["drillsRead"]?.ok]).toEqual([true, true]);

    const ack = c.request({ type: "requestDrills" });
    c.receive(page({ type: "ack", id: sent[0]?.id, ok: true, error: null }));
    expect((await ack).ok).toBe(true);

    const lost = c.request({ type: "requestDrills" });
    c.pageGone();
    await expect(lost).rejects.toThrow(/left the page/);
    expect(c.attached()).toBe(false);
    expect(heard).toEqual(["hello", "features", "ack"]);
  });

  it("drops broken and oversized messages and reports a page without an adapter", async () => {
    const c = new EmbedChannel(async () => false, log);
    c.receive("{");
    c.receive(JSON.stringify({ x: "y".repeat(300_000) }));
    expect(c.attached()).toBe(false);
    c.receive(hello);
    expect(await c.post({ type: "setBadge", count: 1 })).toBe(0);
    await expect(c.request({ type: "requestDrills" })).rejects.toThrow(/adapter not loaded/);
  });
});

it("starts no replay while a round is played", async () => {
  const t = tempPaths();
  const data = await startCoachData({ services: fakeServices().services, paths: t.paths, log, analyzeWaitMs: 0, demosSettleMs: 20 });
  undo.push(t.cleanup);
  const file = join(t.paths.home, "a.vrf");
  writeFileSync(file, "replay");
  data.ops.hold(true);
  const { sha256 } = await data.ops.ingestFile(file);
  await new Promise((r) => setTimeout(r, 100));
  expect((await data.db.getFile(sha256))?.status).toBe("queued");
  data.ops.hold(false);
  await data.ops.idle();
  expect((await data.db.getFile(sha256))?.status).not.toBe("queued");
  data.ops.hold(true);
  await data.stop(); // never waits for a round
});

describe("the separate Coach", () => {
  const UNINSTALL = String.raw`"C:\Users\José\AppData\Local\Programs\coach\Uninstall vaim-coach.exe" /currentuser /S`;
  function pc(o: { running?: number[]; uninstall?: string } = {}) {
    const t = tempPaths();
    undo.push(t.cleanup);
    mkdirSync(t.paths.home, { recursive: true });
    writeFileSync(t.paths.launchJson, "{}");
    const running = new Set(o.running ?? []);
    const ran: string[][] = [];
    const killed: number[] = [];
    let installed = !!o.uninstall;
    const deps: RetireDeps = {
      run: async (file, args) => {
        ran.push([file, ...args]);
        if (file === "tasklist.exe") return running.size ? [...running].map((p) => `"vaim-coach.exe","${p}","Console","1","90,000 K"`).join("\r\n") : "INFO: No tasks are running";
        if (file === "powershell.exe") return installed ? `${o.uninstall}\r\n` : "";
        installed = false;
        return "";
      },
      kill: (pid) => (killed.push(pid), void running.delete(pid)),
      exists: (p) => (p.includes("Uninstall") ? installed : existsSync(p)),
      wait: async () => {},
    };
    const api = (pid: number) => writeApiInfo(t.paths.apiJson, { port: 5000, token: "x".repeat(64), pid, startedAt: 1, version: "0.1.0" });
    return { paths: t.paths, deps, ran, killed, api, running };
  }

  it("closes the app api.json names, never another program or the Claude connector", async () => {
    const p = pc({ running: [11, 12] });
    expect(await closeOldCoach(p.paths, log, p.deps)).toBe(false); // no api.json
    p.api(99); // that number belongs to some other program now
    expect(await closeOldCoach(p.paths, log, p.deps)).toBe(false);
    p.api(11);
    expect(await closeOldCoach(p.paths, log, p.deps)).toBe(true);
    expect(p.killed).toEqual([11]);
  });

  it("uninstalls it once nothing of it runs, and looks only once", async () => {
    const p = pc({ running: [12], uninstall: UNINSTALL });
    expect(await uninstallOldCoach(p.paths, log, p.deps)).toBe("waiting");
    p.running.clear();
    expect(await uninstallOldCoach(p.paths, log, p.deps)).toBe("removed");
    expect(p.ran.at(-1)).toEqual([String.raw`C:\Users\José\AppData\Local\Programs\coach\Uninstall vaim-coach.exe`, "/currentuser", "/S"]);
    expect(existsSync(p.paths.launchJson)).toBe(false);
    const before = p.ran.length;
    expect(await uninstallOldCoach(p.paths, log, p.deps)).toBe("none");
    expect(p.ran).toHaveLength(before);
  });

  it("runs only Coach's own uninstaller", async () => {
    expect(parseUninstall(UNINSTALL)?.args).toEqual(["/currentuser", "/S"]);
    for (const bad of [String.raw`"C:\x\Uninstall other.exe" /S`, "MsiExec.exe /X{1}", String.raw`"C:\x\Uninstall vaim-coach.exe" & del x`, '"Uninstall vaim-coach.exe"']) expect(parseUninstall(bad)).toBeNull();
    const p = pc({ uninstall: String.raw`"C:\x\Uninstall other.exe" /S` });
    expect(await uninstallOldCoach(p.paths, log, p.deps)).toBe("failed");
    expect(p.ran.every(([f]) => f === "tasklist.exe" || f === "powershell.exe")).toBe(true);
  });
});

describe("connections after the move", () => {
  const OLD = mcpLaunch(String.raw`C:\Users\x\AppData\Local\Programs\coach\vaim-coach.exe`, String.raw`C:\Users\x\AppData\Local\Programs\coach\resources\app.asar.unpacked\dist\mcp.mjs`);
  function pc() {
    const root = mkdtempSync(join(tmpdir(), "coach-embed-"));
    undo.push(() => rmSync(root, { recursive: true, force: true }));
    const claude = join(root, "Roaming", "Claude");
    const codex = join(root, "home", ".codex");
    for (const d of [claude, codex]) mkdirSync(d, { recursive: true });
    const script = join(root, "mcp.mjs");
    writeFileSync(script, "");
    const cli: string[][] = [];
    const o: ClaudeConnectOptions = {
      exe: String.raw`C:\Games\openVaim\openVaim.exe`, script, log, platform: "win32", home: join(root, "home"),
      env: { APPDATA: join(root, "Roaming"), LOCALAPPDATA: join(root, "Local"), PATH: "" },
      findClaude: () => "claude.exe",
      runCli: async (_f, args) => (cli.push(args), { code: 0, stdout: "", stderr: "" }),
    };
    return { o, cli, want: mcpLaunch(o.exe, script), desktop: join(claude, "claude_desktop_config.json"), codex: join(codex, "config.toml"), code: join(root, "home", ".claude.json") };
  }
  const servers = (f: string) => (JSON.parse(readFileSync(f, "utf8")) as { mcpServers: Record<string, unknown> }).mcpServers;

  it("points Claude Desktop, Claude Code and ChatGPT at the game, once", async () => {
    const p = pc();
    const other = { command: "npx", args: ["x"] };
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { other, [MCP_SERVER_NAME]: OLD } }));
    writeFileSync(p.code, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: { type: "stdio", ...OLD } } }));
    writeFileSync(p.codex, `model = "x"\n\n${codexBlock(OLD)}\n`);
    expect(await refreshAi(p.o)).toEqual(["claude-desktop", "claude-code", "codex"]);
    expect(servers(p.desktop)).toEqual({ other, [MCP_SERVER_NAME]: p.want });
    expect(p.cli.at(-1)).toContain(p.o.exe);
    expect(readFileSync(p.codex, "utf8")).toBe(`model = "x"\n\n${codexBlock(p.want)}\n`);
    writeFileSync(p.code, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: { type: "stdio", ...p.want } } }));
    expect(await refreshAi(p.o)).toEqual([]);
  });

  it("connects nothing that was not connected, and leaves a hand-made entry", async () => {
    const p = pc();
    const own = { command: "node", args: ["my-server.mjs"] };
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: own } }));
    writeFileSync(p.codex, 'model = "x"\n');
    expect(await refreshAi(p.o)).toEqual([]);
    expect(servers(p.desktop)).toEqual({ [MCP_SERVER_NAME]: own });
    expect(readFileSync(p.codex, "utf8")).toBe('model = "x"\n');
    expect(p.cli).toEqual([]);
  });

  it("also moves a separate Coach that ran from its source folder", async () => {
    const p = pc();
    const old = mcpLaunch(String.raw`C:\x\node_modules\electron\dist\electron.exe`, String.raw`C:\x\apps\coach\dist\mcp.mjs`);
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: old } }));
    writeFileSync(p.code, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: old } }));
    writeFileSync(p.codex, codexBlock(old));
    expect(await refreshAi(p.o, true)).toEqual(["claude-desktop", "claude-code", "codex"]);
    expect(servers(p.desktop)).toEqual({ [MCP_SERVER_NAME]: p.want });
  });

  it("a game from source leaves the entry of an installed game that is there, an installed game takes it", async () => {
    const p = pc();
    const dir = mkdtempSync(join(tmpdir(), "coach-game-"));
    undo.push(() => rmSync(dir, { recursive: true, force: true }));
    const other = mcpLaunch(join(dir, "openVaim.exe"), join(dir, "coach", "mcp.mjs"));
    mkdirSync(join(dir, "coach"));
    for (const f of [other.command, other.args[0] ?? ""]) writeFileSync(f, "");
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: other } }));
    expect(await refreshAi(p.o, true)).toEqual([]);
    expect(await refreshAi(p.o)).toEqual(["claude-desktop"]);
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: other } }));
    rmSync(other.command);
    expect(await refreshAi(p.o, true)).toEqual(["claude-desktop"]);
  });

  it("switching on connects every assistant there is, switching off removes only Coach", async () => {
    const p = pc();
    const other = { command: "npx", args: ["x"] };
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { other } }));
    writeFileSync(p.codex, 'model = "x"\n');
    const r = await connectAll(p.o);
    expect(r.ok).toBe(true);
    expect(r.message).toMatch(/^Connected to Claude and ChatGPT\. Restart them once, then ask: "What should I improve/);
    expect(servers(p.desktop)).toEqual({ other, [MCP_SERVER_NAME]: p.want });
    expect(readFileSync(p.codex, "utf8")).toContain(codexBlock(p.want));
    await disconnectAll(p.o);
    expect(servers(p.desktop)).toEqual({ other });
    expect(readFileSync(p.codex, "utf8")).toBe('model = "x"\n');
  });

  it("follows its own new versions, also in a game from source", async () => {
    const p = pc();
    const exe = p.o.script + ".exe";
    const dir = join(p.o.script, "..", "app", "0123456789abcdef");
    mkdirSync(dir, { recursive: true });
    for (const f of [exe, join(dir, "mcp.mjs")]) writeFileSync(f, "");
    writeFileSync(p.desktop, JSON.stringify({ mcpServers: { [MCP_SERVER_NAME]: mcpLaunch(exe, join(dir, "mcp.mjs")) } }));
    expect(await refreshAi(p.o, true)).toEqual([]); // another game's, and still there
    expect(await refreshAi({ ...p.o, exe }, true)).toEqual(["claude-desktop"]);
  });
});
