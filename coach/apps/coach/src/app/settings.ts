/**
 * Coach's own files besides contracts' config.json (README.md: parse every file with zod):
 *   <home>/config.json          CoachConfig (contracts), defaults when missing
 *   <home>/identity.json        { meSubject }: my account PUUID. Replays carry PUUIDs, not Riot IDs.
 *   <home>/look.json            GameLook: crosshair and display settings last seen in openVaim
 *   <home>/parser/pack.json     ParserPack (vrfkit.exe + SHA-256, python, tools dir). VAIM_PARSER_PACK overrides.
 * A missing or broken file degrades (logged) and never throws.
 */
import { mkdir, readFile, writeFile } from "node:fs/promises";
import { dirname, join } from "node:path";
import { DEFAULT_CONFIG, DEFAULT_LOOK, GameLook, parseConfig, type CoachConfig } from "@vaim-coach/contracts";
import { ParserPack } from "@vaim-coach/replay";
import { z } from "zod";
import type { Logger } from "../api/log.js";
import type { CoachPaths } from "../db/paths.js";

export const Identity = z.object({
  /** Account subject (PUUID) for config.riotId. */
  meSubject: z.string().min(8).max(128).nullable(),
});
export type Identity = z.infer<typeof Identity>;

export const identityPath = (p: CoachPaths) => join(p.home, "identity.json");
export const parserPackPath = (p: CoachPaths, env: NodeJS.ProcessEnv = process.env) => env["VAIM_PARSER_PACK"] ?? join(p.home, "parser", "pack.json");

async function readJson(path: string): Promise<unknown> {
  try {
    return JSON.parse(await readFile(path, "utf8"));
  } catch (e) {
    if ((e as NodeJS.ErrnoException).code === "ENOENT") return undefined;
    throw e;
  }
}

export async function loadConfig(paths: CoachPaths, log?: Logger): Promise<CoachConfig> {
  try {
    const raw = await readJson(paths.config);
    return raw === undefined ? DEFAULT_CONFIG : parseConfig(raw);
  } catch (e) {
    log?.error("config.json invalid, using defaults", { error: String(e).slice(0, 500) });
    return DEFAULT_CONFIG;
  }
}

export async function loadIdentity(paths: CoachPaths, log?: Logger): Promise<Identity> {
  try {
    const raw = await readJson(identityPath(paths));
    return raw === undefined ? { meSubject: null } : Identity.parse(raw);
  } catch (e) {
    log?.error("identity.json invalid", { error: String(e).slice(0, 500) });
    return { meSubject: null };
  }
}

export async function saveIdentity(paths: CoachPaths, id: Identity): Promise<void> {
  const file = identityPath(paths);
  await mkdir(dirname(file), { recursive: true });
  await writeFile(file, JSON.stringify(Identity.parse(id), null, 2));
}

export async function loadLook(paths: CoachPaths, log?: Logger): Promise<GameLook> {
  try {
    const raw = await readJson(join(paths.home, "look.json"));
    return raw === undefined ? DEFAULT_LOOK : GameLook.parse(raw);
  } catch (e) {
    log?.warn("look.json invalid, using defaults", { error: String(e).slice(0, 500) });
    return DEFAULT_LOOK;
  }
}

export async function saveLook(paths: CoachPaths, look: GameLook): Promise<void> {
  await mkdir(paths.home, { recursive: true });
  await writeFile(join(paths.home, "look.json"), JSON.stringify(look, null, 2));
}

/** null when no parser pack is installed: replays wait as "waiting_for_parser". */
export async function loadParserPack(paths: CoachPaths, log?: Logger, env: NodeJS.ProcessEnv = process.env): Promise<ParserPack | null> {
  const file = parserPackPath(paths, env);
  try {
    const raw = await readJson(file);
    if (raw === undefined) return null;
    const pack = ParserPack.parse(raw);
    // "./…" paths in pack.json are relative to the pack folder; bare names (e.g. "python") stay on PATH.
    const abs = (p: string) => (/^\.\.?[\\/]/.test(p) ? join(dirname(file), p) : p);
    return { ...pack, vrfkit_exe: abs(pack.vrfkit_exe), python_exe: abs(pack.python_exe), tools_dir: abs(pack.tools_dir) };
  } catch (e) {
    log?.error("parser pack invalid", { file, error: String(e).slice(0, 500) });
    return null;
  }
}
