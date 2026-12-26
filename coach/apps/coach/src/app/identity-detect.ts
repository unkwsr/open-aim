/**
 * Finds "me" (account PUUID) without asking (zero-touch first run). Replays carry PUUIDs, and the
 * VALORANT install on this PC knows which accounts logged in here:
 *   1. %LOCALAPPDATA%\VALORANT\Saved\Config\<puuid>-<region>\  one folder per account that played here
 *   2. %LOCALAPPDATA%\VALORANT\Saved\Logs\ShooterGame*.log       the local player's PUUID appears most often
 * Only a PUUID that is also a player in the match counts. Read-only, local, never uploaded.
 */
import { readdir, readFile, stat } from "node:fs/promises";
import { dirname, join } from "node:path";

const UUID = /[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}/gi;
const CONFIG_DIR = /^([0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12})-[a-z0-9]+$/i;
/** Read at most the last 8 MB of a log. */
const LOG_TAIL = 8 * 1024 * 1024;

/** VALORANT's Saved folder, from the Demos folder (…\VALORANT\Saved\Demos). */
export const valorantSavedDir = (demosDir: string) => dirname(demosDir);

export async function accountsFromConfig(savedDir: string): Promise<string[]> {
  const names = await readdir(join(savedDir, "Config")).catch(() => [] as string[]);
  const out = new Set<string>();
  for (const n of names) {
    const m = CONFIG_DIR.exec(n);
    if (m?.[1]) out.add(m[1].toLowerCase());
  }
  return [...out];
}

/** PUUID → number of mentions in VALORANT's own logs. */
export async function mentionsInLogs(savedDir: string): Promise<Map<string, number>> {
  const dir = join(savedDir, "Logs");
  const names = (await readdir(dir).catch(() => [] as string[])).filter((n) => /^ShooterGame.*\.log$/i.test(n));
  const counts = new Map<string, number>();
  for (const n of names) {
    const p = join(dir, n);
    const s = await stat(p).catch(() => null);
    if (!s?.isFile()) continue;
    let text = await readFile(p, "latin1").catch(() => "");
    if (text.length > LOG_TAIL) text = text.slice(-LOG_TAIL);
    for (const m of text.matchAll(UUID)) {
      const id = m[0].toLowerCase();
      counts.set(id, (counts.get(id) ?? 0) + 1);
    }
  }
  return counts;
}

/**
 * The match player who is this PC's account, or null when it can't be told apart.
 * Config folders win (exact); else the match player VALORANT's logs mention most, if clearly ahead.
 */
export function pickMe(matchSubjects: readonly string[], configAccounts: readonly string[], logMentions: ReadonlyMap<string, number>): string | null {
  const bySubject = new Map(matchSubjects.map((s) => [s.toLowerCase(), s]));
  const fromConfig = [...new Set(configAccounts.map((a) => a.toLowerCase()))].filter((a) => bySubject.has(a));
  if (fromConfig.length === 1) return bySubject.get(fromConfig[0] as string) ?? null;
  const pool = fromConfig.length > 1 ? fromConfig : [...bySubject.keys()];
  const ranked = pool.map((s) => [s, logMentions.get(s) ?? 0] as const).filter(([, n]) => n > 0).sort((a, b) => b[1] - a[1]);
  const [first, second] = ranked;
  if (!first) return null;
  // The local player shows up far more than anyone else; demand a clear lead.
  if (second && first[1] < second[1] * 2) return null;
  return bySubject.get(first[0]) ?? null;
}

export async function detectMe(matchSubjects: readonly string[], demosDir: string): Promise<{ subject: string | null; via: "config" | "logs" | null }> {
  const saved = valorantSavedDir(demosDir);
  const config = await accountsFromConfig(saved);
  const viaConfig = pickMe(matchSubjects, config, new Map());
  if (viaConfig) return { subject: viaConfig, via: "config" };
  const subject = pickMe(matchSubjects, config, await mentionsInLogs(saved));
  return { subject, via: subject ? "logs" : null };
}
