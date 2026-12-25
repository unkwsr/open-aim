/**
 * ChatGPT's desktop app and the Codex CLI share one MCP config: `$CODEX_HOME/config.toml` (default ~/.codex), one
 * `[mcp_servers.<name>]` table per server with command / args / env (developers.openai.com/codex/mcp).
 *
 * No TOML library: Coach only ever touches its own `[mcp_servers.vaim-coach]` table (and any
 * `[mcp_servers.vaim-coach.*]` sub-table). Every other byte stays as it was. Before writing, the file gets a
 * line-level syntax check; a file that fails it, or defines our server in a form we can't edit in place
 * (inline table, dotted keys), is reported and never overwritten.
 */
import { existsSync } from "node:fs";
import { copyFile, mkdir, readFile, rename, rm, writeFile } from "node:fs/promises";
import { homedir } from "node:os";
import { dirname, join } from "node:path";
import { MCP_SERVER_NAME } from "@vaim-coach/contracts";

export interface StdioLaunch {
  command: string;
  args: string[];
  env: Record<string, string>;
}

export class BadToml extends Error {}

const BACKUP_SUFFIX = ".vaim-coach.bak";

/** Codex's home folder: $CODEX_HOME, else ~/.codex. */
export function codexHome(env: NodeJS.ProcessEnv = process.env, home = homedir()): string {
  const h = env["CODEX_HOME"]?.trim();
  return h ? h : join(home, ".codex");
}

export const codexConfigFile = (env: NodeJS.ProcessEnv = process.env, home = homedir()) => join(codexHome(env, home), "config.toml");

/** A TOML basic string: JSON's escapes (\\ \" \n \uXXXX) are all valid TOML. */
const tomlString = (s: string) => JSON.stringify(s);
const BARE = /^[A-Za-z0-9_-]+$/;
const tomlKey = (k: string) => (BARE.test(k) ? k : tomlString(k));

/** Our table, exactly as Coach writes it. */
export function codexBlock(want: StdioLaunch, eol = "\n"): string {
  const env = Object.entries(want.env).map(([k, v]) => `${tomlKey(k)} = ${tomlString(v)}`).join(", ");
  return [
    `[mcp_servers.${tomlKey(MCP_SERVER_NAME)}]`,
    `command = ${tomlString(want.command)}`,
    `args = [${want.args.map(tomlString).join(", ")}]`,
    ...(env ? [`env = { ${env} }`] : []),
  ].join(eol);
}

interface Line {
  text: string;
  /** Starts at nesting depth 0 and outside a multi-line string: a header, key = value, comment or blank. */
  top: boolean;
  header: string[] | null;
}

/** Splits a dotted TOML key ("a.b", "a.\"b c\"", "a . 'b'") into its parts; null when it isn't one. */
function splitKey(raw: string): string[] | null {
  const parts: string[] = [];
  let i = 0;
  const s = raw.trim();
  while (i < s.length) {
    while (s[i] === " " || s[i] === "\t") i++;
    let m: RegExpExecArray | null;
    const rest = s.slice(i);
    if ((m = /^[A-Za-z0-9_-]+/.exec(rest))) parts.push(m[0]);
    else if ((m = /^"((?:[^"\\]|\\.)*)"/.exec(rest))) {
      try {
        parts.push(JSON.parse(`"${m[1]}"`) as string);
      } catch {
        return null;
      }
    } else if ((m = /^'([^']*)'/.exec(rest))) parts.push(m[1] ?? "");
    else return null;
    i += m[0].length;
    while (s[i] === " " || s[i] === "\t") i++;
    if (i >= s.length) break;
    if (s[i] !== ".") return null;
    i++;
  }
  return parts.length ? parts : null;
}

/**
 * Line-level TOML check: strings (all four kinds), arrays and inline tables spanning lines, headers and key/value
 * lines. Not a full parser, but it rejects anything that isn't TOML-shaped, which is what keeps a file Coach doesn't
 * understand from being rewritten.
 */
