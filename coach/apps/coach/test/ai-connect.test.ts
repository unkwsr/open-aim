import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { AiConnectResult, AiConnectState, CoachToPage } from "@vaim-coach/contracts";
import { afterEach, describe, expect, it } from "vitest";
import { aiConnectState, chatgptDesktopInstalled, connectAi, type ClaudeConnectOptions } from "../src/app/claude-connect.js";
import { codexBlock, editCodexConfig, scanToml } from "../src/app/codex-config.js";

const roots: string[] = [];
afterEach(() => roots.splice(0).forEach((r) => rmSync(r, { recursive: true, force: true })));

/** A fake Windows user with Coach installed; Codex home under ~/.codex unless CODEX_HOME is given. */
function pc(env: Record<string, string> = {}) {
  const root = mkdtempSync(join(tmpdir(), "ai-connect-"));
  roots.push(root);
  const home = join(root, "home");
  const appData = join(root, "Roaming");
  const local = join(root, "Local");
  for (const d of [home, appData, local]) mkdirSync(d, { recursive: true });
  const script = join(root, "Coach", "resources", "app.asar.unpacked", "dist", "mcp.mjs");
  mkdirSync(join(script, ".."), { recursive: true });
  writeFileSync(script, "// mcp");
  const exe = join(root, "Coach", "vaim-coach.exe");
  const opts = (o: Partial<ClaudeConnectOptions> = {}): ClaudeConnectOptions => ({
    exe, script, platform: "win32", home,
    env: { APPDATA: appData, LOCALAPPDATA: local, PATH: "", ...env },
    log: { info: () => undefined, warn: () => undefined, error: () => undefined },
    findClaude: () => null, findCodex: () => null,
    ...o,
  });
  const codexDir = env["CODEX_HOME"] ?? join(home, ".codex");
  return { root, home, appData, exe, script, opts, codexDir, toml: join(codexDir, "config.toml") };
}

const launch = { command: "C:\\Coach\\vaim-coach.exe", args: ["C:\\Coach\\mcp.mjs"], env: { ELECTRON_RUN_AS_NODE: "1" } };

describe("Codex config.toml (ChatGPT desktop / Codex CLI)", () => {
  it("writes a new file with only our table, in valid TOML with Windows paths escaped", async () => {
    const dir = mkdtempSync(join(tmpdir(), "codex-"));
    roots.push(dir);
    const file = join(dir, "config.toml");
    expect(await editCodexConfig(file, launch)).toBe("added");
    const text = readFileSync(file, "utf8");
    expect(text).toBe(
      '[mcp_servers.vaim-coach]\ncommand = "C:\\\\Coach\\\\vaim-coach.exe"\nargs = ["C:\\\\Coach\\\\mcp.mjs"]\nenv = { ELECTRON_RUN_AS_NODE = "1" }\n',
    );
    expect(await editCodexConfig(file, launch)).toBe("already");
    expect(readdirSync(dir)).toEqual(["config.toml"]); // no backup of a file that didn't exist, no temp left
  });

  it("keeps other servers, settings, comments and CRLF; updates in place; removes cleanly; backs up once", async () => {
    const dir = mkdtempSync(join(tmpdir(), "codex-"));
    roots.push(dir);
    const file = join(dir, "config.toml");
    const original = [
      'model = "gpt-5"',
      "# my servers",
      "[mcp_servers.context7]",
      'command = "npx"',
      'args = [',
      '  "-y",',
      '  "@upstash/context7-mcp",',
      "]",
      "",
      "[mcp_servers.context7.env]",
      'MY_ENV_VAR = """multi',
      'line [not a table]"""',
      "",
      "[profiles.fast]",
      "model = 'gpt-5-mini'",
      "",
    ].join("\r\n");
    writeFileSync(file, original);
    expect(await editCodexConfig(file, launch)).toBe("added");
    const added = readFileSync(file, "utf8");
    expect(added.startsWith(original.trimEnd() + "\r\n\r\n[mcp_servers.vaim-coach]\r\n")).toBe(true);
    expect(readFileSync(file + ".vaim-coach.bak", "utf8")).toBe(original);

    // Moved install: our table changes in place, the rest stays byte for byte, the first backup is kept.
    writeFileSync(file, added + "\r\n[tui]\r\nnotifications = true\r\n");
    const moved = { ...launch, args: ["D:\\Coach\\mcp.mjs"] };
    expect(await editCodexConfig(file, moved)).toBe("updated");
    const updated = readFileSync(file, "utf8");
    expect(updated).toContain('args = ["D:\\\\Coach\\\\mcp.mjs"]');
    expect(updated).not.toContain("C:\\\\Coach\\\\mcp.mjs");
    expect(updated.endsWith("\r\n[tui]\r\nnotifications = true\r\n")).toBe(true);
    expect(readFileSync(file + ".vaim-coach.bak", "utf8")).toBe(original);
    expect(() => scanToml(updated)).not.toThrow();

    expect(await editCodexConfig(file, null)).toBe("removed");
    expect(readFileSync(file, "utf8")).toBe(original.trimEnd() + "\r\n\r\n[tui]\r\nnotifications = true\r\n");
    expect(await editCodexConfig(file, null)).toBe("already");
  });

  it("an existing table of ours with a sub-table is replaced whole", async () => {
    const dir = mkdtempSync(join(tmpdir(), "codex-"));
    roots.push(dir);
    const file = join(dir, "config.toml");
    writeFileSync(file, '[mcp_servers."vaim-coach"]\ncommand = "old.exe"\n\n[mcp_servers.vaim-coach.env]\nX = "1"\n\n[other]\na = 1\n');
    expect(await editCodexConfig(file, launch)).toBe("updated");
    expect(readFileSync(file, "utf8")).toBe(`${codexBlock(launch)}\n\n[other]\na = 1\n`);
  });

  it("never overwrites a file it can't read as TOML, or our server written inline", async () => {
    const dir = mkdtempSync(join(tmpdir(), "codex-"));
    roots.push(dir);
    const file = join(dir, "config.toml");
    for (const bad of ['model = "unterminated\n', "this is not toml\n", "[mcp_servers\nx = 1\n", 'a = [1, 2\n', '[mcp_servers]\nvaim-coach = { command = "x" }\n', 'mcp_servers.vaim-coach.command = "x"\n']) {
      writeFileSync(file, bad);
      await expect(editCodexConfig(file, launch)).rejects.toThrow();
      expect(readFileSync(file, "utf8")).toBe(bad);
    }
    expect(readdirSync(dir)).toEqual(["config.toml"]);
  });
});

