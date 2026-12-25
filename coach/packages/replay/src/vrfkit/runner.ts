import { createHash } from "node:crypto";
import { createReadStream } from "node:fs";
import { mkdir, readdir } from "node:fs/promises";
import { join } from "node:path";
import { Sha256 } from "@vaim-coach/contracts";
import { z } from "zod";
import { runChild, type ChildResult } from "./child.js";

/**
 * Parser pack: a pinned vrfkit.exe plus its SHA-256, and
 * the vrfkit Python tools that derive damage events, rounds and ammo writes.
 * Shipped separately from Coach so a new VALORANT patch only needs a new pack.
 */
export const ParserPack = z.object({
  vrfkit_exe: z.string(),
  vrfkit_sha256: Sha256,
  /** Python interpreter with pyarrow, and vrfkit's `tools/` directory. */
  python_exe: z.string(),
  tools_dir: z.string(),
});
export type ParserPack = z.infer<typeof ParserPack>;

export const DERIVED = {
  damage: "damage_events.parquet",
  rounds: "rounds.parquet",
  gunfight: "gunfight_state.json",
  profiles: "player_profiles.json",
} as const;

const TOOLS: { script: string; out: string }[] = [
  { script: "extract_damage_events.py", out: DERIVED.damage },
  { script: "extract_rounds.py", out: DERIVED.rounds },
  { script: "extract_gunfight_state.py", out: DERIVED.gunfight },
  { script: "extract_player_profiles.py", out: DERIVED.profiles },
];

export type ExportStatus =
  | { status: "ok"; exportDir: string; durationMs: number }
  /** vrfkit has no transform for this VALORANT build yet: queue until a parser pack update. */
  | { status: "waiting_for_parser"; detail: string }
  | { status: "failed"; step: string; detail: string };

export interface ExportOptions {
  vrfPath: string;
  /** Must be new or empty (vrfkit refuses anything else). */
  outDir: string;
  pack: ParserPack;
  /** CoachConfig.vrfkit.timeoutMs: budget for the whole export, all steps. */
  timeoutMs?: number;
  /** CoachConfig.vrfkit.memCapMb */
  maxRssMb?: number;
}

export async function sha256File(path: string): Promise<string> {
  const h = createHash("sha256");
  for await (const chunk of createReadStream(path)) h.update(chunk as Buffer);
  return h.digest("hex");
}

/**
 * Runs a vrfkit tool script under `python -I` (no env, no user site, no cwd on sys.path) while still
 * letting it import its siblings in tools/ (-I alone drops the script's own folder from sys.path).
 */
export const PY_BOOT =
  "import os,runpy,sys;s=sys.argv[1];sys.argv=sys.argv[1:];sys.path.insert(0,os.path.dirname(os.path.abspath(s)));runpy.run_path(s,run_name='__main__')";

/** vrfkit's CLI error for a build without a registered payload transform. */
const UNSUPPORTED = /unsupported branch|unsupported file version|unsupported LocalFileReplay version/i;

/**
 * .vrf → Parquet export + derived tables, each step a child process with a
 * timeout and a memory cap. Never throws; returns a status.
 */
export async function exportReplay(opts: ExportOptions): Promise<ExportStatus> {
  const pack = ParserPack.safeParse(opts.pack);
  if (!pack.success) return { status: "failed", step: "parser-pack", detail: pack.error.message };
  const { vrfkit_exe, vrfkit_sha256, python_exe, tools_dir } = pack.data;
  const timeoutMs = opts.timeoutMs ?? 120_000;
  const maxRssMb = opts.maxRssMb ?? 2048;
  const started = Date.now();

  let actual: string;
  try {
    actual = await sha256File(vrfkit_exe);
  } catch (e) {
    return { status: "failed", step: "sha256", detail: `cannot read vrfkit: ${(e as Error).message}` };
  }
  if (actual !== vrfkit_sha256)
    return { status: "failed", step: "sha256", detail: `vrfkit SHA-256 mismatch: expected ${vrfkit_sha256}, got ${actual}` };

  await mkdir(opts.outDir, { recursive: true });
  if ((await readdir(opts.outDir)).length > 0)
    return { status: "failed", step: "export", detail: `output directory is not empty: ${opts.outDir}` };

  const remaining = () => Math.max(1000, timeoutMs - (Date.now() - started));
  const exp = await runChild(vrfkit_exe, ["export", opts.vrfPath, "--out", opts.outDir], { timeoutMs: remaining(), maxRssMb });
  const expFail = classify("export", exp);
  if (expFail) return expFail;

  for (const tool of TOOLS) {
    const r = await runChild(
      python_exe,
      ["-I", "-c", PY_BOOT, join(tools_dir, tool.script), "--export", opts.outDir, "--out", join(opts.outDir, tool.out)],
      { timeoutMs: remaining(), maxRssMb },
    );
    const fail = classify(tool.script, r);
    if (fail) return fail;
  }
  return { status: "ok", exportDir: opts.outDir, durationMs: Date.now() - started };
}

function classify(step: string, r: ChildResult): ExportStatus | null {
  if (r.timedOut) return { status: "failed", step, detail: `timed out after ${r.durationMs} ms` };
  if (r.memoryExceeded) return { status: "failed", step, detail: "memory cap exceeded" };
  if (r.code === 0) return null;
  const text = `${r.stderr}\n${r.stdout}`;
  if (UNSUPPORTED.test(text)) return { status: "waiting_for_parser", detail: lastLine(text) };
  return { status: "failed", step, detail: `exit ${r.code ?? r.signal}: ${lastLine(text)}` };
}

function lastLine(s: string): string {
  const lines = s.trim().split(/\r?\n/).filter(Boolean);
  return (lines[lines.length - 1] ?? "").slice(0, 500);
}
