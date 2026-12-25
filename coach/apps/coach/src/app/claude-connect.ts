/**
 * "Connect to Claude": registers Coach's MCP server with the Claude apps on this PC, so the
 * user only has to ask Claude. The server is Coach's own exe run as plain Node (ELECTRON_RUN_AS_NODE=1) on the
 * bundled dist/mcp.mjs: no Node install, no repo checkout.
 *
 * - Claude Desktop: merges `mcpServers["vaim-coach"]` into every claude_desktop_config.json it finds
 *   (%APPDATA%\Claude, and the Microsoft Store/MSIX copy under %LOCALAPPDATA%\Packages\Claude_*\LocalCache\Roaming\Claude).
 *   Other servers and keys are kept, a one-time .bak is made before the first change, writes are atomic, and an
 *   unparseable file is reported, never overwritten.
 * - Claude Code: `claude mcp add --scope user` when the CLI is on PATH (status read from ~/.claude.json).
 * - ChatGPT (Settings → AI coach): the ChatGPT desktop app and the Codex CLI share `$CODEX_HOME/config.toml`
 *   (default ~/.codex); Coach writes its own `[mcp_servers.vaim-coach]` table there (codex-config.ts). ChatGPT in
 *   the browser can't start a local server: it needs OpenAI's Secure MCP Tunnel, which the user sets up from the
 *   command the Settings section shows (no install, no token from Coach).
 *
 * Electron-free and idempotent. Never throws: every failure is a client status plus a log line.
 */
import { execFile } from "node:child_process";
import { existsSync, readdirSync, statSync } from "node:fs";
import { copyFile, mkdir, readFile, rename, rm, writeFile } from "node:fs/promises";
import { homedir } from "node:os";
import { delimiter, dirname, join } from "node:path";
import {
  MCP_SERVER_NAME,
  type AiClient,
  type AiConnectResult,
  type AiConnectState,
  type AiConnectTarget,
  type ClaudeClient,
  type ClaudeClientStatus,
  type ClaudeConnectResult,
} from "@vaim-coach/contracts";
import type { Logger } from "../api/log.js";
import { codexConfigFile, codexConnected, codexHome, codexLaunch, editCodexConfig } from "./codex-config.js";

export const ASK_CLAUDE = "build me a drill for what I have to fix in my aim";
/** The example prompt the Settings section copies. */
export const ASK_AI = "What should I improve in my aim? Build me a drill for it.";
const CLI_TIMEOUT_MS = 20_000;
const BACKUP_SUFFIX = ".vaim-coach.bak";

export interface McpLaunch {
  /** Coach's exe (Electron), run as Node. */
  command: string;
  /** [absolute path of dist/mcp.mjs]. */
  args: string[];
  env: Record<string, string>;
}

export type RunCli = (file: string, args: string[], timeoutMs: number) => Promise<{ code: number | null; stdout: string; stderr: string }>;

export interface ClaudeConnectOptions {
  /** Coach's exe. */
  exe: string;
  /** The bundled MCP server (app.asar.unpacked/dist/mcp.mjs when installed). */
  script: string;
  log: Logger;
  /** Default process.env (APPDATA, LOCALAPPDATA, PATH, PATHEXT, CLAUDE_CONFIG_DIR). */
  env?: NodeJS.ProcessEnv;
  platform?: NodeJS.Platform;
  home?: string;
  /** The `claude` CLI, null when not installed. Default: searched on PATH. */
  findClaude?: () => string | null;
  /** The `codex` CLI, null when not installed. Default: searched on PATH. */
  findCodex?: () => string | null;
  runCli?: RunCli;
}

type ClientResult = ClaudeConnectResult["clients"][number];

export function mcpLaunch(exe: string, script: string): McpLaunch {
  return { command: exe, args: [script], env: { ELECTRON_RUN_AS_NODE: "1" } };
}

