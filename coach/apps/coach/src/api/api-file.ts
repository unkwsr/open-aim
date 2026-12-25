/** api.json: how Claude's connector finds the running Coach. No database here: the game's main process reads it too. */
import { mkdirSync, readFileSync, renameSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";
import { ApiInfo } from "@vaim-coach/contracts";

/** Atomic write; owner-only mode where the OS honours it. */
export function writeApiInfo(file: string, info: ApiInfo): void {
  mkdirSync(dirname(file), { recursive: true });
  const tmp = `${file}.${process.pid}.tmp`;
  writeFileSync(tmp, JSON.stringify(info), { mode: 0o600 });
  renameSync(tmp, file);
}

export function readApiInfo(file: string): ApiInfo | null {
  try {
    return ApiInfo.parse(JSON.parse(readFileSync(file, "utf8")));
  } catch {
    return null;
  }
}
