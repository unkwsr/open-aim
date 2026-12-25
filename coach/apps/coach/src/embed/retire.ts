/**
 * Coach used to be a program of its own (vaim-coach.exe, tray icon). Now that it is part of the game, the old one is
 * closed, so that only one Coach works on the data, and then uninstalled with its own uninstaller. Its data
 * (%APPDATA%\VaimCoach) is this Coach's data: the uninstaller does not know that folder. Windows only, never throws.
 */
import { execFile } from "node:child_process";
import { existsSync } from "node:fs";
import { rm, writeFile } from "node:fs/promises";
import { join, win32 } from "node:path";
import { readApiInfo } from "../api/api-file.js";
import type { Logger } from "../api/log.js";
import type { CoachPaths } from "../db/paths.js";

const OLD_EXE = "vaim-coach.exe";
const OLD_UNINSTALLER = "uninstall vaim-coach.exe";
/** Left in the data folder once there is no old Coach (any more), so later starts skip the search. */
const DONE_FILE = "built-in.json";

export type Run = (file: string, args: string[]) => Promise<string>;

export interface RetireDeps {
  run: Run;
  kill: (pid: number) => void;
  exists: (path: string) => boolean;
  wait: (ms: number) => Promise<void>;
}

const run: Run = (file, args) =>
  new Promise((resolve, reject) => execFile(file, args, { windowsHide: true, timeout: 120_000 }, (e, stdout) => (e ? reject(e) : resolve(String(stdout)))));
export const defaultDeps: RetireDeps = { run, kill: (pid) => void process.kill(pid), exists: existsSync, wait: (ms) => new Promise((r) => setTimeout(r, ms)) };

/** Every running vaim-coach.exe. The old Coach's Claude connector has the same name, so not all of them are the app. */
async function oldPids(d: RetireDeps): Promise<number[]> {
  const out = await d.run("tasklist.exe", ["/FI", `IMAGENAME eq ${OLD_EXE}`, "/FO", "CSV", "/NH"]);
  return [...out.matchAll(/^"vaim-coach\.exe","(\d+)"/gim)].map((m) => Number(m[1]));
}

/** Closes the old Coach when it runs: the process api.json names, if that really is a vaim-coach.exe. */
export async function closeOldCoach(paths: CoachPaths, log: Logger, d: RetireDeps = defaultDeps): Promise<boolean> {
  try {
    const pid = readApiInfo(paths.apiJson)?.pid;
    if (!pid || !(await oldPids(d)).includes(pid)) return false;
    d.kill(pid);
    for (let i = 0; i < 25 && (await oldPids(d)).includes(pid); i++) await d.wait(200);
    log.info("the separate Coach was closed", { pid });
    return true;
  } catch (e) {
    log.warn("the separate Coach could not be closed", { error: String(e).slice(0, 300) });
    return false;
  }
}

/** "C:\…\Uninstall vaim-coach.exe" /currentuser /S  → its parts, or null when it is anything else. */
export function parseUninstall(line: string): { exe: string; args: string[] } | null {
  const m = /^"([^"]+)"((?:\s+\/\w+)*)\s*$/.exec(line.trim());
  if (!m?.[1] || !win32.isAbsolute(m[1]) || win32.basename(m[1]).toLowerCase() !== OLD_UNINSTALLER) return null;
  const args = (m[2] ?? "").split(/\s+/).filter(Boolean);
  return { exe: m[1], args: args.some((a) => a.toUpperCase() === "/S") ? args : [...args, "/S"] };
}

const FIND = [
  "[Console]::OutputEncoding=[Text.Encoding]::UTF8",
  "Get-ItemProperty 'HKCU:\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\*' -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -eq 'vAim Coach' } | ForEach-Object { $_.QuietUninstallString }",
].join("; ");

/**
 * Removes the old program. It waits (for a later start) while any vaim-coach.exe runs: an open Claude still uses the
 * old connector until it is restarted, and the uninstaller would end it.
 */
export async function uninstallOldCoach(paths: CoachPaths, log: Logger, d: RetireDeps = defaultDeps): Promise<"none" | "waiting" | "removed" | "failed"> {
  const done = join(paths.home, DONE_FILE);
  if (d.exists(done)) return "none";
  try {
    if ((await oldPids(d)).length) return "waiting";
    const line = (await d.run("powershell.exe", ["-NoProfile", "-NonInteractive", "-Command", FIND])).trim();
    const found = line ? parseUninstall(line) : null;
    if (line && !found) {
      log.warn("the separate Coach has an unknown uninstaller, left alone", { line: line.slice(0, 300) });
      return "failed";
    }
    if (found && d.exists(found.exe)) {
      await d.run(found.exe, found.args);
      // The uninstaller goes on in a copy of itself.
      for (let i = 0; i < 60 && d.exists(found.exe); i++) await d.wait(1_000);
      if (d.exists(found.exe)) throw new Error("it is still installed");
      log.info("the separate Coach was uninstalled", { exe: found.exe });
    }
    await rm(paths.launchJson, { force: true });
    await writeFile(done, JSON.stringify({ v: 1, at: Date.now() }));
    return found ? "removed" : "none";
  } catch (e) {
    log.warn("the separate Coach could not be uninstalled", { error: String(e).slice(0, 300) });
    return "failed";
  }
}