/** Claude Desktop's config folders that exist on this PC (each may or may not hold the file yet). */
export function claudeDesktopDirs(env: NodeJS.ProcessEnv = process.env, platform: NodeJS.Platform = process.platform, home = homedir()): string[] {
  const dirs: string[] = [];
  if (platform === "win32") {
    const appData = env["APPDATA"] ?? join(home, "AppData", "Roaming");
    const local = env["LOCALAPPDATA"] ?? join(home, "AppData", "Local");
    const roaming = join(appData, "Claude");
    if (isDir(roaming)) dirs.push(roaming);
    // Microsoft Store / MSIX install: the app reads a virtualized copy of %APPDATA%\Claude.
    const packages = join(local, "Packages");
    for (const name of safeList(packages)) {
      if (/^Claude_[a-z0-9]+$/i.test(name) && isDir(join(packages, name))) dirs.push(join(packages, name, "LocalCache", "Roaming", "Claude"));
    }
  } else if (platform === "darwin") {
    const d = join(home, "Library", "Application Support", "Claude");
    if (isDir(d)) dirs.push(d);
  } else {
    const d = join(env["XDG_CONFIG_HOME"] ?? join(home, ".config"), "Claude");
    if (isDir(d)) dirs.push(d);
  }
  return dirs;
}

function isDir(p: string): boolean {
  try {
    return statSync(p).isDirectory();
  } catch {
    return false;
  }
}
function safeList(p: string): string[] {
  try {
    return readdirSync(p);
  } catch {
    return [];
  }
}

const isObject = (v: unknown): v is Record<string, unknown> => typeof v === "object" && v !== null && !Array.isArray(v);

function sameLaunch(entry: unknown, want: McpLaunch): boolean {
  if (!isObject(entry)) return false;
  const { command, args, env } = entry;
  return command === want.command && JSON.stringify(args ?? []) === JSON.stringify(want.args) && JSON.stringify(env ?? {}) === JSON.stringify(want.env);
}

class BadConfig extends Error {}

/** Reads a JSON config as an object. Missing or empty: {}. Anything else unparseable: BadConfig (never overwritten). */
async function readJsonObject(file: string): Promise<{ data: Record<string, unknown>; existed: boolean }> {
  let raw: string;
  try {
    raw = await readFile(file, "utf8");
  } catch (e) {
    if ((e as NodeJS.ErrnoException).code === "ENOENT") return { data: {}, existed: false };
    throw e;
  }
  if (!raw.trim()) return { data: {}, existed: true };
  let data: unknown;
  try {
    data = JSON.parse(raw.replace(/^\uFEFF/, ""));
  } catch (e) {
    throw new BadConfig(`${file} is not valid JSON (${e instanceof Error ? e.message : String(e)})`);
  }
  if (!isObject(data)) throw new BadConfig(`${file} is not a JSON object`);
  if (data["mcpServers"] !== undefined && !isObject(data["mcpServers"])) throw new BadConfig(`${file}: "mcpServers" is not an object`);
  return { data, existed: true };
}

/** Temp file in the same folder, then rename: Claude never reads a half-written config. */
async function writeAtomic(file: string, data: unknown): Promise<void> {
  await mkdir(dirname(file), { recursive: true });
  const tmp = `${file}.${process.pid}.tmp`;
  await writeFile(tmp, JSON.stringify(data, null, 2) + "\n");
  try {
    await rename(tmp, file);
  } catch (e) {
    await rm(tmp, { force: true });
    throw e;
  }
}

/** One claude_desktop_config.json: add/update/remove our entry. */
async function editDesktopConfig(file: string, want: McpLaunch | null): Promise<ClaudeClientStatus> {
  const { data, existed } = await readJsonObject(file);
  const servers = isObject(data["mcpServers"]) ? data["mcpServers"] : {};
  const current = servers[MCP_SERVER_NAME];
  if (want === null) {
    if (current === undefined) return "already";
  } else if (sameLaunch(current, want)) return "already";

  const backup = file + BACKUP_SUFFIX;
  if (existed && !existsSync(backup)) await copyFile(file, backup);
  const next = Object.fromEntries(Object.entries(servers).filter(([k]) => k !== MCP_SERVER_NAME));
  if (want) next[MCP_SERVER_NAME] = { command: want.command, args: want.args, env: want.env };
  await writeAtomic(file, { ...data, mcpServers: next });
  return want === null ? "removed" : current === undefined ? "added" : "updated";
}

