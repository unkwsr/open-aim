import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { ClaudeConnectResult } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { claudeDesktopDirs, connectClaude, disconnectClaude, type ClaudeConnectOptions } from "../src/app/claude-connect.js";
import { findOnPath, type RunCli } from "../src/app/claude-connect.js";

const roots: string[] = [];
afterEach(() => roots.splice(0).forEach((r) => rmSync(r, { recursive: true, force: true })));

/** A fake Windows user: %APPDATA%, %LOCALAPPDATA% and home under one temp root. */
function pc() {
  const root = mkdtempSync(join(tmpdir(), "claude-connect-"));
  roots.push(root);
  const appData = join(root, "Roaming");
  const local = join(root, "Local");
  const home = join(root, "home");
  for (const d of [appData, local, home]) mkdirSync(d, { recursive: true });
  const script = join(root, "Coach", "resources", "app.asar.unpacked", "dist", "mcp.mjs");
  mkdirSync(join(script, ".."), { recursive: true });
  writeFileSync(script, "// mcp");
  const exe = join(root, "Coach", "vaim-coach.exe");
  const logs: string[] = [];
  const cli: string[][] = [];
  const opts = (o: Partial<ClaudeConnectOptions> = {}): ClaudeConnectOptions => ({
    exe,
    script,
    platform: "win32",
    home,
    env: { APPDATA: appData, LOCALAPPDATA: local, PATH: "" },
    log: { info: (m) => void logs.push(m), warn: (m) => void logs.push(`warn ${m}`), error: (m) => void logs.push(`error ${m}`) },
    findClaude: () => null,
    ...o,
  });
  const fakeCli = (code = 0): RunCli => async (_f, args) => {
    cli.push(args);
    return { code, stdout: "", stderr: code ? "boom" : "" };
  };
  return { root, appData, local, home, script, exe, logs, cli, opts, fakeCli };
}

const desktopFile = (dir: string) => join(dir, "claude_desktop_config.json");
const read = (f: string) => JSON.parse(readFileSync(f, "utf8")) as { mcpServers?: Record<string, unknown>; [k: string]: unknown };

