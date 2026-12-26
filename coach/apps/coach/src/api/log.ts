import { appendFileSync, mkdirSync, renameSync, statSync } from "node:fs";
import { join } from "node:path";
import { LOG_ROTATE_BYTES, type LogLine } from "@vaim-coach/contracts";

type Data = Record<string, unknown>;
export interface Logger {
  info(msg: string, data?: Data): void;
  warn(msg: string, data?: Data): void;
  error(msg: string, data?: Data): void;
}

/** logs/<proc>.log as JSON lines (LogLine), rotated to <proc>.1.log past 5 MB. Never throws. */
export function fileLogger(logsDir: string, proc: string): Logger {
  const file = join(logsDir, `${proc}.log`);
  const write = (level: LogLine["level"], msg: string, data?: Data) => {
    try {
      mkdirSync(logsDir, { recursive: true });
      try {
        if (statSync(file).size > LOG_ROTATE_BYTES) renameSync(file, join(logsDir, `${proc}.1.log`));
      } catch {
        /* no file yet */
      }
      const line: LogLine = { t: Date.now(), level, proc, msg, ...(data ? { data } : {}) };
      appendFileSync(file, JSON.stringify(line) + "\n");
    } catch {
      /* logging must never take Coach down */
    }
  };
  return {
    info: (m, d) => write("info", m, d),
    warn: (m, d) => write("warn", m, d),
    error: (m, d) => write("error", m, d),
  };
}

export const nullLogger: Logger = { info() {}, warn() {}, error() {} };