async function desktop(o: ClaudeConnectOptions, want: McpLaunch | null): Promise<ClientResult> {
  const dirs = claudeDesktopDirs(o.env ?? process.env, o.platform ?? process.platform, o.home ?? homedir());
  if (!dirs.length) return { client: "claude-desktop", status: "not_installed" };
  const statuses: ClaudeClientStatus[] = [];
  const errors: string[] = [];
  for (const dir of dirs) {
    const file = join(dir, "claude_desktop_config.json");
    try {
      const st = await editDesktopConfig(file, want);
      statuses.push(st);
      o.log.info("claude desktop config", { file, status: st });
    } catch (e) {
      const msg = e instanceof Error ? e.message : String(e);
      errors.push(msg);
      o.log.warn("claude desktop config failed", { file, error: msg });
    }
  }
  const rank: ClaudeClientStatus[] = ["updated", "added", "removed", "already"];
  const status = errors.length && !statuses.length ? "failed" : (rank.find((s) => statuses.includes(s)) ?? "already");
  return { client: "claude-desktop", status, ...(errors.length ? { detail: errors.join("; ").slice(0, 400) } : {}) };
}

/** `claude` on PATH: claude.exe (native install) or claude.cmd (npm) on Windows. */
export function findOnPath(name: string, env: NodeJS.ProcessEnv = process.env, platform: NodeJS.Platform = process.platform): string | null {
  const path = env["PATH"] ?? env["Path"] ?? "";
  const exts = platform === "win32" ? (env["PATHEXT"] ?? ".EXE;.CMD;.BAT").split(";").filter(Boolean) : [""];
  for (const dir of path.split(platform === "win32" ? ";" : delimiter)) {
    if (!dir) continue;
    for (const ext of exts) {
      const p = join(dir.replace(/^"|"$/g, ""), name + ext.toLowerCase());
      try {
        if (statSync(p).isFile()) return p;
      } catch {
        /* next */
      }
    }
  }
  return null;
}