describe("Connect to Claude: Claude Desktop", () => {
  it("adds the server, keeps the user's other servers and keys, backs up once, and is idempotent", async () => {
    const p = pc();
    const dir = join(p.appData, "Claude");
    mkdirSync(dir);
    const original = { globalShortcut: "Ctrl+Space", mcpServers: { other: { command: "npx", args: ["x"] } } };
    writeFileSync(desktopFile(dir), JSON.stringify(original));

    const r = ClaudeConnectResult.parse(await connectClaude(p.opts()));
    expect(r.ok).toBe(true);
    expect(r.clients).toEqual([{ client: "claude-desktop", status: "added" }, { client: "claude-code", status: "not_installed" }]);
    expect(r.message).toMatch(/^Claude Desktop connected\. Restart Claude, then ask: ".*drill.*aim"\.$/);
    const cfg = read(desktopFile(dir));
    expect(cfg.globalShortcut).toBe("Ctrl+Space");
    expect(cfg.mcpServers).toEqual({
      other: { command: "npx", args: ["x"] },
      "vaim-coach": { command: p.exe, args: [p.script], env: { ELECTRON_RUN_AS_NODE: "1" } },
    });
    expect(read(desktopFile(dir) + ".vaim-coach.bak")).toEqual(original);
    expect(readdirSync(dir).filter((f) => f.endsWith(".tmp"))).toEqual([]);

    expect((await connectClaude(p.opts())).clients[0]?.status).toBe("already");

    // Coach moved (reinstall elsewhere): the entry is updated, the first backup is kept.
    const moved = join(p.root, "Coach2", "mcp.mjs");
    mkdirSync(join(moved, ".."), { recursive: true });
    writeFileSync(moved, "");
    expect((await connectClaude(p.opts({ script: moved }))).clients[0]?.status).toBe("updated");
    expect((read(desktopFile(dir)).mcpServers?.["vaim-coach"] as { args: string[] }).args).toEqual([moved]);
    expect(read(desktopFile(dir) + ".vaim-coach.bak")).toEqual(original);
  });

  it("writes the Microsoft Store (MSIX) copy too, creating its folder", async () => {
    const p = pc();
    mkdirSync(join(p.local, "Packages", "Claude_pzs8sxrjxfjjc"), { recursive: true });
    mkdirSync(join(p.local, "Packages", "SomethingElse_1"), { recursive: true });
    const msix = join(p.local, "Packages", "Claude_pzs8sxrjxfjjc", "LocalCache", "Roaming", "Claude");
    expect(claudeDesktopDirs({ APPDATA: p.appData, LOCALAPPDATA: p.local }, "win32", p.home)).toEqual([msix]);

    const r = await connectClaude(p.opts());
    expect(r.clients[0]).toEqual({ client: "claude-desktop", status: "added" });
    expect(read(desktopFile(msix)).mcpServers?.["vaim-coach"]).toMatchObject({ command: p.exe });
    expect(existsSync(desktopFile(msix) + ".vaim-coach.bak")).toBe(false); // nothing to back up
  });

  it("refuses to overwrite a config it can't parse, and says so", async () => {
    const p = pc();
    const dir = join(p.appData, "Claude");
    mkdirSync(dir);
    writeFileSync(desktopFile(dir), "{ broken,");
    const r = await connectClaude(p.opts());
    expect(r.ok).toBe(false);
    expect(r.clients[0]).toMatchObject({ client: "claude-desktop", status: "failed", detail: expect.stringContaining("not valid JSON") });
    expect(r.message).toMatch(/Couldn't set up Claude Desktop/);
    expect(readFileSync(desktopFile(dir), "utf8")).toBe("{ broken,");
    expect(p.logs).toContain("warn claude desktop config failed");
  });

  it("disconnects without touching anything else", async () => {
    const p = pc();
    const dir = join(p.appData, "Claude");
    mkdirSync(dir);
    writeFileSync(desktopFile(dir), JSON.stringify({ mcpServers: { other: { command: "x" } } }));
    await connectClaude(p.opts());
    const r = await disconnectClaude(p.opts());
    expect(r).toMatchObject({ ok: true, message: expect.stringMatching(/^Coach is disconnected from Claude Desktop/) });
    expect(read(desktopFile(dir))).toEqual({ mcpServers: { other: { command: "x" } } });
    expect((await disconnectClaude(p.opts())).clients[0]?.status).toBe("already");
  });

  it("says how to get Claude when no Claude app is installed", async () => {
    const p = pc();
    const r = await connectClaude(p.opts());
    expect(r).toMatchObject({ ok: false, message: expect.stringContaining("claude.ai/download") });
    expect(r.clients.map((c) => c.status)).toEqual(["not_installed", "not_installed"]);
  });

  it("does nothing when the bundled MCP server is missing", async () => {
    const p = pc();
    mkdirSync(join(p.appData, "Claude"));
    const r = await connectClaude(p.opts({ script: join(p.root, "nope.mjs") }));
    expect(r).toMatchObject({ ok: false, clients: [] });
    expect(existsSync(desktopFile(join(p.appData, "Claude")))).toBe(false);
  });
});

describe("Connect to Claude: Claude Code", () => {
  it("registers at user scope with the CLI, replacing an old entry", async () => {
    const p = pc();
    const r = await connectClaude(p.opts({ findClaude: () => "C:/bin/claude.exe", runCli: p.fakeCli() }));
    expect(r.clients[1]).toEqual({ client: "claude-code", status: "added" });
    expect(r.message).toMatch(/^Claude Code connected\. Start a new Claude Code session/);
    expect(p.cli).toEqual([
      ["mcp", "remove", "vaim-coach", "--scope", "user"],
      ["mcp", "add", "-e", "ELECTRON_RUN_AS_NODE=1", "--transport", "stdio", "--scope", "user", "vaim-coach", "--", p.exe, p.script],
    ]);
  });

  it("skips the CLI when ~/.claude.json already has the same entry, updates a different one", async () => {
    const p = pc();
    const entry = { type: "stdio", command: p.exe, args: [p.script], env: { ELECTRON_RUN_AS_NODE: "1" } };
    writeFileSync(join(p.home, ".claude.json"), JSON.stringify({ mcpServers: { "vaim-coach": entry } }));
    const o = p.opts({ findClaude: () => "claude", runCli: p.fakeCli() });
    expect((await connectClaude(o)).clients[1]?.status).toBe("already");
    expect(p.cli).toEqual([]);

    writeFileSync(join(p.home, ".claude.json"), JSON.stringify({ mcpServers: { "vaim-coach": { ...entry, args: ["old.mjs"] } } }));
    expect((await connectClaude(o)).clients[1]?.status).toBe("updated");
  });

  it("reports a failing CLI without failing Claude Desktop", async () => {
    const p = pc();
    mkdirSync(join(p.appData, "Claude"));
    const r = await connectClaude(p.opts({ findClaude: () => "claude", runCli: p.fakeCli(1) }));
    expect(r.ok).toBe(true);
    expect(r.clients).toEqual([
      { client: "claude-desktop", status: "added" },
      { client: "claude-code", status: "failed", detail: "boom" },
    ]);
    expect(r.message).toMatch(/Claude Desktop connected.*Couldn't set up Claude Code: boom\./);
  });

  it("finds claude.exe or claude.cmd on a Windows PATH", () => {
    const p = pc();
    const bin = join(p.root, "bin");
    mkdirSync(bin);
    expect(findOnPath("claude", { PATH: bin, PATHEXT: ".EXE;.CMD" }, "win32")).toBeNull();
    writeFileSync(join(bin, "claude.cmd"), "");
    expect(findOnPath("claude", { PATH: `C:\\nowhere;${bin}`, PATHEXT: ".EXE;.CMD" }, "win32")).toBe(join(bin, "claude.cmd"));
  });
});