describe("Settings AI coach: connectAi and aiConnectState", () => {
  it("ChatGPT: not installed without a Codex home or CLI, and nothing is written", async () => {
    const p = pc();
    const r = AiConnectResult.parse(await connectAi(p.opts(), "chatgpt"));
    expect(r).toMatchObject({ target: "chatgpt", ok: false, clients: [{ client: "codex", status: "not_installed" }] });
    expect(r.message).toMatch(/tunnel/);
    expect(() => readdirSync(p.codexDir)).toThrow();
  });

  it("ChatGPT: writes $CODEX_HOME/config.toml and the state shows it connected", async () => {
    const p = pc({ CODEX_HOME: "" });
    const codexHome = join(p.root, "codexhome");
    mkdirSync(codexHome);
    const o = p.opts({ env: { PATH: "", CODEX_HOME: codexHome } });
    const before = AiConnectState.parse(await aiConnectState(o));
    expect(before.clients.find((c) => c.client === "codex")).toEqual({ client: "codex", installed: true, connected: false });
    const r = AiConnectResult.parse(await connectAi(o, "chatgpt"));
    expect(r).toMatchObject({ ok: true, clients: [{ client: "codex", status: "added" }] });
    expect(r.message).toMatch(/^ChatGPT connected\. Restart the ChatGPT app, then ask: ".*drill.*"\.$/);
    expect(readFileSync(join(codexHome, "config.toml"), "utf8")).toContain(`command = ${JSON.stringify(p.exe)}`);
    const after = AiConnectState.parse(await aiConnectState(o));
    expect(after.clients).toEqual([
      { client: "claude-desktop", installed: false, connected: false },
      { client: "claude-code", installed: false, connected: false },
      { client: "codex", installed: true, connected: true },
    ]);
    expect(after.command).toEqual({ command: p.exe, args: [p.script], env: { ELECTRON_RUN_AS_NODE: "1" } });
  });

  it("ChatGPT: a found codex CLI counts as installed (~/.codex is created)", async () => {
    const p = pc();
    const r = await connectAi(p.opts({ findCodex: () => "C:\\bin\\codex.exe" }), "chatgpt");
    expect(r.clients[0]?.status).toBe("added");
    expect(readFileSync(p.toml, "utf8")).toContain("[mcp_servers.vaim-coach]");
  });

  it("ChatGPT: the Windows desktop app (Store package or installer folder) counts as installed; Connect creates ~/.codex/config.toml with only our table", async () => {
    for (const where of [["Packages", "OpenAI.Codex_2p2nqsd0c76g0"], ["Packages", "OpenAI.ChatGPT-Desktop_2p2nqsd0c76g0"], ["Programs", "ChatGPT"], ["OpenAI", "Codex"]] as const) {
      const p = pc();
      const local = join(p.root, "Local");
      const o = p.opts();
      expect(chatgptDesktopInstalled(o.env, "win32", p.home)).toBe(false);
      mkdirSync(join(local, ...where), { recursive: true });
      expect(chatgptDesktopInstalled(o.env, "win32", p.home)).toBe(true);
      expect(readdirSync(p.home)).toEqual([]); // detection has no side effects
      expect((await aiConnectState(o)).clients[2]).toEqual({ client: "codex", installed: true, connected: false });
      expect(readdirSync(p.home)).toEqual([]);
      const r = AiConnectResult.parse(await connectAi(o, "chatgpt"));
      expect(r).toMatchObject({ ok: true, clients: [{ client: "codex", status: "added" }] });
      expect(readFileSync(p.toml, "utf8")).toBe(`${codexBlock({ command: p.exe, args: [p.script], env: { ELECTRON_RUN_AS_NODE: "1" } })}\n`);
    }
    // look-alikes don't count
    const p = pc();
    mkdirSync(join(p.root, "Local", "Packages", "OpenAI.Something_abc"), { recursive: true });
    mkdirSync(join(p.root, "Local", "Packages", "NotOpenAI.Codex_abc"), { recursive: true });
    expect(chatgptDesktopInstalled(p.opts().env, "win32", p.home)).toBe(false);
  });

  it("ChatGPT: an unparseable config is a failed client with a reason, untouched", async () => {
    const p = pc();
    mkdirSync(p.codexDir);
    writeFileSync(p.toml, "garbage here\n");
    const r = AiConnectResult.parse(await connectAi(p.opts(), "chatgpt"));
    expect(r).toMatchObject({ ok: false, clients: [{ client: "codex", status: "failed" }] });
    expect(r.message).toMatch(/^Couldn't set up ChatGPT/);
    expect(readFileSync(p.toml, "utf8")).toBe("garbage here\n");
    expect((await aiConnectState(p.opts())).clients[2]).toEqual({ client: "codex", installed: true, connected: false });
  });

  it("Claude keeps its behaviour, tagged with the target; state reads Claude Desktop without writing", async () => {
    const p = pc();
    const dir = join(p.appData, "Claude");
    mkdirSync(dir);
    const s0 = await aiConnectState(p.opts());
    expect(s0.clients[0]).toEqual({ client: "claude-desktop", installed: true, connected: false });
    expect(readdirSync(dir)).toEqual([]); // status checks have no side effects
    const r = AiConnectResult.parse(await connectAi(p.opts(), "claude"));
    expect(r).toMatchObject({ target: "claude", ok: true, clients: [{ client: "claude-desktop", status: "added" }, { client: "claude-code", status: "not_installed" }] });
    expect((await aiConnectState(p.opts())).clients[0]).toEqual({ client: "claude-desktop", installed: true, connected: true });
  });

  it("without the bundled server: no command in the state, connect says to reinstall", async () => {
    const p = pc();
    rmSync(p.script);
    const s = AiConnectState.parse(await aiConnectState(p.opts()));
    expect(s.command).toBeNull();
    expect(s.ask).toMatch(/drill/);
    expect((await connectAi(p.opts(), "chatgpt")).ok).toBe(false);
  });
});

describe("controller: settingsOpened / connectAi", () => {
  it("answers settingsOpened with connectState, and connectAi with a connect then a fresh connectState", async () => {
    const { CoachController } = await import("../src/app/controller.js");
    const posted: unknown[] = [];
    const connected: string[] = [];
    let n = 0;
    const state = () => AiConnectState.parse({ clients: [{ client: "codex", installed: true, connected: n > 0 }], command: null, ask: "ask" });
    const log = { info: () => undefined, warn: () => undefined, error: () => undefined };
    const c = new CoachController({
      channel: { attached: () => true, features: () => ({}), post: async (b: unknown) => posted.push(b), request: async () => { throw new Error("no"); }, onMessage: () => () => undefined },
      data: {} as never, services: {} as never, viewer: { close: () => undefined } as never, log,
      ai: {
        state: async () => state(),
        connect: async (target) => { connected.push(target); n++; return { target, ok: true, message: "ok", clients: [{ client: "codex", status: "added" }] }; },
      },
    } as ConstructorParameters<typeof CoachController>[0]);
    const env = { v: 1 as const, id: "p1" };
    await c.handle({ ...env, type: "settingsOpened" } as never);
    await c.handle({ v: 1, id: "p-connect", type: "connectAi", target: "chatgpt" } as never);
    expect(connected).toEqual(["chatgpt"]);
    expect(posted).toEqual([
      { type: "connectState", state: { clients: [{ client: "codex", installed: true, connected: false }], command: null, ask: "ask" } },
      { type: "connectResult", requestId: "p-connect", result: { target: "chatgpt", ok: true, message: "ok", clients: [{ client: "codex", status: "added" }] } },
      { type: "connectState", state: { clients: [{ client: "codex", installed: true, connected: true }], command: null, ask: "ask" } },
    ]);
    for (const p of posted) CoachToPage.parse({ v: 1, id: "x", ...(p as object) });
    // nothing is pushed during a round
    await c.handle({ ...env, type: "pointerLock", locked: true } as never);
    await c.handle({ ...env, type: "settingsOpened" } as never);
    await c.handle({ ...env, type: "connectAi", target: "claude" } as never);
    expect(connected).toEqual(["chatgpt", "claude"]);
    expect(posted).toHaveLength(3);
  });
});
