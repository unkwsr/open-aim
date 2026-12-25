/**
 * Agent UUID → display name for clip lines ("crosshair 12° left of Jett's peek"). From
 * valorant-api.com, cached in <home>/agents.json for 7 days; offline → stale cache or UUIDs.
 */
import { mkdir, readFile, writeFile } from "node:fs/promises";
import { dirname } from "node:path";
import { z } from "zod";
import type { Logger } from "../api/log.js";

export const AGENTS_API_URL = "https://valorant-api.com/v1/agents?isPlayableCharacter=true";
const Cache = z.object({ fetchedAt: z.number(), names: z.record(z.string(), z.string()) });
const Api = z.object({ data: z.array(z.object({ uuid: z.string(), displayName: z.string() })) });
const MAX_AGE = 7 * 86_400_000;

export function agentNames(o: { file: string; log: Logger; fetch?: typeof fetch; now?: () => number }): () => Promise<Record<string, string>> {
  let mem: z.infer<typeof Cache> | null = null;
  return async () => {
    const now = (o.now ?? Date.now)();
    if (!mem) mem = await readFile(o.file, "utf8").then((t) => Cache.parse(JSON.parse(t)), () => null);
    if (mem && now - mem.fetchedAt < MAX_AGE) return mem.names;
    try {
      const res = await (o.fetch ?? fetch)(AGENTS_API_URL, { signal: AbortSignal.timeout(10_000) });
      if (!res.ok) throw new Error(`HTTP ${res.status}`);
      const names = Object.fromEntries(Api.parse(await res.json()).data.map((a) => [a.uuid.toLowerCase(), a.displayName]));
      mem = { fetchedAt: now, names };
      await mkdir(dirname(o.file), { recursive: true });
      await writeFile(o.file, JSON.stringify(mem));
    } catch (e) {
      o.log.warn("agent names unavailable", { error: String(e).slice(0, 300) });
    }
    return mem?.names ?? {};
  };
}