/** Runs a CLI with a timeout. .cmd/.bat need cmd.exe; every argument is quoted (paths never hold quotes). */
export const runCli: RunCli = (file, args, timeoutMs) =>
  new Promise((resolve) => {
    const viaCmd = /\.(cmd|bat)$/i.test(file);
    if (viaCmd && [file, ...args].some((a) => /["%\r\n]/.test(a))) {
      resolve({ code: null, stdout: "", stderr: "a path holds a character cmd.exe can't pass safely" });
      return;
    }
    const [cmd, argv, extra] = viaCmd
      ? ["cmd.exe", ["/d", "/s", "/c", `"${[file, ...args].map((a) => `"${a}"`).join(" ")}"`], { windowsVerbatimArguments: true }]
      : [file, args, {}];
    execFile(cmd, argv, { timeout: timeoutMs, windowsHide: true, ...extra }, (err, stdout, stderr) => {
      const code = err ? (typeof err.code === "number" ? err.code : null) : 0;
      resolve({ code, stdout: String(stdout), stderr: String(stderr || (err && code === null ? err.message : "")) });
    });
  });

/** Our entry in Claude Code's user config (~/.claude.json, or $CLAUDE_CONFIG_DIR/.claude.json). undefined: none or unreadable. */
async function claudeCodeEntry(env: NodeJS.ProcessEnv, home: string): Promise<unknown> {
  const dir = env["CLAUDE_CONFIG_DIR"] ?? home;
  try {
    const { data } = await readJsonObject(join(dir, ".claude.json"));
    return isObject(data["mcpServers"]) ? data["mcpServers"][MCP_SERVER_NAME] : undefined;
  } catch {
    return undefined;
  }
}

async function code(o: ClaudeConnectOptions, want: McpLaunch | null): Promise<ClientResult> {
  const env = o.env ?? process.env;
  const cli = (o.findClaude ?? (() => findOnPath("claude", env, o.platform ?? process.platform)))();
  if (!cli) return { client: "claude-code", status: "not_installed" };
  const run = o.runCli ?? runCli;
  const current = await claudeCodeEntry(env, o.home ?? homedir());
  if (want && sameLaunch(current, want)) return { client: "claude-code", status: "already" };

  const remove = await run(cli, ["mcp", "remove", MCP_SERVER_NAME, "--scope", "user"], CLI_TIMEOUT_MS);
  o.log.info("claude mcp remove", { code: remove.code });
  if (!want) return { client: "claude-code", status: remove.code === 0 ? "removed" : "already" };

  const args = ["mcp", "add", "-e", ...Object.entries(want.env).map(([k, v]) => `${k}=${v}`), "--transport", "stdio", "--scope", "user", MCP_SERVER_NAME, "--", want.command, ...want.args];
  const add = await run(cli, args, CLI_TIMEOUT_MS);
  if (add.code !== 0) {
    const detail = (add.stderr || add.stdout || `exit ${add.code}`).trim().slice(0, 400);
    o.log.warn("claude mcp add failed", { code: add.code, detail });
    return { client: "claude-code", status: "failed", detail };
  }
  o.log.info("claude mcp add", { replaced: current !== undefined });
  return { client: "claude-code", status: current === undefined ? "added" : "updated" };
}

const NAMES: Record<ClaudeClient, string> = { "claude-desktop": "Claude Desktop", "claude-code": "Claude Code" };
const joinNames = (cs: ClientResult[]) => cs.map((c) => NAMES[c.client]).join(" and ");

function summary(clients: ClientResult[], connect: boolean): ClaudeConnectResult {
  const done = clients.filter((c) => (connect ? ["added", "updated", "already"] : ["removed", "already"]).includes(c.status));
  const failed = clients.filter((c) => c.status === "failed");
  const fail = failed.length ? ` Couldn't set up ${joinNames(failed)}: ${failed[0]?.detail ?? "see logs"}.` : "";
  let message: string;
  if (!connect) {
    message = done.length ? `Coach is disconnected from ${joinNames(done)}.${fail}` : failed.length ? fail.trim() : "No Claude app found, nothing to disconnect.";
  } else if (done.length) {
    const restart = done.some((c) => c.client === "claude-desktop") ? "Restart Claude" : "Start a new Claude Code session";
    message = `${joinNames(done)} connected. ${restart}, then ask: "${ASK_CLAUDE}".${fail}`;
  } else if (failed.length) {
    message = fail.trim();
  } else {
    message = "Claude isn't installed. Get Claude Desktop from claude.ai/download, open it once, then click Connect to Claude again.";
  }
  return { ok: done.length > 0, message: message.slice(0, 400), clients };
}

async function apply(o: ClaudeConnectOptions, want: McpLaunch | null): Promise<ClaudeConnectResult> {
  const settle = async (client: ClaudeClient, f: () => Promise<ClientResult>): Promise<ClientResult> => {
    try {
      return await f();
    } catch (e) {
      const detail = (e instanceof Error ? e.message : String(e)).slice(0, 400);
      o.log.error("claude connect failed", { client, error: detail });
      return { client, status: "failed", detail };
    }
  };
  const clients = [await settle("claude-desktop", () => desktop(o, want)), await settle("claude-code", () => code(o, want))];
  const result = summary(clients, want !== null);
  o.log.info(want ? "connect to claude" : "disconnect from claude", { ok: result.ok, clients: clients.map((c) => `${c.client}:${c.status}`) });
  return result;
}

/** Registers (or refreshes) Coach's MCP server in every Claude app found. Idempotent. */
export function connectClaude(o: ClaudeConnectOptions): Promise<ClaudeConnectResult> {
  if (!existsSync(o.script)) {
    o.log.error("connect to claude: MCP server missing", { script: o.script });
    return Promise.resolve({ ok: false, message: "Coach's Claude connector is missing from this install. Reinstall it, then try again.", clients: [] });
  }
  return apply(o, mcpLaunch(o.exe, o.script));
}

/** Removes Coach's MCP server from every Claude app found. Leaves everything else as it was. */
export function disconnectClaude(o: ClaudeConnectOptions): Promise<ClaudeConnectResult> {
  return apply(o, null);
}

// ── ChatGPT (Codex config) and the Settings "AI coach" section ─────────────

type AiClientResult = AiConnectResult["clients"][number];

/** Store/MSIX package folders of the ChatGPT desktop app: the current app ships as `OpenAI.Codex` (it bundles Codex),
 *  older builds as `OpenAI.ChatGPT-Desktop`. Publisher hash after the underscore. */
const CHATGPT_PACKAGE = /^OpenAI\.(Codex|ChatGPT-Desktop|ChatGPT)_[a-z0-9]+$/i;

/**
 * The ChatGPT desktop app's install folders, read-only (no side effects): the MSIX package's data folder under
 * %LOCALAPPDATA%\Packages, the installer's %LOCALAPPDATA%\Programs\ChatGPT, and the runtime folders the app keeps in
 * %LOCALAPPDATA%\OpenAI\Codex / %LOCALAPPDATA%\Programs\OpenAI\Codex. macOS: ChatGPT.app or Codex.app.
 */
export function chatgptDesktopInstalled(env: NodeJS.ProcessEnv = process.env, platform: NodeJS.Platform = process.platform, home = homedir()): boolean {
  if (platform === "win32") {
    const local = env["LOCALAPPDATA"] ?? join(home, "AppData", "Local");
    if ([join(local, "Programs", "ChatGPT"), join(local, "OpenAI", "Codex"), join(local, "Programs", "OpenAI", "Codex")].some(isDir)) return true;
    const packages = join(local, "Packages");
    return safeList(packages).some((name) => CHATGPT_PACKAGE.test(name) && isDir(join(packages, name)));
  }
  if (platform === "darwin") return ["ChatGPT.app", "Codex.app"].some((a) => isDir(join("/Applications", a)) || isDir(join(home, "Applications", a)));
  return false;
}

/**
 * ChatGPT desktop / Codex: there when Codex's home folder exists, `codex` is on PATH, or the ChatGPT desktop app is
 * installed. The desktop app, Codex CLI and IDE extension all read MCP servers from $CODEX_HOME/config.toml
 * (learn.chatgpt.com/docs/extend/mcp), so Connect creates that file with just our table when it is missing.
 */
function codexInstalled(o: ClaudeConnectOptions): boolean {
  const env = o.env ?? process.env;
  const home = o.home ?? homedir();
  const platform = o.platform ?? process.platform;
  return isDir(codexHome(env, home)) || chatgptDesktopInstalled(env, platform, home) || !!(o.findCodex ?? (() => findOnPath("codex", env, platform)))();
}

async function codex(o: ClaudeConnectOptions, want: McpLaunch | null): Promise<AiClientResult> {
  if (!codexInstalled(o)) return { client: "codex", status: "not_installed" };
  const file = codexConfigFile(o.env ?? process.env, o.home ?? homedir());
  try {
    const status = await editCodexConfig(file, want);
    o.log.info("codex config", { file, status });
    return { client: "codex", status };
  } catch (e) {
    const detail = (e instanceof Error ? e.message : String(e)).slice(0, 400);
    o.log.warn("codex config failed", { file, error: detail });
    return { client: "codex", status: "failed", detail };
  }
}

/** Settings "Connect Claude" / "Connect ChatGPT". Idempotent, never throws. */
export async function connectAi(o: ClaudeConnectOptions, target: AiConnectTarget): Promise<AiConnectResult> {
  if (target === "claude") return { target, ...(await connectClaude(o)) };
  if (!existsSync(o.script)) {
    o.log.error("connect to chatgpt: MCP server missing", { script: o.script });
    return { target, ok: false, message: "Coach's connector is missing from this install. Reinstall it, then try again.", clients: [] };
  }
  const c = await codex(o, mcpLaunch(o.exe, o.script));
  const ok = c.status === "added" || c.status === "updated" || c.status === "already";
  const message = ok
    ? `ChatGPT connected. Restart the ChatGPT app, then ask: "${ASK_AI}".`
    : c.status === "failed"
      ? `Couldn't set up ChatGPT: ${c.detail ?? "see logs"}.`
      : "The ChatGPT desktop app isn't installed on this PC. Install it (or the Codex CLI), then try again. ChatGPT in the browser: use the tunnel setup below.";
  o.log.info("connect to chatgpt", { ok, status: c.status });
  return { target, ok, message: message.slice(0, 400), clients: [c] };
}

/** The one switch: every assistant on this PC gets connected. Never throws. */
export async function connectAll(o: ClaudeConnectOptions): Promise<{ ok: boolean; message: string }> {
  const results = [await connectAi(o, "claude"), await connectAi(o, "chatgpt")];
  const names = results.filter((r) => r.ok).map((r) => (r.target === "claude" ? "Claude" : "ChatGPT"));
  const failed = results.find((r) => r.clients.some((c) => c.status === "failed"));
  if (names.length) return { ok: true, message: `Connected to ${names.join(" and ")}. Restart ${names.length > 1 ? "them" : names[0]} once, then ask: "${ASK_AI}"` };
  if (failed) return { ok: false, message: failed.message };
  return { ok: false, message: "It's on, but neither Claude nor ChatGPT is installed on this PC. Install one of the desktop apps, open it once, then connect it below." };
}

/** Switched off: no assistant starts Coach's server any more. Everything else in their settings stays. Never throws. */
export async function disconnectAll(o: ClaudeConnectOptions): Promise<void> {
  await disconnectClaude(o);
  if (codexInstalled(o)) await codex(o, null);
}

/** An entry Coach wrote for a Coach in the game: openVaim.exe, or any Electron on the downloaded script. */
const builtIn = (command: string, script: string) => /(^|[\\/])(openVaim|AimTrainer)\.exe$/i.test(command) || /[\\/]app[\\/][0-9a-f]{16}[\\/]mcp\.mjs$/i.test(script);
/** … and for the separate Coach: its exe, or its dist/mcp.mjs when it ran from its source folder. */
const separate = (command: string, script: string) => /(^|[\\/])vaim-coach\.exe$/i.test(command) || /[\\/]dist[\\/]mcp\.mjs$/i.test(script);

/**
 * After an update or a moved game folder: assistants that are already connected get the current path. Never connects one
 * that was not, and leaves an entry the user changed by hand. `polite` (a game that runs from its source folder) also
 * leaves the entry of another game that is still there. Never throws.
 */
export async function refreshAi(o: ClaudeConnectOptions, polite = false): Promise<AiClient[]> {
  if (!existsSync(o.script)) return [];
  const env = o.env ?? process.env;
  const home = o.home ?? homedir();
  const want = mcpLaunch(o.exe, o.script);
  const stale = (entry: unknown) => {
    if (!isObject(entry) || sameLaunch(entry, want)) return false;
    const { command, args } = entry;
    const script: unknown = Array.isArray(args) ? args[0] : "";
    if (typeof command !== "string" || typeof script !== "string") return false;
    if (separate(command, script)) return true;
    return builtIn(command, script) && !(polite && command !== want.command && existsSync(command) && existsSync(script));
  };
  const moved: AiClient[] = [];
  const attempt = async (client: AiClient, f: () => Promise<boolean>) => {
    try {
      if (await f()) moved.push(client);
    } catch (e) {
      o.log.warn("connection not refreshed", { client, error: String(e).slice(0, 300) });
    }
  };
  for (const dir of claudeDesktopDirs(env, o.platform ?? process.platform, home)) {
    await attempt("claude-desktop", async () => {
      const file = join(dir, "claude_desktop_config.json");
      const servers = (await readJsonObject(file)).data["mcpServers"];
      return isObject(servers) && stale(servers[MCP_SERVER_NAME]) && (await editDesktopConfig(file, want)) === "updated";
    });
  }
  await attempt("claude-code", async () => stale(await claudeCodeEntry(env, home)) && (await code(o, want)).status === "updated");
  await attempt("codex", async () => {
    const file = codexConfigFile(env, home);
    return stale(await codexLaunch(file)) && (await editCodexConfig(file, want)) === "updated";
  });
  if (moved.length) o.log.info("connections moved to this Coach", { clients: moved });
  return moved;
}

/** What the Settings section shows: which assistants are installed and connected. Reads only, never writes. */
export async function aiConnectState(o: ClaudeConnectOptions): Promise<AiConnectState> {
  const env = o.env ?? process.env;
  const home = o.home ?? homedir();
  const want = existsSync(o.script) ? mcpLaunch(o.exe, o.script) : null;
  const matches = (entry: unknown) => (want ? sameLaunch(entry, want) : isObject(entry));
  const row = async (client: AiClient, installed: () => boolean, connected: () => Promise<boolean>) => {
    try {
      const inst = installed();
      return { client, installed: inst, connected: inst && (await connected()) };
    } catch {
      return { client, installed: false, connected: false };
    }
  };
  const dirs = claudeDesktopDirs(env, o.platform ?? process.platform, home);
  const clients = [
    await row("claude-desktop", () => dirs.length > 0, async () => {
      for (const dir of dirs) {
        const entry = await readJsonObject(join(dir, "claude_desktop_config.json")).then((r) => (isObject(r.data["mcpServers"]) ? r.data["mcpServers"][MCP_SERVER_NAME] : undefined), () => undefined);
        if (matches(entry)) return true;
      }
      return false;
    }),
    await row("claude-code", () => !!(o.findClaude ?? (() => findOnPath("claude", env, o.platform ?? process.platform)))(), async () => matches(await claudeCodeEntry(env, home))),
    await row("codex", () => codexInstalled(o), () => codexConnected(codexConfigFile(env, home), want)),
  ];
  return { clients, command: want, ask: ASK_AI };
}