export function scanToml(text: string): Line[] {
  const rows = text.split(/\r?\n/);
  const out: Line[] = [];
  let depth = 0;
  let ml: '"""' | "'''" | null = null;
  rows.forEach((text, n) => {
    const top = depth === 0 && ml === null;
    let header: string[] | null = null;
    let i = 0;
    let expectValue = !top; // inside an array/inline table we only track nesting
    if (top) {
      const t = text.trim();
      if (!t || t.startsWith("#")) {
        out.push({ text, top, header });
        return;
      }
      const h = /^\s*(\[\[?)(.*?)(\]\]?)\s*(#.*)?$/.exec(text);
      if (h && (h[1] ?? "").length === (h[3] ?? "").length) {
        header = splitKey(h[2] ?? "");
        if (!header) throw new BadToml(`line ${n + 1}: bad table header`);
        out.push({ text, top, header: h[1] === "[[" ? ["[[", ...header] : header });
        return;
      }
      const kv = /^\s*((?:[A-Za-z0-9_-]+|"(?:[^"\\]|\\.)*"|'[^']*')(?:\s*\.\s*(?:[A-Za-z0-9_-]+|"(?:[^"\\]|\\.)*"|'[^']*'))*)\s*=/.exec(text);
      if (!kv) throw new BadToml(`line ${n + 1}: expected key = value`);
      i = kv[0].length;
      expectValue = true;
    }
    if (!expectValue) return;
    while (i < text.length) {
      if (ml) {
        const end = text.indexOf(ml, i);
        if (end < 0) break;
        // """a\""" : a backslash-escaped quote doesn't close a basic multi-line string
        if (ml === '"""' && end > 0 && text[end - 1] === "\\" && !/\\\\$/.test(text.slice(0, end))) {
          i = end + 1;
          continue;
        }
        i = end + 3;
        while (text[i] === ml[0]) i++; // up to two extra quotes belong to the string
        ml = null;
        continue;
      }
      const c = text[i];
      if (c === "#") break;
      if (text.startsWith('"""', i) || text.startsWith("'''", i)) {
        ml = text.slice(i, i + 3) as '"""' | "'''";
        i += 3;
        continue;
      }
      if (c === '"') {
        const m = /^"(?:[^"\\]|\\.)*"/.exec(text.slice(i));
        if (!m) throw new BadToml(`line ${n + 1}: unterminated string`);
        i += m[0].length;
        continue;
      }
      if (c === "'") {
        const end = text.indexOf("'", i + 1);
        if (end < 0) throw new BadToml(`line ${n + 1}: unterminated string`);
        i = end + 1;
        continue;
      }
      if (c === "[" || c === "{") depth++;
      else if (c === "]" || c === "}") {
        depth--;
        if (depth < 0) throw new BadToml(`line ${n + 1}: unbalanced brackets`);
      }
      i++;
    }
    out.push({ text, top, header });
  });
  if (ml) throw new BadToml("unterminated multi-line string");
  if (depth !== 0) throw new BadToml("unbalanced brackets at end of file");
  return out;
}

const ours = (h: string[] | null) => !!h && h[0] === "mcp_servers" && h[1] === MCP_SERVER_NAME;

