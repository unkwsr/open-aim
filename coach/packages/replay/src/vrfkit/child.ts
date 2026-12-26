import { execFile, spawn } from "node:child_process";
import { readFile } from "node:fs/promises";

export interface ChildResult {
  code: number | null;
  signal: NodeJS.Signals | null;
  timedOut: boolean;
  memoryExceeded: boolean;
  stdout: string;
  stderr: string;
  durationMs: number;
}

export interface ChildOptions {
  timeoutMs: number;
  /** Kill the child if its resident memory goes above this. */
  maxRssMb?: number;
  cwd?: string;
  env?: NodeJS.ProcessEnv;
  /** For tests: override how RSS is read. */
  rssProbe?: (pid: number) => Promise<number | null>;
  pollMs?: number;
}

const TAIL_BYTES = 64 * 1024;

/** Keep the last TAIL_BYTES of a stream. */
function tail(buf: string, chunk: string): string {
  const s = buf + chunk;
  return s.length > TAIL_BYTES ? s.slice(s.length - TAIL_BYTES) : s;
}

/**
 * Run a command as an isolated child process with a hard timeout and an
 * optional memory cap. Never throws for child failures: everything is in the
 * result. The whole process tree is killed on timeout or over-memory.
 */
export function runChild(cmd: string, args: string[], opts: ChildOptions): Promise<ChildResult> {
  const started = Date.now();
  return new Promise((resolve) => {
    let stdout = "";
    let stderr = "";
    let timedOut = false;
    let memoryExceeded = false;
    let settled = false;
    const child = spawn(cmd, args, {
      cwd: opts.cwd,
      env: opts.env ?? process.env,
      windowsHide: true,
      stdio: ["ignore", "pipe", "pipe"],
    });
    child.stdout.setEncoding("utf8").on("data", (c: string) => (stdout = tail(stdout, c)));
    child.stderr.setEncoding("utf8").on("data", (c: string) => (stderr = tail(stderr, c)));

    const kill = () => killTree(child.pid);
    const timer = setTimeout(() => {
      timedOut = true;
      kill();
    }, opts.timeoutMs);
    let poll: NodeJS.Timeout | undefined;
    const cap = opts.maxRssMb;
    if (cap && child.pid) {
      const probe = opts.rssProbe ?? rssMb;
      const pid = child.pid;
      poll = setInterval(() => {
        void probe(pid).then((mb) => {
          if (mb !== null && mb > cap && !memoryExceeded) {
            memoryExceeded = true;
            kill();
          }
        });
      }, opts.pollMs ?? 1000);
    }
    const finish = (code: number | null, signal: NodeJS.Signals | null) => {
      if (settled) return;
      settled = true;
      clearTimeout(timer);
      if (poll) clearInterval(poll);
      resolve({ code, signal, timedOut, memoryExceeded, stdout, stderr, durationMs: Date.now() - started });
    };
    child.on("error", (err) => {
      stderr = tail(stderr, `\n[spawn error] ${err.message}`);
      finish(null, null);
    });
    child.on("close", finish);
  });
}

function killTree(pid: number | undefined): void {
  if (!pid) return;
  if (process.platform === "win32") {
    execFile("taskkill", ["/PID", String(pid), "/T", "/F"], { windowsHide: true }, () => {});
  } else {
    try {
      process.kill(pid, "SIGKILL");
    } catch {
      /* already gone */
    }
  }
}

/** Resident memory of a process in MB, or null if unknown. */
export async function rssMb(pid: number): Promise<number | null> {
  try {
    if (process.platform === "linux") {
      const status = await readFile(`/proc/${pid}/status`, "utf8");
      const m = /VmRSS:\s+(\d+)\s+kB/.exec(status);
      return m ? Number(m[1]) / 1024 : null;
    }
    if (process.platform === "win32") {
      return await new Promise((resolve) => {
        execFile(
          "tasklist",
          ["/FI", `PID eq ${pid}`, "/FO", "CSV", "/NH"],
          { windowsHide: true },
          (err, out) => {
            if (err) return resolve(null);
            // "vrfkit.exe","1234","Console","1","123,456 K"
            const m = /"([\d.,\s\u00a0]+)\s*K"\s*$/m.exec(out.trim());
            resolve(m?.[1] ? Number(m[1].replace(/[^\d]/g, "")) / 1024 : null);
          },
        );
      });
    }
  } catch {
    /* fall through */
  }
  return null;
}