/** Where our table sits: [start, end) line indexes per occurrence. Throws BadToml for forms we can't edit. */
function findOurs(lines: Line[]): { start: number; end: number }[] {
  const ranges: { start: number; end: number }[] = [];
  let table: string[] = [];
  let cur: { start: number; end: number } | null = null;
  lines.forEach((l, i) => {
    if (l.header) {
      if (cur && !ours(l.header)) {
        cur.end = i;
        ranges.push(cur);
        cur = null;
      }
      if (ours(l.header) && !cur) cur = { start: i, end: lines.length };
      table = l.header;
      return;
    }
    if (!l.top || cur || !l.text.trim() || l.text.trim().startsWith("#")) return;
    // key = value outside our table: does it define our server some other way?
    const key = splitKey(/^\s*([^=]+?)\s*=/.exec(l.text)?.[1] ?? "") ?? [];
    const full = table[0] === "[[" ? [] : [...table, ...key];
    if (full[0] === "mcp_servers" && full[1] === MCP_SERVER_NAME) throw new BadToml(`"${MCP_SERVER_NAME}" is defined inline in config.toml; edit it by hand`);
  });
  if (cur) ranges.push(cur);
  // Trailing blanks/comments before the next table belong to what follows.
  for (const r of ranges) while (r.end > r.start + 1 && /^\s*(#.*)?$/.test(lines[r.end - 1]?.text ?? "x")) r.end--;
  return ranges;
}

export interface CodexRead {
  text: string;
  existed: boolean;
  /** Our table's text (lines joined with \n), null when absent. */
  current: string | null;
}

export async function readCodexConfig(file: string): Promise<CodexRead> {
  let text: string;
  try {
    text = await readFile(file, "utf8");
  } catch (e) {
    if ((e as NodeJS.ErrnoException).code === "ENOENT") return { text: "", existed: false, current: null };
    throw e;
  }
  const lines = scanToml(text.replace(/^\uFEFF/, ""));
  const found = findOurs(lines);
  if (found.length > 1) throw new BadToml(`[mcp_servers.${MCP_SERVER_NAME}] appears more than once in config.toml`);
  const r = found[0];
  return { text, existed: true, current: r ? lines.slice(r.start, r.end).map((l) => l.text.trimEnd()).join("\n") : null };
}

const same = (current: string | null, want: StdioLaunch) => current !== null && current.trim() === codexBlock(want).trim();

/** Is our server in config.toml with this launch (or at all, when want is null)? Read-only; false when unreadable. */
export async function codexConnected(file: string, want: StdioLaunch | null): Promise<boolean> {
  try {
    const { current } = await readCodexConfig(file);
    return want ? same(current, want) : current !== null;
  } catch {
    return false;
  }
}

/** Adds, updates or removes our table. Keeps everything else byte for byte. */
export async function editCodexConfig(file: string, want: StdioLaunch | null): Promise<"added" | "updated" | "removed" | "already"> {
  const { text, existed, current } = await readCodexConfig(file);
  if (want === null ? current === null : same(current, want)) return "already";

  const bom = text.startsWith("\uFEFF") ? "\uFEFF" : "";
  const body = text.slice(bom.length);
  const eol = body.includes("\r\n") ? "\r\n" : "\n";
  const rows = body.split(/\r?\n/);
  const lines = scanToml(body);
  const r = findOurs(lines)[0];
  const blank = (k: number) => !(next[k] ?? "x").trim();
  let next: string[];
  if (r) {
    const replacement = want ? codexBlock(want).split("\n") : [];
    next = [...rows.slice(0, r.start), ...replacement, ...rows.slice(r.end)];
    if (!want) {
      // drop the blank line left where our table was, when one is doubled up
      const at = r.start;
      if (at > 0 && blank(at - 1) && blank(at)) next.splice(at, 1);
    }
  } else if (want) {
    next = [...rows];
    while (next.length && blank(next.length - 1)) next.pop();
    if (next.length) next.push("");
    next.push(...codexBlock(want).split("\n"));
  } else return "already";
  while (next.length && blank(next.length - 1)) next.pop();
  const out = bom + next.join(eol) + (next.length ? eol : "");
  scanToml(out.replace(/^\uFEFF/, "")); // never write something we wouldn't read back

  const backup = file + BACKUP_SUFFIX;
  if (existed && !existsSync(backup)) await copyFile(file, backup);
  await mkdir(dirname(file), { recursive: true });
  const tmp = `${file}.${process.pid}.tmp`;
  await writeFile(tmp, out);
  try {
    await rename(tmp, file);
  } catch (e) {
    await rm(tmp, { force: true });
    throw e;
  }
  return want === null ? "removed" : current === null ? "added" : "updated";
}

/** The command and arguments in our table; null when there is no table or its command is not a plain string. */
export async function codexLaunch(file: string): Promise<{ command: string; args: string[] } | null> {
  const { current } = await readCodexConfig(file);
  const string = `"(?:[^"\\\\]|\\\\.)*"|'[^']*'`;
  const read = (raw: string) => (raw.startsWith("'") ? raw.slice(1, -1) : (JSON.parse(raw) as string));
  const command = new RegExp(`^\\s*command\\s*=\\s*(${string})\\s*(?:#.*)?$`, "m").exec(current ?? "")?.[1];
  const args = /^\s*args\s*=\s*\[([\s\S]*?)\]\s*(?:#.*)?$/m.exec(current ?? "")?.[1] ?? "";
  if (!command) return null;
  try {
    return { command: read(command), args: [...args.matchAll(new RegExp(string, "g"))].map((m) => read(m[0])) };
  } catch {
    return null; // a TOML escape JSON doesn't know
  }
}
